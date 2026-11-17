// operators/store.hpp -- the knowledge store as operators: facts grouped by operator, each once, on a branch of the git
// store; and a question answered by the programs of the facts that touch the concepts it names, built for it.
//
// On the branch (format "operators-1", at c/codec):
//   o/concepts         a concept a line: its name (with its modifiers), its name without them, how a text says it
//   o/f/<operator>     an operator's facts, a line each: subject and object, by name; its first line the operator
//                      (verb, role, denied). <operator> is the operator's own key, spelled for a path.
// Every blob is sorted (concepts by name, facts by their names): the store depends on what was said, never on the
// order it was read in -- the same records in any order, the same store byte for byte.
//   p/<key>            how far an ingest has read a source (scripts resume from it)
// Nothing else: no text, no document, no order of reading, no link to a source, no count. Grouped by meaning: each
// operator's facts together, found through the concepts they touch (incidence), never by a name's hash.
//
// Ingest reads texts with synaptic's English program (english::factsOf), as the capsule store did, and adds each fact
// once to its operator. A session reads the facts once, then for each question: the concepts it names (the way in, by
// name), the facts touching them, their programs (build.hpp: each operator in a frame of its own, its versor from its
// facts, its caps those its facts carry into), and the answer by cap tests and composition (answer.hpp).
#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "parallel.hpp"
#include "operators/answer.hpp"
#include "operators/build.hpp"
#include "synaptic/english.hpp"
#include "synstore/git_store.hpp"
#include "synstore/store.hpp"

namespace operators::store {

inline constexpr const char* kCodec = "operators-1";
inline constexpr const char* kCodecPath = "c/codec";
inline constexpr const char* kConcepts = "o/concepts";
inline constexpr const char* kFacts = "o/f/";
inline constexpr const char* kFactsDir = "o/f";   // as GitStore::list takes it: a directory, no trailing slash

// An operator's key spelled for a path: letters, digits, '.', '_' and '-' as they are, every other byte %XX.
inline std::string pathOf(const std::string& key) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (const unsigned char c : key) {
    if (std::isalnum(c) || c == '.' || c == '_' || c == '-') out += char(c);
    else out += '%', out += hex[c >> 4], out += hex[c & 15];
  }
  return out;
}
inline std::vector<std::string> fields(const std::string& line) {
  std::vector<std::string> out;
  std::size_t a = 0;
  for (std::size_t t; (t = line.find('\t', a)) != std::string::npos; a = t + 1) out.push_back(line.substr(a, t - a));
  out.push_back(line.substr(a));
  return out;
}
inline std::string lowered(const std::string& s) {
  std::string l;
  for (char c : s) l += char(std::tolower(static_cast<unsigned char>(c)));
  return l;
}

// The facts of a branch, as held in memory: the concepts, each operator's facts, and the ways in.
struct Held {
  Facts facts;
  std::map<std::string, std::uint32_t> byName;
  std::map<std::string, std::vector<std::uint32_t>> byBase, byLower;
  std::map<std::string, std::set<std::pair<std::uint32_t, std::uint32_t>>> seen;   // each operator's facts, once

  std::uint32_t conceptId(const std::string& name, const std::string& base, const std::string& said) {
    if (const auto it = byName.find(name); it != byName.end()) {
      // how it is said, whatever order the texts came in: as its name where a text spells it so, else the first spelling
      // in sort order
      std::string& now = facts.concepts[it->second].said;
      const std::string& candidate = said.empty() ? name : said;
      if (now != name && (candidate == name || candidate < now)) now = candidate;
      return it->second;
    }
    const auto id = std::uint32_t(facts.concepts.size());
    facts.concepts.push_back({name, base, said.empty() ? name : said});
    byName[name] = id, byBase[base].push_back(id), byLower[lowered(name)].push_back(id);
    return id;
  }
  // One fact, once: whether it is new.
  bool add(const Name& op, std::uint32_t s, std::uint32_t o) {
    const std::string key = op.key();
    if (!seen[key].insert({s, o}).second) return false;
    auto& slot = facts.ops[key];
    slot.first = op, slot.second.push_back({s, o});
    return true;
  }

