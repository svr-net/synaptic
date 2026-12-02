#!/usr/bin/env bash
# Build the engine for a browser: synaptic.wasm (a WASI reactor) from site/engine.cpp, the chat (site/chat.cpp), the
# engine (src/knowledge.cpp) and the store held in memory (svr-net/store src/mem_store.cpp).
#
#   site/build-engine.sh OUT.wasm
#
# Needs zig 0.14 (`pip install ziglang==0.14.0`; ZIG=path/to/zig) and the checkouts of svr-net/compute and store
# beside this one (COMPUTE, STORE to put them elsewhere). zig's libc++abi for wasm is built without
# exceptions, so the exception runtime (libc++abi's cxa_exception and cxa_personality, libunwind's wasm unwinder) is
# built here with wasm exception handling, its three helpers renamed so they do not clash with zig's copies.
set -euo pipefail
out="$(realpath -m "$1")"
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(dirname "$here")"
ZIG="${ZIG:-zig}"
COMPUTE="${COMPUTE:-$repo/../compute}"
STORE="${STORE:-$repo/../store}"
SYNAPTIC="$repo"
"$ZIG" version | grep -q '^0\.14\.' || { echo "build-engine: zig 0.14 is needed (found $("$ZIG" version))" >&2; exit 1; }
lib="$(dirname "$(command -v "$ZIG" || echo "$ZIG")")/lib"
[ -d "$lib/libcxxabi" ] || lib="$("$ZIG" env | sed -n 's/.*"lib_dir": *"\([^"]*\)".*/\1/p')"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

T=(-target wasm32-wasi -fwasm-exceptions -mexception-handling -msimd128 -O2)   # SIMD: 128-bit lanes for the inner products
EH=(-std=c++20 -D_LIBCXXABI_HAS_NO_THREADS -D_LIBCXXABI_BUILDING_LIBRARY -D_LIBCPP_BUILDING_LIBRARY
    -D__setExceptionClass=__eh_setExceptionClass -D__getExceptionClass=__eh_getExceptionClass
    -D__isOurExceptionClass=__eh_isOurExceptionClass
    -I"$lib/libcxxabi/include" -I"$lib/libcxxabi/src" -I"$lib/libcxx/src" -I"$lib/libunwind/include")
"$ZIG" c++ "${T[@]}" "${EH[@]}" -c "$lib/libcxxabi/src/cxa_exception.cpp" -o "$work/cxa_exception.o"
"$ZIG" c++ "${T[@]}" "${EH[@]}" -c "$lib/libcxxabi/src/cxa_personality.cpp" -o "$work/cxa_personality.o"
"$ZIG" cc "${T[@]}" -D_LIBUNWIND_HIDE_SYMBOLS -I"$lib/libunwind/include" -c "$lib/libunwind/src/Unwind-wasm.c" -o "$work/unwind.o"

F=(-std=c++20 -I"$SYNAPTIC/include" -I"$COMPUTE" -I"$STORE/include" -I"$here")
"$ZIG" c++ "${T[@]}" "${F[@]}" -c "$SYNAPTIC/src/knowledge.cpp" -o "$work/knowledge.o"
"$ZIG" c++ "${T[@]}" "${F[@]}" -c "$STORE/src/mem_store.cpp" -o "$work/mem_store.o"
"$ZIG" c++ "${T[@]}" "${F[@]}" -c "$here/engine.cpp" -o "$work/engine.o"
"$ZIG" c++ "${T[@]}" -mexec-model=reactor -s "$work"/*.o -o "$out"
echo "build-engine: $out ($(stat -c %s "$out") bytes)"
