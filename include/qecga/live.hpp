// qecga/live.hpp -- the knowledge store as meaning capsules on a branch of the git store, and the live engine over it:
// text read into capsules and facts, questions answered by the actors' micro-programs, verdicts kept, earlier stores
// upgraded in place.
//
// On the branch (format "qecga-1", at c/codec):
//   q/c/<key>    a capsule's file, by its 64-bit key [Domain | Predicate | Entity] in hex: its multivector exactly (hex
//                floats: amplitude, point, orientation, link, cap), its actor and cap radius; its classes (whose facts
//                reach it); its facts (each "s p o" kept with s: predicate, object, polarity) and the facts into it (with
//                o: predicate, subject); and, at the edge only, the phrase that names it, its head word, how a text says it
//   q/w/<word>   the way in from words: each capsule whose phrase holds the word -- key, phrase, head
//   q/p          the predicates: each its number, verb and role
//   p/<key>      how far an ingest has read a source
// Every line sorted: the same records in any order give the same files (a key's fold shared by two phrases aside).
//
// A concept's key: its head word folded into the domain field, its phrase into the entity field, so a domain is the
// region of one head word. A fact "s be o" makes o a class of s and draws o's cap wide enough to cover s: what o has, s
// has, where o's cap covers s's point (deduction tests it). Facts are rotors between points (qecga/store.hpp).
//
// A session reads a capsule's file the first time a question reaches it, into a working store the actors run on. A
// question is answered by its reads (synaptic's English program), in turn, the first that answers -- the reads as said,
// the verb in the roles the question did not say, the converse, the verb with no role, the verb in each role; then the
// relations composed to where it is asked; then navigation from the concepts it names -- each a micro-program:
// OP_CAP_FOCUS (what a subject does) or OP_ABDUCE_STEP (what does it to an object), and OP_INTERFERE_LOCAL. An answer's
// path is its decomposition, each hop a fact said back.
#pragma once

#include <cctype>
#include <chrono>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "parallel.hpp"
#include "qecga/actors.hpp"
#include "synaptic/english.hpp"
#include "synstore/git_store.hpp"
#include "synstore/store.hpp"

namespace qecga::live {

namespace en = synaptic::english;

inline constexpr const char* kCodec = "qecga-1";
inline constexpr const char* kCodecPath = "c/codec";
inline constexpr const char* kCapsDir = "q/c";
inline constexpr const char* kWordsDir = "q/w";
inline constexpr const char* kPredsPath = "q/p";
inline constexpr double kRho = 0.005;   // a concept's own cap: its scope before any class draws it wider
inline bool earlier(const std::string& codec) { return codec == "operators-3" || codec == "operators-4" || codec == "operators-5"; }

// ---- names at the edge

inline std::string lowered(const std::string& s) {
  std::string l;
  for (char c : s) l += char(std::tolower(static_cast<unsigned char>(c)));
  return l;
}
inline std::string lastWord(const std::string& name) {
  const std::size_t sp = name.rfind(' ');
  return sp == std::string::npos ? name : name.substr(sp + 1);
}
inline std::vector<std::string> wordsOf(const std::string& name) {
  std::set<std::string> out;
  std::string w;
  for (const char ch : lowered(name) + " ")
    if (ch == ' ') {
      if (!w.empty()) out.insert(w), w.clear();
    } else w += ch;
  return {out.begin(), out.end()};
}
inline std::string pathOf(const std::string& key) {
  static const char* hx = "0123456789ABCDEF";
  std::string out;
  for (const unsigned char c : key) {
    if (std::isalnum(c) || c == '.' || c == '_' || c == '-') out += char(c);
    else out += '%', out += hx[c >> 4], out += hx[c & 15];
  }
  return out;
}
inline std::string nameOf(const std::string& path) {
  std::string out;
  for (std::size_t i = 0; i < path.size(); ++i) {
    if (path[i] == '%' && i + 2 < path.size()) {
      const auto h = [](char c) { return c >= 'A' ? c - 'A' + 10 : c - '0'; };
      out += char(h(path[i + 1]) * 16 + h(path[i + 2])), i += 2;
    } else out += path[i];
  }
  return out;
}
inline std::uint64_t fold(const std::string& s) {
  std::uint64_t h = 1469598103934665603ULL;
  for (unsigned char c : s) h = (h ^ c) * 1099511628211ULL;
  return mix(h);
}
inline std::uint64_t keyFor(const std::string& phrase, const std::string& head) {
  return field::pack(std::uint16_t(fold(head)), 0, std::uint32_t(fold(phrase)));
}
inline std::string fmt(double x) {
  char b[40];
  std::snprintf(b, sizeof b, "%a", x);
  return b;
}
inline std::vector<std::string> fieldsOf(const std::string& line, char sep = '\t') {
  std::vector<std::string> out;
  std::size_t at = 0;
  for (std::size_t t; (t = line.find(sep, at)) != std::string::npos; at = t + 1) out.push_back(line.substr(at, t - at));
  out.push_back(line.substr(at));
  return out;
}

// ---- a capsule's file

struct Entry {
  Capsule cap;
  std::string phrase, head;
  std::set<std::uint64_t> classes;
  std::set<std::tuple<std::uint16_t, std::uint64_t, double>> out;   // predicate, object, polarity
  std::set<std::pair<std::uint16_t, std::uint64_t>> in;               // predicate, subject
};
inline std::string blobOf(const Entry& e) {
  std::string s = "qecga-capsule 1\nkey " + hex(e.cap.id) + " actor " + std::to_string(e.cap.actor) + " rho " + fmt(e.cap.rho) + "\nstate " +
                  hexOf(e.cap.state) + "\nphrase " + e.phrase + "\nhead " + e.head + "\nsaid " + e.cap.label + "\n";
  for (std::uint64_t k : e.classes) s += "class " + hex(k) + "\n";
  for (const auto& [p, o, pol] : e.out) s += "fact " + std::to_string(p) + " " + hex(o) + " " + fmt(pol) + "\n";
  for (const auto& [p, sub] : e.in) s += "into " + std::to_string(p) + " " + hex(sub) + "\n";
  return s;
}
inline bool parseBlob(const std::string& blob, Entry& e) {
  std::istringstream in(blob);
  std::string line;
  if (!std::getline(in, line) || line != "qecga-capsule 1") return false;
  while (std::getline(in, line)) {
    const std::size_t sp = line.find(' ');
    const std::string kind = line.substr(0, sp), rest = sp == std::string::npos ? "" : line.substr(sp + 1);
    std::istringstream r(rest);
    if (kind == "key") {
      std::string k, a, rho, w;
      r >> k >> a >> e.cap.actor >> rho >> w;
      e.cap.id = std::stoull(k, nullptr, 16), e.cap.rho = std::strtod(w.c_str(), nullptr);
    } else if (kind == "state") {
      for (double& x : e.cap.state.c) {
        std::string v;
        r >> v;
        x = std::strtod(v.c_str(), nullptr);
      }
    } else if (kind == "phrase") e.phrase = rest;
    else if (kind == "head") e.head = rest;
    else if (kind == "said") e.cap.label = rest;
    else if (kind == "class") e.classes.insert(std::stoull(rest, nullptr, 16));
    else if (kind == "fact") {
      std::string p, o, pol;
      r >> p >> o >> pol;
      e.out.insert({std::uint16_t(std::stoul(p)), std::stoull(o, nullptr, 16), std::strtod(pol.c_str(), nullptr)});
    } else if (kind == "into") {
      std::string p, sub;
      r >> p >> sub;
      e.in.insert({std::uint16_t(std::stoul(p)), std::stoull(sub, nullptr, 16)});
    }
  }
  e.cap.refresh();
  return true;
}

struct WordLine {
  std::uint64_t id;
  std::string phrase, head;
};

// ---- the branch, read as it is reached and written as it changes

class Kept {
 public:
  Space space;

