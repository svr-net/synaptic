// The engine (synaptic.wasm, web/engine.cpp) in a Web Worker. All it does: fetch the engine and the published store's
// files, seed them into the engine and open it, then hand each request the page passes ("METHOD PATH\nBODY") to the
// engine's syn_api and post back what it says ("STATUS JSON"). Every route, check and answer is the engine's.
import { wasiImports } from './wasi.mjs';

const enc = new TextEncoder(), dec = new TextDecoder();
let x;
const mem = () => new Uint8Array(x.memory.buffer);
function put(bytes) {
  const p = x.syn_alloc(bytes.length + 1);
  mem().set(bytes, p);
  mem()[p + bytes.length] = 0;
  return p;
}
const said = (p) => dec.decode(mem().subarray(p, p + x.syn_result_len()));
const say = (detail) => postMessage({ progress: detail });

async function boot(base) {
  say('loading the engine');
  const { instance } = await WebAssembly.instantiateStreaming(fetch(new URL('synaptic.wasm', base)),
    { wasi_snapshot_preview1: wasiImports(() => instance.exports.memory) });
  x = instance.exports;
  x._initialize();
  const manifest = await (await fetch(new URL('store/manifest.json', base))).json();
  const files = [...manifest.files.map((f) => ['store/' + f.path, f.path]), ['../knowledge.json', 'site/knowledge.json']];
  let got = 0;
  say('fetching the store');
  const bytes = await Promise.all(files.map(async ([url]) => {
    const r = await fetch(new URL(url, base));
    if (!r.ok) throw new Error(`${url}: HTTP ${r.status}`);
    const b = new Uint8Array(await r.arrayBuffer());
    say(`fetching the store (${++got} of ${files.length} files)`);
    return b;
  }));
  files.push([null, 'site/version']);
  bytes.push(enc.encode(manifest.version || ''));
  files.forEach(([, path], i) => {
    const pp = put(enc.encode(path)), bp = put(bytes[i]);
    x.syn_seed(pp, bp, bytes[i].length);
    x.syn_free(pp);
    x.syn_free(bp);
  });
  say('opening the store');
  const opened = JSON.parse(said(x.syn_open()));
  if (!opened.ready) throw new Error(opened.error || 'the store did not open');
}

let ready;
onmessage = async ({ data: { id, base, request } }) => {
  if (base) { ready = boot(base); ready.catch(() => {}); return; }
  try {
    await ready;
    const p = put(enc.encode(request));
    const out = said(x.syn_api(p));
    x.syn_free(p);
    postMessage({ id, status: +out.slice(0, 3), body: out.slice(4) });
  } catch (err) {
    postMessage({ id, status: 503, body: JSON.stringify({ error: String(err && err.message || err) }) });
  }
};
