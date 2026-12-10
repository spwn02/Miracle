import std;
import Miracle;

using namespace Miracle::meta;

struct BrokenResult {};

struct BrokenContextRule {
  static consteval auto check([[maybe_unused]] const ValidationContext &ctx) -> BrokenResult {
    return {};
  }

  static consteval auto check([[maybe_unused]] Info info) -> bool {
    return true;
  }
};

struct BrokenPolicy {
  static consteval auto rules() {
    return BrokenContextRule{};
  }
};

// Must not silently fall back to check(Info).
constexpr auto result = check<int, BrokenPolicy>();
