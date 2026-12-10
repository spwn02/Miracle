export module Miracle.Diagnostics;

import std;
import Miracle.Numeric;
import Miracle.Types;
export import Miracle.Format;

export namespace Miracle {

/// Half-open byte/code-unit selection into explicitly supplied snippet text.
struct SourceRange final {
  /// Inclusive selection start offset.
  usize begin{};
  /// Exclusive selection end offset.
  usize end{};
};

/// Visual role of a diagnostic source span.
enum class SpanRole : u8 {
  /// Principal source selection associated with the diagnostic.
  Primary,
  /// Supporting source selection.
  Secondary,
};

/// Move-only source snippet and selection attached to a diagnostic.
///
/// The renderer never reads `source_location::file_name()`; snippet text must be supplied explicitly through
/// this value. Builder methods consume an rvalue to preserve construction-time mutation semantics.
class DiagnosticSpan final {
public:
  /// Creates a span over explicitly supplied snippet text.
  constexpr explicit DiagnosticSpan(String source,
      std::source_location location = std::source_location::current()) noexcept
      : source_(std::move(source))
      , location_(location) {
  }

  constexpr ~DiagnosticSpan() noexcept = default;

  DiagnosticSpan(const DiagnosticSpan &) = delete ("DiagnosticSpan is move-only");
  auto operator=(const DiagnosticSpan &) -> DiagnosticSpan & = delete ("DiagnosticSpan is move-only");
  constexpr DiagnosticSpan(DiagnosticSpan &&) noexcept = default;
  constexpr auto operator=(DiagnosticSpan &&) noexcept -> DiagnosticSpan & = default;

  /// Replaces the source location associated with this span while building it.
  [[nodiscard]] constexpr auto at(this DiagnosticSpan &&self, std::source_location location) noexcept
      -> DiagnosticSpan {
    self.location_ = location;
    return std::move(self);
  }

  /// Selects a half-open source range; rendering clamps both endpoints safely.
  [[nodiscard]] constexpr auto select(this DiagnosticSpan &&self, SourceRange selection) noexcept
      -> DiagnosticSpan {
    self.selection_ = selection;
    return std::move(self);
  }

  /// Attaches a human-facing label to this span.
  [[nodiscard]] constexpr auto label(this DiagnosticSpan &&self, String label) noexcept -> DiagnosticSpan {
    self.label_ = std::move(label);
    return std::move(self);
  }

  /// Sets whether this is a primary or secondary span.
  [[nodiscard]] constexpr auto role(this DiagnosticSpan &&self, SpanRole role) noexcept -> DiagnosticSpan {
    self.role_ = role;
    return std::move(self);
  }

  /// Returns the explicitly supplied source snippet.
  [[nodiscard]] constexpr auto source() const noexcept -> StringView {
    return source_;
  }
  /// Returns the location metadata associated with this span.
  [[nodiscard]] constexpr auto location() const noexcept -> std::source_location {
    return location_;
  }
  /// Returns the optional source selection.
  [[nodiscard]] constexpr auto selection() const noexcept -> Option<SourceRange> {
    return selection_;
  }
  /// Returns this span's optional label text.
  [[nodiscard]] constexpr auto labelText() const noexcept -> StringView {
    return label_;
  }
  /// Returns this span's rendering role.
  [[nodiscard]] constexpr auto spanRole() const noexcept -> SpanRole {
    return role_;
  }

private:
  String source_;
  std::source_location location_;
  Option<SourceRange> selection_;
  String label_;
  SpanRole role_{SpanRole::Primary};
};

/// Move-only structured diagnostic with owned runtime presentation data.
///
/// Construction starts from an enum-backed severity factory. Rvalue-only builders attach occurence-specific
/// context without exposing mutable public state after construction.
class Diagnostic final {
public:
  constexpr ~Diagnostic() noexcept = default;

  Diagnostic(const Diagnostic &) = delete ("Diagnostic is move-only");
  auto operator=(const Diagnostic &) -> Diagnostic & = delete ("Diagnostic is move-only");
  constexpr Diagnostic(Diagnostic &&) noexcept = default;
  constexpr auto operator=(Diagnostic &&) noexcept -> Diagnostic & = default;

  /// Creates a debug diagnostic using the code's canonical message.
  template <DiagnosticCode Code>
  [[nodiscard]] static constexpr auto debug(Code code,
      std::source_location location = std::source_location::current()) noexcept -> Diagnostic {
    return Diagnostic{Severity::Debug, codeDescriptor(code), location};
  }

  /// Creates a note diagnostic using the code's canonical message.
  template <DiagnosticCode Code>
  [[nodiscard]] static constexpr auto note(Code code,
      std::source_location location = std::source_location::current()) noexcept -> Diagnostic {
    return Diagnostic{Severity::Note, codeDescriptor(code), location};
  }

  /// Creates a warning diagnostic using the code's canonical message.
  template <DiagnosticCode Code>
  [[nodiscard]] static constexpr auto warning(Code code,
      std::source_location location = std::source_location::current()) noexcept -> Diagnostic {
    return Diagnostic{Severity::Warning, codeDescriptor(code), location};
  }

  /// Creates an error diagnostic using the code's canonical message.
  template <DiagnosticCode Code>
  [[nodiscard]] static constexpr auto error(Code code,
      std::source_location location = std::source_location::current()) noexcept -> Diagnostic {
    return Diagnostic{Severity::Error, codeDescriptor(code), location};
  }

  /// Creates a diagnostic using the code descriptor and severity.
  [[nodiscard]] static constexpr auto fromCode(Severity severity,
      DiagnosticCodeDescriptor code,
      std::source_location location = std::source_location::current()) -> Diagnostic {
    return Diagnostic{severity, code, location};
  }

