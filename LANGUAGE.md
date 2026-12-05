# synaptic: semantic and programmatic code in one language

> **Status (2026-12-05).** The language is used for one program: the English grammar agent's program (`english_oxford.hpp`,
> English as the Oxford grammars describe it). Its facts
> are written into the qecga grammar memory (`qecga/grammar.hpp`); its grammar rules compile into automata walked
> there (`code.hpp`: rules, their automata and readings); and each rule's actions are compiled into a memory of facts
> of their own and run by walking it (`qecga/acts.hpp`). No interpreter of the code layer is left: a program's code is
> its rules, and an action is a list, a quotation, a function, an application or a name. The bindings, pipelines,
> compositions, matches, conditionals and builtins described below are the language's design as recorded; the reader
> still parses them (`syntax.hpp`), and a program that uses them outside a rule's action is refused.

The owner's direction:

> "The synaptic elliptic CGA operator grammar language should be a mix of semantic and programmatic code, like ANTLR or
> Microsoft's expression concept, mixed with modern programmatic functional languages, F# or similar."

synaptic has two layers in one program. Everything either layer does ends in elliptic CGA: either a program for
compute's machine (`Load`, `Turn`, `Ask`, `Snap`, `Test`), or a fact the network learns.

| | The semantic layer | The code layer |
|---|---|---|
| Says | What the memory knows | What a program does with it |
| Made of | Facts, queries, tests, definitions, reasoning (README) | Bindings, functions, pipelines, matches, quotations, grammar rules |
| Kept | Facts and definitions, as meaning, in the image | Nothing: it lives as long as the interpreter, never in the image |

Any program written before the code layer means exactly what it meant. A statement is code only when it says so: it
uses a string, `|>`, `>>`, `->`, `=`, `|`, `[`, `]`, `<@` or `@>`, `if … then`, `match … with`, or it names something a
`let` bound. Writes and code items are taken in order. The reads between them still run all at once on the agents.

## From F#: values, functions, pipelines

```
let p = penicillin                    # a binding: the program's, never the memory's
let causes = kill >> cause            # '>>' composes operators: kill . cause (and functions, as in F#)
p |> kill |> cause                    # '|>' applies: an operator applied to a concept is the query (x v ?)
let killers = fun x -> ? kill x       # a function; `let f x y = …` for short, curried
killers bacteria                      # an application
match p |> kill with                  # a query matched on its first answer; a test on yes / no / unknown
| bacteria -> "an antibiotic"
| _ -> "something else"
if antibiotic kill virus? then "kills" else "spares"
map killers [bacteria; virus]         # lists; map and filter over a list, or over a query's answers
penicillin |> kill |> is bacteria     # is: the query made a test -- penicillin kill bacteria?
```

A function's body, and any statement in code, may be a statement of the semantic layer. The code's bindings are
substituted into it: `fun s -> s kill bacteria` writes a fact for whatever `s` is given.

## From .NET's expression trees: statements as data

