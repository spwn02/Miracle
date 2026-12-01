export module Miracle.Validation:Rule;

import Miracle.StaticTuple;
import Miracle.Macros;

import :Selection;
import :Sink;

namespace Miracle::meta::rules {

consteval auto normalize(bool check) -> ValidationCheck {
  return check ? ValidationStatus::Satisfied : ValidationStatus::Unsatisfied;
}

consteval auto normalize(ValidationStatus status) -> ValidationCheck {
  return status;
}

consteval auto normalize(ValidationCheck check) -> ValidationCheck {
  return check;
}

} // namespace Miracle::meta::rules

export namespace Miracle::meta {

template <class Result>
concept RuleResult_t = requires(Result result) {
  { rules::normalize(result) } -> std::same_as<ValidationCheck>;
};

template <class R>
concept Rule = requires(const R &rule, const ValidationContext &ctx, FindingSink &sink) {
  RuleResult_t<decltype(rule.check(ctx, sink))>;
  RuleResult_t<decltype(rule.check(ctx, std::nullopt))>;
} or requires(const R &rule, const ValidationContext &ctx) {
  RuleResult_t<decltype(rule.check(ctx))>;
} or requires(const R &rule, const std::meta::info info, FindingSink &sink) {
  RuleResult_t<decltype(rule.check(info, sink))>;
  RuleResult_t<decltype(rule.check(info, std::nullopt))>;
} or requires(const R &rule, const std::meta::info info) { RuleResult_t<decltype(rule.check(info))>; };

template <class P>
concept Policy = Rule<decltype(P::rules())>;

template <class F>
concept Invocable = requires(F &&predicate, const ValidationContext &ctx) {
  RuleResult_t<decltype(predicate(ctx))>;
} or requires(F &&predicate, const std::meta::info info) { RuleResult_t<decltype(predicate(info))>; };

template <class F>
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
  RuleResult_t<decltype(predicate.callable(ctx))>;
} or requires(const P &predicate, const std::meta::info info) {
  RuleResult_t<decltype(predicate.callable(info))>;
};

} // namespace Miracle::meta

namespace Miracle::meta::rules {

template <Rule R>
consteval auto adaptiveInvoke(R rule,
    const ValidationContext &ctx,
    std::optional<FindingSink &> sink = std::nullopt) noexcept -> ValidationCheck {
  ValidationCheck result{};
  usize checkpoint{};
  if (sink)
    checkpoint = sink->mark();

  // Prefer context-aware overloads
  if constexpr (requires { rule.check(ctx, sink); }) {
    result = normalize(rule.check(ctx, sink));
  } else if constexpr (requires { rule.check(ctx); }) {
    result = normalize(rule.check(ctx));
  }

  // Fall back to the raw reflection
  else if constexpr (requires { rule.check(ctx.current, sink); }) {
    result = normalize(rule.check(ctx.current, sink));
  } else if constexpr (requires { rule.check(ctx.current); }) {
    result = normalize(rule.check(ctx.current));
  }

  else {
    constexpr auto ruleName = meta::displayStringOf(^^R);
    constexpr auto message =
        format::message("Unsupported Validation rule interface: ").append<ruleName.size()>(ruleName.data());
    static_assert(false, message);
  }

  if (sink and (not result and not sink->movedFrom(checkpoint)))
    sink->record(makeFinding(rule, ctx, result.status()));

  return result;
}

} // namespace Miracle::meta::rules

export namespace Miracle::meta::rules {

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

template <class F>
  requires(not Callable<F>)
[[nodiscard]] consteval auto predicate(F &&predicate) -> decltype(auto) {
  return PredicateRule{ValidationPredicate<F>{fwd!(predicate)}};
}

template <Callable F>
[[nodiscard]] consteval auto predicate(F &&callable) -> decltype(auto) {
  return PredicateRule{fwd!(callable)};
}

} // namespace Miracle::meta::rules
