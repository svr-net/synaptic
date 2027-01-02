# Handover: how to continue the work

`CLAUDE.md` holds the rules that do not change, with the owner's instructions; this file holds the state. Every pull request that
finishes an item brings "Where the work stands" and "What comes next" up to date in the same pull request, and keeps this file
short: what was done before is in `CHANGELOG.md`, `docs/`, `meaning/docs/` and the git history.

## In one minute

1. Read `CLAUDE.md`, `README.md`, `meaning/README.md` and `docs/limits.md` (what is missing).
2. Run `git log --first-parent --oneline -8 origin/main` and read `CHANGELOG.md` under `## Unreleased` and the latest version: that is
   what is really done.
3. Build and test only with `docker build` and the targets of the one `Dockerfile`; its first lines say what each is for.

## Where the work stands

- This repository held an engine in C++ until December 2026 (tag v0.55; its files are in the history). Then the two repositories that
  took its place were joined here with their histories: svr-net/conforma, the language, to release 6.1.1 and its pull request 131, and
  svr-net/meaning, the program that reads text, to release 13.0.1. Nothing is changed there any more (the owner archives both, and
  svr-net/store, svr-net/compute and svr-net/knowledge, parts of the engine that was here before); their releases can still be downloaded. Numbers of pull requests in older commits and documents are those of
  the repository they were made in.
- Both have one version from 14.0.0 on, above either's last, and the language is called Synaptic, which was Conforma until then. 14.0.0
  was released on 31 December 2026, from pull request 111; 14.1.0, with IGL, 14.1.1, which is faster, 14.2.0, with which
  Meaning reads logs and lists, 14.2.1, with which a question to a large store takes a third less time, 14.3.0, with which
  answers are written as sentences, 14.4.0, whose download has `meaning` in it too, 14.5.0, with
  which a whole question can be asked, 14.6.0, which checks its answers and takes questions of several steps, 14.7.0, which also finds what is said in other words and whose
  index is made of spheres within spheres, 14.8.0, which finds the grammar of text that nests,
  and 14.9.0, which works out what no text says and has a brain on the website to talk to, come after it.
- The website is made by `site/build.synaptic` of the sources in `site/pages/`, in the style of the pages this repository had before: The Model, The
  Engine, The Language and `ask.html`, Meaning's page. `tests/site.sh` checks the pages it makes, `meaning/tests/page_test.mjs` the running
  engine.
- Reading a text is a call of the language, `read_into(S, path)`. The reader is the library's `std:reading` and its parts
  (`library/reading*.synaptic`), which Meaning uses too. `src/reading.synaptic` is the program around it that is compiled when the language
  is built (`synaptic_first` makes C++ of it) and joins a program that reads (`Impl::join_reader` in `src/engine.cpp`).
- IGL, the intermediate grammar language, is `std:igl` (`library/igl.synaptic`, and `library/igl.run.synaptic`, which the modules it makes run
  on). It reads lines by grammars that are given to it, or that `igl_build` (`library/igl.build.synaptic`) finds in a sample
  of lines. It finds fields, fields within them, records of several lines, and records within records. `IglStream` finds a
  grammar in a text as it comes and lets it grow. Meaning reads a source that is lines of a form by it
  (`meaning/src/engine/lines.synaptic`). Pairs within pairs, as in JSON, are found by `library/igl.nest.synaptic`, and what both it and
  the builder count bits by is `library/igl.bits.synaptic`. Over several lines (from 14.9.0 on) the items are records, `records from start`, and `line_after` reads what
  stands between two of them. Left to do: what stands around those items, tags with names, and more than some 14 deep (the
  interpreter stops at 200 calls, so IGL at 64). Classes of words in prose were spoken of with the owner and are not built.

- Facts are written as sentences by `std:writing` (`library/writing.synaptic`): the nouns are tried in the ways they can stand, and the first sentence
  that reads as its facts is taken. The words it needs are roles and lists of the grammar (`=word:was`, `=past-helpers`, `=an-before`).
  `meaning/src/engine/wording.synaptic` chooses which facts of an answer are written. Left to do: "the" or "a" is not known from a
  fact, and the sentences do not refer to each other.
