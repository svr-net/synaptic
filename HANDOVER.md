# synaptic -- handover

Encode and decode meaning with elliptic CGA micro programs, with reasoning driven by conformal mappings
(svr-net/knowledge `CLAUDE.md`, the owner's rules). No LLM of any kind, no word statistics, no training. Every status
below was checked against the code on 2026-12-03 unless it says otherwise; re-check it before repeating it.

## The state (2026-12-03)

- **Knowledge on adaptive S^n** (`qecga/nsphere.hpp`):
  - Concepts are points of S^15. A fact is carried by its verb's sense for its object: a rotor, then a dilation, into the object's cap.
  - The settle places the points by the owner's gradient seek. Its concept agents are the kind tree's families.
  - Senses carrying strangers are lifted (S^31, S^63, ...) or parted.
  - A session places whatever was read since the settle the same way, holding the settled points.
  - The S^2 engine, its answering paths, its settle and its switches are gone.
- **The store** (svr-net/store `include/synstore/capsules.hpp`, codec `qecga-1`; capsules in store, agents in synaptic, kernels in compute):
  - Four files: `q/b` (qb8, the whole store in one file grouped by the kind tree, verbs included with their operators:
    the poles of each verb's and each role's sphere), `q/n` (points), `q/a` (adaptation) and `c/codec`.
  - Read memory-mapped (`synstore::GitStore::map`) and written whole at every change.
  - Nothing is hash-filed, no capsule keeps an agent, and no S^2 frame is kept.
  - Earlier formats are read and folded in at the next write.
- **Answering** (`qecga/live.hpp`, agents in `qecga/agents.hpp`): one system of agents, notes only.
  - The orchestrator runs `OP_ASK` (question agent), `OP_NAMES` (store agent), `OP_CLOSE` and `OP_MEET` (answer agent),
    `OP_SAY` (grammar agent).
  - The concept agents (one a kind-tree family) answer `OP_REACH`: what a concept's stated facts reach, by compute's
    fused `walk_n.hpp` `reach`: each fact's operator as the capsules keep it (its predicate's -- the phase turn of its
    polarity, the reflections in its verb's and its role's spheres -- then its own rotor), a fact taken where the
    question's operator, then the fact's rotor, carries its subject onto its object (incidence). No verb's name, tag or
    filter decides (the owner, 2026-12-04: the capsule holds every qecga thing its agents use).
  - A gap is closed only by stated facts of the asked verb (forward for "s v ?", back for "? v o"), a clause fed on
    first. A yes/no question is the facts joining its two concepts, else through a kind fact. A relation is the facts
    joining its two, else the walk between them. Several closing a gap: those every phrase reaches by a stated fact,
    each said (the owner, 2026-12-04).
  - The grammar agent says the answer as a sentence from the capsules' facts, its verb agreeing in number.
- **English** (`synaptic/english.hpp`, `english_oxford.hpp` on `qecga/grammar.hpp`):
  - The English grammar agent's program follows the Oxford grammars' structure (2026-12-05; Greenbaum 1996, the
    Oxford Reference Grammar 2000, Aarts 2011; no text of them): I word classes, II phrases, III clauses and the seven
    patterns, IV sentences, V writing, VI spelling, VII interrogatives, VIII answers. An of-phrase is the noun's
    postmodifier ("the capital of France": `capital+france`), the same in passages and questions; a partitive before
    "of" quantifies ("a type of energy": `energy`); SVOO for the ditransitive verbs it teaches; interrogative
    determiners ("what type of energy do ... have"); nouns whose final "s" is their own are their own singular, open
    words (the `invariant` class and its C++ check removed). `english_syn.hpp` removed.
  - The grammar, question and store agents read texts and questions by the English program's automata.
  - A single plain word after any copula (or an auxiliary or degree word, or in a list) is a quality, `be@quality`.
  - A word in "-ly" is an adverb by its ending, but for the endings that mark nothing: "-ily", "-ply", "-aly", and
    (2026-12-04) "-erfly", "-onfly", "-refly", "-sefly", "-sembly", "-opoly" (butterfly, dragonfly, assembly,
    monopoly; "briefly", "chiefly" stay adverbs).
  - "What type/kind of X" asks no "be of X": the partitive is quantified away in the noun phrase.
