export module Miracle.Format:Domain;

import std;
import Miracle.Numeric;

import :Types;
import :Style;
import :Fragment;
import :Code;
import :Message;

export namespace Miracle {

/// Annotation vocabulary for reflected diagnostic-code enums.
///
/// Apply the marker itself for a prefix-less domain, or use `prefix(...)` for a prefixed domain. Enumerator
/// messages are optional and fall back to the reflected identifier. `align(n)` sets a minimum zero-padded
/// numeric width. Payloads are structural `std::string_view` values over static storage.
// Lowercase is intentional: annotations read as a small language
// (`[[= diagnostics ]]`, `diagnostics::prefix(...)`, ...).
// NOLINTNEXTLINE(readability-identifier-naming)
struct diagnostics final {
  /// Annotation payload storing a diagnostic-code prefix.
  struct Prefix final {
    std::string_view value;
  };

  /// Annotation payload storing a canonical enumerator message.
  struct Message final {
    std::string_view value;
  };

  /// Annotation payload storing a minimum numeric code width.
  struct Alignment final {
    /// Minimum numeric width; wider values are never truncated.
    usize width{};
  };

  /// Creates a prefix annotation; the text is copied into static storage.
  [[nodiscard]] static consteval auto prefix(const char *value) -> Prefix {
    return Prefix{format::promote(value)};
  }

  /// Creates a canonical-message annotation; the text is copied into static storage.
  [[nodiscard]] static consteval auto message(const char *value) -> Message {
    return Message{format::promote(value)};
  }

  /// Creates a minimum-width numeric-code annotation.
  [[nodiscard]] static consteval auto align(const usize width) -> Alignment {
    return Alignment{width};
  }
};

/// Inline annotation façade used by `[[= diagnostics ]]` and its factories.
inline constexpr struct diagnostics diagnostics{};

} // namespace Miracle

namespace Miracle::format {

/// One canonical enumerator of a code domain.
struct CodeEntry final {
  u64 numeric{};
  std::string_view enumerator;
  std::string_view message;
};

/// Everything reflection can say about a code-domain enum, in static storage.
struct DomainDescription final {
  bool valid{};
  std::string_view domain;
  std::string_view prefix;
  usize alignment{};
  std::span<const CodeEntry> entries;
};

[[nodiscard]] consteval auto annotationType(const std::meta::info annotation) -> std::meta::info {
  return std::meta::remove_const(std::meta::type_of(annotation));
}

/// Reads and validates the annotations of `Code`. A domain has exactly one marker or prefix, an alignment
/// only when prefixed, at most one message per enumerator and no negative values. The first declared
/// enumerator of a value is canonical. Foreign annotations are ignored.
template <class Code>
[[nodiscard]] consteval auto describeDomain() -> DomainDescription {
  using Underlying = std::underlying_type_t<Code>;
  constexpr auto type = ^^Code;
  constexpr auto markerType = std::meta::remove_const(^^decltype(diagnostics));

  DomainDescription result{.valid = true, .domain = promote(std::meta::identifier_of(type))};
  usize markers{};
  usize prefixes{};
  usize alignments{};

  for (const auto annotation : std::meta::annotations_of(type)) {
    const auto kind = annotationType(annotation);
    if (kind == markerType) {
      ++markers;
    } else if (kind == ^^diagnostics::Prefix) {
      ++prefixes;
      result.prefix = promote(std::meta::extract<diagnostics::Prefix>(annotation).value);
      result.valid = result.valid and not result.prefix.empty();
    } else if (kind == ^^diagnostics::Alignment) {
      ++alignments;
      result.alignment = std::meta::extract<diagnostics::Alignment>(annotation).width;
    } else if (kind == ^^diagnostics::Message) {
      result.valid = false;
    }
  }
  result.valid =
      result.valid and markers + prefixes == 1 and alignments <= 1 and (alignments == 0 or prefixes == 1);

  std::vector<CodeEntry> entries;
  for (const auto enumerator : std::meta::enumerators_of(type)) {
    const auto name = promote(std::meta::identifier_of(enumerator));
    usize messages{};
    auto message = name;
    for (const auto annotation : std::meta::annotations_of(enumerator)) {
      const auto kind = annotationType(annotation);
      if (kind == ^^diagnostics::Message) {
        ++messages;
        message = promote(std::meta::extract<diagnostics::Message>(annotation).value);
      } else if (kind == markerType or kind == ^^diagnostics::Prefix or kind == ^^diagnostics::Alignment) {
        result.valid = false;
      }
    }
    result.valid = result.valid and messages <= 1;

    const auto value = std::meta::extract<Code>(std::meta::constant_of(enumerator));
    if constexpr (std::signed_integral<Underlying>) {
      if (std::to_underlying(value) < 0) {
        result.valid = false;
        continue;
      }
    }
    const auto numeric = static_cast<u64>(std::to_underlying(value));
    if (std::ranges::none_of(
            entries, [numeric](const CodeEntry &entry) -> bool { return entry.numeric == numeric; })) {
      entries.push_back(CodeEntry{.numeric = numeric, .enumerator = name, .message = message});
    }
  }
  result.entries = std::define_static_array(entries);
  return result;
}

} // namespace Miracle::format

