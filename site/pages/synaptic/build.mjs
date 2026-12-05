// Static generator for the SYNAPTIC doc site shipped in this repo.
//
// Each page and section opens as a story in plain words, then turns to the technical part; the "Try it" widgets
// (synaptic.js) illustrate the mechanisms on worked examples. Every claim is calibrated to what the code implements
// today: synaptic's engine (concepts as points of adaptive S^n, facts as conformal maps -- each verb's senses, a rotor then
// a dilation -- micro programs run by virtual agents), the English program on a qecga memory of its own, the store (one
// base grouped by meaning, memory-mapped), and the QA chat. The
// prose describes what the engine does, not the identifiers it does it with. Run `node site/pages/synaptic/build.mjs` to emit the static .html files beside this script; the generated HTML is committed, so the
// pages are served with no build step.

import { writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const outDir = dirname(fileURLToPath(import.meta.url));

// Model track then engine track; order is the reading order, the pager's and the footer's.
const MODEL = [
  ['index', 'Overview', 'compass'],
  ['node', 'Facts', 'share-2'],
  ['activation', 'Meeting a Question', 'zap'],
  ['answer', 'The Answer', 'message-square-check'],
  ['learning', 'Capsules', 'graduation-cap'],
  ['grammar', 'The Grammar', 'spell-check'],
];
const ENGINE = [
  ['engine', 'The Engine', 'layers'],
  ['storage', 'The Store', 'database'],
  ['ingestion', 'Ingestion', 'hard-drive-download'],
  ['rules', 'The Rules', 'scale'],
];
const ORDER = [...MODEL, ...ENGINE];

const trackOf = (slug) => (ENGINE.some(([s]) => s === slug) ? 'engine' : 'model');
const iconOf = (slug) => ORDER.find(([s]) => s === slug)[2];

const LOGO = `<svg viewBox="0 0 16 16" aria-hidden="true"><circle cx="8" cy="8" r="6" fill="none" stroke="#58a6ff" stroke-width="1.5"/><circle cx="8" cy="8" r="1.5" fill="#58a6ff"/></svg>`;

// Icons: Lucide (lucide.dev, ISC licence), inlined as SVG so the pages load nothing extra; stroked in currentColor.
const ICONS = {
  'compass': '<circle cx="12" cy="12" r="10" /><path d="m16.24 7.76-1.804 5.411a2 2 0 0 1-1.265 1.265L7.76 16.24l1.804-5.411a2 2 0 0 1 1.265-1.265z" />',
  'share-2': '<circle cx="18" cy="5" r="3" /><circle cx="6" cy="12" r="3" /><circle cx="18" cy="19" r="3" /><line x1="8.59" x2="15.42" y1="13.51" y2="17.49" /><line x1="15.41" x2="8.59" y1="6.51" y2="10.49" />',
  'zap': '<path d="M15.914 4a1.5 1.5 0 00-2.474-1.561l-9 9A1.5 1.5 0 005.5 14h4.002a.5.5 0 01.471.666L8.086 20a1.5 1.5 0 002.475 1.56l9-9A1.5 1.5 0 0018.5 10h-3.997a.5.5 0 01-.472-.667z" />',
  'message-square-check': '<path d="M22 17a2 2 0 0 1-2 2H6.828a2 2 0 0 0-1.414.586l-2.202 2.202A.7.7 0 0 1 2 21.286V5a2 2 0 0 1 2-2h16a2 2 0 0 1 2 2z" /><path d="m9 11 2 2 4-4" />',
  'graduation-cap': '<path d="M21.42 10.922a1 1 0 0 0-.019-1.838L12.83 5.18a2 2 0 0 0-1.66 0L2.6 9.08a1 1 0 0 0 0 1.832l8.57 3.908a2 2 0 0 0 1.66 0z" /><path d="M22 10v6" /><path d="M6 12.5V16a6 3 0 0 0 12 0v-3.5" />',
  'spell-check': '<path d="m20 15-5.5 5.5L12 18" /><path d="m4 16 6-12 5.115 10.23" /><path d="M6 12h8" />',
  'layers': '<path d="M12.83 2.18a2 2 0 0 0-1.66 0L2.6 6.08a1 1 0 0 0 0 1.83l8.58 3.91a2 2 0 0 0 1.66 0l8.58-3.9a1 1 0 0 0 0-1.83z" /><path d="M2 12a1 1 0 0 0 .58.91l8.6 3.91a2 2 0 0 0 1.65 0l8.58-3.9A1 1 0 0 0 22 12" /><path d="M2 17a1 1 0 0 0 .58.91l8.6 3.91a2 2 0 0 0 1.65 0l8.58-3.9A1 1 0 0 0 22 17" />',
  'database': '<ellipse cx="12" cy="5" rx="9" ry="3" /><path d="M3 5V19A9 3 0 0 0 21 19V5" /><path d="M3 12A9 3 0 0 0 21 12" />',
  'hard-drive-download': '<path d="M12 2v8" /><path d="m16 6-4 4-4-4" /><rect width="20" height="8" x="2" y="14" rx="2" /><path d="M6 18h.01" /><path d="M10 18h.01" />',
  'scale': '<path d="M12 3v18" /><path d="m19 8 3 8a5 5 0 0 1-6 0zV7" /><path d="M3 7h1a17 17 0 0 0 8-2 17 17 0 0 0 8 2h1" /><path d="m5 8 3 8a5 5 0 0 1-6 0zV7" /><path d="M7 21h10" />',
  'book-open': '<path d="M12 5v16" /><path d="M20.001 19A2 2 0 0022 17V5a2 2 0 00-1.999-2L16 3.002A5 5 0 0012 5a5 5 0 00-4-2H4a2 2 0 00-2 2v12a2 2 0 001.999 2H8a5 5 0 014 2 5 5 0 014-2z" />',
  'cpu': '<path d="M12 20v2" /><path d="M12 2v2" /><path d="M17 20v2" /><path d="M17 2v2" /><path d="M2 12h2" /><path d="M2 17h2" /><path d="M2 7h2" /><path d="M20 12h2" /><path d="M20 17h2" /><path d="M20 7h2" /><path d="M7 20v2" /><path d="M7 2v2" /><rect x="4" y="4" width="16" height="16" rx="2" /><rect x="8" y="8" width="8" height="8" rx="1" />',
  'message-circle': '<path d="M2.992 16.342a2 2 0 0 1 .094 1.167l-1.065 3.29a1 1 0 0 0 1.236 1.168l3.413-.998a2 2 0 0 1 1.099.092 10 10 0 1 0-4.777-4.719" />',
  'package': '<path d="M11 21.73a2 2 0 0 0 2 0l7-4A2 2 0 0 0 21 16V8a2 2 0 0 0-1-1.73l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.73z" /><path d="M12 22V12" /><polyline points="3.29 7 12 12 20.71 7" /><path d="m7.5 4.27 9 5.15" />',
  'file-text': '<path d="M6 22a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h8a2.4 2.4 0 0 1 1.704.706l3.588 3.588A2.4 2.4 0 0 1 20 8v12a2 2 0 0 1-2 2z" /><path d="M14 2v5a1 1 0 0 0 1 1h5" /><path d="M10 9H8" /><path d="M16 13H8" /><path d="M16 17H8" />',
  'archive-x': '<rect width="20" height="5" x="2" y="3" rx="1" /><path d="M4 8v11a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8" /><path d="m9.5 17 5-5" /><path d="m9.5 12 5 5" />',
  'brain': '<path d="M12 18V5" /><path d="M15 13a4.17 4.17 0 01-3-4 4.17 4.17 0 01-3 4" /><path d="M17.707 6.294A3 3 0 1012 5a3 3 0 10-5.707 1.294" /><path d="M17.996 5.125a4 4 0 012.526 5.77" /><path d="M18 18a4 4 0 002-7.465" /><path d="M19.967 17.482a4 4 0 11-7.967.517 4 4 0 11-7.967-.517" /><path d="M6 18a4 4 0 01-2-7.465" /><path d="M6.004 5.125a4 4 0 00-2.526 5.77" />',
  'wrench': '<path d="M14.7 6.3a1 1 0 0 0 0 1.4l1.6 1.6a1 1 0 0 0 1.4 0l3.106-3.105c.32-.322.863-.22.983.218a6 6 0 0 1-8.259 7.057l-7.91 7.91a1 1 0 0 1-2.999-3l7.91-7.91a6 6 0 0 1 7.057-8.259c.438.12.54.662.219.984z" />',
  'mouse-pointer-click': '<path d="M14 4.1 12 6" /><path d="m5.1 8-2.9-.8" /><path d="m6 12-1.9 2" /><path d="M7.2 2.2 8 5.1" /><path d="M9.037 9.69a.498.498 0 0 1 .653-.653l11 4.5a.5.5 0 0 1-.074.949l-4.349 1.041a1 1 0 0 0-.74.739l-1.04 4.35a.5.5 0 0 1-.95.074z" />',
  'circle-check': '<circle cx="12" cy="12" r="10" /><path d="m16 9-5.5 5.5L8 12" />',
  'triangle-alert': '<path d="m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3" /><path d="M12 9v4" /><path d="M12 17h.01" />',
  'arrow-left': '<path d="m12 19-7-7 7-7" /><path d="M19 12H5" />',
  'arrow-right': '<path d="M5 12h14" /><path d="m12 5 7 7-7 7" />',
  'code': '<polyline points="16 18 22 12 16 6" /><polyline points="8 6 2 12 8 18" />',
  'sparkles': '<path d="M11.017 2.814a1 1 0 0 1 1.966 0l1.051 5.558a2 2 0 0 0 1.594 1.594l5.558 1.051a1 1 0 0 1 0 1.966l-5.558 1.051a2 2 0 0 0-1.594 1.594l-1.051 5.558a1 1 0 0 1-1.966 0l-1.051-5.558a2 2 0 0 0-1.594-1.594l-5.558-1.051a1 1 0 0 1 0-1.966l5.558-1.051a2 2 0 0 0 1.594-1.594z" /><path d="M20 2v4" /><path d="M22 4h-4" /><circle cx="4" cy="20" r="2" />',
};
const icon = (name, cls = 'icon') =>
  `<svg class="${cls}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${ICONS[name]}</svg>`;

function header(slug) {
  const on = (track) => (trackOf(slug) === track ? ' class="active"' : '');
  return `  <header class="site-header">
    <a class="brand" href="./index.html">${LOGO}SYNAPTIC</a>
    <nav>
      <a href="./index.html"${on('model')}>${icon('book-open')}The Model</a>
      <a href="./engine.html"${on('engine')}>${icon('layers')}The Engine</a>
      <a class="chat" href="../index.html">${icon('message-circle')}Open the chat</a>
    </nav>
  </header>`;
}

function footerNav(list, slug) {
  return list.map(([s, name, ic]) =>
    `<a href="./${s}.html"${s === slug ? ' class="current"' : ''}>${icon(ic)}${name}</a>`).join('\n        ');
}

function footer(slug) {
  return `  <footer class="site-footer">
    <div>
      <div class="footer-label">The Model</div>
      <nav class="footer-nav">
        ${footerNav(MODEL, slug)}
      </nav>
    </div>
    <div>
      <div class="footer-label">The Engine Today</div>
      <nav class="footer-nav">
        ${footerNav(ENGINE, slug)}
      </nav>
    </div>
    <div>
      <div class="footer-label">Elsewhere</div>
      <nav class="footer-nav">
        <a href="../index.html">${icon('message-circle')}QA Chat</a>
      </nav>
    </div>
    <p class="footer-copy">svr-net · elliptic CGA only · no model, no word statistics · no document kept · calibrated to the code</p>
  </footer>`;
}

function pager(slug) {
  const i = ORDER.findIndex(([s]) => s === slug);
  const prev = ORDER[i - 1], next = ORDER[i + 1];
  return `  <nav class="pager">
    ${prev ? `<a class="prev" href="./${prev[0]}.html"><small>${icon('arrow-left')}Previous</small><span class="pg-name">${icon(prev[2])}${prev[1]}</span></a>` : ''}
    ${next ? `<a class="next" href="./${next[0]}.html"><small>Next${icon('arrow-right')}</small><span class="pg-name">${icon(next[2])}${next[1]}</span></a>` : ''}
  </nav>`;
}

function page({ slug, title, label, h1, lead, body }) {
  return `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="dark">
<meta name="theme-color" content="#0d1117">
<title>${title}</title>
<link rel="icon" href="data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'><circle cx='8' cy='8' r='6' fill='none' stroke='%2358a6ff' stroke-width='1.5'/><circle cx='8' cy='8' r='1.5' fill='%2358a6ff'/></svg>">
<link rel="preload" href="../fonts/inter-latin-wght-normal.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="./synaptic.css">
</head>
<body>
<div class="page">

${header(slug)}

  <div class="page-hero">
    <div class="page-label">${icon(iconOf(slug))}${label}</div>
    <h1>${h1}</h1>
    <p class="lead story-lead">${lead}</p>
  </div>

${body}

${pager(slug)}

${footer(slug)}

</div>
<script src="./synaptic.js" defer></script>
</body>
</html>
`;
}

const card = (slug, kicker, title, text) =>
  `<a class="card" href="./${slug}.html"><span class="card-icon">${icon(iconOf(slug))}</span><div class="card-kicker">${kicker}</div><div class="card-title">${title}</div><p>${text}</p></a>`;
const callout = (title, rows, kind = '') =>
  `<div class="callout${kind ? ' ' + kind : ''}"><div class="callout-title">${icon(kind === 'warn' ? 'triangle-alert' : 'circle-check')}${title}</div><ul>\n${rows.map((r) => `        <li>${r}</li>`).join('\n')}\n      </ul></div>`;
const defs = (rows) =>
  `<ul class="def-list">\n${rows.map(([t, d]) => `        <li><span class="term">${t}</span><span>${d}</span></li>`).join('\n')}\n      </ul>`;
const steps = (rows) =>
  `<ol class="steps">\n${rows.map(([t, d]) => `        <li><div class="step-title">${t}</div><p>${d}</p></li>`).join('\n')}\n      </ol>`;
const pipeline = (items) =>
  `<div class="pipeline">${items.map((x) => (x.startsWith('*') ? `<span class="hl">${x.slice(1)}</span>` : `<span>${x}</span>`)).join('<i>→</i>')}</div>`;
const section = (h2, inner) => `  <section class="section">
    <h2>${h2}</h2>
    <div class="section-body">
      ${inner}
    </div>
  </section>`;

// A section's plain-words opening, the turn to the technical part, and a "Try it" widget (built by synaptic.js;
// the fallback shows without scripts).
const story = (text) => `<p class="story">${text}</p>`;
const turn = (label = 'Under the hood') => `<div class="turn"><span>${label}</span></div>`;
const widget = (name, title, fallback, note = 'An illustration on a worked example: the rule is the engine\'s, the example is ours.') =>
  `<div class="widget" data-widget="${name}"><div class="widget-head"><b>${icon('mouse-pointer-click')}Try it</b><span>${title}</span></div>`
  + `<div class="widget-body"><p class="w-fallback">${fallback}</p></div><div class="widget-note">${note}</div></div>`;

// ─────────────────────────────────────────────────────────────────────────────
// Content. A section is a list of parts, joined: its story, the turn, the technical part, a widget.
// ─────────────────────────────────────────────────────────────────────────────

// The parts after the turn fold into "Under the hood": open on a wide screen, closed on a phone (synaptic.js), so a
// phone shows each section's story and opens its technical part on a tap.
const S = (h2, parts) => {
  const at = parts.findIndex((x) => x.startsWith('<div class="turn">'));
  if (at < 0) return section(h2, parts.join('\n      '));
  const label = parts[at].match(/<span>(.*?)<\/span>/)[1];
  const rest = parts.slice(at + 1);
  const tryIt = rest.some((x) => x.includes('data-widget')) ? ' · Try it' : '';
  return section(h2, [...parts.slice(0, at),
    `<details class="hood" open><summary class="turn"><span>${icon('wrench')}${label}${tryIt}</span></summary>\n      ${rest.join('\n      ')}\n      </details>`].join('\n      '));
};
const pages = [];

pages.push({
  slug: 'index',
  title: 'SYNAPTIC — The Model',
  label: 'The Model',
  h1: 'Meaning as Elliptic CGA Capsules',
  lead: 'Picture a librarian who never keeps a book and never counts a word. She reads each one, notes who did what to '
    + 'whom, and lets the book go. What she keeps is a map: every concept a point on a sphere with a region around it, '
    + 'every verb a way of moving points into the regions its facts name. Ask her something and she moves the point your '
    + 'question names by its verb, and reads which regions it lands in. Synaptic is that librarian, and the map is a '
    + 'sphere of many dimensions in elliptic conformal geometric algebra.',
  body: `  <div class="stats">
    <div class="stat">${icon('archive-x')}<b>0</b><span>sentences, titles or documents kept</span></div>
    <div class="stat">${icon('share-2')}<b>1</b><span>point per concept, one conformal map per verb and object</span></div>
    <div class="stat">${icon('file-text')}<b>S<sup>15</sup></b><span>the sphere meaning starts on, lifted where a verb needs more room</span></div>
    <div class="stat">${icon('brain')}<b>0</b><span>counts or outside models in answering</span></div>
  </div>

${S('The Central Idea', [
    story('Every sentence says who did what to whom: Fleming discovered penicillin. Keep that, and let the sentence go. '
      + 'Synaptic keeps it as geometry: the verb "discover" carries Fleming\'s point into the region of penicillin.'),
    turn(),
    `<p>Each <strong>concept</strong> is a point on the elliptic sphere S<sup>15</sup>, held as a null vector of its
      conformal model, with a <strong>cap</strong> around it: the region it covers, a point inside when
      <span class="mono">X·S ≥ 0</span>. A point by itself means nothing; it is a frame to compute in.</p>`,
    `<p>What a concept means is what carries it where. For each verb and object, the facts determine a
      <strong>sense</strong>: one conformal map — a rotation from its subjects' blend to the object, then a dilation
      about the object just strong enough — that carries every subject the facts name into the object's cap. Nothing is
      trained: the facts are the geometry. A question becomes a <strong>micro program</strong> run by agents an
      orchestrator directs: the concepts it names asked what their stated facts reach — each fact its own rotor, turning
      the one point onto the other — and the gap closed by the facts of the asked verb. The answer is said back as those
      facts.</p>`,
    callout('What follows from building it this way', [
      '<strong>No outside model, no statistics, no training</strong> — English is read by a program whose words, classes and rule automata are themselves capsules and rotors; the geometry follows from the facts read, by versors, inner products and caps alone.',
      '<strong>No document kept</strong> — not its text, not its title, not its sentences or their order, not which documents stated a fact.',
      '<strong>One fact, once</strong> — stated by a thousand documents, a fact is one fact; nothing is counted.',
    ]),
  ])}

${S('The Pieces', [
    `<div class="cards">
        ${card('node', 'Model', 'Facts', 'What a clause states: a verb\'s subjects and objects, what its prepositions open, what a copula equates.')}
        ${card('learning', 'Model', 'Capsules', 'A concept as a point, a verb\'s facts as conformal maps, caps as the regions that answer: how the facts are the geometry.')}
        ${card('activation', 'Model', 'Asking', 'A question as a micro program run by agents: its concepts asked what their stated facts reach, the gap closed by the facts of its verb.')}
        ${card('answer', 'Model', 'The Answer', 'The facts that close the gap, said as a sentence, and what a verdict keeps.')}
        ${card('grammar', 'Model', 'The Grammar', 'Rules and closed word classes that read a clause\'s roles and a question\'s gap.')}
        ${card('engine', 'Engine', 'The Engine', 'compute, store and synaptic — one WebAssembly module in your browser, and a question\'s path through it.')}
        ${card('storage', 'Engine', 'The Store', 'Concepts and the facts said of them, in a few compact files — nothing a document could be said back from.')}
        ${card('ingestion', 'Engine', 'Ingestion', 'Text read into facts and let go: the published store ahead of time, your uploads in your browser.')}
      </div>`,
  ])}`,
});

pages.push({
  slug: 'node',
  title: 'SYNAPTIC — Facts',
  label: 'The Model',
  h1: 'Facts',
  lead: 'Read "the dog chased the cat" and you keep that the dog chased the cat. Read "the cat chased the mouse" and you '
    + 'keep another fact about the same cat. Each becomes an operator between two concepts — and nothing else of the sentence survives.',
  body: `${S('A Clause, Read as Facts', [
    story('A sentence is a small play: an action and its cast. Synaptic writes down who did what to whom, and where and '
      + 'when if the sentence says, and never the order the sentences came in.'),
    turn(),
    `<p>The grammar reads a clause into its <strong>predicate</strong> and its <strong>slots</strong>: who acts
      (subject), what is acted on (object), what a copula equates (identity), and a role for every preposition. The clause
      gives facts: each subject with each object (<span class="mono">Fleming · discover · penicillin</span>); each of them
      with what a preposition of the verb opens (<span class="mono">penicillin · discover@in · 1928</span>); and what a
      copula equates (<span class="mono">atom · be · unit</span>). A denied clause gives its verb denied
      (<span class="mono">antibiotic · kill! · virus</span>), so what is denied never answers what is said.</p>`,
    `<p>A concept is a phrase's head — its last word, with the names before it ("Alexander Fleming"). The words before
      the head are its modifiers, each a turn of its own: "green plants use sunlight" is plants, turned by green, using
      sunlight (<span class="mono">plant+green · use · sunlight</span>). A head is kept by its lemma, with how a text
      spells it to say answers in; a modifier as it is spelled.</p>`,
  ])}

${S('Once, However Often', [
    story('A fact stated by a thousand documents is still one fact, like a fact stated once.'),
    turn(),
    `<p>Each distinct fact is held once, with its subject's capsule, as the keys of its two ends, its predicate and its
      polarity. Nothing records which documents stated a fact or how many did.</p>`,
  ])}`,
});

pages.push({
  slug: 'activation',
  title: 'SYNAPTIC — Asking',
  label: 'The Model',
  h1: 'Asking',
  lead: 'A question is a fact with a hole in it. "What do plants need?" names plants and need, and asks for the object. '
    + 'Synaptic runs a micro program: the stated facts of need from plants, each turning plants\' point onto what it '
    + 'needs, and what they reach fills the hole.',
  body: `${S('The Program', [
    story('A question is handed from agent to agent, each doing one thing: one reads it, one finds what it names, one '
      + 'asks the concepts what they are joined to, one decides, one says it.'),
    turn(),
    `<p>An <strong>orchestrator</strong> runs the question's program, each op handed to the agent whose purpose it is
      and the question going on when it is done: the question agent reads the reads it asks; the store agent finds the
      concepts it names, by their words; the answer agent closes the gap and, where several close it, keeps one; the
      grammar agent says the answer. Agents talk only by notes, in epochs.</p>`,
    `<p>The answer agent asks the <strong>concept agents</strong> — one a family of the kind tree — what a concept's
      stated facts reach. A fact is its own rotor: the rotation, in the plane of its two concepts' points, that turns
      the one onto the other; it reaches its peer where it turns the concept's point onto the peer's (incidence). When
      the object is asked ("What do plants need?"), the facts of need forward from plants close the gap at their
      objects; when the subject is asked ("What causes cancer?"), the facts of cause back from cancer close it at their
      subjects. A clause the question feeds on ("What kills the bacteria that cause infection?") is closed first,
      innermost first. "Where" and "when" ask the verb in the role the gap may stand in
      (<span class="mono">discover@in</span>), then in any.</p>`,
  ])}

${S('Closed Only by What Is Stated', [
    story('A way from one thing through another ends wherever its facts lead, and nothing in the question says where '
      + 'to stop; so a gap is closed only by what a text stated.'),
    turn(),
    `<p>A yes-or-no question is the facts of its verb joining its two concepts, yes or no by their polarity; where none
      is stated, a kind fact ("penicillin is an antibiotic") carries the question to what is stated of the kind. "How is
      a related to b" is the facts joining the two, else the way the concept agents' walk finds between them — both
      ends named. Where several close a gap, the one every phrase of the question reaches by one stated fact is kept;
      none or several kept, nothing is said. A denied fact is a fact of its own: what is denied never answers what is
      said.</p>`,
  ])}

${S('Fused, and Parallel', [
    story('Every step is the same small piece of geometry, done many times; so it is compiled once and run everywhere.'),
    turn(),
    `<p>What a concept's facts reach is one fused pass over its row of facts: the asked verb's filter, the fact's rotor
      and the incidence test together, from the points' inner products alone — the same verdict as turning the point.
      The agents run on an (epoch, receiver, sequence) scheduler, each epoch's agents across every core, claimed by
      compare-exchange with no lock: the same answers serially or in parallel. Each concept agent owns one family of the
      kind tree — the concepts under one root kind — never a share picked by a hash of their keys.</p>`,
  ])}`,
});

pages.push({
  slug: 'answer',
  title: 'SYNAPTIC — The Answer',
  label: 'The Model',
  h1: 'The Answer',
  lead: 'The facts that close the gap answer, said as a sentence: "Who discovered penicillin?" — Alexander Fleming '
    + 'discovered penicillin. An answer is given only where a stated fact closes the gap.',
  body: `${S('What Is Said', [
    story('An answer a text stated, one the rest of the question picks out among several, a yes or a no, and none at '
      + 'all are different things, and the chat says which one you are looking at.'),
    turn(),
    defs([
      ['stated', 'the facts of the asked verb stated of what the question names close its gap; said back as those facts'],
      ['met', 'several close it; the one every phrase of the question reaches by a stated fact is kept, and said with the facts that reach it'],
      ['polar', 'a yes-or-no question: the facts joining its two concepts, yes or no by their polarity; said with every deciding fact'],
      ['inherited', 'yes or no through a kind fact of a concept the question names'],
      ['related', 'the way from one concept to the other, each step a stated fact'],
      ['nothing', 'no stated fact closes the gap, several do and the question keeps none, or the question names something the store knows nothing of: the chat says it has nothing on that'],
    ]),
    `<p>The grammar agent says the answer from the capsules alone — the facts that answer and the concepts by their
      names — in the question's own form, its verb agreeing with its subject in number ("Antibiotics do not kill
      viruses"). No source text is consulted: none is kept.</p>`,
  ])}

