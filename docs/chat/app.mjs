// SYNAPTIC QA Chat: a thin view. The question goes to the engine (POST /api/store/ask, answered in this page by the
// engine in a Web Worker: site/web/static-api.mjs, site/engine.cpp): it reads the question into the read it asks, its
// elliptic CGA operators answer it -- the fact it says its source -- and it says whether it found one and why it is not
// confident. This page only draws it.

const $ = (id) => document.getElementById(id);
const state = { live: false, nodes: 0, files: [], suggested: [], from: [], history: [] };
const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const scroll = () => { const t = $('chat-thread'); t.scrollTop = t.scrollHeight; };

// ── messages ──────────────────────────────────────────────────────────────
function addMessage(who, cls, html) {
  const m = document.createElement('div');
  m.className = `chat-msg ${who === 'You' ? 'chat-msg-user' : 'chat-msg-assistant'}`;
  m.innerHTML = `<div class="chat-msg-label">${who}</div><div class="chat-bubble ${cls}">${html}</div>`;
  $('chat-thread').appendChild(m);
  scroll();
  return m;
}
const addUser = (text) => addMessage('You', '', esc(text));
const addNote = (text, cls = 'warn-bubble') => addMessage('Synaptic', cls, esc(text));

// Chips under an answer: each a button that runs `act` with its own words.
function addChips(m, label, items, act) {
  if (!items.length) return;
  const row = document.createElement('div');
  row.className = 'ans-more';
  row.innerHTML = `<span class="k">${esc(label)}</span>`;
  for (const it of items) {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'noinfo-chip';
    b.textContent = it.text;
    b.onclick = () => act(it, row);
    row.appendChild(b);
  }
  const bubble = m.querySelector('.chat-bubble'), diag = bubble.querySelector('.ans-diag');
  if (diag) bubble.insertBefore(row, diag); else bubble.appendChild(row);
}

// An answer in the conversation: remembered as a turn (the question as the store read it -- its pronouns as what the
// conversation named, so the next question's are read through it -- and the link it was read from), with the user's
// verdict, witnessed in the store (accepted: its fact kept; rejected: its denial kept, the answer no longer given).
function renderTurn(q, a) {
  const m = renderAnswer(a);
  state.history.push(a.resolved || q, a.source || a.answer);
  if (!a.lead) return;
  addChips(m, 'was this right?', [{ text: '✓ yes', ok: true }, { text: '✗ no', ok: false }], async ({ ok }, row) => {
    row.querySelectorAll('button').forEach((b) => { b.disabled = true; });
    try {
      await request('/api/store/witness', { body: { query: a.resolved || q, lead: a.lead, accepted: ok }, timeoutMs: 60000 });
      row.querySelector('.k').textContent = ok ? 'kept as taught' : 'let go';
    } catch (err) { row.querySelector('.k').textContent = 'not remembered: ' + err.message; }
  });
}

// One answer: the filler as the main line, the facts it says, a flag when it is not confident, and -- folded -- how it
// was reached, the way said, and its words.
function renderAnswer(a) {
  const how = {
    stated: 'the facts stated of what the question names close its gap: each fact\'s rotor turns the one point onto the other',
    met: 'several close the gap: the one every phrase of the question reaches by a stated fact',
    polar: 'the facts stated joining the two concepts asked of: yes or no by their polarity',
    inherited: 'through a kind fact ("x is a y") of a concept the question names',
    related: 'the way from one concept to the other, each step a stated fact',
  }[a.how] || '';
  const cue = `${a.nodes} concept${a.nodes === 1 ? '' : 's'} in the answer` + (a.how ? ` · ${a.how}` : '') + (a.confident ? '' : ' · uncertain');
  const terms = a.terms.length
    ? a.terms.map((t) => `<span class="term-chip">${esc(t)}</span>`).join('')
    : '<span class="diag-none">none beyond the question</span>';
  const prov = '<b>capsules of meaning</b> in elliptic CGA · each fact kept once, its own rotor turning its subject\'s point'
    + ' onto its object\'s · agents (question, store, concept, answer, grammar) exchanging notes, an orchestrator running'
    + ' the answer\'s program · the answer is what the stated facts close, decided by incidence · a point is a frame, no'
    + ' meaning is read from where it lies · no model · no weights · no word statistics · no document kept';
  return addMessage('Synaptic', a.confident ? '' : 'warn-bubble',
    `<div class="ans-sentence">${esc(a.answer)}</div>`
    + (a.why ? `<div class="ans-flag">${esc(a.why)}</div>` : '')
    + (a.source ? `<div class="ans-source"><span class="k">from</span> <span class="chip">${esc(a.source)}</span></div>` : '')
    + `<details class="ans-diag"><summary><span class="diag-label">Diagnostics</span><span class="diag-cue">${esc(cue)}</span></summary>`
    + `<div class="ans-diag-body">`
    + (how ? `<div class="ans-how"><span class="k">reached by</span> ${esc(how)}</div>` : '')
    + (a.chain ? `<div class="ans-chain"><span class="k">the way</span> <span class="chip">${esc(a.chain)}</span></div>` : '')
    + `<div class="ans-terms"><span class="k">read out</span>${terms}</div><div class="prov">${prov}</div></div></details>`);
}

