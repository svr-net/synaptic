// qecga/live.hpp -- the knowledge store as meaning capsules on a branch of the git store, and the live engine over it:
// text read into capsules and facts, questions answered by the actors' micro-programs, verdicts kept, earlier stores
// upgraded in place.
//
// On the branch (format "qecga-3", at c/codec):
//   q/r/<domain> a region of the sphere: the capsules whose key [Domain | Predicate | Entity] has that domain, binary
//                (parseRegion) -- each its phrase, what is not its own (head, spelling, radius, amplitude), its classes,
//                its facts (each "s p o" kept with s: predicate, polarity, object) and the facts into it (with o). A
//                capsule's multivector is not written: meaningCapsule gives it again from its phrase and head
//                (relative to its meaning head), exactly.
//   q/p          the predicates: each its number, verb and role
//   p/<key>      how far an ingest has read a source
// The way in from words is a head's region: its key's domain is the head folded.
// A region's capsules in key order: the same records in any order give the same blobs (a key's fold shared by two
// phrases aside).
//
// A concept's key: its head word folded into the domain field, its phrase into the entity field, so a domain is the
// region of one head word. A fact "s be o" makes o a class of s and draws o's cap wide enough to cover s: what o has, s
// has, where o's cap covers s's point (deduction tests it). Facts are rotors between points (qecga/store.hpp).
//
// A session reads a capsule's file the first time a question reaches it, into a working store the actors run on. A
// question is answered by its reads (synaptic's English program), in turn, the first that answers -- the reads as said,
// the verb in the roles the question did not say, the converse, the verb with no role, the verb in each role; then the
// relations composed to where it is asked; then navigation from the concepts it names; then the conformal flow of the
// facts around the concept it asks of, over concepts moved by what they do (qecga/flow.hpp); then interference of every
// concept it names, two steps by every rotor, the question's own verb in phase -- each a micro-program:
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
#include "qecga/flow.hpp"
#include <cstring>

#include "synaptic/english.hpp"
#include "synstore/git_store.hpp"
#include "synstore/store.hpp"

