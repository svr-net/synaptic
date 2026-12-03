#!/usr/bin/env bash
# The knowledge engine as a command (tools/engine.cpp: ingests, questions and verdicts),
# end to end over a store of its own, each command checked by what it says and what it leaves in the store:
#   help and words; ingest (into main, into local with --local-branch, a mark committed with --mark); stat; serve (an answer
#   said as a sentence, and a question the store cannot answer); session (the JSON protocol: ready, answer, converse, an
#   unknown op, close); a gap no stated fact closes, said nothing of (what penicillin causes: no fact says it); how two
#   concepts are related, by the way the concept agents' walk composes (penicillin kills bacteria, bacteria cause
#   infection); a way through a fan-out (through the one of three objects that leads on); a test (yes / no); facts and
#   size; witness (+ keeps the answer, - keeps its denial); compact (the answers survive it); and every misuse refused
#   with a message and a failing exit: no --local, an unknown command, witness without its arguments.
#
#   tests/test_cli.sh ENGINE
set -u
engine="$1"
work="$(mktemp -d)"; trap 'rm -rf -- "${work:?}"' EXIT
store="$work/store.git"
fails=0 checks=0
ok() { checks=$((checks + 1)); if eval "$2"; then echo "ok   - $1"; else echo "FAIL - $1"; fails=$((fails + 1)); fi; }

# help, words
out="$("$engine" help 2>&1)"; ok "help says how it is used" '[[ "$out" == *ingest* && "$out" == *witness* ]]'
words="$("$engine" words)";   ok "words: the English program's function words, one a line" '[[ "$(grep -cx "the" <<<"$words")" == 1 && "$(wc -l <<<"$words")" -gt 50 ]]'

# misuse: refused, said, a failing exit
"$engine" stat >/dev/null 2>"$work/err"; rc=$?
ok "a command without --local is refused" '[[ $rc -ne 0 && -s "$work/err" ]]'
"$engine" no-such-command --local "$store" >/dev/null 2>"$work/err"; rc=$?
ok "an unknown command is refused" '[[ $rc -ne 0 && -s "$work/err" ]]'
"$engine" witness --local "$store" >/dev/null 2>"$work/err"; rc=$?
ok "witness without its arguments is refused" '[[ $rc -ne 0 && -s "$work/err" ]]'

# ingest into main, with a mark
printf 'Penicillin\tPenicillin kills bacteria. Bacteria cause infection.\n\x1e4096\nMoon\tThe moon orbits the earth.\n' >"$work/records"
"$engine" ingest --local "$store" --mark src-1 "$work/records" >/dev/null 2>&1; rc=$?
ok "ingest into main" '[[ $rc -eq 0 ]]'
mark="$(git --git-dir="$store" show main:p/src-1 2>/dev/null)"
ok "a mark committed with the records before it (p/<key>)" '[[ "$mark" == 4096 ]]'
ok "the store's names are found in it (the search below can find what is there)" 'git --git-dir="$store" grep -q -i "penicillin" main --'
ok "no record's text is kept in the store" '! git --git-dir="$store" grep -q -i -e "penicillin kills" -e "cause infection" -e "moon orbits" main --'

stat="$("$engine" stat --local "$store" 2>&1)"
ok "stat names the branches" '[[ "$stat" == *main* ]]'

# serve: an answer, and a question it cannot answer
ans="$("$engine" serve --local "$store" "What does penicillin kill?" 2>/dev/null)"
ok "serve answers from the facts" '[[ "${ans,,}" == *bacteria* ]]'
none="$("$engine" serve --local "$store" "What does quorvelline eat?" 2>/dev/null)"
ok "serve says nothing of what the store does not hold" '[[ "${none,,}" != *bacteria* ]]'

comp="$("$engine" session --local "$store" 2>/dev/null <<<$'answer\t4\tWhat does penicillin cause?\nanswer\t4\tWhat kills infection?\nclose')"
ok "a gap no stated fact closes is said nothing of: what penicillin causes, what kills infection" '[[ "$(sed -n 2p <<<"$comp")" == *\"found\":false* && "$(sed -n 3p <<<"$comp")" == *\"found\":false* ]]'
rel="$("$engine" session --local "$store" 2>/dev/null <<<$'answer\t4\tHow is penicillin related to infection?\nclose' | sed -n 2p)"
ok "how two concepts are related: the way the concept agents' walk composes, each fact said" '[[ "$rel" == *\"answer\":\"Penicillin\ kills\ bacteria.\ Bacteria\ cause*\ infection.\"* ]]'

# a way through a fan-out: penicillin kills three things; the way on to infection goes through the one of them a fact
# carries on; and a test of one of the three
printf 'Fan\tPenicillin kills bacteria. Penicillin kills fungi. Penicillin kills moulds. Bacteria cause infection.\n' >"$work/fan"
"$engine" ingest --local "$work/fan.git" "$work/fan" >/dev/null 2>&1
fan="$("$engine" session --local "$work/fan.git" 2>/dev/null <<<$'answer\t4\tHow is penicillin related to infection?\nanswer\t4\tDoes penicillin kill fungi?\nclose')"
way="$(sed -n 2p <<<"$fan")"
ok "a way through a fan-out of three: through the one that leads on" '[[ "$way" == *"kills bacteria."*"infection."* && "$way" != *fungi* && "$way" != *moulds* ]]'
ok "a test, answered yes by the fact that joins its two concepts" '[[ "$(sed -n 3p <<<"$fan")" == *\"answer\":\"Yes,\ penicillin\ kills\ fungi.\"* ]]'