// Nothing in the store holds the question: say so, and offer questions it answers (if any).
function renderNoInfo(query) {
  const topic = String(query || '').trim().replace(/[?.!\s]+$/, '');
  const picks = state.suggested.slice(0, 6);
  const m = addMessage('Synaptic', '',
    `<div class="ans-sentence">I don’t have anything in my knowledge base${topic ? ` about “${esc(topic)}”` : ' on that'} yet,`
    + ' so rather than piece together unrelated terms, I’ll say so plainly.</div>'
    + (picks.length
      ? '<div class="noinfo-invite">Here are some questions the current knowledge can answer:</div><div class="noinfo-suggested"></div>'
      : '<div class="noinfo-invite">Add a document from the sidebar and ask about it.</div>'));
  const host = m.querySelector('.noinfo-suggested');
  for (const q of host ? picks : []) {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'noinfo-chip';
    b.textContent = q;
    b.onclick = () => ask(q);
    host.appendChild(b);
  }
}

// ── network ───────────────────────────────────────────────────────────────
async function request(url, { body, timeoutMs = 30000 } = {}) {
  const ctl = new AbortController();
  const timer = setTimeout(() => ctl.abort(new DOMException('the connection stalled', 'TimeoutError')), timeoutMs);
  try {
    const r = await fetch(url, body === undefined ? { signal: ctl.signal } : {
      method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body), signal: ctl.signal,
    });
    const j = await r.json().catch(() => ({}));
    if (!r.ok) throw new Error(j.error || 'HTTP ' + r.status);
    return j;
  } finally { clearTimeout(timer); }
}

// ── answering ─────────────────────────────────────────────────────────────
// The question and the conversation so far go to the chat session (POST /api/store/ask); it answers once, from the
// store's facts, and says whether there is an answer to show.
async function ask(text) {
  const q = String(text).trim();
  if (!q) return;
  closeSidebar();
  $('welcome')?.remove();
  addUser(q);
  if (!state.live) { addNote('The knowledge store is unavailable, so there is nothing to answer from.'); return; }

  // The server answers at once with the engine's state while it warms; show it and re-ask when ready.
  const status = addNote('Searching the knowledge base…', 'status-bubble');
  const bubble = status.querySelector('.chat-bubble');
  let a;
  try {
    const t0 = Date.now();
    a = await request('/api/store/ask', { body: { query: q, history: state.history.slice(-6) }, timeoutMs: 60000 });
    while (a.status === 'warming') {
      if (Date.now() - t0 > 180000) throw new Error('the engine is still warming — please ask again in a moment');
      bubble.textContent = `Warming the engine… (${Math.round((Date.now() - t0) / 1000)}s)`;
      await sleep(1200);
      const st = await request('/api/store/state', { timeoutMs: 10000 }).catch(() => ({ state: 'warming' }));
      if (st.state === 'error') throw new Error(st.detail || 'the engine failed to start');
      if (st.state === 'ready') a = await request('/api/store/ask', { body: { query: q, history: state.history.slice(-6) }, timeoutMs: 60000 });
    }
  } catch (err) {
    status.remove();
    addNote('The engine could not answer that: ' + err.message + '.');
    return;
  }
  status.remove();
  if (a.found) renderTurn(q, a); else renderNoInfo(q);
}

