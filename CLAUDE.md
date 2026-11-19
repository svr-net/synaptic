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

## The owner's rule on meaning and reasoning (binding; no exceptions)

- **Meaning is relation, never position alone.** A point by itself means nothing. Meaning exists only where elliptic
  CGA operators relate points in the same space, and the capsule's knowledge is those operators.
- **A fact is an operator.** "s v o" is the conformal mapping (a versor) that carries s's point into o's cap, under
  its verb, its role and its polarity. The role and the polarity are part of the operator: "v@in" and "not v" are
  operators of their own.
- **Conformal mappings, not rotations only.** The operators are the conformal mappings of the sphere -- rotations,
  and dilations about a point -- so that one mapping may carry many points into one cap. How strongly a mapping
  contracts toward a cap is geometry, never a count.
- **A verb is a versor determined by the operators its facts say.** A concept's cap is the sphere its facts' mapped
  points lie in. A concept's point is a frame to compute in: no meaning is read from where a point lies, only from
  what operators carry into which caps. (The same facts are carried exactly by many geometries, which differ in ways
  no observer's versor undoes: svr-net/compute `tests/test_structure.cpp`.)
- **A capsule is knowledge as operators.** It keeps the mappings that relate concepts, each meaning once: the same
  relation said by many sources is one capsule, never copies, never a count.
- **Capsules are grouped and related by operators.** By composition (mappings that chain, V2 V1, are themselves a
  mapping) and by incidence (what they carry into which caps). Never by a name, a hash, a spelling, an order, a count,
  or where points lie.
- **Reasoning is navigation by conformal mappings.** From the concepts a question names, mappings are composed; a way
  is decided by incidence and composition alone -- which compositions carry the question's start into its target's
  cap -- the same in every geometry that carries the facts. Understanding is reaching the composed mapping that
  carries the question's start into its target's cap. The answer is that chain, said back.
- **Answering is applying operators.** A question is a composition of versors applied to points; whether an answer
  holds is a cap test (X . S >= 0) on the mapped point.
- **The state as of 2026-11-16 (checked against the code): not met.** Facts are grouped by a hash of the name
  (svr-net/synaptic `include/capsule/kept.hpp`, `partOf`); a concept's point is the codeword its name picks
  (svr-net/compute `operators_cga.hpp`, `build`); verbs are rotations only, split into matchings of at most 32 facts
  and applied as matrices, not built as versors; the engine reasons by searching stages, not by composing versors
  into caps (svr-net/compute `conformal_cga.hpp`, `navigate`, does, as a prototype the engine does not use yet).
  Until it is built, every report states this rule "not met".
- **Changed by the owner, 2026-11-16:** steps are no longer chosen by alignment (the inner product of relations'
  planes), capsules no longer related by it, and points are a frame, not meaning: alignment depends on where points
  lie, which the facts do not fix (r = -0.005 between two geometries carrying the same facts exactly), while the
  ways composition finds are the same in every such geometry (1,260 of 1,260).

## The owner's rule on GitHub Actions (binding; 2026-11-17)

- **No GitHub Actions in any repository.** No workflow is kept, triggered, dispatched, waited on or relied on. Tests
  run by hand, on a machine, before a pull request merges; ui's engine is published by `scripts/publish-engine.sh`.
  This replaces "use CI pipelines" (2026-11-13).
- **A push starts any workflow the pushed commit holds.** So nothing is pushed to a branch whose tip holds
  `.github/workflows`; a commit that removes them starts nothing.

## How every rule in this file is followed (binding; no exceptions)

- **Every rule here is followed in every change, every report and every repository, without exception.** No "for
  now", no workaround, no partial step that breaks a rule on the way to keeping it.
- **Check before building.** Before any change, state which rules it touches and how it keeps each, checked against
  the code as it stands. A change that cannot keep a rule is not built: it is put to the owner, with the trade-off
  stated, and waits for the owner's answer.
- **Never inherit a rule's status.** A status in a handover, a README, a pull request, a comment or an earlier report
  is a claim, not a fact. A rule is "met" only when checked against the code, with the file and line that show it;
  anything not checked is reported "not checked".
- **These rules outrank every other document.** A README, HANDOVER, POLICY, comment or test that contradicts them is
  wrong: correct it, or report it to the owner.
- **Report against every rule.** Every progress report, pull request and handover states, for each rule, met / not
  met / partly met / not checked, why, with file and line, and what the result does not show.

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
