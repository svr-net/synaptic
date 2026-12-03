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
  - Four files: `q/b` (qb7, the whole store in one file grouped by the kind tree, verbs included), `q/n` (points), `q/a` (adaptation) and `c/codec`.
  - Read memory-mapped (`synstore::GitStore::map`) and written whole at every change.
  - Nothing is hash-filed, no capsule keeps an agent, and no S^2 frame is kept.
  - Earlier formats are read and folded in at the next write.
- **Answering** (`qecga/live.hpp`, agents in `qecga/agents.hpp`): one system of agents, notes only.
  - The orchestrator runs `OP_ASK` (question agent), `OP_NAMES` (store agent), `OP_CLOSE` and `OP_MEET` (answer agent),
    `OP_SAY` (grammar agent).
  - The concept agents (one a kind-tree family) answer `OP_REACH`: what a concept's stated facts reach, by compute's
    fused `walk_n.hpp` `reach` (filter, the fact's own rotor and incidence in one pass).
  - A gap is closed only by stated facts of the asked verb (forward for "s v ?", back for "? v o"), a clause fed on
    first. A yes/no question is the facts joining its two concepts, else through a kind fact. A relation is the facts
    joining its two, else the walk between them. Several closing a gap: the one every phrase reaches by a stated fact.
  - The grammar agent says the answer as a sentence from the capsules' facts, its verb agreeing in number.
- **English** (`synaptic/english.hpp`, `english_syn.hpp` on `qecga/grammar.hpp`):
  - The grammar, question and store agents read texts and questions by the English program's automata.
  - A single plain word after any copula (or an auxiliary or degree word, or in a list) is a quality, `be@quality`.
  - "What type/kind/part of X" asks no "be of X".
- **Agents** (`qecga/agents.hpp`): every step is an agent's program, on `Agents` (24-byte notes) for the engine and `Runtime` for the Cl(4,1) core. Each agent's messages are its run of the sorted queue, and lanes claim agents by compare-exchange with no lock. The settle's sense agents adapt in rounds, their cap tests answered together by compute's GEMM-tiled SIMD kernel (`qecga/kernels_n.hpp`, `strangersOf`).
- **All maths is in svr-net/compute** (the owner's rule, restated 2026-12-02): the S^n kernels in `qecga/kernels_n.hpp` (blends, basins, the fused cap test, sense maps, the seek step, lifting, the stranger sweep, the split) and a capsule's in `qecga/kernels.hpp`. synaptic calls them; `tests/test_policy.cpp` fails on a maths function anywhere in it, code or tests. Moving them changed no byte: golden's `q/b`, `q/n`, `q/a` and all 2,009 answers are identical.

## Measured (2026-12-03)

- **Tests:** synaptic's 8 ctest suites pass (say, qecga, nsphere, qecga-cli, policy, knowledge, cli, policy-engine);
  store's 5 (with `capsules_test`); compute's `test_walk_n`.
- **Golden** (881 comparable questions): 48 right, 32 wrong, 792 silent, 9 uncheckable.
- **Site:** `site/test.mjs` judges every golden answer by meaning in the page: all 2,009 asked, 48 right, 32 wrong, 792
  silent; `site/golden-meaning.json` raised to 48 right, 32 wrong.
- **A long question** (an arguana passage, 793 characters; native): 3.0 s, peak 314 MB. Before the meeting moved to the
  concept agents' `reach`, the walk from every phrase took 12.2 s and 4.0 GB, and in the browser it ran out of memory
  (wasm `unreachable`), which stopped every question after it.
- **Not re-measured since 2026-12-02:** golden ingest plus settle 53 s (settle 22 s); session load about 2.4 s; browser
  boot 2–4 s; the golden store 15 MB (`q/b` 5.3 MB, `q/n` 7.4 MB, `q/a` 3.0 MB).

## The rules (svr-net/knowledge `CLAUDE.md`), checked 2026-12-03

| Rule | Status | Where in the code |
|---|---|---|
| No source kept | met | store `capsules.hpp:122` (`Entry`, no text), `:392` `baseOf`; `tests/test_knowledge.cpp` |
| Meaning only, grouped by meaning | met | store `capsules.hpp:329` `kindTree`, `:392` `baseOf`, `:370` `familiesOf`; `live.hpp:328` |
| No links back to sources, no counts | met | `capsules.hpp:122`: no source field, facts a set |
| Elliptic CGA only | partly met | reach by each fact's rotor and incidence (compute `kernels_n.hpp:236`, `walk_n.hpp:532`); facts taken by a filter of the asked verb's tags (`live.hpp:785`); from a concept's own point incidence holds for every stated fact (663,182 of 663,182), so one step is the stated facts |
| No LLM or ML | met | `tests/test_policy.cpp`, store `test/test_policy.cpp` pass |
| Learning is geometric | not checked (unchanged) | `nsphere.hpp`: `settle` |
| Meaning and reasoning | partly met | a fact is an operator (its rotor, `kernels_n.hpp:196`); answers hold by incidence, not cap tests; rotations only; the senses unused in answering -- "no verbs and no caps" (the owner) against `CLAUDE.md`'s "a verb is a versor", "cap test": for the owner |
| No GitHub Actions | met | no workflow in any repository's tip; the site tested by hand |
| All maths in compute | met | compute `walk_n.hpp:532`, `kernels_n.hpp`; `tests/test_policy.cpp` check 5 |
| Capsules in store, agents in synaptic, kernels in compute | partly met | store `capsules.hpp`; the grammar's qecga Store (`qecga/capsule.hpp`, `qecga/store.hpp`) still in synaptic |

## What is not done

- **Answer quality is low.** Most questions get no answer. Most wrong answers come from misreading English (adversarial and web questions especially).
- **One step of answering is the stated facts.** From a concept's own point a fact's rotor always turns it onto the other end, so incidence decides nothing there; the geometry decides only in the relation walk's composed steps.
- **Saying:** several equal answers say nothing; irregular plurals take a singular verb ("Bacteria causes infection"); no articles.
- **For the owner:** reconcile "no verbs and no caps" with `CLAUDE.md`'s "a verb is a versor" and "cap test"; and whether the grammar's qecga Store (`qecga/capsule.hpp`, `qecga/store.hpp`) moves to svr-net/store.
- **A settle is still what moves old concepts.** New facts move only new concepts until the next settle. A store that was never settled is placed whole when it is opened.
- **Uploads get slower as the store grows.** Every change rewrites the whole base.
- **The families are only as good as the kind facts read.** Most of golden's 49,258 families are single concepts.