// ── uploading ─────────────────────────────────────────────────────────────
// A file is taken from the device a chunk at a time (PART bytes, never whole), and each chunk is passed raw to the
// engine's ingest point (site/engine.cpp, syn_ingest), which reads it into facts as it arrives -- cut at a paragraph's
// end, the rest read with the next chunk -- and keeps its text nowhere; after the last the store is written and the
// chat answers from it. What the engine reads it holds in this page's memory, so of one file it reads at most MOST
// bytes -- of a larger file its first MOST bytes, and says so. With a token (Keep in svr-net/knowledge) the store is
// then committed to svr-net/knowledge as stores/uploads, by the store itself (its GitStore, through the worker).
const PART = 1 << 20;
const MOST = (navigator.deviceMemory && navigator.deviceMemory <= 4 ? 8 : 16) * 1e6;
const MB = (n) => `${(n / 1e6).toLocaleString('en', { maximumFractionDigits: n < 1e7 ? 1 : 0 })} MB`;
const isTextFile = (f) => /\.(txt|md|markdown|text|csv|log)$/i.test(f.name) || f.type.startsWith('text');
let uploading = false;

function setUpload(msg, warn) {
  const el = $('upload-status');
  el.textContent = msg;
  el.style.display = msg ? 'block' : 'none';
  el.style.color = warn ? 'var(--yellow)' : 'var(--muted)';
}

// Why reading a file stopped, said so the visitor can act on it.
function whyStopped(err, f) {
  if (err.device) {
    return `this browser could not take ${f.name} from the device (${err.message}). On a phone this happens to a file `
      + 'in a cloud folder (Google Drive, OneDrive) or one still downloading: save it to the phone itself, in Downloads, '
      + 'then add it again';
  }
  if (/unreachable|memory/i.test(err.message)) {
    return 'the engine in this page ran out of memory; reload the page to start again, and add a smaller part of the file';
  }
  return err.message;
}

// A chunk to the engine's ingest point: `end` 0 while chunks follow, 1 at the file's end, 2 where reading stops before
// it (the paragraph the last chunk cut is let go). Its answer, {paragraphs, more}.
async function ingest(bytes, end) {
  const r = await window.synapticEngine.ingest(bytes, end);
  const j = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(j.error || 'HTTP ' + r.status);
  return j;
}

// One file, streamed in chunks. `say(text)` shows how far it is. Its paragraphs, how much of it was read, and why it
// stopped early, if it did.
async function readFile(f, say) {
  const end = Math.min(f.size, MOST);
  let at = 0, paragraphs = 0, sent = 0, open = false;   // open: the engine holds chunks of it, unfinished
  if (!end) throw new Error('it has no text');
  try {
    while (at < end) {
      const b = Math.min(end, at + PART);
      let bytes;
      try {
        bytes = await f.slice(at, b).arrayBuffer();
      } catch (err) {
        throw Object.assign(new Error(err.message || String(err)), { device: true });
      }
      at = b;
      const last = at >= end;
      say(f.size > MOST ? `${MB(at)} of its first ${MB(end)} (of ${MB(f.size)})` : `${MB(at)} of ${MB(end)}`);
      if (last) open = false;   // the last chunk ends the document, whether or not it is read
      const r = await ingest(bytes, last ? (f.size <= MOST ? 1 : 2) : 0);
      open = !last;
      sent = at;
      paragraphs = r.paragraphs;
    }
    return { paragraphs, sent, whole: f.size <= MOST };
  } catch (err) {
    // What was read before it stopped is kept: the engine is told the document has ended.
    if (open) {
      const r = await ingest(new ArrayBuffer(0), 2).catch(() => null);
      if (r) return { paragraphs: r.paragraphs, sent, whole: false, stopped: whyStopped(err, f) };
    }
    throw new Error(whyStopped(err, f));
  }
}

