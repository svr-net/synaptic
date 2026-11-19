# synaptic

An elliptic CGA programming language and the knowledge engine behind the chat (svr-net/ui). **Meaning is the memory,
and reasoning is the program.** Its statements say what the memory knows; its code (below, and
[`LANGUAGE.md`](LANGUAGE.md)) says what a program does with it.

The memory is svr-net/compute's **adaptive operator network** (`compute/operators_cga.hpp`), in the sphere of the
elliptic conformal model, S^(2^n − 1):
- **Concept:** a point -- the codeword of a maximum-orthonormality code its name picks, never moved -- and a cap, which
  holds what lands on it, both ways. Its core (as near as its own facts land) is depth 1.
- **Operator:** a verb's rotations. Its facts are split into stages that are matchings (no subject twice, no object
  twice), and each stage's versor is the nearest orthogonal map carrying them (a rotation, or with a reflection where facts swap two concepts), in the subspace they span.
- **Statement:** a write, learned into the network, or a read. A read compiles to a program for compute's machine
  (`program_cga.hpp`), run on the network (`operators_program.hpp`).

Learning is geometric and in closed form: the facts determine the rotations and caps directly. No training, loss,
gradient, rate, budget or sampling (CLAUDE.md).

## The language

```
# facts: writes, learned into the memory before the next read
penicillin kill bacteria
bacteria cause infection
fleming discover penicillin
penicillin discover@in 1928       # a role: the preposition is an operator of its own
antibiotic kill! virus            # a denial: so is "not"
plant+green use sunlight          # a modified concept: the modifier is an operator ("+green")

# queries: the caps the concept's point, turned, lands in -- deepest first
penicillin kill ?                 # Load penicillin; Turn kill; Ask
? discover penicillin             # the inverse: Load penicillin; Turn discover^; Ask
? make (? discover^ fleming)      # a query fed on as a concept: its answer snapped to

# tests: yes, no or unknown
antibiotic kill bacteria?         # Load antibiotic; Turn kill; Test bacteria  -> yes
antibiotic kill virus?            # ... and by kill's denial                   -> no

# definitions: new operators, compositions of others (the first term turns first)
cure := kill . cause              # read through the concept between them: kill what causes
penicillin cure ?                 # Load penicillin; Turn kill; Ask; Snap; Turn cause; Ask -> infection
```

A modifier only narrows: a fact is read too by an operator that does not know the far end's modifiers (decoding,
without the object's; encoding, without the subject's).

## The reasoning engine

```
penicillin ?? infection           # chains of operators from one to the other
                                  #   -> kill . cause (depth 1.00, whole); ...
explains := fleming ?? mould      # ... and the best one grown into an operator of its own
                                  #   -> explains := discover . make^
fleming explains ?                # -> mould
```

- It searches level by level through the memory's concepts, trying each verb both ways; each step goes to every cap
  the turned point lands in, so a verb of many objects is followed to each.
- It keeps the deepest chains, at most `kTurns` steps, with a beam of the deepest concepts a level reaches.
- It ranks the chains at least half as deep as the deepest: shortest first, then those whose carried point lands
  inside the target's cap (`whole`; otherwise `in part`), then by how deep each step lands.

## Statements

| Statement | Form | What it does |
|---|---|---|
| fact | `s v o` (optionally ended by `.`) | a write |
| query | `s v ?` / `? v o` | a read: the caps the turned point lands in, deepest first (never the concept asked about) |
| test | `s v o?` | a read: does the turned point land in o's cap, by v and, where the memory denies v of s, by v's denial |
| definition | `n := v . w` | a new operator, a composition |
| reasoning | `s ?? o` | the chains of operators from s to o |
| growth | `n := s ?? o` | the best chain found, defined as a new operator |
| learn | `learn` | learn what was written, now (a read learns first anyway) |
| space | `space` | the memory's space: its qubits, 2^n dimensions (the fewest whose code holds every concept with room) |

## Code: the programmatic layer

Beside the statements, a code layer says what a program does with the memory. It takes from F# (bindings, functions,
`|>`, `>>`, `match`), from .NET's expression trees (a query is a tree until it is run; `<@ … @>` holds any statement as
data) and from ANTLR (grammar rules that read sentences into writes and questions into reads; a rule compiles to an
automaton, itself a memory of the network). [`LANGUAGE.md`](LANGUAGE.md) has all of it; [`examples/code.syn`](examples/code.syn)
runs it.

```
let causes = kill >> cause            # an operator, bound (never kept)
penicillin |> kill |> cause           # one program: Load penicillin; Turn kill; Ask; Snap; Turn cause; Ask
let killers = fun x -> ? kill x
match antibiotic kill virus? with | yes -> "kills" | _ -> "spares"
show (simplify <@ penicillin (kill . cause)^ ? @>)       # penicillin cause^ . kill^ ?
rule question = | "what does" s:concept "kill" "?" -> s kill ?
parse question "What does penicilin kill?"               # bacteria: penicilin read as the name nearest it
```

