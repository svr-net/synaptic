# Rules for working on Synaptic

**Synaptic** is one thing in one repository: the language (its compiler, runtime, library and the grammar of English, at the root), the
program written in it that keeps what texts say and answers questions about them (`meaning/`, the command `meaning`), and their pages. Read `HANDOVER.md` first: it says where the work stands and what comes next. These are the rules that do not change.

## From the owner (verbatim; they take precedence over any summary or earlier design)

### On the whole

- "Encode/Decode meaning by using elliptic CGA micro programs where reasoning is driven by conformal mappings." (set on
  2026-11-19 as the one rule of this repository, when it held an engine in C++; it is what the language and Meaning do: what a
  text says is held as spheres and points on the sphere, and a question is answered by which lies in which)
- "The synaptic elliptic CGA operator grammar language should be a mix of semantic and programmatic code, like ANTLR or
  Microsoft's expression concept, mixed with modern programmatic functional languages, F# or similar." (the earlier direction of
  this repository's own language, which Conforma takes the place of)
- "How we can make conforma and meaning actually one and all is programming language for synaptic", then "Go ahead with one
  repository svr-net/synaptic, then read_into" (settled as: both histories are joined here, with one build, one version, one
  release and one website. Then reading a text becomes
  a call of the language: `read_into(S, path)` puts what a text says into a space, as things and links, and the calls every
  space has answer. This replaces the border agreed before, by which the language knew nothing of text or meaning)
- "From now on call it "Synaptic" and update synaptic pages accordingly with latest but in the same style as existing pages
  extensions" (settled as: the language, until then Conforma, is called Synaptic: the command `synaptic`, the files `.synaptic`,
  `include/synaptic`, `SYNAPTIC_...`. "Conforma" stands only in the owner's words, in notes of what was done before 14.0.0, in links to
  the old repository, and in two stored names (`src/value.cpp`, `src/wasm.cpp`), so that what was kept before still loads. The command
  `meaning` and the files it keeps, `.meaning`, keep their names. The pages this repository had, The Model, The Engine and those
  under them, say what is true now, and the pages of the language and the one that asks a text are extensions of them in their style)
- "Why is it that slow? Can we improve performance?" of the checks of a pull request (settled as: what made them slow is made faster, and
  no test is left out; the longest wait was for the check for data races, whose slowest test spent its time in `ga_inverse`)
- "Can we have reader written in conforma as well rather then to be c++ library" (settled as: the reader was written in the language
  already, but its text, as that of all the library, stood quoted inside C++ files; every module is a file in the language now, in
  `library/`)
- "do we need to keep those repos? can we move everything into synaptic repo?", then "Merge & archive both", and "can we
  archive old svr-net/store, svr-net/compute and svr-net/knowledge repos as well" (settled as: the code of svr-net/conforma and
  svr-net/meaning is here with all its history. Archiving makes a repository read-only, so that releases, old pages and discussions stay
  where links find them; only the owner can do it, in each one's settings. Store, compute and knowledge were parts of the engine that was
  here before 14.0.0, and nothing uses them any more)
- "remove dependabot builds" (settled as: no bot opens pull requests here; what is pinned in the `Dockerfile` and in
  `.github/workflows` is brought up to date by hand)

### On the language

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
  near neighbours, `M: 0` is an error and so is a file saved without them; `synaptic check` warns of a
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
- "in case when stream ingested is based on unknown grammar how we can imply it and try to extract meaning", then "let's think how we can
  create grammar builder from stream of bytes", then "we can try somehow to develop intermediate grammar programming language", then "i would
  prefer to create new IGL (intermediate grammar language) which is based on EC-HNSW so it is fully compatible and compallable into synaptic
  programming language (similar to IL for c#, f#, ...)" (settled as: `std:igl`, grammars of lines as rules of a few plain steps, whoever or
  whatever writes them; each rule, step, text and place is an entry of a space, and a grammar there reads lines or is made into a Synaptic
  module)
- "go ahead with the grammar builder from bytes" (settled as: `igl_build` finds a grammar in IGL in a sample of lines nobody has written one
  for, by counting bits. It is for such lines alone: English is read by its written grammar as before, of which nothing is learned from text)
- "go ahead with fields inside fields", then "go ahead with records over several lines", then "go ahead with records within records", then "go ahead with grammar growing with the stream" (settled as:
  it finds fields within fields; lines that speak of one thing are one record, which the grammar divides a text into; and a record is divided
  in the same way into those within it; and a text that comes in pieces has its grammar found in its first lines, which gets more ways when lines come
  that it does not fit, while what it has stays as it is)
- "go ahead with teaching the grammar builder to find nesting" (settled as: `igl_build` finds which signs open and shut, which mark texts and what divides what
  is between them, by counting bits, and writes rules that call themselves; no bracket and no format stands in the code)
- "go ahead with nesting over several lines" (settled as: a pair may begin at the end of a line and end lines later; the items of one level are
  then the records, and a text that is one thing is one record)

### On Meaning

