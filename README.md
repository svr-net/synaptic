# synaptic

An elliptic CGA programming language. **Meaning is the memory, and reasoning is the program.** Its statements say what
the memory knows; its code (below, and [`LANGUAGE.md`](LANGUAGE.md)) says what a program does with it.

Everything lives in one space: the sphere of the elliptic conformal model, S^(2^n − 1), with n = 6 qubits by default.
- **Concept:** a point with its cap, a hypersphere neuron.
- **Operator:** a part, made of spheres to reflect in.
- **Statement:** either a write, learned into the memory, or a read. A read compiles to a program for the machine in [svr-net/compute](https://github.com/svr-net/compute) (`program_cga.hpp`), which runs on compute's fused CPU kernels or on its simulated QPU on the GPU.

## The language

```
# facts: writes, learned into the memory (both ways) before the next read
penicillin kill bacteria
bacteria cause infection
fleming discover penicillin
penicillin discover@in 1928       # a role: the preposition is an operator of its own
antibiotic kill! virus            # a denial: so is "not"
plant+green use sunlight          # a modified concept: the modifier is an operator ("+green")

# queries: what the concept's point, turned, lies in -- deepest first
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

## Monte Carlo, and the reasoning engine

```
penicillin kill ?~                # the simulator: draws from penicillin's cap, each turned and asked
                                  #   -> bacteria 1.00 (8 draws)
antibiotic kill bacteria?~        # the share of antibiotic's cap that lands inside bacteria's -> 1.00 inside
penicillin ?? infection           # the reasoning engine: chains of operators from one to the other
                                  #   -> kill . cause (depth 0.58, 1.00 inside, 8 draws); ...
explains := fleming ?? mould      # ... and the best one grown into an operator of its own
                                  #   -> explains := discover . make^
fleming explains ?                # -> mould
```

- **The simulator:**
  - It draws points the concept's neuron fires on, every depth of firing equally likely.
  - It runs the program on each draw, doubling the draws until the result is settled: the leading answer is more than two standard errors ahead of the next, and the share inside is more than two standard errors from even.
  - The shares it reports are measures of the memory's geometry, computed and given back, never kept.
- **The reasoning engine:**
  - It searches level by level through the memory's concepts, trying each verb both ways.
  - Each step goes to the caps the turned point lands deepest in: up to three, each at least half as deep as the deepest, so a verb of many objects is followed to more than one. A chain arrives at the target only where the target is the step's answer, the deepest cap.
  - It keeps the deepest chains, at most `kTurns` steps. A level is searched while some path on it lies deeper than the deepest chain found; a step's depth is at most 1, so a longer chain is never deeper than its path so far.
  - It uses a beam: of the concepts a level reaches, only the deepest go on, as many as the operators each is tried by. Only those kept count as reached.
  - Each step asks every concept's cap (its sign bits first), so a level costs about the operators squared times the memory's concepts.
  - It ranks the chains at least half as deep as the deepest: shortest first, then by how deep each step lands (the product) and by the share of the subject's cap the simulator finds landing inside the target.
  - The memory tells a verb's direction poorly (issue #19), which bounds what any search finds.

## The space grows

The memory's space is 2^n = exp(n ln 2) dimensions, and n is learned. It starts at 6 qubits, 64 dimensions.
- When learning stops short of knowing the facts, the memory tries one qubit more, doubling the space.
- Every point keeps what it was, and each operator is given a step's worth of the new half.
- The growth is kept while it helps (the checked loss falls) and let go when it doesn't. That is compute's `learnGrowing`.
- The machine is compiled for every space from 2^6 to 2^10, and the memory runs in its own. `space` tells it: `6 qubits, 64 dimensions`.
- On a synthetic memory shaped like FineWeb's (600,000 facts), the memory grew to 9 qubits, 512 dimensions, and answered 6.7% of its facts first, against 2.9% in 64 dimensions, in about 4× the time.

## Backends

The machine's kernels (run, simulate, learn) are behind an interface the interpreter is given (`synaptic/backend.hpp`). `synaptic backends` lists them, and `--backend NAME` picks one.
- **`cpu`** (the default): compute's fused kernels, built three ways (plain x86-64, AVX2, AVX-512), with the widest the CPU supports chosen at start.
- **`webgpu`**: compute's simulated QPU (`compute/qpu.hpp`). It runs the same machine on the GPU's WGSL kernels (`compute/webgpu`) natively through wgpu, on any GPU, or a software one (lavapipe) where there is none.
  - **Settled memory:** the memory goes onto the GPU each time it settles.
  - **Reads gathered:** every actor's read waits with the others, and the first to find the GPU free takes them all as one batch (compute's `runs()`: each shape of program one dispatch an instruction, one read back). The reads that arrive while a batch is on the GPU go together in the next. No lock: a compare-exchange and a spin.
  - **Learning:** learning runs on the GPU too, and the space grows as it does on the CPU (compute's `learnGrowingWith`).
  - **Same answers:** on a memory the CPU learned, the GPU answers every read as the CPU does (`tests/test_webgpu.cpp`).
  - **Not reproducible:** learning on the GPU writes in parallel, so it is not reproducible run to run. The CPU's is below 20,000 facts; from there on it too learns on every core at once.
  - **When it is faster:** only on a GPU's own hardware. A software GPU (lavapipe) is 11–78× slower than the CPU's kernels, by what is timed (compute's `qpu_bench`); time yours with compute's `qpu_bench` (`-DCOMPUTE_QPU=ON`), or `qpu-bench` in ui's GPU image. Gathering reads pays where round trips dominate: on this 4-core host's software GPU about one read in seven shared a batch, and the time did not change.
  - **Build:** this backend is built with `-DSYNAPTIC_WEBGPU=ON` and needs cargo.

## Orchestration: virtual actors

synaptic's work runs on virtual actors (`include/synaptic/actors.hpp`): in parallel, asynchronously, and with no lock anywhere, only compare-exchange, spin-waits and, for an idle worker, the OS's futex.
- **Idle:** a worker with nothing to do spins briefly, then parks on the runtime's work epoch (`std::atomic::wait`), and the next message wakes it. An idle runtime burns no core.
- **Virtual:** an actor is addressed by its type and a key. It is made by the first message sent to it and is there from then on.
- **Turns:** each actor takes its messages one at a time, in the order they came, so nothing it holds is touched by two threads at once. Different actors' turns run at the same time on every core.
- **Messages:** `tell` sends one and goes on; `ask` sends one and returns a Future. A thread waiting on a Future runs other actors' turns meanwhile, so it never sleeps on a lock.
- **Writes and reads:** a program's writes are taken in order. The reads between two writes (queries, tests, reasoning) go out to actors all at once, and their answers are given in the order the reads stand. A read only reads the memory, and the memory is learned before the reads go out.
- **Reasoning:** the engine's search spreads the concepts a level reaches over a few actors (twice the threads), every concept of a level at once. The actors hold nothing, so a few serve any memory.

## Statements

| Statement | Form | What it does |
|---|---|---|
| fact | `s v o` (optionally ended by `.`) | a write: "s, turned by v, lies in o's cap" |
| query | `s v ?` / `? v o` | a read: the caps the turned point lies in, deepest first (never the concept asked about) |
| test | `s v o?` | a read: is the turned point inside o's cap, by v and, where the memory denies v of s, by v's denial |
| definition | `n := v . w` | a new operator, a composition |
| sampled | `s v ?~`, `?~ v o`, `s v o?~` | the simulator: shares of draws from the subject's cap |
| reasoning | `s ?? o` | the chains of operators from s to o |
| growth | `n := s ?? o` | the best chain found, defined as a new operator |
| learn | `learn` | learn what was written, now (a read learns first anyway) |
| space | `space` | the memory's space: its qubits, 2^n dimensions |

## Code: the programmatic layer

Beside the statements above, which say what the memory knows, synaptic has a code layer that says what a program does
with it. It takes from F# (bindings, functions, `|>`, `>>`, `match`), from .NET's expression trees (a query is a tree
until it is run; `<@ … @>` holds any statement as data) and from ANTLR (grammar rules that read sentences into writes and
questions into reads). [`LANGUAGE.md`](LANGUAGE.md) has all of it; [`examples/code.syn`](examples/code.syn) runs it.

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

The grammar is in [`include/synaptic/syntax.hpp`](include/synaptic/syntax.hpp). Statements are separated by newlines or `;`. A fact's `.` may end it with another fact following on the same line. A comment runs from `#` to the end of the line.

## It grows itself

- **New names:** a name a write uses for the first time is a new concept or a new operator. Roles (`!`, `@in`) start as rotations of their own.
- **Definitions:** each one is a new operator. A fact said through a defined operator trains the operators it is made of.
- **Reasoning:** the engine finds chains of operators linking two concepts, and can define the best one as a new operator (`n := s ?? o`).
- **Compiling:** a definition is compiled into an operator of its own, a part learned from the composition of the facts the memory holds. For example, penicillin kill bacteria and bacteria cause infection give penicillin cure infection.
  - It is worked out again at every learn from the facts written, so it grows with the memory, and a definition said again composes as it now says (its compiled operator learned anew). The compiled facts are never kept: the image holds the facts written, and these follow from them.
  - A name the memory holds as a verb of its own cannot be defined, nor can a definition through itself.
  - A read goes through the definition's terms first, which is exact where the memory holds the way. Where they find nothing, it goes through the compiled operator, the one turn that generalizes past the facts it was learned from.
  - The reasoning engine takes a compiled operator as a single step, so once `cure` exists, `penicillin ?? infection` finds `cure` itself.
- **Writes:** every write is learned by the network's fused kernels.
  - A fact written into a memory already learned is learned until it is known: beside as many of the memory's facts (drawn evenly, so what is known stays known), from a step of its own. The memory's own learning checks itself on a sample of 512 facts and its step has shrunk by then, so on its own it would leave a new fact in a larger memory unlearned (`tests/test_learning.cpp`).
  - More new facts than that sample (an ingest's write: all its facts new) are learned with the whole memory in one learning, from a step's first length, as a first learning is.
- **Misspelt names:** a name a read uses that the memory doesn't hold is read as the nearest name in the network's space, if it lies inside that name's cell. A name nothing is near is unknown.

## The command

```
synaptic run [--image FILE] PROGRAM...   # run programs ('-': standard input), one line per read; with an image,
                                         # the memory is read from it first and kept to it after
synaptic compile PROGRAM                 # the programs a file compiles to, as the machine's instructions
synaptic repl [--image FILE]             # statements read and run one line at a time
synaptic backends                        # the backends there are, the one this CPU runs, and the actors' workers
```

The image keeps names, caps, operators, the facts (each once, as indices) and the definitions. That is meaning only: no text of any source and no count of anything (see [CLAUDE.md](CLAUDE.md)).
- **No order of writing:** names are kept sorted and facts grouped by concept, and a new name's first point is drawn from the name itself. So the same facts written in any order, or repeated, give the same memory and the same image, byte for byte (`tests/test_rule.cpp`). Nothing kept can tell the order a source's clauses came in.
- **Read back whole or not at all:** every count and index is checked against the file, and a broken image is refused with the memory left as it was. An image is written beside its path first, then moved into place (`tests/test_image.cpp`).

## The knowledge engine: English, read and asked

synaptic is the one engine behind the chat (svr-net/ui). `synaptic/english.hpp` reads English with svr-net/store's
grammar. A text's clauses become the memory's facts: verbs, denials, roles and modifiers, as the language writes them. A
question becomes the read it asks: a query, a test, or a clause fed through another. A query's answer is the concept
whose cap the read's point lies deepest in, across the reads the question may mean ("what is the largest planet": what
it is, or what is it). It is said with its own modifiers: those whose turn, undone, takes the point deepest into its cap.
A question of how two concepts are related ("How is penicillin related to disease?") is answered by the reasoning
engine (`s ?? o`): the deepest chain from the one to the other, each step its verb and the concept it reaches ("kill
bacteria, then spread disease"), confident where most of the asked concept's cap lands inside the other. Asking writes
nothing: a chain is not grown into an operator from a question (in the language, `n := s ?? o` grows one). It is confident when it holds across the whole asked concept: compute's simulator runs the read on points drawn from
that concept's cap, and this answer must lead the next by more than two standard errors.
`synaptic/knowledge.hpp` keeps the memory as a capsule, the unit of knowledge, meaning only, on a branch of the store.
`capsule/capsule.hpp` is its format (`capsule-meaning-2`): concepts and how each is spelled, operators, definitions,
each fact once grouped by concept, and the network -- names sorted, so the same meaning is the same bytes;
`capsule/kept.hpp` keeps it on a branch (`capsule`, its codec at `c/codec`). A capsule reads and answers nothing.

A store's capsule is kept within a thousandth of the text read (64 KiB at the least), compressed as far as the source
allows. The first that fits:

1. the whole memory, its points and spheres in the fewest bits a coordinate (2, 3, 4, 6, 8, or as floats) that still
   read every one of a sample of reads the way the whole memory reads them -- the answer first, and for an answer with
   modifiers, read without them and said with them. The reads are reasoning's: what the store already answers (the
   facts the capsule read on held), facts drawn evenly, each both ways, and each one's step on, where a fact goes on
   from its object (s v o, o w x: s v w ? -- x);
2. its facts left out: all but those it denies, then all;
3. the most bits that fit;
4. grouped by meaning. The concepts and operators of what the store already answers are kept first, then the largest
   caps. A concept not kept is kept as where it lies -- a kept concept turned by
   kept operators, the one of its own facts whose turned point lies nearest its own (its point expands from theirs when
   read) -- or else read as the kept cap its point lies inside, nearest first. The operators that turn the sphere furthest are kept, the roles always, each also read by those acting most
   like it. An operator is four reflections, so its spheres may be letters of an alphabet: M spheres (compute's
   `alphabetOf`) compose M^4 operators, each kept as its four letters. The bits, the operators' share of the room, the
   names' share and the alphabet (none, 16, 64, 256) are found by trying: the way that answers most of the sampled
   reads.

The space grows (2^n dimensions, n learned) only while the bound can hold it. Each write reads on from the capsule it
kept and nothing else. `synaptic-engine ingest` reports each write: its bytes against the bound, its bits, and how many
of the sampled reads the whole memory and the capsule answer. It answers sessions and keeps verdicts as meaning: an answer accepted, its fact; rejected, its
denial. `synaptic-engine` (tools/engine.cpp) is the command ui's server runs: ingest, session, serve, stat, size, facts,
compact, witness.

No text, no title, no order of reading and no count is kept. `tests/test_knowledge.cpp` checks that no sentence or
title of what was read lies in any blob of the store, and that the same records in another order keep the same capsule
byte for byte.

## Building

The language is header-only on top of svr-net/compute. The knowledge engine also needs svr-net/store and libgit2. All are sibling checkouts by default:

```
cmake -S . -B build -DCOMPUTE_DIR=../compute && cmake --build build -j && ctest --test-dir build -j   # the tests side by side
cmake -S . -B build -DCOMPUTE_DIR=../compute -DSYNAPTIC_WEBGPU=ON ...   # with the webgpu backend (cargo builds it)
```

No GitHub Actions workflow runs here (the owner's: no workflows). Before a pull request merges, these pass on the
machine that made it, against compute's and store's `main`:

- the tests (above), and `./build/synaptic run examples/medicine.syn`;
- the same on Alpine (musl), as the static binary runs:
  `docker run --rm -v "$PWD/..:/w" -w /w/synaptic alpine:3.20 sh -c 'apk add -q build-base cmake pkgconf libgit2-dev && cmake -S . -B build-alpine -DCOMPUTE_DIR=../compute && cmake --build build-alpine -j && ctest --test-dir build-alpine -j'`;
- the sanitizers, each in its own build: `-DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined
  -fno-omit-frame-pointer -fno-sanitize-recover=undefined"`, then `-fsanitize=thread`; `ctest -E learning` (the learning
  test takes minutes under a sanitizer);
- the webgpu backend on a GPU or lavapipe (`mesa-vulkan-drivers`): `-DSYNAPTIC_WEBGPU=ON`, `QPU_REQUIRE=1 ctest`,
  `./build/synaptic run --backend webgpu examples/medicine.syn`.

ui builds its engine against this repository's `main` (its `scripts/publish-engine.sh`). A merged branch is deleted by
the repository's setting (Automatically delete head branches); tags are made on GitHub (a Claude session's git proxy
cannot push them).
