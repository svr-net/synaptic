# Rules for working on Conforma

Read `HANDOVER.md` first: it says what the owner asked for, where the work stands and
what comes next. These are the rules that do not change.

## From the owner (verbatim)

- "Use docker build"
- "No mutex no locks. Only spin-wait and compare-exchange."
- "Conforma should address the issues the meaning engine facing now not to enforce them.
  The idea is to develop programming language to provide basis to build on it. Address
  Conforma limitations to become modern non-scrpting  programming language with native
  aot capabilities."
- "Open PR and merge it on green. Start making releases at some point."
- "Just to present the idea about what  Conforma would become like adaptive operating space
  for given grammar on one side and operating system on the other side with both firm
  defined rules of engagement, so Confirma provides the most optimum space for meaning
  programs." (A direction, not a task: a grammar is held as a space, `std:links` the first;
  the runtime meets the machine on the other side; and each side keeps to the border below.)
- "Can we make conforma more compact now that we know more about space it operates and fused
  kernels required. As well make pages more compact." (settled as: a compiled program is linked
  with the parts of the runtime it uses, and a space and a map keep the same in less memory; the
  website says the same in fewer words, a program beside what it prints, details left to the
  reference)
- "consolidate the menu / tabs better and use page spaces more intuitive / inteligent" (settled
  as: the website has one menu, at the side: its pages in five groups, the open page's sections
  under it; what a program prints stands beside it where both fit, else under it)
- "Go ahead with no-copy function values in Conforma" (settled as: a function that stays where it
  was made is lent the variables it reads, one that goes on living takes them along and copies
  only what is read again; what a function sees is as it was when the function was made)
- "How Graph-level pattern matching could help here?", then "Go ahead" (settled as: a pattern of
  edges, `match (a) -[tags]->{1, 3} (b) in S`, asked of a space in one message: for each entry
  it can end at the way with the fewest edges, tags and entries given by name or by what lies
  in an entry; about as high as a question in SQL, and no higher: no rules that make edges)
- "Make sure there is no redundancy in the EC-HNSW and if need to consolidate in order to avoid
  it" (settled as: a space that no question searches by nearness need not keep the graph of
  neighbours, `M: 0`; what lies in what, the tags, the edges and their patterns are the same
  without it. This was the session's reading, not the owner's, and it was wrong: see below)
- "So meaning should pass knowledge storage references required by conforma to provide effective
  focused EC-HNSW walks" (settled as: a map's keys have numbers, `place_of` and `key_at`, so a
  program names an entry of a space by the number of its own record, and what a walk comes to
  is that record, with no list between)
- "Create our own link-grammar from Oxford English grammar as basis" (settled as: `grammar/`, a
  grammar of English for `std:links`: definitions of the closed classes, phrases and clauses
  written here by the analysis of that book, which is under copyright and is not copied, and the
  words of the open classes from WordNet, with what it says each verb takes; nothing is learned
  from text; no definition is written for one sentence or for one word of an open class)
- "REVIEW THE ... CONFORMA AND MAKE SURE IS WORKING AND DESCRIBED CORRECTLY IN THE SIMPLE
  UNDERSTABLE STYLE. HOW WE CAN MAKE SURE IT IS NOT MISUSED LIKE YOU ... DID????" (after `M: 0`
  had let a program run its spaces without HNSW; settled as: a space always keeps its links between
  near neighbours, `M: 0` is an error and so is a file saved without them; `conforma check` warns of a
  space nothing searches by nearness, and `--strict` fails on it; the README says in plain words what
  each part of a space is for and how to use it rightly, its programs are run by the tests, and a
  number is written in one place)
- "Make Conforma link on all processors and ... measure it. Tsrget is ms." (settled as: the entries of a
  space are linked together, on all of the program's threads, by the first call that needs the links; the
  times and how many of the truly nearest are found are in `docs/measured.md`)
- "Not sure I understand inserts and points here. Should this be internal?", "Build put and link and rewrite the examples", then "can
  we consolidate conforma into minimalistic public interfase", then "Take the older calls away as Conforma 5.0" (settled as: a space
  has nineteen calls, in `space_calls()` of `src/typecheck.cpp`, and no other: a program puts things in by name with `put` and `link`,
  takes them out with `remove`, asks with `over`, `under`, `match` and `nearest`, and keeps them with `save` and `load`; where a thing
  lies is worked out inside. A program with positions of its own says them in the same calls (`at:`, `radius:`, `between:`). A new need
  is an option of one of these calls, not a call; how the index is built and walked is not a program's to see)
- "Do not hardcode anything in the confirms or meaning. They should contain only precompiled
  templated implementations. The lists must go into git store and be referenced from there."
  (settled as: no program here holds a word of a language: the words, the endings, the numbers of
  WordNet's files and the formulas of the entries are data, not code; since the next instruction
  they are in one binary file, `grammar/en.grammar`)