- "drive substantially higher compression in `.synprog` … especially for `synaptic-compact` on low-repetition corpora"
- "Use docker build"
- "Do not load document into memory. There should be incremental streaming mechanism to ingest and capsulise data."
- "it should be async incremental streaming and incremental ingestion … synprog supposed to be more compresed not less"
- "Keep js and wasm wrappers tiny and tight and delegate to c++ layer with optimised parallelized vector actor agents running on optimised parallelized fused kernels"
- "I presume we use qpu ecga exponential expansion compression"
- "We got it wrong. I want only .synprog and to be in form of qpu circuits."
- "THE PROGRAM MUST BE PRE-COMPILED AND STORED, SO IT IS JUST LOAD AND RUN."
- "No mutex no locks. Only spin-wait and compare-exchange."
- "Given the uploads is going to become larger and larger even 50gb any optimisation is welcomed"
- "This is a blocker and this is not acceptable. Work on it in a way to use exponential expansion compression and incremental without limits."
- "Can we move away from json"
- "I WANT YOU TO WORK ON COMPRESSION OF 1/1000 SO 50 GB OF SOURCE BECOME 50MB OF MEANING. DO NOT ASK ME A QUESTIONS AND WORK UNTIL YOU COMPLETE THE WORK!!!!!!"
- "Remove .syn and .synprog and local conforma and local fused kernels in svr-net/meaning and replace with svr-net/conforma implementation of programming language"
- "Make budget adaptive and the smallest possible which guarantee optimum meaning extraction"
- "Can we make kind links generic and try to delegate to conforma"
- "conforma  should  build graph on grade level router channels in hnsw already"
- "Let's drop enforced compression in order to achieve better quality meaning and reasoning"
- "Do not limit compression rate"
- "Fix all four, open PR and merge on green bit inside quality assessment as mandatory on every release"
- "Go ahead with storing the expanded space"
- "I instructed you to use common fused kernels which shoul be shared by injected backend which could be CPU,GPU or qpu with fallbacks to GPU simulated qpu and CPU simulated gpu"
- "Yes, keep the grammar in the store" (answering: keep each grammar once by its SHA-256 beside the program files, each source naming the grammar that read it; since "static ones live in conforma and dynamic ones live in git store" the store keeps the words, which are tagged with their grammar, and the grammar is Conforma's)
- "That is the problem about extracting meaning which you will never be able to solve if you base whole meaning on grammars 28mb text. The grammar is supose to be general and universal set of definitions which represents the specific language."
- "Yes, go ahead with the rule grammar, but I would recommend to consider conforma programming language then as the translated grammar but in different space where it is used to extract meaning from given source from mapping relationships from source to conforma grammar"
- "Kind of but the words are just placeholders / variables and the program is always one." (answering: the grammar is one fixed program and a sentence's words only fill its placeholders)
- "Remove meaning it's own rule reader and use link-grammar implementation from conforma"
- "Yes, stop storing the expanded space"
- "We need to fix the rest in the holistic way not just case by case at the point of failure"
- "If we need to overlap the links then we need some kind of priority when overlay" (settled as: the least cost by the grammar, then the shortest links; of those still equal, what all of them say)
- "When I mention link-grammar recursion I thought that would apply to all links directions (left, right, up, down)"
- "Another comment from my side. The more stuff we keep out of EC space the more problematic EC-HNSW searches / queries become as stuff out of EC space is not part of any router graded chanels (label types on links for example). We need to consider everything relevant to be part of EC space and therefore part of / routed by EC-HNSW index for complete and consistent implementation"
- "I hope that fairly static nature of link-grammar part of EC space could be  compiled into conformq templates and only dynamic part to present meaning"
- "Generally we should precompile everything we could / need given performance and determinism we get even if it is temporary in some cases" (settled as: what questions need of a whole program is compiled from its facts once per version and held in memory beside it; the file still holds the facts alone)
- "can we consider stem suffixes as another kind to be handled in ec-hnsw space" (settled as: a noun a suffix makes of a verb stays a name of its own, with an edge to the verb's sphere labelled with the suffix's entry; it says how the word is made, so nothing follows from it)
- "add the adjective and noun stems next" (settled as: the same edge from a noun made of an adjective to the adjective, an entry that lies where its word alone says, and from one made of a noun to that noun's own entry)
- "how we can make links, stems and suffixes working seamlessly and the most effectiveluy in ec-hnsw space", then "Watch PR & build 7.2.0" (settled as: one sphere for each stem, the verb or the word after "be"; every wording of it a point in that sphere, a noun's too ("production of", "toxicity of"), tagged with its link types and with the noun's suffix; every fact one edge from who does it or is so, the noun standing for the end it leaves out; what a noun says is still told apart, and nothing follows from a suffix)
- "should e precompile suffixes as well as links into templates run on optimised fused kernels" (settled as: the rules of the suffixes are a fixed table by a word's ending, compiled into the engine, and each kind of link is read in one pass; matching endings is text work and has no arithmetic for a kernel, and placing all the suffixes takes about 1 ms; where a stem or a wording lies is worked out by Conforma's fused kernels as before)
- "Hold it all in the space" (settled as: the page and `meaning serve`, which answer many questions, hold the whole program in the space once per version, so that a question's facts are found there, by the space's edges and what lies in what, and not picked by lists beside it; a command that answers one question still puts in the part it needs, as do both for a program too large for a page's memory; the answers are the same both ways; nothing of it is stored)
- "2^n=exp(n*ln2) exponential expansion should help with memory on qpu circuit instruction as memory compression" (settled as: not done for the space in memory, as a simulated QPU keeps all 2^n amplitudes, 64 MiB for the 3.2 million coordinates of a 10.7 MB text that take 25 MiB as numbers, and n real qubits give back n bits when read; the idea holds where a short rule gives the rest: the file keeps the facts, and what follows is expanded from them)
- "suffixes and links as precompiled templates with balanced stack/heap allocations" (settled as: the rules of the suffixes and of where a stem or a wording lies are compiled into the engine already, and the words they are used on come from the text; measured, working the places out on the stack takes as long as on the heap, 0.3 s of the 7.4 s it takes to hold a 10.7 MB text, and on all threads no less in all, so neither was kept)
- "fix "some" stored as "all" and short names next" (settled as: what a verb says of only some of a kind is marked with the link of
  the determiner, `D`, for who does it and, in a denial or after "by", for whom or what it is done to; it is a part of the wording, as a
  denial is, in the same sphere of what is done, and opposes nothing in the findings; and once a sentence says what a short form stands
  for, the facts of the sentences after it name that to the end of that text, and a question by either name asks for both)
- "Can we make conforma more compact now that we know more about space it operates and fused kernels required. As well make pages more
  compact." (settled as: in Conforma, a compiled program is linked with the parts of the runtime it uses and a space takes less
  memory, with the same answers and files; the pages say the same in fewer words, "Try it" first, details left to the README)
- "consolidate the menu / tabs better and use page spaces more intuitive / inteligent" (settled as: the three pages have one menu of
  five entries; "Try it" is a workbench, the text and what is in the branch at the left, the question and its answer at the right, a kind
  of question showing only what it takes; it opens with a question to the example answered)
- "Fix lists & pronouns" (settled as: of a list of verbs, "-ing" forms or participles each has what stands before and after the list,
  and what it has of its own; "it", "they", "he" and "she", and "its", "their", "his" and "her", are read as the name they stand for, by
  fixed rules, in their own sentence or the one before in the same paragraph; where two names fit alike they stand for none, and what is
  said of them is no fact; the text says who, not a guess)
- "Fix mixed conclusions" (settled as: what a text says of a word holds of that text's use of it, so a thing follows only where one
  text says every step on the way; a fact is kept once for each text that says it, and a name lies in the space once more for each of
  its texts that says what it is; what would follow if a word meant the same in two texts is told apart, with that word in brackets,
  and what takes more such words is only counted)
- "How Graph-level pattern matching could help here?", then "Go ahead" (settled as: `path` asks the space for the whole way in one
  pattern of edges; a fact of names told apart by text has one edge more for it, between the names themselves; of ways as short it
  may give another than before. `impact` stays a walk from name to name: as a pattern it took longer on the usual question and gave
  the names in another order)
- "I want you to work on "The "HNSW" part: facts are found by edges, labels and what lies in what. No question searches by nearness,
  though Conforma builds that graph too." and use all features of the EC-HNSWC in order to address "The grammar can't tell these two
  sentences apart: • "The boy ate the cake with a fork" gives both "eat with fork" and "cake with fork". • "The boy ate the cake with
  cherries" gives both "eat with cherry" and "cake with cherry". One of the two is wrong each time, because nothing tells it that a
  fork is a tool and cherries are food."", then "Maybe we need something like nearest type" (settled as: a phrase the grammar lets hang
  from the verb and from the noun before it goes to the one it fits, by definitions written by hand: which words take a preposition, and
  which types of things go together; the types are WordNet's, put in a space when the grammar is built, and the nearest type a word lies
  in is read off it by what lies in what; the words file keeps what each word says by them, so reading asks no space; where nothing
  tells, both facts stay)
- "Make sure there is no redundancy in the EC-HNSW and if need to consolidate in order to avoid it" (settled as: a fact and a name
  are held once, in the program, and the lists that said again beside the space what it holds are gone. One thing is said twice still: a fact of names told apart by text has an edge between
  the names themselves too, as `path` asks for a whole way in one pattern)
- "We need to make static parts of the EC-HNSW precompiled while the rest should be dynamically available from the knowledge storage"
  (settled as: what is the same in every program, the worlds of the kinds of link, of the figures and of the dates, and the suffixes, is
  compiled into the engine as the bytes the space keeps and loaded first; since "Any binary representation should be referencable by
  ec-hnsw ..." the static part is Conforma's grammar, with the suffixes and all else that is the same for every text in it, loaded as the
  space keeps it; the rest comes from the program's facts when they are asked)
- "So meaning should pass knowledge storage references required by conforma to provide effective focused EC-HNSW walks" (settled as: an
  entry of a name is called by the name's number in the program, so a question that knows the record knows where a walk starts, and what
  the walk comes to is the record; a fact is its number, found by its two ends and its wording)
- "include in testing larger fineweb documents" (settled as: the first six documents of sample-10BT of 100,000 tokens or more, 449 to
  641 KB each, are downloaded once and cached, never committed; the command's tests read them whole, and the quality gate measures 117
  random sentences where they stand in them, annotated before any reader was run on them; a release needs them)
- "would it help to reverse engineer the correct behaviour and try to replicate", then "Start with the lists", then "is it posible to have
  something like self-continues-backtest by reverse engineering from correct behaviour" (settled as: yes, for finding what the
  definitions of English get wrong, not for changing them by itself, as nothing is learned from text; from a fact that is right and
  missed one goes back to the links that would say it and to what the grammar costs more than they do, and a person writes the general
  rule; and the backtest goes from facts to sentences and back: sentence patterns written by hand, whose facts are known by how they
  are made, are filled with every common noun and verb of WordNet, read, and compared, in the quality gate of every release; lists of
  things and lists of examples were done first)
- "work on it The weakest point is still reading quality: nearly one fact in three read from ordinary web sentences is wrong, and about
  three in ten required facts are missed. That's where I'd work next." (settled as: the reader was changed by what 160 fresh web sentences and
  some 12,500 more showed it reads wrongly, each change a general rule of English written by hand and none for one sentence; the held-out
  sentences were looked at only when it was finished, and are the number to trust)
- "Fix what's still misread", then "I do not want any hard coded rules written and specifically not out of conforma." (the rules of
  English that had been written by hand for the first were taken out again, unreleased, and no more are to be written; what becomes of
  those that releases up to 8.5.0 have is not settled)
- "Create our own link-grammar from Oxford English grammar as basis" (settled as: it lives in Conforma, `grammar/`: definitions of the
  closed classes, phrases and clauses written by the analysis of that book, which is under copyright and is not copied, and the words
  of the open classes from WordNet, with what it says each verb takes. Meaning takes it from a released Conforma in place of the Link
  Grammar project's dictionary, and what is written by hand here, the amendments, the phrase lists and the reader's rules of English,
  goes group by group as the grammar does at least as well: since 9.0.0 the dictionary, the 136 amendments and the 13 lists are gone)
- "Do not hardcode anything in the confirms or meaning. They should contain only precompiled templated implementations. The lists must
  go into git store and be referenced from there." (settled as: no word, ending, list or rule of a language stands in the code of either;
  each is an entry of the space, in Conforma's binary grammar or in the store's words, and the code asks the space for it by the list's
  name)
- "As well extracted naming should be in git store and referenced by templates. So meaning should use conforma precompiled templates and
  git store to present meaning" (settled as: the names read from a text are kept once, in the branch's `.meaning` file, and every fact
  refers to them, and to its kind, by number, as it did; no name read from a text is ever in code)
