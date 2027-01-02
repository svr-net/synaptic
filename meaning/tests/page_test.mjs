// The page in a real browser: the site (a directory, served here on a loopback port, or a deployed URL) opened in Chrome
// without a window. Once loaded, the page checks itself: it puts an example into a branch of its own, asks it, and writes "ok"
// in #selfcheck when what follows is in the answer. Then this test uses the page as a reader would: puts its text, asks,
// finds, and puts a FineWeb-Edu sample when the site has one. With EXPECT_BUILD, the footer must name that commit. Then the
// page again with ?math=gpu, where the browser's WebGPU runs the engine's kernels if it has one (EXPECT_WEBGPU=1: it must):
// the page checks itself the same, and an answer is the CPU's. Before that storage.html, whose drawing of a whole index must hold what the
// engine keeps, and walkthrough.html, which replays recorded output: its sentences and questions are put to the site's engine, and what
// it shows must be what the engine says. And brain.html, told and asked as a reader would: the thought must
// reach the answer, a contradiction be seen, and what it was told be there after a reload and gone once it is told to forget.
//   node meaning/tests/page_test.mjs SITE_DIR|URL    (playwright-core; CHROME: the browser's path, else the installed Chrome)
// A URL is that of ask.html. Its query (?build=COMMIT after a deploy) goes with every page and file asked for here, so that no copy of the
// site before is judged in place of the new one.
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { extname, join, resolve } from 'node:path';
import { createRequire } from 'node:module';

const require = createRequire(import.meta.url);
let pw;
try { pw = require('playwright-core'); } catch { pw = require('playwright'); }
const target = process.argv[2];
if (!target) { console.error('usage: node meaning/tests/page_test.mjs SITE_DIR|URL'); process.exit(2); }
const release = /RELEASE: String = "([^"]+)"/.exec(await readFile(new URL('../src/engine/program.synaptic', import.meta.url), 'utf8'))[1];
let url = target, server;
if (!/^https?:/.test(target)) {
  const root = resolve(target), types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json', '.css': 'text/css', '.svg': 'image/svg+xml' };
  server = createServer(async (req, res) => {
    try {
      const path = join(root, decodeURIComponent(new URL(req.url, 'http://x').pathname).replace(/^\/$/, '/index.html'));
      if (!path.startsWith(root)) throw new Error('outside');
      const body = await readFile(path);
      res.writeHead(200, { 'content-type': types[extname(path)] || 'application/octet-stream', 'content-length': body.length });
      res.end(body);
    } catch { res.writeHead(404); res.end(); }
  });
  await new Promise(ok => server.listen(0, '127.0.0.1', ok));
  url = `http://127.0.0.1:${server.address().port}/ask.html`;
}
// another page or file of the site, with the same query
const at = (file, more = '') => { const u = new URL(file, url); u.search = [new URL(url).search.slice(1), more].filter(Boolean).join('&'); return u.href; };
let failed = 0;
const check = (what, ok, why = '') => { console.log((ok ? 'ok ' : 'FAIL ') + what + (ok ? '' : ': ' + why)); if (!ok) failed = 1; };
// --enable-unsafe-webgpu: WebGPU, which a browser without a window keeps behind the flag.
const browser = await pw.chromium.launch({ ...(process.env.CHROME ? { executablePath: process.env.CHROME } : { channel: 'chrome' }),
                                           args: ['--enable-unsafe-webgpu'] });