- A whole question, `meaning ask "Who discovered radium?"`, is read by `std:reading.questions` (`library/reading.questions.synaptic`), and the facts that
  fit it are chosen by `meaning/src/engine/fitting.synaptic`: each place of the texts is weighed by how much of the question is said there and near it.
  `Files.gather_fitting` in `asking.synaptic` brings what that needs from a store with sections. Whether those facts answer it is found by `solving.synaptic`: the question's facts are solved together, with what each
  noun of it may stand for, so a question of several steps is answered too, and where nothing solves it the answer says so. `Files.gather_steps` brings what
  each step needs, a person's other names too (`Files.gather_same`). `Run.otherwise` finds what a text says by a noun or of one's kind. `grammar/en.grammar` was
  changed through the space it is loaded into: a definition (`d:1007`) has its lane and its table as `links_compile` makes them of the formula. Left to do: counting, comparing and choosing ("the first"); what the reader missed in a text no question finds.
- What a word means is a tag of it in `grammar/en.words`, a code of WordNet's tree (`means:`, `may-mean:`; `senses_of`). `world.synaptic` places each stem by
  it (`stem_at`), and `stems_near` asks the space for the nearest. `ask` and `find` use it only where the question's own words find nothing: `Puzzle.near` and
  `Run.nearly` for a question in words, `Run.found_near` for `find`, `alike` for a noun no text has. Left to do: a noun of a question that some text has is not
  widened, nor is a word to one of a wider meaning ("build" to "create"); and the limits and weights by which facts are chosen for a question (`PLACES`, `LEAST`,
  `WITHIN`, `TRIED`, `NARROW` and those beside them) are numbers chosen by hand, which the owner wants worked out from the data.

- A Brain, `site/pages/brain.html`, is Meaning's engine as one talks to it. What no text says is worked out by `std:chains` (`library/chains.synaptic`), which
  any program can use over a space or over links of its own; `meaning/src/engine/working.synaptic` gives it the facts as links (`Run.solve_worked` asks for it
  from `solving.synaptic`, only for `think`). The drawing's places come from `nerves.synaptic`. `Program.one` takes all texts
  for one. Left to do: a branch with sections is not worked over; nothing is concluded of a figure or a date; a way is one chain of facts, not two that have to
  hold together; `conclude_all` tries a thing again for each link that a chain can begin with from it, which uses up steps (tried once, it came to two more
  conclusions in 13,089 facts, both of little worth, so it stays as it is); "I" and "you" are no names.

- The levels of a space's index are spheres within spheres (`src/router.hpp`); `judge` in `src/geometry.cpp` finds out for each grade and each tag
  that many things have whether a search goes to the end by them or on along the links between near neighbours. With a memory limit, or a
  metric of the program's own, it always does the second. `OwnWays` are the spheres and links of one tag, and `search_short` compares positions in
  sixteen bits. Tried and not kept: choosing by sphere in advance, and letting each search choose freely, which found less.

## What comes next

- A space that keeps what was read into it in parts that are written once, so that Meaning's own file format can go; then Meaning's
  questions as the calls every space has. Both were proposed to the owner with `read_into`, and neither is ordered yet. What is not
  measured: whether such a file stays as small as Meaning's.
- What the language does not do yet is in `docs/limits.md`.

## How the work is done

- **Branch and pull request.** Work on the branch your session is told to use, never on `main`, no force push. One pull request for a
  finished item, when the owner asks for it; its body says what changes, every existing test whose expectation changed and why, and what
  was measured. Merge with a merge commit when every check is green:

      gh api "repos/svr-net/synaptic/commits/<sha>/check-runs?per_page=100" --jq '.check_runs[] | "\(.name) \(.status) \(.conclusion)"'
      gh api -X PUT repos/svr-net/synaptic/pulls/<n>/merge -f merge_method=merge -f sha=<sha>

- **Checks.** On every pull request `.github/workflows/ci.yml` runs every target that checks something but `coverage`, builds the
  website and tests its page. On `main` it also publishes the website, tests the published page, and then makes the release if the version
  is new. `coverage` takes an hour or more, so it is a workflow of its own (`coverage.yml`), for which neither website nor release waits.
- **Pages.** The source of the repository's Pages has to be "GitHub Actions" (Settings, Pages); before 14.0.0 it was the folder `docs/` of
  `main`. Only the owner can set it, and switched Pages on on 31 December 2026. With another source the job `deploy` fails and no
  release is made.