- "test coverage must be 95%" (settled as: of the lines of the engine's own sources, `meaning/src/engine/*.synaptic`, that its tests run,
  counted by gcov by the program's own lines (`synaptic build --lines`); the Dockerfile's
  `meaning-coverage` target fails below it, and a release waits for it)
- "introduce caching by precomiled templateing" (settled as: a template of the grammar is opened when a word first needs it, and the
  reader keeps each word it has met with its templates from one part of a text to the next)
- "use virtual actors and fused kernels to improve performance", then "it is more async nature that we would need in order to blocking
  interactions and eventually it will run on gpu simulated qpu with many cores" (settled as: a step that has work goes on while the
  others do. Reading a source is three steps that hand their work on as messages: its text is cut, its parts are read on all threads,
  and their facts are added and versions written; the program is the same to the byte. In a browser the engine runs in a worker, and
  more workers read parts of a text at once, so that the page never stands still and questions are answered while it reads)
- "i thought weare going to convert classic oxford english grammar into our on conforma link-suffix-grammar which programs will use stem
  from meaning storage to extract meaning and reason on them.", then "yes please and follow the idea", then "i want stems and first names
  out of conforma's compiled templated grammar", and "how templates are going to reference them. through ec-hnsw index somehow?" (settled
  as: Conforma's grammar holds templates alone, the closed classes, the endings and the patterns that other words fill, and no noun,
  verb, adjective, adverb or name; the stems and first names are a file of their own, `en.words`, which the store keeps once. Templates
  and stems are entries of the one space: a stem has a link to the pattern it fills, and the pattern names no stem; a word as written
  is found as any entry is, by its name in the index. The engine asks these words for the forms of a word, in reading and in
  questions, and holds none itself)
