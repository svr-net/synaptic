#!/bin/sh
# Holds the runs the docker target `coverage` measured to passing: fails (exit 1) when one of the
# four (the unit tests, tests/cli.sh, tests/native.sh, tests/site.sh) failed or is not there. The
# target itself notes a failed run and still writes its reports; the CI job `coverage` runs this
# on what it wrote.
#
#   tests/coverage_runs.sh <what the target wrote (runs.txt, test.txt)>
set -u
out=$1
failed=0
for run in "unit tests" tests/cli.sh tests/native.sh tests/site.sh; do
  line=$(grep "^$run.*: exit [0-9]*, " "$out/runs.txt")
  case $line in
    *": exit 0, "*) echo "passed: $line" ;;
    "") echo "FAILED: $run: no such run in $out/runs.txt"; failed=1 ;;
    *) echo "FAILED: $line"; failed=1 ;;
  esac
done
if [ $failed -ne 0 ] && [ -f "$out/test.txt" ]; then
  grep '^  failed: ' "$out/test.txt" | sort -u
fi
exit $failed
