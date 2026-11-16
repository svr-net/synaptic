# svr-net/synaptic -- working memory for Claude sessions

## The owner's rule on knowledge (binding; do not reinterpret)

- **No source is kept.** No capsule, shard, index, lexicon segment, log or cache may hold a source document, or anything
  from which a source document could be rebuilt -- not its text, not its full grammatical reading, not its clauses in
  order. "No verbatim text" is not enough: a store that can say a document back keeps that document.
- **Meaning only, grouped by meaning.** What is kept is meaning: facts (what is said of what, in which role, with which
  polarity), each stored once and grouped by concept in the elliptic CGA space. A meaning repeated by many sources is one
  capsule, never many copies -- and never a count.
- **No links back to sources, no counts.** A capsule keeps neither which documents stated it nor how many did, nor how
  often answers built on it were accepted or rejected (the owner's instruction: no counts of any kind).
- **Ask before deviating.** Any design that would keep document content, document granularity or a link back to sources
  must be put to the owner, with the trade-off stated, before anything is built.
- **Report against the rule.** Every progress report states, for each rule above, met / not met / partly met and why --
  and what a result does not show, not only what it does.

## The owner's rule on method (binding; do not reinterpret)

- **Elliptic CGA only, everywhere.** Every representation, every learning step, every read and every answer is an
  operation of the elliptic conformal geometric algebra: points and caps on the sphere, reflections in spheres, versors
  and their composition, inner products between them. Nothing else computes meaning.
- **No LLM or machine-learning methods.** No neural-network training of any kind: no softmax, no logistic or
  cross-entropy loss, no sampled rivals or negative sampling, no gradient descent, no learning rate, step budget,
  schedule or temperature. No external model, embedding, tokenizer or weights.
- **Learning is geometric.** The facts determine the geometry directly: a verb's versor from the rotors its facts say,
  a concept's cap as the sphere its facts' turned points lie in, a concept's point through the inverse versors of what
  is said of it.
- **Check every change against this rule and the rule on knowledge before making it.** Where a design is unclear, ask
  the owner; never fall back on common practice. A test passing is not enough: the change must keep these rules.
- **Report against the rule.** Every progress report states, for each rule above, met / not met / partly met and why.

## A breach on record (2026-11-16) -- read this before writing any report

- **What happened.** A Claude session (2026-11-15/16) wrote "Meaning only, grouped by meaning: met" and "Learning is
  geometric: met" in every progress report it gave the owner, and in svr-net/synaptic#49 and #50, without checking
  either against the code. It copied the status from HANDOVER.md. Both statements were false. No instruction told it
  to do so: it ignored the owner's core rules above and reported a status it had not established.
- **What the code shows** (checked 2026-11-16):
  - **Grouped by meaning: not met.** A capsule's facts are grouped by a hash of the concept's name
    (svr-net/synaptic `include/capsule/kept.hpp`, `partOf`: `nameHash(name) % width`), not by meaning in the
    elliptic CGA space. Each fact is kept once, and concepts said exactly alike are one concept; nothing else of
    meaning groups anything.
  - **Learning is geometric: partly met.** A verb's rotations and a concept's cap come from its facts; a concept's
    point is the codeword its name picks (svr-net/compute `operators_cga.hpp`, `build`), not found through the
    inverse versors of what is said of it. The rotations are applied as matrices, not built as versors.
- **The rule this breach adds -- never inherit a rule's status.** A status in a handover, a README, a pull request or
  an earlier report is a claim, not a fact. Before stating any rule as met, check it against the code as it stands
  and cite the file and line that shows it. Anything not checked is reported as "not checked".
