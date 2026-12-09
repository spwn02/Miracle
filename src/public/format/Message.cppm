export module Miracle.Format:Message;

import std;
import Miracle.Numeric;

import :Types;
import :Style;
import :Fragment;
import :Code;
import :Text;
import :Emit;

namespace Miracle::format {

/// Deliberately not `constexpr`: reaching it during constant evaluation rejects a message that violates the
/// diagnostic grammar, and the compiler names this function.
[[noreturn]] inline auto formatOrderViolated() noexcept -> void {
  std::abort();
}

/// Integers with a decimal spelling: at most 64 bits wide, neither `bool` nor a character type.
template <class T>
concept DecimalInteger =
    std::integral<T> and sizeof(T) <= sizeof(u64) and not std::same_as<T, bool> and
    not std::same_as<T, char> and not std::same_as<T, wchar_t> and not std::same_as<T, char8_t> and
    not std::same_as<T, char16_t> and not std::same_as<T, char32_t>;

} // namespace Miracle::format

export namespace Miracle::format {

/// Half-open byte range `[begin, end)` of a message with an associated style. Ranges are ordered,
/// non-overlapping, never empty and measured in bytes.
struct StyleSpan final {
  /// First styled byte.
  usize begin{};
  /// One past the last styled byte.
  usize end{};
  /// Style of the range.
  Style style{};

  constexpr auto operator<=>(const StyleSpan &) const noexcept -> std::strong_ordering = default;
};

} // namespace Miracle::format

namespace Miracle::format {

/// Span writer accumulating a message under construction, so the compile-time path runs the same layout code
/// as the sink path.
struct MessageBuilder final {
  std::string text;
  std::vector<StyleSpan> runs;

  constexpr auto put(const std::string_view bytes, const Style &style) -> bool {
    if (bytes.empty())
      return true;
    const usize begin = text.size();
    text += bytes;

    if (style == Style{})
      return true;
    if (not runs.empty() and runs.back().end == begin and runs.back().style == style)
      runs.back().end = text.size();
    else
      runs.push_back(StyleSpan{.begin = begin, .end = text.size(), .style = style});
    return true;
  }
};

} // namespace Miracle::format

export namespace Miracle::format {

/// Immutable compile-time message: plain text plus style ranges, both in static storage. Extending a message
/// returns a new value and leaves the original unchanged. A message that starts with a heading is a
/// diagnostic: `section` records the last completed section and the grammar can only advance. A violation is
/// a compile error.
///
/// The members are public so the type stays structural, usable as a reflection annotation value; treat them
/// as read-only and use `view()`, `data()` and `styles()`.
struct Message final {
  /// Plain text, NUL-terminated at its size; interior NULs are legal.
  std::string_view content;
  /// Style ranges.
  std::span<const StyleSpan> runs;
  /// Last completed section; `Plain` for ordinary text.
  Section section{Section::Plain};

  /// Ordinary text from C text.
  consteval Message(const char *text) {
    apply(Event{.kind = EventKind::Text, .text = text});
  }

  /// Diagnostic heading from a severity, a code and a summary rendered bold.
  consteval Message(const Severity severity, const CodeView code, const char *summary)
      : Message(severity, code, Fragment{summary, Style{.bold = true}}) {
  }

  /// Diagnostic heading from a severity, a code and a styled summary.
  consteval Message(const Severity severity, const CodeView code, const Fragment summary) {
    apply(Event{.kind = EventKind::Heading,
        .text = summary.view(),
        .style = summary.style(),
        .severity = severity,
        .code = code});
  }

  /// Returns the number of bytes.
  [[nodiscard]] constexpr auto size() const noexcept -> usize {
    return content.size();
  }

  /// Returns the plain text, NUL-terminated at `size()`. Never contains ANSI.
  [[nodiscard]] constexpr auto data() const noexcept -> const char * {
    return content.data();
  }

  /// Returns the plain text. Never contains ANSI.
  [[nodiscard]] constexpr auto view() const noexcept -> std::string_view {
    return content;
  }

  /// Returns the style ranges.
  [[nodiscard]] constexpr auto styles() const noexcept -> std::span<const StyleSpan> {
    return runs;
  }

  /// Appends text byte-for-byte; an empty or default-styled fragment adds no style range.
  [[nodiscard]] consteval auto append(const Fragment text) const -> Message {
    return extended(Event{.kind = EventKind::Text, .text = text.view(), .style = text.style()});
  }

  /// Appends the decimal spelling of an integer.
  template <DecimalInteger Integer>
  [[nodiscard]] consteval auto append(const Integer number) const -> Message {
    std::array<char, maxU64Digits + 1> spelling{};
    const auto result =
        std::to_chars(std::to_address(spelling.begin()), std::to_address(spelling.end()), number);
    return extended(Event{.kind = EventKind::Text, .text = std::string_view{spelling.data(), result.ptr}});
  }

  /// Adds the single `--> context` line, directly after the heading.
  [[nodiscard]] consteval auto context(const Fragment text) const -> Message {
    return extended(Event{.kind = EventKind::Context, .text = text.view(), .style = text.style()});
  }

  /// Adds a `key: value` line. The key must be non-empty and is never styled.
  [[nodiscard]] consteval auto field(const Fragment key, const Fragment value) const -> Message {
    return extended(
        Event{.kind = EventKind::Field, .text = value.view(), .key = key.view(), .style = value.style()});
  }

  /// Adds a `= note:` line.
  [[nodiscard]] consteval auto note(const Fragment text) const -> Message {
    return extended(Event{.kind = EventKind::Note, .text = text.view(), .style = text.style()});
  }

  /// Adds a `= help:` line.
  [[nodiscard]] consteval auto help(const Fragment text) const -> Message {
    return extended(Event{.kind = EventKind::Help, .text = text.view(), .style = text.style()});
  }

private:
  /// Runs `event` through the shared layout from this message's grammar position and promotes the result.
  consteval auto apply(const Event &event) -> void {
    MessageBuilder builder{.text = std::string{content}, .runs = {std::from_range, runs}};
    RenderState state{.section = section, .started = section != Section::Plain};
    if (layout(builder, state, event) != WriteResult::Written)
      formatOrderViolated();

    content = promote(builder.text);
    runs = std::define_static_array(builder.runs);
    section = state.section;
  }

  [[nodiscard]] consteval auto extended(const Event &event) const -> Message {
    Message result{*this};
    result.apply(event);
    return result;
  }
};

/// Constructs an ordinary message from C text.
[[nodiscard]] consteval auto message(const char *text) -> Message {
  return Message{text};
}

/// Constructs a diagnostic message from a severity, a code and a summary rendered bold.
[[nodiscard]] consteval auto message(const Severity severity, const CodeView code, const char *summary)
    -> Message {
  return Message{severity, code, summary};
}

/// Constructs a diagnostic message from a severity, a code and a styled summary.
[[nodiscard]] consteval auto message(const Severity severity, const CodeView code, const Fragment summary)
    -> Message {
  return Message{severity, code, summary};
}

} // namespace Miracle::format
