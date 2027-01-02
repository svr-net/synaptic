# meaning

Text in, its meaning out. The meaning engine reads text and keeps only what it means: the names of the things it names and
the facts it states between them, each with where it was read (the source's SHA-1 and the offset of its sentence). No
sentence and no other word is kept. What it keeps is a program: files that hold every fact it read, and only grow by more of them
(no limit is put on their size: 10.7 MB of FineWeb-Edu gives a program of 3.1 MB, 1/3.5 of the text);
running the program works out what follows from them, which is never stored.

The engine is a program (`src/engine/*.synaptic`) in [Synaptic](../README.md), the language of this repository, compiled ahead of time by
the compiler of the same commit into one native executable, `meaning`, and into a WebAssembly library for
the page. It reads text by Synaptic's grammar of English, linked by its `std:links`; it learns nothing from text and counts nothing. It
has no C++ of its own.

**Everything it goes by is an entry of one index**, a Synaptic space with its EC-HNSW: every link of the grammar, template, ending,
suffix, list and rule, every stem and first name, and every name, kind of link, figure, date and fact read from a text. All of it is
binary, in the bytes the space keeps; no text of a grammar or a list is kept, and none is in the code. Entries differ only in where their bytes are:

| Where | What | |
|---|---|---|
| the language, `../grammar/en.grammar` | what is the same for every text: links, templates, patterns, endings, suffixes, lists of words, rules of phrases | 18,896 entries, 3,449,225 bytes |
| the store, `<SHA-256>.words` | the words that fill the templates: stems, their forms, first names | 92,417 entries, 2,976,308 bytes, once for all branches |
| the store, `<branch>.meaning` and `sections/` | what the texts say | as many as their facts need |

`meaning index` counts every part and looks each entry up again by its name, and `meaning index NAME` shows what the index holds under any
word, link, suffix or name, and where that is kept. `tests/index_test.mjs` reads the files with code of its own and fails when the index
lacks anything that is in them; every release has to pass it.

The release's download for Linux on x86_64 has `meaning` ready to run, in `bin/` ([install](../README.md#install)).

Release 14.9.0, program format 9, of one version with Synaptic, the language it is written in. A branch in one file that a release from 5.0 on wrote is read as before; one
with sections, which releases 10 to 12 wrote of large texts, is refused, and its sources are to be read again. Every release passes the
quality gate of `tests/quality` (below), and carries its report.

## How it works

1. **Read.** Each sentence is read by Synaptic's grammar of English (`../grammar`, `grammar/README.md`), linked by its
   `std:links`. The grammar is a fixed set of definitions and templates: a placeholder says which links a word may make to its left and
   to its right (a verb wants a subject to its left and may take an object to its right). The words that fill the placeholders,
   WordNet's stems and first names, are the store's; the grammar has such words only in its lists, where a rule goes by them. A
   sentence is read by linking its words so that every definition is met. The end of a line ends a sentence, so one broken over two
   lines is read as two pieces. Where linkages overlap, which one holds has
   an order: the least cost by the grammar, then the shortest links, so that a word hangs from the nearest word it can hang
   from; of those still equal none is put before another, and a fact is what all of them say (of some of a kind, where they differ in
   whether it is of all). A phrase that the grammar lets hang from the verb and from the noun before it is told by what the words
   mean: "The boy ate the cake with a fork" is a boy who eats with a fork, "The boy ate the cake with cherries" a cake with cherries
   (`std:reading.phrases`). First come the words that take the preposition ("a vaccine against", "add … to"), then the types of
   things that go together (a tool with a doing, food with food), by the nearest type a word lies in. The definitions were written by
   hand and are links of the grammar in the space, the types are WordNet's, and what each word says by them is tags of the word. Where
   nothing tells, both facts stay. The reader
   (`std:reading.facts`) walks the links in every direction, as deep as they go: left and right along a list, down
   from a verb to its objects and their prepositions, up from what a comma adds to the one that does it ("Music can change
   the nature of routine tasks, facilitating new connections": the music facilitates them) or a clause without a subject says
   ("The village fights drought by creating glaciers": the village creates them), and between levels: quotation
   marks join nothing, an item of a list is a sentence of its own, and what brackets or a pair of dashes hold is read by
   itself. What a list of verbs shares is said of each ("The oceans absorb heat, store carbon and drive the weather": three facts of the
   oceans). A pronoun is read as what it stands for ("Aspirin is a drug. It relieves pain.": aspirin relieves pain) by fixed rules
   (`std:reading.pronouns`): in its own sentence or the one before in the same paragraph (a new line begins one), whoever does what it says comes
   first, by number and by whether the grammar knows a name as a man's, a woman's or a thing's; where two names fit alike it stands
   for none, and an "it" that names nothing ("it rains", "it is clear that") for nothing. The reader takes a fact wherever the links join two names: a noun (a kind of thing, by its base form) or a proper noun (an individual, as
   written), with the words linked to it as parts of one name. Its kind is the grammar's: the link types between the two
   names and the base forms of the words on the way ("Paris is the capital of France": `S O M J`, "be capital of"; "Marie
   Curie was born in Warsaw": `S P MV J`, "be born in"; "sports such as tennis": `M J`, "such as", and so "foods (e.g., bread)", "drugs, for example aspirin" and, of
   some of them, "farmers, especially women"). The engine holds no
   list of relations: each kind is kept once, in the program, as the text gives it. A verb linked to "not", "no longer", "by
   no means" or "without" denies a fact, as "no" or "none of" before its subject does; a modal says it may hold, and so does
   "if", "whether", "unless" or "lest" before its clause ("he asked whether whales are fish": "whale may be fish"), of which
   nothing follows. What is
   said of one thing or a few and not of their whole kind ("some cats eat fish", "not all birds fly", "people who have diabetes
   need insulin", "the event was a success", "values such as life in a town") begins with the link of their determiner, `D`, and is
   told with "some": "some cat eat fish". It is a fact like any other, and says nothing of every cat. The object is marked the same
   way, at the end, where that changes what is said: in a denial ("dogs do not eat meat that is spoiled": "dog not eat some meat")
   and of who does it ("built by some monks"). A number can
   be the object ("Homer died in 1910"), or a figure ("the population of Paris is 2,100,000").
2. **Stream.** A source is read 64 KiB at a time and cut into parts of at most 64 KiB, each ending at a line end or, in a line longer
   than 32 KB, where a sentence ends for certain (not after "Mr.");
   64 parts are read together on every thread (`par_collect`). The SHA-1 of the source's text is worked out as it streams
   by. Every fact read is kept, and memory stays bounded however long the source: once it holds 524,288 facts, what was read so far is
   written as a section, a file that is never written again, and memory starts anew with the next text (see "Sections" below).
   Once a sentence says what a short form stands for, by its letters ("the Climate Action Fund (CAF)", "obstructive sleep apnea
   (OSA)"), the facts of the sentences after it name that and not the short form, from one part to the next and to the end of that
   text: of 731 short forms given in 10.7 MB of web pages 43 stand for different things in different pages. The fact that says so
   is kept, and by it a question that asks by the short form asks for what it stands for too, and one by the full name for a short
   form that stands for nothing else. A text that never says what its short form stands for keeps it as a name.
   A source that is lines of a form and not sentences, a log, a list, a table or records, is read by a grammar in IGL that is found in the lines
   (`std:igl`, `lines.synaptic`). The first 64 KiB settle which it is: a form is found that fits four fifths of the lines, and fewer than a fifth
   end as sentences do. `put` then says "read as lines of a form", and how many lines it did not understand. A field is a fact of what
   its line or record is about, by the field's name or else its number ("bash have version 5.2"), a folder has what lies in it ("/etc have passwd"), and of lines that nest, as JSON, what stands under a name is called by that and what it is in ("709 buyer home have town Oslo"), whether each is in a line or goes over several;
   its place is where the line or record begins. A field of more than eight words is text, which is not kept: it is left out and counted. The grammar grows
   when lines of another kind come. It is not kept, as the same source gives the same again. The rows of a dataset are read as sentences.
3. **Keep.** A program holds names (each an individual or a kind), facts between names, values or dates, and for each fact
   the place where each text that says it says it first. A fact a text says again is the fact already held: nothing is counted. A
   text is a source, or a row of one read as rows (`ingest --rows`), and the program keeps where in it each starts. Names that differ only in case are
   one name ("INDIA" in a headline, "India" in the text): it is spelled the way, of those read, with the most lower-case
   letters (then the first in byte order), whatever order the text came in, and a question finds it in any case.
4. **Write.** The file is Synaptic's binary format: a header, then records of packed values, each framed by a kind, a length
   and a CRC-32; the names and facts are columns compressed with DEFLATE; a SHA-256 digest ends it, and an Ed25519 signature
   when a key is given. It holds every fact read, each with the byte offset of its sentence: no limit is put on its size,
   and none can be asked for, so that meaning and reasoning have all the text said; the file is as small as those facts make
   it. A branch that has sections names them in its own file, which holds what was read after them. Files that releases before 4.6 held to a size (`--ratio N`) may store the 2^g-byte window a sentence starts in (its
   grain g, at most 12: 4 KiB); they are read, and written again with that grain.
5. **Run.** Running a program places its names in a Synaptic space of nested spheres
   (`space Meaning { seed: 1 }`; the place of a name is 16 numbers). The tree is the kinds. What is stated of
   a whole kind places it ("a poodle is a dog", "Rex, a poodle", "crops such as barley", "barley and other crops"), and so does
   its own name: a "smoke detector" is a detector, where no fact denies it. What is said of one thing or a few of a kind
   (`D`) places nothing. What a text says of a word holds of that text's use of it, as a cell is a phone in one text and a unit of
   life in the next: a name that several texts use has an entry in the space for each of those that says what it is, by itself or by
   what its own name says, and that entry lies in what that text says, as that text uses it (`Nodes` in
   `src/engine/expand.synaptic`). A question about a name asks all of its entries. No other kind of fact places a name or makes its object
   follow up: which kinds do (as "be located in" holds of what holds a place) is to be found from the facts, not listed by
   the engine; until then such a fact is stated, asked and walked by `path`, and places nothing. The tree lies in a world
   sphere on its own axis; whatever holds something is one
   sphere. A name with one holder is proposed inside it, siblings in directions at least 45 degrees apart; a name with
   more has no first holder: it is proposed among them all. A conformal map cannot keep every pair of spheres nested or
   apart, so spheres may cross: a sphere leans toward the nearest of the spheres it shares a member with (mammal and
   pet share dog), and Synaptic puts a name with two holders or more where as many of them as can cross
   (`put` with `in:`), which ones decided by where they lie, never by their order; a holder it cannot be put in is followed by
   the stated edge, so none is lost. Nothing is counted and no holder is ranked above another. The links are
   Synaptic's: the space keeps a router channel for each grade, and links each sphere to the smallest spheres that hold it and
   to those it crosses (`meets`, inside and overlaps), so that what is asked of a sphere is asked of all that lies in it (`find`).
   What lies in what is an edge as well: the edge of the fact that says it, told from the rest by its label, or one from a name
   that says it by itself, "smoke detector" to "detector". `ask`, `find`, `impact` and `findings` walk those edges up or down, a
   level in one question of the space (`match`), and so have the way to each name too. What an entry lies in is therefore what one text
   says of it, step by step. The spheres go in 4,096 to a message and come out the same way, and
   the space keeps links between near neighbours, the HNSW of its index, made for all names together, a little at a time
   between questions, so that none waits for them; those of the grammar and the words are made once and stay. `like` searches along those links, or, until they are all there, compares the name with
   every entry, and answers with the names near one of which the texts say something alike, the most said of both first. An entry of a name is called by the name's number in the program, so what a walk through the space
   comes to is the program's record itself, with no list between them. A poodle is a dog, a dog a mammal and a pet, so a poodle is a pet, a mammal and an animal.
   A name that holds nothing is a point where the spheres of what holds it overlap (Synaptic
   chooses where by the spheres, not by their order); a name in no tree is a point on the band between the worlds, inside no
   sphere.
6. **Place what is said.** Everything a question asks by lies in that one space (`src/engine/world.synaptic`), in which the grammar and
   its words lie from the start (`std:reading.language`), each in a sphere of its own; they stay when a program is taken out. The kinds of
   link have a world of their own, across from the names: each stem a sphere, the verb that tells what is done ("cause") or the
   word that tells what a thing is ("toxic" of "be toxic to"), in it a sphere for each thing said by it that is worded in several ways, and in that a point for
   each wording ("cause", "can cause", "be caused by", denied, of some), tagged with the link types the grammar read it by. What a noun
   made of the stem by a suffix says lies there too, tagged with the suffix: "production of", "production by" and "be producer of"
   with "produce", "toxicity of" with "toxic". Where they lie is worked out from the words alone, so it is the same in every
   program. The suffixes ("-ion", "-er", "-ness", "-ship") are the grammar's, a point each in a sphere of their own, and a noun has an edge to
   what it is made of, tagged with its suffix: "crop production" to "produce" by "-ion", "leadership" to the name "leader" by
   "-ship". That edge says how a word is made and nothing of the world: the words stay apart and nothing follows from it. The
   figures lie along an arc by their size, the dates along another by their day. Every fact is an
   edge, from the one that does it to whom or what it is done to, or to a figure or a date, whichever way the text says it
   ("cholera is caused by bacteria" goes from the bacteria), and the edge's tag is its wording's own entry. A noun stands for the
   end it leaves out: "production of oil" goes from the production to the oil, "production by farmers" from the farmers to the
   production, "toxicity of mercury" from the mercury. So the index
   routes a question from any side: by who, by the wording, the doing or the stem, by a link type or a suffix, by to whom, by all that lies
   in any of these, or by a stretch of figures or years (`match all`, `under`). `path A B` is one question of the
   edges, a pattern (`match`): any number of them, either way, but none that says how a word is made or what a name says by itself, and
   by way of no figure or date. A fact of names that are told apart by text (below) has one edge more, between the names themselves, for that question.
7. **Hold it all in the space, or expand what is asked.** The space is not stored in the file. The page and `meaning serve`, which
   answer many questions, hold the program in it whole for as long as its file stays as it is (a pinned Synaptic actor, `Held`,
   `src/engine/held.synaptic`). Every name, wording, figure, date and fact is put in as soon as the file is written, imported or first
   asked, in pieces of some milliseconds while no question waits, the names before the facts. A question does not wait for all of it: what
   it needs goes in before its turn, and the rest after it. `like` waits for the names, as what is near is asked of all of them, and
   `findings` and the drawing of everything for all the facts. A question finds the facts it is about there, by the space's edges and by
   what lies in what, which are edges too. A command that answers one question puts in only what that one needs, picked by lists of the
   facts by name and by kind, and leaves nothing of it in the space: putting all of it in takes longer than the answer is worth. `Held`
   does the same for a branch in sections, of which a question reads the facts that name what it is about. The answers are the same in
   each of these ways, which the tests check, but for those of `like`, which looks for the nearest names, and where those lie depends on
   what else is in the space. What a short form stands for, what lies in what, what a word is made of and what is
   made of it, the word the text has for a verb, and which names are on a cycle are asked of the space too: the tables that say what of
   these to put there (`src/engine/compiled.synaptic`) are let go once all of the program is in. Which texts use a name in their own way,
   and what each kind says is done, are asked of it as well: a name has an edge to each such use, whose number says which name and which
   text it is, and a wording says itself, by its entry's name and tags. So beside the space are only the program's own records and, while
   a text is read, the numbers Synaptic's reader gives the kinds of link and the rules it finds in the space, to link words by. A doing is one doing whichever way the text says it: "bacteria
   cause cholera", "bacteria can cause cholera" and "cholera is caused by bacteria" are one, for the links tell how a sentence
   was built, a modal how sure it is, and a passive with "by" is its verb with the two sides exchanged (`Kind.doing` in
   `std:reading.kinds`; the file keeps each fact as it was read). `ask` gives it on one line, with each wording and
   where that is said; `findings` sets "cholera is not caused by bacteria" against it; `impact bacteria` reaches the cholera from
   either; `find ? causes cholera` gives what the facts say causes it, and what follows from what is said of what lies in it,
   with the way, and apart from both, by the same lookup, what the text says by a noun made of the verb ("? produces oil":
   "production of oil", "Bolivia is a producer of oil"; "farmer produces ?": "crop production by farmers") or of the adjective.
   `find ? is toxic` asks for all that is said by "toxic": "chemicals may be toxic to aquatic life", and apart "toxicity of mercury";
   not "more toxic than lead", which need not be toxic, nor "length of the river" for "? is long", which only measures it.
   Each stem lies where its meaning does, so that equal is the nearest there is: words of one meaning lie side by side, and a kind of a
   doing a step from it (`src/engine/world.synaptic`). The question's own words are always looked for first. Only where no fact says
   those are the nearest taken, those that mean the same before those that mean a kind of it, and the answer begins by saying so: "find
   Anna buy ?" gives "Anna purchased a car", "find ? kill ?" gives "Brutus murdered Caesar", but "find ? murder ?" does not give a killing,
   which need not be one, nor "steal" a buying. One of the two words has to be meant in its first meaning. A noun the texts do not have is
   asked by one that means the same ("doctor", "physician"). `path` and `ask` by a name go by names and need no verb.
   `find ? -ion ?` asks for the suffixes as for any other edge. `ask leadership` says what it is made of, step by step ("leader + -ship, leader = lead + -er"), `ask leader` what is made of it,
   and `ask production` the other words of its family ("producer"). Which words are made of which is told by English's suffixes and the
   words the program has (`made_of` in `std:reading.english`), and is compiled, not stored. A file holds the facts and nothing worked out from them, so it is as small as they are and never disagrees with
   the release that runs it.
8. **Math.** The engine's math (its 16-dimensional vectors, and every distance, product and fit of the space) is Synaptic's
   fused kernels: each is one description that every math backend reads alike, and the host injects the backend.
   `SYNAPTIC_MATH=gpu meaning ...` chooses it for the executable, and the page takes `?math=gpu` (`loadMeaning({ math })`);
   without a choice, Synaptic's compiled loops run on the CPU. `gpu` takes the host's GPU device, else a Vulkan GPU (in a
   Synaptic built with it), else the browser's WebGPU (on the page), else the GPU simulated on the CPU; `qpu` takes the host's QPU device, else the QPU simulated on
   the level `gpu` took. `version` ends with the level that ran (`math qpu simulated on the gpu simulated on the CPU`). Every
   level of `gpu` gives the CPU's digits, so the program file and the answers are the CPU's, byte for byte. The QPU's
   circuit gives a dot product digits of its own (a few units of 2^-52), so a space differs in its last digits: the file is the
   CPU's, and the tests check that the answers are too.
9. **Work out what no text says.** `think "Who is the grandmother of Peter?"` answers as `ask` does where the texts say it. Where they do not, it takes
   the others of whom they say who their grandmother is, leaves that fact out and looks for the ways along other facts that lead to the same name: from Anna
   by "is the mother of" to Clara, and by it again to Ida. A way that is right for two of them or more, told in places of
   their own, and more often than not, is gone from Peter (`std:chains`, which any program can use; `src/engine/working.synaptic` gives it the facts as links). How long a way may be is not set: telling it takes bits, more with each step and with the number of ways on
   from there, and it has to save more than that by the names it comes to by itself. What is concluded is told apart ("worked out"), with the facts it
   went by and with for how many others it is so; it is never stored, and what a text denies, or says the other way round of things that are
   never both ways, is not concluded. It can still be wrong, as any conclusion from examples can. Without a question,
   which takes 0.8 s over the 79,097 facts of 3 MB of web text, it is stricter: a way that would conclude more than it was right for is left out. All facts have to be at hand, so a branch with sections is
   answered as by `ask`.
   A name is told apart by text, so what was told in several texts is joined only with `--one`.

## The file

| Record | Holds |
|---|---|
| `CFMEANING`, format | the header |
| `H` | 0 (the ratio a file was held to by releases before 4.6); the bytes of text read, the parts, the facts read and let go (0 since 10.0.0); the counts of names, facts and sources; the previous version's digest; the grain of the offsets |
| `S` | each source: the SHA-1 of its text, its length, the SHA-256 of the words that read it (in a file that 10.7.0 or an earlier release wrote, of the grammar), and where the texts in it that say a fact start (a dataset's rows), as differences |
| `N` | the names in byte order, front-coded, each marked kind or individual |
| `R` | the kinds of fact, each once (the grammar's path and words), in byte order |
| `F` | the facts, each once for every text that says it, as columns: runs of one kind, objects and subjects as differences, flags (denied, hedged), source and offset, values and dates; the objects, subjects and offsets as byte planes (each byte place of the numbers apart, for DEFLATE) |
| `P` | (a branch with sections) the indexes that list the files which hold what was read before: the SHA-256 of each, its size and its counts |
| `E` | the SHA-256 of every byte before it |
| `K` | (signed versions) the signer's Ed25519 public key and its signature of the digest |

A file that fails a check (a CRC, the digest, the signature, the order of names, a fact written twice, a count) is refused
whole. A file written before 6.0.0 may hold the space its facts expand into (a `G` record before `E`): it is passed over, and
gone when the branch is next written. A file with a `P` record is of format 9, any other of format 6, which releases from 8.0.0 on read
too. A branch with sections that a release before this format wrote (formats 7 and 8) is refused, with the advice to read its sources again: its
sections can only be read whole. Files of formats 4 (before 5.2.0) and 5 (before 8.0.0) are read: they hold the first place of each fact alone
and not where the rows of a dataset start, so that all rows count as one text until the source is read again; and the sources of
format 4 name no grammar. Files of formats 1 to 3 hold the relations of a rule reader this release does not have, and are refused with the
advice to read their sources again. The SHA-256 is checked once over the whole file; a record's CRC is checked only when it fails. A branch's file is written beside it, forced to the device and renamed over it, so a reader sees one version or the
next; each version names the digest of the one it replaced.

## Sections

A text can be larger than any memory, so a branch is not one file that is read and written whole. What was read first lies in
sections, what was read last in the branch's own file:

- **A section** is a file of facts, `sections/<first two digits>/<SHA-256>.section`. It holds 524,288 facts or a little more (as
  many as a question's space holds whole), ends where a text ends, and is never written again. A single text that says more than twice as many,
  such as a book of 40 MB or a corpus in one plain file, is cut between two of its sentences. It holds
  no name and no wording: its facts say the numbers of theirs (`src/engine/facts.synaptic`). They stand in the order of the text, which
  names again and again what it is about. So each name and wording is written as how many places back it stood last, one byte, and by its number
  only where it stands for the first time.
- **Its facts lie in blocks** of up to 4,096, each packed by itself (the records `B`), and a directory (`D`) says which names each block has. So a
  question unpacks the blocks that have a name it asks about and no other. The facts that say what lies in what come first, in blocks of
  their own, as a walk up or down needs only those.
- **An index** holds the names and wordings of up to 16 sections, each once, however many of them say it, and which of them do
  (`src/engine/texts.synaptic`). They lie in order, a name with its last word first, so that "oil price" and "house price" lie beside
  "price": a name is found with all its kinds by reading one page of 1,024 texts or two, and so is the name a number stands for. A section gets
  an index of its own when it is written; 16 of those are made one, a page of each at a time, and take their place.
- **Reading more** adds to the branch's own file, and once that is full it becomes the next section. No section written before is read or
  written again, so a branch grows by what is added, however large it is.
- **A question** needs only the facts that name what it asks about, and then, step by step, those that say what that lies in or what lies in
  it, until none says more. The index says too of each name which sections say what it lies in or what lies
  in it, so that a walk up or down opens only the sections where it goes on. Of 256 indexes a further index says in which of them a name is,
  16 of those are made one, and so on, so that a branch names few files however large it is. The facts
  found are joined to one program, each with the text it is of, and the question is asked of that as of any other.
- **Every section has an actor**, and so has every index. It is there as soon as it is asked: it reads its directory, or an index's table of
  its pages, for the first question and keeps it for the next, which stays true, as a section is never written again. An index keeps every page it
  unpacks too, as a question asks the same pages again at each step of its way. A section keeps the blocks that say what
  lies in what, and every other block it unpacks when the branch is small enough for all of its facts to stay in memory (some 25 million);
  of a larger one any other block is unpacked for one question and let go. A question asks all the sections it
  needs at once, so they are read on all threads, and takes the answers in the order of the sections, so that what it finds does not depend
  on which was first; and while the sections of one index answer, the index before says what the numbers of its own stand for. At most four full
  sections are being read at once, and at most 768 MiB of them stay in memory: each says with its
  answer what it holds, and those that answered longest ago are let go when there is no more room.
- **Many machines** can read at once, each its own texts into a branch of its own; `merge` joins such branches by listing their sections.
- **Two branches** that hold the same section share its file, and so do two stores put into one. `tidy` removes the sections that no branch
  names, and nothing else removes one; run it when nothing is being read into the store.
- **`export`** writes the branch's files as one after another, and `import` puts them back.

A question looks into at most 4,096 files for each name it asks about, and joins at most 524,288 facts. When there is more, the answer ends by
saying how many files it looked in and how many more name the thing. `entities`, `findings` and `find` with "?" at both ends go through the
files one by one, each by itself. `like` puts in the space what the files say of the name and the facts that say the same of another, and
looks for the nearest among those names. The line of `ask` that says what a name crosses in the space tells only of names the question came to.

## The executable

```
meaning [--threads N] [--repo DIR] [--branch NAME] [--file FILE] [--key FILE] [--trust KEYS] [--one] COMMAND [ARGS]
  put [--words SHA256] [FILE|-]
                              one source into the branch
  ingest [--rows] [--commit-bytes N] [--max-segment N] [--batch N] [--section N] [--words SHA256] [FILE...|-]
                              sources streamed in, sentences or lines of a form; with --rows each FILE is a datasets-server answer (FineWeb-Edu's /rows
                              or /filter) or JSON lines, and its source the texts of its rows; with --words, read by the words the
                              store keeps under that SHA-256; --section is the facts a section holds (524,288; tests use fewer)
  info | verify | sources | facts [--fields] [N] | entities [N] | findings [N]
  ask "QUESTION?" [--limit N]  the facts that fit a question in words, which ends with "?": "Who discovered radium?"
  think ["QUESTION?"] [--limit N]
                              the same, and what no text says worked out from others of whom they say it, marked and with its steps; without
                              a question, all that can be worked out (a branch without sections)
  ask NAME [--limit N] | path A B | impact NAME [HOPS] [--limit N] | like NAME [--limit N] | space [NAME] [--limit N]
  find SUBJECT KIND OBJECT [--limit N]
                              the facts that say it, and what follows from what is said of what lies in a name; "?" for
                              any of the three, and a figure, a year or a stretch (1800..1900) for the object
  index [NAME]                what the index holds under a word, a link, a suffix or a name, and where that is kept; without
                              one, every part of the index counted and looked up
  nerves [N]                  the N names of the most facts and the facts between them, with a place in a ball for each, as the page A Brain draws them
  serve                       questions on standard input, one a line, fields separated by tabs (ask NAME [LIMIT], think [QUESTION [LIMIT]], nerves [N],
                              impact NAME [HOPS [LIMIT]], like NAME [LIMIT], find S K O [LIMIT], findings [LIMIT], path A B, space [NAME [LIMIT]], index [NAME]), each
                              answered from the program read once and held whole in the space, then a line "."
  branches | branch NAME [FROM] | delete-branch NAME | merge NAME | export [FILE] | import [FILE|-]
  tidy                        the sections that no branch of the store names are removed
  keygen [FILE] | version
```

The store is `--repo` (default `$MEANING_REPO`, else `./.meaning`): one `<branch>.meaning` per branch, the sections the branches name in
`sections/`, the words that read their sources, each once as `<SHA-256>.words`, and nothing else. The grammar is not in the store: it is
Synaptic's, the same whatever is read, and the words are tagged with the SHA-256 of the grammar whose patterns they fill, so that a source
can be read again as it was. Each source names its words (`sources`, `info`), and `verify` checks that the store keeps those the branch's
sources name and that their bytes are what their name says. `MEANING_GRAMMAR` names the grammar, else it is
`en.grammar` in the folder `grammar` beside the executable or beside the folder that is in, as a release and
`docker build --target tools -o out/tools .` have it. The words are `en.words` beside it, else those the store keeps that read
the branch's last source; `--words SHA256` reads with some the store keeps. A question asks the same words what a form is a form of ("grew"). `facts --fields` gives each fact's subject, denial, hedge, kind path, kind words,
object and place, separated by tabs.
`SYNAPTIC_MATH` (`cpu`, `shared`, `gpu` or `qpu`) is the math backend the engine's kernels run on; a name that is none of
those stops it.
`--threads` is the threads the text is read on (default: one for each processor of the machine). `space` gives the space a question about NAME runs in (every name
without one) as Synaptic holds it, in lines of fields separated by tabs: each sphere (its tree, name, or name as one text uses it, "cell in
401a02a01a10:21" for the text that starts there, depth, radius, the spheres the space links it into, the holders it lies in by the stated edge alone, and the
spheres it crosses), the names that hold nothing in each, how many entries and
edges the space holds, and how many spheres lie where two holders or more cross, how many holders are followed by the stated edge alone and how many names found no place;
the page draws it. Findings are: a fact stated and denied; a denial of what follows in
the space; two figures or two dates of one kind for one thing; names on a cycle. What is said of only some of a kind opposes
nothing ("some cats eat fish", "cats do not eat fish"), nor does a denial of only some ("dogs do not eat meat that is spoiled"), as
the ones meant may be others.

```
$ meaning put tests/texts/world.txt
$ meaning ask poodle
  in words
    Poodles are dogs.	0289e1ca65ff:235
poodle (kind)
  stated
    poodle be dog	0289e1ca65ff:235
  follows
    poodle be mammal, by way of dog
    poodle be pet, by way of dog
    poodle be animal, by way of dog, mammal
  is         dog
```

`in words` is the answer as sentences (`std:writing`, `src/engine/wording.synaptic`), before the facts of `ask`, `find` and `path`. The facts that
one text says are written together, each sentence with the place of its first fact; it was read again by the reader and says those facts and no other.
`find "Marie Curie" wins ?` gives "Marie Curie won Nobel Prize in 1903.": the year is what the same place says with the same verb. Of a name with
many facts at most 24 are written, some of what it is, of what it does and of what is said of it by others. "won" and not "wins" comes from the mark
`PAST` among a fact's links (`S PAST O`), which the reader makes since 14.3.0; what was read before has none and is written in the present.

A question in words ends with "?":

```
$ meaning ask "Where was Marie Curie born?"
  in words
    Marie Curie was born in Warsaw in 1867.	0289e1ca65ff:118
  fits
    Marie Curie be born in Warsaw	0289e1ca65ff:118
    Marie Curie be born in 1867	0289e1ca65ff:118
```

It is read by the grammar that read the texts (`std:reading.questions`), and the facts that fit it are chosen (`src/engine/fitting.synaptic`). Each
place of the texts that names something the question names, or something that lies in that, is weighed by how much of the question is said there,
and how near in its text the rest is; a name or a verb that few facts have weighs more. Most of all weighs a fact that says what was asked, who of whom, with
the answer where the question leaves it open, the more so if that is of the sort asked for: for "Which heart problem affects boxers?" something the texts call
a heart problem. What the reader missed in a text no question finds.

Whether that answers the question is then checked (`src/engine/solving.synaptic`): an answer has to make true all that the question says. What no fact answers is
said to be so, and what the best places say, at most five, is shown as said nearby:

```
$ meaning ask "Where was Marie Curie buried?"
no fact says just this; what is said nearby:
  in words
    Marie Curie was born in Warsaw in 1867.	0289e1ca65ff:118
  nearby
    Marie Curie be born in Warsaw	0289e1ca65ff:118
    Marie Curie be born in 1867	0289e1ca65ff:118
```

A question may take several steps. Each noun it tells apart, "the place that Marie Curie was born in", "the discoverer of polonium", stands for whatever makes
the rest true, and the facts of every step are shown, the answer first:

```
$ meaning ask "Where is the place that Marie Curie was born in located?"
  in words
    Warsaw is located in Poland.	0289e1ca65ff:158
    Marie Curie was born in Warsaw.	0289e1ca65ff:118
  fits
    Warsaw be located in Poland	0289e1ca65ff:158
    Marie Curie be born in Warsaw	0289e1ca65ff:118
```

A name holds from one text to the next, a noun only near where it stands. A name of one word, "Fleming", may be two people in two texts: then it is told in
brackets under `if the name in brackets means the same in both texts`. What the question says beside that no fact does, "in 1950", is told under `not said`, and a
question that the grammar does not read whole has its facts under `may fit`.

`is` and `holds` give what a fact or a name says; `follows` gives what those say in turn, where one text says
every step, each with the names it goes by way of. What a kind's own name says holds in every text: it needs none to say it.

A word can mean one thing in one text and another in the next, so what would follow by what two texts say of one name is told
apart, with that name in brackets, for the reader to judge. What takes more than one such name is only counted:

```
$ meaning ingest --rows rows.jsonl      # "A neuron is a cell." | "A cell is a phone. A phone is a device." | "A device is a tool."
$ meaning ask neuron
  in words
    Neurons are cells.	401a02a01a10:0
neuron (kind)
  stated
    neuron be cell	401a02a01a10:0
  across texts, if the name in brackets means the same in both
    neuron be phone, by way of [cell]
    neuron be device, by way of [cell], phone
    ... 1 more, if several names do
  is         cell
```

`find` tells the same two apart ("[cholera] be disease": one text says what causes cholera, another that it is a disease), `impact`
starts from what lies in a name by one text, and `findings` holds a denial only against what follows from one.

## The page

[`ask.html`](../site/pages/ask.html) of the website runs the same Synaptic program compiled to WebAssembly (`src/engine/lib.synaptic`, `export def` functions)
through `meaning.js`, which names the engine's functions and cuts a source into the pieces they take: the workers the engine runs
in, its calls as Promises and the store the browser keeps are Synaptic's own (`synapticLoad({ workers, keep })`). A source is fed
in pieces of 64 KiB; between pieces the engine keeps what it read, never the text: a small state, a log of the facts of the parts read since its program was last
brought up to date, and that program, brought up to date once the log holds 16 MiB. So a piece takes as long however much
came before it. The page shows how much of a file it has read. A file named `.json` or `.jsonl` is read as rows (the
`"text"` values). The store is kept in the browser's IndexedDB from one visit to the next, each file once: the branches, their
sections, and the words under their SHA-256, as the command's store holds them; the grammar comes with the page. A box takes any word,
link, suffix, name or year and shows its entry in the index and where that is kept (`index`). A kept file is read when a question
needs it, not when the page opens; branches that a release up to 10.0.0 kept are carried over at the first visit. Two pages open at once
each have the store as it was when they loaded: read into a branch from one of them at a time. A branch's program is
put in the space once the branch is written, or by the first question to it, and kept for the next ones until the branch is written again; its links
between near names are made after that, 20 ms at a time while no question waits. The engine uses WebAssembly's vector instructions, which Safari has
since 16.4. The page draws the space a question runs in
(`space`): the spheres inside one another by the links Synaptic's space keeps;
clicking a sphere shows what holds it (`over`) and what it holds (`under`), and goes on into its own space. Of a branch with
more spheres than can be told apart it draws 60, or 24 on a narrow screen such as a phone's: those that lie inside the most others, each with all that holds it. It draws
the first lines of the example text when it loads. The questions beside that text are asked in a branch of its own, "example". `?math=gpu` (or `shared`, `qpu`) runs the engine's kernels on that math
backend; the version at the foot of the page names the level that took them.

[`brain.html`](../site/pages/brain.html) is the same engine as one talks to it: a sentence is put into a branch of its own, "brain", and what ends with "?"
is asked with `think`, the pronouns in it read as the names of what was said last (`in_full` of `std:writing`). All of its texts are taken for
one (`loadMeaning({ one: true })`). It draws the names and the facts between them where `nerves` puts them (`src/engine/nerves.synaptic`): each begins on
the first three axes of the space and makes room for the others.

`walkthrough.html` follows four sentences and three questions step by step: what is done with each, how long it takes, and what the design
does not do. It replays recorded output; `tests/page_test.mjs`
puts the same sentences and questions to the site's engine and fails when a fact, an answer or the file's size differs.

## Measured

**From 14.6.0 on** an answer is checked and a question can take several steps. Asked of the store of 1 GB below; the questions were written from texts drawn at
random, or are common knowledge, and none was asked before. Judged as in the table below, and by no person:

| | said to be the answer | right | wrong | said that no fact answers |
|---|---:|---:|---:|---:|
| sixteen questions of one step | 11 | 11 | 0 | 5 |
| sixteen of two steps | 4 | 3 | 1 | 12 |
| sixteen that no text was expected to answer | 0 | | 0 | 16 |

One of the eleven was missed when first asked ("Who did Margarita Teresa marry in 1666?"), and its cause repaired. Of the last two rows' silent ones, and of the five, the
facts nearby are shown, which hold some of the answers in other words. Twenty questions of these whose verb was put in other words ("wed" for "marry", "levied" for "imposed"):
2 were answered with 14.6.0 and 8 are with 14.7.0, all 8 rightly; the other 138 get the answers they had, those that no text answers among them, and take no more
processor time. The wrong one takes the first World Cup that one text says Pakistan won for the first there was. Of the
forty questions of 14.5.0 below 18 are now said to be answered, 15 rightly, 2 wrongly and one without saying which government; 8 are not read whole and 14 are said to have
no answer. The middle one of these 88 took 0.6 s, as before, and 84 of them less than 5 s.

From 14.7.0 on what a section keeps is unpacked, decoded and chosen in one pass. `ask` as a command, the store of 1 GB below, the code before and after in turn, on one machine with 4
processors and nothing else running, twice; all 158 questions above have the same answers:

| Question | processor time before | after |
|---|---:|---:|
| `ask photosynthesis` | 6.3 and 6.5 s | 5.0 and 4.3 s |
| `ask cholera` | 7.6 and 8.6 s | 5.6 and 5.9 s |
| `ask dog` | 14.0 and 13.3 s | 11.1 and 11.5 s |
| "Who invented the telephone?" | 3.2 and 2.6 s | 2.0 and 2.2 s |
| "Who did Law influence?" | 26.0 and 24.8 s | 22.0 and 20.8 s |
| These and three more, together | 73.9 and 72.8 s | 58.4 and 57.0 s |
| The time they took | 32.9 and 32.2 s | 28.7 and 28.1 s |
| Peak memory of the last | 899 MiB | 957 MiB |

**Release 14.5.0** reads and answers a name as 14.4.0 does, and takes a question in words. Asked of the store of 1 GB below (210,014 documents, 25.8 million facts): sentences were drawn at random from the
text and made into questions before any was asked. What is right was judged by a language model against the sentence; no person has checked it.

| | answered | the right place, without the answer | missed |
|---|---:|---:|---:|
| twenty questions that were looked at while this was written | 12 | 3 | 5 |
| twenty others, asked once, before two causes of the misses were repaired | 11 | 3 | 6 |
| twenty more, asked once, after that | 11 | 4 | 5 |

Of the last two rows' questions, asked of `serve` one after another on a machine with 4 processors, the middle one took 0.6 s, and 37 of 40 less than 5 s. The
slowest, 12 and 14 s, name only what very many texts have: "Who did Law influence?" The first twenty, asked by a name and one `find` in 14.2.1, had 6 answered and 9 at
the right place.

**Release 14.4.0** reads and answers as 14.3.0 does; its download has `meaning` in it.

**Release 14.3.0** reads as 14.2.1 does, and writes its answers in sentences too, which takes time of its own. Both measured in turn with `serve` on one
machine with 4 processors and nothing else running, twice. `ask` of 200 names drawn at random from a store of 3,068,571 bytes of web text (79,020 facts):

| | 14.2.1 | 14.3.0 |
|---|---:|---:|
| the middle one | 0.6 ms | 4.4 ms |
| 95 of 100 within | 1.4 ms | 87 and 92 ms |
| the slowest | 4 ms | 337 and 340 ms |
| `ask` of twenty names, the store of 1 GB, together | 14.3 and 14.5 s | 14.9 and 14.7 s |

**Release 14.2.1** reads as 14.2.0 does, and the quality gate's report is the same but for the version. A question to a large store takes a third
less time, with the same answer: what an index unpacks is kept for the next step and the next question, in up to 768 MiB in place of 128, and
DEFLATE is read faster. The store of 1 GB below, nine questions to `serve` one after another, the two in turn on one machine with 4 processors and
nothing else running, twice:

| Question | 14.2.0 | 14.2.1 |
|---|---:|---:|
| `ask photosynthesis` | 2.7 and 2.7 s | 2.0 and 1.9 s |
| `ask water` | 10.9 and 10.7 s | 7.8 and 7.3 s |
| `impact water` | 8.9 and 9.4 s | 6.3 and 6.1 s |
| `find ? causes cancer` | 18.0 and 18.6 s | 14.2 and 13.6 s |
| `ask cholera` | 3.7 and 4.0 s | 2.3 and 2.2 s |
| `impact virus 2` | 8.3 and 8.4 s | 5.7 and 5.1 s |
| `path water cancer` | 2.1 and 2.1 s | 1.4 and 1.4 s |
| `ask dog` | 7.5 and 7.2 s | 4.9 and 4.7 s |
| `find ? located in France` | 2.8 and 2.8 s | 1.7 and 1.7 s |
| All nine | 65 and 66 s | 46 and 44 s |
| Processor time for them | 156 and 159 s | 98 and 93 s |
| Peak memory of `serve` | 3,080 and 3,031 MiB | 3,287 and 3,242 MiB |
| What it holds after the nine | 1,736 MiB | 1,962 MiB |

With 128 MiB the pages are thrown out before they are asked again, and nothing is won (66 and 67 s); with 384 MiB the nine take 51 to 57 s.

**1 GB from end to end**, with the code of 14.2.0: the first 1,000,000,739 bytes of text of FineWeb-Edu's sample-10BT, 210,014 documents in 16
files, read in one go on 4 processors. It took 64 minutes, 259 KB/s, with 1,869 MiB of memory at most. Of 26,751,172 facts read 25,796,242 are
different ones. The store is 211,385,922 bytes, 1/4.7 of the text, in 50 sections, and `verify` finds it sound in 4.0 s. After it a log and a sentence
were read into it, in 0.2 s each, and asked; a branch was made and merged, and `tidy` and `verify` run again, all without an error.

**Release 14.2.0** reads logs, lists and tables too (below, "Logs and lists"). English it reads as 14.1.1 does: the quality gate's report is the same but
for the version.

**Release 14.1.1** reads as 14.1.0 does, and links words in 18% less time (below, "Where the time of reading goes"). The quality gate's report
is the same to the byte. The speed of whole texts, in the tables below, was not measured again.

**Release 14.1.0** reads as 14.0.0 does: what it brings is for lines that are no sentences, and is not used here. The quality gate's report is
the same to the byte. Its speed was not measured again.

**Release 14.0.0** reads as 13.0.1 does: the reader is now a part of the language's library, which any program reads a text with
(`read_into`), and Meaning takes it from there. Three texts, one of 463 KB, give the same files to the byte but for the release's name.

**Release 13.0.1** is 13.0.0 built with 6.1.1 of the language, whose threads pause between looks when they have waited for most of a millisecond. The
files and the answers are the same. Measured on 30 December 2026, the two in turn, on one machine with 4 processors and nothing else running:

| | 13.0.0 | 13.0.1 |
|---|---:|---:|
| Processors that `serve` takes while it waits for a question | 4 | 0.02 to 0.03 |
| The nine questions to 1 GB below, one after another | 90 s | 78 and 72 s |
| Processor time for them | 357 s | 187 and 176 s |
| `ask` of the 10.7 MB text, 120 names, middle, one right after another | 0.8 ms | 0.9 and 1.0 ms |
| the same, 0.05 s after the last question | 1.2 ms | 1.7 and 2.1 ms |
| Reading 2,021,245 bytes, three times | 9.7 to 10.0 s | 9.9 to 10.2 s |

The nine questions took 87 and 96 s when 13.0.0 was released, so that not all of the difference is the pause. Beside other work that keeps
the processors busy questions are no faster for it: they share the 4 processors with it.

All that follows was measured with **13.0.0**, on the same day in turn with 12.0.0, on the same machine. In short: a question to a large store takes
about a third of the time and has the same answer; the store takes 2.2% more room; reading is as before.

**A question to 1 GB.** The 1,000,416,783 bytes of FineWeb-Edu that 12.0.0 was measured with, in 50 sections. Nine questions to `serve`, one after
another, twice; all nine answers are the same:

| Question | 12.0.0 | 13.0.0 |
|---|---:|---:|
| `ask photosynthesis` | 15.4 and 13.3 s | 5.1 and 4.0 s |
| `ask water` | 37.4 and 32.9 s | 15.3 and 14.0 s |
| `impact water` | 33.2 and 30.2 s | 13.2 and 12.7 s |
| `find ? causes cancer` | 81.8 and 70.3 s | 21.8 and 27.5 s |
| `ask cholera` | 22.4 and 19.5 s | 4.8 and 6.1 s |
| `impact virus 2` | 29.0 and 26.3 s | 10.6 and 12.1 s |
| `path water cancer` | 11.2 and 9.8 s | 3.0 and 3.8 s |
| `ask dog` | 30.7 and 29.7 s | 9.8 and 11.3 s |
| `find ? located in France` | 14.7 and 15.7 s | 3.7 and 4.3 s |
| All nine | 276 and 248 s | 87 and 96 s |
| Peak memory of `serve` | 3,277 and 3,274 MiB | 3,022 and 3,071 MiB |

A question to a store of this size is still not quick: it gathers up to 524,288 facts and links them, to say what follows and how much more
there is.

| | 12.0.0 | 13.0.0 |
|---|---:|---:|
| Bytes of the store | 206,635,877, 1/4.8 of the text | 211,243,496, 1/4.7 |
| Of it 50 sections | 134,630,907 | 139,238,526 |
| their 5 indexes | 69,598,930 | 69,598,930 |

The text was not read again for this: the facts that 12.0.0 had read were written in the new form. How it was read, and with how much memory, is with
[12.0.0's numbers](docs/earlier-releases.md).

**Questions to 62.3 MB**, three sections and the branch's own file, two runs each. A command that answers one question:

| Question | 12.0.0 | 13.0.0 | Peak memory, 12.0.0 | 13.0.0 |
|---|---:|---:|---:|---:|
| `ask photosynthesis` | 0.5 s | 0.3 s | 205 MiB | 98 MiB |
| `ask water` | 1.0 to 1.1 s | 0.8 s | 229 MiB | 155 MiB |
| `impact water` | 1.1 to 1.2 s | 0.9 to 1.0 s | 256 MiB | 170 MiB |
| `path water cancer` | 0.6 to 0.7 s | 0.5 s | 235 MiB | 145 MiB |
| `like photosynthesis` | 0.7 to 0.8 s | 0.6 s | 248 MiB | 183 MiB |
| `like water` | 2.3 to 2.4 s | 2.3 to 2.5 s | 375 MiB | 256 MiB |

`serve` answers the same in 0.1 to 1.8 s, `findings` in 2.2 to 2.8 s, and holds at most 517 MiB (12.0.0: 640). Some questions to a store this small take up to 0.2 s more
than with 12.0.0: `path water cancer` 0.22 and 0.28 s, not 0.19 and 0.20, and `find ? cause cancer` 0.48 and 0.55 s, not 0.36 and 0.40.

**Reading**, `ingest --rows` of FineWeb-Edu:

| Text | 12.0.0 | 13.0.0 | Peak memory, 12.0.0 | 13.0.0 | Bytes of the files, 12.0.0 | 13.0.0 | Facts |
|---|---:|---:|---:|---:|---:|---:|---:|
| 2,021,245 bytes | 12.9 and 11.0 s | 12.5 and 10.2 s | 387 and 401 MiB | 395 and 406 MiB | 620,622 | 620,622 | 53,525 |
| 3,068,571 bytes: 6 documents of 449 to 641 KB | 20.6 s | 19.8 s | 456 MiB | 457 MiB | 848,411 | 848,411 | 79,006 |
| 10,700,241 bytes | 61.9 s | 60.1 s | 543 MiB | 553 MiB | 3,083,320 | 3,083,320 | 283,632 |
| 62,337,678 bytes: 3 sections and the branch's own file | 384.7 s, before | 361.4 s | 818 MiB | 863 MiB | 14,583,359 | 14,864,262 | 1,627,525 |

The facts are the same. A branch in one file is written as before. The names of the 2.0 MB are 30,854, of the 10.7 MB 131,324, and of the
62.3 MB 712,595, counted in each file.

**Many questions**, `meaning serve` with the 10.7 MB text, 1,199 of them, asked 25 s after it began. The names were drawn at random:

| Question | The same answer | Middle, 12.0.0 | 13.0.0 | Longest, 12.0.0 | 13.0.0 |
|---|---:|---:|---:|---:|---:|
| `ask` | 200 of 200 | 1.5 ms | 1.4 ms | 29 ms | 18 ms |
| `impact` | 200 of 200 | 1.4 ms | 1.4 ms | 14 ms | 15 ms |
| `find x ? ?` | 200 of 200 | 0.6 ms | 0.6 ms | 95 ms | 86 ms |
| `find ? ? x` | 200 of 200 | 0.6 ms | 0.6 ms | 80 ms | 79 ms |
| `path` | 199 of 199 | 1.1 ms | 1.0 ms | 3 ms | 3 ms |
| `like` | 200 of 200 | 9.8 ms | 9.6 ms | 213 ms | 164 ms |

Reading and these many questions were measured with a build before the last change, which is only in what a section keeps in memory for the next
question.

- **Speed:** 155 to 199 KB/s on the 4 processors with 13.0.0, and 259 KB/s over the 1 GB with 14.2.0. At that rate 50 GB would take 2.2 days on such a
  machine, and 50 TB some six years: a text of that size is read in parts by many machines, and their branches joined by `merge`, which takes over the
  sections as they are. Not run beyond 1 GB: not verified.
- **Sizes:** the executable is 5,757,736 bytes; the grammar, 3,449,225, and the words, 2,976,308, are kept once for all texts.
- **Where the time of reading goes**, measured with 14.1.1: of 399,424 bytes of web text (the first of FineWeb-Edu, then long ones), compiled, on one
  thread, linking the words of 3,329 sentences takes 3.8 s (4.7 s with 14.1.0), looking the words up 0.3 s, taking 11,318 facts from the links
  1.0 s, and cutting the text 1 ms at most; with four threads linking takes 1.2 s (1.4 to 1.5 s with 14.1.0). With 14.1.0, half of the time of linking went
  into the 439 sentences of more than 40 words, and two fifths into the 733 that no linkage links whole.
- **Logs and lists**, measured with 14.2.0, each read whole and compared with what a program written by hand finds: of a list of packages (400,000
  bytes) all 5,250 fields that are no text, and none that is not there; of 117,116 bytes of folder listings 1,324 of the 1,327 files in their
  folders, and none wrong. A log of 9.7 MB, made for this of six kinds of line, is read in 2.7 to 2.9 s on 4 processors with 301 MB of memory at most,
  all its 612,500 facts said. Of the real log of a package manager (254,020 bytes) and 20 logs and tables made for
  this in usual forms, each of the 8,197 lines that say something first is said of the package, file, job, user or order it is about; before, 3,674 of 8,187 were. English of 3.1 MB took 11.2 to 11.5 s on the same machine. Of 1,162 pieces of FineWeb-Edu's texts, of 12 to 150 lines, one was taken for lines, a list of footnotes.
- **The page** was measured with 11.0.0 ([earlier releases](docs/earlier-releases.md)) and not again. Of the 10.7 MB, 283,622 facts, it gives
  the first answer after 0.5 s, has all 337,903 entries and 635,377 links in the space after 6.2 s, and takes 4.6 ms for a usual `ask` from then on.
- **Long headings:** a table of contents of 231 words, nearly all capitalized, is one sentence no linkage links whole:
  reading it alone takes 8 s and 605 MiB (measured with 6.2.0).

What was measured of earlier releases is in [docs/earlier-releases.md](docs/earlier-releases.md).

## Quality

Every release passes the quality gate, `docker build --target quality` (`tests/quality`, its README says how it is made):
the executable reads three gold sets of FineWeb-Edu sentences, each annotated with the facts it states, 182 constructed
checks of what is read, what follows and what is found, and reads back sentences written from facts with every common noun and verb of
WordNet. CI deploys and releases only after it passes, and the release carries its report (`quality-<version>.md`). It fails when a check
fails or a number falls below `tests/quality/baseline.txt`. A number there is lowered only by a change that says which sentences got worse and why.

What 14.7.0 reads, whose grammar joins a past verb to a present one; releases 9.0.0 to 14.6.0 had 78.3% and 80.1% of the held-out sentences. Four costs of that
join were tried on all three sets, and the first was kept. 8.5.0 is scored on the same sentences, with the facts judged for 9.0.0 listed, so that both are scored the same way:

| Set | Sentences | Precision now | Precision 8.5.0 | Recall now | Recall 8.5.0 |
|---|---:|---:|---:|---:|---:|
| Held out | 150 | 78.1% (399 of 511) | 75.4% (362 of 480) | 81.5% (123 of 151) | 74.2% (112 of 151) |
| In whole documents of 449 to 641 KB | 117 | 66.9% (232 of 347) | 70.1% (211 of 301) | 67.6% (50 of 74) | 63.5% (47 of 74) |
| Development | 740 | 80.3% (2,253 of 2,805) | 80.6% (2,154 of 2,674) | 83.8% (610 of 728) | 81.9% (596 of 728) |

- **What the precisions say:** every fact that one of the two reads and no line listed was judged against its sentence, without saying whose it
  was: 2,477 facts, by language models, which nobody has checked (`tests/quality/README.md`). Until 8.5.0 the development set counted what no
  line lists as wrong, right or not, so its 59.2% of then is the 80.6% of now.
- **Worse than 8.5.0:** of the facts read in the whole documents more are right (234, not 211) and more are wrong (115, not 90). Four of the
  117 sentences (D088, D097, D100, D112) give 30 of the 115, and gave 3 of the 90. Without the four it is 72.7%, and 69.8% with 8.5.0. What is
  misread in them was not looked at and the grammar was not changed for them, as this set and the held-out one are never used for that.
- **From facts to sentences and back:** 35 sentence patterns state known facts by how they are made ("Farmers need foods such as {as}, {bs},
  and {cs}."). Filled with the 8,180 common nouns and 2,501 verbs of WordNet, 13.0.1 finds 99.0% of the 299,954 facts they state and 8.5.0 96.5%;
  99.8% and 99.5% of the facts read are stated. The weakest pattern is a list of verbs ("Farmers buy bricks, sell tiles, and ..."), 96.0%. The
  table is in every release's report. It says that these kinds of sentence are read whatever the word, not how good the reader is on real
  text.
- **What is still misread:** a noun and a verb that could be one name ("The firm helps people buy cars" gives "firm helps person buy car"), a
  clause after a preposition ("The firm made cars after the war had ended" gives "firm made car after war"), what stands in an unusual
  order ("On the hill stood a castle" gives nothing), "its own" with no noun after it, long lists, and phrases with "of", "for", "in" and
  "to" that could belong to several words.
- **Long documents:** the 117 sentences were drawn at random from six documents (an encyclopedia's articles, lectures, abstracts of
  science, a novel, Darwin's notebooks, scraped pages) and annotated before any reader was run on them; each document is read whole, and
  a sentence is given the facts read where it stands. Reading them found a fault that 8.2.0 mends: in a line longer than 32 KB (these have
  some of 133 and 252 KB) a part could end after "Ms.", in the middle of a sentence. The six give the same facts read in one file as one
  by one, but for one of 73,000 ("her" at the start of a part does not find the name in the sentence before) and the capitals of names
  that two of them write differently.
- **What is missed:** 30 of the 151 required facts of the held-out set, and 118 of the 728 of the development set.

What follows was measured with earlier releases, which read by another grammar, and not again since:

- **Which word a phrase belongs to:** where the grammar allows both the verb and the noun before it, the definitions tell one of them in
  79% of 113 such places in web text (89), and rightly in 84% of those (75). The places were drawn from texts of FineWeb-Edu and judged when the definitions were
  finished, without seeing what they say, by the one that wrote them; 16 more, where the grammar had linked something else wrongly, are not counted. The weakest step is the
  last, what a preposition mostly does: 11 of 20. Where nothing tells, in 24 of the 113, both facts stay, as before. So facts are lost too where the
  definitions tell wrongly: on the held-out set one that must be found ("repentance mean from sin", which the text says of "turning").
- **Pronouns on web text:** of 57 facts that 45 sentences drawn at random gained by their pronouns 43 are right (a build before the last
  two rules). The wrong ones mostly name the subject where another thing is meant ("The bullet entered near its blow hole", the
  whale's). A pronoun whose name stands further back than the sentence before, or in another paragraph, is left out.
- **Of some, not of all:** 90,767 of the 294,573 facts 8.1.0 read of the 10.7 MB are said of only some of a kind (with 7.4.0 85,762 of 275,456). The 40 looked at beside their sentences, drawn at random from marked and unmarked ones, were marked rightly (measured with
  7.4.0).
- **Short names:** of the ends that name a short form after its text gave it, 1,756 in 7.3.0, 59 are left in 7.4.0: 58 in a sentence that
  gives the form itself, which is kept as written, and one after "(CMB, lower left)", which is taken for a remark. 870 are in texts that
  never say what the form stands for, and stay.
- **What a thing is said to be:** the facts 7.4.0 reads of that text are said by 6,695 stems. 11,557 of them say it by one of 2,525 words after "be"
  ("be toxic to"), which `find ? is toxic` finds since 7.2.0, besides the 2,050 a noun says ("toxicity of"); 77 more say by "is a
  producer of" who produces.
- **Contradictions in web text:** on that program 7.3.0 lists 34, most of them one general word for different ones: the people who
  have diabetes and the people who don't, the government of one country and of another. With what is said of only some told apart
  5 were left in 7.4.0. In 3 of them the text says both (black is and is not a color, white too, and a force is and is not required to
  keep a thing in motion: each quotes a view); the other 2 are of different times, and of what is only supposed. 7.6.0 and 8.0.0 list 7.
- **What a thing is:** 40 of 45 answers of `ask`'s `is` line, drawn at random from the 10.7 MB, are right (measured with 6.9.0).
- **What follows, on web text:** half of it is right. A thing follows where one text says every step: of the 10.7 MB as 8.1.0 read it, 2,156 texts, 2,001
  things do. 58,783 more would if one name meant the same in two texts, which `ask` tells apart, and 38,554 if several did, which it
  counts; releases before 8.0.0 gave them all alike as what follows. Of 50 drawn at random from each of the first two, mixed and judged
  without knowing which was which, 24 of what follows are right and 8 of what rests on one name; of 50 that rest on several, looked over
  and not judged one by one, hardly any. No fixed rule was found that tells the right ones of two texts from the wrong. What is wrong of
  what follows is mostly said of one thing and read as said of its kind ("the context is a file"), or misread. In a text that uses its words
  in one sense ("Poodles are dogs. Dogs are mammals.") it holds.
- **One fact in several texts:** 3,247 more places, of 294,573 facts, with 8.1.0: web texts seldom say the same. 3,639 times a text says what a name that
  other texts use too is.
- **Nouns made of verbs:** on the same text 2,456 words that end 14,748 of its kinds are made of 1,750 of its 3,795 verbs; of 100
  drawn at random 97 are. Their "of", "by" and "'s" join 9,127 pairs of a verb and a name, 8,317 of which no fact of the verb
  itself gives. "Of" is taken for what it is done to; in about 10 of 70 it is who does it ("survival of the fittest").
- **Nouns made of adjectives and nouns:** 774 words are made of 747 adjectives and 242 of 216 other kinds. The first list, read
  whole, had 28 false ones among 934 ("hospitality" of "hospital", "waist" of "way"); they were taken out, so how many are false
  on another text is not measured. The nouns of adjectives join 2,006 pairs of an adjective and a name that asking by the
  adjective did not find before, as it is no name. In 72 of 80 drawn at random the thing is so; of the other 8 some were left out since
  ("awareness of history"), and some only measure ("thickness of the sample").

## Build and test

Everything is built and tested through the repository's one `Dockerfile`, from its root:

```
make fineweb-cache                                      # the samples the tests read, once
F="--build-context fineweb=.cache/fineweb"
docker build $F --target tools -o out/tools .           # the meaning executable, its grammar and its words
docker build $F --target meaning .                      # tests/engine (Synaptic), tests/cli.sh and tests/index_test.mjs
docker build $F --target quality -o out/quality .       # the quality gate, and its report quality.md
docker build $F --target meaning-coverage -o out/cov .  # which lines of the engine the tests run, coverage.md
docker build --target meaning-wasm .                    # the WebAssembly library under Node.js
docker build $F --target website -o _site .             # the website: this program's page is ask.html, its engine is in meaning/
```

`make fineweb-cache` downloads the FineWeb-Edu samples (20 documents, 8 of 43 to 108 KB, 6 of 449 to 641 KB) once into `.cache/fineweb`;
the builds pass them in when present, and the quality gate says so when it was not given the six.
`node meaning/tests/page_test.mjs _site` opens the built page in Chrome (playwright-core) and uses it as a reader would; CI runs it on
every pull request and on the deployed site.

## Layout

| Path | What it is |
|---|---|
| `src/engine/` | the engine, in Synaptic (its reader is the language's, `std:reading`): program, ingest, file, store, the space (language, expand, world, index), compiled, query, main (the executable), lib (the page's library) |
| `../` | the language: compiler, runtime, library; `../grammar/` with the grammar of English, `en.grammar`, and `en.words`, the words that fill its templates, as a store keeps them, with the license of WordNet, which they come from |
| `tests/` | `engine/` (the modules), `cli.sh` (the executable), `index_test.mjs` (all of it found through the index), `wasm_test.mjs`, `page_test.mjs`, `quality/` (the quality gate), `texts/` |
| `docs/4.0-conforma.md` | why and how the engine moved onto this language, called Conforma then, and what was removed |
| `docs/earlier-releases.md` | what was measured of the releases before this one: time, memory, file size and quality |