// ── keeping in svr-net/knowledge ──────────────────────────────────────────
// The visitor's own GitHub token, typed in: held in this tab (sessionStorage) or, if asked, on this device
// (localStorage), and given to the engine's worker, which sends it to GitHub's API and nowhere else. The page holds no
// token of its own: what a public page holds, every visitor can read. With it the store reads svr-net/knowledge's
// stores/uploads (POST /api/knowledge/connect) and commits to it after each file (POST /api/knowledge/publish).
const TOKEN = 'synaptic.github-token';
const keep = { on: false };
const storages = () => [globalThis.sessionStorage, globalThis.localStorage];
function savedToken() {
  for (const s of storages()) { try { const t = s?.getItem(TOKEN); if (t) return t; } catch { /* storage refused */ } }
  return '';
}
function forgetToken() {
  for (const s of storages()) { try { s?.removeItem(TOKEN); } catch { /* storage refused */ } }
}
function saveToken(t, remember) {
  forgetToken();
  try { (remember ? localStorage : sessionStorage).setItem(TOKEN, t); } catch { /* storage refused: not kept */ }
}
function setKeep(msg, cls) {
  const el = $('keep-status');
  el.textContent = msg;
  el.className = 'keep-status' + (cls ? ' ' + cls : '');
  $('keep-forget').style.display = savedToken() ? '' : 'none';
}

async function connectKeep(token) {
  keep.on = false;
  window.synapticEngine.github(token, globalThis.__SYNAPTIC_GITHUB_API__);
  setKeep('reading svr-net/knowledge…');
  try {
    const r = await request('/api/knowledge/connect', { body: {}, timeoutMs: 600000 });
    keep.on = true;
    setKeep(r.from
      ? `Kept in svr-net/knowledge: this page answers from its ${r.from} (${Number(r.nodes).toLocaleString('en')} concepts), and what it reads is kept there.`
      : 'svr-net/knowledge holds no stores/uploads yet: the site\'s store is where it starts, and what this page reads is kept there.', 'ok');
    refreshInfo().catch(() => { /* the count updates on the next load */ });
    loadSuggested();
  } catch (err) {
    window.synapticEngine.github('');
    setKeep(`Not kept: ${err.message}.`, 'warn');
  }
}

async function publishKeep() {
  const r = await request('/api/knowledge/publish', { body: {}, timeoutMs: 600000 });
  return r.unchanged ? 'svr-net/knowledge already holds what it says' : `kept in svr-net/knowledge as stores/uploads (${r.published.slice(0, 7)})`;
}

async function upload(fileList) {
  const files = [...fileList].filter(isTextFile);
  if (!files.length) { setUpload('Only plain-text files (.txt, .md) can be added.', true); return; }
  if (!state.live) { setUpload('The knowledge store is unavailable.', true); return; }
  if (uploading) { setUpload('A file is still being read; add the next one when it is done.', true); return; }
  uploading = true;
  closeSidebar();
  $('welcome')?.remove();
  let added = 0;
  const said = [];
  try {
    for (const f of files) {
      const status = addNote(`Reading ${f.name}…`, 'status-bubble');
      const say = (how) => {
        const msg = `Reading ${f.name}: ${how}…`;
        status.querySelector('.chat-bubble').textContent = msg;
        setUpload(msg);
      };
      try {
        const r = await readFile(f, say);
        added++;
        let msg = `Read ${f.name}: ${r.paragraphs.toLocaleString('en')} paragraph${r.paragraphs === 1 ? '' : 's'}`;
        if (r.stopped) msg += ` from its first ${MB(r.sent)}, then ${r.stopped}.`;
        else if (!r.whole) {
          msg += ` from its first ${MB(r.sent)} of ${MB(f.size)}. The engine in a browser reads at most ${MB(MOST)} of one `
            + 'file; the whole file is read by the engine on a machine (synaptic-engine ingest).';
        } else msg += '.';
        status.remove();
        addNote(msg + ' Its text and its name are kept nowhere — ask about it now.', '');
        said.push(msg);
      } catch (err) {
        status.remove();
        addNote(`${f.name} was not added: ${err.message}.`);
        said.push(`Not added: ${f.name}: ${err.message}.`);
      }
    }
    if (added && keep.on) {
      const status = addNote('Keeping it in svr-net/knowledge…', 'status-bubble');
      try {
        const kept = await publishKeep();
        status.remove();
        addNote(`Its meaning is ${kept}.`, '');
        said.push(`Its meaning is ${kept}.`);
      } catch (err) {
        status.remove();
        addNote(`It was read, but not kept in svr-net/knowledge: ${err.message}. It is kept with the next file read.`);
        said.push(`Not kept in svr-net/knowledge: ${err.message}.`);
      }
    }
  } finally {
    uploading = false;
  }
  setUpload(said.join(' '), !added);
  refreshInfo().catch(() => { /* the count updates on the next load */ });
  if (added) loadSuggested();   // the store changed: what it answers may have too
}

