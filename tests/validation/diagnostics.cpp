import std;
import Miracle;
import Switch;

using namespace Miracle;
using namespace Miracle::meta;
using namespace std::string_view_literals;

using enum ValidationStatus;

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

consteval {
  Switch::discover<^^validationDiagnostics>();
}