  // Read from a branch: its concepts, then every operator's facts.
  static Held read(synstore::GitStore& git, const std::string& branch) {
    Held h;
    std::string text, err;
    if (git.readBlob(branch, kConcepts, &text, &err)) {
      std::istringstream in(text);
      for (std::string line; std::getline(in, line);) {
        const auto f = fields(line);
        if (f.size() >= 3) h.conceptId(f[0], f[1], f[2]);
        else if (!f.empty()) h.conceptId(f[0], f[0], f[0]);
      }
    }
    const std::vector<std::string> files = git.list(branch, kFactsDir, &err);
    std::vector<std::string> blobs(files.size());
    for (std::size_t i = 0; i < files.size(); ++i) git.readBlob(branch, files[i], &blobs[i], &err);
    for (const std::string& b : blobs) {
      std::istringstream in(b);
      std::string line;
      if (!std::getline(in, line)) continue;
      const auto head = fields(line);
      Name op{head.size() > 0 ? head[0] : "", head.size() > 1 ? head[1] : "", head.size() > 2 && head[2] == "1"};
      while (std::getline(in, line)) {
        const auto f = fields(line);
        if (f.size() < 2) continue;
        const auto s = h.byName.find(f[0]), o = h.byName.find(f[1]);
        if (s != h.byName.end() && o != h.byName.end()) h.add(op, s->second, o->second);
      }
    }
    return h;
  }
  std::string conceptsBlob() const {
    std::vector<std::string> lines;
    for (const Concept& c : facts.concepts) lines.push_back(c.name + "\t" + c.base + "\t" + c.said);
    std::sort(lines.begin(), lines.end());
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    return out;
  }
  std::string factsBlob(const std::string& key) const {
    const auto& [op, fs] = facts.ops.at(key);
    std::vector<std::string> lines;
    for (const auto& [s, o] : fs) lines.push_back(facts.concepts[s].name + "\t" + facts.concepts[o].name);
    std::sort(lines.begin(), lines.end());
    std::string out = op.verb + "\t" + op.role + "\t" + (op.denied ? "1" : "0") + "\n";
    for (const auto& l : lines) out += l + "\n";
    return out;
  }
  // One fact taken out (a verdict's rejection): whether it was held.
  bool remove(const Name& op, std::uint32_t s, std::uint32_t o) {
    const std::string key = op.key();
    const auto it = facts.ops.find(key);
    if (it == facts.ops.end() || !seen[key].erase({s, o})) return false;
    auto& fs = it->second.second;
    fs.erase(std::remove(fs.begin(), fs.end(), std::pair<std::uint32_t, std::uint32_t>{s, o}), fs.end());
    return true;
  }
  std::size_t factCount() const {
    std::size_t n = 0;
    for (const auto& [k, op] : facts.ops) n += op.second.size();
    return n;
  }
};

// Whether a branch holds a store of this format.
inline bool present(synstore::GitStore& git, const std::string& branch) {
  std::string codec, err;
  return git.branchExists(branch) && git.readBlob(branch, kCodecPath, &codec, &err) && codec == kCodec;
}

// ---- ingest: texts read into facts, each added once to its operator

