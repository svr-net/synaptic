// The doc site's "Try it" widgets. Each is a small illustration of a mechanism the page describes: the orderings
// (grade by grade, fast-forward, resuming at a mark) are the engine's own rules, and the facts, readings and answers
// are what the real binary made of the examples written into this file. Nothing here calls the server. A widget is any
// element with data-widget="name".

const $ = (tag, attrs = {}, ...kids) => {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === 'class') el.className = v;
    else if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else if (v !== false && v != null) el.setAttribute(k, v === true ? '' : v);
  }
  for (const kid of kids.flat()) if (kid != null) el.append(kid.nodeType ? kid : document.createTextNode(String(kid)));
  return el;
};
const html = (s) => { const t = document.createElement('template'); t.innerHTML = s; return t.content; };
const live = () => $('div', { class: 'w-out', 'aria-live': 'polite' });
const choices = (items, current, pick) => $('div', { class: 'w-choices', role: 'group' },
  items.map((label, i) => $('button', { type: 'button', class: 'w-btn' + (i === current ? ' on' : ''), 'aria-pressed': String(i === current), onclick: () => pick(i) }, label)));

const widgets = {
  // index: a question's path, one stop at a time.
  path(root) {
    const stops = [
      ['Question', 'You ask <em>"Who discovered penicillin?"</em> The grammar reads it like any sentence, one slot left open: <span class="mono">discover ∧ object ∧ penicillin</span> is known, and the <strong>subject</strong> of <em>discover</em> is the gap.'],
      ['Levels', 'Only the shelves of the question\'s own words are read — every frame <em>penicillin</em> and <em>discover</em> fill, fact by fact. Nothing else in the store is touched.'],
      ['Meet', 'The facts on those shelves are compared with the question grade by grade: the words they share, then the bindings, then the frames. "Alexander Fleming discovered penicillin" meets it in every grade.'],
      ['Contraction', 'The gap\'s key is <span class="mono">K = discover ∧ subject</span>. Contracted into the fact\'s frame, <span class="mono">K⁻¹ ⌋ (discover ∧ subject ∧ Fleming) = Fleming</span>: what remains is the answer.'],
      ['Answer', '<strong>Alexander Fleming</strong>, shown with the fact it was read from — marked <span class="badge ok">confident</span>: the key recovered it exactly and every other word of the question stands in the fact.'],
    ];
    let at = 0;
    const chips = $('div', { class: 'pipeline' });
    const out = live();
    const prev = $('button', { type: 'button', class: 'w-btn', onclick: () => go(at - 1) }, '← Back');
    const next = $('button', { type: 'button', class: 'w-btn primary', onclick: () => go(at + 1) }, 'Next →');
    function go(i) {
      at = Math.max(0, Math.min(stops.length - 1, i));
      chips.replaceChildren(...stops.flatMap(([name], k) => [k ? $('i', {}, '→') : null, $('span', { class: k === at ? 'hl' : k < at ? 'done' : '' }, name)]).filter(Boolean));
      out.replaceChildren($('div', { class: 'w-step' }, `Step ${at + 1} of ${stops.length} · ${stops[at][0]}`), $('p', {}, html(stops[at][1])));
      prev.disabled = at === 0; next.disabled = at === stops.length - 1;
    }
    root.append(chips, out, $('div', { class: 'w-row' }, prev, next));
    go(0);
  },

  // node: sentences into facts, as the real binary read each one (its predicate, polarity and two or three slots).
  scene(root) {
    const S = [
      ['Alexander Fleming discovered penicillin in 1928.', [
        ['discovered', [['subject', 'Alexander Fleming'], ['object', 'penicillin']]],
        ['discovered', [['subject', 'Alexander Fleming'], ['in', '1928']]],
        ['discovered', [['object', 'penicillin'], ['in', '1928']]],
        ['discovered', [['subject', 'Alexander Fleming'], ['object', 'penicillin'], ['in', '1928']]]]],
      ['Antibiotics do not kill viruses.', [['not kill', [['subject', 'Antibiotics'], ['object', 'viruses']]]]],
      ['Plant hormones are chemical signals that control growth.', [
        ['(is)', [['is', 'Plant hormones'], ['is', 'chemical signals']]],
        ['control', [['subject', 'chemical signals'], ['object', 'growth']]]]],
      ['The dog chased the cat.', [['chased', [['subject', 'dog'], ['object', 'cat']]]]],
    ];
    const box = $('div');
    const draw = (i) => {
      const [, facts] = S[i];
      box.replaceChildren(choices(S.map(([t]) => t), i, draw),
        ...facts.map(([pred, slots]) => $('div', { class: 'w-frame on' },
          $('div', { class: 'w-frame-text' }, `${pred} · ${slots.map(([r, w]) => `${r}: ${w}`).join(' · ')}`),
          ...slots.map(([r, w]) => $('span', { class: 'mono' }, `${pred.startsWith('not ') ? '¬' + pred.slice(4) : pred === '(is)' ? '—' : pred} ∧ ${r} ∧ ${w}`)))),
        $('div', { class: 'w-out' }, html(`${facts.length} fact${facts.length === 1 ? '' : 's'}, each kept once and counting the documents that state it`
          + (facts.some(([p]) => p.startsWith('not ')) ? '; the denial turns the predicate, so its frames are no frames of what is said' : '')
          + '. The sentence itself is not kept.')));
    };
    root.append(box); draw(0);
  },

  // activation: facts ranked for one question, grade by grade -- compared in order, never added.
  grades(root) {
    const G = [['words', 'words'], ['phrases', 'phrases'], ['bindings', 'bindings'], ['frames', 'frames']];
    const P = [
      { id: 'discover · subject Fleming · object penicillin · in 1928', words: 3, phrases: 0, bindings: 3, frames: 3, size: 5, answers: 'Alexander Fleming' },
      { id: 'discover · object penicillin · in 1928', words: 3, phrases: 0, bindings: 3, frames: 3, size: 3, answers: '' },
      { id: 'discover · subject Fleming · object penicillin', words: 2, phrases: 0, bindings: 2, frames: 2, size: 4, answers: 'Alexander Fleming' },
      { id: 'discover · subject Fleming · in 1928', words: 2, phrases: 0, bindings: 2, frames: 2, size: 4, answers: 'Alexander Fleming' },
      { id: 'kill · subject penicillin · object bacteria', words: 1, phrases: 0, bindings: 0, frames: 0, size: 3, answers: '' },
    ];
    const box = $('div');
    const cmp = (n) => (a, b) => { for (const [k] of G.slice(0, n)) if (a[k] !== b[k]) return b[k] - a[k]; return 0; };
    const draw = (n) => {
      const sorted = [...P].sort((a, b) => cmp(n)(a, b) || a.size - b.size);
      const head = $('tr', {}, $('th', {}, 'Fact'), ...G.map(([, name], k) => $('th', { class: k < n ? 'on' : '' }, name)));
      const body = sorted.map((p) => $('tr', {}, $('td', { class: 'mono' }, p.id), ...G.map(([k], j) => $('td', { class: j < n ? 'on' : 'off' }, String(p[k])))));
      const top = sorted.filter((o) => cmp(n)(o, sorted[0]) === 0);
      box.replaceChildren($('div', { class: 'w-q' }, 'Question: Who discovered penicillin in 1928?'),
        choices(G.map(([, name], k) => (k ? '+ ' : '') + name), n - 1, (i) => draw(i + 1)),
        $('div', { class: 'w-table' }, $('table', {}, $('thead', {}, head), $('tbody', {}, body))),
        $('div', { class: 'w-out' }, html(top.length > 1
          ? `${top.length} facts tie on ${n === 1 ? 'the first grade' : 'the first ' + n + ' grades'}. Tied facts are told apart by what they answer: <span class="mono">discover · object penicillin · in 1928</span> holds no subject, so the triple that does answers — <strong>Alexander Fleming</strong>.`
          : `<span class="mono">${top[0].id}</span> leads.`)));
    };
    root.append(box); draw(1);
  },

  // answer: questions over a small store -- the real binary's answers (seven documents, each question asked through the chat's session).
  ask(root) {
    const A = [
      ['Who discovered penicillin?', 'Alexander Fleming', 'Alexander Fleming discovered penicillin'],
      ['When was penicillin discovered?', '1928', 'penicillin was discovered in 1928'],
      ['What does penicillin kill?', 'bacteria', 'Penicillin kills bacteria'],
      ['What are plant hormones?', 'chemical signals', 'Plant hormones are a chemical signals'],
      ['What is an atom?', 'smallest unit', 'atom is smallest unit of chemical element'],
      ['What do antibiotics kill?', 'bacteria', 'Antibiotics kill bacteria'],
      ['What do antibiotics not kill?', 'viruses', 'Antibiotics not kill viruses'],
      ['Where do plants store sugar?', 'roots', 'Plants store sugar in roots'],
      ['What is a black hole?', '', ''],
    ];
    const box = $('div');
    const draw = (i) => {
      const [, answer, source] = A[i];
      const out = !answer
        ? '<span class="badge warn">nothing</span> no fact meets the question: the chat says it has nothing on that.'
        : `<strong class="w-answer">${answer}</strong> · from <span class="mono">${source}</span> · <span class="badge ok">confident</span>`;
      box.replaceChildren(choices(A.map(([q]) => q), i, draw), $('div', { class: 'w-out' }, html(out)));
    };
    root.append(box); draw(0);
  },

  // grammar: what a question leaves open, as the grammar reads it (the real readings).
  gap(root) {
    const Q = [
      ['Who discovered penicillin?', 'discover', 'subject', 'object penicillin', 'Alexander Fleming'],
      ['When was penicillin discovered?', 'discover', 'in', 'object penicillin', '1928'],
      ['What does penicillin kill?', 'kill', 'object', 'subject penicillin', 'bacteria'],
      ['What are plant hormones?', '(is)', 'is', 'is plant hormones', 'chemical signals'],
      ['What do antibiotics not kill?', 'not kill', 'object', 'subject antibiotics', 'viruses'],
      ['Where do plants store sugar?', 'store', 'in', 'subject plants, object sugar', 'roots'],
    ];
    const box = $('div');
    const draw = (i) => {
      const [, verb, gap, known, answer] = Q[i];
      const key = `${verb === '(is)' ? '—' : verb.startsWith('not ') ? '¬' + verb.slice(4) : verb} ∧ ${gap}`;
      box.replaceChildren(choices(Q.map(([q]) => q), i, draw), $('div', { class: 'w-table' }, $('table', {}, $('tbody', {},
        [['Its predicate', verb], ['What it knows', known], ['The gap', gap], ['Its key', `<span class="mono">K = ${key}</span>`], ['The store\'s answer', answer]]
          .map(([k, v]) => $('tr', {}, $('th', {}, k), $('td', {}, html(v))))))));
    };
    root.append(box); draw(0);
  },

  // storage: the mirror only moves forward.
  sync(root) {
    let store, mirror, note, k;
    const reset = () => { store = ['A', 'B', 'C']; mirror = ['A', 'B']; k = 3; note = 'The store is one batch ahead of its mirror.'; draw(); };
    const row = (name, list, other) => $('div', { class: 'w-chain' }, $('span', { class: 'w-chain-name' }, name),
      ...list.map((c) => $('span', { class: 'w-commit' + (other.includes(c) ? '' : ' new') }, c)));
    const box = $('div');
    const draw = () => box.replaceChildren(row('store', store, mirror), row('mirror', mirror, store), $('div', { class: 'w-out' }, html(note)));
    const ingest = () => { store = [...store, String.fromCharCode(65 + k++)]; note = 'A batch is ingested: one more commit on the store.'; draw(); };
    const other = () => { if (!mirror.includes('X')) mirror = [...mirror, 'X']; note = 'Something else wrote <strong>X</strong> to the mirror.'; draw(); };
    const sync = () => {
      const ahead = mirror.every((c) => store.includes(c));
      if (ahead) { mirror = [...store]; note = '<span class="badge ok">fast-forward</span> the mirror moves up to the store; nothing is lost.'; }
      else note = '<span class="badge warn">refused</span> the mirror holds <strong>X</strong>, which the store lacks. The ingest stops with a message; neither side is overwritten.';
      draw();
    };
    root.append(box, $('div', { class: 'w-row' },
      $('button', { type: 'button', class: 'w-btn', onclick: ingest }, 'Ingest a batch'),
      $('button', { type: 'button', class: 'w-btn primary', onclick: sync }, 'Sync'),
      $('button', { type: 'button', class: 'w-btn', onclick: other }, 'Mirror diverges'),
      $('button', { type: 'button', class: 'w-btn', onclick: reset }, 'Reset')));
    reset();
  },

  // ingestion: a source read into the store, and where a run resumes: exactly at the store's mark.
  segments(root) {
    const MiB = 1048576, MARK = 64 * MiB;
    const size = $('input', { type: 'number', min: 0.1, step: 0.1, value: 2.5, 'aria-label': 'source size in GiB' });
    const at = $('input', { type: 'number', min: 0, step: MARK, value: 1073741824, 'aria-label': 'the store mark, in bytes' });
    const out = live();
    const draw = () => {
      const bytes = Math.max(0, size.valueAsNumber || 0) * 1024 * MiB, marks = Math.ceil(bytes / MARK);
      const from = Math.min(Math.max(0, at.valueAsNumber || 0), bytes), done = Math.floor(from / MARK);
      const cells = Math.min(marks, 64), per = marks / cells;
      out.replaceChildren(
        $('div', { class: 'w-segs' }, Array.from({ length: cells }, (_, i) => $('span', { class: (i + 1) * per <= done ? 'done' : i * per <= done ? 'next' : '' }))),
        $('p', {}, html(from >= bytes ? 'The store holds the whole source; a new run has nothing to do.'
          : `A mark about every 64 MiB · the store's mark says byte <span class="mono">${from}</span> (${((100 * from) / bytes).toFixed(1)}%) · the next run resumes at exactly that byte: nothing lost, nothing read twice.`)));
    };
    [size, at].forEach((el) => el.addEventListener('input', draw));
    root.append($('div', { class: 'w-grid' }, $('label', {}, 'Source size (GiB)', size), $('label', {}, 'The store\'s mark (bytes)', at)), out);
    draw();
  },
};

// On a phone, each section shows its story and keeps its technical part folded until tapped.
if (matchMedia('(max-width: 640px)').matches) for (const d of document.querySelectorAll('details.hood')) d.open = false;

for (const el of document.querySelectorAll('[data-widget]')) {
  const make = widgets[el.dataset.widget];
  if (!make) continue;
  el.querySelector('.w-fallback')?.remove();
  make(el.querySelector('.widget-body') || el);
}
