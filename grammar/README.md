# English for std:links

`en.grammar` is a grammar of English for `std:links` ("Link grammars" in [`docs/language.md`](../docs/language.md)): one binary file,
a part of a space ("Parts" there), which a program loads into the space it keeps its own things in. Everything in it - each link,
ending, pattern, list and rule - is an entry of that space, found by its name as anything in a space is.

- **The grammar is templates.** It holds the definitions: what each kind of word joins to, on which side and at what cost, how text is
  cut into words, and what a word listed nowhere is taken for by its look. They name only words of the closed classes: determiners,
  pronouns, prepositions, conjunctions, auxiliaries, numbers, the days and months, and some idioms ("because of", "such as"). For the
  words of the open classes there are placeholders, the patterns: what endings a word of the pattern takes ("cities", "carried",
  "dying") and what each of its forms links to. Beside them are lists that a program which uses the links asks by name: which words
  are pronouns or months, which prepositions go with which types of things.
- **No noun, verb, adjective, adverb or name is in it**; a test fails if one gets in. The words are stems, each once, by the pattern
  it fills, with the forms no ending makes ("take" and "took"). They are another part, which a program brings and keeps wherever its
  data is, and loads beside the grammar; "cities" is then read as "city" with the ending `many`.

The analysis is that of descriptive grammars of English, above all *The Oxford English Grammar*: word classes open and closed;
phrases with one head; the functions of a clause (subject, object, complement, adverbial) and the patterns of verbs; clauses beside
and inside one another; coordination; what is set off by commas; inversion, questions, commands, what is left out. The book is
under copyright: it was not at hand when this was written, and no text, table or example of it is here. The definitions, their
costs and the sentences of the tests are this repository's own. What a verb takes was taken from what WordNet's sentence frames say it
takes. Nothing was learned from text and nothing in a text is counted: each cost was set by hand, after looking at what was read wrongly.

## Reading with it

```bash
conforma build read.conforma -o read
./read en.grammar ../tests/grammar/en.words text.txt
```

prints each sentence and its links:

```
She took the leaves home.
   She-Ssn-took took-Od-leaves took-MVa-home the-Dpd-leaves
The dog chases a cat.
   The-Dsd-dog dog-Ssn-chases chases-Od-cat a-Dsd-cat
```

`tests/grammar/en.words` holds the few hundred stems of the tests' sentences (`sample.words` in a release). A program makes its own with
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
Grammar project, for a program that has one. `docker build --target grammar .` asks the space for every entry of the file and reads the 150 sentences
of `tests/grammar/english.txt`; `tests/grammar/english.expected` holds how they are read, and a change that reads one otherwise changes
that file, and says why.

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

`en.grammar` is 3,447,970 bytes (1.03 MB with gzip) and holds 18,854 entries: 5,603 definitions, 7 endings, 1,307 patterns, 1,835 words
of the closed classes, 512 kinds of link, 153 lists and rules of phrases, and the tables they share. How fast it loads and text is
read by it is in [`docs/measured.md`](../docs/measured.md). Whether a linkage says what the sentence means is not measured here; the 150 sentences were looked
at one by one.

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

What verbs take, and the words of `tests/grammar/en.words`, are from WordNet 3.1, which is Princeton University's; its licence
(`wordnet/LICENSE`) lets it be used and passed on with its notice. So the notice goes with the grammar.
