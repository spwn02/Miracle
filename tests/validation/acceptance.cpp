import std;
import Miracle;

using namespace Miracle;
using namespace Miracle::meta;

using enum ValidationStatus;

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