Nothing of the code is kept: its bindings, strings, functions and rules live in the interpreter, never in the image.
The grammar is in [`include/synaptic/syntax.hpp`](include/synaptic/syntax.hpp).

## It grows itself

- **New names:** a name a write uses for the first time is a new concept (its codeword) or a new operator.
- **Writes:** facts written into a memory already learned wake only their verbs: those verbs' facts are matched into
  stages again and their rotations relearned; no point moves.
- **Definitions:** each is a new operator, compiled into one of its own from the composition of the facts the memory
  holds, worked out again at every learn. A read goes through the definition's terms first, then the compiled operator.
- **Reasoning:** `n := s ?? o` defines the best chain as a new operator.

## Orchestration: virtual actors

synaptic's work runs on virtual actors (`include/synaptic/actors.hpp`): in parallel, asynchronously, with no lock --
compare-exchange, spin-waits and, for an idle worker, the OS's futex. A program's writes are taken in order; the reads
between two writes go out to actors all at once, their answers given in the order the reads stand.

## The backend and its device

`synaptic/backend.hpp` holds the one backend, the operator network, behind the interface the interpreter is given.
Its scans (every read's Ask) run on compute's injectable device (`operators::device()`): the CPU's fused kernels by
default; with `-DSYNAPTIC_QPU=ON` (needs cargo), the process's GPU where it has one of its own (`QPU=any` allows a
software one, `QPU=off` none). The device only filters; every decision is taken exactly on the CPU, so answers are the
same on every device.

## The command

```
synaptic run [--image FILE] PROGRAM...   # run programs ('-': standard input), one line per read
synaptic compile PROGRAM                 # the programs a file compiles to, as the machine's instructions
synaptic repl [--image FILE]             # statements read and run one line at a time
synaptic backends                        # the backend, its scan device, and the actors' workers
```

## The knowledge engine: English, read and asked

`synaptic/english.hpp` reads English with the English program (its rules run on a memory of their own). A text's
clauses become facts: verbs, denials, roles and modifiers. A question becomes the read it asks: a query, a test, or a
clause fed through another. A question of how two concepts are related is answered by the reasoning engine.

`synaptic/knowledge.hpp` keeps the memory as a capsule, the unit of knowledge, on a branch of the store.
`capsule/capsule.hpp` is its format: concepts and how each is spelled, operators, definitions, and each fact once,
grouped by concept -- names sorted, so the same meaning is the same bytes. No geometry is kept: the points follow from
the names and the rotations and caps from the facts, learned again when a capsule is taken. Concepts said only alike are
one concept, the others' names read as it.

`capsule/kept.hpp` keeps it on the branch as segments (codec `capsule-segments-2`): each write a segment, split into
parts by its facts' subjects (a concept's part is its name's hash modulo the segment's width), with an object index
beside them (each object concept and the hashes of the subjects that say something of it: where to look, not the
facts again) and the definitions apart. Segments of a level merge four at a time into one of the next, four times as
wide, residue by residue and committed as they go: a part stays about the same size however large the store, and a
merge holds a few parts at a time.

A session reads the store concept by concept (`capsule::Reader`): nothing as it opens. Each concept is a virtual actor
of the session, activated -- its facts read through the index into the session's memory -- when a question names it or
a read reaches it, and let go when the memory passes its budget (`SYNAPTIC_MEMORY_LIMIT`, MiB). A question is answered,
the concepts its reads reached are activated, and it is answered again until it reaches nothing new. A store of the
earlier segment format is read whole until it is upgraded (`synaptic-engine upgrade`, or an ingest's first write).

`synaptic-engine` (tools/engine.cpp) is the command ui's server runs: ingest, session, serve, stat, size, facts,
compact, upgrade, witness. An answer accepted keeps its fact; rejected, its denial -- written where they are (the
subject's parts), never the whole store.

No text, no title, no order of reading and no count is kept. `tests/test_knowledge.cpp` checks that no sentence or
title of what was read lies in any blob of the store, and that the same records in another order keep the same capsule
byte for byte.

## Building

Header-only on top of svr-net/compute; the knowledge engine also needs svr-net/store and libgit2. All are sibling
checkouts by default:

```
cmake -S . -B build -DCOMPUTE_DIR=../compute && cmake --build build -j && ctest --test-dir build -j
cmake -S . -B build-qpu -DCOMPUTE_DIR=../compute -DSYNAPTIC_QPU=ON && cmake --build build-qpu -j   # with the GPU path
```

The tests run by hand before a pull request merges (`ctest`), against compute's and store's `main` (the owner,
2026-11-17: no GitHub Actions in any repository; the workflows are removed).
ui builds its engine against this repository's `main` (its `scripts/publish-engine.sh`).