  /// Overrides the canonical code message for this specific occurence.
  [[nodiscard]] constexpr auto message(this Diagnostic &&self, String message) noexcept -> Diagnostic {
    self.message_ = std::move(message);
    return std::move(self);
  }

  /// Replaces the diagnostic's primary source location.
  [[nodiscard]] constexpr auto at(this Diagnostic &&self, std::source_location location) noexcept
      -> Diagnostic {
    self.location_ = location;
    return std::move(self);
  }

  /// Appends a structured source span.
  [[nodiscard]] constexpr auto span(this Diagnostic &&self, DiagnosticSpan span) -> Diagnostic {
    self.spans_.push_back(std::move(span));
    return std::move(self);
  }

  /// Appends contextual note text.
  [[nodiscard]] constexpr auto note(this Diagnostic &&self, String note) -> Diagnostic {
    self.notes_.push_back(std::move(note));
    return std::move(self);
  }

  /// Appends actionable help text.
  [[nodiscard]] constexpr auto help(this Diagnostic &&self, String help) -> Diagnostic {
    self.help_.push_back(std::move(help));
    return std::move(self);
  }

  /// Appends a causal child diagnostic.
  [[nodiscard]] constexpr auto cause(this Diagnostic &&self, Diagnostic cause) -> Diagnostic {
    self.causes_.push_back(std::move(cause));
    return std::move(self);
  }

  /// Attaches a captured stacktrace.
  [[nodiscard]] constexpr auto trace(this Diagnostic &&self, std::stacktrace trace) noexcept -> Diagnostic {
    self.trace_ = std::move(trace);
    return std::move(self);
  }

  /// Returns the diagnostic severity.
  [[nodiscard]] constexpr auto severity() const noexcept -> Severity {
    return severity_;
  }
  /// Returns the normalized runtime code descriptor.
  [[nodiscard]] constexpr auto code() const noexcept -> const DiagnosticCodeDescriptor & {
    return code_;
  }
  /// Returns the occurence message after any override.
  [[nodiscard]] constexpr auto messageText() const noexcept -> StringView {
    return message_;
  }
  /// Returns the diagnostic's primary location metadata.
  [[nodiscard]] constexpr auto location() const noexcept -> std::source_location {
    return location_;
  }
  /// Returns attached source spans in insertion order.
  [[nodiscard]] constexpr auto spans() const noexcept -> const Vec<DiagnosticSpan> & {
    return spans_;
  }
  /// Returns contextual notes in insertion order.
  [[nodiscard]] constexpr auto notes() const noexcept -> const Vec<String> & {
    return notes_;
  }
  /// Returns help messages in insertion order.
  [[nodiscard]] constexpr auto helpMessages() const noexcept -> const Vec<String> & {
    return help_;
  }
  /// Returns causal child diagnostics in insertion order.
  [[nodiscard]] constexpr auto causes() const noexcept -> const Vec<Diagnostic> & {
    return causes_;
  }
  /// Returns the optional captured stacktrace.
  [[nodiscard]] constexpr auto stacktrace() const noexcept -> const Option<std::stacktrace> & {
    return trace_;
  }

private:
  constexpr Diagnostic(Severity severity, DiagnosticCodeDescriptor code, std::source_location location)
      : severity_(severity)
      , code_(code)
      , message_(code_.canonicalMessage)
      , location_(location) {
  }

  Severity severity_;
  DiagnosticCodeDescriptor code_;
  String message_;
  std::source_location location_;
  Vec<DiagnosticSpan> spans_;
  Vec<String> notes_;
  Vec<String> help_;
  Vec<Diagnostic> causes_;
  Option<std::stacktrace> trace_;
};

/// Controls how source-location and explicit snippet data are rendered.
enum class SourceMode : u8 {
  /// Suppress source information.
  None,
  /// Render source-location metadata only.
  Location,
  /// Render locations and explicitly supplied snippet text.
  Snippet,
};

/// Controls optional diagnostic metadata and stacktrace detail.
enum class DetailMode : u8 {
  /// Emit the concise diagnostic tree without traces or metadata.
  Compact,
  /// Include stacktraces when present.
  Normal,
  /// Include stacktraces and normalized code metadata.
  Full,
};

/// Rendering policy shared by string and stream output.
struct RenderOptions final {
  /// ANSI colour policy.
  ColorMode color{ColorMode::Automatic};
  /// Source-location/snippet policy.
  SourceMode source{SourceMode::Snippet};
  /// Optional-detail policy.
  DetailMode detail{DetailMode::Normal};
  /// Plain versus terminal presentation policy.
  Presentation presentation{Presentation::Terminal};
};

/// Renders a diagnostic into an owned string.
[[nodiscard]] auto render(const Diagnostic &diagnostic, RenderOptions options = {}) -> String;
/// Renders a diagnostic directly into an output stream.
auto render(const Diagnostic &diagnostic, std::ostream &output, RenderOptions options = {}) -> void;

/// Stable diagnostic codes used by the standardized contracts adapter.
enum class[[ = diagnostics::prefix("CTR"), = diagnostics::align(3) ]] ContractCode : u8 {
  /// Precondition contract violation.
  Precondition = 1,
  /// Postcondition contract violation.
  Postcondition = 2,
  /// Assertion/manual/C-assert or unknown contract violation.
  Assertion = 3,
};

/// Adapts a standardized contract violation into Miracle's diagnostic model.
[[nodiscard]] auto diagnose(const std::contracts::contract_violation &violation) -> Diagnostic;

} // namespace Miracle
