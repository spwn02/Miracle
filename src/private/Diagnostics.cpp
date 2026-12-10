module Miracle.Diagnostics;

namespace Miracle {

namespace {

using format::Style;
using format::TerminalColor;

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)
constexpr Style sourceStyle{.foreground = TerminalColor::indexed(12), .bold = true};
constexpr Style auxiliaryStyle{.foreground = TerminalColor::indexed(14), .bold = true};
constexpr Style helpStyle{.foreground = TerminalColor::indexed(10), .bold = true};
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)

/// Byte destination over a standard stream, adapting it to Format's `TextSink` protocol.
class StreamSink final {
public:
  explicit StreamSink(std::ostream &output) noexcept
      : output_(output) {
  }

  auto write(const StringView text) -> bool {
    output_.get().write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(output_.get());
  }

private:
  std::reference_wrapper<std::ostream> output_;
};

[[nodiscard]] constexpr auto spanMarker(SpanRole role) noexcept -> char {
  return role == SpanRole::Primary ? '^' : '-';
}

[[nodiscard]] constexpr auto spanStyle(SpanRole role, Severity severity) noexcept -> Style {
  return role == SpanRole::Primary ? format::severityStyle(severity) : auxiliaryStyle;
}

[[nodiscard]] auto displayPath(std::source_location location) -> String {
  const char *fileName = location.file_name();
  if (fileName == nullptr or *fileName == '\0') {
    return {};
  }

  const Path file{fileName};
  if (not file.is_absolute()) {
    return file.generic_string();
  }

  std::error_code error;
  const Path cwd = std::filesystem::current_path(error);
  if (error) {
    return file.generic_string();
  }

  const Path relative = file.lexically_relative(cwd);
  if (relative.empty()) {
    return file.generic_string();
  }

  const Path::iterator first = relative.begin();
  if (first != relative.end() and *first == Path{".."}) {
    return file.generic_string();
  }

  return relative.generic_string();
}

[[nodiscard]] auto semanticName(std::contracts::evaluation_semantic semantic) -> StringView {
  using Semantic = std::contracts::evaluation_semantic;
  switch (semantic) {
    case Semantic::enforce: return "enforce";
    case Semantic::observe: return "observe";
    case Semantic::ignore: return "ignore";
    case Semantic::quick_enforce: return "quick_enforce";
  }
  return "unknown";
}

[[nodiscard]] auto detectionName(std::contracts::detection_mode mode) -> StringView {
  using Mode = std::contracts::detection_mode;
  switch (mode) {
    case Mode::predicate_false: return "predicate_false";
    case Mode::evaluation_exception: return "evaluation_exception";
  }
  return "unspecified";
}

/// The final standard spells the accessor `detection_mode()`; the earlier P2900 revision shipped by libstdc++ 16 calls
/// it `mode()`. Both denote the same value.
template <class Violation>
[[nodiscard]] auto detectionOf(const Violation &violation) noexcept -> std::contracts::detection_mode {
  if constexpr (requires { violation.detection_mode(); }) {
    return violation.detection_mode();
  } else {
    return violation.mode();
  }
}

class DiagnosticRenderer final {
public:
  DiagnosticRenderer(std::ostream &output, RenderOptions options)
      : sink_(output)
      , state_{.policy = {.presentation = options.presentation, .color = options.color}}
      , options_(options) {
  }

  auto render(const Diagnostic &diagnostic) -> void {
    renderOne(diagnostic, 0, false);
    renderCauses(diagnostic);
    // Console style must be back to default after every diagnostic tree.
    auto _ = format::finish(sink_, state_);
  }

private:
  struct TraversalFrame final {
    const Diagnostic *parent{};
    usize nextChild{};
    usize depth{};
  };

  /// Writes `text` under `style`; the shared writer owns SGR encoding and plain/terminal suppression.
  auto put(const StringView text, const Style &style = {}) -> void {
    auto _ = format::emit(sink_, state_, format::Event{.kind = format::EventKind::Text, .text = text, .style = style});
  }

