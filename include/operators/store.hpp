// operators/store.hpp -- the knowledge store as programs: each concept's programs, one an operator, on a branch of the
// git store; and a question answered by those programs, as they are stored.
//
// On the branch (format "operators-3", at c/codec):
//   o/c/<concept>      a concept's programs. Its first line: its name without modifiers and how a text says it, each
//                      left empty where it is the name's own (the last word; the name itself). Then a program for each
//                      operator the concept is the subject of:
//                        =<TAB>verb<TAB>role<TAB>denied<TAB>the program's numbers (concept.hpp, written): the span's
//                                    basis, the rotation there, the caps -- the operator itself
//                        <TAB>concept  each concept it carries into, a line each (by name: the way to it)
//                      <concept> is the concept's name spelled for a path.
// A program is stored once, with its subject; the programs carrying into a concept are found by incidence when the
// store is read. Every blob is sorted: the store depends on what was said, never on the order it was read in.
//   p/<key>            how far an ingest has read a source (scripts resume from it)
// Nothing else: no text, no fact said in words, no document, no order of reading, no link to a source, no count.
//
// Ingest reads texts with synaptic's English program (english::factsOf), compiles each concept's programs from what it
// reads (concept.hpp, compileConcept) and writes the programs it changed. A session reads every concept's programs in
// one walk of the tree and answers by them alone: the concepts a question names (the way in, by name), their programs,
// cap tests and composition (answer.hpp).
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
#include "operators/concept.hpp"
#include "synaptic/english.hpp"
#include "synstore/git_store.hpp"
#include "synstore/store.hpp"

