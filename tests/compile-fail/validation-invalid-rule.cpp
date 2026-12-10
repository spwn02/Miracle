import std;
import Miracle;

using namespace Miracle::meta;

struct InvalidRule {
  static consteval auto check([[maybe_unused]] Info info) -> void {
  }
};

struct InvalidPolicy {
  static consteval auto rules() {
    return InvalidRule{};
  }
};

// Must fail: void is not normalizable.
constexpr auto result = check<int, InvalidPolicy>();
