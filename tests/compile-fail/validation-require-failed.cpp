import std;
import Miracle;

using namespace std::string_view_literals;
using namespace Miracle;
using namespace Miracle::meta;

struct HasName final {
  static constexpr auto summary = "subject must declare a `name` member"sv;
  static constexpr auto help = "add a `name` data member"sv;

  static consteval auto check([[maybe_unused]] Info info) -> bool {
    return false;
  }
};

struct Named final {
  static consteval auto rules() -> HasName {
    return {};
  }
};

struct User final {
  int id;
};

consteval {
  require<User, Named>();
}
