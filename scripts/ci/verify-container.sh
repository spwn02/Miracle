#!/usr/bin/env bash
# Runs inside the G5 developer image, from a Miracle repository checkout.
set -euo pipefail

if [[ $# -gt 1 || ($# -eq 1 && "$1" != "--smoke") ]]; then
  echo "Usage: bash scripts/ci/verify-container.sh [--smoke]" >&2
  exit 2
fi

test -n "${CXX29_TOOLCHAIN_ROOT:-}"
test -n "${CXX29_CMAKE_TOOLCHAIN_FILE:-}"
test -x "$CXX"
test -f "$CXX29_CMAKE_TOOLCHAIN_FILE"
# The archive's activate.sh selects the exact compiler, libc++ and ABI unit.
# shellcheck disable=SC1090
source "$CXX29_TOOLCHAIN_ROOT/share/clang-cxx29/activate.sh"
test "$CXX" = "$CXX29_TOOLCHAIN_ROOT/bin/clang++"
python3 scripts/ci/verify-reference-toolchain.py \
  --manifest "$CXX29_TOOLCHAIN_ROOT/share/clang-cxx29/manifest.json" \
  --snapshot cxx29-2026.12.01.1 \
  --revision 26d881b3f3769abc6b0482ff6bf5b90073355d70 \
  --root "$CXX29_TOOLCHAIN_ROOT"
cmake --version
"$CXX" --version
clangd --version
ninja --version
python3 -c 'import subprocess; v = subprocess.check_output(["ninja", "--version"], text=True).strip(); assert tuple(map(int, v.split(".")[:2])) >= (1, 11), v'
nvim --version | head -n 1
nvim --headless --clean '+quit'
python3 -c 'import subprocess; v = subprocess.check_output(["nvim", "--version"], text=True).splitlines()[0]; assert v.startswith("NVIM v0.12.5"), v'
# Compile and LINK against the configured libc++ and Ubuntu C runtime.
# This also detects missing crt*.o and glibc development libraries before
# the much heavier CMake module build starts.
probe_dir="$(mktemp -d)"
trap 'rm -rf "$probe_dir"' EXIT
printf 'int main() { return 0; }\n' >"$probe_dir/main.cpp"
"$CXX" -std=c++29 -stdlib=libc++ -fuse-ld=lld \
  "$probe_dir/main.cpp" -o "$probe_dir/link-probe"
"$probe_dir/link-probe"
if [[ "${1:-}" == "--smoke" ]]; then
  echo "PASS: reference C++29 container toolchain smoke test"
  exit 0
fi

if ! cmake --preset tests --fresh -DCMAKE_TOOLCHAIN_FILE="$CXX29_CMAKE_TOOLCHAIN_FILE"; then
  echo "ERROR: container CMake configuration failed; capability probe logs follow:" >&2
  find build/tests/CMakeFiles/MiracleCapabilities -name configure.log -type f \
    -print -exec tail -n 160 {} \; 2>/dev/null || true
  exit 1
fi
cmake --build --preset tests --parallel 2
ctest --preset tests --output-on-failure

cmake -S tests/consumer/add-subdirectory -B build/g5-consumer-add -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$CXX29_CMAKE_TOOLCHAIN_FILE" \
  -DMIRACLE_SOURCE_DIR="$PWD"
cmake --build build/g5-consumer-add --parallel 2
./build/g5-consumer-add/miracle_consumer

cmake -S tests/consumer/fetch-content -B build/g5-consumer-fetch -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$CXX29_CMAKE_TOOLCHAIN_FILE" \
  -DFETCHCONTENT_SOURCE_DIR_MIRACLE="$PWD"
cmake --build build/g5-consumer-fetch --parallel 2
./build/g5-consumer-fetch/miracle_consumer

cmake --preset release --fresh -DCMAKE_TOOLCHAIN_FILE="$CXX29_CMAKE_TOOLCHAIN_FILE"
cmake --build --preset release --parallel 2
cmake --install build/release --prefix "$PWD/build/g5-install"
cmake -S tests/consumer/find-package -B build/g5-consumer-package -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$CXX29_CMAKE_TOOLCHAIN_FILE" \
  -DCMAKE_PREFIX_PATH="$PWD/build/g5-install"
cmake --build build/g5-consumer-package --parallel 2
./build/g5-consumer-package/miracle_consumer
cmake -S tests/consumer/diagnostics -B build/g5-consumer-diagnostics -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$CXX29_CMAKE_TOOLCHAIN_FILE" \
  -DCMAKE_PREFIX_PATH="$PWD/build/g5-install"
cmake --build build/g5-consumer-diagnostics --parallel 2
./build/g5-consumer-diagnostics/miracle_diagnostics_consumer
echo "PASS: all reference C++29 container self-tests, examples and consumers"