${S('Verdicts Teach', [
    story('Tell the chat an answer was right and it keeps the fact; tell it wrong and it keeps that the fact is not so.'),
    turn(),
    `<p>"✓ yes" keeps the answer's fact; "✗ no" lets the fact go and keeps its denial
      (<span class="mono">dog · chas! · cat</span>), so the answer is no longer given. The store's base is written
      again, whole. A verdict is kept as a fact, never tallied.</p>`,
  ])}

${S('In a Conversation', [
    story('Ask "Who discovered penicillin?" and then "When did he discover it?" — the second question means Alexander '
      + 'Fleming and penicillin, though it never says so.'),
    turn(),
    `<p>The chat sends the conversation's last turns with each question. A referring word — "it", "he", "their" — is
      read as what the conversation's questions last named (the English program's), and the answer reports the question
      as it read it.</p>`,
  ])}`,
});

pages.push({
  slug: 'learning',
  title: 'SYNAPTIC — Capsules',
  label: 'The Model',
  h1: 'Capsules',
  lead: 'A concept is a point, a verb\'s facts are conformal maps that carry points into caps, and what answers is the '
    + 'cap a question\'s point is carried into. All of it follows from the facts read, and changes as answers are judged.',
  body: `${S('A Point a Concept', [
    story('A concept is a place with a reach. A verb is a way of moving places into reaches. An answer is a region you land in.'),
    turn(),
    defs([
      ['the sphere', 'S<sup>15</sup>, the unit sphere of a 16-dimensional space, in its conformal model: a point X a null vector, two points\' inner product minus half their chord, so their geodesic angle follows'],
      ['a cap', 'the sphere S about a point of angular radius ρ: a point inside when X·S ≥ 0, how deep read from the same product'],
      ['a concept', 'a point and its cap; its 64-bit key gives it a frame point to start from, in any dimension; a concept read since the last settle is placed by its facts as the store is opened, the settled points held'],
      ['a sense', 'for each verb and object, the rotor carrying its subjects\' conformal blend onto the object, then the dilation about the object, tan(d′/2) = λ tan(d/2), just strong enough to carry the farthest subject into the cap — one conformal map carrying many points into one cap'],
      ['a denial', 'the verb denied, a verb of its own with senses of its own'],
    ]),
  ])}

