import std;
import Miracle;
import Switch;

using namespace std::string_view_literals;

using namespace Miracle;
using namespace Miracle::meta;

struct IsClass final {
  [[nodiscard]] static consteval auto check(Info subject) noexcept -> bool {
    return std::meta::is_class_type(subject);
  }
};

struct HasId final {
  static constexpr auto summary = "A field named 'id' is required"sv;

  static constexpr auto help = "Declare an appropriate id field"sv;

  [[nodiscard]] static consteval auto check(Info subject,
      std::optional<FindingSink &> sink = std::nullopt) noexcept -> bool {
    const bool valid = std::meta::identifier_of(subject) == "id" and std::meta::type_of(subject) == ^^int;

    if (sink and not valid) {
      // sink->record(makeFinding(HasId{},
      //     {.root = subject, .current = subject, .access = Access::current()},
      //     ValidationStatus::Unsatisfied));
    }

    return valid;
  }

  [[nodiscard]] static consteval auto explain(const meta::ValidationContext &ctx, ValidationStatus status)
      -> Finding {
    ValidationCode code = match (status) {
      case ValidationStatus::Satisfied => return {};
      case _ => statusToCode(status);
    };

    return {
        .status = status,
        .code = code,
        .ruleName = meta::displayStringOf(ctx.root),
        .subjectName = meta::displayStringOf(ctx.current),
        .summary = summary,
        .help = help,
    };
  }
};

struct HasIdNoExplain final {
  static constexpr auto summary = "A field named 'id' is required"sv;

  static constexpr auto help = "Declare an appropriate id field"sv;

  [[nodiscard]] static consteval auto check(Info subject,
      std::optional<FindingSink &> sink = std::nullopt) noexcept -> bool {
    const bool valid = std::meta::identifier_of(subject) == "id" and std::meta::type_of(subject) == ^^int;

    if (sink and not valid) {
      sink->record(makeFinding(HasId{},
          {.root = subject, .current = subject, .access = Access::current()},
          ValidationStatus::Unsatisfied));
    }

    return valid;
  }
};

struct HasIdInfoless final {
  [[nodiscard]] static consteval auto check(Info subject) noexcept -> bool {
    return std::meta::identifier_of(subject) == "id" and std::meta::type_of(subject) == ^^int;
  }
};

struct Identifiable final {
  [[nodiscard]] static consteval auto rules() noexcept {
    namespace rules = meta::rules;
    return rules::guard(IsClass{}, rules::exists(rules::fields, HasId{}));
  }
};

namespace serde {

struct Serialize final {};

inline constexpr Serialize serialize{};

struct Ignore final {};

inline constexpr Ignore ignore{};

} // namespace serde

struct MarkedSerializable final {
  [[nodiscard]] static consteval auto check(Info subject) noexcept -> bool {
    return meta::type(subject) == ^^serde::Serialize;
  }
};

struct IdIsIgnored final {
  [[nodiscard]] static consteval auto check(Info subject) noexcept -> bool {
    constexpr auto pred = []<Info info> consteval noexcept -> Info {
      using T = std::remove_cvref_t<typename[:meta::type(info):]>;
      return ^^T::id;
    };

    const Info substitute = meta::substitute(^^pred,
        {
            subject});
    const Info extracted = meta::extract<Info (*)()>(substitute)();
    return not meta::query(meta::annotations<serde::Ignore>(extracted)).isEmpty();
  }
};

struct Serializable final {
  [[nodiscard]] static consteval auto rules() noexcept {
    namespace rules = meta::rules;
    return rules::guard(IsClass{},
        rules::all(rules::all(rules::exists(rules::annotations, MarkedSerializable{}),
                       rules::exists(rules::fields, HasId{})),
            rules::each(rules::fields, rules::predicate([](Info subject) consteval noexcept -> bool {
              const Info sub = std::meta::substitute(^^std::formattable,
                  {
                      meta::type(subject), ^^char});
              const bool extracted = meta::extract<bool>(sub);
              return extracted;
            }))));
  }
};

struct[[= serde::serialize]] User final {
  int id;
  int age;
};

static_assert(HasId::check(^^User::id));
static_assert(meta::valid<User, Identifiable>());
static_assert(meta::valid<Identifiable>(^^User));
static_assert(meta::check<User, Identifiable>());
static_assert(meta::check<Identifiable>(^^User));
static_assert(meta::valid<User, Serializable>());

// static_assert(not meta::validate<User, Identifiable>());
// static_assert(not meta::validate<Identifiable>(^^User));

