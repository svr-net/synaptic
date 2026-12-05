// site/e2e.mjs -- end to end, live: FineWeb-edu documents fetched from the Hugging Face datasets server while the test
// runs, read into the chat in Chromium a batch at a time -- each batch a plain-text file added as a visitor adds one,
// the next batch fetched while the page reads this one -- and answered there:
//
//   * each batch's own questions -- the facts the engine's grammar memory reads in it, each fact of "be" asked as the
//     English program says it ("What is X?", gold the fact's object; /api/store/questions) -- asked before the batch is
//     read and after, each answer judged by MEANING by the engine's judge in the page (/api/store/judge: the concepts
//     each names, one capsule or carried into the other's cap by the store's senses -- never a spelling). Everything
//     that reads, answers and judges is the engine's QECGA; the test only fetches, adds files, asks and counts;
//   * after each batch, every earlier batch's questions asked again: what was learned is still answered as the store
//     grows (kept / lost / gained);
//   * one question of each batch asked through the chat itself, as a visitor types it, and its answer shown;
//   * the read's speed (MB/s), the page's errors, and the engine's own reply to each file ("Read NAME: N paragraphs").
//
// It fails where a file is not read, the chat shows no answer, or the page raises an error; the answers' quality is
// measured and printed (and written with E2E_REPORT), not a pass or a fail. Nothing of the documents is kept: they
// live in a temporary directory, removed at the end (E2E_KEEP=dir keeps them there); the page keeps what the engine
// reads -- meaning -- in its memory only, and commits nothing (no token is given).
//
//   node site/e2e.mjs                 after site/build.sh: docs/ served as Pages serves it, under /synaptic/
//   SITE_DIR=dir                      a site built elsewhere      SITE_URL=https://svr-net.github.io/synaptic/  the live site
//   FINEWEB_MB=5                      how much to read in all     BATCH_MB=1      each file added (at most 16, the page's)
//   QUESTIONS=30                      questions from each batch   FORM=desktop    or phone (a Pixel 7)
//   FINEWEB_OFFSET=0                  the dataset row to start at FINEWEB_CONFIG=sample-10BT
//   E2E_REPORT=file.json              the run, every question and answer    E2E_KEEP=dir   keep the fetched batches
import { createServer } from 'node:http';
import { createRequire } from 'node:module';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { extname, join, normalize } from 'node:path';

const env = process.env;
const totalBytes = Number(env.FINEWEB_MB || 5) * 1e6, batchBytes = Math.min(Number(env.BATCH_MB || 1), 16) * 1e6;
const perBatch = Number(env.QUESTIONS || 30), form = env.FORM || 'desktop';
const config = env.FINEWEB_CONFIG || 'sample-10BT';
let offset = Number(env.FINEWEB_OFFSET || 0);

// ---- the site, served as Pages serves it (static files under /synaptic/), unless SITE_URL names the live one
const root = normalize(env.SITE_DIR || join(import.meta.dirname, '..', 'docs'));
const prefix = '/synaptic/';
const MIME = { '.html': 'text/html', '.mjs': 'text/javascript', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json',
  '.wasm': 'application/wasm', '.woff2': 'font/woff2', '.svg': 'image/svg+xml' };
const server = createServer((req, res) => {
  const path = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (!path.startsWith(prefix)) { res.writeHead(404); res.end(); return; }
  let f = normalize(join(root, path.slice(prefix.length)));
  if (!f.startsWith(root)) { res.writeHead(403); res.end(); return; }
  if (existsSync(f) && statSync(f).isDirectory()) f = join(f, 'index.html');
  if (!existsSync(f)) { res.writeHead(404); res.end(); return; }
  res.writeHead(200, { 'content-type': MIME[extname(f)] || 'application/octet-stream' });
  res.end(readFileSync(f));
});
if (!env.SITE_URL && !existsSync(join(root, 'chat', 'engine', 'synaptic.wasm'))) {
  console.error(`e2e: no ${root}/chat/engine/synaptic.wasm (run site/build.sh)`);
  process.exit(1);
}
if (!env.SITE_URL) await new Promise((r) => server.listen(0, '127.0.0.1', r));
const site = (env.SITE_URL ? env.SITE_URL.replace(/\/?$/, '/') : `http://127.0.0.1:${server.address().port}${prefix}`) + 'chat/';

