export module Miracle.Validation:Types;

import std;

import Miracle.Numeric;
import Miracle.Diagnostics;
import Miracle.Meta;

export namespace Miracle::meta {

enum class ValidationStatus : u8 {
  Satisfied,
  Unsatisfied,
  InvalidDomain,
};

enum class ValidationStability : u8 {
  Stable,
  SnapshotSensitive,
  Unknown,
};

enum class[[ = diagnostics::prefix("VAL"), = diagnostics::align(3) ]] ValidationCode : u8 {
  Unknown[[= diagnostics::message("no explanation could be determined")]] = 0,

  RuleUnsatisfied[[= diagnostics::message("rule condition was not satisfied")]],
  InvalidDomain[[= diagnostics::message("object of an invalid domain was supplied")]],
  ConstraintFailed[[= diagnostics::message("validation constraint failed")]],
  RequirementFailed[[= diagnostics::message("validation requirement failed")]],
  UnsupportedRule[[= diagnostics::message("unsupported rule interface")]],
  GuardFailure[[= diagnostics::message("guard condition failed")]],
  MissingAlternative[[= diagnostics::message("no alternative condition provided")]],
  CycleDetected[[= diagnostics::message("circular dependency cycle detected")]],
  BudgetExceeded[[= diagnostics::message("diagnostics budget was exceeded")]],
  UncaughtException[[= diagnostics::message("rule threw an exception that was not caught")]]
};

[[nodiscard]] constexpr auto statusToCode(ValidationStatus status) noexcept -> ValidationCode {
  using enum ValidationStatus;

  return match (status) {
    case Satisfied => ValidationCode::Unknown;
    case Unsatisfied => ValidationCode::RuleUnsatisfied;
    case InvalidDomain => ValidationCode::InvalidDomain;
  };
}

class ValidationContext final {
public:
  explicit consteval ValidationContext(Info subject, Access access = Access::current()) noexcept
      : root_(subject)
      , current_(subject)
      , access_(access) {
  }

  explicit consteval ValidationContext(Info root, Info current, Access access = Access::current()) noexcept
      : root_(root)
      , current_(current)
      , access_(access) {
  }

  [[nodiscard]] consteval auto root() const noexcept -> Info {
    return root_;
  }

  [[nodiscard]] consteval auto current() const noexcept -> Info {
    return current_;
  }

  [[nodiscard]] consteval auto access() const noexcept -> Access {
    return access_;
  }

  [[nodiscard]] consteval auto with(Info subject, std::optional<Access> access = std::nullopt) const noexcept
      -> ValidationContext {
    return ValidationContext{root_, subject, access.value_or(access_)};
  }

private:
  /// The original entity the caller requested to validate.
  Info root_;
  /// The entity currently being examined by the rule.
  Info current_;
  /// The reflection access context under which the rule evaluates.
  Access access_;
};

} // namespace Miracle::meta
