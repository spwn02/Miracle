export module Miracle.Validation:Rule;

import Miracle.StaticTuple;
import Miracle.Macros;

import :Selection;
import :Sink;

export namespace Miracle::meta {

namespace rules {

consteval auto normalize(bool check) noexcept -> ValidationCheck {
  return check ? ValidationStatus::Satisfied : ValidationStatus::Unsatisfied;
}

consteval auto normalize(ValidationStatus status) noexcept -> ValidationCheck {
  return status;
}

consteval auto normalize(ValidationCheck check) noexcept -> ValidationCheck {
  return check;
}

} // namespace rules

template <class R>
concept Rule = requires(const R &rule, const ValidationContext &ctx, FindingSink &sink) {
  rules::normalize(rule.check(ctx, sink));
  rules::normalize(rule.check(ctx, std::nullopt));
} or requires(const R &rule, const ValidationContext &ctx) {
  rules::normalize(rule.check(ctx));
} or requires(const R &rule, const std::meta::info info, FindingSink &sink) {
  rules::normalize(rule.check(info, sink));
  rules::normalize(rule.check(info, std::nullopt));
} or requires(const R &rule, const std::meta::info info) { rules::normalize(rule.check(info)); };

template <class P>
concept Policy = requires { P::rules(); } and Rule<decltype(P::rules())>;

template <class F>
concept Invocable = requires(F &&predicate, const ValidationContext &ctx) {
  rules::normalize(predicate(ctx));
} or requires(F &&predicate, const std::meta::info info) { rules::normalize(predicate(info)); };

template <Invocable F>
struct ValidationPredicate final {
  [[no_unique_address]] F predicate;

  [[nodiscard]] consteval auto callable(const ValidationContext &ctx) const noexcept -> decltype(auto) {
    if constexpr (requires { predicate(ctx); }) {
      return std::invoke(predicate, ctx);
    } else if constexpr (requires { predicate(ctx.current); }) {
      return std::invoke(predicate, ctx.current);
    }

    std::unreachable();
  }
};

template <class P>
concept Callable = requires(const P &predicate, const ValidationContext &ctx) {
  rules::normalize(predicate.callable(ctx));
} or requires(const P &predicate, const std::meta::info info) {
  rules::normalize(predicate.callable(info));
} and not std::is_reference_v<P>;

namespace rules {

template <Rule R>
consteval auto adaptiveInvoke(R rule,
    const ValidationContext &ctx,
    std::optional<FindingSink &> sink = std::nullopt) noexcept -> ValidationCheck {
  ValidationCheck result{};
  usize checkpoint{};
  if (sink)
    checkpoint = sink->mark();

  try {
    // Prefer context-aware overloads
    if constexpr (requires { normalize(rule.check(ctx, sink)); }) {
      result = normalize(rule.check(ctx, sink));
    } else if constexpr (requires { normalize(rule.check(ctx)); }) {
      result = normalize(rule.check(ctx));
    } else {
      static_assert(not(
                        requires { rule.check(ctx, sink); } or requires { rule.check(ctx); }),
          format::message(Severity::Error, ValidationCode::ConstraintFailed)
              .context("Validation adaptive invocation")
              .field("rule", std::meta::display_string_of(^^R))
              .note("`rule.check(ctx)` returns non normalizable type")
              .help("consider changing return type or provide `rules::normalize(T)` overload for `T`"));

      // Fall back to the raw reflection
      if constexpr (requires { normalize(rule.check(ctx.current, sink)); }) {
        result = normalize(rule.check(ctx.current, sink));
      } else if constexpr (requires { normalize(rule.check(ctx.current)); }) {
        result = normalize(rule.check(ctx.current));
      }

      else {
        static_assert(false,
            format::message(Severity::Error, ValidationCode::UnsupportedRule)
                .context("Validation adaptive invocation")
                .field("rule", meta::displayStringOf(^^R))
                .help("Rule must must accept either `ValidationContext` or `std::meta::info`"));
      }
    }
  } catch (const std::meta::exception &exception) {
    if (sink) {
      Finding finding = makeFinding(rule, ctx, result.status());
      finding.code = ValidationCode::UncaughtException;
      const std::string_view message = {exception.what()};
      finding.help = {meta::defineStaticString(message), message.size()};
      finding.parent = checkpoint;
      sink->record(finding);
    }
  }

  if (sink and (not result and not sink->movedFrom(checkpoint)))
    sink->record(makeFinding(rule, ctx, result.status()));

  return result;
}

template <Rule... R>
struct All final {
  [[no_unique_address]] StaticTuple<Miracle::DataMemberOptions{.no_unique_address = true}, R...> children{};

  consteval All(const R &...rules) noexcept
      : children(rules...) {
  }

  [[nodiscard]] consteval auto check(const ValidationContext &ctx) const noexcept -> ValidationCheck {
    template for (const Rule auto &rule : children.storage) {
      const ValidationCheck result = adaptiveInvoke(rule, ctx);

      if (not result)
        return result;
    }

    return ValidationStatus::Satisfied;
  }
};

template <Rule... R>
struct Any final {
  [[no_unique_address]] StaticTuple<Miracle::DataMemberOptions{.no_unique_address = true}, R...> children{};

