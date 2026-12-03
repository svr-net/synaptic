// The engine (synaptic.wasm, web/engine.cpp) in a Web Worker. All it does: fetch the engine and the published store's
// files, seed them into the engine and open it, then hand each request the page passes ("METHOD PATH\nBODY") to the
// engine's syn_api, and each chunk of a document (raw bytes) to its syn_ingest, and post back what it says ("STATUS
// JSON"). Every route, check and answer is the engine's.
//
// The store's host (store/src/mem_store.cpp, the import synstore.http): one request to GitHub's REST API at a time,
// made here synchronously (a worker may), with the visitor's token -- given by the page, held here, sent to GitHub's
// API and nowhere else; the engine never holds it.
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

const github = { api: 'https://api.github.com', token: '' };
let answered = new Uint8Array(0);   // the last answer GitHub gave, for synstore.http_read
const text = (p, n) => dec.decode(mem().slice(p, p + n));
const storeHost = {
  http(method, methodLen, path, pathLen, accept, acceptLen, body, bodyLen) {
    answered = new Uint8Array(0);
    if (!github.token) { answered = enc.encode('no token: give one under "Keep in svr-net/knowledge"'); return 0; }
    const xhr = new XMLHttpRequest();
    try {
      xhr.open(text(method, methodLen), github.api + text(path, pathLen), false);
      xhr.responseType = 'arraybuffer';
      xhr.setRequestHeader('authorization', `Bearer ${github.token}`);
      xhr.setRequestHeader('accept', text(accept, acceptLen));
      xhr.setRequestHeader('x-github-api-version', '2022-11-28');
      if (bodyLen) xhr.setRequestHeader('content-type', 'application/json');
      xhr.send(bodyLen ? mem().slice(body, body + bodyLen) : null);
    } catch (err) {
      answered = enc.encode(String(err && err.message || err));
      return 0;
    }
    answered = new Uint8Array(xhr.response || new ArrayBuffer(0));
    return xhr.status;
  },
  http_len: () => answered.length,
  http_read: (dst) => { mem().set(answered, dst); },
};

async function boot(base) {
  say('loading the engine');
  const { instance } = await WebAssembly.instantiateStreaming(fetch(new URL('synaptic.wasm', base)),
    { wasi_snapshot_preview1: wasiImports(() => instance.exports.memory), synstore: storeHost });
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
onmessage = async ({ data: { id, base, request, chunk, last, token, api } }) => {
  if (base) { ready = boot(base); ready.catch(() => {}); return; }
  if (token !== undefined) { github.token = token; if (api) github.api = api; return; }
  try {
    await ready;
    let out;
    if (chunk) {   // a document's next chunk, its bytes as the page took them off the device
      const bytes = new Uint8Array(chunk);
      const p = x.syn_alloc(bytes.length);
      mem().set(bytes, p);
      out = said(x.syn_ingest(p, bytes.length, last || 0));
      x.syn_free(p);
    } else {
      const p = put(enc.encode(request));
      out = said(x.syn_api(p));
      x.syn_free(p);
    }
    postMessage({ id, status: +out.slice(0, 3), body: out.slice(4) });
  } catch (err) {
    postMessage({ id, status: 503, body: JSON.stringify({ error: String(err && err.message || err) }) });
  }
};
