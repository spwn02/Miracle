import std;
import Miracle;
import Switch;

using namespace Miracle;
using namespace Miracle::meta;
using namespace std::string_view_literals;

using enum ValidationStatus;

namespace validationAcceptance {

// Reusable fixture for stateless rules.
template <class R>
struct SingleRule final {
  static consteval auto rules() -> R {
    return {};
  }
};

struct Pass final {
  static consteval auto check([[maybe_unused]] Info info) -> bool {
    return true;
  }
};

struct Fail final {
  static consteval auto check([[maybe_unused]] Info info) -> bool {
    return false;
  }
};

struct DomainFailure final {
  static consteval auto check([[maybe_unused]] Info info) -> ValidationStatus {
    return InvalidDomain;
  }
};

struct User final {
  int id;
  int age;
};

static_assert(valid<User, SingleRule<Pass>>());
static_assert(not valid<User, SingleRule<Fail>>());
static_assert(not valid<User, SingleRule<DomainFailure>>());

static_assert(check<User, SingleRule<Pass>>().status() == Satisfied);
static_assert(check<User, SingleRule<Fail>>().status() == Unsatisfied);
static_assert(check<User, SingleRule<DomainFailure>>().status() == InvalidDomain);

// Reflection-oriented entry points.
static_assert(valid<SingleRule<Pass>>(^^User));
static_assert(not valid<SingleRule<Fail>>(^^User));

static_assert(check<SingleRule<DomainFailure>>(^^User).status() == InvalidDomain);

// Boolean/status consistency.
template <class T, Policy P>
consteval auto consistent() -> bool {
  return valid<T, P>() == static_cast<bool>(check<T, P>());
}

static_assert(consistent<User, SingleRule<Pass>>());
static_assert(consistent<User, SingleRule<Fail>>());
static_assert(consistent<User, SingleRule<DomainFailure>>());

// Test-only canary: valid() must not supply a sink.
struct QuietOnly final {
  static consteval auto check([[maybe_unused]] Info info, std::optional<FindingSink &> sink = std::nullopt)
      -> bool {
    if (sink)
      throw 1;

    return true;
  }
};

static_assert(valid<User, SingleRule<QuietOnly>>());

// Well-formed rule whose evaluation must be skipped.
struct NeverEvaluate final {
  static consteval auto check([[maybe_unused]] Info info) -> bool {
    throw 2;
  }
};

struct AllShortCircuit final {
  static consteval auto rules() {
    return rules::all(Fail{}, NeverEvaluate{});
  }
};

struct AnyShortCircuit final {
  static consteval auto rules() {
    return rules::any(Pass{}, NeverEvaluate{});
  }
};

struct WhenShortCircuit final {
  static consteval auto rules() {
    return rules::when(Fail{}, NeverEvaluate{});
  }
};

struct GuardShortCircuit final {
  static consteval auto rules() {
    return rules::guard(Fail{}, NeverEvaluate{});
  }
};

static_assert(not valid<User, AllShortCircuit>());
static_assert(valid<User, AnyShortCircuit>());
static_assert(valid<User, WhenShortCircuit>());
static_assert(not valid<User, GuardShortCircuit>());

static_assert(check<User, AllShortCircuit>().status() == Unsatisfied);

static_assert(check<User, AnyShortCircuit>().status() == Satisfied);

static_assert(check<User, WhenShortCircuit>().status() == Satisfied);

static_assert(check<User, GuardShortCircuit>().status() == InvalidDomain);

struct ReflectionFailure final {
  static consteval auto check(Info subject) -> bool {
    throw std::meta::exception{"test reflection failure", subject};
  }
};

static_assert(check<User, SingleRule<ReflectionFailure>>().status() == InvalidDomain);

static_assert(not valid<User, SingleRule<ReflectionFailure>>());

// Intentional open normalization vocabulary.
struct NormalizableInteger final {
  static consteval auto check([[maybe_unused]] Info info) -> int {
    return 42; // NOLINT
  }
};

static_assert(Rule<NormalizableInteger>);
static_assert(valid<User, SingleRule<NormalizableInteger>>());

struct DeclarativeFailure final {
  static constexpr auto summary = "Subject violates the test requirement"sv;

  static constexpr auto help = "Use an appropriate subject"sv;