- "Use full power of EC-HNSW implementation in Conforma and optimised fused kernels in Conforms to make reasoning optimal", then "Should we
  consider multivector structures ?", then "are we actually git storing EC-HNSW index sections as extracted meaning ?" and "which can be
  chained left-right or up-down during reasoning walks", then "the grammar and words files supposed to be static and shared by all
  ingested. and source text can grow to the 50tb so it is mandatory to be scalable and incremental." (the grammar and its words are kept
  once in a store, for every branch and source. Until 9.0.0 the store held the facts of a branch in
  one file, which was rewritten at every version and read whole, and held at most `--track-max` facts, so it did not grow to such a
  text. Done in 10.0.0: the facts are kept in sections, each a file written once under its SHA-256 and never rewritten, so that a text only adds
  to the store, memory is bounded by a section, texts are read on many machines and joined, and a question reads, through indexes by name, the
  facts its walk passes through; no fact is let go any more)
- "in order to make it more responsive consider async parallel virtual actor section retrieval", then "make sure activation/deactivation of
  the visrtual actors is handled properly so we keep memory consumption tight" (settled as: every section and every index has an actor, called by
  its file's path, which unpacks the file when it is first asked and answers from memory after; a question asks all it needs at once and takes
  the answers in the order of the sections. No more is read at once than four full sections, and no more stays unpacked than 128 MiB (768 since 14.2.1): each actor
  says with every answer what it holds, so that one that comes back for a waiting question is counted too, and those that answered longest ago
  are let go. And a question gathers the facts that name what it asks about, step by step, not all that their texts say, which was what took
  most of its time and memory)
