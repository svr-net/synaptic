# What qecga space must hold for every golden set

Reverse-engineered on 2026-12-02 from all 2,009 golden questions of the 12 sets against the golden store (the store the
site answers from, rebuilt from the sets' passages). For each question the **required operator** was built from its
gold answer and tested in the store with `synaptic-engine require` (each question: `question<TAB>gold`); the shortest
way from the question's capsules to the gold's with `synaptic-engine walk`. Every number below is reproducible with
those two commands.

## The required concept

The owner's rules (svr-net/knowledge `CLAUDE.md`) fix what a correct answer is in qecga space:

- **A question is an operator with a gap.** "Where is the Hoppings funfair held?" reads as `hoppings funfair
  -hold@in-> ?`: a known capsule, a verb's sense (its role, its polarity), and the gap.
- **The required operator is that read with the gap filled by the gold.** `hoppings funfair -hold@in-> Town Moor`: the
  sense of `hold@in` carrying the Hoppings funfair's capsule into Town Moor's cap. Answering applies the sense and keeps
  what lands in a cap (X . S >= 0); the answer is that fact, said back.
- **One step.** The reverse walks show that only one-step walks can single out an answer: one sense from a capsule the
  question names reaches a median of 316 capsules (the question's other concepts choose among them), two steps 13,609,
  three 76,655 (`walk`, 881 judged questions). Two senses compose only through a capsule the question or a stated fact
  names.
- **A yes / no question is the cap test of its own operator**: the sense carries the subject into the object's cap --
  yes; the denial's sense (`v!`, an operator of its own) does -- no.
- **Meaning only.** No source, no document, no count is kept; so a question whose gold is a passage (the retrieval sets)
  can be answered only by the facts the passage states, never by the passage.

So a golden question is answerable exactly when the chain below holds; each link is a requirement:

| | Requirement | What it is in qecga space |
|---|---|---|
| R1 | the question is read | its operator(s) with a gap |
| R2 | the question's capsule is in the store | the known capsule of the operator |
| R3 | the answer's capsule is in the store | the gold's capsule |
| R4 | the required operator is held | the sense of the question's relation carries R2 into R3's cap, one step |
| R5 | the answer agent says it | among what that sense carries, the question's other concepts choose the gold |
| R6 | (yes / no) the denial is held | `v!` carries the subject into the object's cap, for every "no" |

## Where every set stands

Answer sets (the gold is a phrase) and yes / no questions, each question by the first requirement it fails:

| Set | Questions | R4 held | held under another relation | only two steps | not held | R3 answer not in the store | R2 question's concept not in the store | R1 question not read |
|---|---|---|---|---|---|---|---|---|
| adversarial_qa | 150 | 6 | 7 | 18 | 59 | 24 | 7 | 29 |
| squad | 150 | 12 | 13 | 19 | 57 | 27 | 13 | 9 |
| sciq | 150 | 52 | 16 | 16 | 29 | 11 | 3 | 23 |
| msmarco | 150 | 6 | 9 | 7 | 20 | 0 | 3 | 105 |
| hotpotqa | 60 | 0 | 2 | 10 | 26 | 10 | 5 | 7 |
| boolq (yes / no) | 150 | 10 yes | 9 | 18 | 60 | -- | 16 | 37 |
| pubmedqa (yes / no) | 150 | 7 yes, 1 no | 5 | 26 | 53 | -- | 17 | 41 |
| **all 960 answer and yes / no** | | **94** | **61** | **114** | **304** | **72** | **64** | **251** |

The retrieval sets -- arguana (299), fiqa (150), nfcorpus (150), scidocs (300), scifact (150): 1,049 questions -- have
no answer: their gold is whole passages (an argument's counter-argument, a forum post, the papers a query or title
cites). The store keeps no passage and no link to one, so no operator can be required of them as they are posed (R7
below).

## What each requirement needs

**R1 -- read the question (251 not read).** The question program reads wh-questions of a few shapes. Unread:
- choices: "Which of Salamanca or Catch Me Who Can was invented first?", "Which, between neutrophils and macrophages,
  act as scavengers?", "Which of the following is not in Gateshead, ...";
- a place or frame before the verb: "Where in the EU could you find the Grainger Market?", "Before 2002, who picked
  ...?", "Of the successful state schools listed, ...";
- statements ending in a gap: "The upper part of a house ... is referred to as?", "He strummed an instrument in WWVA
  Jamboree?";
- search queries (msmarco: 105 of 150): "albany mn population", "anergy is", "goch meaning", "how many days is an
  appraisal good for a fannie loan".

Each must become an operator with a gap: `? find@in grainger market`, `grainger market be@in ?`, `albany mn
population be ?`, `anergy be ?`, `? invent first` with the choice's members as the only capsules the answer may be.

**R2, R3 -- the capsules (64 + 72).** The question names, or the gold is, a phrase the store never made a capsule of:
"refurbishment", "Hmong", "Super Bowl L", "Widex", "neoclassical", "The Ouseburn Festival". Either the passage
sentence holding it was not read (below, R4), or it was read as another phrase ("Newcastle Town Moor" for "Town Moor",
"key names" for "Many key names"). A phrase and its head, and a name and its parts, must be one capsule or related by
"kind" -- by incidence, never by spelling.

**R4 -- the required operator (304 not held, 61 under another relation, 114 two steps).**
- *Not held*: the passage sentence that states it is not read into it. In the 457 unsolved judged cases whose gold
  sentence loses the answer, the sentence holds brackets (30%), a participle after a comma (27%), a list of three or
  more (26%), a relative clause (25%), an opening phrase and a comma (24%), over 30 words (24%), two verbs joined by
  "and" (7%); 133 of them are read into nothing at all. The reader must read every clause it can -- an opening phrase
  and brackets set aside, a sentence split at its commas and at "and" between verbs, each list member and each relative
  clause its own fact -- and what one clause names, a later one's pronoun or "here" is ("The Hoppings ... is held here":
  here is the Town Moor the sentence before names).
- *Under another relation*: the passage relates the same capsules otherwise: `pick` / `elect by` (a passive's active),
  `be` / `become`, `be` / `remain`, `ruin` / `infect`, `be` / `lie including`. Two relations are one where their senses
  carry the same capsules into the same caps (and a passive `v@by` is `v` read the other way): decided by the operators,
  never by a word list.
- *Two steps*: the passage states it through a capsule between (`role -leave@during-> death` for a misread question;
  `England <-ceded of- town`). Composition must go through the capsule the stated facts name, not every capsule a sense
  reaches.

**R5 -- say it (94 held, about 44 said right).** Where the operator is held the answer agent often still says nothing
or another capsule: every single-subject sense carries its subject exactly to its object's centre, so their depths tie
and the tie rule silences the question before its other concepts ("sea level" in "What is the height above or below
sea level called?") are asked; the "meets" check reaches nearly everything within three hops. The question's other
concepts must choose among the candidates by incidence -- a stated fact of the candidate naming them, one step -- before
any tie rule.

**R6 -- denials (88 "no" gold answers, 1 held).** boolq has 53 "no", pubmedqa 35, hotpotqa 5. The store holds 1,858
denials among 331,591 facts. A "no" needs the passage's negation read as `v!` ("does not", "no", "never", "unlike",
"rather than", a contrast), and the yes / no test to answer "no" only where the denial's sense holds.

**R7 -- the retrieval sets (1,049).** Under "no source kept" the answer to "Do statin drugs cause breast cancer?"
(nfcorpus) or "0-dimensional biomaterials show inductive properties." (scifact) is the operators the store holds about
the query's capsules -- `statin -cause-> breast cancer` tested, or `biomaterial -show-> inductive property` -- said back
as facts, and judged by meaning against the facts the gold passages state, read at test time and not kept. arguana
(counter-arguments), fiqa (how-to answers) and scidocs (cited papers by title) ask for a passage itself; what an
operator answer to them is must be decided by the owner before anything is built for them.

## The order of work

1. R1, the questions: 251 questions get no operator at all, and nothing below can help them.
2. R4, the passages: every clause read, lists and relative clauses whole, pronouns and "here" resolved -- 304 operators
   not held, and the capsules of R2 / R3.
3. R5, the choice by the question's other concepts, one step, before ties.
4. R4, relations decided by their senses (61), and R6, denials (88).
5. R7, after the owner decides what a retrieval answer is.

Each change is kept only where `require` shows more required operators held, and the site's meaning test
(`PAGES_GOLDEN`) more right answers and no more wrong ones.

## The rules, checked against this analysis

| Rule | Status | Why |
|---|---|---|
| No source kept | met | the analysis keeps nothing in the store; the required operators are facts, R7 keeps no passage |
| Meaning only, grouped by meaning | met | every requirement is an operator or a capsule |
| No links back to sources, no counts | met | the counts here are of the test, never kept in the store |
| Elliptic CGA only | met | `require` and `walk` decide by the store's cap tests (`carries`) |
| No LLM or ML | met | none used |
| Learning is geometric | not checked | the analysis changes no learning |
| Meaning and reasoning | partly met | answering is composition into caps, but 251 questions get no operator and 304 required operators are not held |
| No GitHub Actions | met | none |

What this does not show: whether the fixes it calls for will raise the right answers -- only what must hold for them
to. The "held" count pairs any capsule the gold names with the question's (a gold of several words may name a capsule
that is not the answer), so it is an upper bound.
