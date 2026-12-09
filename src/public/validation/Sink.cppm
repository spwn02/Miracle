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
  std::optional<std::string_view> summary;
  std::optional<std::string_view> help;

  usize parent{noParent};
};

template <class R, DiagnosticCode Code>
constexpr auto makeFinding(R rule, const ValidationContext &ctx, const Code code, const Severity severity)
    -> Finding {
  if constexpr (requires {
                  { rule.explain(ctx, code) } -> std::same_as<Finding>;
                }) {
    return rule.explain(ctx, code);
  } else {
    Finding finding{
        .severity = severity,
        .code = codeDescriptor(code),
    };

    {
      constexpr Info refl = ^^R;
      if constexpr (meta::hasTemplateArguments(refl)) {
        finding.ruleName = meta::displayStringOf(meta::templateOf(refl));
      } else {
        finding.ruleName = meta::displayStringOf(refl);
      }
    }

    finding.subjectName = meta::displayStringOf(ctx.current);

    if constexpr (requires {
                    { rule.summary } -> std::convertible_to<std::string_view>;
                  }) {
      finding.summary = std::string_view{rule.summary};
    }

    if constexpr (requires {
                    { rule.help } -> std::convertible_to<std::string_view>;
                  }) {
      finding.help = std::string_view{rule.help};
    }

    return finding;
  }
}

class FindingSink final {
public:
  [[nodiscard]] constexpr auto mark() const noexcept -> usize {
    return findings_.size();
  }

  constexpr auto record(Finding finding) noexcept -> bool {
    try {
      findings_.push_back(finding);
    } catch (const std::exception &) {
      return false;
    }

    return true;
  }

  [[nodiscard]] constexpr auto movedFrom(usize mark) const noexcept -> bool {
    return mark < findings_.size();
  }

  constexpr auto rollback(const usize mark) noexcept -> bool {
    if (movedFrom(mark)) {
      try {
        findings_.resize(mark);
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

  // Peristent backing representation.
  [[nodiscard]] consteval auto snapshot() const;

private:
  std::vector<Finding> findings_;
  bool truncated_{};
};

class ValidationCheck final {
public:
  constexpr ValidationCheck() noexcept = default;
  constexpr ValidationCheck(ValidationStatus status) noexcept
      : status_(status) {
  }

  [[nodiscard]] constexpr auto status() const noexcept -> ValidationStatus {
    return status_;
  }

  [[nodiscard]] constexpr explicit operator bool() const noexcept {
    return status_ == ValidationStatus::Satisfied;
  }

  [[nodiscard]] constexpr auto stability() const noexcept -> ValidationStability;

  [[nodiscard]] constexpr auto describe() const noexcept -> std::optional<Diagnostic> {
    if (diagnostic_) {
      // return Diagnostic::error(diagnostic_->findings[0].code);
    }
    return std::nullopt;
  }

private:
  ValidationStatus status_{ValidationStatus::InvalidDomain};
  std::optional<FindingSink> diagnostic_;
};

} // namespace Miracle::meta