  Kept(synstore::GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)) { open(); }
  void open() {
    entries_.clear(), words_.clear(), dirty_.clear(), dirtyWords_.clear(), predsDirty_ = false;
    preds_.clear(), byKey_.clear();
    std::string err, b;
    caps_ = git_ ? git_->dir(branch_, kCapsDir, &err) : nullptr;
    wordDir_ = git_ ? git_->dir(branch_, kWordsDir, &err) : nullptr;
    if (git_ && git_->readBlob(branch_, kPredsPath, &b, &err)) {
      std::istringstream in(b);
      for (std::string line; std::getline(in, line);) {
        const auto f = fieldsOf(line);
        if (f.size() >= 3) preds_[std::uint16_t(std::stoul(f[0]))] = {f[1], f[2]}, byKey_[f[1] + "@" + f[2]] = std::uint16_t(std::stoul(f[0]));
      }
    }
  }
  std::size_t stored() const { return caps_ ? caps_->size() : 0; }
  std::size_t loaded() const { return entries_.size() + words_.size(); }

  Entry* find(std::uint64_t id) {
    if (const auto it = entries_.find(id); it != entries_.end()) return &it->second;
    std::string b;
    if (!caps_ || !caps_->read(hex(id), &b)) return nullptr;
    Entry e;
    if (!parseBlob(b, e)) return nullptr;
    return &entries_.emplace(id, std::move(e)).first->second;
  }
  const std::vector<WordLine>* word(const std::string& w) {
    if (const auto it = words_.find(w); it != words_.end()) return &it->second;
    std::string b;
    if (!wordDir_ || !wordDir_->read(pathOf(w), &b)) return nullptr;
    std::vector<WordLine> lines;
    std::istringstream in(b);
    for (std::string line; std::getline(in, line);) {
      const auto f = fieldsOf(line);
      if (f.size() >= 3) lines.push_back({std::stoull(f[0], nullptr, 16), f[1], f[2]});
    }
    return &words_.emplace(w, std::move(lines)).first->second;
  }
  // A predicate's number: verb and role folded (the next free number where two folds meet); 0 where it is not kept and
  // `make` is false.
  std::uint16_t pred(const std::string& verb, const std::string& role, bool make) {
    const std::string key = verb + "@" + role;
    if (const auto it = byKey_.find(key); it != byKey_.end()) return it->second;
    if (!make) return 0;
    std::uint16_t p = std::uint16_t(1 + fold(key) % 65535);
    while (preds_.count(p)) p = std::uint16_t(p % 65535 + 1);
    preds_[p] = {verb, role}, byKey_[key] = p, predsDirty_ = true;
    return p;
  }
  const std::map<std::uint16_t, std::pair<std::string, std::string>>& preds() const { return preds_; }
  std::string verbSaid(std::uint16_t p, double polarity) const {
    const auto it = preds_.find(p);
    if (it == preds_.end()) return "?";
    return std::string(polarity != 0 ? "not " : "") + it->second.first + (it->second.second.empty() ? "" : " " + it->second.second);
  }

