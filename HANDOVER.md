# synaptic -- handover

Elliptic CGA only: every part of the language and its memory is points, caps and versors of the elliptic conformal
model. No LLM of any kind, no word statistics, no counts (CLAUDE.md, the owner's rules).

## The state (2026-11-15)

**Against the owner's rules (checked 2026-11-16, `CLAUDE.md`):** grouped by meaning -- not met (facts grouped by a
hash of the name, `include/capsule/kept.hpp`, `partOf`); learning is geometric -- partly met (a concept's point is its
name's codeword, compute `operators_cga.hpp`, `build`); meaning and reasoning -- not met (verbs are rotations, not
conformal mappings; capsules are not grouped or related by operators; reasoning does not compose versors into caps). The
design below describes the code as it is, not as the rules require.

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
  - Within the budget a question works with a span of its own (`Session`: `kSpanFacts` 32,000 facts held;
    `kReachParts` 128 parts read of what others say of a concept; names read four at a time, so the span stops the
    reading too). Its time follows what it reaches, not the store's size nor how long the session has run. Past the
    span the session starts clean: reading back in what the last question reached made the next one slow (on the
    deployed store, a simple question after a broad one took 8-16 s).
  - A read looks its landing up: a stage keeps where each of its ends' points lands among its ends (compute's
    `Operator::land`), so the machine turns no point of 2^n coordinates.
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
- ui's live end-to-end (`scripts/e2e-live.sh`, 40 golden questions a set): all checks pass; on the two-set store sciq
  16/40 and squad 5/40 rendered answers hold the gold answer, on all twelve sets (`--full`) 11/40 and 3/40 -- the same
  with and without the question's span; `--full`'s e2e 116 s with it, 647 s without (slowest question 1.8 s, 9.3 s).
- The grammar skill (2026-11-19: `include/synaptic/grammar_syn.hpp`, generated by `tools/grammar.cpp` from Kittredge and
  Farley's "An Advanced English Grammar", 1913, on svr-net/knowledge's `grammars` branch): 29 word classes, 114
  principal parts of 83 verbs, and the passive, compound-predicate and relative-clause building blocks the English
  program's rules now use. ui's live end-to-end, two-set store, 40 questions a set, the same day: sciq 17/40 and squad
  4/40 without it, 17/40 and 5/40 with it, all checks passing; 6 of 80 answers changed, none that held before lost.
  Too few questions to call it better than noise; what it does show is the passive read the right way round.
- A 92 MB FineWeb sample (20,000 documents, 1,280 parts), the chat's 18 sample questions: 0.1-0.3 s each (before the
  span: 1-4 s; the time grew with the store, and the deployed store, 17,664 parts, did not answer at all); a relation
  or a long open question about 2 s (before: 9 s, 24-30 s).
- Ingest of the 12 golden sets' text (14 MB) into a fresh store: 2 min 28 s on 4 cores (the replaced backend: 4 min
  23 s). Most of what remains is reading English.

## What that does not show, and what is not done

- Reading English, of readings as deep: the one that reads its words in the fewest, longest phrases (each state of
  a rule's automaton is of its phrase, a concept of the automaton's memory; a step is near where the next state lies
  in the cap of the last one's phrase), then the states' own inner products as before. Before, the states' inner
  products alone chose -- codewords' noise -- and a defining sentence was cut where a later clause could begin: "DNA
  is a double stranded molecule held together by weak hydrogen bonds" was read as "DNA be double". It is now "DNA be
  double stranded molecule" and "molecule hold @by weak hydrogen bonds" (a rule for what is said of a copula's object
  by a verb's form after it). Reading 19 MB took 36 s here (before: minutes; a step's nearness is one read, kept).
- What it still reads wrongly: a word of a class is never a name, so a noun that is also a listed verb ("release",
  "forms", "causes") is read as the verb; a participle or an adjective after a copula is an identity ("DNA be
  packaged", "sun be rising"); a noun phrase's head is its last word ("macromolecule capable"). On the 19 MB sample
  "What is DNA?" now says "macromolecule capable, focused and double stranded molecule" -- better, not good.
- Words: a run of marks alone ("--", "-") and a mark at a word's end are no part of a name, nor is "!"; a dash, a
  curly or angled quote and an ellipsis are marks, a curly apostrophe an apostrophe. A store read before this keeps
  such names until it is rebuilt from its sources (`scripts/ingest.sh --rebuild`).
- "Confident" says a read's answer is a stated fact (its point lands in the answer's cap), not that it is the best
  thing to say: of a concept's stated facts each lands as deep, and the order of names picks which are said.
- A question reads within its span: a concept said of by subjects in more than 128 of the store's parts is answered
  from the first of them in the store's order, and a question whose reasoning reaches past 32,000 facts with what is
  held by then. Which facts those are is the store's order, not their worth: nothing ranks them.
- Answers among a concept's stated facts are all as deep (each lands at its cap's core), so which are said is the
  order of names ("What is DNA?": "accessible, acronym and almost"). On a large store this is most of what is wrong
  with an answer; it is a question of design, for the owner.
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