- "consider to take more into conforma programming language in order to simplify the interface and improve performance by using conforma's
  platform" (settled as: whatever a program that has nothing to do with meaning would use too goes into Conforma, after release 9.0.0 and in
  this order: files kept once under their SHA-256 with sorted runs and their merging as streams, which sections need (done: `std:files` and `std:index` of
  Conforma 4.2.0); a WebAssembly library
  that comes with its workers, its calls as promises and its kept files, so that `meaning.js` only names them (done: `conformaLoad`'s
  `workers` and `keep` of Conforma 4.3.0); JSON read as a stream, so
  that no C++ is left here (done: `JsonStream` of Conforma 4.4.0); and patterns over the links of a sentence, compiled as those over a space are, in place of the walks written out
  in the reader, `std:reading.facts`. Linking the words, four fifths of the time of reading, is Conforma's already, so that is where speed is to be won)
- "... -> The "HNSW" part: the links between near neighbours are left out since 8.4.0, because no question used them. What remains are
  the spheres, the two channels and the facts.", then "WHAT HAVE YOU DONE?!?!?" (settled as: those links are a part of the EC-HNSW and
  stay in the space; that they were left out in 8.4.0 was never the owner's word, and is undone in 10.2.0)
- "Make the first Like on the page take ms" (settled as: a branch is put in the space as soon as it is written, not at the first question,
  and its links between near neighbours are made in steps of 20 ms while no question waits; `like` goes along them once they are all
  there, and until then compares the name with every entry, which finds the nearest exactly)
- "Make Like right after loading take ms too" (settled as: a program is put in the space in pieces of some ten milliseconds while no
  question waits, its names first, and `like` asks of no more: asked at once after a 10.7 MB text is loaded it takes 1.2 s in place of
  4.7 s, the time its 131,000 names take to be placed, and 0.1 to 0.2 s once they are; every other question waits for all of the
  program, as before)
- "Make the first ask after loading take ms too" (settled as: a question does not wait until all of a program is in the space: what it
  needs goes in before its turn, and the rest after it, with the same answers; and what the kinds of link and the names say is read first,
  each word looked up once. Asked at once after a 10.7 MB text is loaded, `ask` takes 0.4 s in place of 5.7 s, the time that reading takes,
  and about 0.1 s or less from 1 s after loading on; `like` still waits for the names, `findings` and a drawing of everything for all of it)
- "Why we have lists again?!?! ... Everything must be in EC-HNSW!!!!", then "Move them into the space", then "Move it next" of what lies in
  what (settled as: what a short form
  stands for, what a word is made of and what is made of it, the word the text has for a verb, and which names are on a cycle are asked of
  the space, by its edges and tags, and the tables that said so beside it are let go once all of the program is in, as is the list of which
  fact names what; while the page is still loading, and in a command that answers one question, those only choose what to put in, or are
  read where the facts are not in yet. What lies in what is asked of the space as well: the edge of a fact that says it is told from the rest
  by its label, a name that says it by itself ("smoke detector", a detector) has an edge for it, and every question walks these edges, up or
  down; the table is let go too. Which text uses which name in its own way, and what each kind of link says is done and by which noun, are
  asked of the space since the next instruction was built: such a use is an entry with an edge from its name, and its number says which
  name and which text it is; a wording says itself, by its entry's name and tags. No list of any of it stays beside the space)
- "Any file in pure text is a source. If we have binary presentations of grammars, links, suffixes, lists, ... why are we keeping textual
  source?", then "No one is going to change any of the text from the source!!!! The source is only ingested and it is supposed to be presented
  in binary form in ec-hnsw space and static ones would be part of conforma and dynamic one to be in git store.", then "Any binary
  representation should be referencable by ec-hnsw it is just the place it leave. As I said static ones live in conforma and dynamic ones
  live in git store.", then "Build it overnight ..." (settled as: one index holds all of it, and an entry differs from another only in where
  its bytes are kept. Static is `grammar/en.grammar`: links, templates, patterns, endings, suffixes, the lists of words and the
  rules of phrases. Dynamic is the store: the words, `<SHA-256>.words` (in git as `grammar/en.words`), and what the texts say. No text of
  a grammar, a list or a rule is kept in either project. `meaning/tests/index_test.mjs` reads the files by code of its own and asks the index for
  everything in them, and `meaning index` and the page show it; every release has to pass that test)
- "Test 1gb text", then "this is very slow. any quick optimised fused kernel fixes we can do to improve performance" (settled as: four fifths of
  the time is the linking of words in Conforma, which looks things up and does no arithmetic, so that no kernel applies to it; what was
  slow was a table that spread its keys badly, words tried where none can stand, a sentence of many hundred words read in one piece, and
  here a walk along the links that went round between two words and doubled at every turn, which held the 1 GB run for minutes at a
  sentence. The walk is repaired here, and the other three in Conforma, which come here with its next release. Together the facts are the
  same but for sentences of more than 126 tokens, the quality gate gives the same numbers, and ordinary text takes some 5% less time)
- "work on change on storing repeated names and wordings only once" (settled as: a section holds facts alone, by number; the names and
  wordings of up to 16 sections are in the index that lists them, each once, in an order in which "oil price" lies beside "price", so that this
  index also finds the sections a question needs and takes the place of the hash index that did. Sections are still written once and never
  again: one gets an index of its own, and 16 of those are made one. A store that releases 10 and 11 wrote with sections is not read any
  more; its sources are read again)
- "As well we need to think how we can compress git store more without compromising quality by utilising more features of the ecga and
  high-end indexing solutions as well as smarter precompiled templating. Use this 1gb testing as basis to investigate.", then "Build it then
  release" of the facts (settled as: a section says its facts in the order of the text, and a name or a kind by how many places back it stood
  last, as a text names again and again what it is about; by its number only where the section names it first. A branch's own file stays as
  it was, in the order that loads fastest)