  /// Untrusted runtime text (messages, notes, labels, paths, source): control bytes are escaped, never emitted raw.
  auto putText(const StringView text, const Style &style = {}) -> void {
    auto _ = format::emit(
        sink_, state_, format::Event{.kind = format::EventKind::Text, .text = text, .style = style, .escape = true});
  }

  auto putNumber(const u64 value, const Style &style = {}) -> void {
    put(std::to_string(value), style);
  }

  /// Column width of `text` once escaped; measured by running the one encoder into a scratch string.
  [[nodiscard]] static auto escapedWidth(const StringView text) -> usize {
    struct Scratch final {
      usize size{};
      auto write(const StringView bytes) -> bool {
        size += bytes.size();
        return true;
      }
    } scratch;
    format::RenderState state{};
    auto _ = format::emit(
        scratch, state, format::Event{.kind = format::EventKind::Text, .text = text, .escape = true});
    return scratch.size;
  }

  auto indent(usize depth) -> void {
    put(String(depth * 2, ' '));
  }

  /// Switch-style gutter: everything below the heading aligns on the column of the snippet line numbers.
  struct Gutter final {
    usize depth{};
    usize width{1};
  };

  [[nodiscard]] static auto decimalWidth(u64 value) -> usize {
    return std::to_string(value).size();
  }

  /// Line number shown for the selected line: the span location's line plus the newlines skipped before it.
  [[nodiscard]] static auto snippetLine(const DiagnosticSpan &span, usize lineStart) -> u64 {
    const StringView prefix = span.source().substr(0, lineStart);
    return span.location().line() + static_cast<u64>(std::ranges::count(prefix, '\n'));
  }

  [[nodiscard]] auto gutterOf(const Diagnostic &diagnostic, usize depth) const -> Gutter {
    Gutter gutter{.depth = depth};
    if (options_.source != SourceMode::Snippet) {
      return gutter;
    }
    for (const DiagnosticSpan &span : diagnostic.spans()) {
      if (not span.source().empty()) {
        const usize begin = span.selection() ? std::min(span.selection()->begin, span.source().size()) : 0;
        gutter.width = std::max(gutter.width, decimalWidth(snippetLine(span, begin)));
      }
    }
    return gutter;
  }

  /// `<pad> --> `
  auto putArrow(const Gutter &gutter) -> void {
    indent(gutter.depth);
    put(String(gutter.width - 1, ' '));
    put(" --> ", sourceStyle);
  }

  /// `<pad> | `
  auto putMarker(const Gutter &gutter) -> void {
    indent(gutter.depth);
    put(String(gutter.width + 1, ' '));
    put("| ", sourceStyle);
  }

  /// `<pad> |` on its own line.
  auto putGuide(const Gutter &gutter) -> void {
    indent(gutter.depth);
    put(String(gutter.width + 1, ' '));
    put("|", sourceStyle);
    put("\n");
  }

  /// `<number> | `
  auto putNumbered(const Gutter &gutter, u64 number) -> void {
    indent(gutter.depth);
    const String digits = std::to_string(number);
    put(String(gutter.width - std::min(gutter.width, digits.size()), ' '));
    put(digits, sourceStyle);
    put(" | ", sourceStyle);
  }

  /// `<pad> = <label>`; the `=` shares the label's style.
  auto putDetail(const Gutter &gutter, const StringView label, const Style &style) -> void {
    indent(gutter.depth);
    put(String(gutter.width + 1, ' '));
    put(String{"= "} + String{label}, style);
  }

  auto renderHeader(const Diagnostic &diagnostic, usize depth) -> void {
    indent(depth);
    // The shared grammar writes `severity[code]: summary` and escapes the summary. It is a heading, so it runs on
    // a state of its own; the surrounding text stays on the renderer's plain-text state.
    format::RenderState heading{.policy = state_.policy};
    auto _ = format::emit(sink_,
        heading,
        format::Event{.kind = format::EventKind::Heading,
            .text = diagnostic.messageText(),
            .severity = diagnostic.severity(),
            .code = diagnostic.code().codeView()});
    _ = format::finish(sink_, heading);
  }