${S('Settled by Its Facts', [
    story('Nothing is trained. Each concept is moved to where what is said of it puts it, until nothing moves.'),
    turn(),
    defs([
      ['placement', 'each pass turns every point along the geodesic toward the blend of its frame point and where its facts\' senses put it, by a step each point learns for itself (halved where its move reverses); the passes stop when no point moves and no sense turns a point farther than a cap'],
      ['composition', 'senses that chain, V₂V₁, are themselves a conformal map: a question\'s way is decided by which compositions carry its start into its target\'s cap'],
      ['adaptation', 'a sense whose basin holds a concept no fact says is lifted to S<sup>31</sup> or S<sup>63</sup>, or parted, until it carries only what its facts say'],
    ]),
  ])}

${S('What Is Learned, and What Is Never Counted', [
    story('Synaptic learns: its geometry changes with every fact it reads and every answer a person judges. It never '
      + 'counts: not words, not how often a fact is stated.'),
    turn(),
    `<p>No word frequency, no word statistic and nothing trained elsewhere enters reading, learning or answering. Whether a
      word is a verb is a cap test in the English program's own capsules, where its verbs and their forms are taught as facts.</p>`,
  ])}`,
});

pages.push({
  slug: 'grammar',
  title: 'SYNAPTIC — The Grammar',
  label: 'The Model',
  h1: 'The Grammar',
  lead: 'Before a sentence can become facts, something has to find its predicate and say which word plays which part; '
    + 'before a question can be answered, something has to see which part it leaves open. That is a grammar of rules '
    + 'and closed word lists — no model, nothing trained, nothing counted.',
  body: `${S('A Program of the Language, Walked in Geometry', [
    story('English has a small, fixed set of little words — <em>the</em>, <em>of</em>, <em>is</em>, <em>not</em>, '
      + '<em>they</em> — and a vast open set of everything else. Knowing the small set well tells you a great deal about '
      + 'the rest.'),
    turn(),
    `<p>English is read by a program of the synaptic language (svr-net/synaptic, <span class="mono">english_oxford.hpp</span>, English as the Oxford grammars describe it).
      Its facts teach the closed word classes — determiners, prepositions, pronouns, auxiliaries, conjunctions, denials,
      question words — and the common verbs and their forms (<span class="mono">kills form kill</span>) into a qecga
      memory of its own: each word and each class a capsule, each fact a rotor. A word is of a class where its point,
      carried by the rotor of <em>be</em>, lies in the class's cap; a verb is written in the form <em>form</em> carries it to.</p>`,
    `<p>Its rules, as in ANTLR, are compiled into automata, each held as a store of its own: each state a capsule, each
      step a rotor under its label (<span class="mono">p L q</span>: a word of class L read at q after p). A sentence is
      read by carrying the states it is in by each word's labels; the caps the carried points land in are the states it
      is in next; it is read where the last lands in the cap of <em>accept</em>. Of the readings that do, the deepest is
      taken (a word read by a class or as itself counts 1, by any word 0); then the one that reads the fewest words
      through a turn — a word read as itself rather than through its class; then the one that keeps to its phrases
      longest; then the one whose states' points lie nearest in turn. The rules' actions say the facts.</p>`,
    callout('Where it falls short', [
      'Where two readings tie in all those measures, the states\' points\' inner products decide: the points follow from the states\' keys — a fixed choice, not a meaningful one.',
      'A noun that is also a listed verb is read as the verb; a participle after a copula is read as an identity; a noun phrase\'s head is its last word. Nouns are not unified (<em>plants</em> and <em>plant</em> are two concepts).',
      'A rule within itself is read at most three deep.',
    ], 'warn'),
  ])}