- "Any file in pure text is a source. If we have binary presentations of grammars, links, suffixes,
  lists, ... why are we keeping textual source?", then "No one is going to change any of the text from
  the source ... it is supposed to be presented in binary form in ec-hnsw space and static ones would be
  part of conforma and dynamic one to be in git store", then "Any binary representation should be
  referencable by ec-hnsw it is just the place it leave" (settled as: the grammar of English is one
  binary file, a part of a space, and no text of it is kept; every link, ending, pattern, list and
  rule in it is an entry of the space it is loaded into, found by its name; the `grammar` target asks
  the space for each of them by the names in the file's own bytes, and fails when one is missing. What
  a program adds, its words and all else, is another part, loaded into the same space from wherever
  the program keeps it)
- "Try the short pause" (settled as: a thread that has waited for most of a millisecond pauses between
  looks, a millisecond at most, so that threads with nothing to do leave the processors to others; it is
  still compare-exchange and a spin-wait, with no lock and no thread that wakes another)

## What belongs in Conforma (agreed with the owner)

The border between Conforma and the programs written in it - the meaning engine
(svr-net/meaning) first among them - stays sharp.

- A change goes into Conforma only when a program that has nothing to do with meaning would
  use it, and it can be explained, shown and tested without mentioning meaning: a language
  feature, the runtime, a file format, or an operation on a space (its geometry, its index,
  how its entries meet, saving and loading it).
- Conforma knows nothing of what a program's entries stand for: no facts, kinds, relations
  ("is a", "located in"), sources or text. What follows from what the entries mean is the
  program's to work out, in Conforma.
- Its docs, tests and examples are its own programs, not meaning's.
- A need that comes from meaning is put in the pull request as the general need it is (to
  save a space where there is no file system), not as meaning's.

## Build and test

- Build and test only with `docker build` and the targets of the `Dockerfile`. No
  `docker run ... g++`, no compiler or CMake on the host. A binary exported by the `cli`
  target may be run on the host to try a program.
- While writing a change: build the `cli` target and try programs with it.
- Before pushing: the `test` target passes on the exact tree that is committed. The
  other targets (`native` among them) run on the pull request, on GitHub's machines, in
  parallel; nothing merges unless they are green. While writing a change, rebuild only what
  changed and run only the tests it touches (`test_conforma --filter=...`): the cloud
  machine has 4 processors, and a full `native` run there takes about ten minutes alone.
- The pull request runs all eleven targets (`test`, `native`, `clang`, `sanitize`, `tsan`,
  `direct`, `dist`, `wasm`, `grammar`, `browser`, `gpu`) as fifteen jobs: `native` and `wasm` in two parts
  each (`--build-arg CONFORMA_SHARD=i/2`). Nothing merges unless all are green there.
- CI keeps each job's layers in the registry cache `ghcr.io/svr-net/conforma-cache:<job>`
  (every stage, `mode=max`): a layer whose files have not changed is not made again. A
  stage copies only the files it reads; keep it that way when adding one.
- Each stage of the `Dockerfile` installs only what it uses (clang only for `clang`,
  Emscripten only for WebAssembly, Chromium's headless shell only for `browser`), and a
  tool is installed in a stage below the sources, so that a change to the sources does
  not install it again. Local builds keep docker's layer cache.
- Warnings are errors with g++ and clang++.

## Code

- No mutexes and no locks anywhere, in the runtime or in generated code.
- A feature comes with unit tests, a section in `docs/language.md` with a program that
  runs and its output after the word `prints`, a bullet under `## Unreleased` in
  `CHANGELOG.md`, and a program in `tests/native/` with its `.expected` file where it
  reaches the compiled back end. When it removes a limit, the list in `docs/limits.md`
  is edited too.
- A number (a time, a size, how many tests) is written in `docs/measured.md` and nowhere else but the
  website's page on performance, which copies it.
- Tests are never skipped, disabled or weakened. A test that locks in behaviour the
  language is moving away from is rewritten to test the new behaviour, and every such
  test is listed in the pull request with the reason.
- Comments say what the code is for, in plain words. Keep the style of the code around.

## Reporting and git

- What the owner asked for is not switched off, left out or made optional without the owner's own word
  for it, however sensible it looks. Such a change is said first, in one plain sentence, with what it
  costs either way, measured; and a "settled as" note says what the owner settled, not what the
  session chose.

- Report only what was measured; say "not verified" for anything else.
- One pull request per finished item; merge commit; never push to `main`; no force push.
- No personal names, e-mail addresses or model names in code, comments, docs, commit
  messages or pull requests, apart from the attribution lines the session itself gives.
- Nothing about the owner or the project goes into a request to an outside service.

## Facts of the language that trip people up

- `if (cond) {` needs the parentheses. `match` is the conditional expression:
  `let x = match (n) { 0 => "none", _ => "some", };`.
- An untyped list of numbers is a `Vec` of Floats: write `let ns: List<Int> = [1, 2];`.
- `self` is a reserved word. `for i in a .. b` does not include `b`.
- A call that lends (`inout`) stands alone as a statement (E0320): `sort(inout ns);` or
  `ns.sort();`.
- Functions do not see top-level variables.
- A function with type parameters is made, and checked, once for each set of types it is
  used with.
- Library modules are Conforma text in `src/stdlib.cpp` (`std:links` in `src/stdlib_links.cpp`: no
  source is to reach 10,000 lines, which gcovr cannot read), in the form `conforma fmt`
  prints; `conforma lib std:list` prints one.
