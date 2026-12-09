// A character array without a NUL is not C text: it is rejected, never read past its end or silently shortened.
import Miracle;

using namespace Miracle;

namespace {
constexpr char bytes[3] = {'a', 'b', 'c'};

constexpr auto bad = format::Message{bytes};
}

auto main() -> int {
  return 0;
}