namespace qecga::live {

namespace en = synaptic::english;

inline constexpr const char* kCodec = "qecga-3";
inline constexpr const char* kCodecPath = "c/codec";
inline constexpr const char* kRegionsDir = "q/r";   // a region of the sphere a blob: its capsules, binary
inline constexpr const char* kPredsPath = "q/p";
inline constexpr double kRho = 0.005;   // a concept's own cap: its scope before any class draws it wider
// stores this binary rewrites in place: operators-3..5 (facts by name), qecga-1 (a file a capsule, a file a word),
// qecga-2 (capsules placed by their keys alone)
inline bool earlier(const std::string& codec) {
  return codec == "operators-3" || codec == "operators-4" || codec == "operators-5" || codec == "qecga-1" || codec == "qecga-2";
}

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
// A word's direction on the sphere: its own fold alone.
inline V3 wordDirection(const std::string& w) { return directionOf(mix(fold(w) ^ 0x57A7EULL)); }
// A phrase's capsule relative to its meaning head (Capsule::ofMeaning): the head's direction and plane from the head's
// words, one rotor for each of the phrase's other words (in their sorted order).
inline Capsule meaningCapsule(std::uint64_t id, const std::string& phrase, const std::string& head, std::string label, double rho,
                              double phase = 0, double w = 1) {
  const std::string h = lowered(head);
  std::vector<V3> mods;
  const auto hw = wordsOf(h);
  for (const std::string& m : wordsOf(phrase))
    if (std::find(hw.begin(), hw.end(), m) == hw.end()) mods.push_back(wordDirection(m));
  return Capsule::ofMeaning(Space{}, id, wordDirection(h), wordDirection(h + " plane"), mods, std::move(label), rho, phase, w, std::uint32_t(id % 16));
}
// The versor carrying a phrase's meaning head onto it: its modifiers' rotors (meaningCapsule's).
inline MV modifierVersor(const std::string& phrase, const std::string& head) {
  const std::string h = lowered(head);
  const auto hw = wordsOf(h);
  MV R = MV::scalar(1);
  for (const std::string& m : wordsOf(phrase))
    if (std::find(hw.begin(), hw.end(), m) == hw.end()) R = Space::rotor(wordDirection(h), wordDirection(m), Capsule::kModTurn) * R;
  return R;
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
// ---- qecga-1, read for the upgrade: a file a capsule
// A capsule file's key: the last 16 hex digits of its path.
inline std::uint64_t keyOfPath(const std::string& path) { return path.size() >= 16 ? std::stoull(path.substr(path.size() - 16), nullptr, 16) : 0; }
inline bool parseBlob(const std::string& blob, Entry& e, std::uint64_t id) {
  std::istringstream in(blob);
  std::string line;
  if (!std::getline(in, line) || line != "qecga-capsule 1") return false;
  e.cap.id = id, e.cap.actor = std::uint32_t(id % 16), e.cap.rho = kRho;
  bool state = false, head = false, said = false;
  double w = 1, phase = 0;
  while (std::getline(in, line)) {
    const std::size_t sp = line.find(' ');
    const std::string kind = line.substr(0, sp), rest = sp == std::string::npos ? "" : line.substr(sp + 1);
    std::istringstream r(rest);
    if (kind == "key") {
      std::string k, a, rho, w;
      r >> k >> a >> e.cap.actor >> rho >> w;
      e.cap.id = std::stoull(k, nullptr, 16), e.cap.rho = std::strtod(w.c_str(), nullptr);   // a file written with its key
    } else if (kind == "rho") {
      e.cap.rho = std::strtod(rest.c_str(), nullptr);
    } else if (kind == "state") {   // a file written before the multivector was left to its key
      state = true;
      for (double& x : e.cap.state.c) {
        std::string v;
        r >> v;
        x = std::strtod(v.c_str(), nullptr);
      }
    } else if (kind == "amp") {
      std::string a, b;
      r >> a >> b;
      w = std::strtod(a.c_str(), nullptr), phase = std::strtod(b.c_str(), nullptr);
    } else if (kind == "phrase") e.phrase = rest;
    else if (kind == "head") e.head = rest, head = true;
    else if (kind == "said") e.cap.label = rest, said = true;
    else if (kind == "class") e.classes.insert(std::stoull(rest, nullptr, 16));
    else if (kind == "fact") {
      std::string p, o, pol = "0";
      r >> p >> o >> pol;
      e.out.insert({std::uint16_t(std::stoul(p)), std::stoull(o, nullptr, 16), std::strtod(pol.c_str(), nullptr)});
    } else if (kind == "into") {
      std::string p, sub;
      r >> p >> sub;
      e.in.insert({std::uint16_t(std::stoul(p)), std::stoull(sub, nullptr, 16)});
    }
  }
  if (!head) e.head = lastWord(e.phrase);
  if (!said) e.cap.label = e.phrase;
  if (!state) {
    const std::string label = e.cap.label;
    e.cap = meaningCapsule(e.cap.id, e.phrase, e.head, label, e.cap.rho, phase, w);
  }
  e.cap.refresh();
  return true;
}

// ---- a region's blob (qecga-2): the capsules whose key has one domain -- one region of the sphere (placeOf: the
// domain's direction twice the rest) -- each its entity, phrase, what is not its own (head, spelling, radius,
// amplitude), its classes and its facts both ways; integers as varints, a key as its domain, predicate field and entity.
// Its multivector is not written: meaningCapsule gives it again from its phrase and head, exactly as it was made.
namespace bin {
inline void var(std::string& s, std::uint64_t v) {
  for (; v >= 0x80; v >>= 7) s += char(v | 0x80);
  s += char(v);
}
inline void u32(std::string& s, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) s += char(v >> (8 * i));
}
inline void f64(std::string& s, double x) {
  std::uint64_t v;
  std::memcpy(&v, &x, 8);
  for (int i = 0; i < 8; ++i) s += char(v >> (8 * i));
}
inline void str(std::string& s, const std::string& x) { var(s, x.size()), s += x; }
inline void key(std::string& s, std::uint64_t id) {
  const std::uint16_t d = field::domain(id);
  s += char(d), s += char(d >> 8);
  var(s, field::predicate(id)), u32(s, field::entity(id));
}
struct Reader {
  std::string_view b;
  std::size_t at = 0;
  bool bad = false;
  std::uint8_t byte() { return at < b.size() ? std::uint8_t(b[at++]) : (bad = true, 0); }
  std::uint64_t var() {
    std::uint64_t v = 0;
    for (int sh = 0; sh < 64; sh += 7) {
      const std::uint8_t c = byte();
      v |= std::uint64_t(c & 0x7F) << sh;
      if (!(c & 0x80)) break;
    }
    return v;
  }
  std::uint32_t u32() {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= std::uint32_t(byte()) << (8 * i);
    return v;
  }
  double f64() {
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= std::uint64_t(byte()) << (8 * i);
    double x;
    std::memcpy(&x, &v, 8);
    return x;
  }
  std::string str() {
    const std::size_t n = var();
    if (at + n > b.size()) return bad = true, std::string();
    std::string s(b.substr(at, n));
    at += n;
    return s;
  }
  std::uint64_t key() {
    std::uint16_t d = byte();
    d |= std::uint16_t(byte()) << 8;
    const auto p = std::uint16_t(var());
    return field::pack(d, p, u32());
  }
};
}  // namespace bin
inline std::string regionPath(std::uint16_t domain) {
  char b[16];
  std::snprintf(b, sizeof b, "%04x", domain);
  return std::string(kRegionsDir) + "/" + b;
}
inline std::string regionOf(const std::vector<const Entry*>& es) {
  std::string s = "qr1";
  bin::var(s, es.size());
  for (const Entry* e : es) {
    const Capsule& c = e->cap;
    bin::var(s, field::predicate(c.id)), bin::u32(s, field::entity(c.id)), bin::str(s, e->phrase);
    const bool head = e->head != lastWord(e->phrase), said = c.label != e->phrase, rho = c.rho != kRho,
               amp = std::fabs(c.weight() - 1) > 1e-15 || std::fabs(c.phase()) > 1e-15;
    s += char(head | said << 1 | rho << 2 | amp << 3);
    if (head) bin::str(s, e->head);
    if (said) bin::str(s, c.label);
    if (rho) bin::f64(s, c.rho);
    if (amp) bin::f64(s, c.weight()), bin::f64(s, c.phase());
    bin::var(s, e->classes.size());
    for (std::uint64_t k : e->classes) bin::key(s, k);
    bin::var(s, e->out.size());
    for (const auto& [p, o, pol] : e->out) bin::var(s, std::uint64_t(p) << 1 | (pol != 0)), bin::key(s, o);
    bin::var(s, e->in.size());
    for (const auto& [p, x] : e->in) bin::var(s, p), bin::key(s, x);
  }
  return s;
}
inline bool parseRegion(std::string_view blob, std::uint16_t domain, std::vector<Entry>& out) {
  if (blob.substr(0, 3) != "qr1") return false;
  bin::Reader r{blob, 3};
  const std::size_t n = r.var();
  for (std::size_t i = 0; i < n && !r.bad; ++i) {
    Entry e;
    const auto pf = std::uint16_t(r.var());
    const std::uint64_t id = field::pack(domain, pf, r.u32());
    e.phrase = r.str();
    const std::uint8_t f = r.byte();
    e.head = f & 1 ? r.str() : lastWord(e.phrase);
    const std::string label = f & 2 ? r.str() : e.phrase;
    const double rho = f & 4 ? r.f64() : kRho;
    double w = 1, phase = 0;
    if (f & 8) w = r.f64(), phase = r.f64();
    e.cap = meaningCapsule(id, e.phrase, e.head, label, rho, phase, w);
    for (std::size_t k = r.var(); k-- && !r.bad;) e.classes.insert(r.key());
    for (std::size_t k = r.var(); k-- && !r.bad;) {
      const std::uint64_t pd = r.var();
      e.out.insert({std::uint16_t(pd >> 1), r.key(), pd & 1 ? kPi : 0.0});
    }
    for (std::size_t k = r.var(); k-- && !r.bad;) {
      const auto p = std::uint16_t(r.var());
      e.in.insert({p, r.key()});
    }
    out.push_back(std::move(e));
  }
  return !r.bad;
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
    entries_.clear(), regions_.clear(), dirty_.clear(), predsDirty_ = false;
    preds_.clear(), byKey_.clear();
    std::string err, b;
    dir_ = git_ ? git_->dir(branch_, kRegionsDir, &err) : nullptr;
    if (git_ && git_->readBlob(branch_, kPredsPath, &b, &err)) {
      std::istringstream in(b);
      for (std::string line; std::getline(in, line);) {
        const auto f = fieldsOf(line);
        if (f.size() >= 3) preds_[std::uint16_t(std::stoul(f[0]))] = {f[1], f[2]}, byKey_[f[1] + "@" + f[2]] = std::uint16_t(std::stoul(f[0]));
      }
    }
  }
  std::size_t stored() const { return dir_ ? dir_->size() : 0; }   // regions
  std::size_t loaded() const { return entries_.size(); }

