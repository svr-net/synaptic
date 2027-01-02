# What Synaptic does not do yet

- A space finds what a new entry meets by testing the
  round objects' own coordinates (inner products on the kernels), not through the meet and
  outer products of the geometric algebra. A new circle looks at every point, and a new
  sphere that no sphere holds at every entry no sphere holds; the rest walks the links.
  Pairs and circles are made from points only: no tangent objects, no flat points, and no
  entry made where two objects meet (the circle where two spheres cross). A pair or a circle
  stays where it was made when its points move.
- Many entries are linked together only when the space has no limit on memory, no `min_angle_deg` and no metric of its own. With one of
  those each is searched for as it comes, which takes many times as long.
- `read_into(S, path)` reads English, from a file of plain text in UTF-8, and gets things wrong: on ordinary web sentences
  some facts are wrong and some are missed (`meaning/tests/quality` measures how many). The end of a line ends a sentence, so
  a text whose lines are broken at a fixed width has to be joined first. Where in the text a fact stands is
  not kept, and all that was read is in memory with the space; `meaning/` keeps both the places and texts whose facts are
  larger than memory. In a page a text is a file only where the program was given one.
- `std:chains` concludes what no link says from two others at least of which one does, along one chain of links, not two that have to hold together, and can
  be wrong. It looks no further than a million steps. A chain does not go through what lies in what, only along links. `meaning think`, which works out by it
  what no text says, concludes nothing of a number or a date, and does not work over a store with sections.
- `std:writing` writes facts as sentences, short ones, each for itself: no paragraph, no "it" for what was named before, and "a" where
  the text may have had "the". Of 100 facts read from web text it leaves 6 unwritten, and says which. Without the links a reader gives,
  a fact may be written in no sentence.
- `std:reading.questions` reads a question of one or a few sentences that asks for one thing. "Why" and "how" are read as what it is so to or
  for, as no fact says a reason. What the grammar cannot link into a statement gives the names in it alone. Of a noun told apart by what follows it, "the
  person who discovered polonium" and "the discoverer of polonium" are read, "the city where she was born" and "the country whose capital it is" are not.