class Ingest : public synstore::Ingestor {
 public:
  Ingest(synstore::GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)) {
    base_ = git_->tip(branch_);
    if (present(*git_, branch_)) held_ = Held::read(*git_, branch_);   // an ingest reads on from what the branch holds
  }
  void mark(const std::string& key, const std::string& value) { marks_[key] = value; }
  synstore::NodeId append(const synstore::Record& rec) override {
    batch_.push_back(rec.text);   // the text alone: a title is never read
    bytes_ += rec.text.size();
    if (batch_.size() >= 2000 || bytes_ >= (8u << 20)) flush(false);
    return 0;
  }
  void finish() override {
    flush(true);
    std::string err;
    if (committed_ && !git_->squash(branch_, base_, "ingest: meaning", &err)) throw std::runtime_error("ingest squash failed: " + err);
  }

 private:
  static constexpr std::size_t kWriteEvery = std::size_t(64) << 20;   // the text read between two commits
  synstore::GitStore* git_;
  std::string branch_, base_;
  Held held_;
  std::set<std::string> dirty_;   // operators given facts since the last commit
  std::vector<std::string> batch_;
  std::size_t bytes_ = 0, unwritten_ = 0, read_ = 0;
  std::map<std::string, std::string> marks_;
  bool committed_ = false, conceptsDirty_ = false;

  void flush(bool final) {
    read();
    unwritten_ += bytes_, read_ += bytes_, batch_.clear(), bytes_ = 0;
    if (!final && unwritten_ < kWriteEvery) return;
    unwritten_ = 0;
    std::vector<synstore::GitStore::Put> puts;
    if (!present(*git_, branch_)) puts.push_back({kCodecPath, kCodec});
    if (conceptsDirty_) puts.push_back({kConcepts, held_.conceptsBlob()});
    for (const std::string& k : dirty_) puts.push_back({std::string(kFacts) + pathOf(k), held_.factsBlob(k)});
    for (const auto& [key, value] : marks_) puts.push_back({"p/" + key, value});
    if (puts.empty()) return;
    std::string err;
    if (!git_->commit(branch_, puts, {}, "ingest: meaning", nullptr, &err)) throw std::runtime_error("ingest: commit failed: " + err);
    std::fprintf(stderr, "written: %zu operators given facts; the store holds %zu concepts, %zu facts in %zu operators (this ingest read %zu bytes of text so far)\n",
                 dirty_.size(), held_.facts.concepts.size(), held_.factCount(), held_.facts.ops.size(), read_);
    dirty_.clear(), marks_.clear(), conceptsDirty_ = false, committed_ = true;
  }
  // A concept as a text says it: its modifiers (as english::phrase orders them), then its head as the text spells it.
  static std::string saidAs(const synaptic::Concept& c, const std::string& head) {
    std::string out;
    for (auto it = c.mods.rbegin(); it != c.mods.rend(); ++it) out += *it + " ";
    return out + (head.empty() ? c.name : head);
  }
  // A batch read into facts by the English program, each text on a lane of its own; each fact added once.
  void read() {
    if (batch_.empty()) return;
    std::vector<std::vector<synaptic::english::Fact>> got(batch_.size());
    compute::lanes(batch_.size(), [&](std::size_t i) { got[i] = synaptic::english::factsOf(batch_[i]); });
    for (const auto& doc : got)
      for (const auto& f : doc) {
        const auto& st = f.fact;
        if (st.op.terms.size() != 1 || st.op.terms[0].inner || st.op.terms[0].verb.empty()) continue;
        if (st.subject.name.empty() || st.object.name.empty() || st.subject.query || st.object.query) continue;
        const auto& t = st.op.terms[0];
        const std::size_t before = held_.facts.concepts.size();
        const std::uint32_t s = held_.conceptId(synaptic::english::phrase(st.subject), st.subject.name, saidAs(st.subject, f.subject));
        const std::uint32_t o = held_.conceptId(synaptic::english::phrase(st.object), st.object.name, saidAs(st.object, f.object));
        conceptsDirty_ = conceptsDirty_ || held_.facts.concepts.size() != before;
        const Name op{t.verb, t.role, t.denied};
        if (held_.add(op, s, o)) dirty_.insert(op.key());
      }
  }
};

// ---- a verdict on an answer, kept as meaning (no count): accepted, its fact kept; rejected, that fact taken out and its
// denial kept in its place ("dog chase cat" rejected: "dog chase ! cat")
inline bool keepVerdict(synstore::GitStore& git, const std::string& branch, const std::string& s, const Name& op, const std::string& o, bool accepted) {
  Held h = present(git, branch) ? Held::read(git, branch) : Held{};
  const auto si = h.byName.find(s), oi = h.byName.find(o);
  if (si == h.byName.end() || oi == h.byName.end()) return false;
  Name denial = op;
  denial.denied = !op.denied;
  std::vector<synstore::GitStore::Put> puts;
  if (accepted) {
    if (!h.add(op, si->second, oi->second)) return false;   // held already: nothing to keep
    puts.push_back({std::string(kFacts) + pathOf(op.key()), h.factsBlob(op.key())});
    if (h.remove(denial, si->second, oi->second))
      puts.push_back({std::string(kFacts) + pathOf(denial.key()), h.factsBlob(denial.key())});
  } else {
    const bool was = h.remove(op, si->second, oi->second);
    const bool denied = h.add(denial, si->second, oi->second);
    if (!was && !denied) return false;
    if (was) puts.push_back({std::string(kFacts) + pathOf(op.key()), h.factsBlob(op.key())});
    puts.push_back({std::string(kFacts) + pathOf(denial.key()), h.factsBlob(denial.key())});
  }
  std::string err;
  if (!git.commit(branch, puts, {}, accepted ? "witness: kept" : "witness: denied", nullptr, &err)) throw std::runtime_error("witness: commit failed: " + err);
  return true;
}