  static consteval auto check([[maybe_unused]] Info info) -> bool {
    return false;
  }
};

enum class[[ = diagnostics::prefix("TST"), = diagnostics::align(3) ]] TestCode : u8 {
  CustomFailure[[= diagnostics::message("custom test failure")]] = 1,

  MissingMetadata[[= diagnostics::message("missing metadata")]] = 2,
};

static_assert(DiagnosticCode<TestCode>);

struct CustomFailure final {
  static constexpr auto summary = "Custom rule rejected the subject"sv;

  static constexpr auto help = "Correct the custom requirement"sv;

  static consteval auto check(const ValidationContext &ctx, std::optional<FindingSink &> sink = std::nullopt)
      -> bool {
    if (sink) {
      sink->record(makeFinding(CustomFailure{}, ctx, TestCode::CustomFailure, Severity::Error));
    }

    return false;
  }
};

// Contextual explanation with dynamically generated text.
struct ExplainedFailure final {
  static consteval auto check([[maybe_unused]] Info info) -> bool {
    return false;
  }

  static consteval auto explain(const ValidationContext &ctx, ValidationCode code) -> Finding {
    const auto text =
        std::format("Generated explanation for subject {}", meta::displayStringOf(ctx.current()));

    return Finding{
        Severity::Error,
        codeDescriptor(code),
        meta::displayStringOf(^^ExplainedFailure),
        meta::displayStringOf(ctx.current()),
        text,
        "Generated contextual help"sv,
    };
  }
};

// The transient vector must be destroyed before the prepared result is used at runtime.
inline constexpr auto preparedFailure = validationSnapshot<User, SingleRule<CustomFailure>>();

static_assert(std::same_as<std::remove_cvref_t<decltype(preparedFailure)>,
    ValidationSnapshot<User, SingleRule<CustomFailure>>>);

static_assert(preparedFailure.get().status() == Unsatisfied);

static_assert(not valid<User, SingleRule<CustomFailure>>());

// The custom code in the subsequent runtime tests demonstrates that check() supplied an active sink.
inline constexpr auto recordedCheck = check<User, SingleRule<CustomFailure>>();

static_assert(recordedCheck.status() == Unsatisfied);

namespace validationDiagnostics {

[[= Switch::test]] auto successfulValidation() {
  const auto report = validate<User, SingleRule<Pass>>();

  Switch::check(not report);
  Switch::check(not check<User, SingleRule<Pass>>().describe());
}

[[= Switch::test]] auto genericFailure() {
  const auto result = check<User, SingleRule<Fail>>();

  auto report = result.describe();

  Switch::require(report);

  const auto expected = codeDescriptor(ValidationCode::RuleUnsatisfied);

  Switch::check(Switch::eq(report->code().prefix, expected.prefix));

  Switch::check(Switch::eq(report->code().numeric, expected.numeric));

  Switch::check(Switch::eq(report->severity(), Severity::Error));

  Switch::check(not report->messageText().empty());
  Switch::check(report->helpMessages().empty());
}

[[= Switch::test]] auto invalidDomainDiagnostic() {
  const auto result = check<User, SingleRule<DomainFailure>>();

  Switch::check(Switch::eq(result.status(), InvalidDomain));

  auto report = result.describe();

  Switch::require(report);

  const auto expected = codeDescriptor(ValidationCode::InvalidDomain);

  Switch::check(Switch::eq(report->code().numeric, expected.numeric));
}

[[= Switch::test]] auto declarativeMetadata() {
  auto report = validate<User, SingleRule<DeclarativeFailure>>();

  Switch::require(report);

  Switch::check(Switch::eq(report->messageText(), DeclarativeFailure::summary));

  Switch::require(not report->helpMessages().empty());

  Switch::check(Switch::eq(std::string_view{report->helpMessages().front()}, DeclarativeFailure::help));
}

[[= Switch::test]] auto contextualExplanation() {
  constexpr auto result = check<User, SingleRule<ExplainedFailure>>();

  auto report = result.describe();

  Switch::require(report);

  Switch::check(report->messageText().starts_with("Generated explanation for subject "));

  Switch::require(not report->helpMessages().empty());

  Switch::check(Switch::eq(std::string_view{report->helpMessages().front()}, "Generated contextual help"sv));

  std::println("{}",
      render(*report,
          RenderOptions{
              .color = ColorMode::Always,
              .detail = DetailMode::Full,
              .presentation = Presentation::Terminal,
          }));
}

[[= Switch::test]] auto arbitraryDiagnosticDomain() {
  auto report = recordedCheck.describe();

  Switch::require(report);

  const auto expected = codeDescriptor(TestCode::CustomFailure);

  Switch::check(Switch::eq(report->code().domain, expected.domain));

  Switch::check(Switch::eq(report->code().prefix, "TST"sv));

  Switch::check(Switch::eq(report->code().numeric, u64{1}));

  Switch::check(Switch::eq(report->code().alignment, usize{3}));

  Switch::check(Switch::eq(report->code().canonicalMessage, expected.canonicalMessage));

  Switch::check(Switch::eq(report->messageText(), CustomFailure::summary));
}

[[= Switch::test]] auto persistentSnapshot() {
  // Materialize the same prepared evidence twice.
  auto first = preparedFailure.get().describe();
  auto second = preparedFailure.get().describe();

  Switch::require(first);
  Switch::require(second);

  Switch::check(Switch::eq(first->code().numeric, second->code().numeric));

  Switch::check(Switch::eq(first->messageText(), second->messageText()));

  auto direct = validate<User, SingleRule<CustomFailure>>();

  Switch::require(direct);

  Switch::check(Switch::eq(direct->messageText(), first->messageText()));
}

[[= Switch::test]] auto diagnosticLocation() {
  const auto location = std::source_location::current();

  auto report = validate<User, SingleRule<CustomFailure>>(preparedFailure, location);

  Switch::require(report);

  Switch::check(Switch::eq(report->location().line(), location.line()));

  Switch::check(
      Switch::eq(std::string_view{report->location().file_name()}, std::string_view{location.file_name()}));
}

} // namespace validationDiagnostics

// `require` throws a catchable `ValidationError` carrying the failed check.
consteval auto caughtRequirement() -> bool {
  try {
    require<User, SingleRule<Fail>>();
  } catch (const ValidationError &error) {
    return error.subject() == (^^User) and error.check().status() == Unsatisfied and
           error.message().starts_with("error[VAL001]: ") and
           error.what()[error.message().size()] == '\0'; // NOLINT
  }
  return false;
}
static_assert(caughtRequirement());

// Successful enforcement is silent through both overloads.
consteval {
  require<User, SingleRule<Pass>>();
  require<SingleRule<Pass>>(^^User);
}

struct NamedId final {
  static consteval auto check(Info subject) -> bool {
    return meta::identifierOf(subject) == "id";
  }
};

struct HasIdPolicy final {
  static consteval auto rules() {
    return rules::exists(rules::fields, NamedId{});
  }
};

class HiddenId {
  int id{}; // NOLINT(readability-identifier-naming)

public:
  static consteval auto checkInside() -> ValidationStatus;

