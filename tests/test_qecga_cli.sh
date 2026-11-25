#!/usr/bin/env bash
# qecga_cli (tools/qecga_cli.cpp) end to end on a script: a capsule shown grade by grade; three hops deduced and abduced
# back; a class induced over two branches on two agents, and what it has, its members have; two ways antiphase cancelling
# (said in the trace); an exclusion sphere; the moving instructions (rotate onto another capsule, then its facts); fusion
# within a budget; the state saved, loaded and answering alike; the same digest on one thread and four; a bad line
# refused with a failing exit.
#
#   tests/test_qecga_cli.sh QECGA_CLI
set -u
cli="$1"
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
capsule flock 29 9
capsule robin 30 1
capsule sparrow 30 2
capsule feathers 40 3
capsule stone 50 4
fact flock member robin
fact flock member sparrow
capsule a 20 1
capsule b 21 2
capsule c 22 3
capsule d 23 4
fact a r b
fact a r c
fact b s d
fact c s d not
KB
run() { { cat "$work/kb"; printf '%s\n' "$@"; } | "$cli"; }
out="$(run "show velorin")"
ok "a capsule shown grade by grade: amplitude, point, orientation, cap" '[[ "$out" == *"grade 0 scalar: 1.000000e0"* && "$out" == *"grade 1 point:"*"e16"* && "$out" == *"grade 4 cap (OPNS):"* ]]'
out="$(run "deduce velorin kill cause damage" "abduce liver damage cause kill")"
ok "three hops deduced by rotors" '[[ "$out" == *"liver  |a| 1.000000  phase 0.000000  via velorin -kill-> tarsk; tarsk -cause-> fever; fever -damage-> liver"* ]]'
ok "and abduced back by their reverses" '[[ "$out" == *"velorin  |a| 1.000000"* ]]'
out="$(run "run flock : focus member emit interfere induce" "fact {robin,sparrow} have feathers" "deduce robin have" "deduce stone have")"
ok "a class induced over branches on two agents" '[[ "$out" == *"{robin,sparrow}  |a| 1.414214"* ]]'
ok "what the class has, its members have" '[[ "$out" == *"feathers  |a| 1.000000  phase 0.000000  via robin in {robin,sparrow} -have-> feathers"* ]]'
ok "what lies outside it has nothing of it" '[[ "$(sed -n "/deduce from stone/{n;p}" <<<"$out")" == *"(nothing)"* ]]'
out="$(run "deduce a r s" trace)"
ok "two ways antiphase cancel" '[[ "$(sed -n "/deduce from a/{n;p}" <<<"$out")" == *"(nothing)"* && "$out" == *"d cancelled by interference"* ]]'
out="$(run "run a : focus r exclude c")"
ok "an exclusion sphere filters" '[[ "$out" == *"  b  |a|"* && "$out" != *"  c  |a|"* ]]'
out="$(run "fact tarsk spread stone" "run velorin : rotate velorin tarsk 9 focus spread")"
ok "a moving instruction: off its own place, a point finds no facts" '[[ "$out" == *"(nothing)"* ]]'
theta="$(run "run velorin : focus kill" trace | sed -n 's/.*velorin -kill-> tarsk: R P ~R, theta \([0-9.]*\).*/\1/p' | head -1)"
out="$(run "fact tarsk spread stone" "run velorin : rotate velorin tarsk $theta focus spread")"
ok "a moving instruction: turned onto tarsk by its own angle, tarsk's facts apply" '[[ "$out" == *"stone  |a| 1.000000"* ]]'
out="$(run "budget 10")"
ok "fusion within a budget" '[[ "$out" == *"10 capsules held"* ]]'
run "save $work/state" >/dev/null
out="$(printf 'load %s\ndeduce velorin cause\ndeduce velorin kill cause damage\n' "$work/state" | "$cli")"
ok "the state loaded, its predicates by their saved labels, answers alike" '[[ "$out" == *"loaded 13 capsules, 9 facts"* && "$out" == *"liver  |a| 1.000000  phase 0.000000  via velorin -kill-> tarsk"* ]]'
one="$(run "deduce a r s" "deduce velorin kill cause damage" digest | tail -1)"
four="$(run "threads 4" "deduce a r s" "deduce velorin kill cause damage" digest | tail -1)"
ok "the same digest on one thread and four" '[[ -n "$one" && "$one" == "$four" ]]'
printf 'bogus\n' | "$cli" >/dev/null 2>"$work/err"; rc=$?
ok "a bad line refused, said, a failing exit" '[[ $rc -ne 0 && -s "$work/err" ]]'
if [ "$fails" -ne 0 ]; then echo "qecga-cli: $fails of $checks checks failed"; exit 1; fi
echo "qecga-cli: $checks checks passed"
