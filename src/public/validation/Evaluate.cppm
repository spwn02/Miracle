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

// template <Policy P>
// [[nodiscard]] auto validate(auto snapshot = validationSnapshot<P>(),
//     Access access = Access::current()) -> std::optional<Diagnostic> {
//   return check<P>(info, access).describe();
// }

/// Aborts constant evaluation when `info` violates `P`. The uncaught `std::meta::exception` carries the
/// findings rendered through `format::Message`, which the compiler prints with its own location.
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
  throw std::meta::exception{text, info};
}

template <class T, Policy P>
consteval auto require(Access access = Access::current()) -> void {
  require<P>(^^T, access);
}

} // namespace Miracle::meta