// ---- a session: each question answered by the programs of the facts that touch what it names

class Session : public synstore::Session {
 public:
  Session(synstore::GitStore* git, const std::string& branch) {
    if (git && present(*git, branch)) held_ = Held::read(*git, branch);
    touching_.resize(held_.facts.concepts.size());
    for (const auto& [key, op] : held_.facts.ops) {
      const auto o = std::uint32_t(keys_.size());
      keys_.push_back(key);
      for (std::uint32_t f = 0; f < op.second.size(); ++f) {
        touching_[op.second[f].first].push_back({o, f});
        if (op.second[f].second != op.second[f].first) touching_[op.second[f].second].push_back({o, f});
      }
    }
    perQuestion_ = std::getenv("OPERATORS_PER_QUESTION") != nullptr;
    if (!perQuestion_) {   // one frame of names for the session; its programs the concepts' own, activated as asked
      space_.concepts = held_.facts.concepts, space_.index();
      std::size_t mib = 1024;
      if (const char* e = std::getenv("SYNAPTIC_MEMORY_LIMIT")) mib = std::max<std::size_t>(1, std::strtoull(e, nullptr, 10));
      limit_ = mib << 18;   // a quarter of the budget for the active programs
      programs_ = std::make_unique<Programs>([this](const std::string& k, std::uint32_t c) { return activate(k, c); },
                                             [this](std::uint32_t c) { return operatorsOf(c); });
      answerer_ = std::make_unique<Answerer>(space_, *programs_);
    }
  }