  // A region read whole the first time one of its capsules is reached.
  const std::vector<std::uint64_t>& region(std::uint16_t d) {
    if (const auto it = regions_.find(d); it != regions_.end()) return it->second;
    std::vector<std::uint64_t>& ids = regions_[d];
    std::string b;
    std::vector<Entry> got;
    if (dir_ && dir_->read(regionPath(d).substr(std::strlen(kRegionsDir) + 1), &b) && parseRegion(b, d, got))
      for (Entry& e : got) ids.push_back(e.cap.id), entries_.emplace(e.cap.id, std::move(e));
    return ids;
  }
  Entry* find(std::uint64_t id) {
    if (const auto it = entries_.find(id); it != entries_.end()) return &it->second;
    region(field::domain(id));
    const auto it = entries_.find(id);
    return it == entries_.end() ? nullptr : &it->second;
  }
  // The capsules whose head is `head`: in the region its fold names.
  const std::vector<WordLine>* word(const std::string& head) {
    if (const auto it = heads_.find(head); it != heads_.end()) return &it->second;
    std::vector<WordLine> lines;
    for (std::uint64_t id : region(std::uint16_t(fold(head)))) {
      const Entry& e = entries_.at(id);
      if (e.head == head) lines.push_back({id, e.phrase, e.head});
    }
    if (lines.empty()) return nullptr;
    return &heads_.emplace(head, std::move(lines)).first->second;
  }
  // A predicate's number: verb and role folded (the next free number where two folds meet); 0 where it is not kept and
  // `make` is false.
  std::uint16_t pred(const std::string& verb, const std::string& role, bool make) {
    const std::string key = verb + "@" + role;
    if (const auto it = byKey_.find(key); it != byKey_.end()) return it->second;
    if (!make) return 0;
    if (preds_.size() >= 65535) return 0;   // every predicate number taken: the fact is not kept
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
    e.cap = meaningCapsule(id, phrase, e.head, said.empty() ? phrase : said, kRho);
    regions_[field::domain(id)].push_back(id), heads_.erase(e.head);
    dirty_.insert(id);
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
    std::set<std::uint16_t> touched;
    for (std::uint64_t id : dirty_) touched.insert(field::domain(id));
    for (std::uint16_t d : touched) {   // a region written whole, its capsules in key order
      std::vector<std::uint64_t> ids = region(d);
      std::sort(ids.begin(), ids.end());
      std::vector<const Entry*> es;
      for (std::uint64_t id : ids) es.push_back(&entries_.at(id));
      out.push_back({regionPath(d), regionOf(es)});
    }
    if (predsDirty_) {
      std::string b;
      for (const auto& [p, vr] : preds_) b += std::to_string(p) + "\t" + vr.first + "\t" + vr.second + "\n";
      out.push_back({kPredsPath, b});
    }
    dirty_.clear(), predsDirty_ = false;
    return out;
  }
  void forget() {
    if (!dirty_.empty()) return;
    entries_.clear(), regions_.clear(), heads_.clear();
  }

