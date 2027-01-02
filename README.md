# Synaptic

One repository, one version, two things that belong together:

- **Synaptic**, a programming language with a space built in (this folder).
- **[Meaning](https://github.com/svr-net/synaptic/blob/main/meaning/README.md)**, a program written in it that reads text into facts and answers questions about them (`meaning/`).
  [Try it in the browser](https://svr-net.github.io/synaptic/ask.html).

Synaptic is a programming language. You write a program once; Synaptic checks it before it starts, and turns it into a
fast native program or into one that runs in a web page.

What other languages leave to a separate database, Synaptic has built in: a **space**, which holds things by what they
are, what they do and what they are like. One call reads a text into it.

Website, with every example run by the tests: https://svr-net.github.io/synaptic/

## Ask a text

`drugs.txt`:

```
Aspirin is a drug. Ibuprofen is a drug. A drug is a substance.
Aspirin was invented by Felix Hoffmann in 1897. It relieves pain.
Ibuprofen does not cure infections.
```

`drugs.synaptic`:

```synaptic check
space World;

print(unwrap(read_into(World, "drugs.txt")), "facts");
for h in over(World, "aspirin") {
  print("aspirin is a kind of", h.name);
}
for way in match ("aspirin") <-["invent"]- () in World {
  print("it was invented by", way[0][2]);
}
for way in match ("aspirin") -["relieve"]-> () in World {
  print("it relieves", way[0][2]);
}
for h in nearest(World, "aspirin", 1) {
  print("like aspirin:", h.name);
}
```

`synaptic run drugs.synaptic` prints

```
7 facts
aspirin is a kind of drug
aspirin is a kind of substance
it was invented by Felix Hoffmann
it relieves pain
like aspirin: ibuprofen
```

The end of a line ends a sentence, so a sentence has to stand on one line. Reading goes by a grammar of English and rules people
wrote; nothing is learned from text. It is not always right: how often, on ordinary web sentences, is measured at every release
([quality](https://github.com/svr-net/synaptic/blob/main/meaning/README.md)).

## What a space does

A program can say the same things itself:

```synaptic
space Zoo;

put(Zoo, "animal");
put(Zoo, ["dog", "cat"], in: "animal");
put(Zoo, ["poodle", "beagle"], in: "dog");
link(Zoo, "dog", "chases", "cat");

for h in over(Zoo, "poodle") {
  print("a poodle is a kind of", h.name);
}
for way in match ("dog") -["chases"]-> () in Zoo {
  print(way[0][0], way[0][1], way[0][2]);
}
for h in nearest(Zoo, "poodle", 2) {
  print("like a poodle:", h.name);
}
```

prints

```
a poodle is a kind of dog
a poodle is a kind of animal
dog chases cat
like a poodle: beagle
like a poodle: cat
```

These are the calls. A list of names goes where one name goes:

| To say | |
|---|---|
| `put(S, name, in: holder)` | a poodle is a dog; what a dog is, a poodle is too |
| `link(S, from, label, to)` | a dog chases a cat |
| `read_into(S, path)` | all that a text says |
| `remove(S, name)`, `remove(S, from, label, to)` | takes a thing, or a link, out |

| To ask | | What answers it |
|---|---|---|
| `over(S, name)`, `under(S, name)` | What is it? What is one? | spheres in spheres |
| `match (a) -["label"]-> (b) in S` | What does it do? | the links, followed as far as the pattern goes |
| `nearest(S, name, k)` | What is like it? | the spheres of the index and HNSW, links between near neighbours |

| To keep | |
|---|---|
| `save(S, path)`, `load(S, path)` | to a file and back |
| `save(S, path, in: thing)` | one thing and all that lies in it, alone; `load` puts it into any space, beside what is there |
| `size(S)`, `tags(S, name)`, `clear(S)` | how many things, the tags of one, all taken out |

Where a thing lies, how large its sphere is and what it is linked to is worked out inside, in one index, EC-HNSW. The first
two questions are answered exactly. The third is answered by looking at a few things, not at all of them, so it can miss one.

## Using a space rightly

- **Ask all three questions, or know why not.** A program that never asks "what is like it?" uses a space as a plain
  list of names. `synaptic check` warns of it: `nothing searches the space "Zoo" by nearness`.
- **Make the warning count.** `synaptic check --strict` fails on it. Put that line into the checks a program must pass
  before it is released.
- **Know what "like it" means.** A thing goes where its name puts it, by its spelling, inside what holds it. For likeness
  by meaning give each its place from a model of your own: `put(Docs, title, at: position)`.
- **The links between neighbours cannot be switched off.** They take time to make: fewer of them (`M: 4`) and a smaller
  `ef_construction` make a space faster to fill and its answers less complete.

There are seven more, for programs with positions of their own: `point`, `dist`, `radius`, `grade`, `meets`, `zoom` and
`prepare`. The reference says what each does, and what `put` and `nearest` take besides: [Spaces](docs/language.md#spaces).

## What else the language gives

| You want | Synaptic |
|---|---|
| mistakes found before the program runs | types, missing cases and unhandled errors are checked first; there is no null and there are no exceptions |
| speed | compiled programs run at about the speed of C++: on nine test programs, from a little faster to about twice as slow ([measured](docs/measured.md)) |
| work spread over many processors | small independent workers (actors) and parallel loops, with no locks anywhere |
| files larger than memory | read a piece at a time: a 1 GiB file is read through in 4.4 MiB of memory |
| fast maths on vectors | one set of kernels for the CPU, the GPU and a simulated quantum computer; what is not there falls back to the CPU |
| grammars of your own | `std:links` finds how the words of a sentence are linked, by rules people wrote ([grammar of English](grammar/README.md)) |
| a question read | `std:reading.questions` reads a question by the same grammar: what it names, and the facts that would answer it ([how](docs/language.md#the-library)) |
| facts as sentences | `std:writing` writes facts by the grammar that reads them, and reads each sentence again before it gives it ([how](docs/language.md#the-library)) |
| what nobody wrote down | `std:chains` concludes it from others of which it is said, by chains of links, and tells by which ([how](docs/language.md#the-library)) |
| facts from logs and lists | `std:igl` finds a grammar in lines nobody has written one for, and lets it grow as more come ([how](docs/language.md#a-grammar-that-grows-with-the-stream)) |
| the web page | `--target wasm --lib` gives a WebAssembly file and the JavaScript that loads it, whose calls can run in workers beside the page |
| quantum programs | gates, measurement, timing and noise, on simulators |

What it does not do yet is listed in [docs/limits.md](docs/limits.md). The largest gaps: `synaptic build` needs a C++ compiler on
the machine that builds, there is no network library, and no real GPU or quantum computer has been tried.

## Install

For Linux on x86_64. Download `synaptic-<version>-linux-x86_64.tar.gz` and its `.sha256` from the
[latest release](https://github.com/svr-net/synaptic/releases/latest), then:

```
sha256sum -c synaptic-<version>-linux-x86_64.tar.gz.sha256
tar -xzf synaptic-<version>-linux-x86_64.tar.gz
export PATH="$PWD/synaptic-<version>/bin:$PATH"
synaptic --version
```

Two commands are in it: `synaptic`, the language, and `meaning`, which reads texts and answers questions about them
([what it does](meaning/README.md)):

```
echo "Marie Curie won the Nobel Prize in 1903." > text.txt
meaning put text.txt
meaning ask "Marie Curie"
```

`meaning` needs nothing else. It keeps what it read in the folder `.meaning`, where you start it.

`synaptic run`, `check` and `fmt` need nothing else either. `build` hands its work to the C++20 compiler of the machine (`c++`, or `--cxx`),
and needs glibc 2.39 and g++ 13 or newer: Ubuntu 24.04 and Debian 13 work, Debian 12 does not.

For web pages you need [Emscripten](https://emscripten.org) (3.1.6 and 7.0.5 are tested). Make Synaptic's own part for it once,
which takes a few minutes; then `synaptic build --target wasm` works:

```
sh synaptic-<version>/lib/wasm/make.sh
```

The folder `grammar/` has what English is read by: `meaning` and every program that calls `read_into` find it beside `bin/`; a program you compile finds it where it was built, or beside
itself, or where the environment variable `SYNAPTIC_GRAMMAR` says. How the grammar links the words of a sentence is shown by

```
echo "The dog chases a cat." > text.txt
cd synaptic-<version>/grammar
synaptic run read.synaptic en.grammar en.words ../../text.txt
```

## The command line

```
synaptic run <file> [arguments]        run a program at once, without compiling
synaptic check <file> [--strict]       look for mistakes; nothing runs. --strict: a warning fails it too
synaptic build <file> [-o program]     compile to a native program
synaptic build --target wasm <file>    compile to WebAssembly (--lib: a library for a page)
synaptic fmt <file> --write            put the text into the usual form
synaptic explain <file>                run, and show each step: which way a search went, which actor answered
synaptic repl                          type one line at a time
synaptic lib [module]                  the library that comes with it
```

`synaptic --help` lists the rest.

## Read more

- [The website](https://svr-net.github.io/synaptic/): the language page by page.
- [docs/language.md](docs/language.md): the full reference. Every program in it is run by the tests.
- [docs/measured.md](docs/measured.md): what was measured, and how.
- [docs/limits.md](docs/limits.md): what it does not do yet.
- [docs/concurrency.md](docs/concurrency.md) and [docs/tradeoffs.md](docs/tradeoffs.md): how it works without locks, and what was
  given up for what.
- [docs/building.md](docs/building.md): building and testing all of it.
- [meaning/README.md](https://github.com/svr-net/synaptic/blob/main/meaning/README.md): how Meaning works, what it keeps, and what was measured of it.
- [CHANGELOG.md](CHANGELOG.md): what each release changed.

MIT License.
