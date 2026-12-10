export module Miracle.Format:Style;

import std;
import Miracle.Numeric;
import Miracle.Color;

import :Types;

export namespace Miracle::format {

/// Controls the kind of colour representation used in formatted output.
enum class ColorKind : u8 {
  /// Use the default colour representation for the current platform.
  Default,
  /// Use ANSI escape sequences for colour representation.
  Indexed,
  /// Use RGB escape sequences for colour representation.
  Rgb,
};

/// Represents a colour in a terminal or formatted output context.
struct TerminalColor final {
  /// The kind of colour representation used.
  ColorKind kind{ColorKind::Default};
  /// The index of the colour in the terminal's colour palette (0-255).
  u8 index{};
  /// The RGB value of the colour, used when kind is ColorKind::Rgb.
  Color rgb{};

  /// Returns the default terminal colour representation.
  [[nodiscard]] static constexpr auto defaultColor() noexcept -> TerminalColor {
    return TerminalColor{.kind = ColorKind::Default};
  }

  /// Returns an indexed terminal colour representation using the specified index (0-255).
  [[nodiscard]] static constexpr auto indexed(const u8 index) noexcept -> TerminalColor {
    return TerminalColor{.kind = ColorKind::Indexed, .index = index};
  }

  /// Returns a true colour terminal representation using the specified RGB value.
  [[nodiscard]] static constexpr auto trueColor(const Color color) noexcept -> TerminalColor {
    return TerminalColor{.kind = ColorKind::Rgb, .rgb = color};
  }

  constexpr auto operator<=>(const TerminalColor &) const noexcept -> std::strong_ordering = default;
};

/// Represents a text style in a terminal or formatted output context.
struct Style final {
  /// The foreground colour of the text.
  TerminalColor foreground{};
  /// The background colour of the text.
  TerminalColor background{};
  /// Whether the text is bold.
  bool bold{};
  /// Whether the text is dimmed.
  bool dim{};
  /// Whether the text is italicized.
  bool italic{};
  /// Whether the text is underlined.
  bool underline{};

  constexpr auto operator<=>(const Style &) const noexcept -> std::strong_ordering = default;
};

} // namespace Miracle::format

namespace Miracle::format {

/// Indices of the bright half of the 16-colour terminal palette used for severities.
inline constexpr u8 brightBlack = 8;
inline constexpr u8 brightRed = 9;
inline constexpr u8 brightYellow = 11;
inline constexpr u8 brightGreen = 10;
inline constexpr u8 brightBlue = 12;
inline constexpr u8 brightCyan = 14;

} // namespace Miracle::format

export namespace Miracle::format {

/// Returns the style associated with the specified diagnostic severity.
[[nodiscard]] constexpr auto severityStyle(const Severity severity) noexcept -> Style {
  return match (severity) -> Style {
    using enum Severity;

    case Debug => Style{.foreground = TerminalColor::indexed(brightBlack), .dim = true};
    case Note => Style{.foreground = TerminalColor::indexed(brightCyan), .bold = true};
    case Warning => Style{.foreground = TerminalColor::indexed(brightYellow), .bold = true};
    case Error => Style{.foreground = TerminalColor::indexed(brightRed), .bold = true};
    case _ => std::unreachable();
  };
}

/// Location arrow and source gutter (`-->`, `|`).
inline constexpr Style sourceStyle{.foreground = TerminalColor::indexed(brightBlue), .bold = true};
/// Detail labels (`= note:`, `= key:`, `caused by:`).
inline constexpr Style auxiliaryStyle{.foreground = TerminalColor::indexed(brightCyan), .bold = true};
/// The `= help:` label.
inline constexpr Style helpStyle{.foreground = TerminalColor::indexed(brightGreen), .bold = true};

} // namespace Miracle::format