  // A concept as a text names it: read, or new (its words indexed); how it is said: the first spelling in sort order
  // (or the phrase itself where a text spells it so).
  Entry& make(const std::string& phrase, const std::string& head, const std::string& said) {
    std::uint64_t id = keyFor(phrase, head);
    for (Entry* e; (e = find(id)) && e->phrase != phrase;) id = field::pack(field::domain(id), 0, field::entity(id) + 1);
    if (Entry* e = find(id)) {
      const std::string& candidate = said.empty() ? phrase : said;
      if (e->cap.label != phrase && (candidate == phrase || candidate < e->cap.label)) e->cap.label = candidate, dirty_.insert(id);
      return *e;
    }
    Entry& e = entries_[id];
    e.phrase = phrase, e.head = head.empty() ? lastWord(phrase) : head;
    e.cap = Capsule::make(space, id, phraseDirection(wordsOf(phrase), lowered(e.head), id), said.empty() ? phrase : said, kRho, 0, 1,
                          std::uint32_t(id % 16));
    dirty_.insert(id);
    for (const std::string& w : wordsOf(phrase)) {
      if (!word(w)) words_[w];
      words_[w].push_back({id, phrase, e.head});   // sorted when written
      dirtyWords_.insert(w);
    }
    return e;
  }
  // One fact, once: kept with its subject and, the way back, with its object. "s be o": o a class of s, its cap drawn
  // wide enough to cover s.
  bool add(std::uint64_t s, std::uint16_t p, std::uint64_t o, double polarity) {
    Entry *S = find(s), *O = find(o);
    if (!S || !O || s == o) return false;
    if (!S->out.insert({p, o, polarity}).second) return false;
    O->in.insert({p, s});
    dirty_.insert(s), dirty_.insert(o);
    const auto it = preds_.find(p);
    if (polarity == 0 && it != preds_.end() && it->second.first == "be" && it->second.second.empty()) {
      S->classes.insert(o);
      const double need = space.angle(S->cap.point(), O->cap.point()) + S->cap.rho;
      if (need > O->cap.rho && need < kPi / 2) O->cap.place(space, Space::where(O->cap.point()), need);
    }
    return true;
  }
  bool remove(std::uint64_t s, std::uint16_t p, std::uint64_t o, double polarity) {
    Entry *S = find(s), *O = find(o);
    if (!S || !O || !S->out.erase({p, o, polarity})) return false;
    bool other = false;   // the way back stays while a fact of the other polarity holds
    for (const auto& [q, x, pol] : S->out) other = other || (q == p && x == o);
    if (!other) O->in.erase({p, s});
    dirty_.insert(s), dirty_.insert(o);
    return true;
  }
  std::vector<synstore::GitStore::Put> puts() {
    std::vector<synstore::GitStore::Put> out;
    for (std::uint64_t id : dirty_) out.push_back({std::string(kCapsDir) + "/" + hex(id), blobOf(entries_.at(id))});
    for (const std::string& w : dirtyWords_) {
      auto& lines = words_.at(w);
      std::sort(lines.begin(), lines.end(), [](const WordLine& a, const WordLine& b) { return a.id < b.id; });
      std::string b;
      for (const WordLine& l : lines) b += hex(l.id) + "\t" + l.phrase + "\t" + l.head + "\n";
      out.push_back({std::string(kWordsDir) + "/" + pathOf(w), b});
    }
    if (predsDirty_) {
      std::string b;
      for (const auto& [p, vr] : preds_) b += std::to_string(p) + "\t" + vr.first + "\t" + vr.second + "\n";
      out.push_back({kPredsPath, b});
    }
    dirty_.clear(), dirtyWords_.clear(), predsDirty_ = false;
    return out;
  }
  void forget() {
    if (!dirty_.empty() || !dirtyWords_.empty()) return;
    entries_.clear(), words_.clear();
  }

 private:
  synstore::GitStore* git_;
  std::string branch_;
  std::unique_ptr<synstore::GitStore::Dir> caps_, wordDir_;
  std::map<std::uint64_t, Entry> entries_;
  std::map<std::string, std::vector<WordLine>> words_;
  std::set<std::uint64_t> dirty_;
  std::set<std::string> dirtyWords_;
  std::map<std::uint16_t, std::pair<std::string, std::string>> preds_;
  std::map<std::string, std::uint16_t> byKey_;
  bool predsDirty_ = false;
};

inline std::string codecOf(synstore::GitStore& git, const std::string& branch) {
  std::string c, err;
  return git.branchExists(branch) && git.readBlob(branch, kCodecPath, &c, &err) ? c : std::string();
}
inline bool present(synstore::GitStore& git, const std::string& branch) { return codecOf(git, branch) == kCodec; }

// ---- ingest: texts read into facts by the English program, each fact kept once

class Ingest : public synstore::Ingestor {
 public:
  Ingest(synstore::GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)), kept_(git, branch_) {
    const std::string codec = codecOf(*git_, branch_);
    if (!codec.empty() && codec != kCodec)
      throw std::runtime_error("ingest: '" + branch_ + "' holds a store of format " + codec + "; upgrade it first (synaptic upgrade)");
    base_ = git_->tip(branch_);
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
  static constexpr std::size_t kWriteEvery = std::size_t(64) << 20;
  synstore::GitStore* git_;
  std::string branch_, base_;
  Kept kept_;
  std::vector<std::string> batch_;
  std::size_t bytes_ = 0, unwritten_ = 0, read_ = 0;
  std::map<std::string, std::string> marks_;
  bool committed_ = false;

  static std::string saidAs(const synaptic::Concept& c, const std::string& head) {
    std::string out;
    for (auto it = c.mods.rbegin(); it != c.mods.rend(); ++it) out += *it + " ";
    return out + (head.empty() ? c.name : head);
  }
  void read() {
    if (batch_.empty()) return;
    std::vector<std::vector<en::Fact>> got(batch_.size());
    compute::lanes(batch_.size(), [&](std::size_t i) { got[i] = en::factsOf(batch_[i]); });
    for (const auto& doc : got)
      for (const auto& f : doc) {
        const auto& st = f.fact;
        if (st.op.terms.size() != 1 || st.op.terms[0].inner || st.op.terms[0].verb.empty()) continue;
        if (st.subject.name.empty() || st.object.name.empty() || st.subject.query || st.object.query) continue;
        const auto& t = st.op.terms[0];
        const std::uint64_t s = kept_.make(en::phrase(st.subject), st.subject.name, saidAs(st.subject, f.subject)).cap.id;
        const std::uint64_t o = kept_.make(en::phrase(st.object), st.object.name, saidAs(st.object, f.object)).cap.id;
        kept_.add(s, kept_.pred(t.verb, t.role, true), o, t.denied ? kPi : 0.0);
      }
  }
  void flush(bool final) {
    read();
    unwritten_ += bytes_, read_ += bytes_, batch_.clear(), bytes_ = 0;
    if (!final && unwritten_ < kWriteEvery) return;
    unwritten_ = 0;
    std::vector<synstore::GitStore::Put> puts = kept_.puts();
    const std::size_t files = puts.size();
    if (!present(*git_, branch_)) puts.push_back({kCodecPath, kCodec});
    for (const auto& [key, value] : marks_) puts.push_back({"p/" + key, value});
    if (puts.empty()) return;
    std::string err;
    if (!git_->commit(branch_, puts, {}, "ingest: meaning", nullptr, &err)) throw std::runtime_error("ingest: commit failed: " + err);
    kept_.open();
    std::fprintf(stderr, "written: %zu files; the store holds %zu capsules (this ingest read %zu bytes of text so far)\n", files, kept_.stored(), read_);
    marks_.clear(), committed_ = true;
  }
};

// ---- a verdict on an answer, kept as meaning: accepted, its fact kept; rejected, that fact taken out, its denial kept

