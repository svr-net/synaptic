# synaptic -- handover

Encode and decode meaning with elliptic CGA micro programs, with reasoning driven by conformal mappings
(svr-net/knowledge `CLAUDE.md`, the owner's rules). No LLM of any kind, no word statistics, no training. Every status
below was checked against the code on 2026-12-02; re-check it before repeating it.

## The state (2026-12-02)

- **Knowledge on adaptive S^n** (`qecga/nsphere.hpp`):
  - Concepts are points of S^15. A fact is carried by its verb's sense for its object: a rotor, then a dilation, into the object's cap.
  - The settle places the points by the owner's gradient seek. Its concept agents are the kind tree's families.
  - Senses carrying strangers are lifted (S^31, S^63, ...) or parted.
  - A session places whatever was read since the settle the same way, holding the settled points.
  - The S^2 engine, its answering paths, its settle and its switches are gone.
- **The store** (`qecga/live.hpp`, codec `qecga-1`):
  - Four files: `q/b` (qb7, the whole store in one file grouped by the kind tree, verbs included), `q/n` (points), `q/a` (adaptation) and `c/codec`.
  - Read memory-mapped (`synstore::GitStore::map`) and written whole at every change.
  - Nothing is hash-filed, no capsule keeps an agent, and no S^2 frame is kept.
  - Earlier formats are read and folded in at the next write.
- **Answering:**
  - Each read is a sense's cap test, or two senses composed (forward or back).
  - The sense agents adapt what they carried.
  - The answer agent says an answer only where a stated fact backs it and it meets everything else the question names, including the modifiers a concept is held without.
  - Equal depths from two senses of one concept are said by neither.
  - Yes/no is the adapted sense's cap test.
- **English** (`synaptic/english.hpp`, `english_syn.hpp` on `qecga/grammar.hpp`):
  - The grammar, question and store agents read texts and questions by the English program's automata.
  - A single plain word after any copula (or an auxiliary or degree word, or in a list) is a quality, `be@quality`.
  - "What type/kind/part of X" asks no "be of X".
- **Agents** (`qecga/agents.hpp`): every step is an agent's program, on `Agents` (24-byte notes) for the engine and `Runtime` for the Cl(4,1) core. Each agent's messages are its run of the sorted queue, and lanes claim agents by compare-exchange with no lock. The settle's sense agents adapt in rounds, their cap tests answered together by compute's GEMM-tiled SIMD kernel (`qecga/kernels_n.hpp`, `strangersOf`).
- **All maths is in svr-net/compute** (the owner's rule, restated 2026-12-02): the S^n kernels in `qecga/kernels_n.hpp` (blends, basins, the fused cap test, sense maps, the seek step, lifting, the stranger sweep, the split) and a capsule's in `qecga/kernels.hpp`. synaptic calls them; `tests/test_policy.cpp` fails on a maths function anywhere in it, code or tests. Moving them changed no byte: golden's `q/b`, `q/n`, `q/a` and all 2,009 answers are identical.

## Measured (2026-12-02)

- **Tests:** 8 ctest suites pass: say, qecga, nsphere, qecga-cli, policy, knowledge, cli (31) and policy-engine.
- **Golden** (881 comparable questions): 44 right, 49 wrong, 788 silent. 47% of the answers given are right. The S^2 engine it replaced scored 52 / 90.
- **Speed:**

  | Step | Time |
  |---|---|
  | Golden ingest plus settle | 53 s |
  | Settle alone | 22 s |
  | Session load (native) | about 2.4 s (peak 317 MB; 573 MB after 2,009 questions) |
  | Browser boot | 2–4 s |
  | One-line upload into golden (native) | about 3 s |

- **Store size:** the golden store is 15 MB (`q/b` 5.3 MB, `q/n` 7.4 MB, `q/a` 3.0 MB).
- **Site:** `site/test.mjs` judges every golden answer by meaning in the page (44 right, 49 wrong, 788 silent of 881), never worse than `site/golden-meaning.json`, and an upload's answer is judged right.

## The rules (svr-net/knowledge `CLAUDE.md`), checked 2026-12-02

| Rule | Status | Where in the code |
|---|---|---|
| No source kept | met | `live.hpp`: `baseOf`; `q/n`, `q/a` |
| Meaning only, grouped by meaning | met | `live.hpp`: `kindTree`, `baseOf`, `familiesOf` |
| No links back to sources, no counts | met | |
| Elliptic CGA only | met | `nsphere.hpp`: `sense`, `fusedDepth` (compute's `senseMap`, `fusedDepth`) |
| No LLM or ML | met | |
| Learning is geometric | met | `nsphere.hpp`: `settle` (the owner's exceptions of 2026-11-24 and 2026-11-30) |
| Meaning and reasoning | met | `live.hpp`: `answerOnSphere` (compositions into caps); points are frames; unsettled concepts placed by their facts |
| No GitHub Actions | met | only Pages' own build (the owner's exception, 2026-11-30); everything is tested by hand |
| All maths in compute | met | compute `qecga/kernels_n.hpp`, `qecga/kernels.hpp`; `tests/test_policy.cpp` (check 5) |

## What is not done

- **The multi-directional walk floods** (compute `qecga/walk_n.hpp`, the `walk` diagnostic, 2026-12-03). From the question's concepts, compositions of senses carry points into about 138,000 of the 141,229 concepts, all at the depth floor (2.5e-08). On 98 judgeable golden questions: the gold met by every direction in 59, the deepest meeting alone in none; no meeting in 22; no gold capsule in 16. Too many senses' dilations carry nearly any point into their caps. The walk is not used in answering.

- **Answer quality is low.** Most questions get no answer. Most wrong answers come from misreading English (adversarial and web questions especially).
- **A settle is still what moves old concepts.** New facts move only new concepts until the next settle. A store that was never settled is placed whole when it is opened.
- **Uploads get slower as the store grows.** Every change rewrites the whole base.
- **The families are only as good as the kind facts read.** Most of golden's 49,258 families are single concepts.
