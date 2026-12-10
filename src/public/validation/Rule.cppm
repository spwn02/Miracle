export module Miracle.Validation:Rule;

import Miracle.Macros;

import :Selection;
import :Sink;
import :Check;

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
} or requires(const R &rule, const Info info, FindingSink &sink) {
  rules::normalize(rule.check(info, sink));
  rules::normalize(rule.check(info, std::nullopt));
} or requires(const R &rule, const meta::Info info) { rules::normalize(rule.check(info)); };

template <class P>
concept Policy = requires { P::rules(); } and Rule<decltype(P::rules())>;

template <class F>
concept Invocable = requires(F &&predicate, const ValidationContext &ctx) {
  rules::normalize(predicate(ctx));
} or requires(F &&predicate, const meta::Info info) { rules::normalize(predicate(info)); };

template <Invocable F>
struct ValidationPredicate final {
  [[no_unique_address]] F predicate;

  [[nodiscard]] consteval auto callable(const ValidationContext &ctx) const -> decltype(auto) {
    if constexpr (requires { predicate(ctx); }) {
      return std::invoke(predicate, ctx);
    } else {
      return std::invoke(predicate, ctx.current());
    }
  }
};

template <class P>
concept Callable = (requires(const P &predicate, const ValidationContext &ctx, FindingSink &sink) {
  rules::normalize(predicate.callable(ctx, sink));
  rules::normalize(predicate.callable(ctx, std::nullopt));
} or requires(const P &predicate, const ValidationContext &ctx) {
  rules::normalize(predicate.callable(ctx));
} or requires(const P &predicate, const Info info, FindingSink &sink) {
  rules::normalize(predicate.callable(info, sink));
  rules::normalize(predicate.callable(info, std::nullopt));
} or requires(const P &predicate, const meta::Info info) { rules::normalize(predicate.callable(info)); }) and not std::is_reference_v<P>;

namespace rules {

template <Rule R>
consteval auto adaptiveInvoke(const R &rule,
    const ValidationContext &ctx,
    std::optional<FindingSink &> sink = std::nullopt) -> ValidationCheck {
  ValidationCheck result{};
  // Start of this rule's subtree in post-order evidence; never a parent index.
  const usize mark = sink ? sink->mark() : 0;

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
              .field("rule", meta::displayStringOf(^^R))
              .note("`rule.check(ctx)` returns non normalizable type")
              .help("consider changing return type or provide `rules::normalize(T)` overload for `T`"));

      // Fall back to the raw reflection
      if constexpr (requires { normalize(rule.check(ctx.current(), sink)); }) {
        result = normalize(rule.check(ctx.current(), sink));
      } else if constexpr (requires { normalize(rule.check(ctx.current())); }) {
        result = normalize(rule.check(ctx.current()));
      }

      else {
        static_assert(false,
            format::message(Severity::Error, ValidationCode::UnsupportedRule)
                .context("Validation adaptive invocation")
                .field("rule", meta::displayStringOf(^^R))
                .help("Rule must accept either `ValidationContext` or `meta::info`"));
      }
    }
  } catch (const meta::exception &exception) {
    if (sink) {
      // Unadopted leaf: `close` passes it through or adopts it like any other evidence.
      Finding finding = makeFinding(rule, ctx, ValidationCode::UncaughtException, Severity::Error);
      finding.help = {meta::defineStaticString(std::string_view{exception.what()})};
      sink->record(finding);
    }
  }

  // Rules are user-extensible and may record nothing, one finding or several: satisfied rules discard their
  // subtree, failed ones are closed into exactly one root.
  if (sink) {
    if (result)
      sink->rollback(mark);
    else
      sink->close(mark,
          [&] -> Finding { return makeFinding(rule, ctx, statusToCode(result.status()), Severity::Error); });
  }

  return result;
}

template <Rule... R>
struct All final {
  [[no_unique_address]] std::tuple<R...> children{};

  consteval All(const R &...rules) noexcept
      : children(rules...) {
  }