// ---- FineWeb-edu, live: rows of the Hugging Face datasets server (100 a request), their text only, documents parted
// by a blank line. A batch is the documents that make up batchBytes; the next is fetched while the page reads this one.
const API = `https://datasets-server.huggingface.co/rows?dataset=HuggingFaceFW/fineweb-edu&config=${config}&split=train`;
async function rows(at) {
  for (let attempt = 0; attempt < 7; attempt++) {
    try {
      const r = await fetch(`${API}&offset=${at}&length=100`, { signal: AbortSignal.timeout(60000) });
      if (r.ok) return (await r.json()).rows.map((x) => String(x.row.text || '').trim()).filter(Boolean);
      if (r.status !== 429 && r.status < 500) throw new Error(`the datasets server answered ${r.status}`);
    } catch (e) {
      if (attempt === 6 || /answered 4/.test(e.message)) throw e;
    }
    await new Promise((r) => setTimeout(r, 1000 * 2 ** attempt));
  }
  throw new Error('the datasets server did not answer');
}
let spare = [];
async function fetchBatch() {
  const docs = [];
  let size = 0;
  const t0 = Date.now();
  while (size < batchBytes) {
    if (!spare.length) {
      spare = await rows(offset);
      if (!spare.length) break;
      offset += spare.length;
    }
    const d = spare.shift();
    docs.push(d), size += Buffer.byteLength(d) + 2;
  }
  return { text: docs.map((d) => d + '\n\n').join(''), docs: docs.length, fetchSecs: (Date.now() - t0) / 1000 };
}

// ---- the questions a batch's own facts answer: what the page's engine reads in its text with the grammar memory alone
// (/api/store/questions -- nothing written to the store), each fact of "be" asked as the English program says it
// ("What is downy mildew?"), its gold the fact's object ("fungus"); each question once in the run, spread over the batch.
const seen = new Set();
async function questionsOf(api, text, n) {
  const found = (await api('/api/store/questions', { text })).questions.filter((x) => !seen.has(x.q));
  found.forEach((x) => seen.add(x.q));
  const step = Math.max(1, Math.floor(found.length / n));
  return { questions: found.filter((_, i) => i % step === 0).slice(0, n), candidates: found.length };
}

// ---- the browser
const { chromium, devices } = await import('playwright-core').catch(() => createRequire(import.meta.url)('playwright'));
const executablePath = env.CHROMIUM_PATH || (existsSync('/opt/pw-browsers/chromium') ? '/opt/pw-browsers/chromium' : undefined);
const browser = await chromium.launch({ executablePath, args: ['--no-sandbox'] });
const ctx = await browser.newContext(form === 'phone' ? devices['Pixel 7'] : {});
const page = await ctx.newPage();
const errors = [];
page.on('pageerror', (e) => errors.push(e.message));
page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };

