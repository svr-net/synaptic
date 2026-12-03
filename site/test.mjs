// The GitHub Pages site (site/build.sh: this repository's docs/) in a real browser, served as Pages serves
// it -- static files under /synaptic/, nothing else: the doc pages at its root (the home page), the chat at chat/ -- and Chromium driving the chat, whose every /api/... request is answered in the page
// by the engine (synaptic.wasm in a Web Worker) on the site's copy of the store.
//
//   * boot: the status goes green, says the engine runs in this browser, with the store's concept count;
//   * the suggested questions come (those the store answers); one asked renders exactly what the in-page API answers;
//   * a question about something no fact names renders the "nothing on that" reply;
//   * a document dropped in is read in the page, and the answer to a question about it means what the document says
//     (judged by meaning in the page: the engine's judge, /api/store/judge); the answer accepted is kept as taught;
//   * the doc pages open from the chat's header link;
//   * no request leaves the site (no server, no NAS) and the page raises no error.
//   * PAGES_GOLDEN=DIR: the golden sets (svr-net/store's synaptic_tools fetch-golden: DIR/<set>/corpus.txt, gold.json):
//     every question whose gold lines the passages hold asked in the page, and its answer judged by MEANING against the
//     gold answer by the engine's judge (the store's concepts: one capsule, or carried into the other's cap by its
//     "be" / "kind" senses -- never a spelling). Every right and every wrong answer printed with its question and gold,
//     the count by set; it fails where the engine judges nothing, and where the answers are worse than the baseline
//     (site/golden-meaning.json: fewer right or more wrong -- a ratchet raised by every fix), the goal (all right, none
//     wrong) said with the distance to it.
//
//   * kept in svr-net/knowledge: a GitHub of this test's own (its Git data API, in memory; nothing reaches GitHub). A
//     wrong token is refused; with the right one the page reads svr-net/knowledge (no stores/uploads yet: the site's
//     store is the start), a file streamed in chunks is read and committed by the store (GitStore::publishDir, through
//     the worker) as stores/uploads, fast-forward, the rules file and README kept, no p/ and no sentence of the file in
//     any blob; a new page with the token remembered reads stores/uploads back and answers the file's fact from it.
//
//   node site/test.mjs        (after site/build.sh; SITE_DIR=dir to test a site elsewhere than docs/; SITE_URL=url to
//                              test a published site, e.g. https://svr-net.github.io/synaptic/)
import { createServer } from 'node:http';
import { createHash } from 'node:crypto';
import { existsSync, readFileSync, readdirSync, statSync } from 'node:fs';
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
// GitHub's Git data API as the store's GitStore uses it in a browser (store/src/mem_store.cpp), for svr-net/knowledge
// alone, in memory: what the page commits can be read back and searched. The token it takes is "test-token".
function gitHubHere() {
  const sha1 = (b) => createHash('sha1').update(b).digest('hex');
  const blobs = new Map(), trees = new Map(), commits = new Map(), log = [];
  const blob = (b) => { const id = sha1(Buffer.concat([Buffer.from(`blob ${b.length}\0`), b])); blobs.set(id, b); return id; };
  const tree = (m) => { const id = sha1(JSON.stringify([...m].sort())); trees.set(id, m); return id; };
  const start = sha1('start');
  commits.set(start, { tree: tree(new Map([['CLAUDE.md', blob(Buffer.from('the rules'))],
    ['stores/uploads/README.md', blob(Buffer.from('# stores/uploads'))]])), parents: [] });
  const ref = { main: start };
  const server = createServer(async (req, res) => {
    const send = (status, body) => {
      res.writeHead(status, { 'access-control-allow-origin': '*', 'access-control-allow-headers': 'authorization, accept, content-type, x-github-api-version',
        'access-control-allow-methods': 'GET, POST, PATCH', 'content-type': Buffer.isBuffer(body) ? 'application/octet-stream' : 'application/json' });
      res.end(Buffer.isBuffer(body) ? body : JSON.stringify(body));
    };
    if (req.method === 'OPTIONS') return send(204, {});
    if (req.headers.authorization !== 'Bearer test-token') return send(401, { message: 'Bad credentials' });
    const chunks = [];
    for await (const c of req) chunks.push(c);
    const body = chunks.length ? JSON.parse(Buffer.concat(chunks)) : null;
    const path = new URL(req.url, 'http://x').pathname.replace('/repos/svr-net/knowledge', '');
    let m;
    if (path === '/git/ref/heads/main') return send(200, { object: { sha: ref.main } });
    if ((m = path.match(/^\/git\/commits\/(\w+)$/))) return send(200, { sha: m[1], tree: { sha: commits.get(m[1]).tree } });
    if ((m = path.match(/^\/git\/trees\/(\w+)$/))) {
      return send(200, { sha: m[1], truncated: false, tree: [...trees.get(m[1])].map(([p, sha]) => ({ path: p, mode: '100644', type: 'blob', sha })) });
    }
    if ((m = path.match(/^\/git\/blobs\/(\w+)$/))) return send(200, blobs.get(m[1]));
    if (path === '/git/blobs') return send(201, { sha: blob(Buffer.from(body.content, 'base64')) });
    if (path === '/git/trees') {
      const t = new Map(trees.get(body.base_tree));
      for (const e of body.tree) if (e.sha === null) t.delete(e.path); else t.set(e.path, e.sha);
      return send(201, { sha: tree(t) });
    }
    if (path === '/git/commits') {
      const id = sha1(JSON.stringify(body) + commits.size);
      commits.set(id, { tree: body.tree, parents: body.parents, message: body.message });
      return send(201, { sha: id });
    }
    if (path === '/git/refs/heads/main' && req.method === 'PATCH') {
      if (body.force !== false || commits.get(body.sha)?.parents[0] !== ref.main) return send(422, { message: 'Update is not a fast forward' });
      ref.main = body.sha;
      log.push(body.sha);
      return send(200, { object: { sha: body.sha } });
    }
    return send(404, { message: 'Not Found' });
  });
  const files = () => new Map([...trees.get(commits.get(ref.main).tree)].map(([p, id]) => [p, blobs.get(id)]));
  return { server, files, log, start, commits };
}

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

