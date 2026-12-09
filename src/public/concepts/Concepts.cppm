export module Miracle.Concepts;

import std;

import Miracle.Numeric;

export namespace Miracle {

/// Minimal protocol for enumerable types.
template <class E>
concept Enum = std::is_enum_v<E>;

/// Minimal string-like protocol.
template <class T>
concept StringLike = requires(const T &value) { std::string_view{value}; };

/// Minimal structural contract shared by Option/Expected-like single-value sources.
template <class Optional>
concept OptionalLike = requires(Optional &&optional) {
  typename std::remove_cvref_t<Optional>::value_type;
  { optional.has_value() } -> std::convertible_to<bool>;
  *optional;
};

/// Minimal expected-like protocol.
template <class Expected>
concept ExpectedLike = requires(Expected &&expected) {
  typename std::remove_cvref_t<Expected>::value_type;
  typename std::remove_cvref_t<Expected>::error_type;
  { expected.has_value() } -> std::convertible_to<bool>;
  *expected;
  expected.error();
};

/// Standard execution policies support. The facade stores only the policy type and rehydrates
/// the matching standard singleton, so user-defined policy types are intentionally excluded.
template <class Policy>
concept StandardExecutionPolicy =
    std::same_as<std::remove_cvref_t<Policy>, std::execution::sequenced_policy> or
    std::same_as<std::remove_cvref_t<Policy>, std::execution::parallel_policy> or
    std::same_as<std::remove_cvref_t<Policy>, std::execution::parallel_unsequenced_policy> or
    std::same_as<std::remove_cvref_t<Policy>, std::execution::unsequenced_policy>;

/// Integers with a decimal spelling: at most 64 bits wide, neither `bool` nor a character type.
template <class T>
concept Numeric =
    std::integral<T> and sizeof(T) <= sizeof(u64) and not std::same_as<T, bool> and
    not std::same_as<T, char> and not std::same_as<T, wchar_t> and not std::same_as<T, char8_t> and
    not std::same_as<T, char16_t> and not std::same_as<T, char32_t>;

/// Detects tuple-like values through the standard tuple protocol. This remains module-private:
/// callers only observe the adaptive invocation behavior, not this implementation vocabulary.
template <class T>
concept HasTupleProtocol = requires { typename std::tuple_size<std::remove_cvref_t<T>>::type; };

} // namespace Miracle