${S('What a Question Leaves Open', [
    story('"Who discovered penicillin?" and "When was penicillin discovered?" name the same things and leave different '
      + 'parts open. The grammar reads which part before the store goes looking.'),
    turn(),
    `<p>A question is read into a clause like any sentence, with one slot its <strong>gap</strong>: the role its
      question word stands in — <em>who</em> the subject, <em>what</em> the object or what a copula equates,
      <em>when</em> and <em>where</em> a role of time or place — and the words that type it ("which network": network).
      A question that denies asks for what is denied.</p>`,
    widget('gap', 'What a question leaves open', 'When was penicillin discovered? → the gap is a role of time of discover; the key is discover ∧ in.',
      'The readings and the answers are the real binary\'s over the small store of The Answer.'),
  ])}`,
});

pages.push({
  slug: 'engine',
  title: 'SYNAPTIC — The Engine',
  label: 'The Engine',
  h1: 'The Engine',
  lead: 'Three repositories, one WebAssembly module, no server. The engine runs in your browser, on a copy of the store '
    + 'this site carries; nothing you ask leaves the page.',
  body: `${S('The Components', [
    story('Think of a workshop with three benches: one makes the measuring tools, one keeps the records, one does the '
      + 'reasoning. Your browser is the shop floor they all work on.'),
    turn(),
    defs([
      ['compute', 'all the maths, as optimised fused kernels -- the elliptic CGA of Cl(4,1) and of S^n, the cap tests, the senses, the settle\'s step, the SIMD stranger sweep -- and lanes over every core where there are threads'],
      ['store', 'the store\'s files: git (libgit2) for a store on disk, and the same store held in memory for the browser'],
      ['synaptic', 'the engine, qecga: concepts as points and caps on S<sup>n</sup>, each verb\'s senses as conformal maps, the agents that run them, each number from compute\'s kernels; the English program on a qecga memory of its own; the chat\'s side; and this site'],
    ]),
    `<p>One script (<span class="mono">site/build-engine.sh</span>) compiles the engine, the chat and the store held in
      memory into one module, <span class="mono">synaptic.wasm</span>. Another (<span class="mono">site/build.sh</span>)
      puts it beside these pages and a copy of the store, and GitHub Pages serves the result as plain files.</p>`,
  ])}

