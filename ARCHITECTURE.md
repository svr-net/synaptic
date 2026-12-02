# Synaptic -- architecture

How synaptic works, as of 2026-12-01: what it keeps, how it reads, how it places meaning, how it answers, how its
agents run, and how it reaches a browser. Every statement here is about the code in this repository and its two
components (svr-net/compute, svr-net/store); file names are given so each can be checked.

The governing rules are in svr-net/knowledge `CLAUDE.md` (the owner's rules on knowledge, method, meaning and
reasoning, GitHub Actions). In one line: *encode and decode meaning with elliptic CGA micro programs, with reasoning
driven by conformal mappings* -- no source kept, meaning only, no counts, no machine learning, no outside model.

---

## 1. The system at a glance

```
                       text (a passage, an upload)                       a question
                                 |                                            |
                                 v                                            v
                 +-------------------------------+            +-------------------------------+
                 |  English program (grammar     |            |  question agent (OP_ASK):     |
                 |  agents): sentences, automata |            |  the reads the question asks  |
                 |  walked in a qecga memory     |            |  ("s v ?", "? v o", "s v o?") |
                 +---------------+---------------+            +---------------+---------------+
                                 | facts (s v@role o, denied?)                 |
                                 v                                             v
        +---------------------------------------+        +------------------------------------------+
        |  store agent: each fact kept once in  |        |  answer agent on adaptive S^n:           |
        |  the base (q/b), written whole        |        |  senses' cap tests, compositions,        |
        +-------------------+-------------------+        |  sense agents adapt, the answer chosen   |
                            |                            +---------------------+--------------------+
                            v                                                  |
        +---------------------------------------+                             v
        |  settle: points on S^15 by the        |                  the answer, its facts said back
        |  gradient seek (concept + sense       |
        |  agents), senses adapted (lift/split) |----> q/n (points), q/a (adaptation)
        +---------------------------------------+
```

Three repositories make the engine:

| Repository | What it holds |
|---|---|
| svr-net/compute | header-only primitives and **all the maths**, as optimised fused kernels (the owner's rule): lanes (`parallel.hpp`), token identity, the algebra -- Cl(4,1) (`qecga/mv.hpp`, `qecga/conformal.hpp`) and its fused kernels, a capsule's among them (`qecga/kernels.hpp`); S^n in its conformal model (`qecga/sphere.hpp`) and its fused kernels (`qecga/kernels_n.hpp`) |
| svr-net/store | the git store over libgit2 (`GitStore`: branches, blobs, commits, `map`), the same store in memory for a browser (`src/mem_store.cpp`), and the corpus tooling (`synaptic_tools`) |
| svr-net/synaptic | this repository: the knowledge on S^n, the qecga micro-program core, the English program, the agents, the engine command, and the GitHub Pages site -- programs, agents, data and the decisions taken on what compute's kernels return; it computes nothing itself (`tests/test_policy.cpp` fails on a maths function called in its production code) |

svr-net/knowledge holds the rules and the published golden store (`stores/golden`) the site answers from.

---

## 2. Two layers of geometry

Synaptic runs two geometric layers, both elliptic conformal geometric algebra:

1. **The knowledge, on adaptive S^n** (`include/qecga/nsphere.hpp`, on compute's `qecga/sphere.hpp` and `qecga/kernels_n.hpp`). Concepts are
   points of S^15 (a 16-dimensional direction, its conformal point a null vector of R^{16,1}); verbs are conformal
   maps. This is where meaning is kept and reasoned over.
2. **The qecga core, on S^2 in Cl(4,1)** (`capsule.hpp`, `store.hpp`, `agents.hpp`, `grammar.hpp`, `nested.hpp`, on
   compute's `qecga/mv.hpp`, `qecga/conformal.hpp`, `qecga/kernels.hpp`). A capsule is one 32-blade multivector; a
   fact is a rotor. This runs the English program's own memory (words, classes, rule automata), compute's nested
   estimate, and `qecga_cli`. It is the micro-program machine; it does not hold the knowledge.

Both share the agent runtime (section 8).

---

## 3. The knowledge: conformal mappings of adaptive S^n (`nsphere.hpp`)

### 3.1 Points and caps

- A concept `i` has a point `X_i`: a direction `x` of R^16 lifted to the null vector `(x, 1)` of R^{16,1}
  (`sp::point`), weight 1. Two points' inner product is `<X, Y> = cos(theta) - 1`, so their angle follows (`apart`).
- A cap of centre `c` and angular radius `rho` is the vector `S = (c, cos rho)`; `X` lies in it where `<X, S> >= 0`
  -- the cap test. Every concept's cap has radius `kRho = 0.005` (`cap(i)`).
- A concept's **frame point** is where its 64-bit key places it (`sp::placeOf(id, n)`), defined in any dimension. It
  is where the concept starts, never what it means: no meaning is read from where a point lies, only from what the
  operators carry into which caps (the owner's rule on meaning and reasoning).

### 3.2 Facts and senses

A fact "s v o" relates two concepts under a verb `v`. The verb carries its role (`discover@in`) and its polarity: a
denied verb (`kill!`) is an operator of its own (`verbKey(p, denied) = 2p + denied`).

The facts of one verb into one object form a **sense** `(v, o)`: its subjects `S(v,o)`. The sense's operator
(`versorFor`) is a conformal map built from those facts alone:

1. **the rotor** `R` turning the conformal blend of its subjects (`direction(sum of X_s)`) onto `o`'s direction;
2. **the dilation** about `o`, of log-factor `lambda = log(tan(far/2) / tan(rho/2))`, where `far` is how far the
   farthest turned subject lies from `o` -- just strong enough to carry every subject into `o`'s cap.

`V(v,o) = D(lambda) R`. One conformal map carries many points into one cap; how strongly it contracts is geometry,
never a count.

### 3.3 The fused cap test

A rotor then a dilation about `o` change a point's angle to `o` in a fixed way: the rotor gives `X` the angle `theta`
to `o` that `X` had to the blend `B`, and the dilation maps `tan(theta'/2) = k tan(theta/2)`. So the sense's whole cap
test reads from one inner product with its **basin** centre `B` (compute's `qecga/kernels_n.hpp`: `basinOf`, `fusedDepth`, `depthAt`):

```
c        = <X, B> + 1                       (cos theta)
tan^2    = (1 - c) / (1 + c) * k^2           (tan^2(theta'/2))
depth    = (1 - tan^2) / (1 + tan^2) - cos(rho)      >= 0: inside o's cap
```

This is the same verdict and depth as applying `V(v,o)` and testing the cap (`tests/test_nsphere.cpp` checks it).
Testing every concept against a sense (`eachCarried`) is one pass of compute's `depthsOf` over the points, in chunks of
2048 claimed by compare-exchange across every core (`overPoints`, on `Lanes`). The sense's map itself is compute's
`senseMap`, compiled once into its matrix.

### 3.4 The settle: placement by the owner's gradient seek (`Geometry::settle`)

The points are placed so that the senses carry exactly what the facts say:

- each sense with two or more subjects has a **sense agent** that computes its blend each round (`OP_BLEND`);
- each **concept agent** owns one family of the kind tree (section 5.3) and, for each point it owns, takes the pull
  `frame point + the blends of the senses it is a subject of`, and turns the point along the geodesic toward it by a
  part of the way (`OP_PLACE`). The part is learned per point: halved where the move reverses the last one, doubled
  back toward the whole way where it does not (compute's `seekStep`; the blends are its `blendOf`);
- every agent writes only its own points, from where the points lay when the round began, so the result is the same
  whatever the ownership or the number of cores;
- the rounds stop when no point moves farther than the narrowest cap (`kRho`). No loss, no fixed rate, no budget, no
  schedule -- the owner's exceptions of 2026-11-24 and 2026-11-30 (svr-net/knowledge `CLAUDE.md`).

On the golden store (141,229 concepts, 49,258 families) the placement converges in about 44 rounds, about 9 s.

A session places what the settle did not (concepts read since, or never moved) the same way, with the settled points
held fixed (`placeUnsettled`): a new concept is answered from where its facts put it at once.

### 3.5 Adaptive S^n: lift and split (`lift`, `splitDown`, `adaptAll`)

A sense's basin may hold a **stranger**: a concept no fact of the sense says, which its map would carry into the
object's cap. The sense agent adapts:

- **OP_LIFT** -- the sense is tested in S^(n-1), then each doubling of the dimension (S^31, S^63, ...), for as long as
  each doubling takes strangers away (the strangers there a strict subset of those below). A point lifted to `2n`
  dimensions is its settled direction and its key's frame direction in the added coordinates, in equal parts
  (`liftRow`): the settled structure kept, room added from the frame.
- **OP_SPLIT** -- where a basin still holds a stranger, the sense is parted in two about its two farthest subjects
  (the one farthest from the blend, then the one farthest from it), each subject to the nearer, and each part again,
  until no part's basin holds one.
- **OP_BASIN** -- the cap test of a candidate in the adapted sense: the deepest of its parts' basins.

Adapting only ever takes away what a sense carries; its own subjects stay carried. The settle adapts every sense of
several subjects (`adaptAll`) and keeps the result in `q/a`; a session adapts a sense changed since on its first use.
Lifted points (compute's `liftRow`) are made one at a time where a question reads them, and packed into panels only
when a sense adapts; a basin is parted by compute's `partTwo`.

**The settle's adaptation, as sense agents in rounds** (`adaptAll`). Every sense of several subjects is an agent with
its own state (its part, its candidate, its strangers, the parts still to test and those done). Each round, every
agent still adapting asks one cap test of its basin -- every stranger in it (lifting) or whether there is one
(splitting) -- and decides on the answer exactly as `lift` and `splitDown` do, in the same order; agents that are done
leave the round. On golden: 51,017 agents, 594 rounds, most done within ten.

**The batched stranger kernel** (compute's `qecga/kernels_n.hpp`, `strangersOf`; `tests/test_kernels_n.cpp` checks it
finds exactly what the plain test finds). A round's cap tests are a matrix product of the lifted points (N x d)
with the basins' centres (d x Q), then a threshold -- computed as a GEMM is:

- the lifted points of each dimension are **packed** once into panels of 8 points laid out dimension by dimension
  (`packPanels`, called by the geometry's `panelsOf`), built straight from the lifting (no row table), shared read-only
  by every lane;
- each lane takes 16 basins; the points are swept in **blocks** of about 128 KiB that stay in cache;
- the **micro-kernel** (`tile`) meets one panel with 4 basins at a time: 32 inner products in four 8-lane vectors (GCC
  and Clang vector types: AVX2 where the CPU has it, chosen when the program starts, else SSE; SIMD128 in WebAssembly),
  one load, 4 broadcasts, 4 multiplies and 4 adds per dimension;
- the **threshold** runs in the vector registers too (`reaches`): a tile none of whose 32 sums reaches its basin's
  threshold (rounded down to a float) is skipped whole; a pair that does is tested exactly (`depthAt`).

Each pair's inner product is summed over its dimensions in order, as `dotf` sums it, with no fused multiply-add, so
every float is the one the one-at-a-time test computes; the threshold is a strict superset of the exact cap test. The
adapted senses are byte-identical to `lift` then `splitDown` applied to each sense alone.

---

## 4. Answering (`live.hpp`, `Session`)

### 4.1 The answer agent's program

A question is answered by the answer agent running `OP_NAMES` then `OP_SPHERE`:

- **OP_NAMES** -- the question's words the store holds nothing of. A question naming a concept the store does not
  hold is not answered (nothing can be checked against that part of it), unless the missing word is a verb the store
  relates by or stands for a clause's answer.
- **OP_SPHERE** -- `answerOnSphere`: the question's reads answered on S^n.

### 4.2 Reads

The question agent (`OP_ASK`, section 6.4) gives the reads a question asks, each one term: a verb in a role, maybe
denied, and its known side.

| Read | Answered by |
|---|---|
| `s v ?` (what does s v) | each sense `(v, o)`: the objects `o` whose cap holds `s` carried |
| `? v o` (what v's o) | the sense `(v, o)`: every concept it carries into `o`'s cap (`eachCarried`) |
| `s v o?` (yes or no) | the adapted cap test of `s` in `(v, o)`: yes; in the denial's sense `(v!, o)`: no; else nothing |
| `? v@by o` (passive agent) | what `o` does, read actively |
| a clause fed on ("the animal that chased the mouse") | the concepts the clause's own sense carries, a fact of it stating each |
| `a ?? b` (how are a and b related) | a stated fact whose sense carries `a` into `b`'s cap, else through one concept `m` (two facts), said as the way |

The question's own concepts answer nothing. A read in a role the question did not say (`wider`) is asked only where
what it said answers nothing.

### 4.3 Composition

Where no one sense answers, two are composed -- a conformal map `V2 V1`, itself a conformal map:

- **forward** (`s v ?`): each sense `(v1, m)` of a verb `s` does that carries `s` into `m`'s cap (`V1 X_s`), then
  each sense `(v, o)` tested on that carried point (`carriesPoint`): `V2 V1 X_s` in `o`'s cap. "What does penicillin
  cause?" -> kill bacteria; bacteria cause infection.
- **back** (`? v o`): each concept `m` a sense of `o` carries into `o`'s cap (a fact "m v2 o"), then each `x` the
  sense `(v, m)` carries into `m`'s cap: `V2 V1 X_x` in `o`'s cap. "What kills infection?" -> penicillin.

The step the question does not name must be a **doing**: a verb in no role (a role's object is a circumstance, not
what the verb acts on), and not `be` or `kind` (what a thing is says nothing of what it does). Both facts of a chain
must be stated. A chain is said back as its two facts.

### 4.4 The sense agents adapt

Every sense that carried a candidate runs its agent's program `OP_LIFT, OP_SPLIT, OP_BASIN` (section 3.5); a
candidate the adapted sense no longer carries is let go.

### 4.5 The answer agent chooses (`OP_ANSWER_STEP`, steps 0-3)

| Step | What it does |
|---|---|
| 0 refine | the deepest candidate of the first read that reaches anything stands, unless one that more of the question's reads reach (its reads strictly holding the pick's) outranks it; where another sense of the question's concept carries another answer exactly as deep, nothing is said -- the geometry cannot tell them apart, and no key order decides |
| 1 own | said only where a fact of the asked relation states it (a chain: both its facts) |
| 2 one | with it, the others that same fact's subject and verb state, reached by the same reads ("eggs and sperm"): one concept's facts naming several, never what separate reads or concepts reach |
| 3 meets | everything the question names beyond the reads that answered it ("what part of the eye allows light to enter": light) must be reached from the answer by stated facts whose senses carry it, either way, three at most; so must the modifiers a concept is held without ("the Norman religion", held only as religion: norman). Nothing is said where a modifier, or a word a preposition opens, names nothing the store holds |

The answers are said deepest first, each by the fact that carried it (`source`). The trace (`QECGA_TRACE`) records each
`OP_BASIN` cap test.

### 4.6 Judging by meaning (`OP_JUDGE`, `meaningOf`, `sameMeaning`)

Golden answers are judged by meaning, never by spelling: an answer means the gold where they are one capsule, or the
store's `be`/`kind` sense carries the answer into the gold's cap (adapted), directly or through one of the answer's
own `be`/`kind` facts (`V2 V1`), or the answer's `kind` sense carries the gold into the answer's cap. Right: every
concept the answer says means one of the gold's, and every one of the gold's is meant. Wrong: one means none.
Silent: nothing said. Uncheckable: the gold names nothing the store holds.

---

## 5. The store (`live.hpp`, codec `qecga-1`)

### 5.1 Files on a branch

| Path | Holds |
|---|---|
| `c/codec` | `qecga-1` |
| `q/b` | the base, format qb7: the whole store in one file, grouped by meaning -- every concept in the order of its kind tree, and every verb |
| `q/n` | the settled points (qn2: the dimension; then each point that moved from its frame point -- its key and direction as float32) |
| `q/a` | each sense's adaptation (qa1: its verb, its object's key, the dimension it is tested in, its parts' subjects as keys) |
| `p/<key>` | how far an ingest has read a source (a byte offset), so it resumes there |

Nothing else is kept: no text, title, document, sentence, order of reading, source link or count.
`tests/test_knowledge.cpp` checks that no sentence or title of what was read lies in any blob.

Branches: an ingest writes `main`; one from the chat (`--local-branch`, a page's upload) writes `local`, seeded from
`main`; a session serves `local` where it holds a store, else `main`.

### 5.2 The base, qb7 (`baseOf`, `entriesOfBase`)

```
"qb7\n"
verbs:   count, then each: predicate number, how it is said, its role
tokens:  count, then each token of a phrase once
N:       the concepts, in depth-first order of the kind tree (siblings by key); each:
           flags (head differs, said differs, raw phrase, key kind)
           its key -- only where it is not made again: a concept's key is made from its phrase and head
             (keyFor: head folded into the domain field, phrase into the entity field); a sense's from its
             concept's (the concept's position, its number, a bump: (key ^ mix*(n+1)) + bump)
           its phrase as token numbers; its head and how it is said where they differ
           its parent: how many concepts back
           its kind facts as "up k levels, verb" (their objects are ancestors: no object kept)
           its classes and every other fact as references (a concept's number + 1, or 0 and an outside key),
             predicate, polarity
```

The way back (facts into a concept) and the word index are not kept; they are built again as the base is read.
Earlier formats -- qb1-qb6 (an S^2 point and radius, an agent per capsule), one file per capsule (`q/c`), hash-filed
shards (`q/s/<n>/<bucket>`, `q/s/<n>/v`), word files (`q/w`), a predicate table (`q/p`, `q/v`), and
`operators-3/-4/-5` (upgraded in place, `synaptic-engine upgrade`) -- are read (`holdingOf`) and folded into the base
at the next write, their files removed in the same commit.

### 5.3 The kind tree and its families (`kindTree`, `familiesOf`)

The kind tree orders the base and gives the concept agents: each concept's parent is the kind it is most specifically
of -- among its `be` and `kind` facts, one that is itself of another of its kinds -- never a descendant of it, ties
by key; a cycle closed by later choices is cut. A concept's **family** is its tree's root: the concept agent that owns
it in a settle. Grouping and ownership are by incidence (what the facts say), never by a name, a hash or an order.

### 5.4 Reading and writing (`holdingOf`, `Kept`)

- The engine reads every store file **memory-mapped** (svr-net/store `GitStore::map`): natively an uncompressed image
  of the blob beside the repository (`mapped/<path>.<blob id>`), made once and `mmap`ed read-only; in a browser, the
  bytes the page holds. A mapping outlives a commit that replaces the file.
- `Kept` holds the branch as an ingest, a verdict and a session work on it: every capsule (`Entry`: key, label,
  phrase, head, classes, facts out, subjects in), the word index from the phrases, the verbs. A concept is made from a
  phrase (`make`: its key from phrase and head, the next free entity where two phrases fold alike); a fact is added
  once (`add`), and "s be o" makes `o` a class of `s`.
- A write (`puts`) is the base, written whole, where anything changed; nothing is filed beside it.

### 5.5 Senses of a concept (`partSenses`)

Before a settle, a concept is grouped by meaning, not by its name: its neighbours (what its facts relate it to, either
way, its kinds aside) are grouped where a fact relates two of them without passing through it; each group of more than
one becomes a sense -- a capsule of its own (the same phrase, its own key) holding those facts. A phrase may so name
several capsules; a question asks all of them (`named`).

---

## 6. English, read and asked (`include/synaptic`, `include/qecga/grammar.hpp`)

### 6.1 The English program

English is read by a program written in the synaptic language (`english_syn.hpp`; the language is `syntax.hpp`,
`code.hpp`, described in `LANGUAGE.md`). It has two parts:

- **facts** that teach the closed word classes and the verbs: "is be copula", "kills be verb", "kills form kill",
  "kills tense present"; endings ("ed mark verb", "ies stem y", "s be plural"); function words, prepositions, adverbs,
  determiners, irregular forms;
- **rules**, as in ANTLR, with actions that quote facts: `np` (a noun phrase: determiners, modifiers, head), `pp`,
  `vp` (copulas, qualities, passives, purposes, relative clauses, lists, denials), `clause`, `sentence`, `tallied` /
  `listed` (a list after a colon), the question rules (`qcore`, `question`), the say rules (a fact said back in
  English), and `related` ("how is a related to b").

No C++ rule reads English; a word's class and form are what the program teaches.

### 6.2 The program's memory (`grammar.hpp`, the qecga core)

- Each name of the program (a word, a class, a base form) is a capsule; each fact of the program is the rotor
  carrying its subject's point onto its object's.
- A word is of a class where its point, carried by the rotors of its `be` facts, lies in the class's cap (deduction:
  the conformal test `P . S >= 0`). A word the program teaches nothing of is read by its ending's facts.
- Each rule compiles (`code.hpp`) into an automaton, held as a memory of its own: each state a capsule, each step
  "p L q" a rotor under label L, each accepting state carried by `be` into the cap of `accept`, each state carried by
  `phrase` into the cap of the phrase it reads. A state is made the first time a sentence reaches it.
- A sentence is read by carrying the states it is in by each word's labels. Of the readings that end in the cap of
  `accept`, the deepest stand (each word read by a class or its own word 1, by any word 0); then those keeping to their
  phrases longest; then those whose states' points lie nearest in turn. The rules' actions run (`code.hpp`'s
  evaluator) and quote the facts the text says.

### 6.3 A text (`english.hpp`, `factsOf`)

The grammar agents run `OP_SENTENCES` (a text into its sentences: marks kept as words, a comma `_c`, an aside in
brackets let go), `OP_READ` (each sentence walked through the `sentence` rule), `OP_REFER` (a pronoun stands for what
the text was last about, held while the text is read and nowhere after). The facts a sentence gives:

| Shape | Fact |
|---|---|
| a verb's subject and object | `fleming discover penicillin` |
| a preposition the verb opens | `penicillin discover@in 1928` |
| a copula's identity | `dna be carrier` |
| a single plain word after a copula (an auxiliary or degree word before it, or a list of such words), never a plural | `dna be@quality elusive` |
| a denial | `antibiotic kill! virus` |
| a noun phrase | a concept turned by its modifiers: `plant+green` (and, kept by the store agent, `plant+green kind plant`) |
| a name given in the passive | `cavity be lumen` |
| a relative or subordinate clause | its own facts, of the concept it is said of |

Nothing else of a text is kept: not its words, not its order, not its title.

### 6.4 A question (`asksOf`, the question agent `OP_ASK`)

The question is read as a sentence with its gap (`qgap`) where the wh-word stands (`gapReadsOf`), and by the question
rules where the sentence reading finds nothing or the question nests a clause. Each fact with the gap as subject or
object is a read (`Ask`): known side, verb, role, direction, polar or not. Reads in the roles the question did not say
are added as wider reads. "What is X?" reads forward only; "what type/kind/part of X" asks no "be of X" (the answer is
a kind or part of X, left to the meets step). The last questions' reads are kept in memory while they are asked,
never written anywhere.

---

## 7. Ingest and settle (`live.hpp`, `Ingest`, `settle`)

```
records ("title<TAB>text", the title never read)
  -> batches of up to 2000 texts or 8 MiB
  -> grammar agents (one a core) read each text: OP_SENTENCES, OP_READ, OP_REFER
  -> the store agent keeps each text's facts in the texts' order (OP_KEEP): each fact once
  -> OP_WRITE: the base written whole -- first batch at once, then every 64 MiB of text, and at the end; marks p/<key>
  -> the ingest's commits squashed into one
settle (synaptic-engine settle):
  OP_LOAD   the store agent reads the branch (holdingOf), every capsule in key order
  OP_PART   the settle agent parts each concept's senses (partSenses)
  OP_SPHERE the points placed on S^15 (concept agents = the kind tree's families, sense agents), every sense adapted
  OP_WRITE  q/b, q/n, q/a in one commit; an earlier store's parts removed
```

The same records in any order give the same store, byte for byte. A verdict on an answer (`witness`, `OP_VERDICT`):
accepted keeps its fact (and drops its denial); rejected drops the fact and keeps its denial, so the answer is no
longer given. Nothing is tallied.

---

## 8. The agents and the runtime (`include/qecga/agents.hpp`)

### 8.1 Agents

An agent is an identity (kind and index in one 32-bit id), the state it alone owns, a mailbox, and its kind's
programs. Agents talk only by messages that carry elliptic CGA objects.

| Kind | Ops |
|---|---|
| grammar agents (one a core) | `OP_SENTENCES`, `OP_READ`, `OP_REFER` |
| question agent | `OP_ASK` |
| store agent | `OP_LOAD`, `OP_KEEP`, `OP_WRITE`, `OP_VERDICT`, `OP_UPGRADE` |
| settle agent | `OP_PART`, `OP_SPHERE` |
| family agents | `OP_PLACE` in a settle: one family of the kind tree each (`Kind::Family`) |
| concept agents | in a qecga Store (the grammar's memory, the nested estimate, `qecga_cli`): deduce, abduce, interfere |
| sense agents | `OP_BLEND`, `OP_LIFT`, `OP_SPLIT`, `OP_BASIN` |
| answer agent | `OP_NAMES`, `OP_SPHERE`, `OP_ANSWER_STEP`, `OP_JUDGE` |

The qecga core's micro-program ops run over a Store of capsules: `OP_REFLECT`, `OP_INVERT`, `OP_EXP_DILATE`,
`OP_BIVECTOR_EXP`, `OP_CAP_FOCUS` (deduction), `OP_ABDUCE_STEP` (abduction), `OP_INTERFERE_LOCAL`, `OP_CONSTRAIN`,
`OP_INDUCE_CAP`, `OP_EMIT_AGENT_MSG`, `OP_CAP_BLEND`, `OP_ROUND` (`qecga_cli` scripts them; `nested.hpp` runs compute's
estimate with them).

### 8.2 Two runtimes, one design

- **`Agents`** runs the engine's agents (grammar, question, store, settle, family, sense, answer). Its messages are
  **notes**: epoch, receiver, sequence, program counter and the one thing a note is about -- a text, a concept, a sense
  (24 bytes). It holds nothing while it delivers, so an agent may ask other agents of the same system within its turn
  (the answer agent asks the sense agents). A session keeps one system (`answering_`: store, answer and sense agents),
  registered once; an ingest, a settle and a verdict each run one.
- **`Runtime`** runs the qecga core's micro-programs over a Store of Cl(4,1) capsules; its messages carry a branch
  (the carried point and its amplitude) and its agents may induce, emit answers and trace.
- In both, deterministic epochs: each epoch's queue sorted by (receiver, sequence); each agent takes its own run of the sorted
  queue; its handler runs its messages' ops and emits the next epoch's messages; outputs are gathered in receiver
  order. Serial or parallel, the same answers.
- What the agents read and do not own (the store as loaded, the grammar's lexicon) they read as it stood when the
  epoch began; what each writes is its own.
- **Lanes** (`Lanes::here()`): a process-wide pool, one lane a core (one under WebAssembly). A loop's items are claimed
  by compare-exchange; idle workers spin, then wait on an atomic generation; the caller works too and spin-waits on the
  count of lanes still working; a loop asked for while one runs, or from inside one, runs on its caller. No lock.
  Compute's parallel kernels (`par`, `overPoints`) and the agents' epochs both run on it.

---

## 9. The engine command and the session protocol

`synaptic-engine` (`tools/engine.cpp`), each command with `--local <repo>`:

| Command | Does |
|---|---|
| `ingest [--local-branch] [--mark KEY] [FILE]` | records into `main` (or `local`); a line `\x1e<position>` is a mark, committed at `p/<KEY>` |
| `settle` | section 7 |
| `session` | `{"ready":true}`, then one request a line, one JSON line each: `answer<TAB>k<TAB>question`, `converse<TAB>k<TAB>question<TAB>earlier turns...` (a pronoun read from the conversation), `close` |
| `serve [QUERY...]` | answers from arguments or stdin |
| `witness +/- HEXID QUESTION` | a verdict kept |
| `judge` | `question<TAB>gold<TAB>answer` lines judged by meaning |
| `stat`, `size`, `facts`, `capsule`, `compact`, `upgrade`, `words` | the branches; the store's size; its facts; in the language's words; history dropped; an earlier format upgraded; the function words |

An answer (`synstore/wire.hpp`): `found`, `confident`, `stage` (2 a cap test, 1 a chain), `missing`, `answer`,
`terms`, `source` (the facts said back), `support` (each answer's key and depth).

---

## 10. The site: the engine in the visitor's browser (`site/`, `docs/`)

GitHub Pages serves `docs/` at svr-net.github.io/synaptic/ (the doc pages at the root, the QA chat at `chat/`), with no
server:

- `site/build-engine.sh` builds `synaptic.wasm` (zig 0.14, WASI): the engine, the chat's C++ side (`site/chat.cpp`,
  `site/glue.hpp`), svr-net/store's in-memory store (`src/mem_store.cpp`). One entry point,
  `syn_api("METHOD PATH\nBODY")`, answers the chat's routes: `/api/store/state`, `/info`, `/files`, `/suggested`,
  `/ask`, `/witness`, `/api/docs` (an upload).
- `site/web/`: `worker.mjs` fetches the engine and the store's files, seeds them (`syn_seed`) and opens the store
  (`syn_open`) in a Web Worker; `static-api.mjs` hands the page's requests to it; `wasi.mjs` is the few system calls.
- An upload is read into the page's copy (`local`), placed by its facts when the session opens again; an answer
  marked right or wrong changes only that copy. Nothing leaves the page.
- `site/build.sh STORE_DIR` assembles `docs/` with a copy of the store's files (svr-net/knowledge `stores/golden`);
  `site/pages/synaptic/build.mjs` generates the doc pages; `site/test.mjs` checks the site in Chromium, and with
  `PAGES_NATIVE` that every golden question is answered in the page exactly as natively.

---

## 11. Rules, checked against the code (2026-12-02)

| Rule (svr-net/knowledge `CLAUDE.md`) | Status | Where |
|---|---|---|
| No source kept | met | `baseOf`; `q/n`, `q/a`; `tests/test_knowledge.cpp` |
| Meaning only, grouped by meaning | met | `kindTree`, `baseOf`, `familiesOf` |
| No links back to sources, no counts | met | no source field; set inclusion and depths only |
| Elliptic CGA only | met | `nsphere.hpp` (`sense`, `fusedDepth`, on compute's `senseMap`, `fusedDepth`), `grammar.hpp` |
| No LLM or ML | met | `tests/test_policy.cpp` guards the sources and binaries |
| Learning is geometric | met | `Geometry::settle`, `placeUnsettled`, `lift`, `splitDown` |
| Meaning and reasoning | met | `answerOnSphere`: senses and compositions into caps; points are frames |
| No GitHub Actions | met | none; Pages' own build is the owner's exception; tests run by hand |
| All maths in svr-net/compute, as fused kernels | met | compute `qecga/kernels_n.hpp`, `qecga/kernels.hpp`; no maths function called in synaptic's production code (`tests/test_policy.cpp`, check 5). Not counted as maths: integer key encoding and varints in the store's codec (`live.hpp`, `kSenseMix`), depth comparisons, and the tests' reference values |

---

## 12. Measured (2026-12-02)

| | |
|---|---|
| Tests | ctest 9 suites (say, qecga 279 checks, nested, nsphere, qecga-cli, policy, knowledge, cli 31, policy-engine) |
| Golden (881 comparable questions) | 44 right, 49 wrong, 788 silent (47% of answers right) |
| Golden store | 141,229 concepts, 49,258 kind-tree families; 15 MB (`q/b` 5.3, `q/n` 7.4, `q/a` 3.0) |
| Ingest + settle (golden, 4 cores) | 53–64 s (settle 22 s: placement about 9 s, adaptation about 10 s) |
| Session load (native) | about 2.4 s, peak 317 MB; 2,009 questions in about 20 s, peak 573 MB; browser boot 2-4 s |
| An upload (one line, golden store, native) | about 3 s |
| Site | 2,009 of 2,009 golden questions answered in the page as natively |

## 13. Known limits

- Answer quality is low: most questions are silent, and most wrong answers come from English misread into facts.
- A settle is what moves old concepts: new facts move only new concepts until the next settle; a store never settled is
  placed whole when a session opens it.
- Every change rewrites the whole base: the cost of a write grows with the store.
- The kind-tree families are as good as the kind facts read: most of golden's families are single concepts.