  synstore::Answer answer(std::string_view query, std::size_t k) override {
    const auto t0 = std::chrono::steady_clock::now();
    synstore::Answer out = answerOf(query, k);
    if (std::getenv("OPERATORS_EXPLAIN"))
      std::fprintf(stderr, "answer: %.0f ms (%s)\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(),
                   out.found ? out.source.substr(0, 60).c_str() : "nothing");
    return out;
  }
  synstore::Answer answerOf(std::string_view query, std::size_t k) {
    synstore::Answer out;
    const std::string q(query);
    for (const auto& words : synaptic::english::sentencesOf(q))   // the question's words the store holds no concept of
      for (const auto& w : words) {
        const std::string l = lowered(w);
        if (l == "commasep" || synaptic::english::Grammar::functionWords().count(l)) continue;
        if (!held_.byLower.count(l) && !held_.byBase.count(w) && !held_.byBase.count(l)) out.missing.push_back(w);
      }
    if (const auto rel = synaptic::english::relationOf(q)) return related(*rel);
    if (!perQuestion_) return answerByConcepts(q, k, std::move(out));
    std::size_t count = 0;
    auto named = namedBy(q);
    // a clause's answer fed on ("the animal that chased the mouse"): answered first, and the facts touching its
    // answers added, until no clause adds a concept
    for (bool grew = true; grew;) {
      grew = false;
      std::size_t n = 0;
      const Facts first = around(named, n);
      if (!n) break;
      struct {
        Space space;
      } b;
      b.space.concepts = first.concepts, b.space.index();
      Programs ps = lazily(first);
      Answerer inner(b.space, ps);
      for (std::uint32_t c : inner.clausesAnswered(q))
        if (named.insert(held_.byName.at(b.space.concepts[c].name)).second) grew = true;
    }
    Facts near = around(named, count);
    if (std::getenv("OPERATORS_EXPLAIN"))
      std::fprintf(stderr, "store: %zu concepts, %zu operators; the question names %zu concepts, touching %zu facts\n", held_.facts.concepts.size(),
                   held_.facts.ops.size(), named.size(), count);
    if (!count) return out;
    struct {
      Space space;
    } built;   // the concepts' names (the way in and out); the programs built as the reads ask for them
    built.space.concepts = near.concepts, built.space.index();
    Programs programs = lazily(near);
    Answerer answerer(built.space, programs);
    const operators::Answer a = answerer.ask(q);
    const std::string said = answerer.said(a);
    last_.clear();   // the facts this answer says, by name: what a verdict on it is kept as
    for (const auto& f : a.facts) last_.push_back({built.space.concepts[f.s].name, built.space.concepts[f.o].name, f.op});
    if (said.empty()) return out;
    out.found = true;
    out.confident = a.how == "cap test";
    out.stage = out.confident ? 2 : 1;
    out.phrase = said;
    // the link it was read from, said as words (synstore::Answer: "Alexander Fleming discover penicillin"): each fact
    // the answer says, its subject, its verb in its role and polarity, its object, as the text wrote each
    for (const auto& f : a.facts)
      out.source += (out.source.empty() ? "" : "; ") + built.space.concepts[f.s].said + " " + f.op.said() + " " + built.space.concepts[f.o].said;
    if (out.source.empty()) out.source = a.chain;
    for (const auto& words : synaptic::english::sentencesOf(said))
      for (const auto& w : words)
        if (w != "commasep") out.terms.push_back(w);
    for (std::size_t i = 0; i < a.concepts.size() && i < k; ++i) {
      const std::uint32_t c = held_.byName.at(built.space.concepts[a.concepts[i]].name);
      out.support.push_back({synstore::NodeId(c) + 1, 1.0f});
    }
    return out;
  }
  // A question answered by the named concepts' own programs: each (operator, concept) program an actor, activated the
  // first time a read asks for it and let go, least recently used first, past the memory budget -- between questions,
  // never while one is answered.
  synstore::Answer answerByConcepts(const std::string& q, std::size_t k, synstore::Answer out) {
    deactivate();
    auto named = namedBy(q);
    for (bool grew = true; grew;) {   // a clause's answers fed on, until no clause adds a concept
      grew = false;
      for (std::uint32_t c : answerer_->clausesAnswered(q))
        if (named.insert(c).second) grew = true;
    }
    std::size_t count = 0;
    for (std::uint32_t n : named) count += touching_[n].size();
    if (std::getenv("OPERATORS_EXPLAIN"))
      std::fprintf(stderr, "store: %zu concepts, %zu operators; the question names %zu concepts, touching %zu facts; %zu programs active\n",
                   held_.facts.concepts.size(), held_.facts.ops.size(), named.size(), count, active_.size());
    if (!count) return out;
    const operators::Answer a = answerer_->ask(q);
    const std::string said = answerer_->said(a);
    last_.clear();
    for (const auto& f : a.facts) last_.push_back({space_.concepts[f.s].name, space_.concepts[f.o].name, f.op});
    if (said.empty()) return out;
    out.found = true;
    out.confident = a.how == "cap test";
    out.stage = out.confident ? 2 : 1;
    out.phrase = said;
    for (const auto& f : a.facts)
      out.source += (out.source.empty() ? "" : "; ") + space_.concepts[f.s].said + " " + f.op.said() + " " + space_.concepts[f.o].said;
    if (out.source.empty()) out.source = a.chain;
    for (const auto& words : synaptic::english::sentencesOf(said))
      for (const auto& w : words)
        if (w != "commasep") out.terms.push_back(w);
    for (std::size_t i = 0; i < a.concepts.size() && i < k; ++i) out.support.push_back({synstore::NodeId(a.concepts[i]) + 1, 1.0f});
    return out;
  }
  // How two concepts are related: the way from the one to the other through the facts (by incidence, no bound), then
  // the programs of the facts along it, each step confirmed by its cap test and said back.
  synstore::Answer related(const synaptic::Statement& rel) {
    synstore::Answer out;
    std::set<std::uint32_t> from, to;
    named(synaptic::english::phrase(rel.subject), rel.subject.name, from);
    named(synaptic::english::phrase(rel.object), rel.object.name, to);
    if (from.empty() || to.empty()) return out;
    std::map<std::uint32_t, std::uint32_t> parent;
    std::vector<std::uint32_t> front(from.begin(), from.end());
    for (std::uint32_t f : from) parent[f] = f;
    std::int64_t hit = -1;
    while (!front.empty() && hit < 0) {
      std::vector<std::uint32_t> next;
      for (std::uint32_t x : front)
        for (const auto& [o, f] : touching_[x]) {
          const auto& fact = held_.facts.ops.at(keys_[o]).second[f];
          if (fact.first != x || parent.count(fact.second)) continue;   // forward: what x is said to do
          parent[fact.second] = x, next.push_back(fact.second);
          if (to.count(fact.second) && hit < 0) hit = fact.second;
        }
      front = std::move(next);
    }
    if (hit < 0) return out;
    std::set<std::uint32_t> way;
    for (std::uint32_t c = std::uint32_t(hit);; c = parent.at(c)) {
      way.insert(c);
      if (parent.at(c) == c) break;
    }
    std::size_t count = 0;
    const Facts near = around(way, count);
    Built built = build(near, 0, false, false);
    Programs programs(built.keys, std::move(built.programs));
    Answerer answerer(built.space, programs);
    operators::Answer a;
    if (!answerer.related(rel, a)) return out;
    out.found = out.confident = true, out.stage = 2;
    out.phrase = a.relation, out.source = a.chain, out.terms = {rel.subject.name};
    out.support.push_back({synstore::NodeId(held_.byName.at(built.space.concepts[a.concepts.front()].name)) + 1, 1.0f});
    return out;
  }
  std::vector<synstore::Activation> ask(std::string_view query) override { return answer(query, 8).support; }
  // A concept named by its own words: how a text says it, whole.
  std::vector<std::string> name(synstore::NodeId id, std::size_t k) override {
    if (id == 0 || id > held_.facts.concepts.size() || k == 0) return {};
    return {held_.facts.concepts[std::size_t(id - 1)].said};
  }
  const Held& held() const { return held_; }
  // The facts the last answer said (subject, object by name, operator), its first answer's first.
  struct Said {
    std::string s, o;
    Name op;
  };
  const std::vector<Said>& lastSaid() const { return last_; }