${S('A Question\'s Path', [
    story('From the moment you press enter, your question passes through three hands, and only one of them thinks.'),
    turn(),
    steps([
      ['The page', 'sends the question and the conversation\'s last turns as a request, and draws what comes back.'],
      ['The worker', 'a thread of your browser\'s that holds the engine: it decides nothing, it hands the request to the engine and the reply back.'],
      ['The engine', 'reads the question into the reads it asks and runs them as agents: the concepts it names asked what their stated facts reach, the answer where a fact of the asked verb closes the gap, said as a sentence.'],
    ]),
    `<p>When the page opens, the worker fetches the engine and the store's files once, and the engine opens the store
      in memory and builds its geometry: every concept's settled point, and every concept added since placed by its facts
      (the same gradient seek as the settle, the settled points held).
      From then on every answer is worked out on your device.</p>`,
  ])}`,
});

pages.push({
  slug: 'storage',
  title: 'SYNAPTIC — The Store',
  label: 'The Engine',
  h1: 'The Store',
  lead: 'The knowledge is a handful of files: the concepts, the facts said of them as operators, their points on the '
    + 'sphere, and the verbs. Nothing in them holds a sentence, and nothing says where a fact came from.',
  body: `${S('Layout', [
    story('Open the store and you find a map of concepts, not a library: each concept once, and what is said of it. '
      + 'None of it holds a sentence.'),
    turn(),
    defs([
      ['<span class="mono">q/b</span>', 'the base: the whole store in one compact file, grouped by meaning — every concept in the order of its kind tree, with the phrase that names it and its facts (each the other end, the verb, the role and the polarity), and every verb, how it is said. Written whole at every change; nothing is filed by a hash beside it. No count of any kind, no source'],
      ['<span class="mono">q/n</span>', 'every concept\'s point on S<sup>n</sup>, as the settle placed it'],
      ['<span class="mono">q/a</span>', 'each sense\'s adaptation: the sphere it is tested in, and its parts\' subjects where it is parted'],
      ['<span class="mono">c/codec</span>', 'the format'],
    ]),
    `<p>The engine reads each file memory-mapped: on a machine, an uncompressed image of it beside the store's
      repository, read in place; in your browser, the bytes the page fetched. What this site answers from is the golden
      store: the golden test sets' passages, read into facts and settled once, ahead of time. The passages themselves
      are not here.</p>`,
  ])}

