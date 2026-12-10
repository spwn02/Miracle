export module Miracle.Validation:Sink;

import Miracle.Meta;
import Miracle.Diagnostics;

import :Types;

namespace Miracle::meta {

inline constexpr usize noParent = std::numeric_limits<usize>::max();

} // namespace Miracle::meta

export namespace Miracle::meta {

// Compile-time-compatible, normalizd finding. Text references must have valid static backing before the
// snapshot is used at runtime.
struct Finding final {
  Severity severity{Severity::Error};
  DiagnosticCodeDescriptor code{};

  std::string_view ruleName;
  std::string_view subjectName;
  std::string_view summary;
  std::string_view help;

  usize parent{noParent};

  explicit consteval Finding() noexcept = default;
  explicit consteval Finding(Severity severity,
      DiagnosticCodeDescriptor code,
      std::string_view ruleName,
      std::string_view subjectName,
      std::optional<std::string_view> summary = std::nullopt,
      std::optional<std::string_view> help = std::nullopt,
      usize parent = noParent) noexcept
      : severity(severity)
      , code(code)
      , ruleName(meta::defineStaticString(ruleName))
      , subjectName(meta::defineStaticString(subjectName))
      , summary(summary ? meta::defineStaticString(*summary) : std::string_view{})
      , help(help ? meta::defineStaticString(*help) : std::string_view{})
      , parent(parent) {
  }
};

/// Compile-time materialization of one finding: heading with the rule's summary (or the code's canonical
/// message), `rule`/`subject` fields and optional help.
[[nodiscard]] consteval auto toMessage(const Finding &finding) -> format::Message {
  const std::string_view summary = finding.summary.empty() ? finding.code.canonicalMessage : finding.summary;
  const format::Message message =
      format::Message{
          finding.severity, finding.code.codeView(), format::Fragment{summary, format::Style{.bold = true}}}
          .field("rule", finding.ruleName)
          .field("subject", finding.subjectName);
  return finding.help.empty() ? message : message.help(finding.help);
}

template <class R, DiagnosticCode Code>
constexpr auto makeFinding(R rule,
    const ValidationContext &ctx,
    const Code code,
    const Severity severity,
    usize parent = noParent) -> Finding {
  if constexpr (requires {
                  { rule.explain(ctx, code) } -> std::same_as<Finding>;
                }) {
    Finding finding = rule.explain(ctx, code);
    finding.parent = parent;
    return finding;
  } else {
    constexpr Info refl = ^^R;
    std::string_view ruleName = match constexpr (meta::hasTemplateArguments(refl)) {
      case true => meta::displayStringOf(meta::templateOf(refl));
      case false => meta::displayStringOf(refl);
    };

    std::optional<std::string_view> summary{};
    if constexpr (requires { std::string_view{rule.summary}; }) {
      summary = std::string_view{rule.summary};
    }

    std::optional<std::string_view> help{};
    if constexpr (requires { std::string_view{rule.help}; }) {
      help = std::string_view{rule.help};
    }

    return Finding{
        severity,
        codeDescriptor(code),
        ruleName,
        meta::displayStringOf(ctx.current()),
        std::move(summary),
        std::move(help),
        parent,
    };
  }
}

class FindingSink final {
public:
  [[nodiscard]] constexpr auto mark() const noexcept -> usize {
    return errors_.size();
  }

  constexpr auto record(Finding finding) noexcept -> bool {
    try {
      if (finding.severity == Severity::Error)
        errors_.push_back(finding);
      else
        findings_.push_back(finding);
    } catch (const std::exception &) {
      return false;
    }

    return true;
  }

  [[nodiscard]] constexpr auto movedFrom(usize mark) const noexcept -> bool {
    return mark < errors_.size();
  }

  constexpr auto rollback(const usize mark) noexcept -> bool {
    if (movedFrom(mark)) {
      try {
        errors_.resize(mark);
        truncated_ = true;
      } catch (const std::exception &) {
        return false;
      }
    }

    return true;
  }

  [[nodiscard]] constexpr auto truncated() const noexcept -> bool {
    return truncated_;
  }

  /// Peristent backing representation.
  [[nodiscard]] consteval auto snapshot() const -> std::span<const Finding> {
    return std::define_static_array(std::views::concat(errors_, findings_));
  }

private:
  std::vector<Finding> errors_;
  std::vector<Finding> findings_;
  bool truncated_{};
};

} // namespace Miracle::meta