# a document added to a settled store is answered at once (its concepts at their frame points); "does" names no doe
printf 'Doe\tA doe eats grass. Penicillin kills bacteria.\n' >"$work/doe"
"$engine" ingest --local "$work/doe.git" "$work/doe" >/dev/null 2>&1
"$engine" settle --local "$work/doe.git" >/dev/null 2>&1
printf 'Zorblat\tA zorblat eats blue moss.\n' >"$work/zor"
"$engine" ingest --local "$work/doe.git" "$work/zor" >/dev/null 2>&1
zor="$("$engine" session --local "$work/doe.git" 2>/dev/null <<<$'answer\t4\tWhat does a zorblat eat?\nclose' | sed -n 2p)"
ok "a document added after a settle answers: what does a zorblat eat" '[[ "$zor" == *\"answer\":\"A\ zorblat\ eats\ blue\ moss.\"* ]]'

# session: the protocol, a JSON line a request
sess="$(printf 'answer\t4\tWhat does penicillin kill?\nconverse\t4\tWhat does it cause?\tWhat does penicillin kill?\nbogus\t1\tx\nclose\n' | "$engine" session --local "$store" 2>/dev/null)"
ok "session says it is ready first" '[[ "$(head -1 <<<"$sess")" == *ready* ]]'
ok "session answers a request as one JSON line" '[[ "$(sed -n 2p <<<"$sess")" == *\"answer\"* && "$(sed -n 2p <<<"$sess")" == *bacteria* ]]'
ok "session resolves a reference from the conversation" '[[ "$(sed -n 3p <<<"$sess")" == *\"resolved\"* ]]'
ok "session says an unknown op is unknown" '[[ "$(sed -n 4p <<<"$sess")" == *error* ]]'

# facts and size
facts="$("$engine" facts --local "$store" 2>/dev/null)"
ok "facts lists what the store says, each once" '[[ "${facts,,}" == *penicillin* && "${facts,,}" == *bacteria* && "$(sort <<<"$facts" | uniq -d | wc -l)" -eq 0 ]]'
size="$("$engine" size --local "$store" 2>&1)"; rc=$?
ok "size reports the served store" '[[ $rc -eq 0 && -n "$size" ]]'

# ingest into local (--local-branch) leaves main as it was
before="$(git --git-dir="$store" rev-parse main)"
printf 'Up\tStreptomycin kills bacteria.\n' | "$engine" ingest --local-branch --local "$store" >/dev/null 2>&1
ok "an ingest with --local-branch writes local, not main" '[[ "$(git --git-dir="$store" rev-parse main)" == "$before" && -n "$(git --git-dir="$store" rev-parse --verify -q local)" ]]'
ans="$("$engine" serve --local "$store" "Does streptomycin kill bacteria?" 2>/dev/null)"
ok "the served branch is local once it exists: what only local holds is answered" '[[ "${ans,,}" == *"yes, streptomycin kills bacteria"* ]]'

# witness: an answer accepted is still given; rejected, it is not, and its denial is a fact
lead() { printf 'answer\t4\t%s\nclose\n' "$1" | "$engine" session --local "$store" 2>/dev/null | sed -n 2p | sed -n 's/.*"support":\[{"node":"\([0-9a-f]*\)".*/\1/p'; }
id="$(lead "What does penicillin kill?")"
ok "an answer carries the id a verdict names it by" '[[ "$id" =~ ^[0-9a-f]{16}$ ]]'
"$engine" witness --local "$store" + "$id" "What does penicillin kill?" >/dev/null 2>&1; rc=$?
ans="$("$engine" serve --local "$store" "What does penicillin kill?" 2>/dev/null)"
ok "an accepted answer is still given" '[[ $rc -eq 0 && "${ans,,}" == *bacteria* ]]'
"$engine" witness --local "$store" - "$id" "What does penicillin kill?" >/dev/null 2>&1; rc=$?
ans="$("$engine" serve --local "$store" "What does penicillin kill?" 2>/dev/null)"
ok "a rejected answer is no longer given" '[[ $rc -eq 0 && "${ans,,}" != *bacteria* ]]'
"$engine" witness --local "$store" - 0000000000000000 "What does penicillin kill?" >/dev/null 2>&1; rc=$?
ok "a verdict on an answer not given changes nothing, and does not fail" '[[ $rc -eq 0 ]]'

# compact: the answers survive it
"$engine" compact --local "$store" >/dev/null 2>&1; rc=$?
ans="$("$engine" serve --local "$store" "What does the moon orbit?" 2>/dev/null)"
ok "compact keeps the knowledge: the same answer after it" '[[ $rc -eq 0 && "${ans,,}" == *earth* ]]'
ok "compact leaves no history" '[[ "$(git --git-dir="$store" rev-list --count main)" -eq 1 ]]'

if [ "$fails" -ne 0 ]; then echo "cli: $fails of $checks checks failed"; exit 1; fi
echo "cli: $checks checks passed"