 private:
  Held held_;
  std::vector<Said> last_;
  std::vector<std::string> keys_;
  std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>> touching_;   // concept: (operator, fact)
  std::map<std::string, std::uint32_t> opIndex_;
  bool perQuestion_ = false, dense_ = std::getenv("OPERATORS_CONCEPT_DENSE") != nullptr;
  Space space_;
  std::unique_ptr<Programs> programs_;
  std::unique_ptr<Answerer> answerer_;
  // the active programs: (operator, concept) -> its program (none where no fact of the operator names the concept)
  struct Actor {
    std::optional<OperatorProgram> program;
    std::list<std::pair<std::uint32_t, std::uint32_t>>::iterator used;
    std::size_t bytes = 0;
  };
  std::map<std::pair<std::uint32_t, std::uint32_t>, Actor> active_;
  std::list<std::pair<std::uint32_t, std::uint32_t>> lru_;   // most recently used first
  std::size_t bytes_ = 0, limit_ = 0;

  const OperatorProgram* activate(const std::string& key, std::uint32_t c) {
    if (opIndex_.empty())
      for (std::uint32_t o = 0; o < keys_.size(); ++o) opIndex_[keys_[o]] = o;
    const auto oi = opIndex_.find(key);
    if (oi == opIndex_.end() || c >= touching_.size()) return nullptr;
    const std::pair<std::uint32_t, std::uint32_t> id{oi->second, c};
    if (const auto it = active_.find(id); it != active_.end()) {
      lru_.splice(lru_.begin(), lru_, it->second.used);
      return it->second.program ? &*it->second.program : nullptr;
    }
    const auto& [name, fs] = held_.facts.ops.at(key);
    std::vector<std::pair<std::uint32_t, std::uint32_t>> mine;
    for (const auto& [o, f] : touching_[c])
      if (o == oi->second) mine.push_back(fs[f]);
    Actor a;
    if (!mine.empty()) {
      if (dense_) {   // the same program in the frame of its concepts' axes (to check the span's form against)
        a.program = conceptProgramOf(name, mine, c);
        const OperatorProgram& p = *a.program;
        a.bytes = 8 * ((p.points.size() + p.caps.size()) * (p.D + 1) + p.Q.size() + p.R.size()) + 64;
      } else {
        a.program.emplace();
        a.program->name = name;
        auto t = std::make_shared<ConceptTurn>(compileConcept(mine, c));
        a.bytes = sizeof(ConceptTurn) + 4 * (t->objects.size() + t->subjects.size()) + 64;
        a.program->turned = std::move(t);
      }
    }
    lru_.push_front(id);
    a.used = lru_.begin();
    bytes_ += a.bytes;
    auto& slot = active_.emplace(id, std::move(a)).first->second;
    return slot.program ? &*slot.program : nullptr;
  }
  // Let go of the least recently used programs past the budget (between questions: none is in use).
  void deactivate() {
    while (bytes_ > limit_ && !lru_.empty()) {
      const auto it = active_.find(lru_.back());
      bytes_ -= it->second.bytes;
      active_.erase(it), lru_.pop_back();
    }
  }
  std::vector<std::string> operatorsOf(std::uint32_t c) const {
    std::set<std::uint32_t> os;
    if (c < touching_.size())
      for (const auto& [o, f] : touching_[c]) os.insert(o);
    std::vector<std::string> out;
    for (std::uint32_t o : os) out.push_back(keys_[o]);
    return out;
  }

