# Build capabilities

Miracle validates its selected C++29 toolchain with executable capability probes. For now it exposes those already-computed results to C++ code without leaking build system macros into the public API.

## Module surface

`import Miracle;` re-exports the generated `Miracle:Capabilities` partition. Capability values live in:

```cpp
Miracle::capabilities
```

and are `inline constexpr bool` values:

```text
importStd
reflectionCore
reflectionQueries
reflectionAnnotations
reflectionStaticStorage
expansionStatements
stdVocabulary
stdHive
contracts
debugging
stacktrace
literalUtf8
patternMatching
doExpressions
tokenInjection
structuralStdTypes
```

Example:

```cpp
import Miracle;

static_assert(Miracle::capabilities::reflectionCore);
```

## Why the values are generated

CMake probes the selected compiler/toolchain once and stores the results in its capability cache plus `MiracleCapabilities.json`. The normal Miracle configure step then translates those booleans into the generated module partition.

C++ consumers therefore reason about ordinary types constants rather than:

- compiler-version allowlists;
- vendor-specific feature macros;
- duplicated compile probes;
- public preprocessor configuration;

This is the bootstrap bridge consumed by Miracle facilities. The Feature engine adapts the capability vocabulary it currently exposes into `feature::CapabilitySet` and combines those requirements with dependency, conflict, group, and build-universe reasoning. The generated capability facts may be broader than that feature-requirement vocabulary as new runtime foundations land. See [`feature.md`](FEATURE.md).

## Current master behavior

Existing pre-contract Miracle modules still require the capabilities their current implementations use. The Feature engine does not retroactively make legacy modules optional before they are redesigned. New build-selectable facilities can register capability requirements and heavy sources through the Feature engine now.

A feature capability failure is therefore distinct from a capability that remains a hard requirement of an existing required module. The former is diagnosed by feature resolution; the latter continues to reject the selected toolchain during configuration.

## Build identity

Capability results describe the exact configured Miracle build. They are generated from the same probe run as the build and are not recomputed in consuming translation units. The generated `feature::buildIdentity` now hashes the canonical build-feature universe together with these capability results so incompatible configurations do not share the same generated module source identity.

## Diagnostics and panic capabilities

Miracle currently adds four hard executable probes:

```text
contracts
  std::contracts::contract_violation inspection, including kind, semantic, detection mode, location, comment, and terminating state

debugging
  std::is_debugger_present() and std::breakpoint_if_debugging()

stacktrace
  std::stacktrace::current() through `import std;`

literalUtf8
  std::text_encoding::literal() == std::text_encoding::UTF8
```

Language and library facilities adopted from the C++29 working draft have their own hard probes:

```text
patternMatching     match expressions with guards (Format)
doExpressions       do expressions (Feature)
tokenInjection      token-sequence injection and macro declarations (Macros)
structuralStdTypes  structural std::string_view and std::span (Format code-domain annotations)
```

The reflection-annotation probe also calls `std::meta::annotations_of_with_type`; this is intentional because the Diagnostic code-domain implementation consumes the typed annotation query for alignment metadata. The probe is capability-based only—there are no compiler version allowlists.