  consteval Any(const R &...rules) noexcept
      : children(rules...) {
  }

  [[nodiscard]] consteval auto check(const ValidationContext &ctx) const noexcept -> ValidationCheck {
    ValidationStatus status = ValidationStatus::Unsatisfied;

    template for (const Rule auto &rule : children.storage) {
      const ValidationCheck result = adaptiveInvoke(rule, ctx);

      match (result.status()) {
        using enum ValidationStatus;
        case Satisfied => return result;
        case InvalidDomain => status = InvalidDomain;
        case Unsatisfied =>;
      }
    }

    return status;
  }
};

template <Rule R>
struct Negate {
  [[no_unique_address]] R rule;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx) const noexcept -> ValidationCheck {
    ValidationCheck result = adaptiveInvoke(rule, ctx);
    return match (result.status()) -> ValidationCheck {
      using enum ValidationStatus;

      case Satisfied => Unsatisfied;
      case Unsatisfied => Satisfied;
      case InvalidDomain => InvalidDomain;
    };
  }
};

template <Rule C, Rule R>
struct When {
  [[no_unique_address]] C condition;
  [[no_unique_address]] R requirement;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx) const noexcept -> ValidationCheck {
    ValidationCheck result = adaptiveInvoke(condition, ctx);

    return match (result.status()) -> ValidationCheck {
      using enum ValidationStatus;

      case Satisfied => adaptiveInvoke(requirement, ctx);
      case Unsatisfied => Satisfied;
      case InvalidDomain => result;
    };
  }
};

template <Rule P, Rule R>
struct Guard {
  [[no_unique_address]] P predicate;
  [[no_unique_address]] R requirement;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx) const noexcept -> ValidationCheck {
    const ValidationCheck result = adaptiveInvoke(predicate, ctx);

    return match (result.status()) -> ValidationCheck {
      using enum ValidationStatus;

      case Satisfied => adaptiveInvoke(requirement, ctx);
      case Unsatisfied => InvalidDomain;
      case InvalidDomain => result;
    };
  }
};

template <Selector S, Rule R>
struct Each {
  [[no_unique_address]] S selector;
  [[no_unique_address]] R requirement;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx) const noexcept -> ValidationCheck {
    const Selection selection = selector.select(ctx);
    if (not selection)
      return selection.status;

    for (const Info mem : selection.entities) {
      ValidationCheck status = adaptiveInvoke(requirement,
          {
              .root = ctx.root,
              .current = mem,
              .access = ctx.access,
          });

      if (not status)
        return status;
    }

    return ValidationStatus::Satisfied;
  }
};

template <Selector S, Rule R>
struct Exists {
  [[no_unique_address]] S selector;
  [[no_unique_address]] R requirement;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx) const noexcept -> ValidationCheck {
    const Selection selection = selector.select(ctx);
    if (not selection)
      return selection.status;

    ValidationStatus result{ValidationStatus::Unsatisfied};

    for (const Info mem : selection.entities) {
      const ValidationCheck status = adaptiveInvoke(requirement,
          {
              .root = ctx.root,
              .current = mem,
              .access = ctx.access,
          });

      match (status.status()) {
        using enum ValidationStatus;

        case Satisfied => return Satisfied;
        case InvalidDomain => result = InvalidDomain;
        case _ =>;
      }
    }

    return result;
  }
};

template <Callable F>
struct PredicateRule {
  [[no_unique_address]] F callable;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx) const noexcept -> ValidationCheck {
    if constexpr (requires { callable.callable(ctx); }) {
      return normalize(callable.callable(ctx));
    } else if constexpr (requires { callable.callable(ctx.current); }) {
      return normalize(callable.callable(ctx.current));
    }
    std::unreachable();
  }
};

template <Rule... R>
[[nodiscard]] consteval auto all(R... rules) -> All<R...> {
  return {rules...};
}

template <Rule... R>
[[nodiscard]] consteval auto any(R... rules) -> Any<R...> {
  return {rules...};
}

template <Rule R>
[[nodiscard]] consteval auto negate(R rule) -> Negate<R> {
  return {rule};
}

template <Rule C, Rule R>
[[nodiscard]] consteval auto when(C condition, R requirement) -> When<C, R> {
  return {condition, requirement};
}

template <Rule P, Rule R>
[[nodiscard]] consteval auto guard(P prerequisite, R requirement) -> Guard<P, R> {
  return {prerequisite, requirement};
}

template <Selector S, Rule R>
[[nodiscard]] consteval auto each(S selector, R requirement) -> Each<S, R> {
  return {selector, requirement};
}

template <Selector S, Rule R>
[[nodiscard]] consteval auto exists(S selector, R requirement) -> Exists<S, R> {
  return {selector, requirement};
}

template <Invocable F>
  requires(not Callable<F>)
[[nodiscard]] consteval auto predicate(F &&predicate) -> decltype(auto) {
  return PredicateRule{ValidationPredicate<std::remove_cvref_t<F>>{fwd!(predicate)}};
}

template <Callable F>
[[nodiscard]] consteval auto predicate(F &&callable) -> decltype(auto) {
  return PredicateRule{fwd!(callable)};
}

} // namespace rules

} // namespace Miracle::meta
