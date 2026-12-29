# What was measured

Every number Conforma states about its speed, its memory and its tests is on this page, and only here. The website
shows a part of it.

On the machine this was developed on, through the Docker targets above (one run; times
move by some per cent from run to run):

| What | Result |
|---|---|
| test suite, g++ / clang++ / ASan+UBSan / TSan | 803 of 803 tests pass with g++ (4.4.0); the other three builds run them for every pull request |
| command-line checks (`tests/cli.sh`) | 150 of 150 pass (4.4.0) |
| compiled programs against the interpreter (`tests/native.sh`) | 205 programs (4.4.0): the same standard output, standard error and exit status |
| the same programs compiled to WebAssembly (`docker build --target wasm`) | 198 programs (4.4.0) under Node.js 18.19.1, built with Emscripten 3.1.6: the same standard output, standard error and exit status; seven left out, which set `threads: N` (a WebAssembly program has no pool of threads) |
| a WebAssembly library in a browser (`docker build --target browser`) | the four libraries of `tests/native/exported/` (4.4.0), built with `--target wasm --lib` and called from a page in Chromium 156 (the headless shell of Debian 13), two on its WebGPU and one in workers with files the browser keeps: the page shows the lines each program's expected file holds |
| math backends `gpu` and `qpu` (`docker build --target gpu`, Mesa's lavapipe) | the Vulkan level and the GPU simulated on the CPU give the CPU's digits bit for bit on 25 kernels; the simulated QPU's levels give the same digits as each other, the CPU's for `norm` and `distances`, at most 2.3 x 2^-52 of the product of the lengths away for `dot`, `matvec`, `dots`; a dot of 2^20 items takes 0.83 ms on `cpu`, 5.2 ms on the GPU simulated on the CPU, 21.9 ms on lavapipe (a software device on the same CPU) |
| `par_fold` compiled, the sum of the squares of 0 .. 10^8 over `range(0, n)` (4 cores, shared) | 44.0 ms on one thread, 18.6 ms on four, the plain loop `for i in 0 .. n` 36.1 ms, best of three, the same value; peak resident memory 6.8 MiB, against 1,031 MiB when the list `range(0, n)` is made and folded |
| `par_collect` compiled, one thread against four (4 cores) | the Collatz steps of 1 to 3,000,000: 876 ms with `threads: 1`, 254 ms with `threads: 4` (3.4x), best of three, the same output |
| `read_links` of `std:links` compiled: 100 KB of web text (18,575 words and marks) by the Link Grammar project's English dictionary (4 cores, shared) | 2.1 to 3.3 s on one thread, 0.9 to 1.1 s on four, three runs each, the same linkages; loading the compiled dictionary and making its reader takes 0.5 s before that |
| release build (`docker build --target dist`) | the tarball unpacked on Debian 13: 53 of 53 checks with no compiler there; 7 of 7 examples built with its g++ 14.2.0 print what is expected, and a sentence is read by the grammar that comes with it; with Emscripten 3.1.6 on Ubuntu 24.04 its WebAssembly runtime is made, and a program and a library are built with it (4.4.0); 29 of 29 checks of the release script |

`docker build --target native-bench`: each program of `bench/` run by the interpreter, as
a compiled executable, and as the same program written by hand in C++ (`g++ -O2`). Best
of three runs, wall-clock time of the whole process; peak resident memory.

| Program | Interpreter | Compiled | Hand-written C++ | Compiled against interpreter | Compiled against hand-written | Peak memory: interpreter / compiled / hand-written |
|---|---|---|---|---|---|---|
| `fib` - recursion, fib(35) | 9,882 ms | 35 ms | 17 ms | 282x | 2.06x | 6.3 / 4.3 / 1.6 MiB |
| `loops` - arithmetic in nested loops | 7,572 ms | 160 ms | 156 ms | 47x | 1.03x | 6.7 / 4.4 / 2.0 MiB |
| `lists` - 300,000 items appended, changed, summed | 1,154 ms | 10 ms | 8 ms | 115x | 1.25x | 116.1 / 8.0 / 7.1 MiB |
| `maps` - 400,000 inserts, 800,000 lookups, erases, a word count | 1,474 ms | 101 ms | 116 ms | 15x | 0.87x | 278.0 / 14.6 / 24.5 MiB |
| `records` - 400,000 enum values matched ten times, struct fields changed in place | 6,999 ms | 32 ms | 29 ms | 219x | 1.10x | 639.6 / 20.0 / 19.1 MiB |
| `inout` - a list of 100,000 changed through `inout`, 5,000 calls | 58 ms | 2 ms | 2 ms | 29x | 1.00x | 43.0 / 5.1 / 4.2 MiB |
| `byvalue` - the same work without `inout`: a new list each call | 14,831 ms | 121 ms | 109 ms | 123x | 1.11x | 55.3 / 5.9 / 5.2 MiB |
| `scan` - a 32 MiB file read 64 KiB at a time: bytes, lines, FNV-1a | 8,468 ms | 60 ms | 55 ms | 141x | 1.09x | 6.9 / 4.5 / 3.7 MiB |
| `vectors` - a map of four operations and a dot over a million items, 100 times (fused kernels) | 1,284 ms | 384 ms | 254 ms | 3.3x | 1.51x | 52.2 / 34.6 / 26.2 MiB |
| `hello` - start and stop | 2 ms | 1 ms | 1 ms | - | - | 6.1 / 4.3 / 1.5 MiB |

`vectors` before the fused kernels (the tree of `88779fc`, the same machine, the same
program): 2,538 ms interpreted and 4,778 ms compiled, 82.0 / 88.7 MiB. The compiled program
made a list for each operation, through the boxed operators of the runtime.

The compiled `scan` on files of growing size - the memory does not grow with the file:

| File | Time | Peak memory |
|---|---|---|
| 32 MiB | 56 ms | 4.4 MiB |
| 256 MiB | 431 ms | 4.4 MiB |
| 1 GiB | 1,645 ms | 4.4 MiB |

`docker build --target bench`:

| What | Result |
|---|---|
| EC-HNSW, 20,000 points, 32 dimensions, k = 10, elliptic | recall@10 0.9324; 330.1 us per query against 2,272 us for the exact scan; 71.84 node expansions per query |
| the same, spherical | recall@10 0.9624; 349.6 us per query against 2,377 us; 71.28 node expansions per query |
| search through the language and the actors, 3,000 points, 200 queries | recall@10 of 1 |
| statevector simulator, 8 / 12 / 16 / 20 qubits | 587,015 / 46,750 / 3,518 / 193 gates per second |
| density-matrix simulator, 4 / 6 / 8 / 10 qubits | 390,027 / 26,616 / 2,009 / 102 gates per second |
| swap-test kernel, vectors of dimension 8 / 32 / 128 | 29.9 / 483.8 / 14,375.1 us each; value equal to cos^2 to six digits |

Not measured: the throughput of the actor runtime before and after it lost its locks.

## Linking entries, and what a search finds

With 4.4.0, on 4 threads, `M: 16`, `ef_construction: 200`: the points in groups the middle of five runs, the spheres and the 20,000 points of 16 numbers
the middle of three, the others one run. Found is the share of the 10 truly nearest, checked
against a look at every entry, over 200 to 1,000 places asked for.

| Entries | Put in and linked | Found, `ef_search: 64` | Found, `ef_search: 200` |
|---|---|---|---|
| 192,376 points of 16 numbers that lie in groups, as names of things do; places near one of them | 636 ms | 98.8% | 99.7% |
| the same; places between two of them | 636 ms | 89.4% | 95.8% |
| 34,243 spheres of the same space; places near one of them | 120 ms | 99.3% | 100% |
| the same; places between two of them | 120 ms | 80.8% | 92.3% |
| 20,000 points spread evenly, of 3 numbers | 51 ms | 100% | 100% |
| 20,000 points spread evenly, of 16 numbers | 488 ms | 99.9% | 100% |
| 20,000 points spread evenly, of 64 numbers | 2,390 ms | 75.1% | 97.1% |
| 200,000 points spread evenly, of 16 numbers | 9,437 ms | 99.6% | 100% |

Points spread evenly in many dimensions are the hard case for any such index: nearly all are about as far from a place as each
other. One search took 0.04 to 0.14 ms with `ef_search: 64`.

In WebAssembly, on one thread (4.5.0, under Node.js 18, 130,000 points of 16 numbers, the 40 nearest): a first `nearest` that has all links
made takes 5.2 s. With [`link_for`](language.md#links-made-a-little-at-a-time) before it the first takes 11 to 12 ms and each after it 4.9 to 5.3 ms, as it compares every
entry; all links are there after 254 to 261 steps of 20 ms, the longest 34 ms, 5.3 to 5.4 s in all, and a `nearest` along them takes 0.24 to 0.25 ms.

## Putting things in by name

`put`, `link` and the questions, compiled, on 4 threads, in spaces with no settings (`space Zoo;`: 16 numbers for each place,
`M: 16`, `ef_construction: 200`), the least and the most of three runs on the build after 4.5.0. The 100,000 names are of the kind "red house 12".

| What | Time |
|---|---|
| 100,000 names, one call of `put` | 103 to 170 ms |
| the first `nearest` after it, which makes the links between near neighbours | 1,017 to 1,438 ms |
| each `nearest` after that, the 5 most like a name | 0.07 to 0.11 ms |
| 10,000 names in 100 groups, a call for each group | 32 to 56 ms |
| 10,000 times `over` | 29 to 43 ms |
| 100 times `under`, 100 names each | 2.2 to 3.3 ms |
| 10,000 times `link` | 20 to 34 ms |
| 100 names, each in the one before | 4.6 to 4.8 ms |
| 5,000 groups with one name in each, 10,000 calls | 2,087 to 2,498 ms |

The last row is the slow case: a new group looks for room among all the groups that stand beside it. How many of the truly nearest are found is measured under
"Linking entries, and what a search finds"; for those 100,000 names, asked for the 10 nearest to 200 of them, it was 99.3%.

## Placing entries, edges, and a limit on memory

From the notes of 3.6.0, before entries were linked together: compiled, on 4 threads, in spaces of 16 dimensions, the middle of three runs.

| What | Time |
|---|---|
| 100,000 points, each fitted into one of 400 spheres (`fit_caps`, a channel for each grade) | 1.0 s |
| 300,000 edges between the points (`insert_edges`) | 0.34 s |

`memory: N`: 1,000,000 points of 16 numbers and 5,000,000 edges, in batches of 10,000 points and 100,000 edges, by a C++ program against the library.

| Limit | Peak resident memory | Points | Edges | 10,000 `edges_out` | 1,000 searches |
|---|---|---|---|---|---|
| none | 659 MB | 45.4 s | 1.8 s | 16 ms | 85 ms |
| 256 MiB | 414 MB | 48.8 s | 32.5 s | 1,786 ms | 12,559 ms |
| 128 MiB | 281 MB | 98.8 s | 35.4 s | 2,807 ms | 17,372 ms |

Release 1.3.0. A search pays for each span it reads back, so a limit suits filling a space more than searching it.
Points now go in one after another when there is a limit, no longer on several threads: 20,000 points of 16 numbers took 2.4 s before and take 10.0 s in 4.4.0, one run each.

## The actor store's write-ahead log

Three runs each: one actor answering 10^6 asks one after another, and 64 actors told 10^6 messages on 4 threads.

| Store | One actor, 10^6 asks | 64 actors, 10^6 messages |
|---|---|---|
| no store | 327-344 ms | 818-1876 ms |
| `durability: "none"` | 311-504 ms | 627-1064 ms |
| `durability: "flush"` (the default) | 1135-1271 ms (0.79-0.88 million messages a second) | 2199-3212 ms |
| `durability: "sync"` | 20000 asks in 2738-2951 ms (6800-7300 a second, an fdatasync each) | 10^5 messages in 7632-10536 ms (9500-13100 a second, records sharing fdatasyncs) |

Opening the store of a process killed after 10^6 messages takes 68-86 ms with the default `log_bytes` of 64 MiB and 11-16 ms with 1 MiB. Not measured: `"sync"` on a real disk.

## ParMap

Three runs each, the range of the three, nanoseconds per operation, the machine busy with other builds.

| 10^6 Int keys | One thread | `par_for` on four threads (wall time over all) |
|---|---|---|
| put, scattered order | 683 to 724 | 1,253 to 1,549 |
| get, in that order | 684 to 768 | 610 to 751 |
| get, ascending order | 165 to 187 | 154 to 189 |
| put, ascending order | 157 to 189 | 608 to 661 (each put copies a chunk) |
| a `Map` in the same runs | put 75 to 101, get 38 to 66 |  |

A box of 100 x 100 in a grid of 10^6 points takes 2.8 ms by `within` in Z order, 11.7 ms in the order of the keys, 67 to 82 ms by a walk over every point. An entry of a `ParMap<Int, Int>` takes 88 bytes, 170 with one index.
