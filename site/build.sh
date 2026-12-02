#!/usr/bin/env bash
# Assemble the GitHub Pages site -- this repository's docs/, served by Pages from main's /docs at
# svr-net.github.io/synaptic/ (the owner, 2026-11-30): the chat (site/pages) with the engine
# running in the visitor's browser -- synaptic.wasm in a Web Worker, answering the chat's /api/... requests in the page
# (site/web/static-api.mjs) -- the doc pages (site/pages/synaptic), and a copy of a published store's files. Nothing
# is served from anywhere but Pages: no server, no NAS.
#
#   site/build.sh STORE_DIR [ENGINE.wasm]       (OUT=dir to write elsewhere than docs/)
#
# The site: the doc pages at its root (the home page), the QA chat at chat/.
# STORE_DIR is a store's files (svr-net/knowledge stores/golden, say). ENGINE.wasm is a built engine; without it
# site/build-engine.sh builds one (zig 0.14 and the compute and store checkouts beside this one).
set -euo pipefail
store="$(realpath "$1")"
engine="${2:+$(realpath "$2")}"
cd "$(dirname "$0")"
[ -f "$store/q/b" ] || { echo "site/build.sh: $store holds no store (no q/b)" >&2; exit 1; }
out="$(realpath -m "${OUT:-../docs}")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
if [ -n "$engine" ]; then cp "$engine" "$work/synaptic.wasm"; else ./build-engine.sh "$work/synaptic.wasm"; fi

rm -rf "$out"
chat="$out/chat"
mkdir -p "$chat/engine/store"
cp -r pages/fonts "$out/"
# The home page (svr-net.github.io/synaptic/): the doc pages at the site's root. Their links to the chat ("../index.html")
# go to chat/, and the fonts are the site's own (fonts/).
for f in pages/synaptic/*; do
  case "$f" in
    *build.mjs) ;;
    *.html) sed -e 's|href="\.\./index\.html"|href="./chat/"|g' -e 's|"\.\./fonts/|"./fonts/|g' "$f" > "$out/$(basename "$f")" ;;
    *.css) sed 's|url(\.\./fonts/|url(fonts/|g' "$f" > "$out/$(basename "$f")" ;;
    *) cp "$f" "$out/" ;;
  esac
done
# The QA chat (svr-net.github.io/synaptic/chat/), with the engine in the page answering its requests (static-api.mjs,
# loaded before app.mjs so it is in place first). Its link to the doc pages goes to the root, its fonts are the site's.
cp pages/app.mjs pages/knowledge.json "$chat/"
sed 's|url(fonts/|url(../fonts/|g' pages/style.css > "$chat/style.css"
sed -e 's|<script type="module" src="./app.mjs"></script>|<script type="module" src="./engine/static-api.mjs"></script>\n<script type="module" src="./app.mjs"></script>|' \
    -e 's|href="\./synaptic/index\.html"|href="../"|' -e 's|"\./fonts/|"../fonts/|g' pages/index.html > "$chat/index.html"
grep -q 'engine/static-api.mjs' "$chat/index.html" || { echo "site/build.sh: the chat page's app.mjs tag was not found" >&2; exit 1; }
grep -q 'href="../"' "$chat/index.html" || { echo "site/build.sh: the chat page's link to the doc pages was not found" >&2; exit 1; }
cp web/wasi.mjs web/worker.mjs web/static-api.mjs "$work/synaptic.wasm" "$chat/engine/"

# The store's files, and the manifest the worker reads them by (each path and its size).
(cd "$store" && find . -type f ! -path './.git/*' ! -name 'README*' | sed 's|^\./||' | LC_ALL=C sort) > "$work/files"
while read -r p; do mkdir -p "$chat/engine/store/$(dirname "$p")"; cp "$store/$p" "$chat/engine/store/$p"; done < "$work/files"
version="synaptic $(git rev-parse --short HEAD)"
node -e '
const fs = require("fs");
const [list, dir, version] = process.argv.slice(1);
const files = fs.readFileSync(list, "utf8").trim().split("\n").map((path) => ({ path, bytes: fs.statSync(dir + "/" + path).size }));
fs.writeFileSync(dir + "/manifest.json", JSON.stringify({ version, files }, null, 1) + "\n");
' "$work/files" "$chat/engine/store" "$version"
touch "$out/.nojekyll"   # served as is: no Jekyll build of the files
echo "site/build.sh: $out ($(du -sh "$out" | cut -f1)): the chat, the doc pages, the engine and $(wc -l < "$work/files") store files"
