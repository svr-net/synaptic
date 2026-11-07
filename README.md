# synaptic

An elliptic CGA programming language. **Meaning is the memory, and reasoning is the program.**

Everything lives in one space: the sphere of the elliptic conformal model, S^(2^n − 1), with n = 6 qubits by default.
- **Concept:** a point with its cap, a hypersphere neuron.
- **Operator:** a part, made of spheres to reflect in.
- **Statement:** either a write, learned into the memory, or a read. A read compiles to a program for the machine in [svr-net/compute](https://github.com/svr-net/compute) (`program_cga.hpp`), which runs on compute's fused CPU kernels.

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

| Statement | Form | What it does |
|---|---|---|
| fact | `s v o` (optionally ended by `.`) | a write: "s, turned by v, lies in o's cap" |
| query | `s v ?` / `? v o` | a read: the caps the turned point lies in, deepest first |
| test | `s v o?` | a read: is the turned point inside o's cap, by v and by v's denial |
| definition | `n := v . w` | a new operator, a composition |
| learn | `learn` | learn what was written, now (a read learns first anyway) |

The grammar is in [`include/synaptic/syntax.hpp`](include/synaptic/syntax.hpp). Statements are separated by newlines or `;`. A fact's `.` may end it with another fact following on the same line. A comment runs from `#` to the end of the line.

## It grows itself

- **New names:** a name a write uses for the first time is a new concept or a new operator. Roles (`!`, `@in`) start as rotations of their own.
- **Definitions:** each one is a new operator. A fact said through a defined operator trains the operators it is made of.
- **Writes:** every write is learned by the network's fused kernels.
- **Misspelt names:** a name a read uses that the memory doesn't hold is read as the nearest name in the network's space, if it lies inside that name's cell. A name nothing is near is unknown.

## The command

```
synaptic run [--image FILE] PROGRAM...   # run programs ('-': standard input), one line per read; with an image,
                                         # the memory is read from it first and kept to it after
synaptic compile PROGRAM                 # the programs a file compiles to, as the machine's instructions
synaptic repl [--image FILE]             # statements read and run one line at a time
```

The image keeps names, caps, operators, the facts (each once, as indices) and the definitions. That is meaning only: no text of any source and no count of anything (see [CLAUDE.md](CLAUDE.md)).

## Building

synaptic is header-only on top of svr-net/compute, which is a sibling checkout by default:

```
cmake -S . -B build -DCOMPUTE_DIR=../compute && cmake --build build && ctest --test-dir build
```