namespace operators::store {

inline constexpr const char* kCodec = "operators-3";
inline constexpr const char* kCodecPath = "c/codec";
inline constexpr const char* kConcept = "o/c/";
inline constexpr const char* kConceptsDir = "o/c";   // as GitStore::list and readAll take it: no trailing slash

// A concept's name spelled for a path: letters, digits, '.', '_' and '-' as they are, every other byte %XX.
inline std::string pathOf(const std::string& key) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (const unsigned char c : key) {
    if (std::isalnum(c) || c == '.' || c == '_' || c == '-') out += char(c);
    else out += '%', out += hex[c >> 4], out += hex[c & 15];
  }
  return out;
}
// A path spelled back as the name it spells (pathOf undone).
inline std::string nameOf(const std::string& path) {
  std::string out;
  for (std::size_t i = 0; i < path.size(); ++i) {
    if (path[i] == '%' && i + 2 < path.size()) {
      const auto hex = [](char c) { return c >= 'A' ? c - 'A' + 10 : c - '0'; };
      out += char(hex(path[i + 1]) * 16 + hex(path[i + 2])), i += 2;
    } else out += path[i];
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
  std::set<std::uint32_t> changed;   // concepts whose programs are to be written: new, said anew, given or losing a fact
  // each concept's program under each operator it is the subject of: (operator, concept) -> the program
  std::map<std::pair<std::string, std::uint32_t>, std::shared_ptr<const ConceptTurn>> programs;

  std::uint32_t conceptId(const std::string& name, const std::string& base, const std::string& said) {
    if (const auto it = byName.find(name); it != byName.end()) {
      // how it is said, whatever order the texts came in: as its name where a text spells it so, else the first spelling
      // in sort order
      std::string& now = facts.concepts[it->second].said;
      const std::string& candidate = said.empty() ? name : said;
      if (now != name && (candidate == name || candidate < now)) now = candidate, changed.insert(it->second);
      return it->second;
    }
    const auto id = std::uint32_t(facts.concepts.size());
    facts.concepts.push_back({name, base, said.empty() ? name : said});
    byName[name] = id, byBase[base].push_back(id), byLower[lowered(name)].push_back(id);
    changed.insert(id);
    return id;
  }
  // One fact, once: whether it is new.
  bool add(const Name& op, std::uint32_t s, std::uint32_t o) {
    const std::string key = op.key();
    if (!seen[key].insert({s, o}).second) return false;
    auto& slot = facts.ops[key];
    slot.first = op, slot.second.push_back({s, o});
    outOf(s).push_back({key, o});
    changed.insert(s);
    return true;
  }
  // What a stored program carries into, as it was read (nothing to write).
  void addRead(const Name& op, std::uint32_t s, std::uint32_t o) {
    const std::string key = op.key();
    if (!seen[key].insert({s, o}).second) return;
    auto& slot = facts.ops[key];
    slot.first = op, slot.second.push_back({s, o});
    outOf(s).push_back({key, o});
  }
  // One fact taken out (a verdict's rejection): whether it was held.
  bool remove(const Name& op, std::uint32_t s, std::uint32_t o) {
    const std::string key = op.key();
    const auto it = facts.ops.find(key);
    if (it == facts.ops.end() || !seen[key].erase({s, o})) return false;
    auto& fs = it->second.second;
    fs.erase(std::remove(fs.begin(), fs.end(), std::pair<std::uint32_t, std::uint32_t>{s, o}), fs.end());
    auto& out = outOf(s);
    out.erase(std::remove(out.begin(), out.end(), std::pair<std::string, std::uint32_t>{key, o}), out.end());
    if (std::none_of(out.begin(), out.end(), [&](const auto& x) { return x.first == key; })) programs.erase({key, s});   // its last
    changed.insert(s);
    return true;
  }

  // Read from a branch: every concept's programs, in one walk of the tree; what they carry into once every concept is
  // known.
  static Held read(synstore::GitStore& git, const std::string& branch) {
    Held h;
    std::vector<std::pair<std::string, std::string>> blobs;   // (concept name, its programs)
    std::string err;
    const std::size_t dir = std::string(kConcept).size();
    git.readAll(branch, kConceptsDir, [&](const std::string& path, std::string_view b) { blobs.push_back({nameOf(path.substr(dir)), std::string(b)}); }, &err);
    std::vector<std::uint32_t> ids(blobs.size());
    for (std::size_t i = 0; i < blobs.size(); ++i) {
      const std::string& name = blobs[i].first;
      const auto f = fields(blobs[i].second.substr(0, blobs[i].second.find('\n')));
      std::string base = f.size() > 0 ? f[0] : "", said = f.size() > 1 ? f[1] : "";
      if (base.empty()) base = name.substr(name.rfind(' ') == std::string::npos ? 0 : name.rfind(' ') + 1);
      if (said.empty()) said = name;
      ids[i] = h.conceptId(name, base, said);
    }
    for (std::size_t i = 0; i < blobs.size(); ++i) {
      std::istringstream in(blobs[i].second);
      std::string line;
      std::getline(in, line);
      std::shared_ptr<ConceptTurn> t;
      Name op;
      const auto done = [&]() {
        if (!t) return;
        std::sort(t->objects.begin(), t->objects.end());
        h.programs[{op.key(), ids[i]}] = t;
        for (std::uint32_t o : t->objects) h.addRead(op, ids[i], o);
        t.reset();
      };
      while (std::getline(in, line)) {
        if (line.rfind("=\t", 0) == 0) {
          done();
          const auto f = fields(line);
          if (f.size() < 5) continue;
          op = Name{f[1], f[2], f[3] == "1"};
          t = std::make_shared<ConceptTurn>();
          t->c = ids[i];
          if (!readInto(*t, f[4])) t.reset();
        } else if (t && !line.empty() && line[0] == '\t') {
          if (const auto o = h.byName.find(line.substr(1)); o != h.byName.end()) t->objects.push_back(o->second);
        }
      }
      done();
    }
    h.changed.clear();
    return h;
  }
  // A concept's programs, compiled from what it is said to carry into under each operator, and written: its first
  // line, then each program's numbers and the concepts it carries into, sorted.
  std::string conceptBlob(std::uint32_t c) {
    const Concept& k = facts.concepts[c];
    const std::string last = k.name.substr(k.name.rfind(' ') == std::string::npos ? 0 : k.name.rfind(' ') + 1);
    std::string out = (k.base == last ? std::string() : k.base) + "\t" + (k.said == k.name ? std::string() : k.said) + "\n";
    std::map<std::string, std::vector<std::pair<std::uint32_t, std::uint32_t>>> byOp;
    if (c < out_.size())
      for (const auto& [key, o] : out_[c]) byOp[key].push_back({c, o});
    std::vector<std::pair<std::string, std::string>> parts;   // (sort key, text)
    for (const auto& [key, fs] : byOp) {
      const Name& op = facts.ops.at(key).first;
      auto t = std::make_shared<ConceptTurn>(compileConcept(fs, c));
      std::vector<std::string> names;
      for (std::uint32_t o : t->objects) names.push_back(facts.concepts[o].name);
      std::sort(names.begin(), names.end());
      std::string text = "=\t" + op.verb + "\t" + op.role + "\t" + (op.denied ? "1" : "0") + "\t" + written(*t) + "\n";
      for (const auto& n : names) text += "\t" + n + "\n";
      parts.push_back({op.verb + "\t" + op.role + "\t" + (op.denied ? "1" : "0"), text});
      programs[{key, c}] = std::move(t);
    }
    std::sort(parts.begin(), parts.end());
    for (const auto& [sortKey, text] : parts) out += text;
    return out;
  }
  // The changed concepts' programs, to commit (and the changes forgotten).
  std::vector<synstore::GitStore::Put> changedPuts() {
    std::vector<synstore::GitStore::Put> puts;
    for (std::uint32_t c : changed) puts.push_back({std::string(kConcept) + pathOf(facts.concepts[c].name), conceptBlob(c)});
    changed.clear();
    return puts;
  }
  std::size_t factCount() const {
    std::size_t n = 0;
    for (const auto& [k, op] : facts.ops) n += op.second.size();
    return n;
  }

 private:
  std::vector<std::vector<std::pair<std::string, std::uint32_t>>> out_;   // a concept's facts as subject: (operator, object)
  std::vector<std::pair<std::string, std::uint32_t>>& outOf(std::uint32_t s) {
    if (out_.size() <= s) out_.resize(std::size_t(s) + 1);
    return out_[s];
  }
};

// Whether a branch holds a store of this format.
inline bool present(synstore::GitStore& git, const std::string& branch) {
  std::string codec, err;
  return git.branchExists(branch) && git.readBlob(branch, kCodecPath, &codec, &err) && codec == kCodec;
}

// ---- ingest: texts read into facts, each added once to its subject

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
  std::vector<std::string> batch_;
  std::size_t bytes_ = 0, unwritten_ = 0, read_ = 0;
  std::map<std::string, std::string> marks_;
  bool committed_ = false;

  void flush(bool final) {
    read();
    unwritten_ += bytes_, read_ += bytes_, batch_.clear(), bytes_ = 0;
    if (!final && unwritten_ < kWriteEvery) return;
    unwritten_ = 0;
    const std::size_t changed = held_.changed.size();
    std::vector<synstore::GitStore::Put> puts = held_.changedPuts();
    if (!present(*git_, branch_)) puts.push_back({kCodecPath, kCodec});
    for (const auto& [key, value] : marks_) puts.push_back({"p/" + key, value});
    if (puts.empty()) return;
    std::string err;
    if (!git_->commit(branch_, puts, {}, "ingest: meaning", nullptr, &err)) throw std::runtime_error("ingest: commit failed: " + err);
    std::fprintf(stderr, "written: %zu concepts' files; the store holds %zu concepts, %zu facts in %zu operators (this ingest read %zu bytes of text so far)\n",
                 changed, held_.facts.concepts.size(), held_.factCount(), held_.facts.ops.size(), read_);
    marks_.clear(), committed_ = true;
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
        const std::uint32_t s = held_.conceptId(synaptic::english::phrase(st.subject), st.subject.name, saidAs(st.subject, f.subject));
        const std::uint32_t o = held_.conceptId(synaptic::english::phrase(st.object), st.object.name, saidAs(st.object, f.object));
        held_.add(Name{t.verb, t.role, t.denied}, s, o);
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
  if (accepted) {
    if (!h.add(op, si->second, oi->second)) return false;   // held already: nothing to keep
    h.remove(denial, si->second, oi->second);
  } else {
    const bool was = h.remove(op, si->second, oi->second);
    const bool denied = h.add(denial, si->second, oi->second);
    if (!was && !denied) return false;
  }
  std::string err;
  if (!git.commit(branch, h.changedPuts(), {}, accepted ? "witness: kept" : "witness: denied", nullptr, &err))
    throw std::runtime_error("witness: commit failed: " + err);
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
    for (const Concept& c : held_.facts.concepts) {   // every word a concept's name holds (the question's way in)
      std::string w;
      for (const char ch : lowered(c.name) + " ")
        if (ch == ' ') { if (!w.empty()) words_.insert(w), w.clear(); }
        else w += ch;
    }
    // one frame of names for the session; the stored programs, each activated as a read first asks for it
    space_.concepts = held_.facts.concepts, space_.index();
    std::size_t mib = 1024;
    if (const char* e = std::getenv("SYNAPTIC_MEMORY_LIMIT")) mib = std::max<std::size_t>(1, std::strtoull(e, nullptr, 10));
    limit_ = mib << 18;   // a quarter of the budget for the active programs
    programs_ = std::make_unique<Programs>([this](const std::string& k, std::uint32_t c) { return activate(k, c); },
                                           [this](std::uint32_t c) { return operatorsOf(c); });
    answerer_ = std::make_unique<Answerer>(space_, *programs_);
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
        if (!words_.count(l)) out.missing.push_back(w);
      }
    if (const auto rel = synaptic::english::relationOf(q)) return related(*rel);
    return answerByConcepts(q, k, std::move(out));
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
    out.how = a.how, out.chain = a.chain;
    out.phrase = said;
    for (const auto& f : a.facts)   // the facts it says; none where no one fact says it (navigation, a chain, a "no")
      if (a.polar != "no") out.source += (out.source.empty() ? "" : "; ") + space_.concepts[f.s].said + " " + f.op.said() + " " + space_.concepts[f.o].said;
    for (const auto& words : synaptic::english::sentencesOf(said))
      for (const auto& w : words)
        if (w != "commasep") out.terms.push_back(w);
    for (std::size_t i = 0; i < a.concepts.size() && i < k; ++i) out.support.push_back({synstore::NodeId(a.concepts[i]) + 1, 1.0f});
    return out;
  }
  // How two concepts are related: the way from the one to the other by the stored programs (each step what a program
  // carries a concept into: incidence), each step confirmed by its cap test and said back.
  synstore::Answer related(const synaptic::Statement& rel) {
    synstore::Answer out;
    deactivate();
    operators::Answer a;
    if (!answerer_->related(rel, a)) return out;
    out.found = out.confident = true, out.stage = 2;
    out.how = "related", out.chain = a.chain;
    out.phrase = a.relation, out.source = a.chain, out.terms = {rel.subject.name};   // the way's facts, each a cap test
    out.support.push_back({synstore::NodeId(a.concepts.front()) + 1, 1.0f});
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
  std::set<std::string> words_;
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
    // the program stored for c under this operator, and the stored programs carrying into it
    Actor a;
    const auto own = held_.programs.find({key, c});
    std::vector<std::shared_ptr<const ConceptTurn>> into;
    const auto& fs = held_.facts.ops.at(key).second;
    for (const auto& [o, f] : touching_[c])
      if (o == oi->second && fs[f].second == c && fs[f].first != c)
        if (const auto it = held_.programs.find({key, fs[f].first}); it != held_.programs.end()) into.push_back(it->second);
    if (own != held_.programs.end() || !into.empty()) {
      a.program.emplace();
      a.program->name = held_.facts.ops.at(key).first;
      if (own != held_.programs.end()) a.program->turned = own->second;
      else {
        auto none = std::make_shared<ConceptTurn>();   // c carries into nothing under it: only carried into
        none->c = c;
        a.program->turned = std::move(none);
      }
      a.program->into = std::move(into);
      a.bytes = 64 + 16 * a.program->into.size();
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
