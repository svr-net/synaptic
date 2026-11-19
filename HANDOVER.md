# synaptic -- handover

Elliptic CGA only: every part of the language and its memory is points, caps and versors of the elliptic conformal
model. No LLM of any kind, no word statistics, no counts (CLAUDE.md, the owner's rules).

## The state (2026-11-14)

- **One backend: the adaptive operator network** (`include/synaptic/backend.hpp`, class `Operators`, over compute's
  `operators_cga.hpp` and `operators_program.hpp`). The geometric memory it replaced is deleted, with its GPU learning
  scan, the product-state prototype and the meaning index.
  - A concept's point is the codeword its name picks (a maximum-orthonormality code; qubits: the fewest whose code
    holds every concept with room). A fact's operator is its turns as said, one key: a verb of the network.
  - A verb's facts are split into matchings (no subject twice, no object twice), one rotation each; a read takes the
    stages whose facts start from the concept read, and a concept the verb says nothing of gets no landing.
  - Each stage holds a cap on each of its ends, from where its own facts land there, drawn so the worst landing is
    halfway to the edge; its core is depth 1, so a stated fact lands "at the centre", as the grammar's walks need.
    An end keeps one cap a way (decoding and encoding), and no cap is wider than the code's bound: a fact a stage's
    versor does not carry is a miss, never a cap widened to hold it (and with it every other end's reads).
  - A stage's versor may be odd (a rotation with a reflection): facts that swap two concepts ("a married b", "b married
    a") are carried only so. Forced to a rotation, one broke and its widened cap answered "b and f" (compute's tests).
  - Stages are numbered in 32 bits (a hub of K facts has K stages; 16 bits wrapped past 65,535) and found by index:
    staging a hub of 66,000 facts takes 0.3 s (it took 13.7 s), a read finds its stages without a look through all.
  - A stage's rotation is kept in its ends' coefficients (a few KB) and learned when a read first turns through it,
    held within `SYNAPTIC_MEMORY_LIMIT` (MiB, default 1024): past it, the least recently read are let go and learned
    again when needed -- slower, never stopped. A point is kept as its codeword's index and made when needed.
  - A modifier only narrows: each fact is also learned without the far end's modifiers.
  - Concepts said only alike (exactly the same facts) are one place: one meaning, the others aliases.
  - `learn` is incremental (only the touched verbs' rotations are let go); learned whole it equals `build()` from the
  names and facts.
- **The store is read concept by concept** (`capsule/kept.hpp`, codec `capsule-segments-2`): segments split by subject,
  widening four times a merged level; an object index beside each (object concept -> hashes of the subjects that say
  something of it); definitions apart; merges residue by residue, committed as they go. A session activates the
  concepts a question names and those its reads reach (each a virtual actor of the session), answering again until
  nothing new is reached, and lets go past `SYNAPTIC_MEMORY_LIMIT`: half for what is read in, a quarter for learned
  rotations, a quarter for parts read. A verdict amends the subject's parts and appends its fact.
- **The capsule keeps names and facts only** (`capsule/capsule.hpp`): no geometry, since the points follow from the names
  and the rotations and caps from the facts. A capsule an older engine kept with points is read; its points are not used.
- **Scans on an injectable device** (compute's `operators::device()`): the CPU's fused kernels by default; with
  `-DSYNAPTIC_QPU=ON`, a hardware GPU where the process has one (`QPU=any`: a software one too).
- **The English program** runs on a memory of its own, also the operator network (`english.hpp`).

## Measured

- synaptic's tests: 19 of 19 on the operator network; compute's 2 of 2 (3 of 3 with the GPU build).
- The 13 MB store's facts (240,069): every stage learned in 2.8 s, holding 58 MB (the basis-kept form: 8.6 s, about
  1.9 GB); every fact read back both ways with 0 misses, the same counts within an 8 MB budget.
- A session on a 200 MB FineWeb store (3.3 M facts), four questions: 450 MB at its peak with a 512 MB budget, 164 MB
  with 64 MB, the same answers as reading it whole (which took 2.75 GB; the basis-kept form about 9 GB, and took a NAS
  down). Upgrading that store from the earlier format: 6 s, 103 MB.
- ui's live end-to-end (`scripts/e2e-live.sh`, 10 golden questions a set): all checks pass; sciq 2/10 and squad 2/10
  rendered answers hold the gold answer (the same as the replaced backend); the slowest question 0.4 s.
- Ingest of the 12 golden sets' text (14 MB) into a fresh store: 2 min 28 s on 4 cores (the replaced backend: 4 min
  23 s). Most of what remains is reading English.

## What that does not show, and what is not done

- A session holds what its questions reached, within the budget: a concept with more facts than an eighth of the
  budget holds is read only so far (its first facts in the canonical order), and a question that reaches past the
  budget is answered with what is held. The words a question names that no held name spells and no concept of the
  store is named are reported missing (a word only inside a longer name not held counts missing).
- The tools (`program`, `interpret`, `listed`, `facts`) still read a store whole: an operator's, not a session's.
- Answer quality is low on the golden sets (2 of 10): reading English into facts is where it is lost.
- Each meaning once beyond exact aliases: the replaced backend let go a narrower concept's fact where a wider concept
  that the same was said of held it; the network has no such implication yet, so such facts are each kept.
- Of readings as deep as each other, the grammar's walk picks by its states' nearness, which on fixed codewords is the
  code's small noise: which star of `a* b*` takes a run of words is a tie (`tests/test_code.cpp` checks that it parses).
- The GPU path is measured only on a software GPU (slower than the CPU's kernels, as expected); not on a real one.
- A 50 GB ingest is not measured; at today's rate it would take days on 4 cores.