- "would it be beneficial to have small compact forward differential neural network on top of ec-hnsw in case when it is required to imply /
  infer grammar, links, suffixes or any kind of relationships used in conforma", then "train it on existing conforma relationships only and use
  enforced conformal orthonormality instead of weights" (tried after release 12.0.0, outside both projects, and not taken in: it learned from what the grammar and its words say
  and from no text, each relationship one orthonormal conformal transformation, what it implies the nearest entry to where that takes a thing;
  it goes in when it chooses the right reading more often than what is there, and it does not. Of 728 places in web text where a phrase may
  belong to the verb or to the noun the definitions decide 569 and 89% of those rightly, the network 529 and 71% after a minute of training,
  65% after 15; where the definitions keep both facts, 63% and 59%, and always the noun 71%. It infers a hidden type of a thing in 61 to 66%,
  a hidden preposition of a noun or a verb in 18 to 24%)
- "Make questions faster" (settled as: a section holds its facts in blocks of up to 4,096, each packed by itself, with a directory of which
  names each block has, and the facts that say what lies in what in blocks of their own; so a question unpacks the blocks that have what it
  asks about, where it unpacked whole sections, and the answers are the same. A store with sections that a release before wrote is not read
  any more; its sources are read again)
- "Try the short pause" (settled as: a thread of Conforma's that has waited for most of a millisecond pauses between looks, a millisecond at
  most, still by spin-wait and compare-exchange alone; so a waiting `serve` takes 2 to 3% of one processor, not all of them. Questions are
  no faster for it, and one asked after a rest takes 0.7 ms more)

- "go ahead with letting meaning read logs and lists by IGL" (settled as: a source whose first lines have a form and do not end as sentences
  do is read by a grammar found in it, which grows with it and is not kept, as it comes from the source alone; a field is a fact of the thing its
  line is about, "bash have version 5.2", told and asked as any other. English is read by its written grammar as before)
- "go ahead with the release and improve performances", with "Consider speculative pre-fetching as potential performance improvement",
  "Consider using EC-HNSW index more as well" and "Try EC-HNSW mutil level router implementation which provides faster section/area
  retrieval" (tried, and what came of it is the session's reading: an index keeps the pages it unpacked, in a room of 768 MiB for all files,
  where it was 128 MiB, and a question to 1 GB takes a third less time; a level above the sections that keeps in memory what wide names lie in
  gave the same answers, and took longer and more memory, so it is not there; fetching ahead was estimated at less than a second
  for a question, and not built)
- "Add comparison section / tab about how synaptic compares to classic LLM in all aspects on this 1gb example", then "Replace title 'Beside an LLM'
  with 'Compare to LLM'" (settled as: a page of the website, "Compare to LLM": the same gigabyte and the same twenty questions given to both, measured on one machine, which says plainly where
  a language model is better)
- "Construct answer based on synaptic facts and links in form of writer as opposite to reader", with "Make sure it is written in the same
  style as the rest of synaptic" (settled as: `std:writing` makes sentences of facts by the grammar that reads them, and gives a sentence
  only when the reader finds in it those facts and no other; `ask`, `find` and `path` begin with them, and the facts stand below as before;
  nothing is learned from text, and the words it needs are entries of the grammar)
- "go ahead with choosing facts that fit the question as point is meaning not says only what was read" (settled as: `ask` takes a whole question,
  which ends with "?"; it is read by the grammar that read the texts, `std:reading.questions`, and the answer is the facts of the places that say
  most of what it asks, with what is said beside them; nothing is learned from text, and what no text says is not answered)
- "go ahead with the answer check, then two-step questions" (settled as: an answer has to make true all that the question says, each of its facts and what they
  share; so a question of any number of steps is solved in the same way, and where no fact does it the answer says so first and shows what is said
  nearby; what the question says that no fact does is told. It uses what the texts say, the grammar and the types of its words; nothing is learned)
- "I thought you fixed multi step questions including two step", then "go ahead with tracing and repairing the 12 unanswered questions
  holistically" (settled as: each of the twelve was looked up in the text, and what was wrong in general is repaired, in the grammar, the reader and the solver,
  and nothing for one question: a past verb joined to a present one, a life in brackets beside something else, a person by a name in full and by its last
  word, and what was done said by a noun)
- "go ahead with adding meaning to the download" (settled as: a release's download has both commands in `bin/`, `synaptic` and `meaning`, which
  both read by the one folder `grammar` in it and need no library of the system)
- "I want to focus on reading quality but only in ECGA style with adaptive dimensionality and EC-HNSW indexing having adaptive router levels in
  order programs to perform smarter and faster.", "Consider spherical structure visualisation as potentially direction for EC-HNSW index
  design", then "go ahead with adaptive sphere-shaped router levels" (settled as: the levels of the router are spheres within spheres, divided
  where much lies, in place of layers drawn at random; the links between near neighbours stay, and a search goes on along them where the
  spheres overlap too much to be exact; a tag that many things have is known to the spheres)
- "Consider hybrid solution where every section of the index use the most appropriate design", then "go ahead with building the hybrid index"
  (settled as: a search finishes by the spheres where that is cheap and goes along the links where it is not; a tag that many things have and
  that is asked for often has spheres and links of its own; along the links positions are compared in short, and measured in full at the end)
- "Can bitwise hashtaging help somehow" (tried, and what came of it is the session's reading: 64 bits for each entry, one AND in place of a
  look at its tags, gave the same answers in the same time, so it is not there)
