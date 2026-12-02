// The GitHub Pages site (site/build.sh: this repository's docs/) in a real browser, served as Pages serves
// it -- static files under /synaptic/, nothing else: the doc pages at its root (the home page), the chat at chat/ -- and Chromium driving the chat, whose every /api/... request is answered in the page
// by the engine (synaptic.wasm in a Web Worker) on the site's copy of the store.
//
//   * boot: the status goes green, says the engine runs in this browser, with the store's concept count;
//   * the suggested questions come (those the store answers); one asked renders exactly what the in-page API answers;
//   * a question about something no fact names renders the "nothing on that" reply;
//   * a document dropped in is read in the page and answers; the answer accepted is kept as taught;
//   * the doc pages open from the chat's header link;
//   * no request leaves the site (no server, no NAS) and the page raises no error.
//   * PAGES_NATIVE=QS.tsv,ANSWERS.jsonl[,N]: the first N questions (second column of QS.tsv) asked through the in-page
//     API must give exactly the answers the native engine gave (ANSWERS.jsonl, one {found, answer} a line).
//
//   node site/test.mjs        (after site/build.sh; SITE_DIR=dir to test a site elsewhere than docs/; SITE_URL=url to
//                              test a published site, e.g. https://svr-net.github.io/synaptic/)
import { createServer } from 'node:http';
import { existsSync, readFileSync, statSync } from 'node:fs';
import { extname, join, normalize } from 'node:path';

const root = normalize(process.env.SITE_DIR || join(import.meta.dirname, '..', 'docs'));
const prefix = '/synaptic/';
if (!process.env.SITE_URL && !existsSync(join(root, 'chat', 'engine', 'synaptic.wasm'))) { console.error(`pages: no ${root}/chat/engine/synaptic.wasm (run site/build.sh)`); process.exit(1); }
const MIME = { '.html': 'text/html', '.mjs': 'text/javascript', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json',
  '.wasm': 'application/wasm', '.woff2': 'font/woff2' };
const server = createServer((req, res) => {
  const path = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (!path.startsWith(prefix)) { res.writeHead(404); res.end(); return; }
  let file = normalize(join(root, path.slice(prefix.length)));
  if (!file.startsWith(root)) { res.writeHead(403); res.end(); return; }
  if (existsSync(file) && statSync(file).isDirectory()) file = join(file, 'index.html');
  if (!existsSync(file)) { res.writeHead(404); res.end(); return; }
  res.writeHead(200, { 'content-type': MIME[extname(file)] || 'application/octet-stream' });
  res.end(readFileSync(file));
});
// SITE_URL: the published site itself (https://svr-net.github.io/synaptic/), its own store -- nothing served here
const live = process.env.SITE_URL;
if (!live) await new Promise((r) => server.listen(0, '127.0.0.1', r));
const home = live ? live.replace(/\/?$/, '/') : `http://127.0.0.1:${server.address().port}${prefix}`;
const site = home + 'chat/';