${S('Your Copy', [
    story('The page keeps its own copy. You can teach it and correct it, and none of that reaches anyone else.'),
    turn(),
    defs([
      ['A document you add', 'read into facts in your copy, its new concepts placed by their facts and answered at once; its text and its name are kept nowhere'],
      ['An answer you mark', 'right keeps its fact as taught; wrong keeps its denial, and the answer is no longer given'],
      ['When you close the page', 'your copy goes with it: the next visit starts from the published store'],
    ]),
  ])}`,
});

pages.push({
  slug: 'ingestion',
  title: 'SYNAPTIC — Ingestion',
  label: 'The Engine',
  h1: 'Ingestion',
  lead: 'Reading is the same everywhere: text in, facts out, the text let go. The published store was read ahead of time; '
    + 'a document you add is read the same way, in your browser.',
  body: `${S('Read, Then Let Go', [
    story('No document is kept. The text flows past, is read into facts, and is gone; only the facts stay behind.'),
    turn(),
    pipeline(['text', '*read into facts', 'capsules', 'settle']),
    `<p>Each clause the English program reads gives facts: a verb's subjects with its objects, what a preposition of
      the verb opens, what a copula equates, a quality a copula says. Each distinct fact is kept once, with its subject,
      in the store's one base; a fact said again changes nothing.</p>`,
    `<p>Settling places the concepts on the sphere: pass after pass, each point is turned along the sphere toward where
      its facts put it, by a step it learns, until no point moves — no loss, no fixed rate, no budget. Each sense that
      carries a concept no fact of it says is then lifted to a higher sphere, or parted. A concept read after the
      settle is placed the same way when the store is opened.</p>`,
  ])}