- "should everything benefit as equality is special case of nearness?", then "go ahead with stems placed by meaning, exact first then nearest
  and make suffixes as special links so we can reuse implementations", with "Avoid any biased and hard coding parametrisation and use adaptive
  templated parametrisation" (settled as: a verb or an adjective lies in the space by what it means, as WordNet groups words; `ask` and `find` look for
  the question's own words first, and only where nothing says those take the nearest in meaning, and say so; a suffix is asked for by the
  search that finds facts. Where a stem lies and how large its sphere is follow from the tree of meanings, the radius of its world and the number of
  dimensions, by one rule, with no number chosen for it. The limits and weights by which facts are chosen for a question,
  in `fitting.synaptic`, `solving.synaptic` and `asking.synaptic`, are older and still numbers chosen by hand)
- "Consider re-fusing the kernels in order to improve performance", then "go ahead with fusing the unpacking and decoding" (settled as: what a
  question takes from a section is unpacked, made the section's numbers and chosen in one pass, and nothing else of it is put together; the files and
  the answers are the same)
- "Do not merge 150. Create your own new page with brain app built on synaptic code and all features" (settled as: the page A Brain, `site/pages/brain.html`;
  pull request 150 is not merged. The session's reading: what it understands, answers and works out is the engine's, in Synaptic, and the page only
  hands on and draws; what is worked out is marked, told with its steps and not kept, and `ask` goes on saying only what was said)

## Where a thing belongs

- The language owns its compiler and runtime, spaces (geometry, index, how entries meet, saving and loading), files and formats,
  the grammar of English and reading by it, and, since the two are one, putting what a text says into a space. So it owns what can be worked
  out of links, whatever they say (`std:chains`).
- `meaning/` owns what is a program's: its commands, its store of facts with their sources and offsets, branches and merges, its
  questions and findings, its page and the quality gate.
- What is general is explained, shown and tested in the language's documents with programs of its own; it is written once, and
  Meaning uses it.
- One commit, one version: `include/synaptic/common.hpp`, `CMakeLists.txt` and `meaning/src/engine/program.synaptic` say the same,
  and `.github/release.sh` checks it.

## Meaning's specification

The specification these add up to, as confirmed with the owner:

1. One output: the store holds program files, one per branch (`<branch>.meaning`) and one per section of what a branch read before it (`sections/<first two digits>/<SHA-256>.section`, which holds facts by number, with the indexes that list them and hold their names and wordings once, `.index`; the instructions "the grammar and words files supposed to be static ..." and "work on change on storing repeated names ..."), in Synaptic's own binary format (packed records, CRC-32, DEFLATE, SHA-256), and the words that read their sources, each once under its SHA-256 (`<SHA-256>.words`; the instruction "i want stems and first names out ..."), and nothing else. The grammar those words fill is static and is Synaptic's (`grammar/en.grammar`; the instruction "Any binary representation should be referencable ...", which replaced "Yes, keep the grammar in the store"). All of these are binary, and everything in them is an entry of the one space. The engine is a Synaptic program (`meaning/src/engine`) compiled ahead of time, so a program just loads and runs. No `.syn`, no `.synprog`, no local conformal geometry and no local fused kernels: Synaptic's spaces, kernels and runtime are used instead (the instruction "Remove .syn and .synprog ...", which replaced the `.synprog` and QPU-circuit form of this item). The engine's math is Synaptic's fused kernels, one description each, run by the math backend the host injects (the instruction "I instructed you to use common fused kernels ..."): `SYNAPTIC_MATH` for the executable, the page's `math` option, else the CPU's compiled loops; `gpu` takes the host's GPU, else Vulkan, else the GPU simulated on the CPU, and `qpu` the host's QPU, else the QPU simulated on the level `gpu` takes.
2. No text in any form in a program file: no words, no word codes, no sentence hashes, no wording hashes. Only entities' names. Provenance is the source's SHA-1 plus where in it, for each text that says the fact, where a dataset's texts start in it, and the SHA-256 of the words that read it. The grammar holds templates and the closed classes; the words, the stems and first names that fill the templates, are tagged with the SHA-256 of the grammar they go with; both are kept only in their own files, so that a source can be read again as it was. The reader is Synaptic's link grammar (`std:links`) with Synaptic's own grammar of English (`grammar`; the instructions "Remove meaning it's own rule reader ...", which replaced the engine's own definitions of English, and "Create our own link-grammar ...", which replaced the Link Grammar project's dictionary): fixed definitions, written once by people as templates, which the words of WordNet fill from a file of their own, so that every word is a placeholder of the links it may make (the instructions "The grammar is supose to be general ..." and "Kind of but the words are just placeholders ..."); nothing is learned from text and nothing is counted. Which of two words a phrase belongs to is told by definitions too, lists and links of the grammar in the space, with the types of things from WordNet; what they say of each word is tags of the word. No word of English stands in code: the words the engine goes by are lists of the grammar, asked of the space by their names (the instruction "Do not hardcode anything ..."), and what a word is a form of is a link of the word, in reading and in questions. What a fact is taken from is the engine's release, so a source is read again the same way by the words that read it, their grammar and the release that read it.
3. No compression is enforced, and no limit can be put on a program's size (the instruction "Let's drop enforced compression ..." replaced the 1/1000 budget and its adaptive form; "Do not limit compression rate" removed the budget that could still be asked for, `--ratio N`): the file holds every fact read, each offset to the byte, so that meaning and reasoning have all the text said. What follows from the facts is still not stored: it is read off the space the facts expand into when the program runs (exponential expansion compression). That space is not stored either (the instruction "Yes, stop storing the expanded space", which replaced "Go ahead with storing the expanded space"): it is expanded in memory, whole for a program that answers many questions and in part for a command that answers one (the instruction "Hold it all in the space"), and the file holds the facts alone. Everything a question asks by is part of that one space and found through its EC-HNSW index (the instruction "Another comment from my side ..."): the names, the kinds of link (each stem, a verb or the word that tells what a thing is, a sphere holding its wordings, tagged with their link types and, where a noun made of the stem says it, with the noun's suffix), the figures and the dates are entries, and every fact is an edge labelled with its wording's entry; the suffixes that make a noun of a verb, an adjective or another noun are entries too, and such a noun has an edge to its stem labelled with its suffix (the instructions "can we consider stem suffixes ..." and "add the adjective and noun stems next"). A name that several texts use has an entry for each that says what it is, so that what follows is what one text says (the instruction "Fix mixed conclusions"). Where a kind of link, a figure or a date lies comes from itself alone, the same in every program; where a name lies comes from the facts. What questions need of the whole program is compiled from the facts once per version and held in memory, never stored (the instruction "Generally we should precompile everything ...").
4. Incremental without limits, in bounded memory: once memory holds a section of facts they are written as a file that is never written again, and no fact is let go. Reading more only adds files, and a question reads the facts that name what it asks about, each section by an actor of its own, of which no more stay unpacked than there is room for.