  static auto validateInside() -> std::optional<Diagnostic>;
};

consteval auto HiddenId::checkInside() -> ValidationStatus {
  return meta::check<HiddenId, HasIdPolicy>().status();
}

auto HiddenId::validateInside() -> std::optional<Diagnostic> {
  return meta::validate<HiddenId, HasIdPolicy>();
}

// Public access cannot see the private field.
static_assert(check<HiddenId, HasIdPolicy>().status() == Unsatisfied);

// Member access can see the field.
static_assert(HiddenId::checkInside() == Satisfied);

// Explicit unchecked access can see it too.
static_assert(check<HiddenId, HasIdPolicy>(Access::unchecked()).status() == Satisfied);

[[= Switch::test]] auto callerSensitiveAccess() {
  // External caller.
  auto outside = validate<HiddenId, HasIdPolicy>();

  Switch::require(outside);

  // Caller inside the class's access context.
  auto inside = HiddenId::validateInside();

  Switch::check(not inside);

  // Explicit access override.
  auto unchecked =
      validate<HiddenId, HasIdPolicy>(validationSnapshot<HiddenId, HasIdPolicy>(Access::unchecked()));

  Switch::check(not unchecked);
}

struct FailedConjunction {
  static consteval auto rules() {
    return rules::all(Pass{}, CustomFailure{}, NeverEvaluate{});
  }
};

struct SuccessfulAlternative {
  static consteval auto rules() {
    return rules::any(CustomFailure{}, Pass{}, NeverEvaluate{});
  }
};

struct FailedAlternative {
  static consteval auto rules() {
    return rules::any(CustomFailure{}, ExplainedFailure{});
  }
};

struct SuccessfulNegation {
  static consteval auto rules() {
    return rules::negate(CustomFailure{});
  }
};

struct FailedNegation {
  static consteval auto rules() {
    return rules::negate(Pass{});
  }
};

struct SkippedRequirement {
  static consteval auto rules() {
    return rules::when(CustomFailure{}, NeverEvaluate{});
  }
};

struct OrderedFields {
  int age;
  int id;
};

// Accept a relevant code either at the root
// or anywhere in the causal diagnostic tree.
template <DiagnosticCode Code>
auto containsCode(const Diagnostic &diagnostic, Code code) -> bool {
  const auto expected = codeDescriptor(code);

  if (diagnostic.code().domain == expected.domain and diagnostic.code().numeric == expected.numeric)
    return true;

  return std::ranges::any_of(
      diagnostic.causes(), [=](const auto &cause) noexcept -> bool { return containsCode(cause, code); });
}

// VAL-DIAG-012
[[= Switch::test]] auto relevantConjunctionEvidence() {
  constexpr auto result = check<User, FailedConjunction>();

  static_assert(result.status() == Unsatisfied);

  auto report = result.describe();

  Switch::require(report);

  Switch::check(containsCode(*report, TestCode::CustomFailure));
}

// Successful alternatives must discard failed
// provisional requirements.
[[= Switch::test]] auto successfulAlternativeEvidence() {
  constexpr auto result = check<User, SuccessfulAlternative>();

  static_assert(result.status() == Satisfied);

  Switch::check(not result.describe());
}

// VAL-DIAG-013
[[= Switch::test]] auto failedAlternativeEvidence() {
  auto report = validate<User, FailedAlternative>();

  Switch::require(report);

  Switch::check(containsCode(*report, TestCode::CustomFailure));

  Switch::check(containsCode(*report, ValidationCode::RuleUnsatisfied));

  Switch::check(not report->causes().empty());
}

[[= Switch::test]] auto negationEvidence() {
  Switch::check(not validate<User, SuccessfulNegation>());

  // A successful child must produce a synthesized
  // violation when its enclosing negation fails.
  auto report = validate<User, FailedNegation>();

  Switch::require(report);

  Switch::check(not report->messageText().empty());
}

[[= Switch::test]] auto skippedConditionalEvidence() {
  Switch::check(not validate<User, SkippedRequirement>());
}

[[= Switch::test]] auto existentialEvidence() {
  // 'age' fails NamedId, then 'id' succeeds.
  // The unsuccessful first candidate is not a
  // violation of the existential requirement.
  auto report = validate<OrderedFields, HasIdPolicy>();

  Switch::check(not report);
}

template <class Snapshot>
concept AcceptedForDouble =
    requires(Snapshot snapshot) { meta::validate<double, SingleRule<Pass>>(snapshot); };

static_assert(not AcceptedForDouble<meta::ValidationSnapshot<int, SingleRule<Pass>>>);

// Post-order evidence invariants: every parent index points forward, and the single root is last.
consteval auto validEvidenceTree(std::span<const Finding> findings) -> bool {
  constexpr usize unadopted = std::numeric_limits<usize>::max();
  if (findings.empty())
    return true;

  usize roots{};
  for (usize index = 0; index < findings.size(); ++index) {
    const usize parent = findings[index].parent;
    if (parent == unadopted)
      ++roots;
    else if (parent <= index or parent >= findings.size())
      return false;
  }
  return roots == 1 and findings.back().parent == unadopted;
}

struct NestedAlternatives final {
  static consteval auto rules() {
    return rules::any(rules::any(CustomFailure{}, ExplainedFailure{}), Fail{});
  }
};

static_assert(validEvidenceTree(check<User, SingleRule<Fail>>().findings()));
static_assert(validEvidenceTree(check<User, SingleRule<ReflectionFailure>>().findings()));
static_assert(validEvidenceTree(check<User, FailedConjunction>().findings()));
static_assert(validEvidenceTree(check<User, FailedAlternative>().findings()));
static_assert(validEvidenceTree(check<User, FailedNegation>().findings()));
static_assert(validEvidenceTree(check<User, GuardShortCircuit>().findings()));
static_assert(validEvidenceTree(check<User, NestedAlternatives>().findings()));

// A reflection exception is one unadopted leaf carrying the exception text, not a self-parented orphan.
[[= Switch::test]] auto reflectionExceptionEvidence() {
  constexpr auto result = check<User, SingleRule<ReflectionFailure>>();

  static_assert(result.status() == InvalidDomain);
  static_assert(result.findings().size() == 1);

  auto report = result.describe();

  Switch::require(report);
  Switch::check(
      Switch::eq(report->code().numeric, codeDescriptor(ValidationCode::UncaughtException).numeric));
  Switch::require(not report->helpMessages().empty());
  Switch::check(Switch::eq(std::string_view{report->helpMessages().front()}, "test reflection failure"sv));
}

// Three leaves and two aggregates, reconstructed as nested causes in evaluation order.
[[= Switch::test]] auto nestedEvidence() {
  constexpr auto result = check<User, NestedAlternatives>();

  static_assert(result.status() == Unsatisfied);
  static_assert(result.findings().size() == 5); // NOLINT

  auto report = result.describe();

  Switch::require(report);
  Switch::require(Switch::eq(report->causes().size(), usize{2}));

  const auto &inner = report->causes().front();

  Switch::require(Switch::eq(inner.causes().size(), usize{2}));
  Switch::check(Switch::eq(inner.causes()[0].code().prefix, "TST"sv));
  Switch::check(Switch::eq(inner.causes()[1].code().prefix, "VAL"sv));
}

// A rule that explained its own failure never has its fallback built: `explain()` would throw if it ran.
struct SelfExplained final {
  static consteval auto check(const ValidationContext &ctx, std::optional<FindingSink &> sink = std::nullopt)
      -> bool {
    if (sink)
      sink->record(Finding{Severity::Error,
          codeDescriptor(TestCode::CustomFailure),
          "SelfExplained",
          meta::displayStringOf(ctx.current())});
    return false;
  }

