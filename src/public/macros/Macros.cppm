export module Miracle.Macros;

import std;

export namespace Miracle {

template <class T>
macro fwd(T &&value) {
  return ^^{ static_cast<\(type_of(value))&&>(\(value)) };
}

} // namespace Miracle
