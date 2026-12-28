# English for std:links

A grammar of English for `std:links` ("Link grammars" in `docs/language.md`), written here from nothing. The grammar a program
loads, `en.links`, is made of two parts:

- **`en/`, the definitions**: what each kind of word joins to, on which side and at what cost (`4.0.dict`), how text is cut into
  words (`4.0.affix`), and what a word listed nowhere is taken for by its look (`4.0.regex`). They name only words of the closed
  classes: determiners, pronouns, prepositions, conjunctions, auxiliaries, numbers, the days and months, and some idioms ("because
  of", "such as").
- **WordNet's words**: every noun, verb, adjective and adverb of WordNet 3.1, each given a definition of `en/` by
  `english.conforma`, a program in Conforma. The program holds no word, no ending and no formula: it fills in the templates of
  `en/templates.txt`, where the entries of each kind of word stand with a place for what is told of the word, and beside them the
  rules of the endings ("cities", "carried", "dying"), the clauses each sentence frame stands for, and the few lists there are. A word is written
  once, as a stem of a pattern, which says what endings it takes and what each of its forms links to: "took" is read as "take" with
  the ending `past`, "cities" as "city" with `many`. What a verb takes is what WordNet's sentence frames say it takes; which nouns
  take a clause or "to" and a verb, are not counted, or say when, is read off their types; and of a word that is of two classes, the
  one it has fewer senses in costs more.

The analysis is that of descriptive grammars of English, above all *The Oxford English Grammar*: word classes open and closed;
phrases with one head; the functions of a clause (subject, object, complement, adverbial) and the patterns of verbs; clauses beside
and inside one another; coordination; what is set off by commas; inversion, questions, commands, what is left out. The book is
under copyright: it was not at hand when this was written, and no text, table or example of it is here. The definitions, their
costs and the sentences of the tests are this repository's own.

Nothing is learned from text and nothing in a text is counted: each cost was set by hand, after looking at what was read wrongly.

## Making and trying it

```bash
docker build --target grammar -o out .
```

writes `out/en.links` (the grammar), `out/stems.txt` (the endings, the patterns and the stems `english.conforma` wrote),
`out/forms.txt` (the forms of every noun and verb: "take d took", "child n children") and `out/grammar.txt`. The steps by hand,
`WORDNET` being the directory of WordNet 3.1's database files (the npm package `wordnet-db` carries them unchanged):

```bash
cd grammar
conforma build english.conforma -o /tmp/english
/tmp/english en "$WORDNET" wordnet en.links forms.txt stems.txt
conforma build read.conforma -o /tmp/read
/tmp/read en.links text.txt
```

`read` prints each sentence and its links:

```
He looked the word up.
   He-Ssn-looked looked-Od-word looked-Kup-up the-Dsd-word
The house he bought in May was sold.
   The-Dsd-house house-Rn-he house-Bs-bought house-Ssn-was he-Ssn-bought bought-MVp-in in-Jn-May was-Pv-sold
```

`tests/grammar/english.txt` holds sentences of each construction, `tests/grammar/english.expected` how they are read. A change to
the definitions that reads one otherwise changes that file, and says why.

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

1.7 MB, 115,517 entries in the space; made in 4 s, put into the space in about 15 s on 4 cores (a program saves the space and
loads it from then on). 100 KB of English web text (FineWeb-Edu), 18,612 words and marks, read in 0.8 s on 4 cores and in 1.9 to
2.6 s on one: 803 of its 980 sentences and parts are linked whole, and 197 words are set aside. Whether a linkage says what the sentence means is not measured here; the 116 sentences of
`tests/grammar/` were looked at one by one.

## The entries

`links_forms` and a word's `forms` give its stem and its ending: `many` ("cities"), `with-one` ("takes"), `past` ("took"), `done`
("taken"), `doing` ("taking"), `more` ("bigger") and `most` ("biggest"). `links_entries` and a word's `entries` say how it was read,
by the letters after its dot: `n` a noun, one (`n-u` one of what is
not counted; `n-h` a person, `n-m` a man, `n-f` a woman, `n-e` a person or a thing, where its first sense in WordNet is one),
`p` many; `v` a verb (`v-d` its past or participle), `g` its "-ing" form; `a` an adjective, `e` an adverb; `l` the name of a place,
`m` a man's given name, `f` a woman's, `b` either's, `o` another name, `t` and `g` what stands before a name ("President", "Queen"). The names are WordNet's, and
the given names those of `en/men.txt` and `en/women.txt` too; any other is read by its capital (`<CAPITALIZED-WORDS>`).

## What it does not read yet

Two comparatives that go together ("the more he read, the less he knew"), some adjectives after an object ("painted the wall green"), "it was not until ... that", "15 times as many
as". Which of two words a phrase hangs from ("saw the man with the telescope") is not told: both are given.

## Licences of the words

WordNet is Princeton University's, and its licence (`wordnet/LICENSE`) lets it be used and passed on with its notice. `wordnet/`
holds the lists of irregular forms of WordNet 3.0 unchanged; those of 3.1 were not published apart. A grammar made here holds
WordNet's words, so the notice goes with it.

The given names, `en/women.txt` and `en/men.txt`, are those of Grady Ward's *Moby* word lists (2002), as the npm packages
`@stdlib/datasets-female-first-names-en` and `@stdlib/datasets-male-first-names-en` 0.2.3 carry them: in the public domain (the lists under
the Open Data Commons Public Domain Dedication, what they hold under CC0 1.0). Left out are names of fewer than three letters or with a
hyphen.
