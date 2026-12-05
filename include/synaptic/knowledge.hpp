// synaptic -- the knowledge: the engine over a store of meaning capsules (qecga/live.hpp: elliptic CGA multivectors, the
// owner's rule). Text is read into facts by synaptic's English program (synaptic/english.hpp); each concept becomes a
// capsule on a branch of the store (svr-net/store's git store), each fact a rotor between two capsules' points; a
// question is answered by the agents' micro-programs over the capsules it reaches -- cap tests, composition, navigation
// -- and every answer decomposes into the facts it was reached by.
//
// Branches: an ingest writes `main`; one from the chat writes `local`, seeded from main; a session serves `local` when
// it holds a store, else `main`. Beside the facts: `p/<key>` (how far an ingest has read a source: scripts resume from
// it). A branch holding another format (a capsule store among them) is never served or grown: it says it is "not a store
// of facts in this format" (so a store of another format is ingested again, never served as empty).
//
// The same records in any order give the same store, byte for byte. A verdict on an answer is kept as meaning: accepted,
// its fact kept; rejected, that fact taken out and its denial kept. Nothing is counted; no text, no order of reading, no
// link to a document is kept.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "synstore/git_store.hpp"
#include "synstore/store.hpp"

namespace synaptic::knowledge {

// Whether `branch` holds a capsule (of the format this engine keeps).
bool present(synstore::GitStore* git, const std::string& branch);
// The format a branch must hold to be served or grown.
const char* format();
// Whether this engine reads a store kept in `codec` (its own, or one an earlier engine kept).
bool readable(const std::string& codec);

// A session over a branch's capsule: answer, and name what an answer's support names.
std::unique_ptr<synstore::Session> open_session(synstore::GitStore* git, const std::string& branch);
// An answer in a conversation: a referring word in the question ("it", "he", "their") read as what the conversation's
// questions last named; `resolved`, the question as read, when that changed it.
struct ConversedAnswer {
  synstore::Answer answer;
  std::string resolved;
};
ConversedAnswer converse(synstore::Session& session, const std::string& query, std::size_t k, const std::vector<std::string>& context);

// An answer judged by meaning against a gold one (the answer agent's OP_JUDGE, qecga/live.hpp, Session::judge), as one
// JSON object: {"meaning", "said", "answered", "gold"}; meaning "uncheckable" where the session judges nothing.
std::string judged(synstore::Session& session, const std::string& question, const std::string& gold, const std::string& answer);

// The questions a text's own facts answer, as one JSON object {"questions": [{"q", "gold"}...]}: each fact the grammar
// memory reads in the text that the program's "sayWhatIs" asks (english.hpp, askedOf), the question as it says it,
// the gold every object the text's facts so asked give it, said as one list (english.hpp, listedOf) -- each question
// once. Read by the grammar memory alone: nothing is written to a store.
std::string questions(const std::string& text);

// A branch's capsule as an operator sees it.
struct Summary {
  std::uint64_t bytes = 0, concepts = 0, operators = 0, facts = 0, definitions = 0;
  std::uint64_t aliases = 0;                        // the names read as another's (grouped by meaning)
  int qubits = 0, bits = 0;                         // its geometry: 2^qubits dimensions, the bits a coordinate of a point
  std::uint64_t wide = 0;                           // ... and the caps that hold more than their own point
};
struct Listed {
  std::uint64_t id = 0;
  std::string said;   // a fact, in its own words
};

class Store {
 public:
  static std::unique_ptr<Store> open(const std::string& local, std::string* err);
  ~Store();
  // Records streamed into `main` or, from the chat (`local`), into `local`.
  std::unique_ptr<synstore::Ingestor> ingest(bool local);
  // How far an ingest has read a source (`key`: letters, digits, '.', '_', '-'), committed with its next batch at p/<key>.
  static void mark(synstore::Ingestor& ingest, const std::string& key, const std::string& value);
  // What an ingest was given read into facts now (a document sent in parts, each read as it arrives).
  static void readNow(synstore::Ingestor& ingest);
  std::unique_ptr<synstore::Session> session();
  // The verdict on the answer `answerId` (a session's lead) to `question`: accepted, its fact kept; rejected, its denial.
  void witness(const std::string& question, std::uint64_t answerId, bool accepted);
  // The store as its knowledge alone: no history, one pack.
  void compact();
  // The concepts the store on `branch` holds: each shard's capsules found by their first lines alone (nothing parsed),
  // and an earlier store's capsule files, a capsule each -- what a page shows of a store's size. 0: it holds nothing.
  std::size_t parts(const std::string& branch);
  // Every branch kept in an earlier segment format given this one's object index, so sessions read it concept by
  // concept: in passes within SYNAPTIC_MEMORY_LIMIT, resumable. (An ingest does it at its first write.) Not while
  // another process writes the store.
  void upgrade();
  // Every head built from what is said of it: verbs' versors from their facts, points settled through them, caps the
  // spheres their facts' carried points lie in (qecga/live.hpp settle).
  void settle();
  struct Branch {
    std::string name;
    bool present = false;
    std::string tip, codec;
  };
  std::vector<Branch> stat();
  std::string serve_branch();
  Summary summary(const std::string& branch);
  std::vector<Listed> listed(const std::string& branch);
  // A branch's facts, a statement a line, as the language writes them.
  std::vector<std::string> program(const std::string& branch);

 private:
  struct Impl;
  explicit Store(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

// A session's requests, one TAB-delimited line each, answered as one JSON line (synstore/wire.hpp):
//   answer <k> <q> / converse <k> <q> <turn>... / close
class Protocol {
 public:
  explicit Protocol(std::unique_ptr<synstore::Session> session) : session_(std::move(session)) {}
  std::string respond(const std::string& line);   // "" for close

 private:
  std::unique_ptr<synstore::Session> session_;
};

}  // namespace synaptic::knowledge