namespace fixtures {

struct IsUser final {
  [[nodiscard]] static consteval auto check(Info info) noexcept -> bool {
    return meta::type(info) == ^^User;
  }
};

struct SerializableShort final {
  [[nodiscard]] static consteval auto check(Info info) noexcept -> bool {
    return meta::valid<Serializable>(info);
  }
};

consteval auto invalidDomain(Rule auto rule) -> decltype(auto) {
  return rules::exists(rules::enumerators, rule);
}

namespace all {

struct SS final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(IsUser{}, SerializableShort{});
  }
};
static_assert(check<User, SS>().status() == ValidationStatus::Satisfied);

struct SU final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(IsUser{}, rules::negate(SerializableShort{}));
  }
};
static_assert(check<User, SU>().status() == ValidationStatus::Unsatisfied);

struct SI final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(IsUser{}, invalidDomain(SerializableShort{}));
  }
};
static_assert(check<User, SI>().status() == ValidationStatus::InvalidDomain);

struct US final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(rules::negate(IsUser{}), SerializableShort{});
  }
};
static_assert(check<User, US>().status() == ValidationStatus::Unsatisfied);

struct UU final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(rules::negate(IsUser{}), rules::negate(SerializableShort{}));
  }
};
static_assert(check<User, UU>().status() == ValidationStatus::Unsatisfied);

struct UI final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(rules::negate(IsUser{}), invalidDomain(SerializableShort{}));
  }
};
static_assert(check<User, UI>().status() == ValidationStatus::Unsatisfied);

struct IS final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(invalidDomain(HasId{}), SerializableShort{});
  }
};
static_assert(check<User, IS>().status() == ValidationStatus::InvalidDomain);

struct IU final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(invalidDomain(HasId{}), rules::negate(SerializableShort{}));
  }
};
static_assert(check<User, IU>().status() == ValidationStatus::InvalidDomain);

struct II final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(invalidDomain(HasId{}), invalidDomain(SerializableShort{}));
  }
};
static_assert(check<User, II>().status() == ValidationStatus::InvalidDomain);

} // namespace all

namespace any {

struct SS final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(IsUser{}, SerializableShort{});
  }
};
static_assert(check<User, SS>().status() == ValidationStatus::Satisfied);

struct SU final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(IsUser{}, rules::negate(SerializableShort{}));
  }
};
static_assert(check<User, SU>().status() == ValidationStatus::Satisfied);

struct SI final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(IsUser{}, invalidDomain(SerializableShort{}));
  }
};
static_assert(check<User, SI>().status() == ValidationStatus::Satisfied);

struct US final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(rules::negate(IsUser{}), SerializableShort{});
  }
};
static_assert(check<User, US>().status() == ValidationStatus::Satisfied);

struct UU final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(rules::negate(IsUser{}), rules::negate(SerializableShort{}));
  }
};
static_assert(check<User, UU>().status() == ValidationStatus::Unsatisfied);

struct UI final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(rules::negate(IsUser{}), invalidDomain(SerializableShort{}));
  }
};
static_assert(check<User, UI>().status() == ValidationStatus::InvalidDomain);

struct IS final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(invalidDomain(HasId{}), SerializableShort{});
  }
};
static_assert(check<User, IS>().status() == ValidationStatus::Satisfied);

struct IU final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(invalidDomain(HasId{}), rules::negate(SerializableShort{}));
  }
};
static_assert(check<User, IU>().status() == ValidationStatus::InvalidDomain);

struct II final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any(invalidDomain(HasId{}), invalidDomain(SerializableShort{}));
  }
};
static_assert(check<User, II>().status() == ValidationStatus::InvalidDomain);

} // namespace any

struct EmptyAll final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all();
  }
};
static_assert(check<User, EmptyAll>());

struct EmptyAny final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::any();
  }
};
static_assert(not check<User, EmptyAny>());

enum class Color : u8 {
  Red,
  Green,
  Blue,
};

static_assert(check<Color, Identifiable>().status() == ValidationStatus::InvalidDomain);

struct IsEnum final {
  struct Structured final {
    [[nodiscard]] static consteval auto callable(const Info subject) noexcept -> bool {
      return meta::isEnumerableType(subject);
    }
  };

  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(rules::predicate([](const Info subject) consteval noexcept -> bool {
      return meta::isEnumType(subject);
    }),
        rules::predicate(Structured{}));
  }
};
static_assert(meta::valid<Color, IsEnum>());

struct Enumerable final {
  [[nodiscard]] static consteval auto check(const Info subject) noexcept -> bool {
    return meta::isEnumType(subject);
  }
};

