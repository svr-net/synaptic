# synaptic

The knowledge engine behind the chat (svr-net/ui). Meaning is encoded and decoded by elliptic CGA micro programs, and
reasoning is driven by conformal mappings (CLAUDE.md). Nothing is trained, sampled or learned by a loss. No outside
model is used.

## The engine: qecga (`include/qecga`)

- **`mv.hpp`** (in svr-net/compute, `qecga/mv.hpp`, shared): the conformal algebra Cl(4,1). A multivector has 32 blades over e1, e2, e3, e+ and e−. It provides the
  geometric, outer and inner products, reverse, dual and inverse, and versor sandwiches. The pseudoscalar I (I² = −1)
  is central.
- **`conformal.hpp`** (in svr-net/compute, `qecga/conformal.hpp`, shared): the elliptic space. Points lie on a sphere of radius R. A cap is an IPNS sphere, held as a grade-4
  OPNS. The versors that keep the sphere are rotors, reflections, inversions in orthogonal spheres and elliptic
  dilations. The fused kernel compiles a versor into its 5×5 matrix on grade 1.
- **`capsule.hpp`:** a meaning capsule, one multivector per concept:
  - grades 0 and 5: its amplitude;
  - grade 1: its point;
  - grade 2: its orientation;
  - grade 3: its link to a class;
  - grade 4: its cap.

  Its 64-bit key [Domain | Predicate | Entity] places it.
- **`store.hpp`:** facts as rotors carrying one capsule's point onto another's.
  - Deduction carries a point forward, and the conformal cap test decides where it lands.
  - Abduction carries it back by the reversed rotor.
  - Induction makes a parent cap over phase-aligned members.
  - Fusion and the saved state complete the store.
- **`agents.hpp`:** micro programs (reflect, invert, dilate, bivector exponential, cap focus, abduce step, interfere,
  constrain, induce, message, cap blend, round) run by virtual agents on an (epoch, receiver, seq) scheduler. It is
  lock-free and gives the same answer serially or in parallel.
  - `OP_CAP_BLEND d`: a branch's amplitude becomes the blend of domain d's capsules covering its point, each weighted by
    its cap's conformal test P . S.
  - `OP_ROUND k`: branches wait while the program's round k runs between epochs, until it reports it is done.
- **`nested.hpp`:** an adaptive nested estimate (svr-net/compute's `anmc_cga.hpp`: VaR, ES, EPE, deterministic) run by the
  agents.
  - Its anchors are capsules: point, cap, and value as amplitude.
  - Its proxy is an `OP_CAP_BLEND` program: compute's to 5e-13.
  - Its refinement rounds are an `OP_ROUND` program: compute's estimate bit for bit, serial or parallel
    (`tests/test_nested.cpp`).
- **`grammar.hpp`:** the English program's own memory in the same engine.
  - Each word, class and verb form is a capsule, and each lexicon fact ("kills be verb", "kills form kill") is a rotor.
  - A word is of a class where its point, carried by "be", lies in the class's cap.
  - Each grammar rule compiles into an automaton held as a store of its own: states are capsules, and steps are rotors
    under their labels. A state, its steps' rotors and its "be accept" are made the first time a sentence reaches it:
    the rules are inlined within each other, so far more states exist than any sentence reaches.
  - A sentence is read by carrying the states it is in by each word's labels. Of the readings that end in the cap of
    "accept", the deepest wins. Ties go first to the reading with the fewest turned words, then to the one that keeps to
    its phrases, then to the one whose states' points lie nearest in turn.
- **`live.hpp`:** the knowledge store (codec `qecga-1`):
  - `q/c/<key>`: one file per capsule;
  - `q/w/<word>`: the way in by words;
  - `q/p`: the predicates.

  A session reads a capsule's file the first time a question reaches it. An ingest or a verdict writes only the files a
  fact touches. Stores of an earlier format (`operators-3`, `-4`, `-5`) are upgraded in place.

## English, read and asked

`synaptic/english.hpp` reads English with the English program (`synaptic/english_syn.hpp`). The program is written in
the synaptic language (`syntax.hpp`, `code.hpp`; see [`LANGUAGE.md`](LANGUAGE.md)), and its rules run on
`qecga/grammar.hpp`.
- **A text:** the grammar agents read it -- `OP_SENTENCES` (its sentences), `OP_READ` (each walked through the
  "sentence" rule's automaton), `OP_REFER` (its facts written) -- and the store agent keeps each fact once (`OP_KEEP`);
  its clauses become facts (verbs, denials, roles and modifiers). Every step of the engine is an agent's program
  (`qecga/agents.hpp` lists the kinds and their ops). A pronoun stands for what the text was last about, held while the
  text is read and nowhere after; a list after a colon is read with the sentence before it ("tallied", "listed").
- **A question:** it becomes the read it asks: a query, a test, or a clause fed through another.
- **No C++ rule reads English:** sentence shapes are the program's rules; a word's class and form are what the
  program teaches -- each word's own facts, else its ending's ("ed mark verb", "ies stem y", "ies be plural"), decided
  by cap test in the grammar's memory.

`synaptic-engine` (tools/engine.cpp) is the command ui's server runs. Its commands are ingest, session, serve, stat,
size, facts, capsule, compact, upgrade and witness. An accepted answer keeps its fact, and a rejected one keeps its
denial.

No text, title, reading order or count is kept. `tests/test_knowledge.cpp` checks that no sentence or title of what was
read lies in any blob of the store.

## Tools

- `qecga_cli`: the engine from a script.
- `qecga-golden`: one golden set answered.
- `reader-dump`: what the English program reads each line as, so two readers can be compared byte for byte.

## Building

Header-only, on svr-net/compute (lanes, token identity, and qecga's algebra core: `qecga/mv.hpp` and
`qecga/conformal.hpp`). The knowledge engine also needs svr-net/store and libgit2.
All are sibling checkouts by default:

```
cmake -S . -B build && cmake --build build -j && ctest --test-dir build -j
```

The tests are run by hand before a pull request merges, against compute's and store's `main`. There are no GitHub
Actions in any repository (the owner, 2026-11-17). ui builds its engine against this repository's `main`.

## The site (GitHub Pages)

`docs/` is the site served at svr-net.github.io/synaptic/: the doc pages at its root (the home page) and the QA chat at
`chat/`, with this engine built as WebAssembly running in the visitor's browser on a copy of the golden store
(svr-net/knowledge `stores/golden`). Its sources, build and test are in `site/` (see `site/README.md`); `docs/` is
built by `site/build.sh` and is not edited by hand.
