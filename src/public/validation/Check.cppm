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

  /// Whether some evidence was dropped (e.g. a failed allocation); the status is unaffected.
  [[nodiscard]] constexpr auto truncated() const noexcept -> bool {
    return truncated_;
  }

  /// Collected findings in post-order: children before their parent, the single root last.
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

  [[nodiscard]] auto describe(std::source_location location = std::source_location::current()) const
      -> std::optional<Diagnostic> {
    if (findings_.empty())
      return std::nullopt;

    struct Built {
      usize parent{};
      Diagnostic diagnostic;
    };

    std::vector<Built> stack;
    stack.reserve(findings_.size());

    for (usize index = 0; index < findings_.size(); ++index) {
      Diagnostic node = materialize(findings_[index], location);

      // Direct children of `index` are exactly the top entries whose parent is `index`.
      auto first = stack.end();

      while (first != stack.begin() and std::prev(first)->parent == index)
        --first;

      for (Built &child : std::ranges::subrange{first, stack.end()})
        node = std::move(node).cause(std::move(child.diagnostic)); // keeps recording order

      stack.erase(first, stack.end());

      stack.push_back({.parent = findings_[index].parent, .diagnostic = std::move(node)});
    }
    // The adoption rule leaves exactly one root.
    Diagnostic root = std::move(stack.back().diagnostic);
    if (truncated_)
      root = std::move(root).note("some findings were omitted; the report is incomplete");
    return root;
  }

private:
  ValidationStatus status_{ValidationStatus::InvalidDomain};
  std::span<const Finding> findings_;
  bool truncated_{};

  [[nodiscard]] static auto materialize(const Finding &finding, std::source_location location) -> Diagnostic {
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
