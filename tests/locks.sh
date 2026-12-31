#!/bin/sh
# No lock in the source, C++ or JavaScript (src/wasm.cpp holds what a page runs): threads wait by spinning and compare-exchange
# alone (Backoff, Signal and SpinWord in include/synaptic/common.hpp). A line that uses a mutex, a guard or a lock of one, a
# condition variable, a semaphore, a barrier, a latch, a futex or std::atomic's sleep on one, a lock of pthread or of the browser,
# or Atomics.wait is named, and the check fails. What stands after // is not looked at.
#
#   tests/locks.sh <the repository>
set -u
cd "$1" || exit 2
files=$(find src include site/assets meaning/meaning.js -type f \( -name '*.[ch]pp' -o -name '*.h' -o -name '*.js' -o -name '*.synaptic' \)) || exit 1
# shellcheck disable=SC2086
awk '
  { code = $0; sub(/(^|[^:])\/\/.*/, "", code) }   # not the // of an address
  code ~ /mutex|lock_guard|(unique|scoped|shared)_lock|condition_variable|semaphore|call_once|once_flag/ ||
  code ~ /std::(barrier|latch)|<(barrier|latch)>|pthread_(rwlock|spin|cond|barrier)|sem_(init|wait|timedwait|trywait)|mtx_(init|lock)/ ||
  code ~ /futex|notify_(one|all)|atomic_(flag_)?wait|Atomics\.wait|navigator\.locks/ { print "FAIL  " FILENAME ":" FNR ": " $0; bad = 1 }
  END { if (!bad) print "ok    no lock in " ARGC - 1 " files, " NR " lines"; exit bad }
' $files