  [[nodiscard]] consteval auto check(const ValidationContext &ctx,
      const std::optional<FindingSink &> sink = std::nullopt) const -> ValidationCheck {
    const usize parent = sink ? sink->mark() : 0;

    template for (const Rule auto &rule : children) {
      const ValidationCheck result = adaptiveInvoke(rule, ctx, sink);

      if (not result) {
        if (sink and not sink->movedFrom(parent))
          sink->record(makeFinding(rule, ctx, statusToCode(result.status()), Severity::Error));

        return result;
      }
    }

    if (sink)
      sink->rollback(parent);

    return ValidationStatus::Satisfied;
  }
};

template <Rule... R>
struct Any final {
  [[no_unique_address]] std::tuple<R...> children{};

  consteval Any(const R &...rules) noexcept
      : children(rules...) {
  }

  [[nodiscard]] consteval auto check(const ValidationContext &ctx,
      const std::optional<FindingSink &> sink = std::nullopt) const -> ValidationCheck {
    const usize parent = sink ? sink->mark() : 0;
    ValidationStatus status = ValidationStatus::Unsatisfied;

    template for (const Rule auto &rule : children) {
      const usize checkpoint = sink ? sink->mark() : 0;
      const ValidationCheck result = adaptiveInvoke(rule, ctx, sink);

      if (result) {
        // A satisfied alternative discards the evidence of every failed one before it.
        if (sink)
          sink->rollback(parent);

        return result;
      }

      if (sink and not sink->movedFrom(checkpoint))
        sink->record(makeFinding(rule, ctx, statusToCode(result.status()), Severity::Error));

      if (result.status() == ValidationStatus::InvalidDomain)
        status = ValidationStatus::InvalidDomain;
    }

    return status;
  }
};

template <Rule R>
struct Negate {
  [[no_unique_address]] R rule;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx,
      const std::optional<FindingSink &> sink = std::nullopt) const -> ValidationCheck {
    const usize parent = sink ? sink->mark() : 0;
    const ValidationCheck result = adaptiveInvoke(rule, ctx, sink);

    return match (result.status()) -> ValidationCheck {
      using enum ValidationStatus;

      // The child's own evidence was already discarded; the violation is the negation's.
      case Satisfied =>
        do {
          if (sink)
            sink->record(makeFinding(*this, ctx, ValidationCode::RuleUnsatisfied, Severity::Error));

          do_return Unsatisfied;
        };
      // The child's failure is the negation's success.
      case Unsatisfied =>
        do {
          if (sink)
            sink->rollback(parent);

          do_return Satisfied;
        };
      case InvalidDomain =>
        do {
          if (sink and not sink->movedFrom(parent))
            sink->record(makeFinding(rule, ctx, ValidationCode::InvalidDomain, Severity::Error));

          do_return InvalidDomain;
        };
    };
  }
};

template <Rule C, Rule R>
struct When {
  [[no_unique_address]] C condition;
  [[no_unique_address]] R requirement;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx,
      const std::optional<FindingSink &> sink = std::nullopt) const -> ValidationCheck {
    const usize parent = sink ? sink->mark() : 0;
    const ValidationCheck result = adaptiveInvoke(condition, ctx, sink);

    return match (result.status()) -> ValidationCheck {
      using enum ValidationStatus;

      case Satisfied =>
        do {
          const ValidationCheck required = adaptiveInvoke(requirement, ctx, sink);

          if (sink) {
            if (required)
              sink->rollback(parent);
            else if (not sink->movedFrom(parent))
              sink->record(makeFinding(requirement, ctx, statusToCode(required.status()), Severity::Error));
          }

          do_return required;
        };
      // An unmet condition skips the requirement; its failure is not a violation.
      case Unsatisfied =>
        do {
          if (sink)
            sink->rollback(parent);

          do_return Satisfied;
        };
      case InvalidDomain =>
        do {
          if (sink and not sink->movedFrom(parent))
            sink->record(makeFinding(condition, ctx, ValidationCode::InvalidDomain, Severity::Error));

          do_return result;
        };
    };
  }
};

