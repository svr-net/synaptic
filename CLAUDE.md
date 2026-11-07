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