- **Agents** (`qecga/agents.hpp`): every step is an agent's program, on `Agents` (24-byte notes) for the engine and `Runtime` for the Cl(4,1) core. Each agent's messages are its run of the sorted queue, and lanes claim agents by compare-exchange with no lock. The settle's sense agents adapt in rounds, their cap tests answered together by compute's GEMM-tiled SIMD kernel (`qecga/kernels_n.hpp`, `strangersOf`).
- **Uploads in the chat** (`site/engine.cpp`, `syn_ingest`; `site/pages/app.mjs`): a file is streamed off the device 1 MiB
  at a time, each chunk passed raw to the engine's ingest point and read into facts as it arrives. With the visitor's
  own GitHub token (typed in, held in that browser) the store reads svr-net/knowledge's `stores/uploads` and commits to
  it after each file: the store's own `GitStore::fetchRemote`, `branchFromDir`, `publishDir` -- over libgit2 natively
  (store `src/git_store.cpp`), over GitHub's REST API in a browser (store `src/mem_store.cpp`, through the worker),
  fast-forward only. Tested against stand-ins for GitHub (store `test/mem_publish_test.cpp`, `test/publish_test.cpp`;
  `site/test.mjs`), never against GitHub itself.
- **All maths is in svr-net/compute** (the owner's rule, restated 2026-12-02): the S^n kernels in `qecga/kernels_n.hpp` (blends, basins, the fused cap test, sense maps, the seek step, lifting, the stranger sweep, the split) and a capsule's in `qecga/kernels.hpp`. synaptic calls them; `tests/test_policy.cpp` fails on a maths function anywhere in it, code or tests. Moving them changed no byte: golden's `q/b`, `q/n`, `q/a` and all 2,009 answers are identical.

## Measured (2026-12-03)

- **Facts taken by operators, not names** (2026-12-04): with each fact's operator from the base and the question's
  operators deciding by incidence, all 881 judgeable golden answers are byte for byte what the tag filter gave (49
  right, 44 wrong, 779 silent, 9 uncheckable), on the published qb7 store (poles made from the keys) and on it
  written as qb8 (poles read from the base); in the page all 2,009 asked, 49 right, 44 wrong; FineWeb's 5 MB and 16 MB
  answers unchanged. The poles add 310 KB to golden's base (5.29 MB to 5.64 MB: 17,021 predicates, 4,794 verbs, 57
  roles, float32 in S^15).

- **Tests:** synaptic's 8 ctest suites pass (say, qecga, nsphere, qecga-cli, policy, knowledge, cli, policy-engine);
  store's 5 (with `capsules_test`); compute's `test_walk_n`.
- **Golden** (881 comparable questions): 53 right, 43 wrong, 769 silent, 16 uncheckable (2026-12-05, the Oxford
  program, the store re-read by it; 51, 44, 771, 15 before it; 49, 44, 779, 9 on 2026-12-04).
- **Site:** `site/test.mjs` judges every golden answer by meaning in the page: all 2,009 asked, 53 right, 44 wrong;
  `site/golden-meaning.json` raised to 53 right, 44 wrong (2026-12-05; 51, 44 before; the owner's 49, 44 of
  2026-12-04).
- **A long question** (an arguana passage, 793 characters; native): 3.0 s, peak 314 MB. Before the meeting moved to the
  concept agents' `reach`, the walk from every phrase took 12.2 s and 4.0 GB, and in the browser it ran out of memory
  (wasm `unreachable`), which stopped every question after it.
