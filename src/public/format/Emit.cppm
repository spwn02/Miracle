export module Miracle.Format:Emit;

import std;
import Miracle.Numeric;

import :Types;
import :Style;
import :Text;
import :Code;

export namespace Miracle::format {

/// Position inside the canonical diagnostic grammar. Sections only ever advance.
enum class Section : u8 {
  /// Ordinary text; no diagnostic grammar.
  Plain,
  /// The single `severity[code]: summary` line.
  Heading,
  /// The optional, at most one, ` --> context` line.
  Context,
  /// `= key: value` lines.
  Fields,
  /// `= note:` lines.
  Notes,
  /// `= help:` lines.
  Help,
};

/// What a single presentation event asks the emitter to write.
enum class EventKind : u8 { Text, Heading, Context, Field, Note, Help };

/// One immediate-consumption presentation command. Every view is read only during the `emit` call.
struct Event final {
  /// Event discriminator; unused members are ignored.
  EventKind kind{EventKind::Text};
  /// Text, summary, context, field value, note or help body.
  std::string_view text;
  /// Field key (`Field` only).
  std::string_view key;
  /// Style applied to `text`.
  Style style{};
  /// Replace C0/DEL bytes of untrusted runtime `text` by escape spellings (`Text` only; every other kind
  /// always escapes). Lets a renderer with its own layout reuse the one encoder.
  bool escape{};
  /// Severity (`Heading` only).
  Severity severity{Severity::Note};
  /// Code (`Heading` only).
  CodeView code{};
};

/// Outcome of `emit` and `finish`.
enum class WriteResult : u8 {
  /// The whole event was accepted by the sink.
  Written,
  /// The event violates the grammar; nothing was written and the state is unchanged.
  InvalidOrder,
  /// The sink refused bytes; the state is permanently failed and the output must be abandoned.
  SinkFailed,
};

/// Selects plain versus terminal-styled output.
struct RenderPolicy final {
  /// Plain presentation never emits ANSI.
  Presentation presentation{Presentation::Plain};
  /// `Never` never emits ANSI; `Always` and `Automatic` emit it for terminal presentation only.
  ColorMode color{ColorMode::Never};
};

/// Short-lived per-message renderer state owned by the caller. Cheap to copy; no hidden global state.
struct RenderState final {
  /// Rendering policy for this message.
  RenderPolicy policy{};
  /// Style the sink is currently under; default when no escape is outstanding.
  Style activeStyle{};
  /// Last completed section.
  Section section{Section::Plain};
  /// True once a heading was emitted.
  bool started{};
  /// Irreversible: set when the sink failed. Every later call returns `SinkFailed`.
  bool failed{};
};

/// A statically dispatched byte destination. Failure is reported by returning false.
template <class Sink>
concept TextSink = requires(Sink &sink, std::string_view text) {
  { sink.write(text) } -> std::same_as<bool>;
};

} // namespace Miracle::format