// Kept in svr-net/knowledge (see the top of this file).
async function keptInKnowledge() {
  const gh = gitHubHere();
  await new Promise((r) => gh.server.listen(0, '127.0.0.1', r));
  const api = `http://127.0.0.1:${gh.server.address().port}`;
  const ctx = await browser.newContext();
  await ctx.addInitScript((u) => { globalThis.__SYNAPTIC_GITHUB_API__ = u; }, api);
  const errors = [];
  const open = async () => {
    const p = await ctx.newPage();
    p.on('pageerror', (e) => errors.push(e.message));
    await p.goto(site);
    await p.waitForFunction(() => document.getElementById('status-dot').classList.contains('dot-green'), null, { timeout: 120000 });
    return p;
  };
  const keepSaid = (p, re) => p.waitForFunction((r) => new RegExp(r).test(document.getElementById('keep-status').textContent), re.source,
    { timeout: 120000 }).then(async () => (await p.textContent('#keep-status')).trim());
  try {
    let p = await open();
    await p.fill('#keep-token', 'not-the-token');
    await p.click('#keep-connect');
    const refused = await keepSaid(p, /Not kept/);
    check(/Bad credentials/.test(refused), `a wrong token: "${refused}"`);

    await p.fill('#keep-token', 'test-token');
    await p.check('#keep-remember');
    await p.click('#keep-connect');
    const fresh = await keepSaid(p, /^(Kept|svr-net)/);
    check(/holds no stores\/uploads yet/.test(fresh), `the token: "${fresh}"`);

    // a 2.6 MB file, streamed in chunks: read, then committed by the store as stores/uploads
    const filler = 'The sky is blue.\n\n'.repeat(Math.ceil((1 << 20) / 18));
    const text = filler + 'A quibbit eats red moss.\n\n' + filler + filler.slice(0, 600000);
    await p.setInputFiles('#file-input', { name: 'quibbit.txt', mimeType: 'text/plain', buffer: Buffer.from(text) });
    await p.waitForFunction(() => /svr-net\/knowledge|Not kept|not added/.test(document.getElementById('upload-status').textContent), null,
      { timeout: 600000 });
    const said = (await p.textContent('#upload-status')).trim();
    check(/kept in svr-net\/knowledge as stores\/uploads/.test(said), `a ${(text.length / 1e6).toFixed(1)} MB file: "${said}"`);
    const files = gh.files(), paths = [...files.keys()];
    const commit = gh.commits.get(gh.log[0] || '') || {};
    check(gh.log.length === 1 && commit.parents?.[0] === gh.start && !/quibbit/.test(commit.message || ''),
      `one commit on main, fast-forward from where it was: "${commit.message}"`);
    check(files.has('stores/uploads/q/b') && files.has('stores/uploads/c/codec') && !paths.some((f) => f.startsWith('stores/uploads/p/')),
      `stores/uploads published: ${paths.filter((f) => f.startsWith('stores/uploads/')).join(', ')}`);
    check(String(files.get('CLAUDE.md')) === 'the rules' && String(files.get('stores/uploads/README.md')) === '# stores/uploads',
      'the rules file and the directory\'s README as they were');
    const holding = paths.filter((f) => /eats red moss|The sky is blue/.test(files.get(f).toString('latin1')));
    check(holding.length === 0, `no sentence of the file in any of its ${paths.length} files`);
    await p.close();

    // a new page, the token remembered: stores/uploads read back, and the file's fact answered from it
    p = await open();
    const back = await keepSaid(p, /^(Kept|svr-net|Not kept)/);
    check(/answers from its stores\/uploads/.test(back), `a new page: "${back}"`);
    const a = await p.evaluate(async () => (await (await fetch('/api/store/ask', { method: 'POST',
      body: JSON.stringify({ query: 'What does a quibbit eat?', history: [] }) })).json()));
    const judged = await p.evaluate(async (answer) => (await (await fetch('/api/store/judge', { method: 'POST',
      body: JSON.stringify({ question: 'What does a quibbit eat?', gold: 'red moss', answer }) })).json()), a.answer || '');
    check(judged.meaning === 'right', `from stores/uploads: "${a.answer}" means "red moss": ${judged.meaning}`);
    await p.click('#keep-forget');
    const gone = await p.evaluate(() => localStorage.getItem('synaptic.github-token') || sessionStorage.getItem('synaptic.github-token'));
    check(!gone, `forgotten: "${(await p.textContent('#keep-status')).trim()}"`);
    check(errors.length === 0, `no page error while keeping${errors.length ? ': ' + errors.slice(0, 3).join(' | ') : ''}`);
  } finally {
    await ctx.close();
    gh.server.close();
  }
}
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
  const readOf = (name) => page.waitForFunction((n) => document.getElementById('upload-status').textContent.startsWith(`Read ${n}: `),
    name, { timeout: 300000 });
  await readOf('zorblat.txt');
  check(true, `upload: "${(await page.textContent('#upload-status')).trim()}"`);
  await page.fill('#chat-input', 'What does a zorblat eat?');
  const n0 = await page.$$eval('.chat-msg-assistant', (e) => e.length);
  await page.press('#chat-input', 'Enter');
  await page.waitForFunction((n) => document.querySelectorAll('.chat-msg-assistant:not(:has(.status-bubble))').length > n
    && !document.querySelector('.status-bubble'), n0, { timeout: 60000 });
  const after = (await page.$$eval('.chat-msg-assistant .ans-sentence', (e) => e.map((x) => x.textContent))).pop();
  const judgeIn = (p, question, gold, answer) => p.evaluate(async (b) => (await (await fetch('/api/store/judge', { method: 'POST',
    body: JSON.stringify(b) })).json()), { question, gold, answer });
  const moss = await judgeIn(page, 'What does a zorblat eat?', 'blue moss', after);
  check(!before.found && moss.meaning === 'right', `after the upload: "${after}" means the document's "blue moss": ${moss.meaning} (before: found=${before.found})`);
  const yes = page.locator('.chat-msg-assistant').last().locator('button', { hasText: 'yes' });
  await yes.click();
  await page.waitForFunction(() => [...document.querySelectorAll('.ans-more .k')].some((k) => k.textContent === 'kept as taught'), null, { timeout: 120000 });
  check(true, 'the answer accepted: kept as taught');

  // a document larger than a part (1 MiB): sent in parts, each cut at a paragraph's end -- the paragraph that the first
  // part's end falls in is read whole in the second
  const fact = 'A quibbit eats red moss.';
  const filler = 'The sky is blue.\n\n'.repeat(Math.ceil((1 << 20) / 18));
  const big = filler.slice(0, (1 << 20) - 10) + '\n\n' + fact + '\n\n' + filler.slice(0, 300000);
  const beforeBig = await askVia('What does a quibbit eat?');
  await page.setInputFiles('#file-input', { name: 'quibbit.txt', mimeType: 'text/plain', buffer: Buffer.from(big) });
  await readOf('quibbit.txt');
  const bigSaid = (await page.textContent('#upload-status')).trim();
  const afterBig = await askVia('What does a quibbit eat?');
  const red = await judgeIn(page, 'What does a quibbit eat?', 'red moss', afterBig.answer || '');
  check(!beforeBig.found && red.meaning === 'right' && !/first/.test(bigSaid),
    `a ${(big.length / 1e6).toFixed(1)} MB file in parts: "${bigSaid}"; then "${afterBig.answer}" means "red moss": ${red.meaning}`);

  if (process.env.PAGES_GOLDEN) {
    const dir = process.env.PAGES_GOLDEN;
    const asked = [];   // {set, q, gold}: each golden question whose gold lines the passages hold
    for (const set of readdirSync(dir).sort()) {
      if (!existsSync(join(dir, set, 'corpus.txt'))) continue;
      const lines = readFileSync(join(dir, set, 'corpus.txt'), 'utf8').split('\n');
      for (const x of JSON.parse(readFileSync(join(dir, set, 'gold.json'), 'utf8'))) {
        if (!(x.gold_lines || []).some((j) => j >= 0 && j < lines.length && lines[j].trim())) continue;
        asked.push({ set, q: String(x.q).split(/\s+/).join(' ').trim(), gold: String(x.ans ?? '').split(/\s+/).join(' ').trim() });
      }
    }
    const fresh = await browser.newPage();   // the store as published (no upload, no witness)
    await fresh.goto(site);
    await fresh.waitForFunction(() => document.getElementById('status-dot').classList.contains('dot-green'), null, { timeout: 120000 });
    const judged = await fresh.evaluate(async (all) => {
      const out = [];
      for (const { q, gold } of all) {
        const a = await (await fetch('/api/store/ask', { method: 'POST', body: JSON.stringify({ query: q, history: [] }) })).json();
        const answer = a.found ? a.answer : '';
        const j = await (await fetch('/api/store/judge', { method: 'POST', body: JSON.stringify({ question: q, gold, answer }) })).json();
        out.push({ answer, meaning: j.meaning });
      }
      return out;
    }, asked);
    const by = {};
    const tally = (k, m) => { by[k] ??= { right: 0, wrong: 0, silent: 0, uncheckable: 0 }; by[k][m] = (by[k][m] || 0) + 1; };
    judged.forEach((j, i) => {
      tally(asked[i].set, j.meaning), tally('all', j.meaning);
      if (j.meaning === 'right' || j.meaning === 'wrong')
        console.log(`  ${j.meaning.padEnd(5)} ${asked[i].set}: ${asked[i].q} | gold: ${asked[i].gold.slice(0, 80)} | answered: ${j.answer.slice(0, 80)}`);
    });
    for (const [k, t] of Object.entries(by)) {
      const n = t.right + t.wrong + t.silent;
      console.log(`  ${k.padEnd(15)} ${String(n).padStart(4)} judged | right ${t.right} | wrong ${t.wrong} | silent ${t.silent} | ${t.uncheckable} not judgeable`);
    }
    const all = by.all || { right: 0, wrong: 0, silent: 0 };
    const unjudged = judged.filter((j) => !['right', 'wrong', 'silent', 'uncheckable'].includes(j.meaning)).length;
    check(unjudged === 0 && judged.length === asked.length, `golden, by meaning: every answer judged by the engine (${asked.length - unjudged} of ${asked.length})`);
    check(all.right + all.wrong + all.silent > 0, `golden, by meaning: questions judged (${all.right + all.wrong + all.silent})`);
    // the ratchet (site/golden-meaning.json): never fewer right answers, never more wrong ones than the last merge; the
    // goal -- every judged question right, none wrong -- reported, the distance to it said
    const base = JSON.parse(readFileSync(join(import.meta.dirname, 'golden-meaning.json'), 'utf8'));
    check(all.right >= base.right, `golden, by meaning: right answers not fewer than the baseline (${all.right}, baseline ${base.right})`);
    check(all.wrong <= base.wrong, `golden, by meaning: wrong answers not more than the baseline (${all.wrong}, baseline ${base.wrong})`);
    console.log(`  goal: every judged question right and none wrong -- ${all.right} of ${all.right + all.wrong + all.silent} right, ${all.wrong} wrong`);
    if (all.right > base.right || all.wrong < base.wrong) console.log(`  better than the baseline: raise site/golden-meaning.json to {"right": ${all.right}, "wrong": ${all.wrong}}`);
  }

  if (!live) await keptInKnowledge();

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
