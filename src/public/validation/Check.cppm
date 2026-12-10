export module Miracle.Validation:Check;

import :Sink;

export namespace Miracle::meta {

class ValidationCheck final {
public:
  constexpr ValidationCheck() noexcept = default;

  constexpr ValidationCheck(ValidationStatus status) noexcept
      : status_(status) {
  }

  constexpr ValidationCheck(ValidationStatus status,
      std::span<const Finding> findings,
      bool truncated) noexcept
      : status_(status)
      , findings_(findings)
      , truncated_(truncated) {
  }

  [[nodiscard]] constexpr auto status() const noexcept -> ValidationStatus {
    return status_;
  }

  [[nodiscard]] constexpr explicit operator bool() const noexcept {
    return status_ == ValidationStatus::Satisfied;
  }

  [[nodiscard]] constexpr auto stability() const noexcept -> ValidationStability;

  /// Collected findings in snapshot order (errors first).
  [[nodiscard]] constexpr auto findings() const noexcept -> std::span<const Finding> {
    return findings_;
  }

  /// Plain-text rendering of every finding, one message after another; empty when nothing was collected.
  [[nodiscard]] consteval auto message() const -> std::string_view {
    std::string text;
    for (const Finding &finding : findings_) {
      if (not text.empty())
        text.push_back('\n');
      text.append(toMessage(finding).view());
    }
    return meta::defineStaticString(text);
  }

  [[nodiscard]] constexpr auto describe(std::source_location location = std::source_location::current()) const
      -> std::optional<Diagnostic> {
    if (findings_.size() > 0) {
      Diagnostic diagnostic = generateDiagnostics(findings_.front(), location);

      for (const Finding &finding : findings_ | std::views::drop(1)) {
        diagnostic = std::move(diagnostic).cause(generateDiagnostics(finding, location));
      }
      return diagnostic;
    }
    return std::nullopt;
  }

private:
  ValidationStatus status_{ValidationStatus::InvalidDomain};
  std::span<const Finding> findings_;
  bool truncated_{};

  [[nodiscard]] static constexpr auto generateDiagnostics(const Finding &finding,
      std::source_location location) -> Diagnostic {
    Diagnostic diagnostic = Diagnostic::fromCode(finding.severity, finding.code, location);

    diagnostic = std::move(diagnostic).note(std::format("rule: {}", finding.ruleName));
    diagnostic = std::move(diagnostic).note(std::format("subject: {}", finding.subjectName));

    if (not finding.summary.empty())
      diagnostic = std::move(diagnostic).message(std::string{finding.summary});

    if (not finding.help.empty())
      diagnostic = std::move(diagnostic).help(std::string{finding.help});

    return diagnostic;
  }
};

} // namespace Miracle::meta
