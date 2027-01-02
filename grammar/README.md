# English

The language reads English by two files. `en.grammar` is a grammar for `std:links` ("Link grammars" in
[`docs/language.md`](../docs/language.md)), `en.words` the words that fill its templates: each one binary file, a part of a space ("Parts"
there), which is loaded into a space beside a program's own things. Everything in it - each link,
ending, pattern, list and rule - is an entry of that space, found by its name as anything in a space is.

- **The grammar is templates.** It holds the definitions: what each kind of word joins to, on which side and at what cost, how text is
  cut into words, and what a word listed nowhere is taken for by its look. They name only words of the closed classes: determiners,
  pronouns, prepositions, conjunctions, auxiliaries, numbers, the days and months, and some idioms ("because of", "such as"). For the
  words of the open classes there are placeholders, the patterns: what endings a word of the pattern takes ("cities", "carried",
  "dying") and what each of its forms links to. Beside them are lists that a program which uses the links asks by name: which words
  are pronouns or months, which prepositions go with which types of things.
- **No stem is in it**: no noun, verb, adjective, adverb or name fills a pattern here, and a test fails if a stem gets in. A few hundred
  such words stand in its lists, because a rule goes by them ("river", "castle", "snow"). The words that fill the patterns are a file of
  their own, `en.words`, which is loaded beside the grammar: stems, each once, by the pattern it fills, with the forms no ending makes
  ("take" and "took"). A program may bring others.

The analysis is that of descriptive grammars of English, above all *The Oxford English Grammar*: word classes open and closed;
phrases with one head; the functions of a clause (subject, object, complement, adverbial) and the patterns of verbs; clauses beside
and inside one another; coordination; what is set off by commas; inversion, questions, commands, what is left out. The book is
under copyright: it was not at hand when this was written, and no text, table or example of it is here. The definitions, their
costs and the sentences of the tests are this repository's own. What a verb takes was taken from what WordNet's sentence frames say it
takes. Nothing was learned from text and nothing in a text is counted: each cost was set by hand, after looking at what was read wrongly.

## Reading with it

`read_into(World, "text.txt")` puts what a text says into a space ("Reading a text" in [`docs/language.md`](../docs/language.md)); it finds
this folder by itself. The end of a line ends a sentence. The links the grammar gives a sentence are shown by

```bash
synaptic build read.synaptic -o read
./read en.grammar en.words text.txt
```

which prints each sentence and its links:

```
She took the leaves home.
   She-Ssn-took took-Od-leaves took-MVa-home the-Dpd-leaves
The dog chases a cat.
   The-Dsd-dog dog-Ssn-chases chases-Od-cat a-Dsd-cat
```

`tests/grammar/en.words` holds the few hundred stems of the tests' sentences. A program makes words of its own with
`links_words(grammar, "noun: dog leaf(many: leaves);")`; the pattern of a word is an entry `p:` of the grammar.

## Asking it and changing it

There is no text the file is made from: the file is the grammar. What is in it is asked of the space, and it is changed there and
saved again:

```
try load(LinkDictionary, "en.grammar");
print(match all ("e:past") <-[]- () in LinkDictionary);        // an ending: its rules, and what each adds
print(match all ("w:of") -[]-> () in LinkDictionary);          // a word: the definitions of its entries
print(match all ("=month") -["has"]-> () in LinkDictionary);   // a list
link(LinkDictionary, "=month", "has", "w:Brumaire");
print(try save(LinkDictionary, "en.grammar", in: "grammar"));
```

What the entries' names mean is told in `docs/language.md`. `links_compile` makes such a part of a dictionary in the format of the Link
Grammar project, for a program that has one. `docker build --target grammar .` asks the space for every entry of the file and reads the 154 sentences
of `tests/grammar/english.txt`; `tests/grammar/english.expected` holds how they are read, and a change that reads one otherwise changes
that file, and says why.

## The words

`en.words` is 92,416 stems, forms of stems and first names, 2,976,308 bytes: another part of a space, loaded beside the grammar. It is
tagged with the SHA-256 of the grammar whose patterns it fills, and another grammar is refused.

- **A link to the pattern a stem fills** (`s:fork -[fills]-> p:n1`) says what links the word may make to its left and to its right and how
  its endings are written, so that "cities" is read as "city" with the ending `many`.
- **A link from each form no ending makes to its stem**: "women" to "woman" (`many`), "took" to "take" (`past`).
- **Tags for what it says of the phrases beside it**: which prepositions it takes (`near:against`), and which sort of thing it is
  (`may:tool`).
- **Tags for what it means**, of verbs, adjectives and nouns: `means:` and the place of its first meaning in WordNet's tree, `may-mean:` and
  that of its second, and a verb's third. Two words with one such place mean the same, "buy" and "purchase", and a place below another is a kind of it: each
  step of the tree adds a part to the code. Only meanings that some other word has or lies next to are kept (`senses_of` in
  `library/reading.language.synaptic`).

The grammar lets a phrase hang from the noun before it and from the verb, and does not say which: read by it alone, "The boy ate the cake
with a fork" gives both "eat with fork" and "cake with fork". The definitions that tell them apart were each written by hand and are lists
and links of the grammar (`=word:…`, `=phrase:…`, `y:food`): the words that take a preposition ("access to", "add … to"), and what the
types of the words say where no word is listed ("cake with cherries" is food with food; "cut with a saw" is a doing with a tool).
`synaptic lib std:reading.phrases` shows the order in which they are asked. Where none answers, both facts stay.

