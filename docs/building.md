# Building and testing

For people who work on Synaptic or on Meaning. To use it, a release is enough: see [Install](../README.md#install).

## Build and test

Everything is built and tested through the Dockerfile:

```
docker build --target test     -o out .   # g++, warnings are errors: the test suite (one process for each
                                          #   processor, tests/run_tests.sh), then the binary on every
                                          #   example, the checks of the website, and one that no lock
                                          #   stands in the source
docker build --target clang    -o out .   # the same suite with clang++
docker build --target sanitize -o out .   # AddressSanitizer + UndefinedBehaviorSanitizer
docker build --target tsan     -o out .   # ThreadSanitizer
docker build --target gpu      -o out .   # built with the Vulkan level of `gpu` (-DSYNAPTIC_GPU=ON) and run on
                                          #   Mesa's lavapipe (Vulkan in software): every test, the levels timed
docker build --target bench    -o out .   # recall, hops, latency; simulator speed
docker build --target cli      -o out .   # out/synaptic
docker build --target direct   -o out .   # the plain g++ command below
docker build --target native   -o out .   # every example, every program of the reference and of tests/native/:
                                          #   compiled ahead of time and compared with the interpreter
                                          #   (--build-arg SYNAPTIC_SHARD=1/2 takes part 1 of 2; so does wasm)
docker build --target native-bench -o out .  # bench/: interpreter, compiled, hand-written C++ - time and peak memory
docker build --target dist     -o out .   # the release build: the tarball for Linux x86_64 and its .sha256, made,
                                          #   then unpacked and used on another system (see Install)
docker build --target wasm     -o out .   # the programs of `native`, compiled to WebAssembly (Emscripten) and run
                                          #   by Node.js, compared with the interpreter
docker build --target grammar  -o out .   # the grammar of English in grammar/ for std:links: every entry of it found
                                          #   through the index, and sentences read by it as expected
docker build --target browser  -o out .   # the WebAssembly libraries of tests/native/exported/, called from a page
                                          #   in Chromium's headless shell
docker build --target coverage -o out .   # the lines, functions and branches of src/ and include/ that the unit
                                          #   tests, tests/cli.sh, tests/site.sh and tests/native.sh run (gcovr)
```

And of Meaning, whose engine is compiled by the compiler of the same tree (`F` is `--build-context fineweb=.cache/fineweb`, the
samples that `make fineweb-cache` downloads once):

```
docker build $F --target tools            -o out .   # the meaning executable, with its grammar and its words
docker build $F --target meaning          -o out .   # its modules, the executable, and all of it found through the one index
docker build    --target meaning-wasm     -o out .   # the page's library under Node.js
docker build $F --target quality          -o out .   # the quality gate, and its report quality.md
docker build $F --target meaning-coverage -o out .   # which lines of the engine these run: 95 of 100 at least
docker build $F --target website          -o _site . # the pages, the engine of ask.html in meaning/ and the brain of brain.html
```

Each target writes what it ran into `out/` (`test.txt`, `cli.txt`, `bench.txt`,
`native.txt`, `native_bench.txt`, `dist.txt`). A stage copies only the files it reads, so
docker makes a layer again only when they change: `native`, `wasm` and `browser` compile
the command and the library alone, without the unit tests. CI runs fifteen of the targets as
nineteen jobs on every pull request (`native` and `wasm` in two parts each, `wasm` with two releases of Emscripten), builds the website
and tests its page, and runs `coverage` after a push to `main`, as a workflow of its own (`.github/workflows/coverage.yml`), so that
neither the website nor a release waits for it. It keeps every job's layers in a
registry cache, `ghcr.io/svr-net/synaptic-cache`, which pull requests and `main` share. Without CMake the compiler alone is enough for
a `synaptic` that has everything but the reader of texts:

```
sh library/embed.sh > library.cpp
g++ -std=c++20 -O2 -DSYNAPTIC_FIRST -ffp-contract=off -Wall -Wextra -Wpedantic -Iinclude -Isrc src/*.cpp library.cpp -o synaptic -pthread
```

The first line puts the modules of the library, which are written in Synaptic (`library/`), together as text the compiler holds.

The reader (`read_into`) is a program in Synaptic, `src/reading.synaptic`. CMake and `make` first build such a `synaptic`, have it make
C++ of the reader (`synaptic emit-cpp src/reading.synaptic --part reading_program`), and compile that into the library and the `synaptic`
they give, so that a program which reads a text has the reader compiled already.

CMake build types: `Debug`, `Release`, `ASan`, `UBSan`, `ASanUBSan`, `TSan`, `Coverage`;
`-DSYNAPTIC_CXX_STANDARD=23` selects C++23.

Test coverage: `docker build --target coverage -o out .` builds the library, the command
and the unit tests with the build type `Coverage` (`-O0 --coverage`) and runs on them what
`test` and `native` run: the unit tests, `tests/cli.sh`, `tests/site.sh` and
`tests/native.sh`, whose programs are compiled with `--coverage` too (`tests/coverage_cxx.sh`), so that what they run
of `native.hpp` and of the library counts. gcovr then counts the lines, the functions and
the branches of `src/` and `include/` that ran: `out/summary.txt` has the totals,
`out/files.txt` each file, `out/missing.txt` the lines and functions no run reached,
`out/exclusions.txt` what is left out and why, `out/lines.txt` gcovr's own table. A line
that holds no code is not counted (`--exclude-noncode-lines`); a line that cannot run in
docker (a real GPU or QPU device) is marked in the source with `GCOVR_EXCL_LINE`, or
`GCOVR_EXCL_START` ... `GCOVR_EXCL_STOP`, and the reason in the same comment. Branches are
counted without the edges an exception takes, and are measured, not held to a floor. The CI
job `coverage` (after a push to `main`, not on pull requests) fails when one of these runs failed (`tests/coverage_runs.sh`), or when the
lines or the functions covered, in percent, fall below `tests/coverage-floor.txt` (`tests/coverage_floor.sh`): the floor is what was last measured,
rounded down to a tenth, and is raised as tests are added, up to 100. The target took 37
minutes on 4 processors that other builds shared (the unit tests, the longest run, 31; the
other runs beside them); `--build-arg SYNAPTIC_TIMEOUT=<seconds>` sets how long one program
may run there (3600 s by default).

Every pull request runs those fifteen targets as its checks (`.github/workflows/ci.yml`). A version is released when its
number changes on `main`, those checks pass and the published website passes its test: the tag `v<version>` and a release whose
notes are that version's section of [CHANGELOG.md](../CHANGELOG.md), and which carries the
tarball and the checksum that `dist` made in the same run, and the report of `quality` (`.github/release.sh`). The
release is made as a draft, given the three files and then published, because a published
release of this repository takes no more files.

## How it is built

```
source -> lexer -> parser -> checker -+-> high-level IR -> route plans + scheduled quantum blocks -> interpreter
files     (syntax tree)      (types, spaces, effects,  |                                              (actors)
                              qubits, messages)        +-> typed C++20 -> the system's C++ compiler -> native executable
                                                           (synaptic build)                           + runtime library
```

`synaptic build` does not emit machine code itself: it writes one C++ translation unit
with static types and hands it to the C++ compiler at `-O2` (with `-ffp-contract=off`, so
each step of a Float rounds as in the interpreter). The executable carries
the parts of the runtime the program uses and the source lines a run-time error can point at.

| Part | Files |
|---|---|
| the router of the index: spheres within spheres | `src/router.hpp`, `src/router.cpp` |
| manifold math, conformal field, EC-HNSW index (with tags, caps, the graph walk and batches) | `include/synaptic/geometry.hpp`, `src/geometry.cpp` |
| the links of many entries made together, in steps | `src/link_all.hpp`, `src/link_all.cpp`, `src/steps.hpp` |
| the file of a saved space (records with CRC-32, appended to), and of a part of one | `include/synaptic/space_file.hpp`, `src/space_file.cpp` |
| virtual actor runtime | `include/synaptic/actor.hpp`, `src/actor.cpp` |
| simulators, gates and modifiers, timing, noise, kernels, OpenQASM 3 export | `include/synaptic/quantum.hpp`, `src/quantum.cpp` |
| lexer, parser and formatter, checker | `include/synaptic/ast.hpp`, `src/lexer.cpp`, `src/parser.cpp`, `src/typecheck.cpp` |
| intermediate form: route plans, quantum blocks, the schedule | `src/ir.hpp`, `src/ir.cpp` |
| interpreter and the engine's actors | `include/synaptic/engine.hpp`, `src/engine.cpp` |
| ahead-of-time compiler: C++ generation and what generated code calls | `src/codegen.hpp`, `src/codegen.cpp`, `include/synaptic/native.hpp` |
| the answers a `kept def` keeps | `include/synaptic/kept.hpp` |
| the files of a link grammar read into tables, for `std:links` | `include/synaptic/links.hpp`, `src/links.cpp` |
| typed binary records (`pack`, `unpack`) | `src/pack.hpp`, `src/pack.cpp` |
| the library, written in Synaptic: `std:list`, `std:text`, `std:map`, `std:set`, `std:num`, `std:time`, `std:hash`, `std:sign`, `std:deflate`, `std:json`, `std:files`, `std:index`, `std:igl`, `std:grammar`, `std:links`, `std:reading` and its parts, `std:writing` | `library/`, a file each; `library/embed.sh` puts them into the compiler |
| the reader of texts, compiled with the language, and what it reads English by | `src/reading.synaptic`; `grammar/en.grammar`, `grammar/en.words` |
| fused math kernels: the description every backend reads (C), the CPU loops, the registry of backends and the chains `gpu` and `qpu` | `include/synaptic/math.h`, `include/synaptic/math.hpp`, `src/math.cpp` |
| the levels of the chains: the GPU simulated on the CPU, the engine's Vulkan GPU and its compute shader (`-DSYNAPTIC_GPU=ON`), the QPU's circuit simulated on a level of `gpu` | `src/math_levels.hpp`, `src/math_gpu.cpp`, `src/math_vulkan.cpp`, `src/math_gpu.comp`, `src/math_qpu.cpp` |
| elliptic conformal geometric algebra on the kernels (`ga_` built-ins) | `include/synaptic/ecga.hpp`, `src/ecga.cpp`; objects, relations, maps, grades, inverses, exp and log in `include/synaptic/ecga_ops.hpp`, `src/ecga_ops.cpp` |
| the planner that makes one kernel of an expression on vectors (interpreter and C++ back end) | `src/fuse.hpp` |
| spin-wait, the signal threads spin on | `include/synaptic/common.hpp`, `src/common.cpp` |
| the pool of threads that runs a loop shared out (`par_collect`, `par_fold`, `par_for`) | `include/synaptic/kernel.hpp`, `src/kernel.cpp` |
| plugins (metrics, embeddings, quantum backends) and the C ABI | `include/synaptic/interop.hpp`, `src/interop.cpp` |
| command line | `src/main.cpp` |

At run time a space is two actors - `SpaceCoordinator` (the field and the names) and
`LayerRouter` (the index) - each entity is an `Entity` actor, searches are run by the
`LayerRouter`, and all quantum instructions go to one `QuantumExecutor`. No state is
shared between actors; see [docs/concurrency.md](concurrency.md).
