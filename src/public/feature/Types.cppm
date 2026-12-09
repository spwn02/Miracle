export module Miracle.Feature:Types;

import std;

import Miracle.Format;
import Miracle.Numeric;
import Miracle.StaticString;

namespace Miracle::feature {

/// Feature diagnostics live in the module-owned `FEA` domain. Codes 1-6 mirror `ResolutionError`; 7 is a
/// disabled feature, 8 a duplicate build-feature name and 9-12 descriptor option misuse. Codes 1-7 carry a
/// computed summary at the call site; the rest use their canonical message. `None` is never reported: the
/// compiler evaluates a `static_assert` message even for a passing condition.
enum class[[ = diagnostics::prefix("FEA"), = diagnostics::align(3) ]] FeatureCode : u8 {
  None = 0,
  DuplicateFeature = 1,
  MissingFeature = 2,
  MissingBuildFeature = 3,
  MissingCapability = 4,
  DependencyCycle = 5,
  Conflict = 6,
  FeatureDisabled = 7,
  DuplicateBuildFeature[[= diagnostics::message("BuildFeatureSet cannot contain duplicate feature names")]] =
      8,
  DuplicateDescriptionOption[
      [= diagnostics::message("A Feature may contain at most one description option")]] = 9,
  DuplicateVersionOption[[= diagnostics::message("A Feature may contain at most one version option")]] = 10,
  BuildAndSemantic[[= diagnostics::message("A Feature cannot be both build and semantic")]] = 11,
  DuplicateDefaultEnabled[[= diagnostics::message("A Feature may contain defaultEnabled at most once")]] = 12,
};

/// Feature diagnostic with the code's canonical message.
[[nodiscard]] consteval auto diagnostic(const FeatureCode code) -> format::Message {
  return format::message(Severity::Error, code).context("Miracle::feature");
}

/// As above, for a computed summary that keeps the style of its fragment.
[[nodiscard]] consteval auto diagnostic(const FeatureCode code, const format::Fragment summary)
    -> format::Message {
  return format::message(Severity::Error, code, summary).context("Miracle::feature");
}

} // namespace Miracle::feature

export namespace Miracle::feature {

/// Option categories used by the generic descriptor factory.
///
/// The category is public so third-party metadata options can participate in `Descriptor` without
/// specialization hooks. Ordinary callers normally use the semantic descriptor queries instead of inspecting
/// option categories.
enum class OptionKind : u8 {
  /// Human-facing descriptor description.
  Description,
  /// Semantic version metadata.
  Version,
  /// Build-selectable feature-kind marker.
  Build,
  /// Local semantic feature-kind marker.
  Semantic,
  /// Default-selection marker.
  DefaultEnabled,
  /// Required transitive dependency.
  Dependency,
  /// Non-enabling optional dependency metadata.
  OptionalDependency,
  /// Mutually incompatible feature relation.
  Conflict,
  /// Transitively implied feature relation.
  Implication,
  /// Toolchain/build capability requirement.
  Capability,
  /// Descriptive group membership.
  Group,
  /// Third-party metadata preserved but not interpreted by Miracle.
  Custom,
};

} // namespace Miracle::feature

namespace Miracle::feature {

/// Appends text to a structural static string whose capacity is already known to be sufficient by the
/// caller's compile-time bound.
template <usize Capacity>
constexpr auto append(StaticString<Capacity> &target, std::string_view text) noexcept -> void {
  for (const char value : text) {
    target.storage[target.length++] = value;
  }
  target.storage[target.length] = '\0';
}

/// Appends one character to a structural static string.
template <usize Capacity>
constexpr auto append(StaticString<Capacity> &target, char value) noexcept -> void {
  target.storage[target.length++] = value;
  target.storage[target.length] = '\0';
}

/// Appends an unsigned integer without allocation.
template <usize Capacity>
constexpr auto append(StaticString<Capacity> &target, usize value) noexcept -> void {
  std::array<char, std::numeric_limits<usize>::digits10 + 2> digits{};
  usize count{};

  // NOLINTBEGIN
  do {
    digits[count++] = static_cast<char>('0' + value % 10);
    value /= 10;
  } while (value != 0);
  // NOLINTEND

  while (count != 0) {
    append(target, digits[--count]); // NOLINT
  }
}

/// Returns whether two compile-time names contain the same active code units.
template <class Left, class Right>
constexpr auto sameName(const Left &left, const Right &right) noexcept -> bool {
  return left.view() == right.view();
}

/// Returns the number of options in `Options...` whose category is `Kind`.
template <OptionKind Kind, class... Options>
inline constexpr usize optionCount = (usize{} + ... + (Options::kind == Kind ? usize{1} : usize{0}));

/// Selects the first description option without imposing a fixed capacity.
template <class... Options>
struct DescriptionSelector;

// NOLINTBEGIN(readability-identifier-naming)
template <>
struct DescriptionSelector<> final {
  static constexpr std::string_view value{};
};

template <class First, class... Rest>
struct DescriptionSelector<First, Rest...> final {
  static constexpr std::string_view value = do -> std::string_view {
    if constexpr (First::kind == OptionKind::Description) {
      do_return First::value;
    } else {
      do_return DescriptionSelector<Rest...>::value;
    }
  };
};
// NOLINTEND(readability-identifier-naming)

/// Invokes `function` for every option in `Options...` matching `Kind`.
template <OptionKind Kind, class... Options, class Function>
constexpr auto forEachOption(Function &&function) -> void {
  auto &&callback = std::forward<Function>(function);

  (
      [&] -> void {
        if constexpr (Options::kind == Kind) {
          std::invoke(callback, Options{});
        }
      }(),
      ...);
}

/// Computes a deterministic FNV-1a hash for build/set identity diagnostics,
constexpr auto hashName(u64 seed, std::string_view name) noexcept -> u64 {
  u64 value = seed;
  for (const char codeUnit : name) {
    value ^= static_cast<u64>(static_cast<unsigned char>(codeUnit));
    value *= 1099511628211ULL; // NOLINT(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)
  }
  return value;
}

} // namespace Miracle::feature