inline bool keepVerdict(synstore::GitStore& git, const std::string& branch, std::uint64_t s, std::uint16_t p, std::uint64_t o, bool accepted) {
  if (!present(git, branch)) return false;
  Kept k(&git, branch);
  if (!k.find(s) || !k.find(o)) return false;
  bool changed;
  if (accepted) changed = k.add(s, p, o, 0) | k.remove(s, p, o, kPi);
  else changed = k.remove(s, p, o, 0) | k.add(s, p, o, kPi);
  if (!changed) return false;
  std::string err;
  if (!git.commit(branch, k.puts(), {}, accepted ? "witness: kept" : "witness: denied", nullptr, &err))
    throw std::runtime_error("witness: commit failed: " + err);
  return true;
}

// ---- a hop of an answer's path, read back from the trace's words: "<s> [in <class>] -p<n>[!]-> <o>"
struct Hop {
  std::uint64_t s = 0, o = 0;
  std::uint16_t p = 0;
  bool denied = false;
};
inline std::optional<Hop> hopOf(const std::string& how) {
  const std::size_t arrow = how.find(" -p");
  if (how.size() < 16 || arrow == std::string::npos) return std::nullopt;
  const std::size_t end = how.find("-> ", arrow);
  if (end == std::string::npos) return std::nullopt;
  Hop h;
  h.s = std::stoull(how.substr(0, 16), nullptr, 16);
  std::string p = how.substr(arrow + 3, end - arrow - 3);
  if (!p.empty() && p.back() == '!') h.denied = true, p.pop_back();
  h.p = std::uint16_t(std::stoul(p));
  h.o = std::stoull(how.substr(end + 3, 16), nullptr, 16);
  return h;
}

// ---- a session

class Session : public synstore::Session {
 public:
  Session(synstore::GitStore* git, const std::string& branch) : kept_(git && present(*git, branch) ? git : nullptr, branch) {
    work_.trace.on = std::getenv("QECGA_TRACE") != nullptr;
  }
  struct Said {
    std::uint64_t s = 0, o = 0;
    std::uint16_t p = 0;
  };
  const std::vector<Said>& lastSaid() const { return last_; }
  const ReasoningTrace& trace() const { return work_.trace; }