A query is a value: its tree, not yet run. It is run when its answer is needed (said, matched, listed), and compiled to
one machine program however it was built. `penicillin |> kill |> cause`, `(penicillin kill ?) cause ?`,
`penicillin (kill . cause) ?` and `p |> causes` are one program, `Load penicillin; Turn kill; Ask; Snap; Turn cause;
Ask`, with the same answers (`tests/test_code.cpp`). None of them answers penicillin, the concept the program loaded
(#15).

A quotation, `<@ statement @>`, holds any statement as data, a write included. Nothing in it is done until it is run.

| | |
|---|---|
| `show v` | the tree, as it would be written |
| `compile v` | its machine program (a write: its turns) |
| `simplify v` | the tree rewritten by laws that keep the program: brackets opened, inverses taken down to the verbs (`(a . b)^` is `b^ . a^`) |
| `run q` | the quotation done: a write written, a read run |
| `inverse o` | the operator's inverse, in normal form |
| `answers r`, `top r` | a query's answers as names; its first |

`simplify` does not cancel `v . v^`. A read goes through the concept between two terms, so
`penicillin kill . kill^ ?` asks what else kills what penicillin kills, not for penicillin. Only laws that hold on every
memory are used.

## From ANTLR: a grammar's rules

```
rule np =
  | "the" n -> n
  | n -> n
rule sentence =
  | s:np "kills" o:np         -> s kill o      # an action: a write
  | s:np "does not kill" o:np -> s kill! o
rule question =
  | "what does" s:concept "kill" "?"      -> s kill ?    # a read
  | "what" v:operator "the"? o:concept "?" -> ? v o
parse sentence "Streptomycin kills the bacteria."
parse question "What does penicilin kill?"    # penicilin read as penicillin: the name nearest it
```

**What an alternative is made of:**

- **Words** (`"…"`), matched as written, case aside.
- **Captures:**
  - `x` captures any word.
  - `x:concept` and `x:operator` capture a word the memory names. The word is read as the memory's name nearest it in
    the network's space, inside that name's cell (compute's `Lexicon`), so a misspelling or an inflection can still
    land.
  - `x:R` captures a match of rule R.
- **Repetitions:** `?`, `*` and `+` apply to a word or a capture. A repeated capture is a list.

**How a sentence is matched:**

- `parse r "text"` splits the text into words (`?` and `!` are words of their own) and matches them all.
- The first alternative that matches wins (ordered choice, as in a PEG), with backtracking inside it.
- Only then are the actions run. An alternative tried and let go writes nothing.
- A text no alternative matches gives `no parse`.

The text given to `parse` is read and let go. Only the facts its actions write are kept, and those are meaning, as
any write's are.

## Reference

| Value | Made by | Said as |
|---|---|---|
| a name | a word the code does not bind | the name (a concept or an operator, by how it is used) |
| a string | `"…"` | its text |
| an operator | `a >> b`, `inverse o` | `a . b` |
| a read | a query, test or reasoning in code; `x \|> v` | its answer, when needed |
| a quotation | `<@ … @>` | `<@ … @>` |
| a function | `fun x -> …`, `let f x = …`, a built-in given fewer arguments | its source |
| a list | `[a; b]`, `answers r`, `map`, `filter` | `[a; b]` |
| a rule | `rule r = …` | `rule r` |

**Built-ins:** `show`, `compile`, `run`, `answers`, `top`, `map`, `filter`, `is`, `simplify`, `inverse`,
`parse`, `words`. In code, these names are functions. A `let` of the same name hides one.

**Reserved:**
- In code: `let`, `fun`, `match`, `with`, `if`, `then` and `else`, except as a role (`treat@with`). `rule` is reserved
  only at a statement's start.
- In semantic lines nothing is reserved. A fact whose subject is `match` stays a fact.

**Types** are checked as the code runs. Applying a string where a concept goes says so, with its line.

## Not there yet

- **No type inference before the code runs.** Each value has a type; mistakes are found when they are reached.
- **No recursion between functions** (`let rec`). Rules can name themselves and each other, up to 32 deep.
- **No left recursion in rules.** A rule that starts with itself fails; write it right-recursive.
- **Patterns are names, strings and `_` only.** There is no taking a list apart.
- **Code runs on the program's own thread.** A `map` over many reads runs them one after another, not on the agents.
- **In the repl, a statement is one line.** Write a `match` on one line there.
- **Rules are not yet operators in the space.** Matching is symbolic; only typed captures read words through the
  network's space. The further step in the other handover is a rule compiled to a composition of versors, one
  alternative a choice between caps, so reading text and answering would be one thing. It is not built.
- **The answers are still bounded by the memory's geometry.** Code reads what the semantic layer reads. The review's
  #19 (verbs nearly direction-blind) limits every answer, however it is asked.

## The owner's rule

- **No source is kept: met.**
  - The code's bindings, strings, functions and rules never reach the image. `tests/test_code.cpp` writes the same facts
    plainly and through code (bindings, functions, a rule, an unrun quotation, a string) and checks that the two images
    are the same bytes.
  - Text given to `parse` is let go once read.
- **Meaning only, grouped by meaning: met.** What code writes are facts and definitions, kept as any are: once each,
  grouped by concept.
- **No links back to sources, no counts: met.** Nothing records which code, rule or text wrote a fact. Nothing is
  counted.
- **Ask before deviating:** nothing here keeps document content, granularity or a link.
- **What this does not show:** that a rule set reads real English well. The rules here are small and written by hand,
  and English as a library written in synaptic is still to come.
