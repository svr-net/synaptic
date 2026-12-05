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
| svr-net/store | the git store over libgit2 (`GitStore`: branches, blobs, commits, `map`, a store published as a directory of a remote), the same store in memory for a browser (`src/mem_store.cpp`, its remote GitHub's REST API), and the corpus tooling (`synaptic_tools`) |
| svr-net/synaptic | this repository: the knowledge on S^n, the qecga micro-program core, the English program, the agents, the engine command, and the GitHub Pages site -- programs, agents, data and the decisions taken on what compute's kernels return; it computes nothing itself (`tests/test_policy.cpp` fails on a maths function called anywhere in it) |

svr-net/knowledge holds the rules and the published golden store (`stores/golden`) the site answers from.

---

## 2. Two layers of geometry

Synaptic runs two geometric layers, both elliptic conformal geometric algebra:

1. **The knowledge, on adaptive S^n** (`include/qecga/nsphere.hpp`, on compute's `qecga/sphere.hpp` and `qecga/kernels_n.hpp`). Concepts are
   points of S^15 (a 16-dimensional direction, its conformal point a null vector of R^{16,1}); verbs are conformal
   maps. This is where meaning is kept and reasoned over.
2. **The qecga core, on S^2 in Cl(4,1)** (store's `synstore/qecga/capsule.hpp`, `synstore/qecga/capsules.hpp`; here
   `store.hpp` (the reasoning over them), `agents.hpp`, `grammar.hpp`; on compute's `qecga/mv.hpp`,
   `qecga/conformal.hpp`, `qecga/kernels.hpp`). A capsule is one 32-blade multivector; a
   fact is a rotor. This runs the English program's own memory (words, classes, rule automata) and `qecga_cli`. It is the micro-program machine; it does not hold the knowledge.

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

## 4. Answering (`live.hpp`, `Session`; agents in `agents.hpp`)

### 4.1 The orchestrator and the answer's program

A question is run by one system of agents (`Agents`, section 8) that talk only by notes; the session holds nothing of
the question beyond the orchestrator's slot for it. The **orchestrator** (`Kind::Orchestrator`) runs the answer's
program, each op handed to the agent whose purpose it is and the question going on at the next op when it is done:

| Op | Agent | What it does |
|---|---|---|
| `OP_ASK` | question agent | the reads the question asks (`english.hpp`: `asksOf`, `relationOf`, `testAsked`) |
| `OP_NAMES` | store agent | the concepts it names, by the word index: each read's known side (a clause fed on, innermost first), what a test tests, the question's phrases; a question naming a word the store holds nothing of is not answered, unless the word is a verb the store relates by or the question feeds on a clause |
| `OP_CLOSE` | answer agent | the gap closed by stated facts, in rounds of `OP_REACH` requests to the concept agents (4.2) |
| `OP_MEET` | answer agent | several closing the gap: those every phrase reaches by a stated fact kept, each said (4.3); a relation no fact states, the walk between its two |
| `OP_SAY` | grammar agent | the answer said as a sentence from the capsules' facts and the concepts' names (`english.hpp`, `GrammarAgent`) |

The judge's program is `OP_NAMES`, `OP_JUDGE`; the probe's (a diagnostic) `OP_ASK`, `OP_NAMES`, `OP_CLOSE`, `OP_MEET`.

### 4.2 What a concept's facts reach (`OP_REACH`, compute `walk_n.hpp` `reach`)

The concept agents -- one a family of the kind tree (`familiesOf`) -- answer the answer agent's requests: what one
concept's stated facts reach. A fact is its own operator, as the capsules keep it (the owner, 2026-12-04: the capsule
holds every qecga thing its agents use): its predicate's operator -- the phase turn of its polarity (a denial: by pi),
the reflection in its verb's sphere, then the reflection in its role's (two reflections: a rotor; no role, the plain
role's), their poles kept in the base (compute `kernels_n.hpp:291` `predicateTurn`) -- then its own rotor, in the plane of
the subject's operated point and the object's, onto the object. The question asks by operators too: its verb in its
role, in no role, in any role (the fact's own), as asked or turned (`live.hpp:827` `ofVerb`). A fact is taken where an
asked operator, applied to the subject, then the fact's rotor, is carried onto the object (incidence) -- which asked
operators did it is the reply (`Reached::asked`). No verb's name, tag or filter decides what is taken. Compute's fused
kernel does the operators, the rotor and the incidence test in one pass over the concept's row (`walk_n.hpp:546`
`reach`, `turnedOnto`; `tests/test_walk_n.cpp` checks that exactly the facts of the asked predicate and polarity are
carried, forward and back, in its role or in any).

| Read | Closed by |
|---|---|
| `s v ?` | the facts of v forward from s, at their objects |
| `? v o` | the facts of v back from o, at their subjects |
| `? v@by o` (passive agent) | both: what o does, read actively too |
| a clause fed on ("the bacteria that cause infection") | its own read first, innermost first; its gap closed is the outer read's known side |
| "where" / "when" | v in the role the gap may stand in (`discover@in`); in any role only where that closes nothing |
| `s v o?` (yes or no) | the facts of v joining s and o, yes or no by their polarity; where none is stated, through a kind fact ("x is a y", be in no role, affirmed) of either: what is stated of the kind ("inherited") |
| `a ?? b` (how are a and b related) | the facts joining them; else the concept agents' walk between the two (`walk_n.hpp` `run`, `kIncidence`), said as the way it found |

The question's own concepts close nothing. A gap is closed only by what is stated: composition is used only where both
ends are named (a test, a relation, a meeting), since a composed way ends wherever its facts lead, which nothing the
question names decides.

### 4.3 Several closing a gap (`OP_MEET`, `kept`)

Each concept a phrase of the question names is asked what its facts reach, forward and back, every fact (`OP_REACH`).
Kept: the candidate every phrase reaches by one stated fact -- a fact joining one of the phrase's concepts to it; a
candidate a phrase names is not reached by it. Of several facts a phrase reaches it by, the first in its concepts' and
the facts' order. None kept: nothing is said. One kept: it is said with the facts that reach it. Several kept alike
(nothing in the question tells them apart): each is said, by the first fact that closes the gap to it, the verb after
them agreeing with many where they stand as the subject ("Penicillin, Ampicillin and Streptomycin kill bacteria") --
the owner, 2026-12-04, choosing them said over silence, the judge unchanged (a list is right only where every concept
it names means the gold's).

### 4.4 The answer said (`OP_SAY`)

The grammar agent says the answer from the capsules alone -- the facts that answer and the concepts by their names --
in the question's own form: a query's filler as a sentence ("Penicillin kills bacteria"), a test as yes or no with
every deciding fact, a relation as its way. What is said, in which order and form, is the English program's alone
(the owner, 2026-12-04): a fact by its `sayFact` rule (the verb agreeing with its subject's last word, one or many, by
the grammar's singular; "be" by `copula-one` / `copula-many`; a preposition role said, another let go); a query's
answer by the forms `filled` names, in turn, over the question's statement (`stated`, `folded`, `spanned`, `roled`,
`placedTail`, `placedEnd`, `placedAt`), given only the answer's words, whether several answer and the closing fact's
role; a test by `sayYes` / `sayNo`. The say walk's types (`grammar.hpp`, `spoken`) are the grammar memory's: a class,
a relation of the program, a verb's present, a noun's number, the same name as another part, the complement of a
type ("un-"), a word heard and not said ("unsaid").
The facts said back stand beside it (`source`); the trace (`QECGA_TRACE`) records each op and each fact's incidence.
How it was reached is reported: `stated`, `met`, `polar`, `inherited`, `related`.

### 4.5 Judging by meaning (`OP_JUDGE`, `sameMeaning`)

Golden answers are judged by meaning, never by spelling, from the concept agents' replies for the `be`/`kind` facts
(in no role, affirmed) of the concepts the answer and the gold name: an answer means the gold where they are one
capsule; a fact "a be b" or "a kind b"; such a fact from a to m and another from m to b; or "b kind a". Right: for one
of the gold's readings, every concept the answer says means one of the reading's and every one of the reading's is
meant. Wrong: one means none. Silent: nothing said. Uncheckable: the gold names nothing the store holds. The
concepts a text names are read through the reader's own edge (its sentences' words, as the store's phrases were read),
each the longest phrase the store holds a capsule of; a concept any of the question's phrases names (the longest or
not, each word as the store writes it and in its base form) is the question's, neither the answer's nor the gold's --
concept identity, not spelling. A yes / no gold is right where the program's `verdictOf` reads the answer as it.

---

## 5. The store (svr-net/store `include/synstore/capsules.hpp`, codec `qecga-1`)

The capsules -- what a capsule is, how a branch keeps every one, the kind tree and its families -- live in svr-net/store
(`synstore::capsules`); the agents that read and write them are synaptic's (`live.hpp`); every number is compute's.

### 5.1 Files on a branch

| Path | Holds |
|---|---|
| `c/codec` | `qecga-1` |
| `q/b` | the base, format qb8: the whole store in one file, grouped by meaning -- every concept in the order of its kind tree, and every verb with its operator (the poles of its verb's and its role's spheres) |
| `q/n` | the settled points (qn2: the dimension; then each point that moved from its frame point -- its key and direction as float32) |
| `q/a` | each sense's adaptation (qa1: its verb, its object's key, the dimension it is tested in, its parts' subjects as keys) |
| `p/<key>` | how far an ingest has read a source (a byte offset), so it resumes there |

Nothing else is kept: no text, title, document, sentence, order of reading, source link or count.
`tests/test_knowledge.cpp` checks that no sentence or title of what was read lies in any blob.

Branches: an ingest writes `main`; one from the chat (`--local-branch`, a page's upload) writes `local`, seeded from
`main`; a session serves `local` where it holds a store, else `main`.

### 5.2 The base, qb8 (`baseOf`, `entriesOfBase`)

```
"qb8\n"
verbs:   count, then each: predicate number, how it is said, its role
poles:   the dimension; each verb's pole (its word, its coordinates, float32), then each role's -- the operators the
           concept agents apply (made from each word's key, as a concept's frame point is, and kept)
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
Earlier formats -- qb7 (its verbs given their poles from their keys; `synaptic-engine upgrade` writes it as qb8), qb1-qb6 (an S^2 point and radius, an agent per capsule), one file per capsule (`q/c`), hash-filed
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

### 6.1 The English program (the grammar agent's reader and writer)

English is read by a program written in the synaptic language (`english_oxford.hpp`; the language is `syntax.hpp`,
`code.hpp`, described in `LANGUAGE.md`). It follows the structure of the Oxford grammars (Greenbaum, *The Oxford
English Grammar*, 1996, and the *Oxford Reference Grammar*, 2000; Aarts, *Oxford Modern English Grammar*, 2011) --
no text of those books -- in eight parts: I word classes (the lexicon), II phrases (the noun phrase as determiners,
premodifiers, head and postmodifiers; coordination; the prepositional phrase), III clauses (the elements subject,
verb, object, complement, adverbial and the seven patterns SV, SVA, SVC, SVO, SVOA, SVOC, SVOO), IV sentences, V
writing (subject-verb concord), VI spelling, VII interrogatives, VIII answers in the question's words. It is the
grammar agent's reader (a passage into facts for the store agent; a question into the reads the concept and answer
agents reason from) and its writer (an answer said back). As the Oxford grammars have it:

- an of-phrase is the noun's postmodifier: the concept is the head turned by its premodifiers and by the noun the
  of-phrase names ("the capital of France": `capital+france`; "the symptoms of flat feet": `symptom+feet+flat`), the
  same in a passage and in a question. What this costs: a question that leaves the of-phrase out no longer meets the
  passage that says it ("Jupiter is the largest planet of the solar system": `planet+system+solar+largest`; "What is
  the largest planet?" asks `planet+largest`, and a gap is closed only by stated facts, never through a kind); a name
  with "of" in it is one name ("the University of Chicago");
- a partitive before "of" quantifies, and the head is what "of" opens ("a type of energy": `energy`; "the majority
  of species", "a number of species": `species`); a partitive with no "of" after it is a head ("blood type");
- SVOO ("Mary gave Tom a book": `mary give book`, `mary give@to tom`; "Mary gave her brother a book") is read for the
  verbs the program teaches as ditransitive, SVOC for the complex-transitive ones. Not yet: where a compound noun
  phrase reads the same words, the compound is chosen ("gave the students homework": `homework+students`; "elected
  Lincoln president": `president+lincoln`), and a pronoun first object is dropped with the pronouns no antecedent
  resolves;
- an interrogative determiner opens the noun phrase it asks of ("what type of energy do moving objects have",
  "penicillin is an example of what type of drug");
- a noun whose final "s" is its own is its own singular ("species singular species"), an open word like any other.

It has two parts:

- **facts** that teach the closed word classes and the verbs: "is be copula", "kills be verb", "kills form kill",
  "kills tense present"; endings ("ed mark verb", "ies stem y", "s be plural") and the lengths an ending needs
  ("_ending word-longer-than 3", "_ending stem-at-least 2", "_mark stem-at-least 3"); function words, prepositions,
  adverbs, determiners, irregular forms. A word the program teaches anything (a fact of it in the memory) is one of its
  own words, never a concept of what is read (`Grammar::taught`);
- **rules**, as in ANTLR, with actions that quote facts: `np` (a noun phrase: determiners, modifiers, head), `pp`,
  `vp` (copulas, qualities, passives, purposes, relative clauses, lists, denials), `clause`, `sentence`, `tallied` /
  `listed` (a list after a colon, the stages `colonRead` names), the question rules (`qcore`, `question`) and forms
  (`named`, `asked`, the stages `questionRead` names; `tested`), the say rules and forms (`sayFact`, `sayAsked`,
  `sayYes` / `sayNo`, the stages `filled` names: an answer said back in English; `written` / `writtenAsked`: a sentence
  as it is written), `verdictOf` (the yes / no / maybe an answer says), `proper` (a proper name), and `related` ("how
  is a related to b").

No C++ rule reads English; a word's class and form are what the program teaches.

### 6.2 The program's memory (`grammar.hpp`, the qecga core)

- Each name of the program (a word, a class, a base form) is a capsule; each fact of the program is the rotor
  carrying its subject's point onto its object's.
- A word is of a class where its point, carried by the rotors of its `be` facts, lies in the class's cap (deduction:
  the conformal test `P . S >= 0`). A word the program teaches nothing of is read by its ending's facts: of the endings
  it ends in, the one that ends in each of the others. A label reads a word through a turn where it is a class: some
  word's `be` fact carries into its cap.
- Each rule compiles (`code.hpp`) into an automaton, held as a memory of its own: each state a capsule, each step
  "p L q" a rotor under label L, each accepting state carried by `be` into the cap of `accept`, each state carried by
  `phrase` into the cap of the phrase it reads. A state is made the first time a sentence reaches it.
- A sentence is read by carrying the states it is in by each word's labels. Of the readings that end in the cap of
  `accept`, the deepest stand (each word read by a class or its own word 1, by any word 0); then those keeping to their
  phrases longest; then those whose states' points lie nearest in turn. Each rule alternative's action is compiled
  into a memory of facts of its own (`acts.hpp`: each node a capsule, its kind the cap its `be` fact carries it into)
  and run by walking that memory; it quotes the facts the text says. No interpreter of the code layer is left.

### 6.3 A text (`english.hpp`, `factsOf`)

The grammar agents run `OP_SENTENCES` (a text into its sentences: at the edge, words and marks, each mark a word of its
own -- a comma `_c`, brackets `_o` / `_x`, a blank `_b`, a word cut at a hyphen `_h`; a bracketed part within one word
is of its spelling. What each mark says is the program's: the stages its `spelling` form names -- `spelled` lets an
aside in brackets go, a cut word go, a blank said as "what", commas one between two words said; `headed` lets a
section's number and heading go -- each a form read and said again by the grammar memory), `OP_READ` (each sentence walked through the `sentence` rule), `OP_REFER` (a pronoun stands for what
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
| store agent | `OP_LOAD`, `OP_NAMES`, `OP_KEEP`, `OP_WRITE`, `OP_VERDICT`, `OP_UPGRADE` |
| settle agent | `OP_PART`, `OP_SPHERE` |
| family agents | `OP_PLACE` in a settle: one family of the kind tree each (`Kind::Family`) |
| orchestrator | runs a question's program, each op to its agent (`OP_ASK`, `OP_NAMES`, `OP_CLOSE`, `OP_MEET`, `OP_JUDGE`, `OP_SAY`) |
| concept agents | `OP_REACH`: what a concept's facts reach (one a kind-tree family); in a qecga Store (the grammar's memory, `qecga_cli`): deduce, abduce, interfere |
| sense agents | `OP_BLEND`, `OP_LIFT`, `OP_SPLIT`, `OP_BASIN` (the settle's) |
| answer agent | `OP_CLOSE`, `OP_MEET`, `OP_JUDGE` (one a question in hand) |
| grammar agent | `OP_SAY`: the answer said as a sentence |

The qecga core's micro-program ops run over a Store of capsules: `OP_REFLECT`, `OP_INVERT`, `OP_EXP_DILATE`,
`OP_BIVECTOR_EXP`, `OP_CAP_FOCUS` (deduction), `OP_ABDUCE_STEP` (abduction), `OP_INTERFERE_LOCAL`, `OP_CONSTRAIN`,
`OP_INDUCE_CAP`, `OP_EMIT_AGENT_MSG` (`qecga_cli` scripts them).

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
  `site/glue.hpp`), svr-net/store's store for a browser (`src/mem_store.cpp`: its files in memory, its remote GitHub's
  REST API). One entry point, `syn_api("METHOD PATH\nBODY")`, answers the chat's routes: `/api/store/state`, `/info`,
  `/files`, `/suggested`, `/ask`, `/witness`, `/api/docs` (an upload as text), `/api/knowledge/connect` and
  `/api/knowledge/publish`. A second, `syn_ingest(bytes, n, end)`, takes a document's chunks raw.
- `site/web/`: `worker.mjs` fetches the engine and the store's files, seeds them (`syn_seed`) and opens the store
  (`syn_open`) in a Web Worker, passes requests and chunks through, and is the store's host (the import
  `synstore.http`: one GitHub REST call at a time, synchronous in the worker, with the visitor's token, which the
  engine never holds); `static-api.mjs` hands the page's requests to it (`window.synapticEngine` for chunks and the
  token); `wasi.mjs` is the few system calls.
- An upload is streamed: the page takes a file from the device 1 MiB at a time, never whole, and passes each chunk raw
  to `syn_ingest`; the engine cuts it at its last paragraph's end, reads that into facts as it arrives
  (`engine.cpp`, `ingestChunk`, `readPart`; `Store::readNow`), carries the rest to the next chunk, and writes the store
  and reopens the chat after the last. It is read into the page's copy (`local`), placed by its facts when the session
  opens again; an answer marked right or wrong changes only that copy. Of one file it reads at most 16 MB (8 MB where
  the device reports 4 GB of memory or less): what it reads stays in the page's memory (15 MB measured: 907 MiB of
  wasm memory, 97 s in node). Of a larger file it reads the first part and says so; a whole large file is read by
  `synaptic-engine ingest`.
- **Kept in svr-net/knowledge** (the visitor's own GitHub token, typed in under "Keep in svr-net/knowledge", held in
  that browser): `/api/knowledge/connect` makes the page's copy from svr-net/knowledge's `stores/uploads` where it
  holds a store (`GitStore::fetchRemote`, `branchFromDir`), else keeps the site's store; after each file
  `/api/knowledge/publish` commits the copy there (`GitStore::publishDir`: the store's files, no `p/`, the directory's
  README kept, only what changed sent, fast-forward only, never to a branch holding GitHub workflows). The store does
  it, as natively over libgit2 (`src/git_store.cpp`); in a browser through GitHub's REST API, since github.com's git
  endpoints answer no request from a page. The page holds no token of its own.
- `site/build.sh STORE_DIR` assembles `docs/` with a copy of the store's files (svr-net/knowledge `stores/golden`);
  `site/pages/synaptic/build.mjs` generates the doc pages; `site/test.mjs` checks the site in Chromium, and with
  `PAGES_GOLDEN` that every golden answer is judged by meaning in the page, never worse than `site/golden-meaning.json`.

---

## 11. Rules, checked against the code (2026-12-03; answering's rows 2026-12-04)

| Rule (svr-net/knowledge `CLAUDE.md`) | Status | Where |
|---|---|---|
| No source kept | met | store `include/synstore/capsules.hpp:122` (`Entry`: key, phrase, head, label, classes, facts -- no text), `:392` `baseOf`; `tests/test_knowledge.cpp` (no sentence or title in any blob) |
| Meaning only, grouped by meaning | met | store `capsules.hpp:329` `kindTree`, `:392` `baseOf` (the base in kind-tree order), `:370` `familiesOf`; `live.hpp:332` (a concept agent a family). A concept's key is a fold of its phrase (`keyFor`): its identity, never its group |
| No links back to sources, no counts | met | `capsules.hpp:122`: no source field, facts a set; `p/<key>` (how far an ingest read a source) is in no capsule |
| Elliptic CGA only | partly met | what a concept's facts reach, and which are taken, is decided by operators and incidence: each fact's predicate operator (compute `qecga/kernels_n.hpp:291` `predicateTurn`: the phase turn, the reflections in its verb's and role's spheres, their poles from the base) then its own rotor (`kernels_n.hpp:240` `turnedOnto`), against the question's operators (`live.hpp:827` `ofVerb`), fused in `qecga/walk_n.hpp:546` `reach` -- no tag or filter (2026-12-04). Of several facts reaching a kept candidate the first in order is said (`live.hpp:1083`). A verb's operator carries exactly its stated facts, so one step is the stated facts, and the geometry decides only in the relation walk's composed steps |
| No LLM or ML | met | `tests/test_policy.cpp` (synaptic), `test/test_policy.cpp` (store): both pass |
| Learning is geometric | not checked (2026-12-03; unchanged) | `nsphere.hpp`, `Geometry::settle` |
| Meaning and reasoning (with the owner's "no verbs and no caps in answering", 2026-12-03) | partly met | a fact is its own operator, its role and its polarity part of it (compute `kernels_n.hpp:291`, `:200` `factTurn`); an answer holds by incidence; the senses and caps are the settle's only. Not met: one fact of several is said by order (`live.hpp:1083`), and one step's incidence holds for every stated fact. Open for the owner: a verb's pole is a verb's operator used in answering, which "never a verb's versor" (2026-12-03) did not allow |
| No GitHub Actions | met | no `.github/workflows` in the tips of synaptic, compute, store, knowledge; the site tested by hand (`site/test.mjs`) |
| All maths in svr-net/compute, as fused kernels | met | compute `qecga/walk_n.hpp:546` `reach` (operators, rotor and incidence in one pass), `kernels_n.hpp`, `arith.hpp`; `tests/test_policy.cpp` check 5 passes |
| Capsules in store, agents in synaptic, kernels in compute | met | the knowledge's capsules in store (`synstore/capsules.hpp`, read by `live.hpp:51`, `:63`); the grammar's capsules in store (`synstore/qecga/capsule.hpp`, `synstore/qecga/capsules.hpp`), reasoned over here (`qecga/store.hpp`, `Store : Capsules`); the agents here (`agents.hpp`, `live.hpp`); every kernel in compute |

---

## 12. Measured (2026-12-05)

| | |
|---|---|
| Tests | synaptic ctest 8 suites; store ctest 5 (with `capsules_test`); compute `test_walk_n` |
| Golden (881 comparable questions) | 53 right, 43 wrong, 769 silent, 16 uncheckable (2026-12-05, the English grammar agent's program on the Oxford grammars, `english_oxford.hpp`, the store re-read by it: 7 right that were silent or wrong, 5 right that went silent -- among them "What is the most abundant metal of the earth's crust?", whose of-phrase the passage does not say. Before it, 51 right, 44 wrong, 771 silent, 15 uncheckable: the judge reads through the reader's edge and tells the question's concepts by identity -- one answer, 1,300,000 people, judged right that was judged wrong; six numeric golds uncheckable that were matched by their first digits. 49, 44, 779, 9 on 2026-12-04) |
| Site | every golden answer judged by meaning in the page (2,009 of 2,009 asked): 53 right, 44 wrong (`site/test.mjs`, `PAGES_GOLDEN`; the ratchet `site/golden-meaning.json` raised to 53, 44 on 2026-12-05 with the Oxford program, from 51, 44 earlier that day and the owner's 49, 44 of 2026-12-04) |
| A long question (an arguana passage, 793 characters; native) | 3.0 s, peak 314 MB (the meeting by the walk from every phrase: 12.2 s, 4.0 GB; in the browser it ran out of memory) |
| Golden store | 141,229 concepts, 331,591 facts, 49,258 kind-tree families; 15 MB (`q/b` 5.3, `q/n` 7.4, `q/a` 3.0) (2026-12-02) |
| Ingest + settle (golden, 4 cores) | 53–64 s (2026-12-02) |

## 13. Known limits

- Answer quality is low: most questions are silent, and most wrong answers come from English misread into facts.
- One step of answering is the stated facts: from a concept's own point a fact's rotor always turns it onto the fact's
  other end, so the incidence test decides nothing there (663,182 of 663,182 on golden); the geometry decides only in
  the relation walk's composed steps.
- Several equal answers are each said, and the store's misread facts with them: most such lists are judged wrong
  (golden: 13 more answered, 1 right, 12 wrong); an irregular plural takes a singular verb ("Bacteria causes
  infection"); no article is said before a name.
- A settle is what moves old concepts: new facts move only new concepts until the next settle; a store never settled is
  placed whole when a session opens it.
- Every change rewrites the whole base: the cost of a write grows with the store.
- The kind-tree families are as good as the kind facts read: most of golden's families are single concepts.
