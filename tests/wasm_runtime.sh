#!/bin/sh
# Makes the part of Synaptic that WebAssembly programs are linked with, once, by the Emscripten of this machine:
#   sh lib/wasm/make.sh
# It must be the Emscripten that `synaptic build --target wasm` uses afterwards, as two versions of it do not mix: after an
# update, run this again. In a release it is lib/wasm/make.sh, beside the sources it compiles.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
cxx=${EMXX:-em++}
command -v "$cxx" > /dev/null 2>&1 || { echo "make.sh: there is no $cxx here: install Emscripten first (https://emscripten.org)" >&2; exit 1; }
objects=$(mktemp -d)
trap 'rm -rf "$objects"' EXIT
echo "making lib/wasm/libsynaptic.a with $("$cxx" --version | head -n 1); this takes a few minutes, once"
ls "$here"/src/*.cpp | xargs -P "$(nproc)" -I{} sh -c \
  '"$1" -std=c++20 -O2 -ffp-contract=off -fwasm-exceptions -I"$2/include" -I"$3/src" -c "$4" -o "$5/$(basename "$4" .cpp).o"' sh "$cxx" "$top" "$here" {} "$objects"
rm -f "$here/libsynaptic.a"
emar rcs "$here/libsynaptic.a" "$objects"/*.o
echo "made $here/libsynaptic.a"