  synstore::Answer answer(std::string_view query, std::size_t k) override {
    const auto t0 = std::chrono::steady_clock::now();
    synstore::Answer out = answerOf(query, k);
    if (std::getenv("QECGA_TIMING"))
      std::fprintf(stderr, "answer: %.0f ms, %zu capsules held, %zu facts (%s)\n",
                   std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), work_.capsules().size(),
                   work_.facts().size(), out.found ? out.how.c_str() : "nothing");
    return out;
  }
  synstore::Answer answerOf(std::string_view query, std::size_t k) {
    synstore::Answer out;
    const std::string q(query);
    rest();
    for (const auto& words : en::sentencesOf(q))
      for (const auto& w : words) {
        const std::string l = lowered(w);
        if (l == "commasep" || en::Grammar::functionWords().count(l)) continue;
        if (!kept_.word(l)) out.missing.push_back(w);
      }
    last_.clear();
    Result r;
    if (const auto rel = en::relationOf(q)) r = related(*rel);
    else r = ask(q);
    if (r.answers.empty() && r.polar.empty()) return out;
    out.found = true, out.how = r.how, out.chain = r.chain;
    out.confident = r.how == "cap test" || r.how == "related", out.stage = out.confident ? 2 : 1;   // a way: every hop a cap test
    if (!r.polar.empty()) out.phrase = r.polar;
    else if (!r.relation.empty()) out.phrase = r.relation;
    else {
      for (std::size_t i = 0; i < r.answers.size(); ++i)
        out.phrase += (i ? (i + 1 == r.answers.size() ? " and " : ", ") : "") + label(r.answers[i].capsule);
    }
    for (const Hop& h : r.facts) {
      if (r.polar == "no") break;
      out.source += (out.source.empty() ? "" : "; ") + label(h.s) + " " + kept_.verbSaid(h.p, h.denied ? kPi : 0) + " " + label(h.o);
      last_.push_back({h.s, h.o, h.p});
    }
    if (r.polar == "no" && !r.facts.empty()) last_.push_back({r.facts[0].s, r.facts[0].o, r.facts[0].p});
    for (const auto& words : en::sentencesOf(out.phrase))
      for (const auto& w : words)
        if (w != "commasep") out.terms.push_back(w);
    for (std::size_t i = 0; i < r.answers.size() && i < k; ++i) out.support.push_back({r.answers[i].capsule, float(magnitude(r.answers[i].a))});
    return out;
  }
  std::vector<synstore::Activation> ask(std::string_view query) override { return answer(query, 8).support; }
  std::vector<std::string> name(synstore::NodeId id, std::size_t k) override {
    if (k == 0) return {};
    if (Entry* e = kept_.find(id)) return {e->cap.label};
    return {};
  }

 private:
  struct Result {
    std::vector<Answer> answers;
    std::vector<Hop> facts;
    std::string how, chain, polar, relation;
  };
  Kept kept_;
  Store work_;
  std::set<std::uint64_t> full_;
  std::set<std::tuple<std::uint64_t, std::uint16_t, std::uint64_t, double>> facts_;
  std::vector<Said> last_;
  static constexpr std::size_t kComposedSteps = 6, kWidth = 4096;

  std::string label(std::uint64_t id) {
    if (work_.has(id)) return work_.get(id).label;
    if (Entry* e = kept_.find(id)) return e->cap.label;
    return hex(id);
  }
  // Between questions: the working store let go once it grows past what is held at once.
  void rest() {
    if (work_.capsules().size() > 200000) work_ = Store{}, full_.clear(), facts_.clear(), work_.trace.on = std::getenv("QECGA_TRACE") != nullptr;
    if (kept_.loaded() > 400000) kept_.forget();
  }
  bool capsule(std::uint64_t id) {
    if (work_.has(id)) return true;
    Entry* e = kept_.find(id);
    if (!e) return false;
    work_.put(e->cap);
    return true;
  }
  // A capsule with its facts both ways (their other ends as capsules), its classes, and the predicates' labels.
  bool full(std::uint64_t id) {
    if (full_.count(id)) return true;
    if (!capsule(id)) return false;
    full_.insert(id);
    const Entry e = *kept_.find(id);
    for (const auto& [p, o, pol] : e.out)
      if (capsule(o) && facts_.insert({id, p, o, pol}).second) work_.fact({id, p, o, pol, 1});
    for (const auto& [p, s] : e.in) {
      if (!capsule(s)) continue;
      Entry* se = kept_.find(s);
      for (const auto& [q, o, pol] : se->out)
        if (q == p && o == id && facts_.insert({s, p, id, pol}).second) work_.fact({s, p, id, pol, 1});
    }
    auto& ks = work_.classes[id];
    for (std::uint64_t c : e.classes)
      if (std::find(ks.begin(), ks.end(), c) == ks.end() && capsule(c)) ks.push_back(c);
    return true;
  }
  // One step from seeds under p, forward or back, run by the actors: OP_CAP_FOCUS (OP_ABDUCE_STEP), OP_INTERFERE_LOCAL.
  std::vector<Answer> step(const std::vector<Answer>& seeds, std::uint16_t p, bool back) {
    for (const Answer& s : seeds) {
      full(s.capsule);
      if (const auto it = work_.classes.find(s.capsule); it != work_.classes.end())
        for (std::uint64_t c : std::vector<std::uint64_t>(it->second)) full(c);
      if (back)
        for (std::size_t i : std::vector<std::size_t>(work_.factsInto(s.capsule))) full(work_.facts()[i].s);
    }
    Program prog;
    prog.code = {{back ? OP_ABDUCE_STEP : OP_CAP_FOCUS, p, 0}, {OP_INTERFERE_LOCAL, 0, 0}};
    return Runtime(work_, 1).resume(prog, seeds);
  }
  static std::vector<Answer> seedsOf(const std::vector<std::uint64_t>& ids) {
    std::vector<Answer> out;
    for (std::uint64_t id : ids) out.push_back({id, amplitude(1 / std::sqrt(double(ids.size())), 0), {hex(id)}});
    return out;
  }
  std::vector<std::uint64_t> named(const std::string& phrase, const std::string& base) {
    std::vector<std::uint64_t> out;
    if (const auto* w = kept_.word(lowered(lastWord(phrase))))
      for (const WordLine& l : *w)
        if (l.phrase == phrase && capsule(l.id)) return {l.id};
    if (const auto* w = kept_.word(lowered(lastWord(base))))
      for (const WordLine& l : *w)
        if (l.head == base && capsule(l.id)) out.push_back(l.id);
    return out;
  }
  bool holds(std::uint64_t id, std::uint16_t p) {
    full(id);
    for (std::size_t i : work_.factsOf(id))
      if (work_.facts()[i].p == p) return true;
    for (std::size_t i : work_.factsInto(id))
      if (work_.facts()[i].p == p) return true;
    return false;
  }
  std::vector<Hop> hopsOf(const Answer& a) const {
    std::vector<Hop> out;
    for (const std::string& h : a.path)
      if (const auto x = hopOf(h)) out.push_back(*x);
    return out;
  }
  std::vector<std::uint64_t> clause(const synaptic::Statement& inner) {
    if (inner.op.terms.empty() || inner.op.terms[0].inner) return {};
    const auto& t = inner.op.terms[0];
    const std::uint16_t p = kept_.pred(t.verb, t.role, false);
    if (!p) return {};
    const synaptic::Concept& k = inner.askSubject ? inner.object : inner.subject;
    const auto ks = named(en::phrase(k), k.name);
    std::vector<std::uint64_t> out;
    for (const Answer& a : step(seedsOf(ks), p, inner.askSubject))
      if (std::find(ks.begin(), ks.end(), a.capsule) == ks.end() && std::cos(phaseOf(a.a)) > 0) out.push_back(a.capsule);
    return out;
  }
  std::string listed(const std::vector<std::uint64_t>& ids) {
    std::string s;
    for (std::size_t i = 0; i < ids.size(); ++i) s += (i ? (i + 1 == ids.size() ? " and " : ", ") : "") + label(ids[i]);
    return s;
  }

  // One read under predicate verb@role: its answer, or none.
  std::optional<Result> read(const en::Ask& x, const std::string& verb, const std::string& role, bool back, bool denied) {
    const std::uint16_t p = kept_.pred(verb, role, false);
    if (!p) return std::nullopt;
    std::vector<std::uint64_t> starts = named(x.known, x.knownLemma);
    const synaptic::Concept& known = x.back ? x.read.object : x.read.subject;
    if (starts.empty() && known.query) starts = clause(*known.query);
    if (starts.empty()) return std::nullopt;
    const double want = denied ? kPi : 0.0;
    Result r;
    if (x.polar) {
      const auto tested = named(x.tested, x.read.object.name);
      if (tested.empty()) return std::nullopt;
      for (const Answer& a : step(seedsOf(starts), p, false))
        if (std::find(tested.begin(), tested.end(), a.capsule) != tested.end()) {
          r.polar = std::cos(phaseOf(a.a) - want) > 0 ? "yes" : "no", r.how = "cap test";
          const auto hops = hopsOf(a);
          r.facts = hops, r.chain = label(starts[0]) + " -" + verb + "-> " + label(a.capsule);
          return r;
        }
      bool held = false;   // "no" where the predicate holds at either end and carries the one not onto the other
      for (std::uint64_t i : starts) held = held || holds(i, p);
      for (std::uint64_t t : tested) held = held || holds(t, p);
      if (!held) return std::nullopt;
      r.polar = "no", r.how = "cap test", r.chain = label(starts[0]) + " -" + verb + "-> " + label(tested[0]) + " (not carried)";
      r.facts.push_back({starts[0], tested[0], p, false});
      return r;
    }
    const auto keep = [&](const std::vector<Answer>& got) {
      std::vector<Answer> out;
      for (const Answer& a : got)
        if (std::find(starts.begin(), starts.end(), a.capsule) == starts.end() && std::cos(phaseOf(a.a) - want) > 0) out.push_back(a);
      return out;
    };
    r.answers = keep(step(seedsOf(starts), p, back));
    if (!r.answers.empty()) {
      std::vector<std::uint64_t> ids;
      for (const Answer& a : r.answers) ids.push_back(a.capsule), r.facts.push_back(hopsOf(a).empty() ? Hop{} : hopsOf(a).back());
      r.how = "cap test";
      r.chain = back ? listed(ids) + " -" + verb + "-> " + listed(starts) : listed(starts) + " -" + verb + "-> " + listed(ids);
      return r;
    }
    if (back) return std::nullopt;
    // the predicate chained with itself: what its steps reach
    std::set<std::uint64_t> seen(starts.begin(), starts.end());
    std::vector<Answer> front = seedsOf(starts);
    for (std::size_t steps = 1; steps <= kComposedSteps && !front.empty(); ++steps) {
      std::vector<Answer> next;
      for (const Answer& a : keep(step(front, p, false)))
        if (seen.insert(a.capsule).second) next.push_back(a), r.answers.push_back(a);
      front = std::move(next);
    }
    if (r.answers.empty()) return std::nullopt;
    for (const Answer& a : r.answers) {
      std::string way;
      for (const Hop& h : hopsOf(a)) way += (way.empty() ? label(h.s) : std::string()) + " -" + verb + "-> " + label(h.o);
      r.chain += (r.chain.empty() ? "" : "; ") + way;
    }
    r.how = "chain";
    return r;
  }

  // The relations composed to where p is asked: the start carried by every relation its capsules take part in (no
  // denial; asked what something is, only what it is), step by step, until it reaches capsules p holds, then by p.
  std::optional<Result> composed(const en::Ask& x, const std::string& verb, const std::string& role, bool denied) {
    const std::uint16_t p = kept_.pred(verb, role, false);
    if (!p) return std::nullopt;
    const auto starts = named(x.known, x.knownLemma);
    if (starts.empty()) return std::nullopt;
    for (std::uint64_t s : starts)
      if (holds(s, p)) return std::nullopt;   // held: the reads answer it, or nothing does
    const std::uint16_t be = kept_.pred("be", "", false);
    const std::uint16_t through = verb == "be" && role.empty() ? be : kAny;
    if (verb == "be" && role.empty() && !be) return std::nullopt;
    std::set<std::uint64_t> seen(starts.begin(), starts.end());
    std::vector<Answer> front = seedsOf(starts);
    for (std::size_t k = 0; k < kComposedSteps && !front.empty(); ++k) {
      std::vector<Answer> held;
      for (const Answer& a : front)
        if (!seen.count(a.capsule) || k > 0)
          if (std::find(starts.begin(), starts.end(), a.capsule) == starts.end() && holds(a.capsule, p)) held.push_back(a);
      if (!held.empty()) {
        Result r;
        const double want = denied ? kPi : 0.0;
        for (const Answer& a : step(held, p, x.back))
          if (std::find(starts.begin(), starts.end(), a.capsule) == starts.end() && std::cos(phaseOf(a.a) - want) > 0) r.answers.push_back(a);
        if (r.answers.empty()) return std::nullopt;
        for (const Answer& a : r.answers) {
          std::string way;
          for (const Hop& h : hopsOf(a)) {
            way += (way.empty() ? label(h.s) : std::string()) + " -" + kept_.verbSaid(h.p, h.denied ? kPi : 0) + "-> " + label(h.o);
            r.facts.push_back(h);
          }
          r.chain += (r.chain.empty() ? "" : "; ") + way;
        }
        r.how = "composed";
        return r;
      }
      std::vector<Answer> next;
      for (const Answer& a : step(front, through, x.back))
        if (seen.insert(a.capsule).second) next.push_back(a);
      // the width bounded: the strongest kWidth, each at least 1/32 of the strongest
      double top = 0;
      for (const Answer& a : next) top = std::max(top, magnitude(a.a));
      std::vector<Answer> kept;
      for (const Answer& a : next)
        if (magnitude(a.a) >= top / 32) kept.push_back(a);
      std::stable_sort(kept.begin(), kept.end(), [](const Answer& a, const Answer& b) { return magnitude(a.a) > magnitude(b.a); });
      if (kept.size() > kWidth) kept.resize(kWidth);
      front = std::move(kept);
    }
    return std::nullopt;
  }

  // The concepts a question names: its longest runs of words (up to four) that are a capsule's phrase.
  std::vector<std::uint64_t> namedIn(const std::string& q) {
    std::vector<std::string> w;
    std::string cur;
    for (char c : q) {
      if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '\'' || (c & 0x80)) cur += char(std::tolower(static_cast<unsigned char>(c)));
      else if (!cur.empty()) w.push_back(cur), cur.clear();
    }
    if (!cur.empty()) w.push_back(cur);
    const auto& fw = en::Grammar::functionWords();
    std::vector<std::uint64_t> out;
    for (std::size_t i = 0; i < w.size();) {
      std::size_t took = 0;
      for (std::size_t n = std::min<std::size_t>(4, w.size() - i); n >= 1 && !took; --n) {
        std::string phrase;
        bool content = false;
        for (std::size_t k = 0; k < n; ++k) phrase += (k ? " " : "") + w[i + k], content = content || !fw.count(w[i + k]);
        if (!content) continue;
        if (const auto* lines = kept_.word(w[i + n - 1]))
          for (const WordLine& l : *lines)
            if (lowered(l.phrase) == phrase && capsule(l.id)) {
              if (std::find(out.begin(), out.end(), l.id) == out.end()) out.push_back(l.id);
              took = n;
            }
      }
      i += took ? took : 1;
    }
    return out;
  }
  // Navigation: what every named concept's relations (both ways) reach, where at least two reach anything.
  Result navigate(const std::string& q) {
    Result r;
    const auto named = namedIn(q);
    std::vector<std::set<std::uint64_t>> reach;
    std::vector<std::uint64_t> from;
    for (std::uint64_t n : named) {
      std::set<std::uint64_t> got;
      for (bool back : {false, true})
        for (const Answer& a : step(seedsOf({n}), kAny, back))
          if (std::find(named.begin(), named.end(), a.capsule) == named.end()) got.insert(a.capsule);
      if (!got.empty()) reach.push_back(std::move(got)), from.push_back(n);
    }
    if (reach.size() < 2) return r;
    std::set<std::uint64_t> meet = reach[0];
    for (std::size_t i = 1; i < reach.size(); ++i) {
      std::set<std::uint64_t> both;
      for (std::uint64_t c : meet)
        if (reach[i].count(c)) both.insert(c);
      meet = std::move(both);
    }
    if (meet.empty())
      for (std::size_t i = 0; i < reach.size(); ++i)
        for (std::size_t j = i + 1; j < reach.size(); ++j)
          for (std::uint64_t c : reach[i])
            if (reach[j].count(c)) meet.insert(c);
    if (meet.empty()) return r;
    for (std::uint64_t c : meet) r.answers.push_back({c, amplitude(1, 0), {}});
    r.how = "navigation";
    for (std::uint64_t n : from) r.chain += (r.chain.empty() ? "" : "; ") + label(n);
    r.chain += " -> " + listed(std::vector<std::uint64_t>(meet.begin(), meet.end()));
    return r;
  }
  // ---- decoding by alignment: the question laid over the encoded passages, the answer where the alignment carries its gap
  // A verb's plane, a role's plane: unit bivectors placed by their words alone.
  static MV verbPlane(const std::string& v) { return planeOf(wordDirection("verb " + v), wordDirection("verb' " + v)); }
  static MV rolePlane(const std::string& r) { return planeOf(wordDirection("role " + r), wordDirection("role' " + r)); }
  // The distance of a question's read (its known concept's point Pk, its verb, its role) from a fact whose known end is
  // `end` and whose verb and role are p's: one multivector, each part in blades of its own --
  //   grade 2   the logarithm of the rotor carrying Pk onto the end's point: how far the concepts lie
  //   grade 3   the logarithm of the rotor turning the question verb's plane onto the fact's, times I: how far the verbs
  //   blades e_ij+  half the logarithm of the rotor between the roles' planes, wedged with e+: how far the roles
  //   grade 0   1 where the far end is not of the kind the question word asks (a number for when, a name for who)
  // Its size is the alignment's: 0 where the question says what the fact says.
  MV distance(const MV& Pk, std::uint64_t end, const std::string& verb, const std::string& role, std::uint16_t p, std::uint64_t far, int kind) {
    const auto pr = kept_.preds().find(p);
    if (pr == kept_.preds().end()) return MV::scalar(1e9);
    MV D = logRotor(Space::rotor(Space::where(Pk), Space::where(work_.get(end).point()), work_.space.angle(Pk, work_.get(end).point())));
    D = D + logRotor(rotorBetweenPlanes(verbPlane(verb), verbPlane(pr->second.first))) * MV::blade(PSEUDO);
    D = D + outer(logRotor(rotorBetweenPlanes(rolePlane(role), rolePlane(pr->second.second))) * 0.5, MV::blade(EP));
    if (kind) {
      const std::string l = label(far);
      const bool ok = kind == 1 ? std::any_of(l.begin(), l.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })
                                : !l.empty() && std::isupper(static_cast<unsigned char>(l[0]));
      if (!ok) D = D + MV::scalar(1);
    }
    return D;
  }
  // The read decoded: the facts within reach of its known concept's words, each at its distance; the nearest's far end,
  // the question's point carried there -- by the alignment rotor onto the fact's known end, then by the fact's rotor
  // (or its reverse) -- and tested in the far end's cap.
  // The reads decoded together: for each read, the facts within reach of its known concept's words, each at its distance;
  // every fact at the least distance answers -- its far end, the question's point carried there by the alignment rotor
  // onto the fact's known end and then by the fact's rotor (or its reverse), tested in the far end's cap. A read the
  // facts say exactly is at distance 0: the exact reads are this decoding's nearest case.
  std::optional<Result> decode(const std::vector<en::Ask>& asks, const std::string& q) {
    const std::string first = lowered(lastWord(en::sentencesOf(q).empty() ? std::string() : en::sentencesOf(q)[0][0]));
    const std::string ql = lowered(q);
    const int kind = first == "when" || ql.find("how many") != std::string::npos || ql.find("how much") != std::string::npos ||
                             ql.find("what year") != std::string::npos
                         ? 1
                         : first == "who" || first == "whom" ? 2 : 0;
    const auto& fw = en::Grammar::functionWords();
    struct Near {
      double d;
      std::size_t fact;
      std::uint64_t end, far;
      MV Pk;
      bool back;
    };
    std::vector<Near> all;
    for (const en::Ask& x : asks) {
      if (x.wider || x.polar || x.known.empty()) continue;
      const synaptic::Term& t = x.read.op.terms[0];
      const std::vector<std::string> words = wordsOf(lowered(x.known));
      const MV Pk = work_.space.point(phraseDirection(words, lowered(lastWord(x.knownLemma)), 0));
      std::set<std::uint64_t> seen;
      for (const std::string& w : words) {
        if (fw.count(w)) continue;
        const auto* lines = kept_.word(w);
        if (!lines || lines->size() > 512) continue;
        for (const WordLine& l : *lines) {
          if (!seen.insert(l.id).second || !full(l.id)) continue;
          for (std::size_t i : x.back ? work_.factsInto(l.id) : work_.factsOf(l.id)) {
            const Fact& f = work_.facts()[i];
            if ((f.polarity != 0) != t.denied) continue;
            const std::uint64_t far = x.back ? f.s : f.o;
            if (!work_.has(far) || far == l.id) continue;
            all.push_back({sizeOf(distance(Pk, l.id, x.verb, t.role, f.p, far, kind)), i, l.id, far, Pk, x.back});
          }
        }
      }
    }
    if (all.empty()) return std::nullopt;
    double best = 1e300;
    for (const Near& n : all) best = std::min(best, n.d);
    Result r;
    std::set<std::uint64_t> took;
    for (const Near& n : all) {
      if (n.d > best + 1e-9 || took.count(n.far)) continue;
      // the answer generated: Pk carried onto the end, then by the fact's turn (fused matrices), tested in the far cap
      const MV A = Space::rotor(Space::where(n.Pk), Space::where(work_.get(n.end).point()), work_.space.angle(n.Pk, work_.get(n.end).point()));
      const V5 P1 = unitWeight(VersorMap::of(A)(v5(n.Pk)));
      const Store::Turn T = work_.turnOf(n.fact);
      if (!covers(work_.get(n.far), unitWeight(n.back ? T.back(P1) : T.fwd(P1)))) continue;
      const Fact& f = work_.facts()[n.fact];
      took.insert(n.far);
      r.answers.push_back({n.far, amplitude(1 / (1 + best), 0), {}});
      r.facts.push_back({f.s, f.o, f.p, f.polarity != 0});
      r.chain += (r.chain.empty() ? "" : "; ") + label(f.s) + " -" + kept_.verbSaid(f.p, f.polarity) + "-> " + label(f.o);
    }
    if (r.answers.empty()) return std::nullopt;
    r.how = best < 1e-9 ? "cap test" : "aligned";
    r.chain += " (distance " + num(best) + ")";
    return r;
  }

  // How two concepts are related: the shortest way from one to the other by any relation, each hop a fact.
  Result related(const synaptic::Statement& rel) {
    Result r;
    const auto from = named(en::phrase(rel.subject), rel.subject.name);
    const auto to = named(en::phrase(rel.object), rel.object.name);
    if (from.empty() || to.empty()) return r;
    std::set<std::uint64_t> seen(from.begin(), from.end());
    std::vector<Answer> front = seedsOf(from);
    for (std::size_t k = 0; k < kComposedSteps && !front.empty(); ++k) {
      std::vector<Answer> next;
      for (const Answer& a : step(front, kAny, false)) {
        if (!seen.insert(a.capsule).second) continue;
        if (std::find(to.begin(), to.end(), a.capsule) != to.end()) {
          const auto hops = hopsOf(a);
          for (const Hop& h : hops) {
            const std::string verb = kept_.verbSaid(h.p, h.denied ? kPi : 0);
            r.relation += (r.relation.empty() ? "" : ", then ") + verb + " " + label(h.o);
            r.facts.push_back(h);
          }
          r.answers = {a}, r.how = "related";
          for (const Hop& h : hops) r.chain += (r.chain.empty() ? "" : "; ") + label(h.s) + " " + kept_.verbSaid(h.p, 0) + " " + label(h.o);
          return r;
        }
        next.push_back(a);
      }
      front = std::move(next);
    }
    return r;
  }

  // The question's reads, in turn, the first that answers.
  Result ask(const std::string& q) {
    const std::vector<en::Ask> asks = en::asksOf(q);
    const auto term = [](const en::Ask& x) { return x.read.op.terms[0]; };
    const auto tryRead = [&](const en::Ask& x, const std::string& role, bool back) { return read(x, term(x).verb, role, back, term(x).denied); };
    std::vector<std::function<std::optional<Result>()>> passes;
    for (const auto& x : asks)
      if (!x.wider) passes.push_back([&, x] { return tryRead(x, term(x).role, x.back); });
    for (const auto& x : asks)
      if (x.wider) passes.push_back([&, x] { return tryRead(x, term(x).role, x.back); });
    for (const auto& x : asks)   // the converse: a passive's agent is the active subject
      if (!x.wider && !x.polar) {
        const std::string role = term(x).role.empty() ? "by" : term(x).role == "by" ? "" : "\x01";
        if (role == "\x01") continue;
        passes.push_back([&, x, role] {
          en::Ask y = x;
          y.back = !x.back;
          return read(y, term(x).verb, role, y.back, term(x).denied);
        });
      }
    for (const auto& x : asks)
      if (!x.wider && !term(x).role.empty()) passes.push_back([&, x] { return tryRead(x, "", x.back); });
    for (const auto& x : asks)
      if (!x.wider && !x.polar && term(x).role.empty())
        for (const std::string& role : en::Grammar::prepositions()) passes.push_back([&, x, role] { return tryRead(x, role, x.back); });
    for (const auto& x : asks)
      if (!x.wider && !x.polar) passes.push_back([&, x] { return composed(x, term(x).verb, term(x).role, term(x).denied); });
    // decoding by alignment: first (QECGA_DECODE=first), or where no read holds (QECGA_DECODE=fallback); off by default
    // until it answers better than the reads (golden sets: fallback 72/635, first 66/635, off 73/635)
    const char* mode = std::getenv("QECGA_DECODE");
    const auto decoded = [&]() { return decode(asks, q); };
    if (mode && std::string(mode) == "first")
      if (auto r = decoded()) return *r;
    for (const auto& pass : passes)
      if (auto r = pass()) return *r;
    if (mode && std::string(mode) == "fallback")
      if (auto r = decoded()) return *r;
    return navigate(q);
  }
};