// playwright-core where installed beside the test, else the machine's playwright
import { createRequire } from 'node:module';
const { chromium } = await import('playwright-core').catch(() => createRequire(import.meta.url)('playwright'));
const executablePath = process.env.CHROMIUM_PATH || (existsSync('/opt/pw-browsers/chromium') ? '/opt/pw-browsers/chromium' : undefined);
const browser = await chromium.launch({ executablePath, args: ['--no-sandbox'] });
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };
try {
  const page = await browser.newPage();
  const errors = [], outside = [];
  page.on('pageerror', (e) => errors.push(e.message));
  page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
  const missing = [];
  page.on('response', (r) => { if (r.status() >= 400) missing.push(`${r.status()} ${r.url()}`); });
  page.on('request', (r) => { if (!r.url().startsWith(home) && !r.url().startsWith('data:') && !r.url().startsWith('blob:')) outside.push(r.url()); });
  const t0 = Date.now();
  await page.goto(site);
  await page.waitForFunction(() => document.getElementById('status-dot').classList.contains('dot-green'), null, { timeout: 120000 });
  const status = await page.textContent('#engine-status');
  check(/elliptic CGA · \d+ concepts · in this browser/.test(status), `boot in ${Date.now() - t0} ms: "${status.trim()}"`);
  const nodes = +(status.match(/(\d+) concepts/) || [])[1];
  check(nodes > 0, `the store holds ${nodes} concepts`);

  await page.waitForSelector('#suggested button', { timeout: 120000 });
  const picks = await page.$$eval('#suggested button', (bs) => bs.map((b) => b.textContent));
  check(picks.length > 0, `suggested: ${picks.length} (${picks.slice(0, 3).join(' | ')})`);

  const askVia = (q) => page.evaluate(async (query) => (await (await fetch('/api/store/ask', { method: 'POST',
    headers: { 'content-type': 'application/json' }, body: JSON.stringify({ query, history: [] }) })).json()), q);
  const want = await askVia(picks[0]);
  await page.click('#suggested button');
  await page.waitForFunction((n) => document.querySelectorAll('.chat-msg-assistant .ans-sentence').length >= n, 1, { timeout: 60000 });
  const shown = (await page.$$eval('.chat-msg-assistant .ans-sentence', (e) => e.map((x) => x.textContent))).pop();
  check(want.found && shown === want.answer, `"${picks[0]}" -> "${shown}" (the in-page API: "${want.answer}")`);

  const none = await askVia('What does a qwxzorblat flibbertigibbet?');
  check(!none.found, 'a question nothing names finds nothing');

  // a document, read in the page
  const before = await askVia('What does a zorblat eat?');
  await page.setInputFiles('#file-input', { name: 'zorblat.txt', mimeType: 'text/plain',
    buffer: Buffer.from('A zorblat is a small animal.\n\nA zorblat eats blue moss.\nThe zorblat lives in caves.\n') });
  await page.waitForFunction(() => /Added 1 file/.test(document.getElementById('upload-status').textContent), null, { timeout: 120000 });
  check(true, `upload: "${(await page.textContent('#upload-status')).trim()}"`);
  await page.fill('#chat-input', 'What does a zorblat eat?');
  const n0 = await page.$$eval('.chat-msg-assistant', (e) => e.length);
  await page.press('#chat-input', 'Enter');
  await page.waitForFunction((n) => document.querySelectorAll('.chat-msg-assistant:not(:has(.status-bubble))').length > n
    && !document.querySelector('.status-bubble'), n0, { timeout: 60000 });
  const after = (await page.$$eval('.chat-msg-assistant .ans-sentence', (e) => e.map((x) => x.textContent))).pop();
  check(!before.found && /moss/.test(after), `after the upload: "${after}" (before: found=${before.found})`);
  const yes = page.locator('.chat-msg-assistant').last().locator('button', { hasText: 'yes' });
  await yes.click();
  await page.waitForFunction(() => [...document.querySelectorAll('.ans-more .k')].some((k) => k.textContent === 'kept as taught'), null, { timeout: 120000 });
  check(true, 'the answer accepted: kept as taught');

  if (process.env.PAGES_NATIVE) {
    const [qs, nat, n = '100'] = process.env.PAGES_NATIVE.split(',');
    const questions = readFileSync(qs, 'utf8').trim().split('\n').map((l) => l.split('\t')[1]).slice(0, +n);
    const answers = readFileSync(nat, 'utf8').trim().split('\n').map((l) => JSON.parse(l)).slice(0, +n);
    const fresh = await browser.newPage();   // the store as published (no upload, no witness)
    await fresh.goto(site);
    await fresh.waitForFunction(() => document.getElementById('status-dot').classList.contains('dot-green'), null, { timeout: 120000 });
    const got = await fresh.evaluate(async (qq) => {
      const out = [];
      for (const query of qq) {
        const a = await (await fetch('/api/store/ask', { method: 'POST', body: JSON.stringify({ query, history: [] }) })).json();
        out.push(a.found ? a.answer : '');
      }
      return out;
    }, questions);
    let same = 0;
    got.forEach((g, i) => { if (g === (answers[i].found ? answers[i].answer : '')) same++; else if (same + 5 > i) console.log('  differs:', questions[i], '|', g, '|', answers[i].answer); });
    check(same === got.length, `native answers: ${same} of ${got.length} the same`);
  }

  await page.click('a.hdr-synaptic');
  await page.waitForLoadState();
  check(page.url() === home && /SYNAPTIC/.test(await page.title()), `the chat's link to the home page: ${page.url()} "${await page.title()}"`);
  const pages = await page.$$eval('a[href$=".html"]', (as) => [...new Set(as.map((a) => a.href))]);
  for (const u of pages) await page.goto(u);
  check(pages.length >= 10, `the doc pages open: ${pages.length}`);
  await page.goto(home);
  await page.click('a[href="./chat/"]');
  await page.waitForFunction(() => document.getElementById('status-dot')?.classList.contains('dot-green'), null, { timeout: 120000 });
  check(page.url() === site, `the home page's link to the chat: ${page.url()}`);
  check(missing.length === 0, `nothing missing${missing.length ? ': ' + missing.slice(0, 3).join(' ') : ''}`);
  check(outside.length === 0, `no request leaves the site${outside.length ? ': ' + outside.slice(0, 3).join(' ') : ''}`);
  check(errors.length === 0, `no page error${errors.length ? ': ' + errors.slice(0, 3).join(' | ') : ''}`);
} finally {
  await browser.close();
  if (!live) server.close();
}
console.log(failed ? `pages: ${failed} failed` : 'pages: all passed');
process.exit(failed ? 1 : 0);
