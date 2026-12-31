#!/bin/sh
# Uses the release build the way a person who downloaded it would, on a system that did not build it: the
# tarball is unpacked into a directory the build never knew and used from there. The Dockerfile runs it twice
# in a clean image (target dist); its output is written to dist.txt.
#
#   tests/dist.sh tools <directory of the tarball and its .sha256> <examples/>
#       with no compiler on the system: the checksum, what the tarball holds, and each command that needs no
#       compiler
#   tests/dist.sh build <directory of the tarball and its .sha256> <examples/>
#       with the system's own g++: `conforma build` on every example, each run and compared with its
#       expected output
#   tests/dist.sh wasm <directory of the tarball and its .sha256> <examples/>
#       with an Emscripten: lib/wasm/make.sh, then a program and a library (examples/exported/) built for WebAssembly
#       and run by Node.js
set -u
mode=$1
out=$2
examples=$3
tmp=$(mktemp -d)
failures=0
checks=0

fail() {
  echo "FAIL  $*"
  failures=$((failures + 1))
}

ok() {
  echo "ok    $*"
  checks=$((checks + 1))
}

set -- "$out"/conforma-*-linux-x86_64.tar.gz
if [ $# -ne 1 ] || [ ! -f "$1" ]; then
  echo "FAIL  $out must hold one conforma-<version>-linux-x86_64.tar.gz"
  exit 1
fi
tarball=$1
name=$(basename "$tarball")
version=${name#conforma-}
version=${version%-linux-x86_64.tar.gz}
top=conforma-$version

# Unpacked where the build has never been, under a name with a space in it, and found through the PATH by way
# of a link: `conforma build` must find its headers and its library from where the binary really is.
home="$tmp/some where else"
mkdir -p "$home" "$tmp/bin" "$tmp/work"
tar -xzf "$tarball" -C "$home" || fail "the tarball does not unpack"
ln -s "$home/$top/bin/conforma" "$tmp/bin/conforma"
PATH="$tmp/bin:$PATH"
unset CONFORMA_HOME CXX
cd "$tmp/work" || exit 1
echo "system: $(. /etc/os-release && echo "$PRETTY_NAME"), $(ldd --version 2>&1 | head -n 1)"

if [ "$mode" = tools ]; then
  if (cd "$out" && sha256sum -c "$name.sha256" > /dev/null 2>&1); then ok "sha256sum -c $name.sha256"; else fail "sha256sum -c $name.sha256"; fi

  if [ "$(tar -tzf "$tarball" | sed 's|/.*||' | sort -u)" = "$top" ]; then ok "everything is under $top/"; else fail "the tarball holds something outside $top/"; fi
  for f in bin/conforma lib/libconforma.a include/conforma/native.hpp README.md CHANGELOG.md LICENSE docs/language.md docs/measured.md docs/limits.md docs/building.md \
           grammar/en.grammar grammar/en.words grammar/sample.txt grammar/README.md grammar/wordnet/LICENSE lib/wasm/make.sh lib/wasm/src/wasm.cpp; do
    if [ -f "$home/$top/$f" ]; then ok "holds $f"; else fail "no $f in the tarball"; fi
  done

  found=""
  for c in c++ g++ gcc cc clang++ clang; do
    if command -v "$c" > /dev/null 2>&1; then found="$found $c"; fi
  done
  if [ -z "$found" ]; then ok "there is no C or C++ compiler on this system"; else fail "this system has a compiler:$found"; fi

  if [ "$(conforma --version 2>&1)" = "conforma $version" ]; then ok "conforma --version: conforma $version"; else fail "conforma --version said $(conforma --version 2>&1)"; fi

  for f in "$examples"/*.conforma; do
    example=$(basename "$f")
    if conforma run "$f" > "$tmp/out.txt" 2> "$tmp/err.txt" && cmp -s "$tmp/out.txt" "${f%.conforma}.expected"; then
      ok "run $example"
    else
      fail "run $example: $(head -n 3 "$tmp/err.txt")"
    fi
    if conforma check "$f" > "$tmp/out.txt" 2>&1 && grep -q "no errors" "$tmp/out.txt"; then ok "check $example"; else fail "check $example"; fi
    if conforma fmt --check "$f" > /dev/null 2>&1; then ok "fmt --check $example"; else fail "fmt --check $example"; fi
  done
  if conforma check "$examples/errors/space_mix.conforma" > "$tmp/out.txt" 2>&1; then
    fail "check accepted a program it must reject"
  elif grep -q "E0301" "$tmp/out.txt"; then
    ok "check rejects errors/space_mix.conforma"
  else
    fail "check errors/space_mix.conforma reported something else"
  fi
  # What the README links to within the tree is in it.
  for f in $(grep -o '](\([^)#:]*\)' "$home/$top/README.md" | sed 's/^](//' | grep -v '^http' | sort -u); do
    if [ -e "$home/$top/$f" ]; then ok "the README's link to $f leads somewhere"; else fail "the README links to $f, which the tarball does not hold"; fi
  done
  # The README's program prints what the README says.
  awk '/^```conforma$/ { on = 1; next } /^```$/ { on = 0 } on' "$home/$top/README.md" > readme.conforma
  awk '/^prints$/ { near = 1 } /^```$/ && near { if (on) exit; on = 1; next } on' "$home/$top/README.md" > readme.expected
  if [ -s readme.expected ] && conforma run readme.conforma > "$tmp/out.txt" 2>&1 && cmp -s "$tmp/out.txt" readme.expected; then
    ok "the README's program prints what the README says"
  else
    fail "the README's program: $(head -n 3 "$tmp/out.txt")"
  fi

  # A text read by the reader that is in the binary, with the grammar and the words of the unpacked tree.
  echo "A poodle is a dog. Neurons fire signals." > said.txt
  printf 'space World;\nprint(read_into(World, "said.txt"), match all () -[]-> () in World, over(World, "poodle")[0].name);\n' > reading.conforma
  if conforma run reading.conforma > "$tmp/out.txt" 2>&1 && grep -q '^Ok(2) \[\[neuron, fire, signal, ->\]\] dog$' "$tmp/out.txt"; then
    ok "read_into reads a text: $(cat "$tmp/out.txt")"
  else
    fail "read_into: $(head -n 5 "$tmp/out.txt")"
  fi

  # The pool of worker threads, in this statically linked binary, on this system.
  if conforma run --threads 2 "$examples/semantic_search.conforma" > "$tmp/out.txt" 2>&1 && cmp -s "$tmp/out.txt" "$examples/semantic_search.expected"; then
    ok "run --threads 2 prints the same"
  else
    fail "run --threads 2 printed something else"
  fi

  # Without a compiler `build` gets as far as calling one: it has found its headers in the unpacked tree.
  conforma build "$examples/tour.conforma" -o "$tmp/work/tour" > "$tmp/out.txt" 2>&1
  status=$?
  if [ "$status" -eq 1 ] && grep -qF -- "-I'$home/$top/include'" "$tmp/out.txt" && [ ! -e "$tmp/work/tour" ]; then
    ok "build finds its runtime in the unpacked tree, then says that there is no C++ compiler"
  else
    fail "build without a compiler ended with $status: $(head -n 3 "$tmp/out.txt")"
  fi
fi

if [ "$mode" = build ]; then
  echo "compiler: $(c++ --version 2>&1 | head -n 1)"
  for f in "$examples"/*.conforma; do
    example=$(basename "$f")
    if ! conforma build "$f" -o "$tmp/work/program" > "$tmp/out.txt" 2>&1; then
      fail "build $example"
      head -n 30 "$tmp/out.txt"
      continue
    fi
    if timeout 120 "$tmp/work/program" > "$tmp/out.txt" 2> "$tmp/err.txt" && cmp -s "$tmp/out.txt" "${f%.conforma}.expected"; then
      ok "build $example, and the program prints what is expected"
    else
      fail "the program built from $example: $(head -n 3 "$tmp/err.txt")"
    fi
    rm -f "$tmp/work/program"
  done
  # A program that reads a text, compiled: it finds the grammar of the compiler that made it.
  echo "A poodle is a dog. Neurons fire signals." > said.txt
  printf 'space World;\nprint(read_into(World, "said.txt"), match all () -[]-> () in World, over(World, "poodle")[0].name);\n' > reading.conforma
  if conforma build reading.conforma -o "$tmp/work/reading" > "$tmp/out.txt" 2>&1 && ./reading > "$tmp/out.txt" 2>&1 && grep -q '^Ok(2) \[\[neuron, fire, signal, ->\]\] dog$' "$tmp/out.txt"; then
    ok "a compiled program reads a text: $(cat "$tmp/out.txt")"
  else
    fail "the compiled program that reads a text: $(head -n 5 "$tmp/out.txt")"
  fi
  # A sentence read by the grammar of English that comes with it, as the README says to.
  echo "The dog chases a cat." > sentence.txt
  g=$home/$top/grammar
  if conforma build "$g/read.conforma" -o "$tmp/work/read" > "$tmp/out.txt" 2>&1 && ./read "$g/en.grammar" "$g/en.words" sentence.txt > "$tmp/out.txt" 2>&1 &&
    grep -q "dog-[A-Za-z]*-chases" "$tmp/out.txt" && grep -q "chases-[A-Za-z]*-cat" "$tmp/out.txt"; then
    ok "the grammar that comes with it reads a sentence:$(tail -n 1 "$tmp/out.txt")"
  else
    fail "the grammar did not read a sentence: $(head -n 5 "$tmp/out.txt")"
  fi
fi

if [ "$mode" = wasm ]; then
  if conforma build --target wasm "$examples/tour.conforma" -o program > "$tmp/out.txt" 2>&1; then
    fail "a WebAssembly program was built before its runtime was made"
  elif grep -q "lib/wasm/make.sh" "$tmp/out.txt"; then
    ok "build --target wasm says how its runtime is made"
  else
    fail "build --target wasm without its runtime: $(head -n 3 "$tmp/out.txt")"
  fi
  if sh "$home/$top/lib/wasm/make.sh" > "$tmp/out.txt" 2>&1; then ok "lib/wasm/make.sh: $(head -n 1 "$tmp/out.txt")"; else fail "lib/wasm/make.sh: $(head -n 20 "$tmp/out.txt")"; fi
  if conforma build --target wasm "$examples/tour.conforma" -o program > "$tmp/out.txt" 2>&1 && node program.js > "$tmp/out.txt" 2>&1 && cmp -s "$tmp/out.txt" "$examples/tour.expected"; then
    ok "build --target wasm tour.conforma, and Node.js prints what is expected"
  else
    fail "tour.conforma for WebAssembly: $(head -n 5 "$tmp/out.txt")"
  fi
  if (cd "$examples/exported" && conforma build --target wasm --lib workers.conforma -o "$tmp/work/workers") > "$tmp/out.txt" 2>&1 && [ -s workers.wasm ] && [ -s workers.js ]; then
    ok "build --target wasm --lib workers.conforma"
  else
    fail "a library for WebAssembly: $(head -n 5 "$tmp/out.txt")"
  fi
fi

cd /
rm -rf "$tmp"
if [ "$failures" -ne 0 ]; then
  echo "$failures release-build check(s) failed"
  exit 1
fi
if [ "$mode" = tools ]; then
  echo "all checks of the unpacked release passed with no compiler on the system ($checks checks)"
elif [ "$mode" = wasm ]; then
  echo "all checks of the unpacked release passed with an Emscripten on the system ($checks checks)"
else
  echo "all checks of conforma build passed with the compiler of the system ($checks programs built and compared)"
fi