template <Rule P, Rule R>
struct Guard {
  [[no_unique_address]] P predicate;
  [[no_unique_address]] R requirement;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx,
      const std::optional<FindingSink &> sink = std::nullopt) const -> ValidationCheck {
    const usize parent = sink ? sink->mark() : 0;
    const ValidationCheck result = adaptiveInvoke(predicate, ctx, sink);

    if (result) {
      const ValidationCheck required = adaptiveInvoke(requirement, ctx, sink);

      if (sink) {
        if (required)
          sink->rollback(parent);
        else if (not sink->movedFrom(parent))
          sink->record(makeFinding(requirement, ctx, statusToCode(required.status()), Severity::Error));
      }

      return required;
    }

    // A failed prerequisite puts the subject outside the domain: report it as `GuardFailure`, with the
    // prerequisite's own evidence as its cause.
    if (sink)
      sink->wrap(parent, makeFinding(*this, ctx, ValidationCode::GuardFailure, Severity::Error));

    return ValidationStatus::InvalidDomain;
  }
};

template <Selector S, Rule R>
struct Each {
  [[no_unique_address]] S selector;
  [[no_unique_address]] R requirement;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx,
      const std::optional<FindingSink &> sink = std::nullopt) const -> ValidationCheck {
    const Selection selection = selector.select(ctx);
    if (not selection)
      return ValidationStatus::InvalidDomain;

    const usize parent = sink ? sink->mark() : 0;

    for (const Info mem : *selection.entities) {
      const usize checkpoint = sink ? sink->mark() : 0;
      const ValidationCheck result = adaptiveInvoke(requirement, ctx.with(mem), sink);

      if (not result) {
        if (sink and not sink->movedFrom(checkpoint))
          sink->record(
              makeFinding(requirement, ctx.with(mem), statusToCode(result.status()), Severity::Error));

        return result;
      }
    }

    if (sink)
      sink->rollback(parent);

    return ValidationStatus::Satisfied;
  }
};

template <Selector S, Rule R>
struct Exists {
  [[no_unique_address]] S selector;
  [[no_unique_address]] R requirement;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx,
      const std::optional<FindingSink &> sink = std::nullopt) const -> ValidationCheck {
    const Selection selection = selector.select(ctx);
    if (not selection)
      return ValidationStatus::InvalidDomain;

    const usize parent = sink ? sink->mark() : 0;
    ValidationStatus status{ValidationStatus::Unsatisfied};

    for (const Info mem : *selection.entities) {
      const usize checkpoint = sink ? sink->mark() : 0;
      const ValidationCheck result = adaptiveInvoke(requirement, ctx.with(mem), sink);

      if (result) {
        if (sink)
          sink->rollback(parent);

        return result;
      }

      if (sink and not sink->movedFrom(checkpoint))
        sink->record(makeFinding(requirement, ctx.with(mem), statusToCode(result.status()), Severity::Error));

      if (result.status() == ValidationStatus::InvalidDomain)
        status = ValidationStatus::InvalidDomain;
    }

    return status;
  }
};

template <Callable F>
struct PredicateRule {
  [[no_unique_address]] F callable;

  [[nodiscard]] consteval auto check(const ValidationContext &ctx,
      const std::optional<FindingSink &> sink = std::nullopt) const {
    if constexpr (requires { normalize(callable.callable(ctx, sink)); }) {
      return normalize(callable.callable(ctx, sink));
    } else if constexpr (requires { normalize(callable.callable(ctx)); }) {
      return normalize(callable.callable(ctx));
    } else {
      static_assert(not(
                        requires { callable.callable(ctx, sink); } or requires { callable.callable(ctx); }),
          format::message(Severity::Error, ValidationCode::ConstraintFailed)
              .context("Predicate callable adaptive invocation")
              .field("callable", meta::displayStringOf(^^F))
              .note("`callable.callable(ctx)` returns non normalizable type")
              .help("consider changing return type or provide `rules::normalize(T)` overload for `T`"));

      // Fall back to the raw reflection
      if constexpr (requires { normalize(callable.callable(ctx.current(), sink)); }) {
        return normalize(callable.callable(ctx.current(), sink));
      } else if constexpr (requires { normalize(callable.callable(ctx.current())); }) {
        return normalize(callable.callable(ctx.current()));
      }

      else {
        static_assert(false,
            format::message(Severity::Error, ValidationCode::UnsupportedRule)
                .context("Predicate callable adaptive invocation")
                .field("callable", meta::displayStringOf(^^F))
                .help("Predicate callable must accept either `ValidationContext` or `meta::info`"));
      }
    }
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