  /// Returns whether a line was written.
  auto renderLocation(std::source_location location, const Gutter &gutter) -> bool {
    if (options_.source == SourceMode::None) {
      return false;
    }
    putArrow(gutter);
    putText(displayPath(location));
    put(":");
    putNumber(location.line());
    put(":");
    putNumber(location.column());
    put("\n");
    return true;
  }

  auto renderSnippet(const DiagnosticSpan &span, Severity severity, const Gutter &gutter) -> void {
    const StringView source = span.source();
    if (source.empty()) {
      return;
    }

    usize begin{};
    usize end{};
    if (const auto selection = span.selection()) {
      begin = std::min(selection->begin, source.size());
      end = std::min(selection->end, source.size());
      if (end < begin) {
        std::swap(begin, end);
      }
    }

    const usize lineStart = [&] -> usize {
      if (begin == 0) {
        return usize{};
      }
      const usize previous = source.rfind('\n', begin - 1);
      return previous == StringView::npos ? usize{} : previous + 1;
    }();
    const usize lineEndFound = source.find('\n', begin);
    const usize lineEnd = lineEndFound == StringView::npos ? source.size() : lineEndFound;
    const StringView line = source.substr(lineStart, lineEnd - lineStart);

    putGuide(gutter);
    putNumbered(gutter, snippetLine(span, lineStart));
    putText(line);
    put("\n");

    const Style marker = spanStyle(span.spanRole(), severity);
    if (span.selection()) {
      const usize markerBegin = std::min(begin, lineEnd) - lineStart;
      const usize markerEnd = std::min(std::max(end, begin + 1UZ), lineEnd) - lineStart;
      putMarker(gutter);
      put(String(escapedWidth(line.substr(0, markerBegin)), ' '));
      const usize markerLength =
          std::max(1UZ, markerEnd > markerBegin ? escapedWidth(line.substr(markerBegin, markerEnd - markerBegin)) : 1);
      put(String(markerLength, spanMarker(span.spanRole())), marker);
      if (not span.labelText().empty()) {
        put(" ", marker);
        putText(span.labelText(), marker);
      }
      put("\n");
    } else if (not span.labelText().empty()) {
      putMarker(gutter);
      putText(span.labelText(), marker);
      put("\n");
    }
  }

  /// Returns whether any line was written.
  auto renderSpans(const Diagnostic &diagnostic, const Gutter &gutter) -> bool {
    bool written{};
    for (const DiagnosticSpan &span : diagnostic.spans()) {
      written = renderLocation(span.location(), gutter) or written;
      if (options_.source == SourceMode::Snippet) {
        renderSnippet(span, diagnostic.severity(), gutter);
      }
    }
    return written;
  }

  auto renderLabelled(const StringView label, const Style &style, const String &text, const Gutter &gutter)
      -> void {
    putDetail(gutter, label, style);
    put(" ");
    putText(text);
    put("\n");
  }

  [[nodiscard]] auto hasDetails(const Diagnostic &diagnostic) const -> bool {
    return not diagnostic.notes().empty() or not diagnostic.helpMessages().empty() or
           (options_.detail != DetailMode::Compact and diagnostic.stacktrace()) or
           options_.detail == DetailMode::Full;
  }

  auto renderNotes(const Diagnostic &diagnostic, const Gutter &gutter) -> void {
    for (const String &note : diagnostic.notes()) {
      renderLabelled("note:", auxiliaryStyle, note, gutter);
    }
    for (const String &help : diagnostic.helpMessages()) {
      renderLabelled("help:", helpStyle, help, gutter);
    }
  }

  auto renderTrace(const Diagnostic &diagnostic, const Gutter &gutter) -> void {
    if (options_.detail == DetailMode::Compact or not diagnostic.stacktrace()) {
      return;
    }
    putDetail(gutter, "stacktrace:", auxiliaryStyle);
    put("\n");
    std::istringstream input{std::to_string(*diagnostic.stacktrace())};
    String line;
    while (std::getline(input, line)) {
      indent(gutter.depth);
      put(String(gutter.width + 3, ' '));
      putText(line);
      put("\n");
    }
  }