export namespace Miracle {

/// Describes an enum that forms a valid reflected diagnostic-code domain.
///
/// A domain has exactly one Miracle diagnostic marker (`diagnostics` or `diagnostics::prefix(...)`), optional
/// alignment only when prefixed, and non-negative declared enumerator values. Foreign annotations are ignored
/// so diagnostic domains compose with later annotation systems.
template <class Code>
concept DiagnosticCode =
    std::is_enum_v<std::remove_cvref_t<Code>> and format::describeDomain<std::remove_cvref_t<Code>>().valid;

/// Runtime identity of an enum-backed diagnostic code. Every text is a view over static storage, so the
/// descriptor is trivially copyable and never outlives its data.
struct DiagnosticCodeDescriptor final {
  /// Reflected enum type identifier.
  std::string_view domain;
  /// Optional human-facing code prefix.
  std::string_view prefix;
  /// Canonical first-declared enumerator name, or `<unknown>`.
  std::string_view enumerator;
  /// Canonical annotation message or enumerator-name fallback.
  std::string_view canonicalMessage;
  /// Non-negative numeric code representation.
  u64 numeric{};
  /// Resolved minimum zero-padding width.
  usize alignment{};

  /// Projection for the shared code encoder.
  [[nodiscard]] constexpr auto codeView() const noexcept -> format::CodeView {
    return format::CodeView{.prefix = prefix, .numeric = numeric, .minimumDigits = alignment};
  }
};

/// Describes `code`. A value that matches no declared enumerator keeps its number and reports `<unknown>`.
template <DiagnosticCode Code>
[[nodiscard]] constexpr auto codeDescriptor(const Code code) noexcept -> DiagnosticCodeDescriptor {
  constexpr auto domain = format::describeDomain<Code>();
  const auto numeric = static_cast<u64>(std::to_underlying(code));

  DiagnosticCodeDescriptor descriptor{.domain = domain.domain,
      .prefix = domain.prefix,
      .enumerator = "<unknown>",
      .canonicalMessage = "unknown diagnostic code",
      .numeric = numeric,
      .alignment = domain.alignment};
  if (const auto found = std::ranges::find(domain.entries, numeric, &format::CodeEntry::numeric);
      found != domain.entries.end()) {
    descriptor.enumerator = found->enumerator;
    descriptor.canonicalMessage = found->message;
  }
  return descriptor;
}

} // namespace Miracle

export namespace Miracle::format {

/// Constructs a diagnostic heading from a severity and an enum code; the summary is the canonical message,
/// rendered bold.
template <DiagnosticCode Code>
[[nodiscard]] consteval auto message(const Severity severity, const Code code) -> Message {
  const auto descriptor = codeDescriptor(code);
  return Message{severity, descriptor.codeView(), Fragment{descriptor.canonicalMessage, Style{.bold = true}}};
}

/// Constructs a diagnostic heading from a severity, an enum code and a styled summary.
template <DiagnosticCode Code>
[[nodiscard]] consteval auto message(const Severity severity, const Code code, const Fragment summary)
    -> Message {
  return Message{severity, codeDescriptor(code).codeView(), summary};
}

} // namespace Miracle::format
