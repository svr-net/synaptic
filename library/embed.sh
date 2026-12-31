#!/bin/sh
# Prints the C++ that holds the library: the text of every module in this folder, `list.synaptic` as `std:list`. The build
# makes generated/library.cpp of it and compiles that with the sources in src/ (CMakeLists.txt, Makefile, docs/building.md):
#   sh library/embed.sh > library.cpp
set -eu
LC_ALL=C
export LC_ALL
cd "$(dirname "$0")"
echo '// Made by library/embed.sh of the modules in library/.'
echo '#include "synaptic/ast.hpp"'
echo
echo '// The standard asks a compiler for texts of 65,536 bytes at least, of which clang warns; GCC and clang take any length.'
echo '#pragma GCC diagnostic ignored "-Woverlength-strings"'
echo
echo 'namespace synaptic {'
echo
echo 'const std::vector<LibraryModule>& library_modules() {'
echo '  static const std::vector<LibraryModule> modules = {'
for file in *.synaptic; do
  printf '      {"std:%s", R"synaptic(' "${file%.synaptic}"
  cat "$file"
  echo ')synaptic"},'
done
echo '  };'
echo '  return modules;'
echo '}'
echo
echo '}  // namespace synaptic'
