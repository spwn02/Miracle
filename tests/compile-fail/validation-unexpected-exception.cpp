import std;
import Miracle;

using namespace Miracle::meta;

struct ThrowingRule {
  static consteval auto check([[maybe_unused]] Info info) -> bool {
    throw 42;
  }
};

struct ThrowingPolicy {
  static consteval auto rules() {
    return ThrowingRule{};
  }
};

// Must fail constant evaluation.
// It must not be normalized to InvalidDomain.
constexpr auto result = check<int, ThrowingPolicy>();
