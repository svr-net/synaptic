# synaptic -- handover

Encode and decode meaning with elliptic CGA micro programs, with reasoning driven by conformal mappings (CLAUDE.md, the
owner's rule). No LLM of any kind, no word statistics, no training.

## The state (2026-11-20)

- **One engine: qecga** (`include/qecga`). It handles the knowledge store, the reasoning and the English reader's
  memory. It replaced the earlier engine and dependencies, which are deleted:
  - the synaptic interpreter (`synaptic.hpp`), its backend and actor runtime;
  - compute's adaptive operator network, its machine, its kernels and the GPU path;
  - the legacy capsule format (`capsule/capsule.hpp`);
  - the language's command-line interpreter and examples, and the `interpret` engine command.
- **The store** (`live.hpp`, codec `qecga-1`):
  - `q/c/<key>`: one capsule per file, its multivector held exactly, with its classes and its facts both ways;
  - `q/w/<word>`: the word index;
  - `q/p`: the predicates.

  Earlier stores (`operators-3`, `-4`, `-5`) are upgraded in place.
- **Answers** come from the actors' micro programs (`actors.hpp`). A session passes through the steps said, wider,
  converse, no role, roles and composed, then navigates. A polar question says "no" where a denial holds at either end.
- **The English reader** (`english.hpp`, its program `english_syn.hpp`) runs on `grammar.hpp`.
  - Words, classes and verb forms are capsules, and lexicon facts are rotors.
  - Class membership is the cap test of the point that "be" carries.
  - Each rule's automaton is a store of states (capsules) and steps (rotors).
  - The walk keeps the deepest readings ending in the cap of "accept". Ties go first to the fewest turned words (a word
    read as itself rather than through a class), then to keeping to phrases, then to the states' points' inner products.
  - Two grammar additions came with it. "have", "has" and "had" as verbs now also emit the facts of their prepositional
    phrases. A question "S have ... what" asks `S have ?`.

## Measured (2026-11-20)

- **Tests:** synaptic's 7 suites pass: say, qecga (274 checks), qecga-cli (14), knowledge, cli (30), policy and
  policy-engine.
- **Reader vs the old interpreter** (`reader-dump`, every golden set's questions and passages):
  - questions: 1,964 of 2,029 read identically;
  - passages: 90% of the 244k facts identical.

  The rest differ only where two readings tie in every measure. The old engine broke those ties by its codewords'
  inner products, which was arbitrary.
- **Golden sets** (the same passages and questions, the engine answering):

  | reader | holds | y/n |
  |---|---|---|
  | new | 67/784 | 11/286 |
  | old | 67/784 | 12/286 |

  - Answer time on a small set's questions: 0.3 s against 2.9 s. The old reader's 1.8 s warm-up (learning its
    operator network) is gone.
  - Reading the 13 MB of golden passages: about 25 s on 4 cores against about 4 min.

## What is not done

- Answer quality is low on the golden sets: most is lost in reading English into facts. The reader's known faults:
  - a noun that is also a listed verb is read as the verb;
  - a participle after a copula is read as an identity;
  - a noun phrase's head is its last word.
- Readings that tie in every measure are still chosen by the states' inner products, which follow from where the
  states' keys place them: a fixed choice, not a meaningful one.
- The synaptic language (`syntax.hpp`, `code.hpp`, LANGUAGE.md) now runs only as the English program's rules. There is
  no general interpreter for programs of the language.
