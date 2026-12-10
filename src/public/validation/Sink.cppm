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
      , parent(parent) {
    if (summary) {
      summary = meta::defineStaticString(*summary);
    }

    if (help) {
      help = meta::defineStaticString(*help);
    }
  }
};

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
    if constexpr (requires {
                    { rule.summary } -> std::convertible_to<std::string_view>;
                  }) {
      summary = meta::defineStaticString(std::string_view{rule.summary});
    }

    std::optional<std::string_view> help{};
    if constexpr (requires {
                    { rule.help } -> std::convertible_to<std::string_view>;
                  }) {
      help = meta::defineStaticString(std::string_view{rule.help});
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

  [[nodiscard]] constexpr auto describe() const noexcept -> std::optional<Diagnostic> {
    if (findings_.size() > 1) {
      // return Diagnostic::error(diagnostic_->findings[0].code);
    }
    return std::nullopt;
  }

private:
  ValidationStatus status_{ValidationStatus::InvalidDomain};
  std::span<const Finding> findings_;
  bool truncated_{};
};

} // namespace Miracle::meta
