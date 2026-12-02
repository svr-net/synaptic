# synaptic

The knowledge engine behind the site at svr-net.github.io/synaptic/. Meaning is encoded and decoded by
elliptic CGA micro programs, and reasoning is driven by conformal mappings (svr-net/knowledge `CLAUDE.md`, the owner's
rules). Nothing is trained, sampled or learned by a loss. No outside model is used. Every step is a virtual agent's
program.

The whole design, in detail: [`ARCHITECTURE.md`](ARCHITECTURE.md). Where things stand: [`HANDOVER.md`](HANDOVER.md).

## Knowledge: conformal mappings of adaptive S^n (`include/qecga/nsphere.hpp`)

Every number below is made by svr-net/compute's fused kernels (`qecga/kernels_n.hpp`, `qecga/kernels.hpp`): all maths
lives there (the owner's rule). This repository holds the programs, the agents and the store, and decides on what the
kernels return; `tests/test_policy.cpp` fails on a maths function called anywhere in its production code.

- **A concept** is a point of S^15, a null vector of R^{16,1} (svr-net/compute `qecga/sphere.hpp`), with its cap: a point
  is inside when X . S >= 0. A point by itself means nothing; it is a frame to compute in. Its key gives it a frame point
  to start from, in any dimension.
- **A fact** "s v o" (v a verb in a role, or denied: an operator of its own) is carried by v's **sense** for o: the rotor
  from the conformal blend of the sense's subjects to o, then the dilation about o just strong enough to carry every
  subject into o's cap. One conformal map carries many points into one cap; how strongly it contracts is geometry,
  never a count.
- **The fused cap test**: a rotor then a dilation change a point's angle to o in a fixed way, so a sense's whole cap test
  is one inner product with its basin's centre -- the same verdict and depth as applying the map (compute's
  `fusedDepth`; `tests/test_nsphere.cpp`). Testing every concept against a sense is one pass over the points, in chunks across every
  core, each claimed by compare-exchange with no lock (`agents.hpp`, `Lanes`).
- **The settle** places the points by the owner's gradient seek: each subject turned along the geodesic toward the blend
  of its frame point and its fellow subjects, by a step it learns (halved where it turns back), until no point moves
  farther than the narrowest cap. The concept agents doing it are the kind tree's families (`live::familiesOf`), never
  a hash of a key. A session places what was read since the settle the same way, the settled points held
  (`placeUnsettled`).
- **Adaptive S^n**: a sense whose basin holds a concept no fact of it says (a stranger) is tested in S^31, S^63, ... for
  as long as each doubling takes strangers away (`OP_LIFT`), and parted where one still does (`OP_SPLIT`). Adapting only
  ever takes away what a sense carries.

## Answering (`include/qecga/live.hpp`, `Session`)

A question is read into its reads (synaptic's English program), then answered by the answer agent (`OP_NAMES`,
`OP_SPHERE`):

- "s v ?": each sense of v applied to s; the objects whose caps hold where it lands.
- "? v o": the concepts the sense of (v, o) carries into o's cap.
- "s v o?": that cap test in the adapted sense, and the denial's.
- Where no one sense answers, two are composed, V2 V1: forward ("What does penicillin cause?": kill bacteria, then
  cause infection) or back ("What kills infection?"). The step the question does not name is a doing (a verb in no
  role, not be or kind). "How is a related to b" is the same search, said as the way it found.
- The sense agents adapt what they carried (`OP_LIFT`, `OP_SPLIT`, `OP_BASIN`); then the answer agent chooses
  (`OP_ANSWER_STEP`): the deepest of the question's first read, unless one more of its reads reach outranks it; said only
  where a stated fact backs it; with it, the others that same fact's subject and verb state; and only where it meets
  everything else the question names (its concepts beyond the read, and the modifiers a concept is held without),
  reached by stated facts whose senses carry it. Where two senses of the question's concept carry two answers exactly
  as deep, neither is said.
- The answer's facts are said back. Answers are judged against the golden sets by meaning (`OP_JUDGE`: the store's
  "be"/"kind" senses), never by spelling.

## The store (`live.hpp`, codec `qecga-1`)

On a branch of the git store (svr-net/store), four files:

- `q/b` -- the base, format qb7: the whole store in one file, grouped by meaning. Every concept in the order of its kind
  tree (the phrase that names it, its head, how it is said, its classes, its facts as predicate, object and polarity),
  and every verb (how it is said, its role). An ingest, a verdict and a settle write it whole; nothing is filed by a hash
  beside it, and no capsule keeps an agent.
- `q/n` -- every point the settle placed (qn2: the dimension, then each key and direction).
- `q/a` -- each sense's adaptation (qa1: the sphere it is tested in, its parts' subjects where it is parted).
- `c/codec`; `p/<key>`, how far an ingest has read a source.

