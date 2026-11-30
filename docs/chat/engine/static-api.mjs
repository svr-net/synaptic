// The chat's server, in the page: each request app.mjs makes to /api/... is passed as it is to the engine
// (synaptic.wasm in a Web Worker, worker.mjs), which routes and answers it as server/server.mjs would. What a visitor
// adds changes only this page's copy of the store, and is gone when the page is closed.
const base = new URL('./', import.meta.url);
const worker = new Worker(new URL('worker.mjs', base), { type: 'module' });
const waiting = new Map();
let next = 0;
worker.onmessage = ({ data }) => {
  if (data.progress) {   // while the engine starts, the status line says what it is doing
    const toast = document.getElementById('engine-status');
    if (toast && !toast.classList.contains('toast-green')) toast.innerHTML = `engine: <b>${data.progress}…</b> (in this browser)`;
    return;
  }
  waiting.get(data.id)(new Response(data.body, { status: data.status, headers: { 'content-type': 'application/json' } }));
  waiting.delete(data.id);
};
worker.postMessage({ base: base.href });

const fetchOver = window.fetch.bind(window);
window.fetch = (input, init = {}) => {
  const url = typeof input === 'string' ? input : input.url;
  if (!url.startsWith('/api/')) return fetchOver(input, init);
  return new Promise((resolve) => {
    const id = ++next;
    waiting.set(id, resolve);
    worker.postMessage({ id, request: `${(init.method || 'GET').toUpperCase()} ${url}\n${init.body || ''}` });
  });
};

const note = document.querySelector('#qa-sidebar .side-note');
if (note) note.textContent = 'A file is read into facts in this browser — its text and its name are kept nowhere — and answers '
  + 'once the engine has read it. What you add or mark right or wrong changes only this page\'s copy of the store, '
  + 'and is gone when the page is closed.';