What sort of thing a noun is was taken from WordNet: a fork is cutlery, which is tableware, and so on up; a noun is of a type by its first
two senses, and beside a word whose type fits by any of them (a cherry is a wood, a tree and a fruit: beside a cake, the fruit). WordNet
lists the senses of a word with the usual ones first, and its authors took that order partly from how often each was marked in texts.
Nothing here is learned from text or counted by the language.

## The links

A link's name is capital letters, which say what kind of relation it is, and small ones, which say more. Where the relation is one
the Link Grammar project's English dictionary has, it has that name.

| Link | From, to |
|---|---|
| `Wd`, `WV` | the start of a sentence, the subject and the verb of its main clause; `Wa` a noun alone, `Wi` a command, `Wq` a question; `WJ` a further main clause |
| `S`, `SI` | a subject, its verb (`s` one, `p` many, `i` "I"); `SI` where the verb stands first; `SF` "there", and "it" that stands for what comes later |
| `O`, `OC`, `TI` | a verb, its object (`Od`); whom something is given to (`Oi`), what is given (`On`); `OC` what it makes of its object, `TI` where that is a noun ("elected her president") |
| `P` | "be", what it says: a participle (`Pv`, `Pg`), an adjective (`Pa`), a phrase (`Pp`) |
| `I`, `PP`, `TO` | a verb, the infinitive, the participle or the "to" it takes; `N` its "not" |
| `K` | a verb, its particle ("look up") |
| `D` | a determiner, its noun; `Dn` a number; `Da` what stands before a determiner; `DQ` where it asks |
| `A`, `AN` | an adjective or a noun, the noun it stands before |
| `G`, `GN`, `MG` | a name, the name after it; a noun, a name; a name, its "of" |
| `M` | a noun, what follows it and says more of it: a phrase (`Mp`), a participle (`Mv`, `Mg`), an adjective (`Ma`); `MX` the same set off by commas |
| `MV` | a verb or an adjective, what says how, when or where: a phrase, an adverb, a clause, "to" and a verb |
| `J` | a preposition, what it takes; `Jb` both of "between 1802 and 1805" |
| `EB` | a verb, a noun or a joiner, the "not", "only" or "also" that stands with it; `EBy` the "not" that a "but" follows |
| `CO` | what opens a clause, its subject |
| `CV`, `TH`, `QI` | what opens a clause inside another, its verb; a verb, "that"; a verb, the word that asks |
| `R`, `RS`, `B` | a noun, the clause that says which one it is; "who", its verb; the noun, the verb it is the subject or object of |
| `E`, `EA`, `EN`, `EL` | an adverb, the verb, the adjective or adverb, the number or the joiner it goes with |
| `SJ`, `VJ`, `AJ`, `MJ` | what joins like to like, each of the two (`l`, `r`): nouns, verbs, adjectives, phrases |
| `YS`, `YP` | a noun, the "'s" or "'" of what it has |
| `NM`, `TM`, `TY` | a noun or a month, its number; a month, its year |
| `X` | a mark, what it sets off |

## Measured

`en.grammar` is 3,449,225 bytes (1.03 MB with gzip) and holds 18,896 entries: 5,603 definitions, 7 endings, 25 beginnings of words, 1,307 patterns, 1,835 words
(those of the closed classes and those its lists name), 512 kinds of link, 169 lists and rules of phrases, and the tables they share. How
fast it loads and text is read by it is in [`docs/measured.md`](../docs/measured.md). Whether a linkage says what the sentence means is
not measured here; the 154 sentences were looked at one by one.

## The entries

`links_forms` and a word's `forms` give its stem and its ending: `many` ("cities"), `with-one` ("takes"), `past` ("took"), `done`
("taken"), `doing` ("taking"), `more` ("bigger") and `most` ("biggest"). A word's `entries` say how it was read, by the letters after
its dot: `n` a noun, one (`n-u` one of what is
not counted; `n-h` a person, `n-m` a man, `n-f` a woman, `n-e` a person or a thing, where its first sense in WordNet is one),
`p` many; `v` a verb (`v-d` its past or participle), `g` its "-ing" form; `a` an adjective, `e` an adverb; `l` the name of a place,
`m` a man's given name, `f` a woman's, `b` either's, `o` another name, `t` and `g` what stands before a name ("President", "Queen"). A
name that is not among the words is read by its capital (`<CAPITALIZED-WORDS>`).

## What it does not read yet

Two comparatives that go together ("the more he read, the less he knew"), some adjectives after an object ("painted the wall green"), "it was not until ... that", "15 times as many
as". Which of two words a phrase hangs from ("saw the man with the telescope") is not told: both are given.

## Licences

What verbs take, and the words of `en.words` and `tests/grammar/en.words`, are from WordNet 3.1, a dictionary of English by its senses,
which is Princeton University's (Christiane Fellbaum, ed., WordNet: An Electronic Lexical Database, MIT Press, 1998); its licence
(`wordnet/LICENSE`) lets it be used and passed on with its notice. So the notice goes with the grammar, and in every file of words, as a
tag of its sphere (`notice:`).
