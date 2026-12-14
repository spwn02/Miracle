import std;
import Miracle;
import Switch;

using namespace Miracle;
using namespace Miracle::meta;
using namespace std::string_view_literals;

using enum ValidationStatus;

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)
namespace validationEnvironment {

// The only new entry-point signatures used by this file are centralized here.
// A different public spelling can be adapted here without changing assertions.
namespace api {

template <class T, Policy P>
consteval auto run(ValidationConfig cfg = {}, Access access = Access::unprivileged()) -> ValidationCheck {
  return meta::check<T, P>(access, cfg);
}

template <Policy P>
consteval auto run(Info subject, ValidationConfig cfg = {}, Access access = Access::unprivileged())
    -> ValidationCheck {
  return meta::check<P>(subject, access, cfg);
}

template <class T, Policy P>
consteval auto quiet(ValidationConfig cfg = {}, Access access = Access::unprivileged()) -> bool {
  return meta::valid<T, P>(access, cfg);
}

template <Policy P>
consteval auto quiet(Info subject, ValidationConfig cfg = {}, Access access = Access::unprivileged())
    -> bool {
  return meta::valid<P>(subject, access, cfg);
}

} // namespace api

// Common fixtures. Tests use symbolic code identities, not rendered wording.
struct Root {
  int first;
  int second;
  int third;
};

struct Other {};
struct Empty {};

template <class R>
struct Single {
  static consteval auto rules() -> R {
    return {};
  }
};

template <ValidationStatus Status, ValidationStability Stability = ValidationStability::Stable>
struct Leaf {
  static constexpr auto stability = Stability;
  static consteval auto check([[maybe_unused]] Info info) -> ValidationStatus {
    return Status;
  }
};

using Pass = Leaf<Satisfied>;
using Fail = Leaf<Unsatisfied>;
using BadDomain = Leaf<InvalidDomain>;

// A rule with a well-formed signature but forbidden execution. This is not a
// compile-fail fixture: any accidental invocation must break a positive test.
struct Never {
  static consteval auto check([[maybe_unused]] Info info) -> bool {
    throw 66;
  }
};

enum class[[ = diagnostics::prefix("VTS"), = diagnostics::align(3) ]] TestCode : u8 {
  A = 1,
  B = 2,
  C = 3,
  Advisory = 4,
  Reflected = 5,
};

// Explicit distinct evidence lets us detect duplication, dropping and ordering.
template <TestCode Code, ValidationStatus Status = Unsatisfied>
struct Marked {
  static constexpr auto stability = ValidationStability::Stable;
  static consteval auto check(const ValidationContext &ctx, std::optional<FindingSink &> sink = std::nullopt)
      -> ValidationStatus {
    if (sink && Status != Satisfied)
      sink->record(
          Finding{Severity::Error, codeDescriptor(Code), "Marked"sv, meta::displayStringOf(ctx.current())});
    return Status;
  }
};

using A = Marked<TestCode::A>;
using B = Marked<TestCode::B>;
using C = Marked<TestCode::C>;
using BI = Marked<TestCode::B, InvalidDomain>;

template <DiagnosticCode Code>
constexpr auto isCode(const Finding &finding, Code code) -> bool {
  const auto desc = codeDescriptor(code);
  return finding.code.domain == desc.domain && finding.code.numeric == desc.numeric;
}

template <DiagnosticCode Code>
constexpr auto countCode(const ValidationCheck &result, Code code) -> usize {
  return static_cast<usize>(std::ranges::count_if(
      result.findings(), [code](const Finding &finding) constexpr -> bool { return isCode(finding, code); }));
}


constexpr auto hasError(const ValidationCheck &result) -> bool {
  return std::ranges::any_of(result.findings(),
      [](const Finding &finding) constexpr -> bool { return finding.severity == Severity::Error; });
}

// Stronger than parent > child + one root: verifies contiguous subtrees,
// exactly the layout required by ValidationCheck::describe()'s stack algorithm.
constexpr auto evidenceTree(std::span<const Finding> nodes) -> bool {
  if (nodes.empty())
    return true;
  constexpr auto none = std::numeric_limits<usize>::max();
  std::vector<usize> pending;
  for (usize i = 0; i < nodes.size(); ++i) {
    if (nodes[i].parent != none && (nodes[i].parent <= i || nodes[i].parent >= nodes.size()))
      return false;
    while (!pending.empty() && nodes[pending.back()].parent == i)
      pending.pop_back();
    if (std::ranges::any_of(pending, [&](usize index) constexpr -> bool { return nodes[index].parent == i; }))
      return false; // non-contiguous subtree
    pending.push_back(i);
  }
  return pending.size() == 1 && nodes[pending.back()].parent == none;
}

constexpr auto evidenceTree(const ValidationCheck &result) -> bool {
  return evidenceTree(result.findings());
}

struct InspectChild {
  static consteval auto check(const ValidationContext &ctx) -> bool {
    return ctx.root() == (^^Root) && ctx.current() == (^^Other) && ctx.depth() == 2 && ctx.visits() == 2 &&
           ctx.config().maxRuleVisits == 7;
  }
};

struct InspectEnvironment {
  static consteval auto check(const ValidationContext &ctx) -> bool {
    if (ctx.root() != ^^Root || ctx.current() != ^^Root || ctx.depth() != 1 || ctx.visits() != 1)
      return false;
    const auto child = ctx.with(^^Other);
    // Deriving a view is not entering a rule.
    if (child.depth() != 1 || ctx.current() != ^^Root || child.root() != ^^Root)
      return false;
    if (!rules::adaptiveInvoke(InspectChild{}, child))
      return false;
    // Child returned: caller's frame restored, shared visit count advanced.
    return ctx.depth() == 1 && ctx.current() == (^^Root) && ctx.visits() == 2;
  }
};

static_assert(
    api::run<Root, Single<InspectEnvironment>>(ValidationConfig{.maxRuleVisits = 7}).status() == Satisfied);
static_assert(api::quiet<Root, Single<InspectEnvironment>>(ValidationConfig{.maxRuleVisits = 7}));

struct ModeProbe {
  static consteval auto check(const ValidationContext &ctx, std::optional<FindingSink &> sink = std::nullopt)
      -> bool {
    if (ctx.reporting() != sink.has_value())
      return false;
    if (ctx.tracing() && !ctx.reporting())
      return false;
    return ctx.tracing() == (ctx.reporting() && ctx.config().trace);
  }
};

static_assert(api::quiet<Root, Single<ModeProbe>>(ValidationConfig{.trace = true}));
static_assert(api::run<Root, Single<ModeProbe>>().status() == Satisfied);
static_assert(api::run<Root, Single<ModeProbe>>(ValidationConfig{.trace = true}).status() == Satisfied);

// An external composite must not have to re-create a sink or session; its
// child invocation inherits the engine-managed environment.
struct ExternalComposite {
  static consteval auto check(const ValidationContext &ctx) -> ValidationStatus {
    return rules::adaptiveInvoke(A{}, ctx.with(^^Other)).status();
  }
};

constexpr auto external = api::run<Root, Single<ExternalComposite>>();

static_assert(external.status() == Unsatisfied && countCode(external, TestCode::A) == 1);
static_assert(external.findings().front().subjectName == meta::displayStringOf(^^Other));
static_assert(evidenceTree(external));
static_assert(!api::quiet<Root, Single<ExternalComposite>>());

// Public entry points create fresh sessions even inside a running rule.
// Explicit recursion (6.6C) is different and must reuse the current session.
struct InnerSessionProbe {
  static consteval auto check(const ValidationContext &ctx) -> bool {
    return ctx.root() == (^^Other) && ctx.current() == (^^Other) && ctx.depth() == 1 && ctx.visits() == 1 &&
           ctx.config().maxRuleVisits == 9;
  }
};

struct Reentrant {
  static consteval auto check(const ValidationContext &ctx) -> bool {
    if (ctx.visits() != 1 || ctx.depth() != 1)
      return false;
    const auto inner = api::run<Other, Single<InnerSessionProbe>>(ValidationConfig{.maxRuleVisits = 9});
    if (inner.status() != Satisfied || ctx.visits() != 1 || ctx.depth() != 1 ||
        ctx.config().maxRuleVisits != 2 || ctx.root() != ^^Root)
      return false;
    return static_cast<bool>(rules::adaptiveInvoke(Pass{}, ctx));
  }
};

static_assert(api::quiet<Root, Single<Reentrant>>(ValidationConfig{.maxRuleVisits = 2}));
static_assert(api::run<Root, Single<Reentrant>>(ValidationConfig{.maxRuleVisits = 2}).status() == Satisfied);
static_assert(api::run<Root, Single<Pass>>().status() == Satisfied); // no state from prior calls

// Configuration is engine-owned; custom rules may mutate explicitly exposed
// services, but must not overwrite accounting, root identity or limits.
template <class Context>
concept CanChangeBudget = requires(Context &ctx) { ctx.config().maxDepth = 0; };

static_assert(!CanChangeBudget<ValidationContext>);

} // namespace validationEnvironment
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers, readability-magic-numbers)