namespace Miracle::format {

/// Receives styled spans; shared by the ANSI byte encoder and the compile-time Message storage.
template <class Writer>
concept SpanWriter = requires(Writer &writer, std::string_view text, const Style &style) {
  { writer.put(text, style) } -> std::same_as<bool>;
};

/// Writes text with C0/DEL bytes replaced by escape spellings; every piece carries `style`.
template <SpanWriter Writer>
constexpr auto writeEscaped(Writer &writer, std::string_view text, const Style &style) -> bool {
  while (not text.empty()) {
    const auto *const found = std::ranges::find_if(
        text, [](const char byte) -> bool { return needsEscape(static_cast<unsigned char>(byte)); });
    const auto clean = static_cast<usize>(std::distance(text.begin(), found));
    if (clean != 0 and not writer.put(text.substr(0, clean), style))
      return false;
    if (clean == text.size())
      break;

    const EscapeSpelling spelling = encodeEscape(static_cast<unsigned char>(*found));
    if (not writer.put(std::string_view{spelling}, style))
      return false;
    text.remove_prefix(clean + 1);
  }
  return true;
}

/// Writes `value` left-padded with zeros to `minimumDigits`; never truncates.
template <SpanWriter Writer>
constexpr auto putPaddedDecimal(Writer &writer,
    const u64 value,
    const usize minimumDigits,
    const Style &style) -> bool {
  const DecimalSpelling digits = encodeDecimal(value);
  for (usize pad = digits.size(); pad < minimumDigits; ++pad) {
    if (not writer.put("0", style))
      return false;
  }
  return writer.put(std::string_view{digits}, style);
}

[[nodiscard]] constexpr auto sectionOf(const EventKind kind) noexcept -> Section {
  return match (kind) -> Section {
    using enum EventKind;

    case Text => Section::Plain;
    case Heading => Section::Heading;
    case Context => Section::Context;
    case Field => Section::Fields;
    case Note => Section::Notes;
    case Help => Section::Help;
    case _ => std::unreachable();
  };
}

/// Checks grammar ordering without touching any output or state.
[[nodiscard]] constexpr auto validate(const RenderState &state, const Event &event) noexcept -> WriteResult {
  if (state.failed)
    return WriteResult::SinkFailed;

  const bool allowed = match (event.kind) -> bool {
    using enum EventKind;

    case Text => not state.started and state.section == Section::Plain;
    case Heading => not state.started;
    case Context => state.started and state.section < Section::Context;
    case Field => state.started and state.section <= Section::Fields and not event.key.empty();
    case _ => state.started and state.section <= sectionOf(event.kind);
  };
  return allowed ? WriteResult::Written : WriteResult::InvalidOrder;
}

/// Writes `[prefix` + zero-padded number + `]`; nothing for an empty prefix. The one code encoder.
template <SpanWriter Writer>
constexpr auto writeCode(Writer &writer, const CodeView &code, const Style &style) -> bool {
  if (code.prefix.empty())
    return true;
  return writer.put("[", style) and writeEscaped(writer, code.prefix, style) and
         putPaddedDecimal(writer, code.numeric, code.minimumDigits, style) and writer.put("]", style);
}

/// Writes the single `severity[code]: summary` line.
template <SpanWriter Writer>
constexpr auto writeHeading(Writer &writer, const Event &event) -> bool {
  const Style severity = severityStyle(event.severity);
  return writer.put(severityName(event.severity), severity) and writeCode(writer, event.code, severity) and
         writer.put(": ", {}) and writeEscaped(writer, event.text, event.style) and writer.put("\n", {});
}

/// Label of a detail line, written after `= `.
struct DetailLabel final {
  std::string_view text;
  Style style;
};

/// Writes one line below the heading in the diagnostic renderer's gutter layout: ` --> context`, then a
/// `  |` guide before the first detail that follows a context, then `  = label: text` details.
template <SpanWriter Writer>
constexpr auto writeLine(Writer &writer, const Section previous, const Event &event) -> bool {
  if (event.kind == EventKind::Context) {
    return writer.put(" --> ", sourceStyle) and writeEscaped(writer, event.text, event.style) and
           writer.put("\n", {});
  }

  const bool guided = previous != Section::Context or
                      (writer.put("  ", {}) and writer.put("|", sourceStyle) and writer.put("\n", {}));

  const bool labelled = guided and writer.put("  ", {}) and
                        match (event.kind) -> bool {
                          case EventKind::Field =>
                            writer.put("= ", auxiliaryStyle) and writeEscaped(writer, event.key, auxiliaryStyle) and
                                writer.put(":", auxiliaryStyle);
                          case _ =>
                            do {
                              const auto [label, style] = match (event.kind) -> DetailLabel {
                                using enum EventKind;

                                case Note => DetailLabel{.text = "= note:", .style = auxiliaryStyle};
                                case Help => DetailLabel{.text = "= help:", .style = helpStyle};
                                case _ => std::unreachable();
                              };
                              do_return writer.put(label, style);
                            };
                        };
  return labelled and writer.put(" ", {}) and writeEscaped(writer, event.text, event.style) and
         writer.put("\n", {});
}

/// The one canonical layout algorithm. Header: `severity[code]: summary\n`; each item ends in exactly one LF;
/// text is escaped except for unescaped `Text` events.
template <SpanWriter Writer>
constexpr auto layout(Writer &writer, RenderState &state, const Event &event) -> WriteResult {
  if (const WriteResult order = validate(state, event); order != WriteResult::Written)
    return order;

  const bool written = match (event.kind) -> bool {
    using enum EventKind;

    case Text =>
      event.escape ? writeEscaped(writer, event.text, event.style) : writer.put(event.text, event.style);
    case Heading => writeHeading(writer, event);
    case _ => writeLine(writer, state.section, event);
  };
  if (not written) {
    state.failed = true;
    return WriteResult::SinkFailed;
  }

  if (event.kind != EventKind::Text) {
    state.started = true;
    state.section = sectionOf(event.kind);
  }
  return WriteResult::Written;
}

/// Returns every attribute and colour to the terminal default.
inline constexpr std::string_view resetSequence = "\x1b[0m";
/// Four attributes of four bytes each and two RGB colours of nineteen bytes each.
inline constexpr usize maxSgrBytes = (4 * 4) + (2 * 19);
/// SGR parameters introducing an extended foreground or background colour.
inline constexpr u8 foregroundParameter = 38;
inline constexpr u8 backgroundParameter = 48;

/// Owned SGR bytes selecting one complete style.
using SgrSequence = std::inplace_vector<char, maxSgrBytes>;

constexpr auto appendColor(SgrSequence &out, const TerminalColor &color, const u8 parameter) -> void {
  using namespace std::string_view_literals;
  if (color.kind == ColorKind::Default)
    return;

  out.append_range("\x1b["sv);
  out.append_range(encodeDecimal(parameter));
  if (color.kind == ColorKind::Indexed) {
    out.append_range(";5;"sv);
    out.append_range(encodeDecimal(color.index));
  } else {
    out.append_range(";2"sv);
    for (const u8 channel : {color.rgb.red, color.rgb.green, color.rgb.blue}) {
      out.push_back(';');
      out.append_range(encodeDecimal(channel));
    }
  }
  out.push_back('m');
}

/// Complete style as consecutive SGR sequences: bold 1, dim 2, italic 3, underline 4, foreground,
/// background.
[[nodiscard]] constexpr auto encodeSgr(const Style &style) -> SgrSequence {
  using namespace std::string_view_literals;
  const std::array attributes{std::pair{style.bold, "\x1b[1m"sv},
      std::pair{style.dim, "\x1b[2m"sv},
      std::pair{style.italic, "\x1b[3m"sv},
      std::pair{style.underline, "\x1b[4m"sv}};

  SgrSequence out;
  for (const auto &[enabled, sequence] : attributes) {
    if (enabled)
      out.append_range(sequence);
  }
  appendColor(out, style.foreground, foregroundParameter);
  appendColor(out, style.background, backgroundParameter);
  return out;
}

/// Encodes style transitions as SGR sequences around the sink's plain bytes. All state lives in
/// `RenderState`.
template <TextSink Sink>
class AnsiWriter final {
public:
  constexpr AnsiWriter(Sink &sink, RenderState &state) noexcept
      : sink_(std::addressof(sink))
      , state_(std::addressof(state))
      , ansi_(
            state.policy.presentation == Presentation::Terminal and state.policy.color != ColorMode::Never) {
  }