The engine reads each file memory-mapped (`synstore::GitStore::map`: an uncompressed image beside the repository,
mapped in place; in a browser, the bytes the page holds). No text, title, document, order of reading or count is kept;
`tests/test_knowledge.cpp` checks that no sentence or title of what was read lies in any blob. Earlier formats (one
file per capsule, hash-filed shards, word files, a predicate table, S^2 frames, `operators-3/-4/-5`) are read and folded
into the base at the next write.

## English, read and asked (`include/synaptic`)

`english.hpp` reads English with the English program (`english_syn.hpp`), written in the synaptic language
(`syntax.hpp`, `code.hpp`; [`LANGUAGE.md`](LANGUAGE.md)), run on the qecga core (`qecga/grammar.hpp`):

- **A text:** the grammar agents read it -- `OP_SENTENCES`, `OP_READ` (each sentence walked through the "sentence"
  rule's automaton), `OP_REFER` (a pronoun stands for what the text was last about) -- and the store agent keeps each
  fact once (`OP_KEEP`, `OP_WRITE`). Facts: what a verb's subject does to its object, what its prepositions open, what a
  copula equates, a quality a copula says (`be@quality`), a denial; a noun phrase is a concept turned by its modifiers.
- **A question:** the question agent (`OP_ASK`) turns it into the reads it asks -- a query, a test, a clause fed through
  another; "what type/kind/part of X" asks no "be of X".
- **No C++ rule reads English:** sentence shapes are the program's rules; a word's class and form are what the program
  teaches -- each word's own facts, else its ending's ("ed mark verb", "ies stem y"), decided by cap test in the
  grammar's memory.

## The qecga core (`include/qecga`, with svr-net/compute)

The conformal algebra Cl(4,1) (compute `qecga/mv.hpp`, `qecga/conformal.hpp`, fused kernels in `qecga/kernels.hpp`) and
its micro-program engine: `capsule.hpp` (a concept as one multivector), `store.hpp` (facts as rotors: deduction,
abduction, induction), `agents.hpp` (the agent runtime and every op; an (epoch, receiver, sequence) scheduler, the same
answers serially or in parallel), `grammar.hpp` (the English program's memory: words as capsules, classes as caps, each
rule's automaton a store of states and steps) and `nested.hpp` (compute's adaptive nested estimate run by the agents).
The knowledge itself lives on S^n (above).

## The agents (`qecga/agents.hpp`)

grammar agents (`OP_SENTENCES`, `OP_READ`, `OP_REFER`), the question agent (`OP_ASK`), the store agent (`OP_LOAD`,
`OP_KEEP`, `OP_WRITE`, `OP_VERDICT`, `OP_UPGRADE`), the settle agent (`OP_PART`, `OP_SPHERE`), family agents (`OP_PLACE`:
one family of the kind tree each), sense agents (`OP_BLEND`, `OP_LIFT`, `OP_SPLIT`, `OP_BASIN`) and the answer agent
(`OP_NAMES`, `OP_SPHERE`, `OP_ANSWER_STEP`, `OP_JUDGE`). The engine's agents exchange 24-byte notes (`Agents`); the Cl(4,1) core's run on `Runtime`. Each agent's messages are its
run of the receiver-sorted queue; an epoch's agents run on lanes with no lock. The settle's sense agents adapt in rounds,
their cap tests answered together by compute's GEMM-tiled SIMD kernel (`qecga/kernels_n.hpp`, `strangersOf`).

## The engine and tools

- `synaptic-engine` (`tools/engine.cpp`): `ingest [--local-branch] [--mark KEY] [FILE] | session | serve | stat | size | facts |
  compact | upgrade | settle | capsule | witness +|- HEXID QUESTION | judge | words`, each `--local <repo>`. An accepted
  answer keeps its fact; a rejected one keeps its denial.
- `qecga_cli`: the qecga core from a script. `qecga-golden`: one golden set on the qecga core. `reader-dump`: what the
  English program reads each line as.
- `experiments/load.cpp`: skills written by hand into a store, beside the engine and never part of it. (The measurements
  that computed for themselves -- gate-program addresses, relations as forests, S^n feasibility -- are removed: maths
  lives in compute; their results are in the history.)

## Building and testing

Header-only, on svr-net/compute (lanes, token identity, the algebra and every kernel) and svr-net/store (the git
store, libgit2), sibling checkouts by default:

```
cmake -S . -B build && cmake --build build -j && ctest --test-dir build -j
```

Suites: say, qecga, nested, nsphere, qecga-cli, policy, knowledge, cli (`tests/test_cli.sh`), policy-engine. They are
run by hand before a pull request merges. There are no GitHub Actions in any repository (the owner, 2026-11-17).

## The site (GitHub Pages)

`docs/` is the site at svr-net.github.io/synaptic/: the doc pages at its root and the QA chat at `chat/`, with this
engine built as WebAssembly running in the visitor's browser on a copy of the golden store (svr-net/knowledge
`stores/golden`). Sources, build and test are in `site/` (`site/README.md`); `docs/` is built by `site/build.sh` and
never edited by hand.