// ── sidebar ───────────────────────────────────────────────────────────────
// The knowledge panel: the concepts the store holds (its size, from its listing alone) and the sources it was read
// from -- named beside the
// store (the source files the ingest manifest names; a document added here is named nowhere); a store whose source
// files were never named says so.
function fillKnowledge() {
  const { files, nodes } = state;
  const plural = (n, w) => `${n.toLocaleString('en')} ${w}${n === 1 ? '' : 's'}`;
  $('docs').innerHTML = !nodes
    ? '<div class="side-note">Nothing ingested yet.</div>'
    : `<div class="doc-summary">${plural(nodes, 'concept')}${files.length ? ` from ${plural(files.length, 'source')}` : ''}</div>`
      + (files.length
        ? `<div class="doc-files">${files.map((f) => `<div class="doc-file" title="${esc(f)}"><span class="doc-name">${esc(f)}</span></div>`).join('')}</div>`
        : '<div class="side-note">The store names no source files. A document added above is read into facts and named nowhere.</div>');
  $('doc-count').textContent = nodes ? `${nodes} concepts in the store` : '';
}

// The suggested questions: those the store answers (the server asks each), each group under the label it is
// offered with (a golden set's questions under its name), or a word that none of them is yet.
function fillSuggested() {
  const s = $('suggested');
  s.innerHTML = '';
  let group = '';
  state.suggested.forEach((q, i) => {
    const from = state.from[i] || '';
    if (from && from !== group) {
      const h = document.createElement('div');
      h.className = 'suggested-from';
      h.textContent = from;
      s.appendChild(h);
    }
    group = from;
    const b = document.createElement('button');
    b.textContent = q;
    if (from) b.title = from;
    b.onclick = () => ask(q);
    s.appendChild(b);
  });
  if (!state.suggested.length) s.innerHTML = '<div class="side-note">No suggested question is answered from this store. Ask about what it holds.</div>';
}

function setSidebar(open) {
  $('qa-app').classList.toggle('sidebar-open', open);
  $('sidebar-toggle')?.setAttribute('aria-expanded', open ? 'true' : 'false');
}
const closeSidebar = () => setSidebar(false);

let toastTimer;
function setStatus(dotClass, html) {
  const dot = $('status-dot');
  const toast = $('engine-status');
  dot.className = `status-dot ${dotClass}`;
  toast.innerHTML = html;
  dot.title = toast.textContent.trim();
  toast.classList.remove('toast-green', 'toast-red');
  if (dotClass === 'dot-green') toast.classList.add('toast-green');
  else if (dotClass === 'dot-red') toast.classList.add('toast-red');
  toast.classList.add('show');
  clearTimeout(toastTimer);
  if (dotClass === 'dot-green') toastTimer = setTimeout(() => toast.classList.remove('show'), 2600);
}

// The suggested questions this store answers (the server works them out once per warm, between the questions people
// ask), re-asked until they are known. A store that answers none of them still fills the section, with a word saying so.
async function loadSuggested() {
  for (let i = 0; i < 600; i++) {
    try {
      const r = await request('/api/store/suggested');
      if (r.status === 'ready') { state.suggested = r.suggested || []; state.from = r.from || []; fillSuggested(); return; }
    } catch { return; }
    await sleep(1000);
  }
}