## Build and test

- Build and test only with `docker build` and the targets of the `Dockerfile`. No
  `docker run ... g++`, no compiler or CMake on the host. A binary exported by the `cli`
  target may be run on the host to try a program.
- While writing a change: build the `cli` target and try programs with it.
- Before pushing: the `test` target passes on the exact tree that is committed. The
  other targets (`native` among them) run on the pull request, on GitHub's machines, in
  parallel; nothing merges unless they are green. While writing a change, rebuild only what
  changed and run only the tests it touches (`test_synaptic --filter=...`): the cloud
  machine has 4 processors, and a full `native` run there takes about ten minutes alone.
- The pull request runs all fifteen targets, the language's (`test`, `native`, `clang`, `sanitize`, `tsan`,
  `direct`, `dist`, `wasm`, `grammar`, `browser`, `gpu`) and Meaning's (`meaning`, `meaning-wasm`, `quality`,
  `meaning-coverage`), as nineteen jobs: `native` and `wasm` in two parts each (`--build-arg SYNAPTIC_SHARD=i/2`);
  and it builds the website and runs the page's test on it. Nothing merges unless all are green there.
- Meaning's targets read the FineWeb-Edu samples: `make fineweb-cache` once, then `--build-context fineweb=.cache/fineweb`.
- Every release passes the quality gate (`meaning/tests/quality`, the target `quality`) and has 95 of 100 lines of the engine
  run by its tests (`meaning-coverage`), and carries the gate's report. A change that lowers a number in
  `meaning/tests/quality/baseline.txt` says which sentences got worse and why.
- CI keeps each job's layers in the registry cache `ghcr.io/svr-net/synaptic-cache:<job>`
  (every stage, `mode=max`): a layer whose files have not changed is not made again. A
  stage copies only the files it reads; keep it that way when adding one.
- Each stage of the `Dockerfile` installs only what it uses (clang only for `clang`,
  Emscripten only for WebAssembly, Chromium's headless shell only for `browser`), and a
  tool is installed in a stage below the sources, so that a change to the sources does
  not install it again. Local builds keep docker's layer cache.
- Warnings are errors with g++ and clang++.

## Code

- No mutexes and no locks anywhere, in the runtime or in generated code: the target `test` fails when one stands in the source
  (`tests/locks.sh`).
- A feature comes with unit tests, a section in `docs/language.md` with a program that
  runs and its output after the word `prints`, a bullet under `## Unreleased` in
  `CHANGELOG.md`, and a program in `tests/native/` with its `.expected` file where it
  reaches the compiled back end. When it removes a limit, the list in `docs/limits.md`
  is edited too.
- A number (a time, a size, how many tests) is written in `docs/measured.md`; the website, and what `docs/language.md` says of a
  function, copy it from there. What is measured of Meaning is in `meaning/README.md` and on its pages.
- The specification comes before keeping existing behaviour or existing tests. Behaviour that conflicts with it is
  removed and rebuilt.
- Tests are never skipped, disabled or weakened. A test that locks in behaviour the
  language is moving away from is rewritten to test the new behaviour, and every such
  test is listed in the pull request with the reason.
- Comments say what the code is for, in plain words. Keep the style of the code around.

## Reporting and git

- What the owner asked for is not switched off, left out or made optional without the owner's own word
  for it, however sensible it looks. Such a change is said first, in one plain sentence, with what it
  costs either way, measured; and a "settled as" note says what the owner settled, not what the
  session chose.

- Report only what was measured; say "not verified" for anything else. Never claim something about a store without
  checking it.
- Do not ask the owner questions while doing the work; state decisions and their reasons instead.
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
- A module of the library is a file in `library/` (`std:list` is `library/list.synaptic`), in the form `synaptic fmt` prints; the build puts them
  into the compiler (`library/embed.sh`), and `synaptic lib std:list` prints one. No source in `src/` is to reach 10,000 lines, which gcovr
  cannot read.
