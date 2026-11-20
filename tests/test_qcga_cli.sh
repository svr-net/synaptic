#!/usr/bin/env bash
# The qcga command (tools/qcga.cpp) end to end on a script: a three-hop deduction and its abduction back, what a class
# induced over its members gives them, two ways opposed cancelling (and said so in the trace), a constraint sphere,
# fusion within capacity, the same digest on one thread and on four, and a bad line refused with a failing exit.
#
#   tests/test_qcga_cli.sh QCGA
set -u
qcga="$1"
work="$(mktemp -d)"; trap 'rm -rf -- "${work:?}"' EXIT
fails=0 checks=0
ok() { checks=$((checks + 1)); if eval "$2"; then echo "ok   - $1"; else echo "FAIL - $1"; fails=$((fails + 1)); fi; }
cat >"$work/kb" <<'KB'
capsule velorin 10 1
capsule tarsk 11 2
capsule fever 12 3
capsule liver 13 4
fact velorin kill tarsk
fact tarsk cause fever
fact fever damage liver
capsule robin 30 1
capsule sparrow 30 2
capsule feathers 40 3
capsule stone 50 4
induce bird robin sparrow
fact bird have feathers
capsule a 20 1
capsule b 21 2
capsule c 22 3
capsule d 23 4
fact a r b
fact a r c
fact b s d
fact c s d not
KB
run() { { cat "$work/kb"; printf '%s\n' "$@"; } | "$qcga"; }
out="$(run "deduce velorin kill cause damage")"
ok "three hops deduced, each a rotor: velorin to liver" '[[ "$out" == *"liver  |a| 1.000000"*"velorin -kill-> tarsk; tarsk -cause-> fever; fever -damage-> liver"* ]]'
out="$(run "abduce liver damage cause kill")"
ok "abduced back three hops: liver to velorin" '[[ "$out" == *"velorin  |a| 1.000000"* ]]'
out="$(run "deduce robin have" "deduce stone have")"
ok "a member has what its class has, by the class cap" '[[ "$out" == *"feathers  |a| 1.000000  phase 0.000000  via robin in bird -have-> feathers"* ]]'
ok "what lies outside the class has nothing of it" '[[ "$(sed -n "/deduce from stone/,\$p" <<<"$out")" == *"(nothing)"* ]]'
out="$(run "deduce a r s" trace)"
ok "two ways opposed cancel" '[[ "$(sed -n "/deduce from a/{n;p}" <<<"$out")" == *"(nothing)"* && "$out" == *"d cancelled by interference"* ]]'
out="$(run "deduce a r exclude c")"
ok "an exclusion sphere filters" '[[ "$out" == *"  b  |a|"* && "$out" != *"  c  |a|"* ]]'
out="$(run "capacity 10")"
ok "fusion keeps the store within capacity" '[[ "$out" == *"10 capsules held"* ]]'
one="$(run "deduce a r s" "deduce robin have" digest | tail -1)"
four="$(run "threads 4" "deduce a r s" "deduce robin have" digest | tail -1)"
ok "the same run on one thread and on four: the same digest" '[[ -n "$one" && "$one" == "$four" ]]'
printf 'bogus line\n' | "$qcga" >/dev/null 2>"$work/err"; rc=$?
ok "a bad line refused, said, a failing exit" '[[ $rc -ne 0 && -s "$work/err" ]]'
if [ "$fails" -ne 0 ]; then echo "qcga-cli: $fails of $checks checks failed"; exit 1; fi
echo "qcga-cli: $checks checks passed"