- **Releases.** `.github/release.sh` releases the version of `include/synaptic/common.hpp`; `CMakeLists.txt` and
  `meaning/src/engine/program.synaptic` have to say the same, and `CHANGELOG.md` has to have its section, which is the release's notes.
  The version is also in `site/pages/releases.html`, in `meaning/README.md` and in Meaning's tests; the pages take it from `common.hpp`. A release carries the tarball for Linux,
  its checksum and the quality report. It is made as a draft and published when it holds them, because a published release here takes no
  more files.
- **Docker.** One build at a time unless the machine has processors to spare. When the disk runs short, `docker builder prune -f --filter
  until=24h` drops only what no recent build used. Each stage installs only what it uses, below the sources. The stages that compile the
  compiler run `ccache` in a cache mount, so a changed file recompiles only what it changes.

## The machine (cloud session)

- If `docker info` fails, start the daemon: `(nohup setsid dockerd > dockerd.log 2>&1 &)`, and ask again until it answers.
- Docker Hub answers 429 there. Images come from `mirror.gcr.io`, pinned by digest, as the `Dockerfile` does.
- A foreground command is cut off after 10 minutes: run a long build in the background and read its log when it ends.
- Only `gh api` (REST) works for GitHub; `gh pr ...` does not.
- A binary exported with `docker build --target cli -o out .` runs on the host for `run`, `check`, `fmt`, `emit-cpp` and `lib`; `build`
  does not, as the runtime library is not installed there. `docker build --target tools -o out .` gives Meaning's executable with its
  grammar and its words.

## The owner's words to earlier sessions

Those that `CLAUDE.md` does not have, in the order they were given.

- "In parallel in the svr-net/conforma repo fevelop prototype based on attached" (a
  specification of a language of conformal spaces, virtual actors and quantum kernels, kept
  as it was given in `docs/specification.md`; what was built from it is described in
  `README.md` and `docs/`).
- "Is it possible to accelerate full implementation" - answered with: parallel workers on
  independent pieces, fewer local checks, a pull request merged on green per finished
  item. The owner answered "Go ahead".
- "Do you need to run all checks every single time you change something." - answered
  with the check policy in `CLAUDE.md`: two targets locally before a push, all of them on the
  pull request.
- "Any math goes to optimised fused kernels with Injectable CPU, GPU and QPU backends";
  "Optimise fused kernels by using vector enroll and matrix tailing and make fuused kernels
  shearable across backends" (pull request 38).
- "When QPU backend is not available fallback on GPU simulated QPU and further if GPU
  backend is not available fallback to CPU simulated GPU" (pull request 40).
- "Extend test coverage to 100%" (started, then paused by the next instruction; given
  again, twice, after release 0.7.0 and resumed).
- "btw I presume we have elliptic conformal geometric algebra math in the fused kernels as
  well"; "Did I instruct you that all math goes to fused kernel? Can we accelerate work
  please!" (pull request 41).
- "After release focus solely hot to utilise full functionality of ecga with all grades and
  conformal mappings on multiple dimensions in order to have the best accurate and
  performing programmatic language code." Then: "I meant hnsw functionality surrounded and
  supported with all extra features should make this programmatic language universal basis
  for writing meaning extraction and reasoning performing engines." And: "Yes the conforma
  programmatic language will be back bone to svr-net/meaning and svr-net/synaptic engines.
  First complete svr-net/conforma development so we can continue with the rest." - read
  together as: Conforma is the backbone of the owner's engines `svr-net/meaning` and
  `svr-net/synaptic`, and Conforma is completed first. After release 0.5.0 that means,
  first, the spaces' EC-HNSW index with everything a meaning-extraction and reasoning engine
  builds on (persistence that just loads and runs, filtered search, concept spheres as
  entries with containment and overlap, graph walks, batches without locks), supported by
  the elliptic conformal geometric algebra in full (every grade and involution, inverses,
  exp and log, conformal objects and their relations, every conformal map, in every
  dimension the kernels allow, as fast and as accurate as the kernels can be made); then the
  rest of "What comes next".