 private:
  synstore::GitStore* git_;
  std::string branch_;
  std::unique_ptr<synstore::GitStore::Dir> dir_;
  std::map<std::uint64_t, Entry> entries_;
  std::map<std::uint16_t, std::vector<std::uint64_t>> regions_;   // each region read: its capsules
  std::map<std::string, std::vector<WordLine>> heads_;
  std::set<std::uint64_t> dirty_;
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
        // a verb is a word of letters: a number, a code or a run of marks read in a verb's place is no relation
        if (!std::all_of(t.verb.begin(), t.verb.end(), [](char c) { return (c >= 'a' && c <= 'z') || c == '-' || c == '\''; })) continue;
        const std::uint16_t p = kept_.pred(t.verb, t.role, true);
        if (!p) continue;
        const std::uint64_t s = kept_.make(en::phrase(st.subject), st.subject.name, saidAs(st.subject, f.subject)).cap.id;
        const std::uint64_t o = kept_.make(en::phrase(st.object), st.object.name, saidAs(st.object, f.object)).cap.id;
        kept_.add(s, p, o, t.denied ? kPi : 0.0);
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
        if (l == "," || en::Grammar::functionWords().count(l)) continue;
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
        if (w != ",") out.terms.push_back(w);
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
    // aligned through the meaning head: the capsules of the head, those whose head-to-phrase versor lies nearest the
    // question's (<Vq ~Vt>_0 greatest; the phrase itself at 1)
    if (const auto* w = kept_.word(base)) {
      const MV Vq = modifierVersor(phrase, base);
      double best = -2;
      for (const WordLine& l : *w) {
        const double a = scalarProduct(Vq, reverse(modifierVersor(l.phrase, l.head)));
        if (a > best + 1e-12) out.clear(), best = a;
        if (a > best - 1e-12 && capsule(l.id)) out.push_back(l.id);
      }
    }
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
        for (std::size_t h = 0; h < n; ++h) {   // its head: the last word, or the last words of a name
          std::string head;
          for (std::size_t k = h; k < n; ++k) head += (k > h ? " " : "") + w[i + k];
          if (const auto* lines = kept_.word(head))
            for (const WordLine& l : *lines)
              if (lowered(l.phrase) == phrase && capsule(l.id)) {
                if (std::find(out.begin(), out.end(), l.id) == out.end()) out.push_back(l.id);
                took = n;
              }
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
  // ---- the conformal flow network (qecga/flow.hpp): every concept a point of the elliptic conformal model in kDims
  // dimensions, moved by its verb facts; every fact a control point of its predicate's flow
  static constexpr int kDims = 256;   // 2^8
  static constexpr double kModifier = 0.3, kControlCap = 1.2;
  std::map<std::uint64_t, flow::Vec> own_, moved_;
  const flow::Vec& ownPoint(std::uint64_t id) {   // its meaning head turned toward its modifiers
    if (const auto it = own_.find(id); it != own_.end()) return it->second;
    flow::Vec u(kDims, 0.0);
    if (Entry* e = kept_.find(id)) {
      u = flow::direction(fold(lowered(e->head)), kDims);
      const auto hw = wordsOf(e->head);
      for (const std::string& m : wordsOf(e->phrase))
        if (std::find(hw.begin(), hw.end(), m) == hw.end()) flow::add(u, flow::direction(fold(m), kDims), kModifier);
      flow::unit(u);
    }
    return own_.emplace(id, std::move(u)).first->second;
  }
  static bool moves(const std::string& verb) { return verb != "be" && verb != "with"; }
  const flow::Vec& pointOf(std::uint64_t id) {   // its own point moved by its verb facts toward their properties
    if (const auto it = moved_.find(id); it != moved_.end()) return it->second;
    flow::Vec u = ownPoint(id);
    if (Entry* e = kept_.find(id)) {
      const Entry x = *e;
      for (const auto& [p, o, pol] : x.out)
        if (const auto pr = kept_.preds().find(p); pol == 0 && pr != kept_.preds().end() && moves(pr->second.first) && kept_.find(o))
          flow::add(u, flow::direction(fold("verb " + pr->second.first), kDims)), flow::add(u, ownPoint(o));
      for (const auto& [p, s] : x.in)
        if (const auto pr = kept_.preds().find(p); pr != kept_.preds().end() && moves(pr->second.first) && kept_.find(s))
          flow::add(u, flow::direction(fold("verb^ " + pr->second.first), kDims)), flow::add(u, ownPoint(s));
      flow::unit(u);
    }
    return moved_.emplace(id, std::move(u)).first->second;
  }
  // A read decoded by the flow: its known concept's point carried by the flow of the control points around it (its own,
  // its head's capsules', those that share a fact's object or subject with it) under the read's predicate, else its verb
  // in any role, else every predicate; the answer the control target nearest where it lands.
  std::optional<Result> flowAnswer(const std::vector<en::Ask>& asks) {
    std::optional<Result> best;
    double bestDot = -2;
    for (const en::Ask& x : asks) {
      if (x.wider || x.polar || x.known.empty()) continue;
      const auto ks = named(x.known, x.knownLemma);
      if (ks.empty()) continue;
      std::vector<std::uint64_t> around(ks);
      const auto take = [&](std::uint64_t id) {
        if (std::find(around.begin(), around.end(), id) == around.end() && capsule(id)) around.push_back(id);
      };
      if (const auto* lines = kept_.word(x.knownLemma))
        for (const WordLine& l : *lines) take(l.id);
      for (std::uint64_t k : ks) {   // those sharing a fact's other end with it: its movement brings them near
        full(k);
        std::vector<std::uint64_t> ends;
        for (std::size_t i : work_.factsOf(k)) ends.push_back(work_.facts()[i].o);
        for (std::size_t i : work_.factsInto(k)) ends.push_back(work_.facts()[i].s);
        for (std::uint64_t e : ends) {
          if (!full(e)) continue;
          for (std::size_t i : std::vector<std::size_t>(work_.factsInto(e))) take(work_.facts()[i].s);
          for (std::size_t i : std::vector<std::size_t>(work_.factsOf(e))) take(work_.facts()[i].o);
        }
      }
      const std::string role = x.read.op.terms[0].role;
      for (int level = 0; level < 3 && !best; ++level) {
        std::vector<flow::Control> cps;
        std::vector<std::pair<std::uint64_t, Hop>> targets;
        for (std::uint64_t s : around) {
          if (!full(s)) continue;
          const auto& idx = x.back ? work_.factsInto(s) : work_.factsOf(s);
          for (std::size_t i : std::vector<std::size_t>(idx)) {
            const Fact& f = work_.facts()[i];
            const auto pr = kept_.preds().find(f.p);
            if (f.polarity != 0 || pr == kept_.preds().end()) continue;
            if (level == 0 && (pr->second.first != x.verb || pr->second.second != role)) continue;
            if (level == 1 && pr->second.first != x.verb) continue;
            const std::uint64_t to = x.back ? f.s : f.o;
            cps.push_back({&pointOf(s), &pointOf(to)});
            targets.push_back({to, Hop{f.s, f.o, f.p, false}});
          }
        }
        if (cps.empty()) continue;
        for (std::uint64_t k : ks) {
          bool held = false;
          const flow::Vec y = flow::carried(cps, pointOf(k), kControlCap, held);
          if (!held) continue;
          for (const auto& [to, hop] : targets) {
            if (std::find(ks.begin(), ks.end(), to) != ks.end()) continue;
            if (const double d = flow::dot(y, pointOf(to)); d > bestDot) {
              bestDot = d;
              Result r;
              r.answers.push_back({to, amplitude(d, 0), {}});
              r.facts.push_back(hop);
              r.chain = label(hop.s) + " -" + kept_.verbSaid(hop.p, 0) + "-> " + label(hop.o);
              r.how = "flow";
              best = r;
            }
          }
        }
      }
    }
    return best;
  }

  // Interference (a micro-program over every concept the question names): each named capsule a branch of amplitude
  // 1/sqrt(n); two steps, each every fact's rotor both ways (OP_CAP_FOCUS, OP_ABDUCE_STEP under kAny: each landing
  // decided by the cap test, each branch's amplitude shared among its capsule's facts), a fact under the question's own
  // verb carrying its branch in phase twice over; the branches landing at one capsule added (OP_INTERFERE_LOCAL). Kept:
  // the capsules of the kind the question word asks (OP_CONSTRAIN: a number for when and how many, a name for who) that
  // the question does not itself say. The answer: where the amplitudes add up most.
  Result interfere(const std::string& q, const std::vector<en::Ask>& asks) {
    Result r;
    const auto& fw = en::Grammar::functionWords();
    std::vector<std::string> words;
    for (const auto& ws : en::sentencesOf(q))
      for (const std::string& w : ws)
        if (const std::string l = lowered(w); l != "," && !fw.count(l)) words.push_back(l);
    const std::set<std::string> said(words.begin(), words.end());
    const auto saysOnly = [&](const std::string& phrase) {
      for (const std::string& w : wordsOf(phrase))
        if (!said.count(w) && !fw.count(w)) return false;
      return true;
    };
    // the question's capsules: every noun phrase it names, each aligned to the text through its meaning head
    std::vector<std::uint64_t> sources;
    for (const synaptic::Concept& c : en::conceptsOf(q))
      for (std::uint64_t id : named(en::phrase(c), c.name))
        if (std::find(sources.begin(), sources.end(), id) == sources.end()) sources.push_back(id);
    // and the text's capsules the question says outright: its runs of words that are a capsule's phrase, and the
    // capsules of a word it says whose every word it says
    for (std::uint64_t id : namedIn(q))
      if (std::find(sources.begin(), sources.end(), id) == sources.end()) sources.push_back(id);
    for (const std::string& w : said)
      if (const auto* lines = kept_.word(w))
        for (const WordLine& l : *lines)
          if (saysOnly(l.phrase) && capsule(l.id) && std::find(sources.begin(), sources.end(), l.id) == sources.end()) sources.push_back(l.id);
    if (sources.empty()) return r;
    std::set<std::string> verbs;
    for (const en::Ask& x : asks) verbs.insert(x.verb);
    for (const std::string& w : words) verbs.insert(en::Grammar::here().base(w));
    const std::string first = lowered(en::sentencesOf(q).empty() ? std::string() : en::sentencesOf(q)[0][0]), ql = lowered(q);
    const int kind = first == "when" || ql.find("how many") != std::string::npos || ql.find("how much") != std::string::npos ||
                             ql.find("what year") != std::string::npos
                         ? 1
                         : first == "who" || first == "whom" ? 2 : 0;
    const std::set<std::uint64_t> from(sources.begin(), sources.end());
    std::map<std::uint64_t, Answer> landed;   // each capsule's branches added
    std::vector<Answer> front = seedsOf(sources);
    for (int k = 0; k < 2 && !front.empty(); ++k) {
      std::map<std::uint64_t, Answer> next;
      for (bool back : {false, true})
        for (Answer a : step(front, kAny, back)) {
          const auto hops = hopsOf(a);
          if (hops.empty()) continue;
          const auto pr = kept_.preds().find(hops.back().p);
          if (pr != kept_.preds().end() && verbs.count(pr->second.first)) a.a = a.a * 2.0;
          auto [it, fresh] = next.try_emplace(a.capsule, a);
          if (!fresh) {
            if (magnitude(a.a) > magnitude(it->second.a)) it->second.path = a.path;
            it->second.a = it->second.a + a.a;
          }
        }
      front.clear();
      for (auto& [c, a] : next) {
        if (!from.count(c)) {
          auto [it, fresh] = landed.try_emplace(c, a);
          if (!fresh) {
            if (magnitude(a.a) > magnitude(it->second.a)) it->second.path = a.path;
            it->second.a = it->second.a + a.a;
          }
        }
        front.push_back(a);
      }
      std::stable_sort(front.begin(), front.end(), [](const Answer& x, const Answer& y) { return magnitude(x.a) > magnitude(y.a); });
      if (front.size() > kWidth) front.resize(kWidth);
    }
    const Answer* best = nullptr;
    for (const auto& [c, a] : landed) {
      const std::string l = label(c);
      if (kind == 1 && !std::any_of(l.begin(), l.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)); })) continue;
      if (kind == 2 && (l.empty() || !std::isupper(static_cast<unsigned char>(l[0])))) continue;
      if (Entry* e = kept_.find(c); !e || saysOnly(e->phrase)) continue;
      if (!best || magnitude(a.a) > magnitude(best->a)) best = &a;
    }
    if (!best) return r;
    r.answers.push_back(*best);
    for (const Hop& h : hopsOf(*best)) {
      r.facts.push_back(h);
      r.chain += (r.chain.empty() ? "" : "; ") + label(h.s) + " -" + kept_.verbSaid(h.p, h.denied ? kPi : 0) + "-> " + label(h.o);
    }
    r.how = "interference";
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
    for (const auto& pass : passes)
      if (auto r = pass()) return *r;
    if (Result r = navigate(q); !r.answers.empty()) return r;
    if (auto r = flowAnswer(asks)) return *r;   // what no text stated: the conformal flow over the moved concepts
    return interfere(q, asks);
  }
};

