export module Miracle.Validation:Types;

import std;

import Miracle.Numeric;
import Miracle.Diagnostics;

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

struct ValidationContext final {
  /// The original entity the caller requested to validate.
  std::meta::info root;
  /// The entity currently being examined by the rule.
  std::meta::info current;
  /// The reflection access context under which the rule evaluates.
  std::meta::access_context access;
};

} // namespace Miracle::meta