  static consteval auto explain([[maybe_unused]] const ValidationContext &ctx,
      [[maybe_unused]] ValidationCode code) -> Finding {
    throw 1;
  }
};

static_assert(check<User, SingleRule<SelfExplained>>().status() == Unsatisfied);
static_assert(check<User, SingleRule<SelfExplained>>().findings().size() == 1);
static_assert(not check<User, SingleRule<Pass>>().truncated());

// A failed prerequisite is reported as `GuardFailure` with the prerequisite's evidence as its cause.
[[= Switch::test]] auto guardEvidence() {
  auto report = check<User, GuardShortCircuit>().describe();

  Switch::require(report);
  Switch::check(Switch::eq(report->code().numeric, codeDescriptor(ValidationCode::GuardFailure).numeric));
  Switch::require(Switch::eq(report->causes().size(), usize{1}));
  Switch::check(Switch::eq(
      report->causes().front().code().numeric, codeDescriptor(ValidationCode::RuleUnsatisfied).numeric));
}

// Failed alternatives become sibling causes of one aggregate root, in evaluation order.
[[= Switch::test]] auto alternativeOrder() {
  auto report = validate<User, FailedAlternative>();

  Switch::require(report);
  Switch::require(Switch::eq(report->causes().size(), usize{2}));
  Switch::check(Switch::eq(report->causes()[0].code().prefix, "TST"sv));
  Switch::check(Switch::eq(report->causes()[1].code().prefix, "VAL"sv));
}

consteval {
  Switch::discover<^^validationAcceptance>();
}

// `mandate` passes silently; a passing check never renders the failure message.
consteval {
  mandate<User, SingleRule<Pass>>();
  mandate<^^User, SingleRule<Pass>>();
}

// `mandate` defaults to public access; `Access::current()` opts into the caller's access.
class Guarded final {
  int hidden{}; // NOLINT(readability-identifier-naming)

public:
  int shown{};

  friend consteval auto guardedMandate() -> void;
};

struct TwoFields final {
  static consteval auto check(const ValidationContext &ctx) -> bool {
    return std::meta::nonstatic_data_members_of(ctx.current(), ctx.access()).size() == 2;
  }
};

static_assert(not valid<SingleRule<TwoFields>>(^^Guarded, Access::unprivileged()));

consteval auto guardedMandate() -> void {
  mandate<Guarded, SingleRule<TwoFields>, Access::current()>();
}

consteval {
  guardedMandate();
}

} // namespace validationAcceptance
