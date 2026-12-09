export module Miracle.Format:Text;

import std;
import Miracle.Numeric;

/// Byte-level encoders shared by the compile-time Message and the runtime emitter. Nothing here allocates.
namespace Miracle::format {

/// Maximum number of decimal digits of a `u64`.
inline constexpr usize maxU64Digits = std::numeric_limits<u64>::digits10 + 1;
/// Longest escape spelling of one control byte (`\xNN`).
inline constexpr usize maxEscapeBytes = 4;

/// Bytes below this value are C0 controls.
inline constexpr unsigned char firstPrintableByte = 0x20;
/// The DEL control byte.
inline constexpr unsigned char deleteByte = 0x7F;
/// Width and mask of one hexadecimal digit.
inline constexpr unsigned nibbleBits = 4;
inline constexpr unsigned nibbleMask = 0x0F;

/// Owned decimal spelling of a `u64`.
using DecimalSpelling = std::inplace_vector<char, maxU64Digits>;
/// Owned escape spelling of one control byte.
using EscapeSpelling = std::inplace_vector<char, maxEscapeBytes>;

/// Returns the decimal digits of `value`. Zero yields one digit.
[[nodiscard]] constexpr auto encodeDecimal(const u64 value) -> DecimalSpelling {
  DecimalSpelling digits(maxU64Digits);
  const auto result = std::to_chars(std::to_address(digits.begin()), std::to_address(digits.end()), value);
  digits.resize(static_cast<usize>(std::distance(digits.data(), result.ptr)));
  return digits;
}

/// Returns true when `byte` is a C0 control or DEL and must be escaped inside single-line diagnostic fields.
[[nodiscard]] constexpr auto needsEscape(const unsigned char byte) noexcept -> bool {
  return byte < firstPrintableByte or byte == deleteByte;
}

/// Spells one control byte as `\n`, `\r`, `\t`, `\0` or uppercase `\xNN`.
[[nodiscard]] constexpr auto encodeEscape(const unsigned char byte) -> EscapeSpelling {
  using namespace std::string_view_literals;

  const std::string_view named = match (byte) -> std::string_view {
    case '\n' => R"(\n)"sv;
    case '\r' => R"(\r)"sv;
    case '\t' => R"(\t)"sv;
    case '\0' => R"(\0)"sv;
    case _ => ""sv;
  };
  if (not named.empty())
    return EscapeSpelling{std::from_range, named};

  constexpr std::string_view hexDigits = "0123456789ABCDEF";
  return EscapeSpelling{'\\', 'x', hexDigits.at(byte >> nibbleBits), hexDigits.at(byte & nibbleMask)};
}

} // namespace Miracle::format