  auto renderMetadata(const Diagnostic &diagnostic, const Gutter &gutter) -> void {
    if (options_.detail != DetailMode::Full) {
      return;
    }
    putDetail(gutter, "diagnostic:", auxiliaryStyle);
    put(" ");
    putText(diagnostic.code().domain);
    put("::");
    putText(diagnostic.code().enumerator);
    put(" (");
    putNumber(diagnostic.code().numeric);
    put(")\n");
  }

  auto renderOne(const Diagnostic &diagnostic, usize depth, bool cause) -> void {
    if (cause) {
      indent(depth);
      put("caused by:", auxiliaryStyle);
      put("\n");
      ++depth;
    }
    renderHeader(diagnostic, depth);
    const Gutter gutter = gutterOf(diagnostic, depth);
    // Explicit spans are the authoritative source anchors. Rendering the diagnostic construction location as
    // well would duplicate the path and often point at the builder call rather than the highlighted source.
    const bool located = diagnostic.spans().empty() ? renderLocation(diagnostic.location(), gutter)
                                                    : renderSpans(diagnostic, gutter);
    if (located and hasDetails(diagnostic)) {
      putGuide(gutter);
    }
    renderNotes(diagnostic, gutter);
    renderTrace(diagnostic, gutter);
    renderMetadata(diagnostic, gutter);
  }

  auto renderCauses(const Diagnostic &root) -> void {
    if (root.causes().empty()) {
      return;
    }

    // Parent/index frames implement preorder DFS. Only one frame per active ancestor is retained, so
    // traversal is O(n) time, O(depth) auxiliary storage, and consumes no native call-stack recursion.
    Vec<TraversalFrame> stack;
    stack.push_back(TraversalFrame{.parent = &root, .nextChild = 0, .depth = 0});

    while (not stack.empty()) {
      auto &frame = stack.back();
      if (frame.nextChild >= frame.parent->causes().size()) {
        stack.pop_back();
        continue;
      }

      const Diagnostic &child = frame.parent->causes().at(frame.nextChild++);
      const usize childDepth = frame.depth + 1;
      renderOne(child, childDepth - 1, true);
      if (not child.causes().empty()) {
        stack.push_back(TraversalFrame{.parent = &child, .nextChild = 0, .depth = childDepth});
      }
    }
  }

  StreamSink sink_;
  format::RenderState state_;
  RenderOptions options_;
};

[[nodiscard]] auto contractCode(std::contracts::assertion_kind kind) -> ContractCode {
  using Kind = std::contracts::assertion_kind;
  switch (kind) {
    case Kind::pre: return ContractCode::Precondition;
    case Kind::post: return ContractCode::Postcondition;
    case Kind::assert: return ContractCode::Assertion;
  }
  return ContractCode::Assertion;
}

} // namespace

[[nodiscard]] auto render(const Diagnostic &diagnostic, RenderOptions options) -> String {
  std::ostringstream output;
  DiagnosticRenderer renderer{output, options};
  renderer.render(diagnostic);
  return output.str();
}

auto render(const Diagnostic &diagnostic, std::ostream &output, RenderOptions options) -> void {
  DiagnosticRenderer renderer{output, options};
  renderer.render(diagnostic);
}

[[nodiscard]] auto diagnose(const std::contracts::contract_violation &violation) -> Diagnostic {
  auto diagnostic = Diagnostic::error(contractCode(violation.kind()), violation.location());
  if (const char *comment = violation.comment(); comment != nullptr) {
    const StringView commentText{comment};
    if (not commentText.empty()) {
      diagnostic = std::move(diagnostic).message(String{commentText});
    }
  }

  diagnostic = std::move(diagnostic)
                   .note(std::format("semantic: {}", semanticName(violation.semantic())))
                   .note(std::format("detection: {}", detectionName(detectionOf(violation))))
                   .note(std::format("terminating: {}", violation.is_terminating() ? "true" : "false"));
  return diagnostic;
}

} // namespace Miracle