${S('Two Ways In', [
    story('The store you ask was built once, by the native engine; what you add goes in through the same reading.'),
    turn(),
    defs([
      ['The published store', 'the golden sets\' passages read and settled by the native engine, then written as the compact base this site fetches'],
      ['An upload', 'a .txt or .md file read into facts in your copy, as one document; its text and its name are kept nowhere'],
    ]),
  ])}`,
});

pages.push({
  slug: 'rules',
  title: 'SYNAPTIC — The Rules',
  label: 'The Engine',
  h1: 'The Rules',
  lead: 'Every project has things it will not do. These are Synaptic\'s — written down, and checked by the tests run '
    + 'before every change merges, so they cannot be forgotten.',
  body: `${S('Non-negotiable', [
    story('The point of Synaptic is to show that meaning can be kept and reasoned over in elliptic conformal geometric '
      + 'algebra alone. Borrow a network trained elsewhere, train one here, or quietly count words, and that point is lost — so none of them is allowed in.'),
    turn(),
    callout('The hard rules', [
      '<strong>Elliptic CGA, exclusively</strong> — points and caps on the sphere, conformal maps (rotations and dilations, as versors) and inner products. Nothing else computes meaning.',
      '<strong>No machine-learning methods</strong> — no training of any kind: no softmax, no loss, no sampled rivals, no learning rate, step budget, schedule or temperature. The facts determine the geometry directly; the one iteration is the owner\'s: points turned by conformal maps until none moves.',
      '<strong>No external neural models, no LLM components or LLM terms</strong> — nothing downloaded, hosted, or called over a network; no tokenizer, embedder, decoder or weights.',
      '<strong>No word statistics</strong> — no word counts, no word matching, no titles; learning counts nothing.',
      '<strong>Answers come from the facts</strong> — the store keeps no document: meaning only, grouped by meaning, no link back to a source.',
      '<strong>All maths in compute</strong> — every number is made by an optimised fused kernel in svr-net/compute; the engine calls them and decides on what they return, and computes nothing of its own.',
    ]),
  ])}

