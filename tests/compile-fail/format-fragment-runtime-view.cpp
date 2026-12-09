import std;
import Miracle;

using namespace Miracle;

// §5.4 negative space: `fragment` is consteval, so a runtime view can never become a fragment.
auto runtimeFragment(const std::string_view text) {
  return format::fragment(text);
}

auto main() -> int {
  return 0;
}