// ---- upgrade: a store of an earlier format (operators-3, -4, -5: each concept's file of facts by name) written as
// capsules in place, without reading any text again; the earlier files removed.
inline bool upgrade(synstore::GitStore& git, const std::string& branch, std::FILE* say = stderr) {
  const std::string from = codecOf(git, branch);
  if (!earlier(from)) return false;
  std::string err;
  if (from == "qecga-1" || from == "qecga-2") {   // the same capsules and facts, each capsule made again about its meaning head
    std::vector<Entry> all;
    if (from == "qecga-1")
      git.readAll(branch, "q/c", [&](const std::string& path, std::string_view b) {
        Entry e;
        if (parseBlob(std::string(b), e, keyOfPath(path))) all.push_back(std::move(e));
      }, &err);
    else
      git.readAll(branch, kRegionsDir, [&](const std::string& path, std::string_view b) {
        parseRegion(b, std::uint16_t(std::stoul(path.substr(path.size() - 4), nullptr, 16)), all);
      }, &err);
    std::map<std::uint16_t, std::pair<std::string, std::string>> preds;
    {
      std::string b;
      if (git.readBlob(branch, kPredsPath, &b, &err)) {
        std::istringstream in(b);
        for (std::string l; std::getline(in, l);)
          if (const auto f = fieldsOf(l); f.size() >= 3) preds[std::uint16_t(std::stoul(f[0]))] = {f[1], f[2]};
      }
    }
    Kept k(nullptr, branch);   // in memory: every capsule made again, every fact added again, then written
    std::map<std::uint64_t, std::uint64_t> id;
    std::sort(all.begin(), all.end(), [](const Entry& a, const Entry& b) { return a.cap.id < b.cap.id; });
    for (const Entry& e : all) id[e.cap.id] = k.make(e.phrase, e.head, e.cap.label).cap.id;
    for (const Entry& e : all)
      for (const auto& [p, o, pol] : e.out)
        if (const auto pr = preds.find(p); pr != preds.end() && id.count(o))
          if (const std::uint16_t np = k.pred(pr->second.first, pr->second.second, true)) k.add(id.at(e.cap.id), np, id.at(o), pol);
    std::vector<synstore::GitStore::Put> puts = k.puts();
    puts.push_back({kCodecPath, kCodec});
    if (!git.commit(branch, puts, {"q/c", "q/w"}, "upgrade: capsules about their meaning heads", nullptr, &err)) throw std::runtime_error("upgrade: commit failed: " + err);
    if (say) std::fprintf(say, "upgrade: %zu capsules from %s: the store is %s\n", all.size(), from.c_str(), kCodec);
    return true;
  }
  struct Was {
    std::string name, base, said;
    std::vector<std::tuple<std::string, std::string, bool, std::string>> facts;   // verb, role, denied, object name
  };
  std::vector<Was> all;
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
