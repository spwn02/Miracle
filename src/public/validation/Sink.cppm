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
  std::string_view summary;
  std::string_view help;

  usize parent{noParent};

  explicit consteval Finding() noexcept = default;
  explicit consteval Finding(Severity severity,
      DiagnosticCodeDescriptor code,
      std::string_view ruleName,
      std::string_view subjectName,
      std::optional<std::string_view> summary = std::nullopt,
      std::optional<std::string_view> help = std::nullopt,
      usize parent = noParent) noexcept
      : severity(severity)
      , code(code)
      , ruleName(meta::defineStaticString(ruleName))
      , subjectName(meta::defineStaticString(subjectName))
      , summary(summary ? meta::defineStaticString(*summary) : std::string_view{})
      , help(help ? meta::defineStaticString(*help) : std::string_view{})
      , parent(parent) {
  }
};

/// Compile-time materialization of one finding: heading with the rule's summary (or the code's canonical
/// message), `rule`/`subject` fields and optional help.
[[nodiscard]] consteval auto toMessage(const Finding &finding) -> format::Message {
  const std::string_view summary = finding.summary.empty() ? finding.code.canonicalMessage : finding.summary;
  const format::Message message =
      format::Message{
          finding.severity, finding.code.codeView(), format::Fragment{summary, format::Style{.bold = true}}}
          .field("rule", finding.ruleName)
          .field("subject", finding.subjectName);
  return finding.help.empty() ? message : message.help(finding.help);
}

template <class R, DiagnosticCode Code>
constexpr auto makeFinding(R rule,
    const ValidationContext &ctx,
    const Code code,
    const Severity severity,
    usize parent = noParent) -> Finding {
  if constexpr (requires {
                  { rule.explain(ctx, code) } -> std::same_as<Finding>;
                }) {
    Finding finding = rule.explain(ctx, code);
    finding.parent = parent;
    return finding;
  } else {
    constexpr Info refl = ^^R;
    std::string_view ruleName = match constexpr (meta::hasTemplateArguments(refl)) {
      case true => meta::displayStringOf(meta::templateOf(refl));
      case false => meta::displayStringOf(refl);
    };

    std::optional<std::string_view> summary{};
    if constexpr (requires { std::string_view{rule.summary}; }) {
      summary = std::string_view{rule.summary};
    }

    std::optional<std::string_view> help{};
    if constexpr (requires { std::string_view{rule.help}; }) {
      help = std::string_view{rule.help};
    }

    return Finding{
        severity,
        codeDescriptor(code),
        ruleName,
        meta::displayStringOf(ctx.current()),
        std::move(summary),
        std::move(help),
        parent,
    };
  }
}

class FindingSink final {
public:
  /// Position of the next recorded finding; a failed rule's subtree is `[mark, end)`.
  [[nodiscard]] constexpr auto mark() const noexcept -> usize {
    return findings_.size();
  }

  /// Appends a finding; on allocation failure the finding is dropped and the sink is marked truncated.
  constexpr auto record(Finding finding) noexcept -> bool {
    try {
      findings_.push_back(finding);
    } catch (const std::exception &) {
      truncated_ = true;
      return false;
    }

    return true;
  }

  [[nodiscard]] constexpr auto movedFrom(usize mark) const noexcept -> bool {
    return mark < findings_.size();
  }

  /// Discards the findings recorded since `mark`; used when the rule that started there is satisfied.
  constexpr auto rollback(const usize mark) noexcept -> void {
    if (movedFrom(mark))
      findings_.erase(findings_.begin() + static_cast<std::ptrdiff_t>(mark), findings_.end());
  }

  /// Closes a failed rule that started at `mark`. Zero roots: records `node`. One root: passes it through.
  /// Several roots: `node` adopts them as causes. Findings stay in post-order (children before parent).
  ///
  /// `node` is built lazily: a rule that already explained its failure with one finding never constructs, or
  /// runs the `explain()` of, a fallback it does not need.
  template <std::invocable Factory>
    requires std::same_as<std::invoke_result_t<Factory>, Finding>
  constexpr auto close(const usize mark, Factory &&node) -> bool {
    if (roots(mark) == 1)
      return true;
    return wrap(mark, std::invoke(std::forward<Factory>(node)));
  }

  /// Records `node` as the parent of every root recorded since `mark`, even a single one.
  ///
  /// Transactional: the parent is appended first and the roots are adopted only once it exists, so a rejected
  /// record leaves every previously retained finding and parent index untouched.
  constexpr auto wrap(const usize mark, Finding node) noexcept -> bool {
    const usize index = findings_.size();
    node.parent = noParent;
    if (not record(node))
      return false;

    for (Finding &finding :
        std::span{findings_}.subspan(std::min(mark, index), index - std::min(mark, index))) {
      if (finding.parent == noParent)
        finding.parent = index;
    }
    return true;
  }

  [[nodiscard]] constexpr auto truncated() const noexcept -> bool {
    return truncated_;
  }

  /// Peristent backing representation.
  [[nodiscard]] consteval auto snapshot() const -> std::span<const Finding> {
    return std::define_static_array(findings_);
  }

private:
  std::vector<Finding> findings_;
  bool truncated_{};

  /// Number of unadopted findings recorded since `mark`.
  [[nodiscard]] constexpr auto roots(const usize mark) const noexcept -> usize {
    const auto range = std::span{findings_}.subspan(std::min(mark, findings_.size()));
    return static_cast<usize>(std::ranges::count(range, noParent, &Finding::parent));
  }
};

} // namespace Miracle::meta
