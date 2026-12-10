export module Miracle.Validation:Evaluate;

import :Rule;

export namespace Miracle::meta {

enum class CycleHandling : u8 {
  Reject,
  FailRequirement,
  AssumeSatisfied,
};

struct ValidationConfig final {
  // NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)
  usize maxFindings{16};
  usize maxDepth{64};
  usize maxRuleVisits{4096};
  usize maxTraceEvents{128};
  // NOLINTEND(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)
  CycleHandling cycles{CycleHandling::Reject};
  bool includeAdvisories{};
  bool trace{};
};

template <Policy P>
[[nodiscard]] consteval auto check(const Info info, const Access access = Access::current())
    -> ValidationCheck {
  const ValidationContext ctx{info, access};
  constexpr auto policy = P::rules();

  FindingSink sink{};
  const usize checkpoint = sink.mark();

  const ValidationCheck result = rules::adaptiveInvoke(policy, ctx, sink).status();
  if (result and sink.movedFrom(checkpoint)) {
    sink.rollback(checkpoint);
  } else if (not result and not sink.movedFrom(checkpoint)) {
    sink.record(makeFinding(policy, ctx, statusToCode(result.status()), Severity::Error));
  }

  return ValidationCheck{result.status(), sink.snapshot(), sink.truncated()};
}

template <class T, Policy P>
[[nodiscard]] consteval auto check(const Access access = Access::current()) -> ValidationCheck {
  return check<P>(^^T, access);
}

template <Policy P>
[[nodiscard]] consteval auto valid(const Info info, const Access access = Access::current()) -> bool {
  const ValidationContext ctx{info, access};
  constexpr auto policy = P::rules();

  return static_cast<bool>(rules::adaptiveInvoke(policy, ctx));
}

template <class T, Policy P>
[[nodiscard]] consteval auto valid(const Access access = Access::current()) -> bool {
  return valid<P>(^^T, access);
}

template <class T, Policy P>
class ValidationSnapshot final {
public:
  explicit constexpr ValidationSnapshot(ValidationCheck snapshot) noexcept
      : snapshot_(snapshot) {};

  [[nodiscard]] constexpr auto get() const noexcept -> ValidationCheck {
    return snapshot_;
  }

private:
  ValidationCheck snapshot_;
};

template <class T, Policy P>
[[nodiscard]] consteval auto validationSnapshot(const Access access = Access::current())
    -> ValidationSnapshot<T, P> {
  return ValidationSnapshot<T, P>{check<T, P>(access)};
}

template <class T, Policy P>
[[nodiscard]] auto validate(const ValidationSnapshot<T, P> snapshot = validationSnapshot<T, P>(),
    const std::source_location location = std::source_location::current()) -> std::optional<Diagnostic> {
  return snapshot.get().describe(location);
}

/// Thrown by `require` when a subject violates a policy. Uncaught, it aborts constant evaluation and the
/// compiler prints `what()`; caught, it exposes the failed check and its findings.
class ValidationError final : public std::exception {
public:
  constexpr ValidationError(ValidationCheck check, Info subject, std::string_view text) noexcept
      : check_(check)
      , subject_(subject)
      , text_(text) {
  }

  /// Findings rendered through `format::Message`; NUL-terminated static storage.
  [[nodiscard]] constexpr auto what() const noexcept -> const char * override {
    return text_.data();
  }

  /// The failed check, including its findings.
  [[nodiscard]] constexpr auto check() const noexcept -> ValidationCheck {
    return check_;
  }

  /// The entity that failed validation.
  [[nodiscard]] constexpr auto subject() const noexcept -> Info {
    return subject_;
  }

  /// Same text as `what()`, with its size.
  [[nodiscard]] constexpr auto message() const noexcept -> std::string_view {
    return text_;
  }

private:
  ValidationCheck check_;
  Info subject_;
  std::string_view text_;
};

/// Aborts constant evaluation with a `ValidationError` when `info` violates `P`.
template <Policy P>
consteval auto require(Info info, Access access = Access::current()) -> void {
  const ValidationCheck result = check<P>(info, access);
  if (result)
    return;

  const std::string_view text = result.findings().empty()
                                    ? format::message(Severity::Error, ValidationCode::RequirementFailed)
                                          .field("policy", meta::displayStringOf(^^P))
                                          .field("subject", meta::displayStringOf(info))
                                          .view()
                                    : result.message();
  throw ValidationError{result, info, text};
}

template <class T, Policy P>
consteval auto require(Access access = Access::current()) -> void {
  require<P>(^^T, access);
}

/// Makes the program ill-formed through `static_assert` when `info` violates `P`; unlike `require`, the
/// failure cannot be caught. The access context is a template argument, so it cannot capture the caller's
/// context by default: it defaults to public members only (`Access::unprivileged()`). Pass
/// `Access::current()` explicitly to validate with the caller's access.
template <Info info, Policy P, Access access = Access::unprivileged()>
consteval auto mandate() -> void {
  constexpr ValidationCheck result = check<P>(info, access);
  // This compiler evaluates the message even when the condition holds, so a passing check renders nothing.
  constexpr std::string_view message = do {
    if constexpr (result)
      do_return std::string_view{};

    if constexpr (not result.findings().empty())
      do_return result.message();

    do_return format::message(Severity::Error, ValidationCode::RequirementFailed)
        .field("policy", meta::displayStringOf(^^P))
        .field("subject", meta::displayStringOf(info))
        .view();
  };
  static_assert(static_cast<bool>(result), message);
}

template <class T, Policy P, Access access = Access::unprivileged()>
consteval auto mandate() -> void {
  mandate<^^T, P, access>();
}

} // namespace Miracle::meta