async function refreshInfo() {
  const info = await request('/api/store/info');
  if (!info.enabled) throw new Error('the knowledge store is not available');
  state.nodes = info.nodes;
  state.files = info.files || [];
  fillKnowledge();
  return info;
}

// ── boot ──────────────────────────────────────────────────────────────────
async function boot() {
  $('keep-token').value = savedToken();
  $('keep-remember').checked = (() => { try { return !!localStorage.getItem(TOKEN); } catch { return false; } })();
  $('keep-connect').onclick = () => {
    const t = $('keep-token').value.trim();
    if (!t) { setKeep('Give a GitHub token that can write to svr-net/knowledge.', 'warn'); return; }
    saveToken(t, $('keep-remember').checked);
    connectKeep(t);
  };
  $('keep-forget').onclick = () => {
    forgetToken();
    $('keep-token').value = '';
    keep.on = false;
    window.synapticEngine.github('');
    setKeep('The token is forgotten: nothing more is kept in svr-net/knowledge.');
  };
  setKeep('');
  // The one call boot depends on, retried with growing budgets so a slow mobile link still comes up.
  const budgets = [12000, 25000, 45000, 60000];
  for (let i = 0; i < budgets.length && !state.live; i++) {
    setStatus('dot-yellow', `engine: <b>connecting to the knowledge store…</b>${i ? ` (retry ${i})` : ''}`);
    try {
      const info = await refreshInfo();
      if (!info.nodes) throw new Error('the knowledge store is empty');
      state.live = true;
      const ver = info.version ? ` · <span class="ver">${esc(info.version)}</span>` : '';
      setStatus('dot-green', `engine: <b>elliptic CGA</b> · ${info.nodes} concepts · ${esc(info.where || 'server')}${ver}`);
    } catch (err) {
      if (i === budgets.length - 1 || /not available|empty/.test(err.message)) {
        setStatus('dot-red', `engine: <b>unavailable</b> — ${esc(err.message)}`);
        break;
      }
      await sleep(1000);
    }
  }
  if (state.live) loadSuggested();
  if (state.live && savedToken()) connectKeep(savedToken());   // the visitor kept it before

  const inp = $('chat-input');
  const autogrow = () => { inp.style.height = 'auto'; inp.style.height = Math.min(inp.scrollHeight, 160) + 'px'; };
  const send = () => { const v = inp.value; inp.value = ''; autogrow(); ask(v); };
  inp.addEventListener('input', autogrow);
  inp.addEventListener('keydown', (e) => { if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); send(); } });
  $('btn-send').onclick = send;

  $('sidebar-toggle')?.addEventListener('click', () => setSidebar(!$('qa-app').classList.contains('sidebar-open')));
  $('sidebar-backdrop')?.addEventListener('click', closeSidebar);
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape') closeSidebar(); });

  const fileInput = $('file-input');
  const hint = document.querySelector('#upload-zone .upload-hint');
  if (hint) hint.innerHTML = `Drop a <b>.txt</b> or <b>.md</b> file here (of a large one, its first ${MB(MOST)} is read), or`;
  $('upload-btn').onclick = () => fileInput.click();
  // The chosen files are held until they are read: a phone may stop giving a file once its input lets it go.
  fileInput.onchange = () => {
    if (fileInput.files.length) upload(fileInput.files).finally(() => { fileInput.value = ''; });
  };
  const zone = $('upload-zone');
  for (const ev of ['dragenter', 'dragover']) zone.addEventListener(ev, (e) => { e.preventDefault(); zone.classList.add('drag-over'); });
  for (const ev of ['dragleave', 'drop']) zone.addEventListener(ev, (e) => { e.preventDefault(); zone.classList.remove('drag-over'); });
  zone.addEventListener('drop', (e) => { if (e.dataTransfer?.files?.length) upload(e.dataTransfer.files); });

}

boot();
