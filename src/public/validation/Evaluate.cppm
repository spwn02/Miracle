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

template <class T, Policy P>
[[nodiscard]] consteval auto check(std::meta::access_context access = std::meta::access_context::current())
    -> ValidationCheck {
  ValidationContext ctx{
      .root = ^^T,
      .current = ^^T,
      .access = access,
  };
  constexpr auto policy = P::rules();

  return rules::adaptiveInvoke(policy, ctx);
}

template <Policy P>
[[nodiscard]] consteval auto check(std::meta::info info,
    std::meta::access_context access = std::meta::access_context::current()) -> ValidationCheck {
  ValidationContext ctx{
      .root = info,
      .current = info,
      .access = access,
  };
  constexpr auto policy = P::rules();

  return rules::adaptiveInvoke(policy, ctx);
}

template <class T, Policy P>
[[nodiscard]] consteval auto valid(std::meta::access_context access = std::meta::access_context::current())
    -> bool {
  return static_cast<bool>(check<T, P>(access));
}

template <Policy P>
[[nodiscard]] consteval auto valid(std::meta::info info,
    std::meta::access_context access = std::meta::access_context::current()) -> bool {
  return static_cast<bool>(check<P>(info, access));
}

template <class T, Policy P>
struct ValidationSnapshot final {
  ValidationCheck snapshot;

  [[nodiscard]] constexpr auto describe() const noexcept -> std::optional<Diagnostic> {
    return snapshot.describe();
  }
};

template <class T, Policy P>
[[nodiscard]] consteval auto validationSnapshot(Access access = Access::current()) {
  return check<T, P>(access);
}

template <Policy P>
[[nodiscard]] consteval auto validationSnapshot(Info info, Access access = Access::current()) {
  return check<info, P>(info, access);
}

template <class T, Policy P>
[[nodiscard]] auto validate(ValidationSnapshot<T, P> snapshot = validationSnapshot<T, P>(),
    [[maybe_unused]] std::source_location location = std::source_location::current())
    -> std::optional<Diagnostic> {
  return snapshot.describe();
}

// template <Policy P>
// [[nodiscard]] auto validate(auto snapshot = validationSnapshot<P>(),
//     std::meta::access_context access = std::meta::access_context::current()) -> std::optional<Diagnostic> {
//   return check<P>(info, access).describe();
// }

// template <class T, Policy P>
// consteval auto require(Access access = Access::current()) -> void {
//   const ValidationCheck result = check<T, P>(access);
//   if (not result)
//     throw std::meta::exception{displayError<P>(^^T, result.describe()), ^^T};
// }
//
// template <Policy P>
// consteval auto require(Info info, Access access = Access::current()) -> void {
//   const ValidationCheck result = check<P>(info, access);
//   if (not result)
//     throw std::meta::exception{displayError<P>(info, result.describe()), info};
// }

} // namespace Miracle::meta
