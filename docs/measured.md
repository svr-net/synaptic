# What was measured

This page holds what was measured of the language: its speed, its memory and its tests. The website shows a part of it, and
[language.md](language.md) says beside some functions what was measured of them alone. What was measured of Meaning is in
[meaning/README.md](https://github.com/svr-net/synaptic/blob/main/meaning/README.md).

On the machine this was developed on, through the targets of the Dockerfile ([building.md](building.md)), one run each where a row
does not say otherwise; times move by some per cent from run to run:

| What | Result |
|---|---|
| test suite, g++ / clang++ / ASan+UBSan / TSan | 884 of 884 tests pass with g++ (14.8.0); the other three builds run them for every pull request |
| command-line checks (`tests/cli.sh`) | 154 of 154 pass (14.8.0) |
| compiled programs against the interpreter (`tests/native.sh`) | 237 programs (14.8.0): the same standard output, standard error and exit status |
| the same programs compiled to WebAssembly (`docker build --target wasm`) | 198 programs (4.4.0) under Node.js 18.19.1, built with Emscripten 3.1.6: the same standard output, standard error and exit status; seven left out, which set `threads: N` (a WebAssembly program has no pool of threads) |
| a WebAssembly library in a browser (`docker build --target browser`) | the four libraries of `tests/native/exported/` (4.4.0), built with `--target wasm --lib` and called from a page in Chromium 156 (the headless shell of Debian 13), two on its WebGPU and one in workers with files the browser keeps: the page shows the lines each program's expected file holds |
| math backends `gpu` and `qpu` (`docker build --target gpu`, Mesa's lavapipe) | the Vulkan level and the GPU simulated on the CPU give the CPU's digits bit for bit on 25 kernels; the simulated QPU's levels give the same digits as each other, the CPU's for `norm` and `distances`, at most 2.3 x 2^-52 of the product of the lengths away for `dot`, `matvec`, `dots`; a dot of 2^20 items takes 0.83 ms on `cpu`, 5.2 ms on the GPU simulated on the CPU, 21.9 ms on lavapipe (a software device on the same CPU) |
| `par_fold` compiled, the sum of the squares of 0 .. 10^8 over `range(0, n)` (4 cores, shared) | 44.0 ms on one thread, 18.6 ms on four, the plain loop `for i in 0 .. n` 36.1 ms, best of three, the same value; peak resident memory 6.8 MiB, against 1,031 MiB when the list `range(0, n)` is made and folded |
| `par_collect` compiled, one thread against four (4 cores) | the Collatz steps of 1 to 3,000,000: 876 ms with `threads: 1`, 254 ms with `threads: 4` (3.4x), best of three, the same output |
| `read_links` of `std:links` compiled: 100 KB of web text (18,000 to 19,100 words and marks; two pieces of FineWeb-Edu, three runs each) by the grammar of English in `grammar/`, with the 92,000 stems of WordNet and first names as its words (4 cores, shared) | 1.4 to 1.7 s on one thread, 0.46 to 0.58 s on four, the same linkages; before that the grammar loads in 22 to 24 ms, the words in 33 to 36 ms, and the reader is made in 4 ms |
| the same call on one thread, version 6.0.0 against 6.1.0 (three runs each, the middle one; the machine shared) | 100 KB of ordinary web text: 1,390 ms and 1,358 ms for two pieces, then 1,216 ms and 1,201 ms, the same links; 100 KB of sentences of 40 to 120 words: 8,946 ms, then 2,228 ms; a list of 751 words without punctuation (one run): 64.3 s and 1,454 MiB, then 3.4 s and 227 MiB |
| `crc32` compiled, 10,844,165 bytes, one thread, the function of 6.1.0 against the one that looks a byte up in a table (36 runs each, in turn, the middle one) | 124.6 ms and 28.9 ms |
| a compiled program with `threads: 4` that waits for its input, on 4 processors: threads that only spin (6.1.0) against threads that pause (two runs each, in turn) | takes 3.98 to 3.99 processors, then 0.02 to 0.03; a request that several actors answer, 0.05 s after the last one, 1.5 ms and 2.2 ms (240 requests a run, the middle one), and one right after another 0.9 to 1.05 ms and 1.0 to 1.2 ms (360) |
| the same two, busy, on 4 threads | one actor answering 10^6 asks of a thread outside the pool: 2.8 s and 2.6 s (the middle of nine, 1.7 to 3.1 and 2.1 to 3.5); a program of 80 to 90 s that waits in between: no slower, with 330 s and then 196 to 213 s of processor time |
| ways through links: `match` in a space of 20,000 things and 60,000 links (3.9.0) | the 4,766 things that 12 steps reach from one: 4 ms with `match last`, 32 ms for the whole ways, most of it to write them out; one way of 12 links between two of them: 0.09 ms |
| geometric algebra on one core: a point by a point, a rotor applied to a point, the meet of two spheres (0.6.0) | 0.6, 1.0 and 0.8 microseconds at n = 3; 10, 24 and 33 at n = 10; 28, 147 and 199 at n = 12 |
| `std:deflate` compiled, 1 MiB of generated text of common English words (0.3.0) | 302,608 bytes, where zlib gives 302,107 at its default level; 195 ms to compress and 10 ms to read back |
| the same, 6 MB of web text in pieces of 20 KB read back, one thread: 14.2.0 against 14.2.1 | 43 ms and 34 ms |
| `crc32` compiled, 2,402,953 bytes in 129 pieces, one thread: 14.6.0 against the one that takes eight bytes at a time (the best of nine, twice) | 5.0 ms and 0.96 ms |
| a `JsonStream` of `std:json` compiled, 1.06 GB of JSON lines, the text of each of 600,000 records taken (4.4.0, three runs) | 8.7 to 11.5 s, in less than 5 MB of memory |
| an index of `std:index` compiled, eight million entries with keys of 36 bits (4.2.0) | 21.9 MB; a lookup takes 0.19 ms |
| a grammar in IGL (`std:igl`), six rules and 1,852 bytes in its file, compiled, one thread, the machine shared: the 3,655 lines of a log of the package system of Ubuntu, 20 times over, 5.1 MB (after 14.0.0, three runs each, in turn) | every line fits; read by the grammar from the space 111 to 120 ms, by the module `igl_synaptic` makes of it 68 to 69 ms, the same facts; loaded and made ready to read in 0.3 ms |
| a grammar found in bytes (`igl_build`), compiled, one thread, the machine shared: the first half of nine files of a machine (logs of a package system, of a container service, of a test run and of a build, a history as commas, a list of files, of users, of processes, of memory), 1.5 to 254 KB, and the second half read by it (after 14.0.0) | 5,918 of the 6,115 lines it had not seen fit (96.8%; the worst file 73%, the best four all); found, and all lines read, in 8 to 100 ms a file (after 14.1.0; until then 8 to 586 ms); in six of the files it found fields within fields, and of the 4,944 such fields in the lines it had not seen 4,700 (95.1%) had a form it had found, none of the 164 of one log whose second half has other messages; no grammar, as it should be, for seven English texts, source code and random bytes; none either for two files that have a form, a list of network services and a list of packages |
| records of several lines found in bytes (`igl_build`), compiled, one thread, the machine shared: the first half of 14 files (packages twice, processes, a history twice, folders and what is in them six times, processors, stack traces, address cards), 108 to 20,143 lines, and the second half divided and read by it (after 14.0.0) | of the 2,638 records it had not seen 2,632 were read; in ten of the files a program written by hand read the same second half: of its 24,200 facts (names and values, and what lies in which folder with its size) 24,190 were said, and none that was not there; found, and all read, in 9 to 145 ms a file (after 14.1.0; until then 9 to 1,391 ms); a list of the memory of a process, whose records begin with a number, is read line by line |
| records within records found in bytes (`igl_build`), compiled, one thread, the machine shared: the first half of eight files (services with sections twice, what packages depend on as it is and with even blanks, folders by blanks further in four times), 356 to 4,509 lines, and the second half read by it (after 14.0.0) | five files are divided as they nest: a program written by hand found 6,097 facts in what the grammars had not seen, 6,093 of them were said, and none that was not there; found, and all read, in 18 to 39 ms a file (after 14.1.0; until then 18 to 118 ms). Three are not: 17 services of which some have the same description, for which there is no grammar, folders told from files by "+" and "-" alone, and lines of one level that begin with different blanks, which are read line by line |
| pairs within pairs found in bytes (`igl_build`), compiled, 4 threads, the machine shared: the first half of four files of lines that nest (1,200 package files of JavaScript as JSON and as Python prints them, 100 answers of a web service as JSON, 1,275 syntax trees of Python's library as `ast.dump` prints them), 0.8 to 1.3 MB each, and what the second half has that the first has not read by it (after 14.7.0, three runs) | all 470 lines of the first three fit; against what Python's own readers make of them, all of their 26,170 values were said, and nothing that is not there; of the 567 trees 551 were read, 15 of the others nest 15 deep or more and one has a text written `b'...'`; found in 0.2 to 2.5 s a file, and 50 to 638 lines read in 0.1 to 1.2 s. 16 files of a machine that do not nest get the same grammar as in 14.7.0, in 0 to 20 ms more |
| a grammar that grows with a stream (`IglStream`), compiled, 4 threads, the machine shared: a log made for this of six kinds of line, one after another first seen later on, 200,000 lines in 9.7 MB and 800,000 in 38.6 MB (after 14.0.0) | six rules, found at the first 1,000 lines and at 1,000 lines of each new kind; all 612,500 facts of the shorter are said and none that is not there; 0.7 s and 2.4 s (after 14.1.0; until then 1.3 s and 3.0 s), with 9 MB of memory at most for both |
| the same for 32 files of a machine, against a grammar made of the whole file (`igl_build`) | what is said does not differ when ten of the texts are given in pieces of 100, 4,096 and 1,000,000 bytes. 16 files say the same as by the grammar of the whole file; ten differ, in how names are cut into parts, in which field a thing is called by, in which fields are said, and in a few lines of one log that got a rule of their own; one gets a grammar only as a stream; five, three of them prose, have none either way. 6,811 lines without a form take 0.18 s, the others 0.02 to 0.29 s (after 14.1.0; until then 10.0 s and 0.02 to 1.5 s) |
| coverage of `src/` and `include/` by the tests (`docker build --target coverage`, 3.3.0) | 99.6% of the lines, 99.7% of the functions, 84.5% of the branches |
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
| EC-HNSW, 20,000 points, 32 dimensions, k = 10, elliptic (5.0.0) | recall@10 0.9146; 119.7 us per query against 571.6 us for the exact scan; 72 node expansions per query |
| the same, spherical | recall@10 0.9522; 172.3 us per query against 916.3 us; 71.8 node expansions per query |
| search through the language and the actors, 3,000 points, 200 queries | recall@10 of 1 |
| statevector simulator, 8 / 12 / 16 / 20 qubits | 587,015 / 46,750 / 3,518 / 193 gates per second |
| density-matrix simulator, 4 / 6 / 8 / 10 qubits | 390,027 / 26,616 / 2,009 / 102 gates per second |
| swap-test kernel, vectors of dimension 8 / 32 / 128 | 29.9 / 483.8 / 14,375.1 us each; value equal to cos^2 to six digits |

Not measured: the throughput of the actor runtime before and after it lost its locks.

## A text read into a space

`read_into`, 14.0.0, the build of the `dist` target unpacked; whole programs with their start, on 4 processors, the machine shared. The least
and the most of three runs. The text is 463,123 bytes of web pages (FineWeb-Edu): 13,548 facts, 7,761 things and 12,488 links.

| What | One thread | `threads: 4` |
|---|---|---|
| the text read into a space, `synaptic run` | 8.7 to 8.9 s, 112 MiB | 2.7 to 2.9 s, 232 MiB |
| the same program built with `synaptic build` | 9.1 to 11.0 s, 110 MiB | 2.8 to 3.9 s, 231 MiB |
| a program of three lines that reads two sentences | 0.09 s, 39 MiB | |
| the same built | 0.10 to 0.16 s, 37 MiB | |

Building it takes 4.9 to 5.3 s and gives a program of 2.9 MB. Built or not, the reader is the same compiled code, so a program that mostly reads is
not faster for being built.

## Facts written as sentences

`write_facts` of `std:writing`: the facts of each of the 740 sentences of ordinary web text that the quality gate reads
(`meaning/tests/quality`), written, and each written sentence read again, in a compiled program on one thread.

| What | |
|---|---|
| facts read from the 740 sentences | 2,804 |
| of them written in a sentence that reads as those facts | 2,630, 94 of 100 |
| sentences written | 1,359 |
| writing and reading again, all | 8.8 to 9.4 s |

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

Since then the levels of the index are spheres within spheres, in place of layers drawn at random, a tag that many things have gets spheres and
links of its own when it is asked for often, and along the links positions are compared in short. Before and after, on one thread, 60,000 points,
`k = 10`, `ef_search: 64`, the best of three rounds of 1,000 searches; a tag is on a quarter or a twentieth of the points:

| Entries | Found before | Found now | Time before | Time now |
|---|---|---|---|---|
| spread evenly, of 3 numbers | 100% | 100% | 32 us | 10 us |
| the same, a tag on a quarter | 100% | 100% | 88 us | 10 us |
| spread evenly, of 16 numbers | 99.8% | 99.8% | 86 us | 59 us |
| in groups, of 16 numbers; places near one of them | 99.95% | 99.97% | 51 us | 41 us |
| the same; places between two of them | 95.2% | 95.9% | 64 us | 46 us |
| the same, a tag on a quarter | 99.7% | 99.7% | 211 us | 63 us |
| the same, a tag on a twentieth | 100% | 100% | 107 us | 54 us |
| in large groups, of 16 numbers; places between two of them | 83.4% | 87.9% | 72 us | 52 us |
| the same, a tag on a quarter | 93.2% | 99.9% | 199 us | 95 us |
| in groups, of 32 numbers; places between two of them | 69.1% | 76.1% | 65 us | 52 us |
| half in tight groups, half spread evenly; places near a group | 100% | 100% | 44 us | 24 us |
| the same; places anywhere | 79.0% | 95.2% | 72 us | 110 us |
| 100,000 pairs of words of web text, placed by their spelling | 99.97% | 99.97% | 94 to 102 us | 72 us |

The 60,000 points of 16 numbers take 22.8 MB in place of 20.8, and 25.8 when both tags have spheres and links of their own. Links and spheres are
made in as much time as the links alone were. A file is 1% larger and loads as fast.

In WebAssembly, on one thread (5.0.0, under Node.js 18, 130,000 points of 16 numbers, the 40 nearest, two runs): with
[`prepare`](language.md#what-is-nearest) before it the first `nearest` takes 9 to 12 ms and each after it 6.3 to 8.5 ms, as it compares every
thing; all links are there after 264 to 286 steps of 20 ms, the longest 31 ms, 5.5 to 6.0 s in all, and a `nearest` along them takes 0.25 to
0.28 ms. Without `prepare` the first makes all links before it answers: 5.2 s, measured with 4.5.0.

## Putting things in by name

`put`, `link` and the questions, compiled, on 4 threads, in spaces with no settings (`space Zoo;`: 16 numbers for each place,
`M: 16`, `ef_construction: 200`), the least and the most of three runs of 5.0.0. The 100,000 names are of the kind "red house 12".

| What | Time |
|---|---|
| 100,000 names, one call of `put` | 118 to 179 ms |
| the first `nearest` after it, which makes the links between near neighbours | 995 to 1,328 ms |
| each `nearest` after that, the 5 most like a name | 0.07 to 0.1 ms |
| 10,000 names in 100 groups, a call for each group | 34 to 54 ms |
| 10,000 times `over` | 21 to 33 ms |
| 100 times `under`, 100 names each | 2.2 to 3.2 ms |
| 10,000 times `link` | 17 to 27 ms |
| 100 names, each in the one before | 4.9 to 8.1 ms |
| 5,000 groups with one name in each, 10,000 calls | 2,004 to 2,285 ms |

The last row is the slow case: a new group looks for room among all the groups that stand beside it. How many of the truly nearest are found is measured under
"Linking entries, and what a search finds"; for those 100,000 names, asked for the 10 nearest to 200 of them, it was 99.8%.

## Things with positions, links, and a limit on memory

5.0.0, compiled, on 4 threads, in spaces of 16 numbers, the least and the most of three runs.

| What | Time |
|---|---|
| 100,000 points in one call of `put`, each with `at:` and `in:` one of 400 spheres | 2.4 to 3.8 s |
| 300,000 links between them, one call of `link` | 0.14 to 0.2 s |
| 10,000 times `match all` for the three links that go out of one | 58 to 78 ms |

`memory: N`: 50,000 points of 16 numbers in batches of 2,000 (`M: 8`, `ef_construction: 40`), all linked with near neighbours, and 250,000 links in batches of
10,000; one run each.

| Limit | Peak resident memory | Points | Links | 10,000 `match all` | 1,000 `nearest` |
|---|---|---|---|---|---|
| none | 53 MB | 0.45 s | 0.09 s | 58 ms | 54 ms |
| 32 MiB | 32 MB | 12.5 s | 0.1 s | 57 ms | 38 ms |
| 16 MiB | 36 MB | 12.6 s | 0.32 s | 89 ms | 3,486 ms |

With a limit points are linked one after another, on one thread. A search pays for each span it reads back, so a limit suits filling a space more than
searching it. What a limit does not bound, names and tags, stays in memory.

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

## What comes to mind first in a brain

`examples/brain/intuition.synaptic`, compiled, on a world made up for it: 16 people with where each was born and lives, what each discovered and
which pet each loves, 109 facts as Meaning read them from the text. The lessons were questions about eight of the people, the exam 56 questions
of seven kinds about the other eight, of whom it had been asked nothing. A question is right when the name that came to mind first is the
answer that Meaning gives.

| Lessons | The network alone, right of 56 | With the nested Monte Carlo, right of 56 | Error of how sure it is, adaptive | The same, an ordinary nest with as many thoughts | Thoughts for a question |
|---|---|---|---|---|---|
| 0 | 24 | 26 | 0.070 | 0.067 | 7,755 |
| 7 | 48 | 56 | 0.043 | 0.067 | 1,877 |
| 14 | 56 | 56 | 0.034 | 0.060 | 706 |
| 28 | 56 | 56 | 0.034 | 0.064 | 947 |

- The error is the root of the mean square against 3,000 scenes of 128 thoughts each, over five seeds. The ordinary nest has as many
  thoughts altogether, the cube root of their number in each scene, and the same caution.
- The slopes of the forward differentials against a door opened a little more and a little less: 5,487 slopes, the largest difference 7.4e-11.
- Said in other words ("Which city does Anna live in?" where the lessons had "Where does Anna live?"): 64 of 64 right after four lessons, in the
  words of the lessons and in the others, 32 of 64 before.
- With 80 to 100 % sure it was right 504 times of 504, with 60 to 80 % 16 of 24, with 40 to 60 % 8 of 32.
- All of this is of questions whose kind it was taught. It does not see that it was never told a thing: asked who sells a pet, which nobody does
  there, it names the one who loves it and is 95 % sure. So the page shows what came to mind only beside an answer.
- A question takes about 1 ms in such a brain, and 0.1 to 0.7 s in the browser's WebAssembly in one of 5,937 facts.
