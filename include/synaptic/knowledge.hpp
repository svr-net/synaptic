// synaptic -- the knowledge: the engine over a store of capsules. Text is read into the memory (synaptic/english.hpp),
// learned, and kept as a capsule -- the unit of knowledge, meaning only (capsule/capsule.hpp) -- on a branch of the store
// (svr-net/store's git store); a question is read into the read it asks and answered by the memory.
//
// Branches: an ingest writes `main`; one from the chat writes `local`, seeded from main; a session serves `local` when
// it holds a capsule, else `main`. Beside the capsule: `p/<key>` (how far an ingest has read a source: scripts resume
// from it). A branch holding another
// format is never served or grown: it says it is "not a store of facts in this format" (what ui's deploy looks for to
// rebuild).
//
// The compression adapts (the owner's): no bound of bytes. A capsule is the memory grouped by meaning -- concepts at
// one point one concept, their facts one fact -- each point in the fewest bits it needs (Interpreter::kept); the more
// the memory groups and its compiled operators answer, the less it keeps of what was read. An ingest reads on from the
// capsule it kept, and from nothing else.
//
// A verdict on an answer is kept as meaning: accepted, its fact written; rejected, its denial -- learned with the rest.
// Nothing is counted; no text, no order of reading, no link to a document is kept.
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
  // Records streamed into `main` or, from the chat (`ui`), into `local`.
  std::unique_ptr<synstore::Ingestor> ingest(bool ui);
  // How far an ingest has read a source (`key`: letters, digits, '.', '_', '-'), committed with its next batch at p/<key>.
  static void mark(synstore::Ingestor& ingest, const std::string& key, const std::string& value);
  std::unique_ptr<synstore::Session> session();
  // The verdict on the answer `answerId` (a session's lead) to `question`: accepted, its fact kept; rejected, its denial.
  void witness(const std::string& question, std::uint64_t answerId, bool accepted);
  // The store as its knowledge alone: no history, one pack.
  void compact();
  // The parts the store on `branch` is kept in (every segment's, by the store's listing alone: nothing read) -- what
  // a page shows of a store's size, at once at any size. 0: it holds nothing.
  std::size_t parts(const std::string& branch);
  // Every branch kept in an earlier segment format given this one's object index, so sessions read it concept by
  // concept: in passes within SYNAPTIC_MEMORY_LIMIT, resumable. (An ingest does it at its first write.) Not while
  // another process writes the store.
  void upgrade();
  struct Branch {
    std::string name;
    bool present = false;
    std::string tip, codec;
  };
  std::vector<Branch> stat();
  std::string serve_branch();
  Summary summary(const std::string& branch);
  std::vector<Listed> listed(const std::string& branch);
  // A branch's capsule as a program of the language: its definitions and facts, a statement a line -- run on an empty
  // memory, it gives the capsule's memory again (Interpreter::source).
  std::vector<std::string> program(const std::string& branch);
  // A program of the language run on a branch's capsule: its concepts are the program's, its reads answered a line
  // each (`compiled`: the machine's program for each instead). What it writes is learned for the run and not kept.
  std::vector<std::string> interpret(const std::string& branch, const std::string& text, bool compiled);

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