- **FineWeb-edu in the chat** (2026-12-04; HuggingFaceFW/fineweb-edu sample-10BT, files of 1, 5 and 20 MB uploaded in
  Chromium; 30 questions a file drawn from its own "X is Y" sentences, judged by the engine's judge): the live site
  read 1 MB in 13.8 s, 5 MB in 49.8 s and the first 16 MB of 20 MB in 117.6 s; with the reader's walk on reused
  storage (`qecga/grammar.hpp`, `walk`; `synaptic/code.hpp`, `Compiler::advance`) 13.4 s, 34.8 s and 88.1 s, every
  reading byte for byte the same (5 MB of passages, 2,000 golden questions). A 1 MB file's time is mostly the store's
  own: opened for the ingest, written whole, opened again. After 5 MB: 2 right, 3 wrong, 25 silent of 30; after
  16 MB: 5 right, 3 wrong, 22 silent. Of the 25 silent, 21 were several stated facts closing the gap equally ("What
  is cadmium sulfide?": a yellow solid, a direct bandgap semiconductor), which said nothing. Since each is said
  (`live.hpp:1083`, `kept`; native): after 5 MB 5 right, 21 wrong, 3 silent; after 16 MB 8 right, 14 wrong, 8
  silent. Most of the wrong are lists the gold is not among (misread facts: "girl is 1", "sea level is 17 meters")
  or the gold among others the judge does not accept ("direct bandgap semiconductor and yellow solid").
- **Not re-measured since 2026-12-02:** golden ingest plus settle 53 s (settle 22 s); session load about 2.4 s; browser
  boot 2–4 s; the golden store 15 MB (`q/b` 5.3 MB, `q/n` 7.4 MB, `q/a` 3.0 MB).

## The rules (svr-net/knowledge `CLAUDE.md`), checked 2026-12-03

| Rule | Status | Where in the code |
|---|---|---|
| No source kept | met | store `capsules.hpp:122` (`Entry`, no text), `:392` `baseOf`; `tests/test_knowledge.cpp` |
| Meaning only, grouped by meaning | met | store `capsules.hpp:329` `kindTree`, `:392` `baseOf`, `:370` `familiesOf`; `live.hpp:332` |
| No links back to sources, no counts | met | `capsules.hpp:122`: no source field, facts a set |
| Elliptic CGA only | partly met | facts taken by operators and incidence: each fact's predicate operator (`kernels_n.hpp:291` `predicateTurn`, poles from the base) then its rotor (`kernels_n.hpp:240` `turnedOnto`), the question's operators (`live.hpp:827` `ofVerb`), fused in `walk_n.hpp:546` `reach` -- the tag filter is gone (2026-12-04). Not met: a verb's operator carries exactly its stated facts, so one step is still the stated facts; the geometry decides only in the relation walk's composed steps |
| No LLM or ML | met | `tests/test_policy.cpp`, store `test/test_policy.cpp` pass |
| Learning is geometric | not checked (unchanged) | `nsphere.hpp`: `settle` |
| Meaning and reasoning (with "no verbs and no caps in answering", the owner, 2026-12-03) | partly met | a fact is its own operator, its role and polarity part of it (`kernels_n.hpp:291`, `walk_n.hpp:546`); answers hold by incidence; no verb's sense and no cap. Not met: one fact of several reaching a candidate said by order (`live.hpp:1083`); one step's incidence holds for every stated fact. Open for the owner: the verb's pole is a verb's operator in answering, which the 2026-12-03 rule ("never a verb's versor") did not allow |
| No GitHub Actions | met | no workflow in any repository's tip; the site tested by hand |
| All maths in compute | met | compute `walk_n.hpp:532`, `kernels_n.hpp`; `tests/test_policy.cpp` check 5 |
| Capsules in store, agents in synaptic, kernels in compute | met | store `synstore/capsules.hpp` (the knowledge's), `synstore/qecga/capsule.hpp`, `synstore/qecga/capsules.hpp` (the grammar's); synaptic `qecga/store.hpp` reasons over them (`Store : Capsules`) |

## What is not done

- **A 50 GB file is not read in the page.** The engine in a browser holds what it reads in memory (wasm32: 4 GB at
  most; about 60 MiB of it per MB read), so it reads at most 16 MB of one file, and the store is written whole at every
  change (a file of it over GitHub's 100 MB is refused). Next, agreed with the owner: the base in parts, loaded only
  where touched (step 2), then a design for the store's growth toward 1/100 of the text put to the owner (step 3).
  The device receiver (`synaptic-engine receive`, libgit2 natively) was built and tested, then set aside for the page's
  own path (the owner, 2026-12-03); it is in this checkout's stash, not in the repository.

- **Answer quality is low.** Most questions get no answer. Most wrong answers come from misreading English (adversarial and web questions especially).
- **One step of answering is the stated facts.** From a concept's own point a fact's rotor always turns it onto the other end, so incidence decides nothing there; the geometry decides only in the relation walk's composed steps.
- **Saying:** several equal answers are each said (the owner, 2026-12-04), the store's misread facts among them, so
  most such lists are judged wrong; irregular plurals take a singular verb ("Bacteria causes infection"); no articles.
- **The owner's decisions (2026-12-03):** no verbs and no caps in answering, recorded in svr-net/knowledge `CLAUDE.md`; the grammar's capsules moved to svr-net/store, their reasoning kept here.
- **A settle is still what moves old concepts.** New facts move only new concepts until the next settle. A store that was never settled is placed whole when it is opened.
- **Uploads get slower as the store grows.** Every change rewrites the whole base.
- **The browser reads at most 16 MB of one file** (8 MB on a device reporting 4 GB of memory or less), about 6 s a MB
  in node (5.5 s a MB in Chromium, 2026-12-04); of a larger file the first part, said so. A 50 GB file is read by `synaptic-engine ingest` on a machine.
  A file a phone stops giving (Android's NotFoundError, a cloud file or one still downloading) is said so, with what to
  do; what was read before it stopped is kept. Not tested on a real Android phone: only on an emulated one.
- **The families are only as good as the kind facts read.** Most of golden's 49,258 families are single concepts.
