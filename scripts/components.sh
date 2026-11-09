#!/usr/bin/env bash
# The components synaptic is built against -- svr-net/compute and store -- each its main, cloned into DIR (one
# directory each, sources only), read with KNOWLEDGE_TOKEN, passed as a header so it never lands in a URL or a log.
# CI's own: locally, sibling checkouts (../compute, ../store) serve.
#
#   scripts/components.sh DIR
set -euo pipefail
out="$1"
[ -n "${KNOWLEDGE_TOKEN:-}" ] || {
  echo "components: no KNOWLEDGE_TOKEN -- a read-only token for compute and store, added to this repository under" \
       "Settings > Secrets and variables > Actions (a secret is per repository)" >&2; exit 1; }
mkdir -p "$out"
out="$(cd "$out" && pwd)"
# Outside any checkout, with only this token: actions/checkout leaves the job's own token as
# http.https://github.com/.extraheader in the checkout's config, and git would send both (an empty value resets the list).
header="Authorization: Basic $(printf 'x-access-token:%s' "$KNOWLEDGE_TOKEN" | base64 | tr -d '\n')"
cd "$(mktemp -d)"
for c in compute store; do
  rm -rf "${out:?}/$c"
  git -c "http.https://github.com/.extraheader=" -c "http.https://github.com/.extraheader=$header" \
    clone -q --depth 1 --single-branch -b main "https://github.com/svr-net/$c" "$out/$c"
  echo "components: svr-net/$c $(git -C "$out/$c" rev-parse --short HEAD)"
  rm -rf "${out:?}/$c/.git"
done
