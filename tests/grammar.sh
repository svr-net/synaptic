#!/bin/sh
# The English grammar of grammar/, one file a space loads: every entry it holds is found through the index, none is a stem, and saved
# again it is the same file (tests/grammar/index.conforma); and the sentences of tests/grammar/english.txt are read by it as
# tests/grammar/english.expected says, with the stems they need, tests/grammar/en.words.
#
#   sh tests/grammar.sh CONFORMA SOURCES OUT
#
# CONFORMA is the binary, SOURCES the directory of the repository, OUT where the grammar (en.grammar) and what was read (english.txt) go.
set -eu
conforma=$1 sources=$2 out=$3
work=$(mktemp -d)
cd "$sources/grammar"
"$conforma" build read.conforma -o "$work/read" > /dev/null
"$conforma" build ../tests/grammar/index.conforma -o "$work/index" > /dev/null
if "$work/index" en.grammar; then
  echo "PASS everything the grammar holds is found through the index"
else
  echo "FAIL the index does not find everything the grammar holds"
  exit 1
fi
start=$(date +%s)
"$work/read" --threads "$(nproc)" en.grammar ../tests/grammar/en.words ../tests/grammar/english.txt > "$out/english.txt"
echo "read in $(($(date +%s) - start)) s, loading the grammar included"
if diff ../tests/grammar/english.expected "$out/english.txt"; then
  echo "PASS $(wc -l < ../tests/grammar/english.txt) sentences read as expected"
else
  echo "FAIL sentences read otherwise (< expected, > read)"
  exit 1
fi
cp en.grammar "$out/"