${S('The Owner\'s Rule on Knowledge', [
    story('Keeping meaning is not the same as keeping documents with the words scrambled. The rule draws that line, '
      + 'and every change is measured against it.'),
    turn(),
    defs([
      ['No source is kept', 'no shard, index, log or cache may hold a source document, or anything from which one could be rebuilt — not its text, not its full grammatical reading, not its clauses in order'],
      ['Meaning only, grouped by meaning', 'facts — what is said of what, in which role, with which polarity — each stored once and grouped in the elliptic CGA space; a meaning repeated by many sources is one capsule, never many copies, never a count'],
      ['No links back to sources, no counts', 'a capsule keeps neither which documents stated it nor how many did, nor how often answers built on it were accepted or rejected'],
      ['Ask before deviating', 'a design that would keep document content, document granularity or a link back to sources is put to the owner first'],
      ['Report against the rule', 'every progress report says, rule by rule, whether it is met, and what a result does not show'],
    ]),
  ])}

${S('Allowed or Not?', [
    story('Test yourself. Each card is something someone might reasonably want to add; open it to see what the rules say.'),
    `<div class="reveal">
        <details><summary>Download a pretrained sentence-embedding network to compare facts</summary><p><span class="badge warn">not allowed</span> An external neural model — the guard fails the build.</p></details>
        <details><summary>Count how many facts hold a word, to weigh rare words more</summary><p><span class="badge warn">not allowed</span> A statistic over words in place of the geometry. Facts are met grade by grade, never weighed.</p></details>
        <details><summary>Keep each document's sentences, scrambled, to answer better</summary><p><span class="badge warn">not allowed</span> Scrambled sentences can be put back: no source is kept, not even its clauses in order.</p></details>
        <details><summary>Keep a document's title to show where an answer came from</summary><p><span class="badge warn">not allowed</span> No title is read or kept, and a fact never names its sources.</p></details>
        <details><summary>Carry each fact by its verb's sense — one conformal map into its object's cap — each fact kept once</summary><p><span class="badge ok">allowed</span> Required: the geometry the facts determine, each distinct fact once — nothing counted, nothing trained.</p></details>
        <details><summary>Fit a verb's map to its facts by gradient steps until a loss stops falling</summary><p><span class="badge warn">not allowed</span> A machine-learning method: a loss, a rate, a budget. A sense follows from its facts' points, and the points settle by conformal steps with no loss and no budget; nothing is fitted.</p></details>
        <details><summary>Estimate how sure an answer is from random draws</summary><p><span class="badge warn">not allowed</span> Sampling is statistics. Whether the carried point lies inside the answer's cap is exact geometry.</p></details>
        <details><summary>Fetch public dataset text to test the answers on</summary><p><span class="badge ok">allowed</span> Text is not a model; the golden sets live on their own branches of svr-net/knowledge and are read at test time.</p></details>
        <details><summary>Keep a denied verb as an operator of its own</summary><p><span class="badge ok">allowed</span> Polarity as geometry: a denied verb has senses of its own, so what is denied never answers what is said.</p></details>
      </div>`,
    turn('Enforced'),
    `<p>A guard fails the build if an external-model identifier appears in the tree or the binary; the geometry, the
      grammar and the store are built in their own repositories and used as components; and the golden sets are
      measured by hand before every change merges — no workflow runs anywhere.</p>`,
  ])}`,
});

// ─── emit ───
for (const p of pages) {
  const file = join(outDir, `${p.slug}.html`);
  writeFileSync(file, page(p));
  console.log('wrote', file.replace(outDir + '/', ''));
}
console.log(`${pages.length} pages written`);