  void named(const std::string& phrase, const std::string& base, std::set<std::uint32_t>& out) const {
    if (const auto it = held_.byName.find(phrase); it != held_.byName.end()) { out.insert(it->second); return; }
    if (const auto it = held_.byBase.find(base); it != held_.byBase.end()) out.insert(it->second.begin(), it->second.end());
  }
  // The concepts a question names: its reads' concepts, and its longest runs of words that are a concept's name.
  std::set<std::uint32_t> namedBy(const std::string& q) const {
    std::set<std::uint32_t> out;
    for (const auto& x : synaptic::english::asksOf(q)) {
      named(x.known, x.knownLemma, out);
      if (x.polar) named(x.tested, x.read.object.name, out);
    }
    std::vector<std::string> w;
    std::string cur;
    for (char c : q) {
      if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '\'' || (c & 0x80)) cur += char(std::tolower(static_cast<unsigned char>(c)));
      else if (!cur.empty()) w.push_back(cur), cur.clear();
    }
    if (!cur.empty()) w.push_back(cur);
    const auto& fw = synaptic::english::Grammar::functionWords();
    for (std::size_t i = 0; i < w.size();) {
      std::size_t took = 0;
      for (std::size_t n = std::min<std::size_t>(4, w.size() - i); n >= 1 && !took; --n) {
        std::string phrase;
        bool content = false;
        for (std::size_t j = 0; j < n; ++j) phrase += (j ? " " : "") + w[i + j], content = content || !fw.count(w[i + j]);
        if (!content) continue;
        if (const auto it = held_.byLower.find(phrase); it != held_.byLower.end()) out.insert(it->second.begin(), it->second.end()), took = n;
      }
      i += took ? took : 1;
    }
    return out;
  }
  // The facts touching `named`, as Facts of their own.
  Facts around(const std::set<std::uint32_t>& named, std::size_t& count) const {
    Facts out;
    std::map<std::uint32_t, std::uint32_t> local;
    const auto id = [&](std::uint32_t g) {
      const auto [it, fresh] = local.emplace(g, std::uint32_t(out.concepts.size()));
      if (fresh) out.concepts.push_back(held_.facts.concepts[g]);
      return it->second;
    };
    for (std::uint32_t n : named) id(n);
    std::set<std::pair<std::uint32_t, std::uint32_t>> taken;
    count = 0;
    for (std::uint32_t n : named)
      for (const auto& [o, f] : touching_[n]) {
        if (!taken.insert({o, f}).second) continue;
        const auto& [name, fs] = held_.facts.ops.at(keys_[o]);
        auto& slot = out.ops[keys_[o]];
        slot.first = name;
        slot.second.push_back({id(fs[f].first), id(fs[f].second)});
        ++count;
      }
    return out;
  }
};

}  // namespace operators::store
