#!/bin/sh
# The English grammar of grammar/ and the words that go with it: compiled from its definitions and WordNet's words, twice, to
# the same bytes; the grammar holds none of those words (tests/grammar/apart.conforma); the sentences of
# tests/grammar/english.txt are read by both as tests/grammar/english.expected says; the forms of words, of which
# tests/grammar/forms.expected has some. The second time by a build that counts the lines of english.conforma that run
# (`conforma build --lines`, gcov): 95 of 100 at least.
#
#   sh tests/grammar.sh CONFORMA SOURCES WORDNET OUT
#
# CONFORMA is the binary, SOURCES the directory of the repository, WORDNET that of WordNet 3.1's database files, OUT where the
# grammar (en.links), its words (en.words, and as text words.txt), their forms (forms.txt), the patterns they fill
# (patterns.txt) and what was read (english.txt) go.
set -eu
conforma=$1 sources=$2 wordnet=$3 out=$4
work=$(mktemp -d)
cd "$sources/grammar"
"$conforma" build english.conforma -o "$work/english" > /dev/null
"$conforma" build read.conforma -o "$work/read" > /dev/null
start=$(date +%s)
"$work/english" en "$wordnet" wordnet "$out/en.links" "$out/en.words" "$out/forms.txt" "$out/patterns.txt" "$out/words.txt"
echo "made in $(($(date +%s) - start)) s"
mkdir "$work/counts"
printf '#!/bin/sh\nexec g++ "$@" -O1 --coverage -fprofile-abs-path -dumpdir %s/\n' "$work/counts" > "$work/counting"
chmod +x "$work/counting"
"$conforma" build --lines --cxx "$work/counting" english.conforma -o "$work/counted" > /dev/null
"$work/counted" en "$wordnet" wordnet "$work/again.links" "$work/again.words" "$work/again.txt" > /dev/null
if cmp "$out/en.links" "$work/again.links" && cmp "$out/en.words" "$work/again.words" && cmp "$out/forms.txt" "$work/again.txt"; then
  echo "PASS the same files give the same grammar"
else
  echo "FAIL the same files give another grammar"
  exit 1
fi
ran=$(cd "$work/counts" && gcov -n ./*.gcda 2> /dev/null | grep -A 1 "^File '.*english.conforma'" | sed -n 's/^Lines executed:\([0-9]*\)\(\.[0-9]*\)\{0,1\}% of .*/\1/p')
if [ "${ran:-0}" -ge 95 ]; then
  echo "PASS $ran% of the lines of english.conforma run, 95% at least"
else
  echo "FAIL ${ran:-0}% of the lines of english.conforma run, less than 95%"
  exit 1
fi
"$conforma" build ../tests/grammar/apart.conforma -o "$work/apart" > /dev/null
if "$work/apart" "$out/en.links" "$out/words.txt" en/4.0.dict en/men.txt en/women.txt; then
  echo "PASS the grammar holds no stem and no first name"
else
  echo "FAIL the grammar holds words that are to be given to it"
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
"$work/read" --threads "$(nproc)" "$out/en.links" "$out/en.words" ../tests/grammar/english.txt > "$out/english.txt"
echo "read in $(($(date +%s) - start)) s, putting the grammar into its space included"
if diff ../tests/grammar/english.expected "$out/english.txt"; then
  echo "PASS $(wc -l < ../tests/grammar/english.txt) sentences read as expected"
else
  echo "FAIL sentences read otherwise (< expected, > read)"
  exit 1
fi