// ---- upgrade: a store of an earlier format (operators-3, -4, -5: each concept's file of facts by name) written as
// capsules in place, without reading any text again; the earlier files removed.
inline bool upgrade(synstore::GitStore& git, const std::string& branch, std::FILE* say = stderr) {
  const std::string from = codecOf(git, branch);
  if (!earlier(from)) return false;
  struct Was {
    std::string name, base, said;
    std::vector<std::tuple<std::string, std::string, bool, std::string>> facts;   // verb, role, denied, object name
  };
  std::vector<Was> all;
  std::string err;
  git.readAll(branch, "o/c", [&](const std::string& path, std::string_view b) {
    Was w;
    w.name = nameOf(path.substr(4));
    std::istringstream in{std::string(b)};
    std::string line;
    std::getline(in, line);
    const auto head = fieldsOf(line);
    w.base = !head.empty() && !head[0].empty() ? head[0] : lastWord(w.name);
    w.said = head.size() > 1 && !head[1].empty() ? head[1] : w.name;
    std::optional<std::tuple<std::string, std::string, bool>> op;
    while (std::getline(in, line)) {
      if (line.rfind("=\t", 0) == 0) {
        const auto f = fieldsOf(line);
        op.reset();
        if (f.size() >= 4) op = std::make_tuple(f[1], f[2], f[3] == "1");
      } else if (line.rfind("<\t", 0) == 0) op.reset();
      else if (op && !line.empty() && line[0] == '\t') w.facts.push_back({std::get<0>(*op), std::get<1>(*op), std::get<2>(*op), line.substr(1)});
    }
    all.push_back(std::move(w));
  }, &err);
  if (say) std::fprintf(say, "upgrade: %zu concepts read from %s\n", all.size(), from.c_str());
  Kept k(nullptr, branch);   // in memory: every capsule made, every fact added, then written
  std::map<std::string, std::uint64_t> id;
  for (const Was& w : all) id[w.name] = k.make(w.name, w.base, w.said).cap.id;
  for (const Was& w : all)
    for (const auto& [verb, role, denied, object] : w.facts)
      if (const auto it = id.find(object); it != id.end()) k.add(id.at(w.name), k.pred(verb, role, true), it->second, denied ? kPi : 0.0);
  std::vector<synstore::GitStore::Put> puts = k.puts();
  puts.push_back({kCodecPath, kCodec});
  if (!git.commit(branch, puts, {"o"}, "upgrade: meaning capsules", nullptr, &err)) throw std::runtime_error("upgrade: commit failed: " + err);
  if (say) std::fprintf(say, "upgrade: the store is %s (%zu files written)\n", kCodec, puts.size());
  return true;
}

}  // namespace qecga::live