- `meaning ask` answers a question of several steps by facts that say each of them. It does not count ("how many of the ..."), compare ("which is
  older"), or choose ("the first", "the most"), and it says so only by finding no fact. Nor does it know that two words say the same, "awarded a
  prize" and "won" one, or two spellings of a name, "Röntgen" and "Roentgen"; and "x-rays" in small letters is read as a verb.
- "She wrote a book and lives in Oslo" is read as if "lives" were the plural of "life". Other verbs of the present after one of the past are read.
- IGL (`std:igl`) reads lines, or records of several lines, by rules of fourteen steps that a person or a program writes.
  `igl_build` finds such a grammar in a sample of lines, with fields within fields three deep, and records of several lines where
  an empty line, a name that begins each or lines that stand further in divide them: no other sign of a record. Records
  within records are found by lines that stand further and further in, as deep as in the sample, and by sections as `[Unit]`; not by other marks,
  and not where the lines of one level begin with different blanks. Pairs within pairs, as in JSON, are found in lines, each of which is one or ends with
  one, and over several lines where those within stand further in, and are read some 14 deep: not tags with names, as in HTML, nor a text with a letter before its mark, as `b'...'`, and a pair
  that holds the same few things all through the sample may be taken for a value. Of a text over several lines the items of one level are said, not what stands around them; where
  nothing tells its items apart each is called by all its text. Nothing is found in prose. A line of which
  the sample has only two or three different ones, as `rack r0` and `rack r1`, may get no rule, and then what stands under it is not said.
  A grammar that grows with a stream (`IglStream`) gets more ways for the lines of its rules, but the first 1,000 lines settle whether lines make records,
  how those are divided and how deep they nest; a rule made too narrow or too wide by the first lines stays; and a kind of line that is less than half
  of those not understood is not found. `meaning` reads a source by such a grammar when its first 64 KiB have a form that fits four fifths of
  the lines and fewer than a fifth end as sentences do. A list of half a dozen lines or fewer may show no form, and is read as sentences then; so is every row
  of a dataset. A list of footnotes may be taken for lines. What a field of more than eight words says is left out, as text, and counted; of a record of several lines only where it begins is known; and
  each line is said of one field of it, which the grammar chooses: the one with the most different names, so that "ann opened list.cpp" may be said of the file and not of ann. `std:links` and the grammar of English are not written in IGL. The first way of a rule that fits
  is taken for good, a rule that begins with a call of itself is refused, and rules nest at most 64 deep.
- A pattern of edges (`match ("a") -["road"]->{1, 3} ("b") in S`) gives one way for each
  entry it can end at, the one with the fewest edges, and no others; an edge has a tag and no
  length, so no way is shorter by miles. What repeats is one arrow, not a row of them, and
  a pattern makes no edges: there are no rules a space applies by itself.
- The compiler goes through C++: `synaptic build` needs a C++20 compiler on the machine
  that builds (Emscripten's for `--target wasm`). It does not emit machine code or
  WebAssembly itself. A WebAssembly program runs on one thread and under Node.js: a pool
  of threads (`threads: N`) is refused. A WebAssembly library (`--lib`) loads in Node.js
  and in a page, in as many workers as the page asks for, each a program of its own: they
  share no memory, so one call is not shared out among them. Its files are in memory, and
  those kept in the browser are in IndexedDB (no OPFS yet).
- A program calls C++ (`extern`), and C and JavaScript call the functions it exports
  (`export def`), one call at a time; only numbers, Bool, String, Bytes, Vec, and lists
  and arrays of them cross to C++, and only numbers of up to 64 bits, Bool, String, Bytes,
  Vec and lists of numbers to C and JavaScript. The interpreter has no
  C++ to call: such a program runs compiled (`synaptic run` builds it first).
- Loops are shared out among threads by `par_collect`, `par_fold` and `par_for`
  (`import "std:list";`), over a list or over a range (`range(a, b)` there makes no list),
  and only in a compiled program with `threads` above 1; the interpreter runs them in
  order, on one thread. The atomics are `Atomic<Int>` and `Atomic<U64>`, every operation
  sequentially consistent; no narrower width, and an actor does not keep one in its state.
- A type parameter asks for traits (`def total<T: Shape>(...)`, `<T: Ordered>`): the
  body is checked once, where it is written, against what they ask for, and a use with a
  type that lacks one is an error at the call. A value is not kept "as a `Shape`" (no
  dispatch at run time). Functions take type parameters
  (`def largest<T>(xs: List<T>, least: T) -> T`), and so do structs and enums
  (`struct Pair<A, B>`, `enum Tree<T>`); a type has functions of its own
  (`def Tally.note(...)`, called `t.note("a")`); a function is handed to a function
  (`readings.keep(fn(r) => r.level < floor)`, a parameter of type `Fn(T) -> Bool`). All
  of it is settled before the program runs - the checker makes one ordinary function,
  struct or enum per set of types and functions used - so nothing is dispatched or boxed
  at run time.
  A function is also a value (`let f: Fn(Int) -> Int = double;`, a field of type
  `Fn(Event) with io`, a `fn` given back by a function): that is a call through a
  pointer. The variables the `fn` reads are copied only where they are read again after it
  is given away, or changed while it is there. A kept function does not travel in a
  message, is not actor state, is not packed and is not compared; a `fn` that changes a
  `var` around it is lent that variable for one call and is not kept.
- A module is a file. Its declarations join the program's names, or - imported by name,
  `import "shapes.synaptic" as shapes;` - are reached as `shapes.area(c)`; a `private`
  declaration is known in its own file only, and so is a `private` field of a struct.
  A file offers the files it imports by name (`geo.shapes.area(c)`), unless it imports
  them with `private import`. A package is a directory with a `synaptic.package` (its
  name, its version, the versions of the packages it needs). The packages a program needs
  are directories `packages/NAME` beside its manifest: nothing fetches them from a
  network, and a program holds one version of each. The library is eighteen modules:
  lists, strings, maps, sets, numbers, time (UTC only: no time zones and no leap seconds),
  what the links of a space let one conclude, hashes (FNV-1a, CRC-32, SHA-1, SHA-256, SHA-512 and their HMACs), signatures (Ed25519),
  compression (DEFLATE, zlib, gzip), JSON (whole, or a piece at a time), files kept once under
  their SHA-256, an index kept in files, lines read by a grammar in IGL, text read by a grammar learned from a treebank
  or by a link grammar, and a text read into a space; there is no module yet for the network. A map
  keeps its keys in the order they were first set, and so does a set. `ParMap` and
  `ParSet` keep theirs in the order of the keys, and in more orders - by a part of each
  value, or by a point in a Z order with box queries - shared by threads without a lock;
  their indexes are made before the first value goes in (at most 7), and an actor does not
  keep one in its state.
- Numbers are `Int`, `Float` (an IEEE 754 double, also named `F64`), `F32` (a 32-bit
  float, C++'s `float` in a compiled program) and integers of a fixed width from 8 to 128
  bits (`I128` and `U128` are the compiler's `__int128`). The bits of a Float or an
  integer (`float_bits`, `count_ones`, `rotate_left`, ...), `frexp` and `ldexp`, and text
  with the precision asked for (`str(x, 17)`, `fixed(x, 2)`, `parse_float`) are built in.
- `match` takes enums, `Option`, `Result`, whole numbers, strings and Bools, as a
  statement or as an expression; a case may look inside the values a variant holds
  (`Some(Circle(r))`), take one of several values at a place there (`Some(1 | 2)`), name
  values in each of its ways (`Circle(r) | Ring(_, r)`) and have a condition
  (`Circle(r) if r > 2.0`). A case takes a value in at most 256 ways.
- One process. Actors are addressed by identity, but there is no network transport and
  no cluster.
- Actor state outlasts the process only when the program names a store
  (`system { store: "dir" }` or `--store DIR`). Its log keeps every acknowledged change
  through a kill, but finding what a message changed packs the actor's whole state, and a
  changed field is logged whole (a map that gained one entry is written again). One
  process at a time uses a store, and a WebAssembly program keeps no log (its state is
  written when an actor is passivated and when the program ends).
- The simulators are the only quantum backends. `export-qasm` writes the instructions
  that ran, with the branches that were taken - not the program with its `if`s.
- A `defcal` sets a gate's duration and noise; pulses are not simulated.
- `-DSYNAPTIC_SIMD=ON` (the library built with `-mavx2`) and the CMake option
  `-DSYNAPTIC_WASM=ON` of the library exist as build options and have not been verified.
  (`--target wasm` does not use that option: its runtime is built by the commands of
  the `wasm` docker target, in a release by `lib/wasm/make.sh`.)
- Math backends `gpu` and `qpu`: the Vulkan level has run only on Mesa's lavapipe, a Vulkan
  device in software on the CPU (`docker build --target gpu`); no hardware GPU, and no real
  QPU, is in the docker stages, so the digits of a hardware device are not verified. The QPU
  is a simulation of its circuit (a state vector), run on the levels of `gpu`.
- Not measured: recall after a strong `zoom`, message overhead per search,
  fairness of the pool under load.