- After release 0.6.0, on the plan: "COTRECTIONS: It will be parallel multidirectional map
  and set. No more .synprog as Conforma has it's own binary format." - read as: (1) the
  container item is not a map and a set ordered by their keys but a parallel
  multidirectional map and set: shared by the threads of a parallel loop and by actors
  without a lock (compare-exchange only, readers never wait), and reached from every side:
  by key and by value, by any field of a struct kept in it (more than one index on one
  collection), walked either way in each index (ascending and descending, ranges between
  two keys), and by keys of several coordinates (a range box on any of them); (2) the
  meaning engine does not keep `.synprog`: what it stores is written in Conforma's own
  binary format (`pack` / `unpack` records, the CRC-32 record files of spaces and actor
  stores), so writing `.synprog` from Conforma is dropped from the list. The owner gave
  the meaning engine's own rule as "Meaning is not only one ordered direction it is
  multivectorised multidirectional multidimensional", which this reading follows.
- After release 0.8.0, on the multidirectional walks of ParMap and the EC-HNSW index: "The
  multidirectional walks could start from anywhere into either direction. I have imagined
  conforma ec-hnsw to go further and provide multilevel grade level "skip list like" router
  channels." Asked what a grade level is and what a walk goes along, the owner chose:
  "One level per object grade" - points (grade 1), point pairs (grade 2), circles and lines
  (grade 3), spheres and planes (grade 4) each get a router channel of their own; channels
  are linked where objects meet (a point on a circle, a point inside a sphere); inside each
  channel the skip-list express lanes are chosen deterministically, not by a random seed -
  and "Across levels and grades" - from any entry a walk moves up or down the levels
  (coarser or finer), across to other grades through the objects the entry meets, and
  sideways along its own level. It was built in release 0.9.0.

## The code in one page

    source -> lexer -> parser -> checker -+-> IR -> interpreter (actors)
                                          +-> typed C++20 -> the C++ compiler -> executable

- `src/parser.cpp`: parser and formatter, the `Namer` that gives module-private names
  (`name$<file index>`; `plain_name()` for display), `copy_*` helpers for the syntax tree.
- `src/typecheck.cpp`: the checker; makes the copies of patterns; fills types in.
- `src/ir.cpp`, `src/engine.cpp`: the IR and the interpreter. `src/codegen.cpp`,
  `include/synaptic/native.hpp`: generated C++ and what it calls. A new construct is
  added to both back ends and compared by the `native` target.
- What a compiled program carries (`native::Program`): the parts of the runtime it uses, its
  declarations and the source lines an error can be at.
  - A part (`native::spaces`, `qubits`, `algebra`, `grammars`, `links`, `reading` in `engine.cpp`) sets
    the pointers of `native::Parts` to its operations; nothing else in the runtime names
    them, so the linker (`--gc-sections`) leaves the code of a part out of a program that
    does not list it. `Generator::parts_used` finds the parts from the built-ins and the
    declarations. The interpreter has every part. A new group of built-ins that is large and
    that few programs use is a new part; what the rest of the engine calls directly is in
    every program.
  - `src/declared.cpp` writes the settings, spaces, gates, calibrations and actors' options
    as bytes and reads them back when the program starts. A new field of those declarations
    that the runtime reads is written there too.
  - `Generator::span` notes each line that it writes into the code; the others are left empty.
- `include/synaptic/map.hpp`: `OrderedMap` (the language's maps), `NameTable` (names and their
  labels: a space's directory, the tags), both on `SlotTable`, and `ShortList`, the lists an
  index keeps for each entry.
- `library/`: the library, a Synaptic file for each module, which `library/embed.sh` puts into the compiler. A module with a dot in its name is
  a part of another (`is_part`): it is not listed and needs no entry in the reference.
  `src/actor.cpp`: the actor runtime.
- Tests: `tests/test_*.cpp` (`TEST(group, name)`, `CHECK`, `CHECK_EQ`, `CHECK_MSG`,
  `CHECK_REJECTS(source, "E0311")`, `CHECK_ACCEPTS(source)`, `formatted(source)`; engine
  tests print through a `Sink`), `tests/cli.sh`, `tests/native.sh` with `tests/native/`
  (`name.synaptic` and `name.expected`: standard output, standard error, a line `exit N`).
  Every ```synaptic block in `docs/language.md` is run by the tests, and compared with
  the block after the word `prints` when there is one.
- The counts table in `docs/measured.md` is filled from the final logs of `test`
  and `native`.