  constexpr auto put(const std::string_view text, const Style &style) -> bool {
    if (text.empty())
      return true;
    if (ansi_ and style != state_->activeStyle) {
      if (not finish())
        return false;
      if (style != Style{}) {
        const SgrSequence sequence = encodeSgr(style);
        if (not sink_->write(std::string_view{sequence}))
          return false;
      }
      state_->activeStyle = style;
    }
    return sink_->write(text);
  }

  /// Emits the reset when a non-default style is still active.
  constexpr auto finish() -> bool {
    if (state_->activeStyle == Style{})
      return true;
    if (not sink_->write(resetSequence))
      return false;
    state_->activeStyle = Style{};
    return true;
  }

private:
  Sink *sink_;
  RenderState *state_;
  bool ansi_;
};

} // namespace Miracle::format

export namespace Miracle::format {

/// Writes one event into `sink` using the shared grammar. Misordered events write nothing and leave `state`
/// untouched. A sink failure is irreversible. Not `noexcept`: sinks may allocate or throw.
template <TextSink Sink>
[[nodiscard]] constexpr auto emit(Sink &sink, RenderState &state, const Event &event) -> WriteResult {
  AnsiWriter<Sink> writer{sink, state};
  return layout(writer, state, event);
}

/// Resets outstanding ANSI styling. Adds no LF: every grammar line already ends in one.
template <TextSink Sink>
[[nodiscard]] constexpr auto finish(Sink &sink, RenderState &state) -> WriteResult {
  if (state.failed)
    return WriteResult::SinkFailed;
  AnsiWriter<Sink> writer{sink, state};
  if (not writer.finish()) {
    state.failed = true;
    return WriteResult::SinkFailed;
  }
  return WriteResult::Written;
}

} // namespace Miracle::format