try {
  const page = await browser.newPage();
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  await page.goto(url);
  await page.waitForFunction(() => document.getElementById('selfcheck').textContent !== '', null, { timeout: 60000 }).catch(() => {});
  check('the page checked itself', await page.textContent('#selfcheck') === 'ok', (await page.textContent('#selfcheck')) + ' ' + errors.join('; '));
  check("the engine's version is shown", await page.textContent('#version') === release, await page.textContent('#version'));
  if (process.env.EXPECT_BUILD) {
    const short = process.env.EXPECT_BUILD.slice(0, 7);
    check('the footer names commit ' + short, (await page.textContent('#build')).includes(short), await page.textContent('#build'));
  }
  await page.waitForFunction(() => document.querySelectorAll('#nest circle.sph').length > 0, null, { timeout: 60000 }).catch(() => {});
  const spheres = await page.evaluate(() => document.querySelectorAll('#nest circle.sph').length);
  check('the example space is drawn', spheres >= 5, spheres + ' ' + await page.textContent('#space-pick'));
  await page.evaluate(() => [...document.querySelectorAll('#nest circle.sph')].find(c => c.textContent.startsWith('dog ('))?.dispatchEvent(new MouseEvent('click')));
  const picked = await page.textContent('#space-pick');
  check('a sphere picked shows what holds it, by the links', picked.includes('Held by (over): mammal, animal') && /Held by \(over\):[^.]*pet/.test(picked) && picked.includes('poodle'), picked);
  // dog lies in mammal and in pet: drawn inside both circles, where they cross
  const lens = await page.evaluate(() => {
    const c = Object.fromEntries([...document.querySelectorAll('#nest circle.sph')].map(e => [e.textContent.split(' (')[0], { x: +e.getAttribute('cx'), y: +e.getAttribute('cy'), r: +e.getAttribute('r') }]));
    const inside = (a, b) => Math.hypot(a.x - b.x, a.y - b.y) + a.r <= b.r + 0.5;
    return c.dog && c.mammal && c.pet ? [inside(c.dog, c.mammal), inside(c.dog, c.pet), inside(c.pet, c.mammal) || inside(c.mammal, c.pet)].join(' ') : 'missing';
  });
  check('a sphere in two holders is drawn where they cross', lens === 'true true false', lens);
  await page.evaluate(() => [...document.querySelectorAll('#nest circle.sph')].find(c => c.textContent.startsWith('pet ('))?.dispatchEvent(new MouseEvent('click')));
  const pet = await page.textContent('#space-pick');
  check('a sphere picked shows what it crosses', /Crosses: [^.]*mammal/.test(pet) && /Crosses: [^.]*animal/.test(pet), pet);
  const press = async (on, button) => {
    await on.evaluate(() => { document.getElementById('out').textContent = ''; });
    await on.click('#' + button);
    await on.waitForFunction(() => document.getElementById('out').textContent !== '' && document.getElementById('status').textContent === '', null, { timeout: 120000 });
    return on.textContent('#out');
  };
  const run = async (button, part) => {
    const out = await press(page, button);
    check(button, out.includes(part), out.slice(0, 400));
    return out;
  };
  // the page opens with a question to the example answered; a kind of question shows what it takes, and no more
  check('a first answer is there', (await page.textContent('#out')).includes('Marie Curie be born in Warsaw') && await page.inputValue('#branch') === 'example', await page.textContent('#out'));
  // the example has a branch of its own: another text goes into the branch named before it, and so does a file
  const example = await page.inputValue('#text');
  const goesTo = async () => { await page.fill('#text', 'A wren is a bird.'); await run('put', 'wrote'); await page.fill('#text', example); return page.inputValue('#branch'); };
  const first = await goesTo();
  await page.fill('#branch', 'page-own');
  await press(page, 'examples button');
  const between = await page.inputValue('#branch'), second = await goesTo();
  check("a reader's own text goes into their own branch, not the example's", [first, between, second].join(' ') === 'main example page-own', [first, between, second].join(' '));
  await press(page, 'examples button');
  await page.evaluate(() => { document.getElementById('out').textContent = ''; });
  await page.setInputFiles('#file-in', { name: 'birds.txt', mimeType: 'text/plain', buffer: Buffer.from('A heron is a bird.') });
  await page.waitForFunction(() => document.getElementById('out').textContent !== '' && document.getElementById('status').textContent === '', null, { timeout: 60000 });
  check('a file is read into it too, and can be chosen again', (await page.textContent('#out')).startsWith('put birds.txt\nread ') && await page.inputValue('#branch') === 'page-own' && await page.inputValue('#file-in') === '', await page.textContent('#out'));
  await page.focus('#put'); await page.keyboard.press('Tab');
  check('the keyboard reaches the button for a file', await page.evaluate(() => document.activeElement.id) === 'file-in', await page.evaluate(() => document.activeElement.outerHTML));
  const takes = {};
  for (const kind of ['ask', 'path', 'impact', 'like', 'findings', 'find']) { await page.click('#' + kind); takes[kind] = await page.evaluate(() => ['name', 'kind', 'name2'].filter(id => document.getElementById(id).offsetParent).join(' ')); }
  check('each kind of question shows what it takes', JSON.stringify(takes) === JSON.stringify({ ask: 'name', path: 'name name2', impact: 'name', like: 'name', findings: '', find: 'name kind name2' }), JSON.stringify(takes));
  check('a question in words stays with Ask, and the others get a name', await page.inputValue('#name') === 'Marie Curie', await page.inputValue('#name'));
  await page.waitForFunction(() => document.getElementById('status').textContent === '', null, { timeout: 60000 });
  await page.fill('#branch', 'page-test');
  await page.fill('#name2', 'Warsaw');
  await run('put', 'wrote');
  await run('find', 'Marie Curie be born in Warsaw');   // the fields as the page fills them in
  const cpuAsk = await run('ask', 'Marie Curie be born in Warsaw');
  await page.click('#find');
  await page.fill('#name', '?'); await page.fill('#name2', 'Warsaw');
  await run('go', 'Marie Curie be born in Warsaw');
  await page.fill('#name', 'Marie Curie'); await page.fill('#name2', 'Europe');
  await run('path', 'Poland be located in Europe');
  await run('findings', 'denied, yet follows');
  await run('verify', 'ok: ');
  // the questions beside the example text: a branch of its own, the fields filled in, and an answer
  const asked = async (label, ...parts) => {
    await page.evaluate(() => { document.getElementById('out').textContent = ''; });
    await page.click(`#examples button:text-is("${label}")`);
    await page.waitForFunction(() => document.getElementById('out').textContent !== '' && document.getElementById('status').textContent === '', null, { timeout: 60000 }).catch(() => {});
    const out = await page.textContent('#out');
    check('the question "' + label + '"', parts.every(p => out.includes(p)), out.slice(0, 400));
  };
  await asked('What is toxic?', 'lead be toxic to child', 'toxicity of mercury', 'toxicity = toxic + -ity');
  await asked('Who produces what?', 'Norway produce oil', 'producer = produce + -er');
  await asked('What is a producer?', 'produce + -er', 'production');
  await asked('Is a poodle an animal?', 'mammal');
  await asked('Where was Marie Curie born?', 'Marie Curie be born in Warsaw');
  await asked('Who discovered polonium?', 'Marie Curie discover polonium');   // "She discovered polonium, ..."
  await asked('Which metal is toxic to children?', 'lead be toxic to child');
  await asked('What joins Marie Curie and Europe?', 'Poland be located in Europe');
  // the index: whatever is typed, its entry and where that is kept; and every part of it counted
  const entry = async press => {
    await page.evaluate(() => { document.getElementById('entry-out').textContent = ''; });
    await press();
    await page.waitForFunction(() => document.getElementById('entry-out').textContent !== '' && document.getElementById('status').textContent === '', null, { timeout: 60000 }).catch(() => {});
    return page.textContent('#entry-out');
  };
  for (const [name, is, kept] of [['MV', 'u:MV\n  is         a link of the grammar', 'the language'], ['-ness', '-ness\n  is         a suffix', 'the language'],
                                  ['modal', '=modal\n  is         a list or a rule of phrases', 'the language'], ['whales', 's:whale\n  is         a stem, a form of one or a name', 'the store'],
                                  ['Marie Curie', 'Marie Curie\n  is         a name of the texts', 'the store'], ['1867', '1867\n  is         a figure of the texts', 'the store']]) {
    const told = await entry(async () => { await page.fill('#entry', name); await page.press('#entry', 'Enter'); });
    check(`the index: "${name}" and where it is kept`, told.includes(is + '\n  kept in    ' + kept + '\n'), told.slice(0, 300));
  }
  const parts = await entry(() => page.click('#count'));
  check('the index: every part of it is counted and found', parts.includes('every one is found through the index'), parts);
  console.log('measured: ' + parts.trim().split('\n').at(-1).replace(/ +/g, ' '));
  await page.fill('#branch', 'page-test');
  // the whole branch drawn: only names (and a tree's world), and from one of them on into its own space
  const drawn = () => page.waitForFunction(() => document.getElementById('status').textContent === '' && !/^Drawing/.test(document.getElementById('space-note').textContent), null, { timeout: 60000 });
  await page.click('#draw-branch'); await drawn();
  check('what was drawn is told beside the buttons', /^Branch page-test: \d+ spheres/.test(await page.textContent('#space-note')), await page.textContent('#space-note'));
  const labels = await page.evaluate(() => [...document.querySelectorAll('#nest circle.sph')].map(e => e.textContent.split(' (')[0]));
  check('the whole branch is drawn by its names', labels.includes('mammal') && labels.length <= 100 && !labels.includes('group'), labels.join(', '));
  check('and by its kinds of link, a world of their own', labels.includes('be') && labels.includes('located'), labels.join(', '));
  // a kind of link picked shows its wordings, and leads on to the facts that say it
  await page.evaluate(() => { [...document.querySelectorAll('#nest circle.sph')].find(c => c.textContent.startsWith('located ('))?.dispatchEvent(new MouseEvent('click')); });
  const said = await page.textContent('#space-pick');
  check('a kind of link picked shows how it is worded', /Wordings in it: [^.]*be located in/.test(said), said);
  await page.evaluate(() => { document.getElementById('out').textContent = ''; [...document.querySelectorAll('#space-pick button')].find(b => b.textContent === 'Find the facts that say be located in')?.click(); });
  await page.waitForFunction(() => document.getElementById('out').textContent !== '' && document.getElementById('status').textContent === '', null, { timeout: 60000 }).catch(() => {});
  check('and leads on to the facts that say it', (await page.textContent('#out')).includes('Warsaw be located in Poland'), (await page.textContent('#out')).slice(0, 300));
  await page.fill('#name', 'Marie Curie'); await page.fill('#kind', 'is born in'); await page.fill('#name2', 'Europe');
  // a small sphere picked is drawn from near by; the names are back with the whole picture
  await page.evaluate(() => [...document.querySelectorAll('#space-pick button')].find(b => b.textContent === 'Show the whole picture')?.click());
  await page.evaluate(() => [...document.querySelectorAll('#nest circle.sph')].find(c => c.textContent.startsWith('mammal ('))?.dispatchEvent(new MouseEvent('click')));
  const on = await page.textContent('#space-pick button').catch(() => '');
  await page.click('#space-pick button'); await drawn();
  check('a sphere picked leads on to its own space', on === 'Draw the space of mammal' && /^Branch page-test, the space of mammal: \d+ (sphere|of the)/.test(await page.textContent('#space-note')), on);
  // a word of two texts: what one text says follows, what takes both is told apart, and the word is drawn as each text uses it
  await page.fill('#branch', 'two-texts');
  await page.fill('#text', 'A neuron is a cell. A cell is a part.'); await run('put', 'wrote');
  await page.fill('#text', 'A cell is a phone. A phone is a device.'); await run('put', 'wrote');
  await page.fill('#name', 'neuron');
  const neuron = await press(page, 'ask');
  check('what one text says follows, and what takes two is told apart', neuron.includes('  follows\n    neuron be part, by way of cell\n  across texts, if the name in brackets means the same in both\n    neuron be phone, by way of [cell]\n'), neuron);
  await page.click('#draw-branch'); await drawn();
  await page.evaluate(() => [...document.querySelectorAll('#nest circle.sph')].find(c => /^cell in [0-9a-f]{12}:0 \(/.test(c.textContent))?.dispatchEvent(new MouseEvent('click')));
  check('a word is drawn as a text uses it, and leads on to the space of the word', await page.textContent('#space-pick button').catch(() => '') === 'Draw the space of cell', await page.textContent('#space-pick'));
  await page.fill('#branch', 'page-test');
  // a long text is read in workers: the page goes on, and a question is answered before the reading ends
  const own = await page.inputValue('#text');
  await page.fill('#text', Array.from({ length: 160 }, (_, i) => `Chapter ${i}.\n` + own).join('\n'));
  await page.fill('#name', 'Warsaw');
  const meanwhile = await page.evaluate(async () => {
    const el = id => document.getElementById(id), wait = ms => new Promise(ok => setTimeout(ok, ms));
    let last = performance.now(), frozen = 0;
    const beat = setInterval(() => { const n = performance.now(); frozen = Math.max(frozen, n - last); last = n; }, 10);
    const was = el('branch').value;
    el('branch').value = 'long'; el('put').click();
    await wait(50);
    el('branch').value = was; el('out').textContent = ''; el('ask').click();
    while (el('out').textContent === '') await wait(10);
    const reading = el('status').textContent, answer = el('out').textContent;
    while (el('status').textContent !== '') await wait(20);
    clearInterval(beat);
    return { reading, answer, after: el('out').textContent, frozen: Math.round(frozen) };
  });
  check('a question is answered while a text is read', meanwhile.reading.startsWith('reading') && /^ask\n  in words\n(    .*\n)+Warsaw \(individual\)\n/.test(meanwhile.answer), JSON.stringify(meanwhile).slice(0, 300));
  check('what was read is told above that answer', meanwhile.after.startsWith('put into long') && meanwhile.after.includes(meanwhile.answer), meanwhile.after.slice(0, 200));
  check('the page never stands still for a second while it reads', meanwhile.frozen < 1000, meanwhile.frozen + ' ms');
  await page.fill('#text', own);
  const sample = await (await fetch(at('meaning/fineweb/rows.json'))).text();
  if (sample.length > 100) await run('fw-rows', 'wrote'); else console.log('skip FineWeb-Edu: no sample in this site');
  check('no error on the page', errors.length === 0, errors.join('; '));

  // A branch cut into sections, put through the same meaning.js: its files are in IndexedDB, each once, and go with it.
  const cut = await page.evaluate(async () => {
    const suffix = location.search, { loadMeaning } = await import(new URL('meaning/meaning.js' + suffix, location.href)), m = await loadMeaning({ suffix });
    const text = Array.from({ length: 400 }, (_, i) => `Town${i} is a town. Town${i} is located in Region${i % 20}. Region${i % 20} is a region.`).join('\n');
    const kept = () => new Promise((ok, no) => {
      const r = indexedDB.open('conforma meaning-core');   // the language's name until 6.1.1, kept in src/wasm.cpp
      r.onerror = no;
      r.onsuccess = () => {
        try {
          const q = r.result.transaction('files').objectStore('files').getAllKeys();
          q.onsuccess = () => { r.result.close(); ok(q.result); };
        } catch (e) { r.result.close(); no(e); }   // another name, and so no such store: told, not waited for
      };
    });
    const told = await m.put('page-cut', text, { section: 100 });
    const before = await kept();
    await m.put('page-gone', text.replaceAll('Town', 'Village'), { section: 100 });
    const both = (await kept()).length;
    await m.deleteBranch('page-gone');
    return { told, before, both, after: await kept(), ask: await m.ask('page-cut', 'Region3') };
  });
  check('a branch of sections is kept file by file', cut.told.includes(' sections of ') && cut.before.includes('/store/page-cut.meaning') && cut.before.filter(k => /^\/store\/sections\/..\/[0-9a-f]{64}\.(section|index)$/.test(k)).length > 3, cut.told + ' ' + cut.before.join(' '));
  check('its sections go with a branch', cut.both > cut.before.length + 3 && cut.after.join() === cut.before.join(), cut.both + ' ' + cut.after.join(' '));

  // A branch as a release up to 10.0.0 kept it, in a database of its own: the page's next visit has it in the store.
  await page.evaluate(async () => {
    const suffix = location.search, { loadMeaning } = await import(new URL('meaning/meaning.js' + suffix, location.href)), m = await loadMeaning({ persist: null, suffix });
    await m.put('page-old', 'A heron is a bird. A bird is an animal.');
    const file = await m.exportProgram('page-old');
    await new Promise((ok, no) => {
      const r = indexedDB.open('meaning', 3);
      r.onupgradeneeded = () => { for (const s of ['programs', 'sections', 'grammars']) r.result.createObjectStore(s); };
      r.onerror = no;
      r.onsuccess = () => {
        const t = r.result.transaction('programs', 'readwrite');
        t.objectStore('programs').put(file, 'page-old');
        t.oncomplete = () => { r.result.close(); ok(); };
      };
    });
  });

  // The page again in the same browser: the branch saved in IndexedDB is listed at once and answers as before, its file read when
  // it is first asked; the words come from IndexedDB, kept under their SHA-256, not downloaded again.
  const fetched = [];
  page.on('request', r => fetched.push(new URL(r.url()).pathname.replace(/^.*\//, '')));
  const t0 = Date.now();
  await page.reload();
  await page.waitForFunction(v => document.getElementById('version').textContent === v, release, { timeout: 60000 }).catch(() => {});
  console.log('measured: reloaded with a saved branch, the version shown in ' + ((Date.now() - t0) / 1000).toFixed(1) + ' s');
  await page.waitForFunction(() => document.getElementById('selfcheck').textContent !== '', null, { timeout: 60000 }).catch(() => {});
  const listed = await page.evaluate(() => [...document.querySelectorAll('#branches option')].map(o => o.value));
  check('a saved branch is listed after a reload', listed.includes('page-test'), listed.join(' '));
  await page.fill('#branch', 'page-test');
  await page.fill('#name', 'Marie Curie');   // the page opens with a question in words there
  const again = await press(page, 'ask');
  check('a saved branch answers after a reload as before', again === cpuAsk, again.slice(0, 400));
  await page.fill('#branch', 'page-old');
  await page.fill('#name', 'heron');
  const older = await press(page, 'ask');
  check('a branch kept by an earlier release is carried over', listed.includes('page-old') && older.includes('heron be animal'), listed.join(' ') + ' ' + older.slice(0, 300));
  await page.fill('#branch', 'page-cut');
  await page.fill('#name', 'Region3');
  const sectioned = await press(page, 'ask');
  check('a branch of sections answers after a reload as before', cut.ask.includes('Town3 be located in Region3') && sectioned.includes(cut.ask.trim()), sectioned.slice(0, 400));
  check('the words are not downloaded again after a reload: the store has them', fetched.includes('en.words.sha256') && !fetched.includes('en.words.gz'),
        fetched.filter(f => f.startsWith('en.')).join(' ') || 'no file of the language asked for');
  check('no error on the page after a reload', errors.length === 0, errors.join('; '));

  // The page on a phone, with a finger: what a button of the space does is seen where it is pressed, names are drawn at a size
  // that can be read, and a sphere too small for its name is brought closer.
  const phone = await (await browser.newContext({ viewport: { width: 412, height: 839 }, deviceScaleFactor: 2, isMobile: true, hasTouch: true })).newPage();
  const phoneErrors = [];
  phone.on('pageerror', e => phoneErrors.push(e.message));
  await phone.goto(url);
  await phone.waitForFunction(() => document.querySelectorAll('#nest circle.sph').length > 0 && document.getElementById('status').textContent === '', null, { timeout: 120000 }).catch(() => {});
  const seen = id => phone.evaluate(i => { const r = document.getElementById(i).getBoundingClientRect(); return r.top >= 0 && r.top < innerHeight; }, id);
  const still = () => phone.waitForFunction(() => document.getElementById('status').textContent === '', null, { timeout: 60000 });
  await phone.fill('#branch', 'main');
  await phone.tap('#draw-branch'); await still();
  const empty = await phone.textContent('#space-note');
  check('phone: a branch with nothing in it is told beside the button', /^Branch main has nothing in it yet/.test(empty) && await seen('space-note'), empty);
  await phone.tap('#space-note button'); await still();
  const now = await phone.textContent('#space-note');
  check('phone: the text there is read and drawn at once', /^Branch main: \d+ spheres/.test(now) && await seen('space-note'), now);
  const px = await phone.evaluate(() => Math.min(...[...document.querySelectorAll('#nest text')].map(t => t.getBoundingClientRect().height)));
  check('phone: names are drawn at a size that can be read', px >= 13, px + ' px high');
  const dog = () => phone.evaluate(() => { const c = [...document.querySelectorAll('#nest circle.sph')].find(e => e.textContent.startsWith('dog (')), r = c.getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2, w: r.width, named: [...document.querySelectorAll('#nest text')].some(t => t.textContent === 'dog') }; });
  await phone.locator('#nest').scrollIntoViewIfNeeded();
  const small = await dog();
  await phone.touchscreen.tap(small.x, small.y);
  const large = await dog();
  check('phone: a small sphere tapped is brought closer, with its name', small.w < 60 && large.w > 100 && large.named && /^dog \(/.test(await phone.textContent('#space-pick')),
        JSON.stringify([small, large]) + ' ' + await phone.textContent('#space-pick'));
  await phone.tap('#space-pick button:last-child');
  check('phone: and the whole picture is one tap away', Math.abs((await dog()).w - small.w) < 1, JSON.stringify(await dog()));
  await phone.evaluate(() => [...document.querySelectorAll('#nest circle.sph')].find(e => e.textContent.startsWith('dog (')).focus());
  await phone.keyboard.press('Enter');
  const held = await phone.evaluate(() => document.activeElement.textContent);
  check('a sphere is picked with the keyboard, and keeps it', held.startsWith('dog (') && (await dog()).w > 100 && /^dog \(/.test(await phone.textContent('#space-pick')), held.slice(0, 100));
  // the parts of the site are one tap away (tests/site.sh checks the menu of every page)
  const menu = await phone.evaluate(() => [...document.querySelectorAll('.site-header nav a')].map(a => { const r = a.getBoundingClientRect(); return [a.getAttribute('href'), r.width > 0 && r.right <= innerWidth].join(' '); }));
  check('phone: the menu is all on the screen', menu.join(', ') === 'index.html true, engine.html true, language.html true, ask.html true', menu.join(', '));
  check('phone: the page is no wider than the screen', await phone.evaluate(() => document.documentElement.scrollWidth <= innerWidth), '');
  check('phone: no error on the page', phoneErrors.length === 0, phoneErrors.join('; '));
  await phone.close();

  // The drawing of the whole index: its facts, its entries and the sizes of its files are what the engine gives now.
  const store = await browser.newPage();
  await store.goto(at('storage.html'));
  const whole = await store.evaluate(async () => {
    const suffix = location.search, svg = document.querySelector('.whole svg'), m = await (await import('./meaning/meaning.js' + suffix)).loadMeaning({ persist: '', suffix });
    await m.put('whole', svg.dataset.text);
    const mb = async name => ((await new Response((await fetch('./meaning/' + name + suffix)).body.pipeThrough(new DecompressionStream('gzip'))).arrayBuffer()).byteLength / 1e6).toFixed(2) + ' MB';
    return { facts: [...svg.querySelectorAll('[data-fact]')].map(f => f.dataset.fact).sort().join('; '), read: (await m.facts('whole')).trim().split('\n').map(l => l.split('\t')[0]).sort().join('; '),
             entries: [svg.dataset.entries, /^entries\t(\d+)/m.exec(await m.space('whole'))[1]], bytes: [+svg.dataset.bytes, (await m.exportProgram('whole')).length],
             drawn: svg.textContent, sizes: [await mb('en.grammar.gz'), await mb('en.words.gz')], words: (await (await fetch('./meaning/en.words.sha256' + suffix)).text()).slice(0, 8) };
  });
  check('the whole index: the facts drawn are those the engine reads', whole.facts === whole.read, 'drawn ' + whole.facts + ', read ' + whole.read);
  check('the whole index: its entries', whole.entries[0] === whole.entries[1] && whole.drawn.includes('524 entries') && whole.drawn.includes('110,810 entries'), whole.entries.join(', '));
  check('the whole index: the sizes of the files', whole.bytes[0] === whole.bytes[1] && whole.drawn.includes(whole.bytes[1] + ' bytes') && whole.sizes.every(s => whole.drawn.includes(s)) && whole.drawn.includes(whole.words), JSON.stringify([whole.bytes, whole.sizes]));
  await store.close();

  // The page step by step: the facts, the answers and the file's size it shows are what the engine gives now.
  const steps = await browser.newPage({ viewport: { width: 380, height: 800 } });
  const stepErrors = [];
  steps.on('pageerror', e => stepErrors.push(e.message));
  await steps.goto(at('walkthrough.html'));
  const shown = await steps.evaluate(() => {
    const each = (id, read) => [...document.querySelectorAll('#' + id + ' button')].map(b => { b.click(); return { asked: b.textContent, ...read() }; });
    const said = p => [...p.childNodes].filter(n => n.nodeName !== 'SMALL').map(n => n.textContent).join('') + ' @' + /at byte (\d+)/.exec(p.textContent)[1];
    return { sentences: each('sentences', () => ({ facts: [...document.querySelectorAll('#facts .fact')].map(said), links: document.querySelectorAll('#links path').length })),
             questions: each('questions', () => ({ answer: document.getElementById('answer').textContent, drawn: document.querySelectorAll('#drawn circle').length })),
             bytes: +/The file is (\d+) bytes/.exec(document.body.textContent)[1], wide: document.documentElement.scrollWidth > innerWidth };
  });
  const given = await steps.evaluate(async ({ text, questions }) => {
    const suffix = location.search, m = await (await import('./meaning/meaning.js' + suffix)).loadMeaning({ persist: null, suffix });
    await m.put('steps', text);
    const answers = [];
    for (const q of questions) {
      const [verb, a, ...rest] = q.split(' ');
      answers.push(verb === 'find' ? await m.find('steps', a, rest.join(' '), '') : verb === 'ask' ? await m.ask('steps', a) : await m.path('steps', a, rest[0]));
    }
    return { facts: await m.facts('steps'), answers, bytes: (await m.exportProgram('steps')).length };
  }, { text: shown.sentences.map(s => s.asked).join(' '), questions: shown.questions.map(q => q.asked) });
  const facts = given.facts.trim().split('\n').map(l => l.replace(/\t[0-9a-f]+:(\d+)$/, ' @$1')).sort().join('; ');
  const told = shown.sentences.flatMap(s => s.facts).sort().join('; ');
  check('steps: the facts shown are those the engine reads', told === facts, 'shown ' + told + ', read ' + facts);
  const plain = s => s.replace(/\t[0-9a-f]+:\d+/g, '').replace(/\s+/g, ' ').trim();
  shown.questions.forEach((q, i) => check('steps: ' + q.asked + ' is answered as shown', plain(q.answer) === plain(given.answers[i]), 'shown ' + plain(q.answer) + ', answered ' + plain(given.answers[i])));
  check("steps: the file's size is the one shown", shown.bytes === given.bytes, shown.bytes + ', ' + given.bytes);
  check('steps: every sentence and question is drawn', shown.sentences.length === 4 && shown.questions.length === 3 && shown.sentences.every(s => s.links > 3) && shown.questions.every(q => q.drawn > 4), JSON.stringify(shown));
  check('steps: no wider than a phone, no error on the page', !shown.wide && stepErrors.length === 0, stepErrors.join('; '));
  await steps.close();

  // The brain. It is asked what no one fact says, who "she" is, and where it was told a thing.
  const brain = await browser.newPage({ viewport: { width: 390, height: 800 } });
  const brainErrors = [];
  brain.on('pageerror', e => brainErrors.push(e.message));
  const heard = async () => {
    await brain.waitForFunction(() => document.getElementById('log').ariaBusy === 'false', null, { timeout: 120000 }).catch(() => {});
    return brain.innerText('#log > :last-child');
  };
  const say = async text => {
    await brain.fill('#said', text);
    await brain.press('#said', 'Enter');
    return heard();
  };
  await brain.goto(at('brain.html'));
  const born = await heard(), grew = await say('Rex is a poodle. A poodle is a dog. A whale is not a fish. Anna loves Rex. Anna lives in Prague.');
  check('brain: it is born with a little, and grows by what it is told', born.includes('Neurons fire pulses') && grew.startsWith('5 facts are new') && grew.includes('whale – is not – fish'), born + ' ' + grew);
  const chain = await say('Who loves a dog?'), mind = await brain.innerText('#mind');
  check('brain: a thought of several steps', ['Anna loves Rex.', 'Rex is a poodle.', 'Poodles are dogs.'].every(s => chain.includes(s)), chain);
  check('brain: what it thought of is on its mind', /Anna\s+Rex\s+poodle\s+dog/.test(mind), mind);
  await brain.click('#log > :last-child button');
  check('brain: it shows where it was told', await brain.innerText('#log mark') === 'Anna loves Rex.', await brain.innerText('#log'));
  const she = await say('Where does she live?');
  check('brain: it knows who "she" is', she.includes('Anna lives in Prague.') && (await brain.innerText('#log')).includes('Where does Anna live?'), she);
  const doubt = await say('A whale is a fish.');
  check('brain: it sees what does not go together', doubt.includes('"whale is fish" and "whale is not fish"'), doubt);
  await brain.click('#sleep');
  const slept = await heard(), who = await say('Where does she live?');
  check('brain: it sleeps, and has nothing on its mind then', slept.startsWith('I slept.') && who.includes('Whom or what do you mean?'), slept + ' ' + who);
  await brain.reload();
  const woke = await heard(), knows = await say('Who loves Rex?');
  check('brain: it remembers after a reload', woke.includes('I still know') && knows.includes('Anna loves Rex.'), woke + ' ' + knows);
  await brain.click('[data-text=family]');
  await heard();
  const worked = await say('Who is the grandmother of Peter?'), sure = /Emma, I am (\d+) % sure\./.exec(worked);
  check('brain: where no fact answers it learns how to come to it', sure && sure[1] > 50 && ['Nina is mother of Peter.', 'Emma is mother of Nina.', 'from Anna and Hugo'].every(s => worked.includes(s)), worked);
  const other = await say('Is Olga the grandmother of Peter?'), never = await say('Who sells Oslo?');
  check('brain: it says what it does not think, and what it does not know', other.includes('I do not think so. I come to Emma') && !never.includes('% sure'), other + ' ' + never);
  check('brain: no wider than a phone', !await brain.evaluate(() => document.documentElement.scrollWidth > innerWidth));
  await Promise.all([brain.waitForNavigation(), brain.click('#forget')]);
  check('brain: it forgets when told to', (await heard()).includes('I am new here'), await heard());
  check('brain: no error on the page', brainErrors.length === 0, brainErrors.join('; '));
  await brain.close();

  // The same page with the engine's kernels on the gpu chain.
  const gpu = await browser.newPage();
  const gpuErrors = [];
  gpu.on('pageerror', e => gpuErrors.push(e.message));
  await gpu.goto(at('ask.html', 'math=gpu'));
  await gpu.waitForFunction(() => document.getElementById('selfcheck').textContent !== '', null, { timeout: 120000 }).catch(() => {});
  check('math gpu: the page checked itself', await gpu.textContent('#selfcheck') === 'ok', (await gpu.textContent('#selfcheck')) + ' ' + gpuErrors.join('; '));
  const level = (await gpu.textContent('#version-foot')).replace(/^.*math /, '');
  console.log('measured: math gpu ran on ' + level);
  check('math gpu: a level of the gpu chain', /^gpu /.test(level), level);
  if (process.env.EXPECT_WEBGPU === '1') check('math gpu: the browser\'s WebGPU', level.startsWith('gpu (WebGPU'), level);
  await gpu.fill('#branch', 'page-test');
  await gpu.fill('#name', 'Marie Curie');
  await press(gpu, 'put');
  const gpuAsk = await press(gpu, 'ask');
  check('math gpu: ask answers as on the CPU', gpuAsk === cpuAsk, gpuAsk.slice(0, 400));
  check('math gpu: no error on the page', gpuErrors.length === 0, gpuErrors.join('; '));
} finally {
  await browser.close();
  if (server) server.close();
}
process.exit(failed);
