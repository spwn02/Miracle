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
  // Values are explicit: they are the published `VALnnn` codes and must not shift when enumerators are added.
  Unknown[[= diagnostics::message("no explanation could be determined")]] = 0,
  RuleUnsatisfied[[= diagnostics::message("rule condition was not satisfied")]] = 1,
  InvalidDomain[[= diagnostics::message("object of an invalid domain was supplied")]] = 2,
  ConstraintFailed[[= diagnostics::message("validation constraint failed")]] = 3,
  RequirementFailed[[= diagnostics::message("validation requirement failed")]] = 4,
  UnsupportedRule[[= diagnostics::message("unsupported rule interface")]] = 5,
  GuardFailure[[= diagnostics::message("guard condition failed")]] = 6,
  MissingAlternative[[= diagnostics::message("no alternative condition provided")]] = 7,
  CycleDetected[[= diagnostics::message("circular dependency cycle detected")]] = 8,
  BudgetExceeded[[= diagnostics::message("diagnostics budget was exceeded")]] = 9,
  UncaughtException[[= diagnostics::message("rule threw an exception that was not caught")]] = 10,
};

[[nodiscard]] constexpr auto statusToCode(ValidationStatus status) noexcept -> ValidationCode {
  using enum ValidationStatus;

  return match (status) {
    case Unsatisfied => ValidationCode::RuleUnsatisfied;
    case InvalidDomain => ValidationCode::InvalidDomain;
    case _ => ValidationCode::Unknown;
  };
}

enum class CycleHandling : u8 {
  Reject,
  FailRequirement,
  AssumeSatisfied,
};

enum class CollectionMode : u8 {
  FailFast,
  CollectFailures,
};

enum class ValidationTraceKind : u8 {
  EnterRule,
  ExitRule,
  ShortCircuit,
  SkipConditional,
  InvalidDomain,
  CycleDetected,
  LimitReached,
};

struct ValidationTraceEvent final {
  ValidationTraceKind kind;
  usize depth{};
  std::optional<ValidationStatus> status;
  std::string_view ruleName;
  std::string_view subjectName;
  bool supplemental{};
};

struct ValidationConfig final {
  // NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)
  usize maxFindings{16};
  usize maxDepth{64};
  usize maxRuleVisits{4096};
  usize maxTraceEvents{128};
  // NOLINTEND(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)
  CycleHandling cycles{CycleHandling::Reject};
  CollectionMode collection{CollectionMode::FailFast};
  bool includeAdvisories{};
  bool trace{};
};

/// Forward declarations
enum class ValidationStatus : u8;
class ValidationContext;
class FindingSink;
class ValidationCheck;

namespace rules {

consteval auto normalize(bool check) noexcept -> ValidationCheck;
consteval auto normalize(ValidationStatus status) noexcept -> ValidationCheck;
consteval auto normalize(ValidationCheck check) noexcept -> ValidationCheck;

} // namespace rules

struct Selection {
  std::optional<std::span<const Info>> entities;

  [[nodiscard]] constexpr explicit operator bool() const noexcept {
    return static_cast<bool>(entities);
  }
};

template <class C>
concept Selector = requires(const C &condition, const ValidationContext &ctx) {
  { condition.select(ctx) } -> std::same_as<Selection>;
};

template <class R>
concept Rule = requires(const R &rule, const ValidationContext &ctx, FindingSink &sink) {
  rules::normalize(rule.check(ctx, sink));
  rules::normalize(rule.check(ctx, std::nullopt));
} or requires(const R &rule, const ValidationContext &ctx) {
  rules::normalize(rule.check(ctx));
} or requires(const R &rule, const Info info, FindingSink &sink) {
  rules::normalize(rule.check(info, sink));
  rules::normalize(rule.check(info, std::nullopt));
} or requires(const R &rule, const meta::Info info) { rules::normalize(rule.check(info)); };

template <class P>
concept Policy = requires { P::rules(); } and Rule<decltype(P::rules())>;

class ValidationContext final {
public:
  explicit consteval ValidationContext(const Info subject,
      const Access access = Access::current(),
      const ValidationConfig config = {}) noexcept
      : root_(subject)
      , current_(subject)
      , access_(access)
      , config_(config) {
  }

  explicit consteval ValidationContext(const Info root,
      const Info current,
      const Access access = Access::current(),
      const ValidationConfig config = {}) noexcept
      : root_(root)
      , current_(current)
      , access_(access)
      , config_(config) {
  }

  [[nodiscard]] consteval auto with(const Info subject,
      const std::optional<Access> access = std::nullopt) const noexcept -> ValidationContext {
    ValidationContext ctx = *this;
    ctx.parent_ = this;
    ctx.current_ = subject;
    if (access) {
      ctx.access_ = *access;
    }
    return ctx;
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

  [[nodiscard]] constexpr auto config() const noexcept -> const ValidationConfig & {
    return config_;
  }

  [[nodiscard]] constexpr auto depth() const noexcept -> usize {
    return depth_;
  }

  [[nodiscard]] constexpr auto visits() const noexcept -> usize {
    return visits_;
  }

  /// Whether evidence is being collected: true exactly when a sink is attached.
  [[nodiscard]] constexpr auto reporting() const noexcept -> bool {
    return sink_ != nullptr;
  }

  /// The evidence sink shared by the whole evaluation; null while evaluating quietly. Derived contexts
  /// inherit it, so rules that only receive a context still report into the engine-managed sink.
  [[nodiscard]] constexpr auto sink() const noexcept -> std::optional<FindingSink &> {
    if (sink_ == nullptr)
      return std::nullopt;
    return *sink_;
  }

  [[nodiscard]] constexpr auto tracing() const noexcept -> bool {
    return reporting() and config_.trace;
  }

  constexpr auto enter() noexcept -> void {
    if (parent_ != nullptr)
      parent_->enter();

    ++depth_;
  }

  constexpr auto visited() noexcept -> void {
    if (parent_ != nullptr)
      parent_->visited();

    ++visits_;
  }

  constexpr auto leave() noexcept -> void {
    if (parent_ != nullptr)
      parent_->leave();

    --depth_;
  }

  /// Attaches the evidence sink; owned by the evaluation entry point, which outlives every derived context.
  constexpr auto attach(FindingSink &sink) noexcept -> void {
    sink_ = &sink;
  }

  constexpr auto sink() noexcept -> std::optional<FindingSink &> {
    return *sink_;
  }

  // template <Policy P>
  // [[nodiscard]] consteval auto invoke(Info subject) const -> ValidationCheck {
  // }

private:
  /// The original entity the caller requested to validate.
  Info root_;
  /// The entity currently being examined by the rule.
  Info current_;
  /// The reflection access context under which the rule evaluates.
  Access access_;

  ValidationConfig config_{};
  mutable usize depth_{};
  mutable usize visits_{};
  FindingSink *sink_{};

  const ValidationContext *parent_{};

  constexpr auto enter() const noexcept -> void {
    if (parent_ != nullptr)
      parent_->enter();

    ++depth_;
  }

  constexpr auto visited() const noexcept -> void {
    if (parent_ != nullptr)
      parent_->visited();

    ++visits_;
  }

  constexpr auto leave() const noexcept -> void {
    if (parent_ != nullptr)
      parent_->leave();

    --depth_;
  }
};

} // namespace Miracle::meta
