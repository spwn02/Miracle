export module Miracle.Format:Code;

import std;
import Miracle.Numeric;

namespace Miracle::format {

/// Minimum digit width of a diagnostic code unless the producer asks otherwise.
inline constexpr usize defaultCodeDigits = 3;

} // namespace Miracle::format

export namespace Miracle::format {

/// Borrowed projection of a domain-owned diagnostic code: prefix, number and minimum digit width. It is not a
/// code registry; the producer of the code stays its authority.
struct CodeView final {
  /// Code prefix; an empty prefix omits the bracketed code altogether.
  std::string_view prefix;
  /// Numeric part, zero-padded on the left to `minimumDigits` and never truncated.
  u64 numeric{};
  /// Minimum number of decimal digits.
  usize minimumDigits{defaultCodeDigits};
};

/// Builds the code `<prefix><number>`, zero-padded to at least `minimumDigits`. Borrows `prefix`.
[[nodiscard]] constexpr auto code(const std::string_view prefix,
    const u64 number,
    const usize minimumDigits = defaultCodeDigits) noexcept -> CodeView {
  return CodeView{.prefix = prefix, .numeric = number, .minimumDigits = minimumDigits};
}

} // namespace Miracle::format
