export module Miracle.Format:Fragment;

import std;
import Miracle.Numeric;

import :Style;

namespace Miracle::format {

/// Copies `bytes` into static storage. The result keeps interior NULs and is NUL-terminated at `size()`.
[[nodiscard]] consteval auto promote(const std::string_view bytes) -> std::string_view {
  return std::string_view{std::define_static_string(bytes), bytes.size()};
}

} // namespace Miracle::format

export namespace Miracle::format {

/// Compile-time text with one `Style`. The bytes live in static storage, so a fragment never dangles. Embeds
/// no ANSI; `data()` and `view()` are plain text.
///
/// The members are public so the type stays structural; treat them as read-only and use the accessors.
struct Fragment final {
  /// Owned bytes.
  std::string_view bytes;
  /// Style of the whole fragment.
  Style appearance;

  /// Copies C text: the bytes before the first NUL.
  consteval Fragment(const char *text, const Style style = {})
      : bytes(promote(text))
      , appearance(style) {
  }

  /// Copies exactly the bytes of `text`, including embedded NULs.
  consteval Fragment(const std::string_view text, const Style style = {})
      : bytes(promote(text))
      , appearance(style) {
  }

  /// Copies exactly the bytes of `text`, including embedded NULs.
  consteval Fragment(const std::span<const char> text, const Style style = {})
      : Fragment(std::string_view{text.data(), text.size()}, style) {
  }

  /// Returns the number of owned bytes.
  [[nodiscard]] constexpr auto size() const noexcept -> usize {
    return bytes.size();
  }

  /// Returns the owned bytes, NUL-terminated at `size()`.
  [[nodiscard]] constexpr auto data() const noexcept -> const char * {
    return bytes.data();
  }

  /// Returns the owned bytes.
  [[nodiscard]] constexpr auto view() const noexcept -> std::string_view {
    return bytes;
  }

  /// Returns the style associated with the whole fragment.
  [[nodiscard]] constexpr auto style() const noexcept -> const Style & {
    return appearance;
  }
};

/// Constructs a fragment from C text: the bytes before the first NUL.
[[nodiscard]] consteval auto fragment(const char *text, const Style style = {}) -> Fragment {
  return Fragment{text, style};
}

/// Constructs a fragment from exactly the bytes of `text`, including embedded NULs.
[[nodiscard]] consteval auto fragment(const std::span<const char> text, const Style style = {}) -> Fragment {
  return Fragment{text, style};
}

/// Clarity alias for `fragment(text, style)`.
[[nodiscard]] consteval auto styled(const char *text, const Style style) -> Fragment {
  return Fragment{text, style};
}

} // namespace Miracle::format
