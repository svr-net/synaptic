#!/bin/sh
# The English grammar of grammar/: compiled from its definitions and WordNet's words, twice, to the same bytes, and the
# sentences of tests/grammar/english.txt read by it as tests/grammar/english.expected says; the forms of words, of which
# tests/grammar/forms.expected has some.
#
#   sh tests/grammar.sh CONFORMA SOURCES WORDNET OUT
#
# CONFORMA is the binary, SOURCES the directory of the repository, WORDNET that of WordNet 3.1's database files, OUT where the
# grammar (en.links), its words (words.txt), their forms (forms.txt) and what was read (english.txt) go.
set -eu
conforma=$1 sources=$2 wordnet=$3 out=$4
work=$(mktemp -d)
cd "$sources/grammar"
"$conforma" build english.conforma -o "$work/english" > /dev/null
"$conforma" build read.conforma -o "$work/read" > /dev/null
start=$(date +%s)
"$work/english" en "$wordnet" wordnet "$out/en.links" "$out/forms.txt" "$out/words.txt"
echo "made in $(($(date +%s) - start)) s"
"$work/english" en "$wordnet" wordnet "$work/again.links" "$work/again.txt" > /dev/null
if cmp "$out/en.links" "$work/again.links" && cmp "$out/forms.txt" "$work/again.txt"; then
  echo "PASS the same files give the same grammar"
else
  echo "FAIL the same files give another grammar"
  exit 1
fi
# the forms of the words forms.expected holds
cut -d ' ' -f 1 ../tests/grammar/forms.expected | sort -u > "$work/bases"
if awk 'NR == FNR { wanted[$1] = 1; next } $1 in wanted' "$work/bases" "$out/forms.txt" | diff ../tests/grammar/forms.expected -; then
  echo "PASS the forms of $(wc -l < "$work/bases") words are as expected"
else
  echo "FAIL other forms (< expected, > made)"
  exit 1
fi
start=$(date +%s)
"$work/read" "$out/en.links" ../tests/grammar/english.txt > "$out/english.txt"
echo "read in $(($(date +%s) - start)) s, putting the grammar into its space included"
if diff ../tests/grammar/english.expected "$out/english.txt"; then
  echo "PASS $(wc -l < ../tests/grammar/english.txt) sentences read as expected"
else
  echo "FAIL sentences read otherwise (< expected, > read)"
  exit 1
fi
