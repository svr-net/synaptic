# Conforma

Conforma is a programming language. You write a program once; Conforma checks it before it starts, and turns it into a
fast native program or into one that runs in a web page.

What other languages leave to a separate database, Conforma has built in: a **space**, which holds things by what they
are, what they do and what they are like.

Website, with every example run by the tests: https://svr-net.github.io/conforma/

## What a space does

```conforma
// Three ways to ask a space: what a thing is, what it does, and what is like it.
space Zoo {
  dim: 3,
  model: spherical,
  channels: grade,
  seed: 1,
}

// Two spheres, "dog" inside "animal", and four points.
insert_caps(Zoo, ["animal", "dog"], [[1.0, 0.0, 0.0], [1.0, 0.2, 0.0]], [0.6, 0.2]);
insert(Zoo, "poodle", [1.0, 0.25, 0.0]);
insert(Zoo, "beagle", [1.0, 0.27, 0.05]);
insert(Zoo, "cat", [1.0, -0.2, 0.1]);
insert(Zoo, "stone", [0.0, 0.0, 1.0]);
// A fact: a labelled link from one entry to another.
insert_edges(Zoo, ["dog"], ["cat"], ["chases"]);
// 1. What is it? The spheres it lies in, the smallest first.
for h in over(Zoo, "poodle") {
  print("a poodle is a kind of", h.name);
}
// 2. What does it do? The labelled links.
for way in match ("dog") -["chases"]-> () in Zoo {
  print(way[0][0], way[0][1], way[0][2]);
}
// 3. What is like it? The nearest entries, found along the HNSW links; a smaller distance is closer.
for h in nearest(Zoo, lookup(Zoo, "poodle"), 3) {
  print("near a poodle:", h.name, round(h.dist, 2));
}
```

prints

```
a poodle is a kind of dog
a poodle is a kind of animal
dog chases cat
near a poodle: poodle 0
near a poodle: beagle 0.05
near a poodle: cat 0.45
```

A space answers three questions, and each has its own part of the index (EC-HNSW):

| Question | The part that answers it | Calls |
|---|---|---|
| What is it? | **Spheres in spheres.** "dog" lies inside "animal", so whatever lies in "dog" is an animal too. With `channels: grade`, points and spheres each have a channel of their own | `over`, `under`, `caps_containing` |
| What does it do? | **Labelled links**, one for each fact | `insert_edges`, `edges_of`, `match (a) -["label"]-> (b)` |
| What is like it? | **HNSW: links between near neighbours.** A search steps from neighbour to neighbour and looks at a few entries, not at all | `nearest`, `nearest_where`, `nearest_all`, `neighbors` |

The first two answers are exact. The third is approximate: it can miss a neighbour, and `exact` looks at every entry when
that matters.

## Using a space rightly

- **Ask all three questions, or know why not.** A program that never asks "what is like it?" uses a space as a plain
  list of names. `conforma check` warns of it: `nothing searches the space "Zoo" by nearness`.
- **Make the warning count.** `conforma check --strict` fails on it. Put that line into the checks a program must pass
  before it is released.
- **The links between neighbours cannot be switched off.** They take time to make: fewer of them (`M: 4`) and a smaller
  `ef_construction` make a space faster to fill and its answers less complete. `recall` measures how complete they are.
- **Place things by what matters.** Two entries are near only if the program puts them near. Places that say nothing
  give neighbours that say nothing.

## What else the language gives

| You want | Conforma |
|---|---|
| mistakes found before the program runs | types, missing cases and unhandled errors are checked first; there is no null and there are no exceptions |
| speed | compiled programs run at about the speed of C++: on nine test programs, from a little faster to about twice as slow ([measured](docs/measured.md)) |
| work spread over many processors | small independent workers (actors) and parallel loops, with no locks anywhere |
| files larger than memory | read a piece at a time: a 1 GiB file is read through in 4.4 MiB of memory |
| fast maths on vectors | one set of kernels for the CPU, the GPU and a simulated quantum computer; what is not there falls back to the CPU |
| text read by grammar | `std:links` finds how the words of a sentence are linked, by rules people wrote ([grammar of English](grammar/README.md)) |
| the web page | `--target wasm --lib` gives one JavaScript module, whose calls can run in workers beside the page |
| quantum programs | gates, measurement, timing and noise, on simulators |

What it does not do yet is listed in [docs/limits.md](docs/limits.md). The largest gaps: `conforma build` needs a C++ compiler on
the machine that builds, there is no network library, and no real GPU or quantum computer has been tried.

## Install

For Linux on x86_64. Download `conforma-<version>-linux-x86_64.tar.gz` and its `.sha256` from the
[latest release](https://github.com/svr-net/conforma/releases/latest), then:

```
sha256sum -c conforma-<version>-linux-x86_64.tar.gz.sha256
tar -xzf conforma-<version>-linux-x86_64.tar.gz
export PATH="$PWD/conforma-<version>/bin:$PATH"
conforma --version
```

`run`, `check` and `fmt` need nothing else. `build` hands its work to the C++20 compiler of the machine (`c++`, or `--cxx`),
and needs glibc 2.39 and g++ 13 or newer: Ubuntu 24.04 and Debian 13 work, Debian 12 does not.

For web pages you need [Emscripten](https://emscripten.org) (3.1.6 and 7.0.5 are tested). Make Conforma's own part for it once,
which takes a few minutes; then `conforma build --target wasm` works:

```
sh conforma-<version>/lib/wasm/make.sh
```

To read English, use the grammar and the words that come with it. Compile the program that reads by them (run without compiling,
it takes minutes to start), and it prints how the words of each sentence are linked:

```
echo "The dog chases a cat." > text.txt
conforma build conforma-<version>/grammar/read.conforma -o read
./read conforma-<version>/grammar/en.links conforma-<version>/grammar/en.words text.txt
```

## The command line

```
conforma run <file> [arguments]        run a program at once, without compiling
conforma check <file> [--strict]       look for mistakes; nothing runs. --strict: a warning fails it too
conforma build <file> [-o program]     compile to a native program
conforma build --target wasm <file>    compile to WebAssembly (--lib: a library for a page)
conforma fmt <file> --write            put the text into the usual form
conforma explain <file>                run, and show each step: which way a search went, which actor answered
conforma repl                          type one line at a time
conforma lib [module]                  the library that comes with it
```

`conforma --help` lists the rest.

## Read more

- [The website](https://svr-net.github.io/conforma/): the language page by page.
- [docs/language.md](docs/language.md): the full reference. Every program in it is run by the tests.
- [docs/measured.md](docs/measured.md): every number, and how it was measured.
- [docs/limits.md](docs/limits.md): what it does not do yet.
- [docs/concurrency.md](docs/concurrency.md) and [docs/tradeoffs.md](docs/tradeoffs.md): how it works without locks, and what was
  given up for what.
- [docs/building.md](docs/building.md): building and testing Conforma itself.
- [CHANGELOG.md](CHANGELOG.md): what each release changed.

MIT License.