struct IdentifiableV2 final {
  [[nodiscard]] static consteval auto rules() noexcept {
    return rules::all(rules::when(Enumerable{}, rules::predicate([](Info info) consteval noexcept -> bool {
      return query(meta::enumerators(info)).map(meta::requireName).contains("Red");
    })),
        rules::when(IsClass{}, rules::exists(rules::fields, HasId{})));
  }
};

static_assert(meta::valid<Color, IdentifiableV2>());
static_assert(meta::valid<User, IdentifiableV2>());

struct Throwing final {
  [[nodiscard]] static consteval auto check(const Info subject) -> bool {
    throw std::meta::exception{"good luck catching that", subject};
  }
};

struct ThrowingPolicy final {
  [[nodiscard]] static consteval auto rules() noexcept -> Throwing {
    return Throwing{};
  }
};

static_assert(meta::check<User, ThrowingPolicy>().status() == ValidationStatus::InvalidDomain);

struct InvalidRule final {
  [[nodiscard]] static consteval auto check(const ValidationContext &ctx) noexcept -> User {
    return {};
  }
};

static_assert(not Rule<InvalidRule>);

struct ParametrizedRule final {
  bool success{};

  [[nodiscard]] consteval auto check([[maybe_unused]] const ValidationContext &ctx) const noexcept -> bool {
    return success;
  }
};

static_assert(rules::adaptiveInvoke(ParametrizedRule{true},
    {
        .root = ^^User,
        .current = ^^User,
        .access = Access::current(),
    }));
static_assert(not rules::adaptiveInvoke(ParametrizedRule{},
    {
        .root = ^^User,
        .current = ^^User,
        .access = Access::current(),
    }));

} // namespace fixtures

namespace validation {

[[= Switch::test]] auto sinkTest() {
  FindingSink sink{};

  sink.record(makeFinding(HasId{},
      {.root = ^^HasId, .current = ^^HasId, .access = Access::current()},
      ValidationStatus::Unsatisfied));
  sink.record(makeFinding(HasIdNoExplain{},
      {.root = ^^HasIdNoExplain, .current = ^^HasIdNoExplain, .access = Access::current()},
      ValidationStatus::Unsatisfied));
  sink.record(makeFinding(HasIdInfoless{},
      {.root = ^^HasIdInfoless, .current = ^^HasIdInfoless, .access = Access::current()},
      ValidationStatus::Unsatisfied));

  Switch::require(sink.findings[0].summary);
  Switch::check(Switch::eq(*sink.findings[0].summary, HasId::summary));
  Switch::require(sink.findings[0].help);
  Switch::check(Switch::eq(*sink.findings[0].help, HasId::help));
  Switch::require(sink.findings[1].summary);
  Switch::check(Switch::eq(*sink.findings[1].summary, HasIdNoExplain::summary));
  Switch::require(sink.findings[1].help);
  Switch::check(Switch::eq(*sink.findings[1].help, HasIdNoExplain::help));
  Switch::require(not sink.findings[2].summary);
  Switch::check(not sink.findings[2].help);

  // const Finding &finding = sink.findings[1];
  //
  // Diagnostic diagnostic = Diagnostic::error(finding.code);
  //
  // if (finding.summary) {
  //   diagnostic = std::move(diagnostic).message(std::string{*finding.summary});
  // }
  //
  // if (finding.help) {
  //   diagnostic = std::move(diagnostic).help(std::string{*finding.help});
  // }
  //
  // diagnostic = std::move(diagnostic).note(std::format("Rule: {}", finding.ruleName));
  // diagnostic = std::move(diagnostic).note(std::format("Subject: {}", finding.subjectName));
  // // if constexpr (false) {
  // // } else {
  // // diagnostic = std::move(diagnostic).note(std::format("Root: {}",
  // meta::displayStringOf(hasIdCtx.root)));
  // // diagnostic =
  // //     std::move(diagnostic).note(std::format("Current: {}", meta::displayStringOf(hasIdCtx.current)));
  // // diagnostic = std::move(diagnostic).note(std::format("Access: {}",
  // // meta::displayStringOf(ctx.access)));
  // // }
  //
  // std::println("{}",
  //     render(diagnostic,
  //         RenderOptions{
  //             .color = ColorMode::Always,
  //             .source = SourceMode::Snippet,
  //             .detail = DetailMode::Full,
  //             .presentation = Presentation::Terminal,
  //         }));
}

[[= Switch::test]] constexpr auto validate() noexcept {
  // auto cod = meta::validate<HasId, Identifiable>();
}

} // namespace validation

consteval {
  Switch::discover<^^validation>();
}