const work = mkdtempSync(join(tmpdir(), 'synaptic-e2e-'));
const keep = env.E2E_KEEP;
if (keep) mkdirSync(keep, { recursive: true });
const report = { site, form, config, startOffset: offset, batchBytes, totalBytes, batches: [] };
try {
  const t0 = Date.now();
  await page.goto(site);
  await page.waitForFunction(() => document.getElementById('status-dot').classList.contains('dot-green'), null, { timeout: 180000 });
  const engine = (await page.textContent('#engine-status')).trim();
  check(true, `boot in ${Date.now() - t0} ms: "${engine}" (${form})`);
  report.engine = engine;
  const api = (path, body) => page.evaluate(async ([p, b]) => (await (await fetch(p, { method: 'POST', body: JSON.stringify(b) })).json()), [path, body]);
  const ask = async (q) => {
    const a = await api('/api/store/ask', { query: q.q, history: [] });
    const answer = a.found ? a.answer || '' : '';
    const meaning = a.found ? (await api('/api/store/judge', { question: q.q, gold: q.gold, answer })).meaning : 'silent';
    return { answer, meaning };
  };
  const tally = (as) => as.reduce((t, a) => (t[a.meaning] = (t[a.meaning] || 0) + 1, t), { right: 0, wrong: 0, silent: 0, uncheckable: 0 });
  const asked = [];   // every batch's questions, with their answers just after their batch was read
  let read = 0, k = 0;
  let next = fetchBatch();
  while (read < totalBytes) {
    const batch = await next;
    if (!batch.docs) { check(false, 'the datasets server gave no more documents'); break; }
    k++;
    const bytes = Buffer.byteLength(batch.text), name = `fineweb-${k}.txt`, file = join(work, name);
    writeFileSync(file, batch.text);
    if (keep) writeFileSync(join(keep, name), batch.text);
    if (read + bytes < totalBytes) next = fetchBatch();   // the next batch, live, while this one is read
    const { questions, candidates } = await questionsOf(api, batch.text, perBatch);
    const before = [];
    for (const q of questions) before.push(await ask(q));
    // read: the file added as a visitor adds one
    const tRead = Date.now();
    await page.setInputFiles('#file-input', file);
    await page.waitForFunction((n) => new RegExp(`^Read ${n}: |^Not added: ${n}|${n} was not added`).test(document.getElementById('upload-status').textContent)
      || [...document.querySelectorAll('.chat-msg-assistant')].some((e) => e.textContent.includes(`${n} was not added`)), name, { timeout: 1800000 });
    const secs = (Date.now() - tRead) / 1000;
    const said = (await page.textContent('#upload-status')).trim();
    read += bytes;
    check(said.startsWith(`Read ${name}: `), `batch ${k}: ${(bytes / 1e6).toFixed(2)} MB, ${batch.docs} documents (fetched in ${batch.fetchSecs.toFixed(1)} s), read in ${secs.toFixed(1)} s (${(bytes / 1e6 / secs).toFixed(2)} MB/s): "${said.slice(0, 90)}"`);
    // its own questions, after
    const after = [];
    for (const q of questions) after.push(await ask(q));
    const t = tally(after), was = tally(before);
    console.log(`     its ${questions.length} questions (of ${candidates} its facts give): before ${was.right} right; after ${t.right} right, ${t.wrong} wrong, ${t.silent} silent, ${t.uncheckable} uncheckable`);
    after.forEach((a, i) => { if (a.meaning === 'right' || a.meaning === 'wrong') console.log(`       ${a.meaning === 'right' ? '+' : '-'} ${questions[i].q} -> "${a.answer.slice(0, 140)}" (gold "${questions[i].gold}")`); });
    // every earlier batch's again: kept, lost, gained
    const again = { kept: 0, lost: 0, gained: 0, changed: 0, asked: 0 };
    for (const e of asked) {
      const a = await ask(e.q);
      again.asked++;
      if (e.last.meaning === 'right' && a.meaning === 'right') again.kept++;
      else if (e.last.meaning === 'right') again.lost++;
      else if (a.meaning === 'right') again.gained++;
      if (a.answer !== e.last.answer) again.changed++;
      e.last = a;
    }
    if (again.asked) console.log(`     the ${again.asked} earlier questions again: ${again.kept} still right, ${again.lost} no longer, ${again.gained} newly right; ${again.changed} answers changed`);
    questions.forEach((q, i) => asked.push({ q, batch: k, first: after[i], last: after[i] }));
    // one through the chat, as a visitor asks it
    const q = questions.find((_, i) => after[i].meaning === 'right')?.q || questions[0]?.q || 'What is DNA?';
    const n0 = await page.$$eval('.chat-msg-assistant', (e) => e.length);
    await page.fill('#chat-input', q);
    await page.press('#chat-input', 'Enter');
    await page.waitForFunction((n) => document.querySelectorAll('.chat-msg-assistant:not(:has(.status-bubble))').length > n && !document.querySelector('.status-bubble'), n0, { timeout: 180000 });
    const shown = await page.$$eval('.chat-msg-assistant', (e) => {   // the answer as the chat shows it: its sentence, or its reply
      const last = e[e.length - 1];
      return ((last && (last.querySelector('.ans-sentence') || last.querySelector('.chat-bubble') || last)).textContent || '').trim();
    });
    check(shown.length > 0, `     asked in the chat: "${q}" -> "${shown.slice(0, 120)}"`);
    report.batches.push({ batch: k, bytes, documents: batch.docs, fetchSecs: batch.fetchSecs, readSecs: secs, said, candidates,
      before: was, after: t, again, questions: questions.map((x, i) => ({ ...x, before: before[i], after: after[i] })) });
  }
  // the run
  const all = tally(asked.map((e) => e.last)), first = tally(asked.map((e) => e.first));
  const secs = report.batches.reduce((s, b) => s + b.readSecs, 0);
  console.log(`e2e: ${(read / 1e6).toFixed(2)} MB of FineWeb-edu (${config}, rows ${report.startOffset}-${offset - 1 - spare.length}) read in ${secs.toFixed(1)} s (${(read / 1e6 / secs).toFixed(2)} MB/s) in ${report.batches.length} files;`);
  console.log(`     ${asked.length} questions: just after their batch ${first.right} right, ${first.wrong} wrong, ${first.silent} silent, ${first.uncheckable} uncheckable; at the end ${all.right} right, ${all.wrong} wrong, ${all.silent} silent, ${all.uncheckable} uncheckable`);
  Object.assign(report, { read, readSecs: secs, endOffset: offset - spare.length, justAfter: first, atEnd: all });
} catch (e) {
  check(false, `e2e stopped: ${e.message}`);
} finally {
  check(errors.length === 0, `no page error${errors.length ? ': ' + errors.slice(0, 3).join(' | ') : ''}`);
  report.errors = errors;
  if (env.E2E_REPORT) writeFileSync(env.E2E_REPORT, JSON.stringify(report, null, 1));
  rmSync(work, { recursive: true, force: true });
  await browser.close();
  server.close();
}
console.log(failed ? `e2e: ${failed} failed` : 'e2e: all passed');
process.exit(failed ? 1 : 0);
