export module Miracle.Validation:Sink;

import Miracle.Meta;
import Miracle.Diagnostics;

import :Types;

export namespace Miracle::meta {

// Compile-time-compatible, normalizd finding. Text references must have valid static backing before the
// snapshot is used at runtime.
struct Finding final {
  ValidationStatus status{};
  ValidationCode code{};

  std::string_view ruleName;
  std::string_view subjectName;
  std::optional<std::string_view> summary;
  std::optional<std::string_view> help;

  usize parent{};
};

template <class R>
constexpr auto makeFinding(R rule, const ValidationContext &ctx, const ValidationStatus status) noexcept
    -> Finding {
  if constexpr (requires {
                  { rule.explain(ctx, status) } -> std::same_as<Finding>;
                }) {
    return rule.explain(ctx, status);
  } else {
    ValidationCode code = statusToCode(status);
    Finding finding{
        .status = status,
        .code = code,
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

struct FindingSink final {
  std::vector<Finding> findings;
  bool truncated{};

  [[nodiscard]] constexpr auto mark() const noexcept -> usize {
    return findings.size();
  }

  constexpr auto record(Finding finding) noexcept -> bool {
    try {
      findings.push_back(finding);
    } catch (const std::exception &) {
      return false;
    }

    return true;
  }

  [[nodiscard]] constexpr auto movedFrom(usize mark) const noexcept -> bool {
    return mark < findings.size();
  }

  constexpr auto rollback(const usize mark) noexcept -> bool {
    if (movedFrom(mark)) {
      try {
        findings.resize(mark);
      } catch (const std::exception &) {
        return false;
      }
    }

    return true;
  }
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
      return Diagnostic::error(diagnostic_->findings[0].code);
    }
    return std::nullopt;
  }

private:
  ValidationStatus status_{ValidationStatus::InvalidDomain};
  std::optional<FindingSink> diagnostic_;
};

} // namespace Miracle::meta
