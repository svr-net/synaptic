// qecga/live.hpp -- the knowledge store on a branch of the git store, and the engine over it: texts read into facts,
// the store settled on S^n, questions answered by the stated facts as operators, verdicts kept, earlier stores upgraded -- every
// step an agent's program (qecga/agents.hpp).
//
// On the branch (codec "qecga-1", at c/codec):
//   q/b          the base (qb7): the whole store in one file, grouped by meaning -- every concept in the order of its
//                kind tree (the phrase that names it, its head, how it is said, its classes, its facts: predicate,
//                object, polarity) and every verb (how it is said, its role). Written whole at every change; nothing
//                is filed by a hash beside it, and no capsule keeps an agent
//   q/n          every point the settle placed on S^n (nsphere.hpp: qn2, the dimension, then key and direction each)
//   q/a          each sense's adaptation (qa1: the sphere it is tested in, its parts' subjects where it is parted)
//   p/<key>      how far an ingest has read a source
// No text, title, document, order of reading or count is kept. The engine reads each file memory-mapped
// (synstore::GitStore::map). Earlier formats (one file per capsule, hash-filed shards, word files, a predicate table,
// S^2 frames) are read and folded into the base at the next write.
//
// A concept's key: its head word folded into the domain field, its phrase into the entity field (it is found by its
// phrase; it means nothing by where its key puts it). A fact "s v o" (v a verb in a role, or denied: an operator of its
// own) is carried by v's sense for o on S^n: the rotor from the blend of the sense's subjects to o, then the dilation
// about o that carries every subject into o's cap (nsphere.hpp) -- what the settle learns by; answering reads each fact
// as its own rotor instead (below). The settle places the points by the owner's gradient seek; a session places what was
// read since the same way, the settled points held.
//
// A question is answered by the session's agents (qecga/agents.hpp), one path for every question, with no verb's versor
// and no cap (the owner, 2026-12-03). The orchestrator runs the question's program, each op by the agent whose purpose it
// is: the question agent reads it (synaptic's English program), the store agent finds the concepts it names, the answer
// agent closes its gap from what the concept agents (one a kind-tree family) say a concept's facts reach -- each stated
// fact its own operator, the rotor turning its subject's point onto its object's, incidence deciding, in compute's fused
// kernel (walk_n reach) -- several closing it, the concept agents' walk from every concept the question names (compute
// walk_n, kIncidence) keeps the one each reaches by one fact; a yes / no question by the polarity of the fact joining
// its concepts. The grammar agent says the answer as a sentence, from the capsules' facts and the question alone: no
// source is kept to say it from.
#pragma once

#include <array>
#if !defined(__wasi__)
#include <thread>
#endif
#include <cctype>
#include <chrono>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "arith.hpp"   // compute: keys and hashes
#include "parallel.hpp"
#include "qecga/agents.hpp"
#include "qecga/kernels.hpp"
#include "qecga/nsphere.hpp"
#include "qecga/walk_n.hpp"   // compute: the concept agents' walk (kIncidence: each fact its own rotor)
#include "synaptic/english.hpp"
#include "synstore/git_store.hpp"
#include "synstore/store.hpp"

namespace qecga::live {

namespace en = synaptic::english;
namespace walk = qecga::sphere::walk;
namespace sp = qecga::sphere;

inline constexpr const char* kCodec = "qecga-1";
inline constexpr const char* kCodecPath = "c/codec";
inline constexpr const char* kCapsDir = "q/c";
inline constexpr const char* kWordsDir = "q/w";
inline constexpr const char* kPredsPath = "q/p";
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

// A capsule as the store keeps it: its key and how it is said. Its point is on S^n (q/n, or its key's frame point
// there); the agent that owns it is its kind tree's family (familiesOf), never kept and never a hash of its key.
struct Held {
  std::uint64_t id = 0;
  std::string label;
};
struct Entry {
  Held cap;
  std::string phrase, head;
  std::set<std::uint64_t> classes;
  std::set<std::tuple<std::uint16_t, std::uint64_t, double>> out;   // predicate, object, polarity
  std::set<std::uint64_t> in;   // the subjects of facts into it: each fact kept once, in its subject; this the way back
};
inline std::string bytesOfBase64(const std::string& text) {
  std::string bytes;
  std::uint32_t acc = 0;
  int bits = 0;
  for (char c : text) {
    const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
    if (v < 0) continue;
    acc = (acc << 6) | std::uint32_t(v), bits += 6;
    if (bits >= 8) bits -= 8, bytes.push_back(char((acc >> bits) & 0xFF));
  }
  return bytes;
}
inline std::vector<std::uint64_t> keysOf(const std::string& text) {
  const std::string bytes = bytesOfBase64(text);
  std::vector<std::uint64_t> out;
  for (std::size_t at = 0; at + 8 <= bytes.size(); at += 8) {
    std::uint64_t k = 0;
    for (int b = 0; b < 8; ++b) k |= std::uint64_t(std::uint8_t(bytes[at + std::size_t(b)])) << (8 * b);
    out.push_back(k);
  }
  return out;
}

// ---- an earlier store's shards, read to take them into the base and removed: capsules and verbs it filed by a hash
// of their keys, q/s/<0-f>/<bucket> and q/s/<0-f>/v. Nothing is filed so any more (holdingOf, Kept).
inline constexpr const char* kShardsDir = "q/s";
inline constexpr std::uint32_t kAgents = 16;   // the earlier store's sixteen shard directories
inline std::string shardDirOf(std::uint32_t a) {
  char b[8];
  std::snprintf(b, sizeof b, "%x", a);
  return std::string(kShardsDir) + "/" + b;
}

// ---- a verb: how it is said, and the role a preposition gives it ("kill", "discover@in"); kept in the base (qb6 on).
// An earlier store's verb shards (q/s/<0-f>/v: "qv1", then "k PRED AGENT", "p VERB", "r ROLE" lines) are read, and
// removed when the base is next written.
inline constexpr const char* kVerbShard = "v";
struct VerbCap {
  std::string verb, role;
};
inline void verbsOfShard(std::string_view text, std::map<std::uint16_t, VerbCap>* out) {
  std::istringstream in{std::string(text)};
  std::uint16_t p = 0;
  bool at = false;
  for (std::string line; std::getline(in, line);) {
    if (line == "qv1") { at = false; continue; }
    const std::size_t sp = line.find(' ');
    if (sp == std::string::npos) continue;
    const std::string tag = line.substr(0, sp), rest = line.substr(sp + 1);
    if (tag == "k") p = std::uint16_t(std::stoul(rest)), at = true, (*out)[p];
    else if (!at) continue;
    else if (tag == "p") (*out)[p].verb = rest;
    else if (tag == "r") (*out)[p].role = rest;   // an earlier store's S^2 versor lines ("x") are let go
  }
}
// A shard's capsules, each read as its own blob: a line "qc4" (an earlier store's "qc3") opens each, and no other line
// is one.
inline std::size_t capsuleOpenerAt(std::string_view text, std::size_t from) {   // the next opener's line, or npos
  for (std::size_t at = from; at < text.size();) {
    if (text.substr(at, 4) == "qc4\n" || text.substr(at, 4) == "qc3\n") return at;
    const std::size_t nl = text.find('\n', at);
    if (nl == std::string_view::npos) break;
    at = nl + 1;
  }
  return std::string_view::npos;
}
inline std::vector<std::string> blobsOfShard(std::string_view text) {
  std::vector<std::string> out;
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t next = capsuleOpenerAt(text, at + 1);
    const std::size_t end = next == std::string_view::npos ? text.size() : next;
    out.emplace_back(text.substr(at, end - at));
    at = end;
  }
  return out;
}

// An earlier store's capsule blob ("qc3", "qc4": a line each, tagged -- k KEY [AGENT ...], p PHRASE, h HEAD, s SAID,
// c CLASS, f PRED OBJ [POL], r KEYS; or "qecga-capsule 1", every line spelled out), read when an earlier store is
// opened and taken into the base; its agent and any S^2 state let go.
inline bool parseBlob(const std::string& blob, Entry& e) {
  std::istringstream in(blob);
  std::string line;
  if (!std::getline(in, line)) return false;
  const bool v3 = line == "qc3" || line == "qc4";
  if (!v3 && line != "qecga-capsule 1") return false;
  bool head = false, said = false;
  while (std::getline(in, line)) {
    const std::size_t sp = line.find(' ');
    std::string kind = line.substr(0, sp);
    const std::string rest = sp == std::string::npos ? "" : line.substr(sp + 1);
    std::istringstream r(rest);
    if (v3) {   // the compact tags, read as the spelled-out ones
      static const std::map<std::string, std::string> tag = {{"p", "phrase"}, {"h", "head"}, {"s", "said"},
                                                             {"c", "class"}, {"f", "fact"}, {"i", "into"}};   // "i": format 3 before the way back was keys
      if (kind == "k") {
        std::string k;
        r >> k;   // its agent, as an earlier store kept it: let go
        e.cap.id = std::stoull(k, nullptr, 16);
        continue;
      }
      if (kind == "m") continue;   // qc3's S^2 free part
      if (const auto t = tag.find(kind); t != tag.end()) kind = t->second;
    }
    if (kind == "key") {
      std::string k;
      r >> k;
      e.cap.id = std::stoull(k, nullptr, 16);
    } else if (kind == "state") {
      // an earlier store's S^2 state: let go
    } else if (kind == "phrase") e.phrase = rest;
    else if (kind == "head") e.head = rest, head = true;
    else if (kind == "said") e.cap.label = rest, said = true;
    else if (kind == "class") e.classes.insert(std::stoull(rest, nullptr, 16));
    else if (kind == "fact") {
      std::string p, o, pol;
      r >> p >> o >> pol;
      e.out.insert({std::uint16_t(std::stoul(p)), std::stoull(o, nullptr, 16), pol.empty() ? 0.0 : std::strtod(pol.c_str(), nullptr)});
    } else if (kind == "into") {   // an earlier store's way back: the predicate and the subject
      std::string p, sub;
      r >> p >> sub;
      e.in.insert(std::stoull(sub, nullptr, 16));
    } else if (kind == "r") {
      for (std::uint64_t k : keysOf(rest)) e.in.insert(k);
    }
  }
  if (v3) {
    if (!head) e.head = lastWord(e.phrase);
    if (!said) e.cap.label = e.phrase;
  }
  return true;
}

// An earlier store's verbs (its agents' verb shards, else its predicate table), each file read into *old.
inline std::map<std::uint16_t, VerbCap> earlierVerbsOf(synstore::GitStore& git, const std::string& branch, std::vector<std::string>* old) {
  std::map<std::uint16_t, VerbCap> out;
  std::string b, err;
  bool any = false;
  for (std::uint32_t a = 0; a < kAgents; ++a)
    if (git.readBlob(branch, shardDirOf(a) + "/" + kVerbShard, &b, &err)) verbsOfShard(b, &out), any = true, old->push_back(shardDirOf(a) + "/" + kVerbShard);
  if (git.readBlob(branch, "q/v", &b, &err)) old->push_back("q/v");   // an earlier store's S^2 versors, let go
  if (any) return out;
  if (git.readBlob(branch, kPredsPath, &b, &err)) {
    old->push_back(kPredsPath);
    std::istringstream in(b);
    for (std::string line; std::getline(in, line);) {
      const auto f = fieldsOf(line);
      if (f.size() >= 2) out[std::uint16_t(std::stoul(f[0]))].verb = f[1], out[std::uint16_t(std::stoul(f[0]))].role = f.size() > 2 ? f[2] : "";
    }
  }
  return out;
}



// ---- the base (the owner, 2026-11-29, and the owner's choice of 2026-12-01: one file, grouped by meaning,
// memory-mapped): every capsule the store holds and every verb, in one blob, in the order of the kind tree -- each
// concept under the kind it is most specifically of, siblings by key -- written compactly and exactly:
//   qb7, its verbs (each its number, how it is said, its role), a token dictionary (each token of a phrase once),
//     then each concept: flags; its key where it is not made again (a concept's from its phrase and head, a sense's from its concept's and its number); its phrase
//     as token numbers; its parent (how many concepts before it); its kind facts as "up k levels, verb" -- the kind
//     each names is an ancestor on the tree, its program a prefix of the concept's, so no object is kept for it; its
//     classes and every other fact as references (a concept's number, or an outside key); its head and how it is said
//     where they differ from the phrase's
//   Its point is on S^n (q/n), not here; the agent that owns it is its kind tree's family (familiesOf), made again,
//   never kept. The way back and the word index are not kept: they are built again as the base is read. Nothing
//   counted, no source. Earlier bases (qb1-qb6: an S^2 point and radius, an agent a hash of the key) are read, those
//   let go.
inline constexpr const char* kBasePath = "q/b";
namespace base {
inline void putU8(std::string& b, std::uint8_t x) { b.push_back(char(x)); }
inline void putVar(std::string& b, std::uint64_t x) { while (x >= 128) b.push_back(char((x & 127) | 128)), x >>= 7; b.push_back(char(x)); }
inline void putU64(std::string& b, std::uint64_t x) { for (int i = 0; i < 8; ++i) b.push_back(char((x >> (8 * i)) & 255)); }
inline void putF64(std::string& b, double d) { std::uint64_t x; std::memcpy(&x, &d, 8); putU64(b, x); }
inline void putStr(std::string& b, const std::string& t) { putVar(b, t.size()); b += t; }
struct Reader {
  std::string_view b;
  std::size_t at = 0;
  bool ok = true;
  std::uint8_t u8() { if (at >= b.size()) { ok = false; return 0; } return std::uint8_t(b[at++]); }
  std::uint64_t var() { std::uint64_t x = 0; for (int sh = 0; sh < 64; sh += 7) { const std::uint8_t c = u8(); x |= std::uint64_t(c & 127) << sh; if (!(c & 128)) break; } return x; }
  std::uint64_t u64() { std::uint64_t x = 0; for (int i = 0; i < 8; ++i) x |= std::uint64_t(u8()) << (8 * i); return x; }
  double f64() { const std::uint64_t x = u64(); double d; std::memcpy(&d, &x, 8); return d; }
  double f32() { std::uint32_t x = 0; for (int i = 0; i < 4; ++i) x |= std::uint32_t(u8()) << (8 * i); float f; std::memcpy(&f, &x, 4); return double(f); }
  std::string str() { const std::size_t n = std::size_t(var()); if (at + n > b.size()) { ok = false; return {}; } std::string t(b.substr(at, n)); at += n; return t; }
};
inline std::vector<std::string> tokensOf(const std::string& phrase) {
  std::vector<std::string> t;
  std::size_t from = 0;
  for (std::size_t i = 0; i <= phrase.size(); ++i)
    if (i == phrase.size() || phrase[i] == ' ') { t.push_back(phrase.substr(from, i - from)); from = i + 1; }
  return t;
}
enum : std::uint8_t { kHead = 1, kSaid = 2, kFree = 4, kRaw = 8, kOrient = 16, kKeySense = 64, kKeyWhole = 128 };   // kFree, kOrient: qb4's
}  // namespace base

// The kind tree of a store's capsules (es in key order): each concept's parent the kind it is most specifically of (one
// that is itself of another of its kinds) among the verbs whose facts are kinds ("be", "kind"), never a descendant of it;
// ties by key. -1: a root.
inline std::vector<std::int64_t> kindTree(const std::vector<const Entry*>& ps, const std::map<std::uint16_t, VerbCap>& verbs) {
  struct View {   // es[i] read through the pointers
    const std::vector<const Entry*>& p;
    const Entry& operator[](std::size_t i) const { return *p[i]; }
    std::size_t size() const { return p.size(); }
  } es{ps};
  std::set<std::uint16_t> kindOps;
  for (const auto& [p, v] : verbs)
    if ((v.verb == "be" || v.verb == "kind") && v.role.empty()) kindOps.insert(p);
  std::unordered_map<std::uint64_t, std::size_t> at;
  for (std::size_t i = 0; i < es.size(); ++i) at[es[i].cap.id] = i;
  const auto isKind = [&](const auto& f) { return std::get<2>(f) == 0 && kindOps.count(std::get<0>(f)) && at.count(std::get<1>(f)); };
  const std::size_t N = es.size();
  std::vector<std::int64_t> parent(N, -1);
  for (std::size_t i = 0; i < N; ++i) {
    std::vector<std::size_t> ks;
    for (const auto& f : es[i].out) if (isKind(f) && at[std::get<1>(f)] != i) ks.push_back(at[std::get<1>(f)]);
    std::sort(ks.begin(), ks.end(), [&](std::size_t a, std::size_t b) { return es[a].cap.id < es[b].cap.id; });
    std::int64_t pick = -1;
    for (std::size_t k : ks) {
      bool loops = false;
      for (std::int64_t x = parent[k]; x >= 0 && !loops; x = parent[std::size_t(x)]) loops = std::size_t(x) == i;
      if (loops) continue;
      bool specific = false;
      for (std::size_t j : ks)
        if (j != k)
          for (const auto& g : es[k].out) specific = specific || (isKind(g) && at[std::get<1>(g)] == j);
      if (pick < 0 || specific) pick = std::int64_t(k);
      if (specific) break;
    }
    parent[i] = pick;
  }
  for (std::size_t i = 0; i < N; ++i) {   // a cycle closed by later choices: cut
    std::set<std::size_t> seen{i};
    for (std::int64_t x = parent[i]; x >= 0; x = parent[std::size_t(x)])
      if (!seen.insert(std::size_t(x)).second) { parent[i] = -1; break; }
  }
  return parent;
}
// Each capsule's family: the root of its kind tree -- the concept agent that owns it (grouped by meaning, never by a
// hash of its key). Families numbered in their roots' key order.
inline std::vector<std::uint32_t> familiesOf(const std::vector<const Entry*>& es, const std::map<std::uint16_t, VerbCap>& verbs) {
  const auto parent = kindTree(es, verbs);
  std::vector<std::uint32_t> family(es.size());
  std::unordered_map<std::size_t, std::uint32_t> number;
  for (std::size_t i = 0; i < es.size(); ++i)   // es in key order: roots numbered in theirs
    if (parent[i] < 0) number.emplace(i, std::uint32_t(number.size()));
  for (std::size_t i = 0; i < es.size(); ++i) {
    std::size_t r = i;
    while (parent[r] >= 0) r = std::size_t(parent[r]);
    family[i] = number.at(r);
  }
  return family;
}
inline std::vector<const Entry*> pointersOf(const std::vector<Entry>& es) {
  std::vector<const Entry*> ps;
  ps.reserve(es.size());
  for (const Entry& e : es) ps.push_back(&e);
  return ps;
}
inline std::vector<std::int64_t> kindTree(const std::vector<Entry>& es, const std::map<std::uint16_t, VerbCap>& verbs) { return kindTree(pointersOf(es), verbs); }
inline std::vector<std::uint32_t> familiesOf(const std::vector<Entry>& es, const std::map<std::uint16_t, VerbCap>& verbs) { return familiesOf(pointersOf(es), verbs); }
// The base of a store's capsules and its verbs: the whole store in one file, grouped by meaning (the kind tree).
inline std::string baseOf(const std::vector<Entry>& es, const std::map<std::uint16_t, VerbCap>& verbs) {
  using namespace base;
  std::unordered_map<std::uint64_t, std::size_t> at;
  for (std::size_t i = 0; i < es.size(); ++i) at[es[i].cap.id] = i;
  std::set<std::uint16_t> kindOps;   // the verbs whose facts are kinds: their objects ancestors, kept as "up k"
  for (const auto& [p, v] : verbs)
    if ((v.verb == "be" || v.verb == "kind") && v.role.empty()) kindOps.insert(p);
  const auto isKind = [&](const auto& f) { return std::get<2>(f) == 0 && kindOps.count(std::get<0>(f)) && at.count(std::get<1>(f)); };
  const std::size_t N = es.size();
  const std::vector<std::int64_t> parent = kindTree(es, verbs);
  std::vector<std::vector<std::size_t>> kids(N);
  std::vector<std::size_t> roots;
  for (std::size_t i = 0; i < N; ++i) (parent[i] >= 0 ? kids[std::size_t(parent[i])] : roots).push_back(i);
  const auto byKey = [&](std::size_t a, std::size_t b) { return es[a].cap.id < es[b].cap.id; };
  std::sort(roots.begin(), roots.end(), byKey);
  for (auto& k : kids) std::sort(k.begin(), k.end(), byKey);
  std::vector<std::size_t> order;   // depth first: a concept, then its family
  order.reserve(N);
  std::vector<std::size_t> stack(roots.rbegin(), roots.rend());
  while (!stack.empty()) {
    const std::size_t c = stack.back();
    stack.pop_back();
    order.push_back(c);
    for (auto it = kids[c].rbegin(); it != kids[c].rend(); ++it) stack.push_back(*it);
  }
  std::vector<std::size_t> pos(N);
  for (std::size_t k = 0; k < N; ++k) pos[order[k]] = k;
  std::unordered_map<std::string, std::vector<std::size_t>> byPhrase;   // a sense's concept: one of its phrase
  for (std::size_t i = 0; i < N; ++i) byPhrase[es[i].phrase].push_back(i);
  // the dictionary
  std::map<std::string, std::size_t> tok;
  std::vector<std::string> toks;
  for (const Entry& e : es)
    for (const std::string& t : tokensOf(e.phrase))
      if (tok.try_emplace(t, toks.size()).second) toks.push_back(t);
  std::string b = "qb7\n";
  putVar(b, verbs.size());   // the verbs first: each its number, how it is said, its role
  for (const auto& [p, v] : verbs) putVar(b, p), putStr(b, v.verb), putStr(b, v.role);
  putVar(b, toks.size());
  for (const std::string& t : toks) putStr(b, t);
  putVar(b, N);
  const auto ref = [&](std::string& out, std::uint64_t key) {   // a concept's number + 1, or 0 and its key
    if (const auto it = at.find(key); it != at.end()) putVar(out, pos[it->second] + 1);
    else putVar(out, 0), putU64(out, key);
  };
  for (std::size_t k = 0; k < N; ++k) {
    const Entry& e = es[order[k]];
    std::uint8_t flags = 0;
    if (e.head != lastWord(e.phrase)) flags |= kHead;
    if (e.cap.label != e.phrase) flags |= kSaid;
    std::string joined;
    for (const std::string& t : tokensOf(e.phrase)) joined += (joined.empty() ? "" : " ") + t;
    if (joined != e.phrase) flags |= kRaw;
    // its key: from its phrase; or a sense's, from the concept of its phrase it was parted from and its number
    std::uint64_t senseNo = 0, bump = 0;
    std::int64_t of = -1;
    if (e.cap.id != keyFor(e.phrase, e.head)) {
      for (std::size_t j : byPhrase[e.phrase]) {
        if (j == order[k] || of >= 0) continue;
        for (std::uint64_t m = 0; m < 64 && of < 0; ++m) {
          const std::uint64_t n1 = compute::senseNumber(e.cap.id, es[j].cap.id, m);   // compute's: its number + 1
          if (n1 >= 1 && n1 <= 4096) senseNo = n1 - 1, bump = m, of = std::int64_t(j);
        }
      }
      flags |= of >= 0 ? kKeySense : kKeyWhole;
    }
    putU8(b, flags);
    if (flags & kKeySense) putVar(b, senseNo), putVar(b, bump), putVar(b, pos[std::size_t(of)]);
    if (flags & kKeyWhole) putU64(b, e.cap.id);
    if (flags & kRaw) putStr(b, e.phrase);
    else {
      const auto ts = tokensOf(e.phrase);
      putVar(b, ts.size());
      for (const std::string& t : ts) putVar(b, tok[t]);
    }
    if (flags & kHead) putStr(b, e.head);
    if (flags & kSaid) putStr(b, e.cap.label);
    const std::int64_t par = parent[order[k]];
    putVar(b, par < 0 ? 0 : k - pos[std::size_t(par)]);   // how many concepts back its parent is (0: none)
    // its kind facts: those whose object is an ancestor, as how far up; the rest as facts
    std::vector<std::pair<std::size_t, std::uint16_t>> up;
    std::vector<std::tuple<std::uint16_t, std::uint64_t, double>> rest;
    for (const auto& f : e.out) {
      std::size_t d = 0;
      bool found = false;
      if (isKind(f))
        for (std::int64_t x = par; x >= 0 && !found; x = parent[std::size_t(x)]) {
          ++d;
          found = es[std::size_t(x)].cap.id == std::get<1>(f);
        }
      if (found) up.push_back({d, std::get<0>(f)});
      else rest.push_back(f);
    }
    putVar(b, up.size());
    for (const auto& [d, p] : up) putVar(b, d), putVar(b, p);
    putVar(b, e.classes.size());
    for (std::uint64_t c : e.classes) ref(b, c);
    putVar(b, rest.size());
    for (const auto& [p, o, pol] : rest) {
      putVar(b, p), ref(b, o), putU8(b, pol != 0);
      if (pol != 0) putF64(b, pol);
    }
  }
  return b;
}
// A base's keys alone (its dictionary passed over, nothing else read): what a page counts of a store's size.
inline bool entriesOfBase(std::string_view blob, std::vector<Entry>* out, std::map<std::uint16_t, VerbCap>* verbs = nullptr);
inline std::vector<std::uint64_t> keysOfBase(std::string_view blob) {
  if (blob.substr(0, 4) == "qb4\n" || blob.substr(0, 4) == "qb5\n" || blob.substr(0, 4) == "qb6\n" || blob.substr(0, 4) == "qb7\n") {   // its keys are made again from what it keeps: read it whole
    std::vector<Entry> es;
    std::vector<std::uint64_t> keys;
    if (entriesOfBase(blob, &es))
      for (const Entry& e : es) keys.push_back(e.cap.id);
    return keys;
  }
  base::Reader r{blob};
  if (blob.substr(0, 4) != "qb1\n" && blob.substr(0, 4) != "qb3\n") return {};
  r.at = 4;
  for (std::size_t t = std::size_t(r.var()); t-- > 0 && r.ok;) r.str();
  std::vector<std::uint64_t> keys(std::size_t(r.var()));
  for (auto& k : keys) k = r.u64();
  if (!r.ok) return {};
  return keys;
}
// A base read back: every capsule as it was written, its way back built again from the facts.
inline bool entriesOfBase(std::string_view blob, std::vector<Entry>* out, std::map<std::uint16_t, VerbCap>* verbs) {
  using namespace base;
  Reader r{blob};
  const std::string_view v = blob.substr(0, 4);
  const bool qb7 = v == "qb7\n", qb6 = v == "qb6\n" || qb7, qb5 = v == "qb5\n" || qb6, f32 = v == "qb3\n" || v == "qb4\n", keyless = v == "qb4\n" || qb5;
  if (!f32 && !qb5 && v != "qb1\n") return false;
  r.at = 4;
  if (qb6)   // its verbs
    for (std::size_t n = std::size_t(r.var()); n-- > 0 && r.ok;) {
      const std::uint16_t p = std::uint16_t(r.var());
      VerbCap vc;
      vc.verb = r.str(), vc.role = r.str();
      if (verbs) (*verbs)[p] = std::move(vc);
    }
  std::vector<std::string> toks(std::size_t(r.var()));
  for (auto& t : toks) t = r.str();
  const std::size_t N = std::size_t(r.var());
  std::vector<std::uint64_t> keys(N, 0);
  if (!keyless)
    for (auto& k : keys) k = r.u64();
  // every record first, its references as positions; the keys then, and every reference resolved
  struct Ref { std::uint64_t pos = 0, key = 0; };   // pos: a concept's number + 1; 0: key, an outside key
  struct Rec {
    std::uint8_t flags = 0;
    std::int64_t orient = -1;   // a sense's concept (qb5), or the concept qb4 made its S^2 orientation from
    std::uint64_t senseNo = 0, bump = 0;
    std::vector<std::pair<std::size_t, std::uint16_t>> ups;
    std::vector<Ref> classes;
    std::vector<std::tuple<std::uint16_t, Ref, double>> facts;
  };
  std::vector<Rec> rec(N);
  std::vector<std::int64_t> parent(N, -1);
  out->clear(), out->resize(N);
  const auto ref = [&]() { Ref x; x.pos = r.var(); if (!x.pos) x.key = r.u64(); return x; };
  for (std::size_t k = 0; k < N && r.ok; ++k) {
    Entry& e = (*out)[k];
    Rec& c = rec[k];
    if (!qb7) r.u8();   // an earlier base's agent, a hash of the key: let go
    c.flags = r.u8();
    if (c.flags & kKeySense) c.senseNo = r.var(), c.bump = r.var();
    if (qb5 && (c.flags & kKeySense)) c.orient = std::int64_t(r.var());
    if (c.flags & kKeyWhole) keys[k] = r.u64();
    if (!qb5) {   // an earlier base's S^2 point and radius (and free part): let go
      for (int i = 0; i < 4; ++i) f32 ? (void)r.f32() : (void)r.f64();
      if (c.flags & kFree) r.str();
      if (c.flags & kOrient) c.orient = std::int64_t(r.var());
    }
    if (c.flags & kRaw) e.phrase = r.str();
    else {
      const std::size_t n = std::size_t(r.var());
      for (std::size_t i = 0; i < n; ++i) e.phrase += (i ? " " : "") + toks.at(std::size_t(r.var()));
    }
    e.head = c.flags & kHead ? r.str() : lastWord(e.phrase);
    e.cap.label = c.flags & kSaid ? r.str() : e.phrase;
    const std::uint64_t back = r.var();
    parent[k] = back ? std::int64_t(k - back) : -1;
    const std::size_t ups = std::size_t(r.var());
    for (std::size_t i = 0; i < ups && r.ok; ++i) {
      const std::size_t d = std::size_t(r.var());
      c.ups.push_back({d, std::uint16_t(r.var())});
    }
    const std::size_t nc = std::size_t(r.var());
    for (std::size_t i = 0; i < nc && r.ok; ++i) c.classes.push_back(ref());
    const std::size_t nf = std::size_t(r.var());
    for (std::size_t i = 0; i < nf && r.ok; ++i) {
      const std::uint16_t p = std::uint16_t(r.var());
      const Ref o = ref();
      const double pol = r.u8() ? r.f64() : 0.0;
      c.facts.push_back({p, o, pol});
    }
  }
  if (!r.ok) return false;
  if (keyless) {   // the keys made again: each concept's from its phrase, then each sense's from its concept's
    for (std::size_t k = 0; k < N; ++k)
      if (!(rec[k].flags & (kKeySense | kKeyWhole))) keys[k] = keyFor((*out)[k].phrase, (*out)[k].head);
    for (std::size_t k = 0; k < N; ++k)
      if (rec[k].flags & kKeySense) {
        if (rec[k].orient < 0 || std::size_t(rec[k].orient) >= N) return false;
        keys[k] = compute::senseKey(keys[std::size_t(rec[k].orient)], rec[k].senseNo, rec[k].bump);
      }
  }
  const auto key = [&](const Ref& x) { return x.pos ? keys.at(std::size_t(x.pos - 1)) : x.key; };
  for (std::size_t k = 0; k < N; ++k) {
    Entry& e = (*out)[k];
    const Rec& c = rec[k];
    e.cap.id = keys[k];
    for (const auto& [d0, p] : c.ups) {
      std::size_t d = d0;
      std::int64_t x = parent[k];
      while (--d > 0 && x >= 0) x = parent[std::size_t(x)];
      if (x < 0) return false;
      e.out.insert({p, keys[std::size_t(x)], 0.0});
    }
    for (const Ref& x : c.classes) e.classes.insert(key(x));
    for (const auto& [p, o, pol] : c.facts) e.out.insert({p, key(o), pol});
  }
  std::unordered_map<std::uint64_t, std::size_t> at;
  for (std::size_t k = 0; k < N; ++k) at[keys[k]] = k;
  for (std::size_t k = 0; k < N; ++k)
    for (const auto& [p, o, pol] : (*out)[k].out)
      if (const auto it = at.find(o); it != at.end()) (*out)[it->second].in.insert(keys[k]);
  return true;
}

// What a branch holds: every capsule, in key order, and its verbs -- read from its base, mapped (GitStore::map: its
// bytes in place), with what an earlier store kept beside it hashed into shards (capsule shards, verb shards, capsule
// files, word files, a predicate table): those taken in, and named in `earlier` to remove when the base is next written.
struct Holding {
  std::vector<Entry> entries;
  std::map<std::uint16_t, VerbCap> verbs;
  std::vector<std::string> earlier;   // an earlier store's parts, to remove
  bool rewrite = false;               // the base is of an earlier format, or earlier parts are beside it
};
inline Holding holdingOf(synstore::GitStore& git, const std::string& branch, std::string* err) {
  Holding h;
  std::map<std::uint64_t, Entry> all;
  bool current = true;
  if (const auto m = git.map(branch, kBasePath, err)) {
    std::vector<Entry> es;
    if (entriesOfBase(m->bytes(), &es, &h.verbs))
      for (Entry& e : es) all[e.cap.id] = std::move(e);
    current = m->bytes().substr(0, 4) == "qb7\n";
  }
  for (std::uint32_t a = 0; a < kAgents; ++a)   // an earlier store's capsule shards (its verb shards read below)
    for (const std::string& path : git.list(branch, shardDirOf(a), err)) {
      if (path.substr(path.rfind('/') + 1) == kVerbShard) continue;
      std::string b;
      if (!git.readBlob(branch, path, &b, err)) continue;
      for (const std::string& blob : blobsOfShard(b)) {
        Entry e;
        if (parseBlob(blob, e)) all[e.cap.id] = std::move(e);
      }
      h.earlier.push_back(path);
    }
  if (git.dir(branch, kCapsDir, err)) {   // an earlier store's capsule files
    git.readAll(branch, kCapsDir, [&](const std::string&, std::string_view b) {
      Entry e;
      if (parseBlob(std::string(b), e) && !all.count(e.cap.id)) all[e.cap.id] = std::move(e);
    }, err);
    h.earlier.push_back(kCapsDir);
  }
  if (git.dir(branch, kWordsDir, err)) h.earlier.push_back(kWordsDir);   // its word files: the base's phrases say them
  for (auto& [p, v] : earlierVerbsOf(git, branch, &h.earlier)) h.verbs.try_emplace(p, std::move(v));
  h.entries.reserve(all.size());
  for (auto& [id, e] : all) h.entries.push_back(std::move(e));
  // the way back, built again over everything held
  std::unordered_map<std::uint64_t, std::size_t> at;
  for (std::size_t k = 0; k < h.entries.size(); ++k) at[h.entries[k].cap.id] = k;
  for (Entry& e : h.entries) e.in.clear();
  for (const Entry& e : h.entries)
    for (const auto& [p, o, pol] : e.out)
      if (const auto it = at.find(o); it != at.end()) h.entries[it->second].in.insert(e.cap.id);
  h.rewrite = !h.earlier.empty() || (!current && !h.entries.empty());
  return h;
}
// Every capsule a branch holds, each once, in key order.
inline bool forEachCapsule(synstore::GitStore& git, const std::string& branch, const std::function<void(Entry&&)>& each,
                           std::string* err) {
  for (Entry& e : holdingOf(git, branch, err).entries) each(std::move(e));
  return true;
}
// A branch's verbs: its base's (an earlier store's verb shards or predicate table where it has them).
inline std::map<std::uint16_t, VerbCap> verbsOf(synstore::GitStore& git, const std::string& branch) {
  std::string err;
  return holdingOf(git, branch, &err).verbs;
}

struct WordLine {
  std::uint64_t id;
  std::string phrase, head;
};

// ---- the branch, as an ingest, a verdict and a session hold it

// The store's capsules as an ingest, a verdict and a session work on them: every one the branch holds (holdingOf: its
// base mapped, what an earlier store kept beside it taken in), the word index built from their phrases, the verbs.
// A write is the base, written whole (baseOf: the kind tree's order, grouped by meaning, no hash): nothing is filed
// beside it, and an earlier store's parts are removed in the same commit.
class Kept {
 public:
  Kept(synstore::GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)) { open(); }
  void open() {
    entries_.clear(), words_.clear(), preds_.clear(), byKey_.clear(), earlier_.clear();
    changed_ = false;
    if (!git_) return;
    std::string err;
    Holding h = holdingOf(*git_, branch_, &err);
    for (Entry& e : h.entries) {
      const std::uint64_t id = e.cap.id;
      for (const std::string& w : wordsOf(e.phrase)) words_[w].push_back({id, e.phrase, e.head});
      entries_.emplace(id, std::move(e));
    }
    for (auto& [w, lines] : words_)   // each word's concepts by key
      std::sort(lines.begin(), lines.end(), [](const WordLine& a, const WordLine& b) { return a.id < b.id; });
    for (const auto& [p, v] : h.verbs) preds_[p] = {v.verb, v.role}, byKey_[v.verb + "@" + v.role] = p;
    earlier_ = std::move(h.earlier);
    changed_ = h.rewrite;   // an earlier format or earlier parts: written as one base with the next write
  }
  // How many capsules the store holds.
  std::size_t stored() const { return entries_.size(); }
  std::size_t loaded() const { return entries_.size() + words_.size(); }

  Entry* find(std::uint64_t id) {
    const auto it = entries_.find(id);
    return it == entries_.end() ? nullptr : &it->second;
  }
  // Every capsule the store holds, in key order.
  template <class F>
  void forEachHeld(F&& each) {
    for (const auto& [id, e] : entries_) each(e);
  }
  const std::vector<WordLine>* word(const std::string& w) {
    const auto it = words_.find(w);
    return it == words_.end() ? nullptr : &it->second;
  }
  // A predicate's number: verb and role folded (the next free number where two folds meet); 0 where it is not kept and
  // `make` is false.
  std::uint16_t pred(const std::string& verb, const std::string& role, bool make) {
    const std::string key = verb + "@" + role;
    if (const auto it = byKey_.find(key); it != byKey_.end()) return it->second;
    if (!make) return 0;
    std::uint16_t p = std::uint16_t(1 + fold(key) % 65535);
    while (preds_.count(p)) p = std::uint16_t(p % 65535 + 1);
    preds_[p] = {verb, role}, byKey_[key] = p, changed_ = true;
    return p;
  }
  const std::map<std::uint16_t, std::pair<std::string, std::string>>& preds() const { return preds_; }
  std::string verbSaid(std::uint16_t p, double polarity) const {
    const auto it = preds_.find(p);
    if (it == preds_.end()) return "?";
    return std::string(polarity != 0 ? "not " : "") + it->second.first + (it->second.second.empty() ? "" : " " + it->second.second);
  }

  // A concept as a text names it: read, or new (its words indexed); how it is said: the phrase itself where a text
  // spells it so, else a spelling in lower case, else the first spelling in sort order.
  Entry& make(const std::string& phrase, const std::string& head, const std::string& said) {
    std::uint64_t id = keyFor(phrase, head);
    for (Entry* e; (e = find(id)) && e->phrase != phrase;) id = field::pack(field::domain(id), 0, field::entity(id) + 1);
    if (Entry* e = find(id)) {
      const std::string& candidate = said.empty() ? phrase : said;
      const auto plain = [](const std::string& w) { return lowered(w) == w; };
      const bool better = candidate == phrase ||
                          (plain(candidate) != plain(e->cap.label) ? plain(candidate) : candidate < e->cap.label);
      if (e->cap.label != phrase && better) e->cap.label = candidate, changed_ = true;
      return *e;
    }
    Entry& e = entries_[id];
    e.cap = {id, said.empty() ? phrase : said};
    e.phrase = phrase, e.head = head.empty() ? lastWord(phrase) : head;
    changed_ = true;
    for (const std::string& w : wordsOf(phrase)) {
      auto& lines = words_[w];
      lines.insert(std::upper_bound(lines.begin(), lines.end(), id, [](std::uint64_t k, const WordLine& l) { return k < l.id; }),
                   {id, phrase, e.head});
    }
    return e;
  }
  // One fact, once: kept with its subject and, the way back, with its object. "s be o": o a class of s.
  bool add(std::uint64_t s, std::uint16_t p, std::uint64_t o, double polarity) {
    Entry *S = find(s), *O = find(o);
    if (!S || !O || s == o) return false;
    if (!S->out.insert({p, o, polarity}).second) return false;
    O->in.insert(s);
    changed_ = true;
    const auto it = preds_.find(p);
    if (polarity == 0 && it != preds_.end() && it->second.first == "be" && it->second.second.empty()) S->classes.insert(o);
    return true;
  }
  bool remove(std::uint64_t s, std::uint16_t p, std::uint64_t o, double polarity) {
    Entry *S = find(s), *O = find(o);
    if (!S || !O || !S->out.erase({p, o, polarity})) return false;
    bool other = false;   // the way back stays while another fact of the subject into it holds
    for (const auto& [q, x, pol] : S->out) other = other || x == o;
    if (!other) O->in.erase(s);
    changed_ = true;
    return true;
  }
  // What a write puts: the base, whole, where anything changed (nothing otherwise).
  std::vector<synstore::GitStore::Put> puts() {
    std::vector<synstore::GitStore::Put> out;
    if (!changed_) return out;
    std::vector<Entry> es;
    es.reserve(entries_.size());
    for (const auto& [id, e] : entries_) es.push_back(e);
    out.push_back({kBasePath, baseOf(es, verbs())});
    changed_ = false;
    return out;
  }
  // The earlier store's parts the last puts() took in: to remove in the same commit.
  std::vector<std::string> dels() {
    std::vector<std::string> d;
    d.swap(earlier_);
    return d;
  }
  std::map<std::uint16_t, VerbCap> verbs() const {
    std::map<std::uint16_t, VerbCap> vs;
    for (const auto& [p, vr] : preds_) vs[p] = {vr.first, vr.second};
    return vs;
  }
  void forget() {
    if (!changed_) open();   // the base mapped again: only what was read since is let go
  }
  // A session's Kept once its geometry holds the facts: each capsule's facts let go (the geometry is their one copy),
  // its key, phrase, head and label kept for naming and saying.
  void release() {
    for (auto& [id, e] : entries_) std::set<std::tuple<std::uint16_t, std::uint64_t, double>>().swap(e.out), std::set<std::uint64_t>().swap(e.in), std::set<std::uint64_t>().swap(e.classes);
  }

 private:
  synstore::GitStore* git_;
  std::string branch_;
  std::map<std::uint64_t, Entry> entries_;
  std::map<std::string, std::vector<WordLine>> words_;
  std::map<std::uint16_t, std::pair<std::string, std::string>> preds_;
  std::map<std::string, std::uint16_t> byKey_;
  std::vector<std::string> earlier_;
  bool changed_ = false;
};

inline std::string codecOf(synstore::GitStore& git, const std::string& branch) {
  std::string c, err;
  return git.branchExists(branch) && git.readBlob(branch, kCodecPath, &c, &err) ? c : std::string();
}
inline bool present(synstore::GitStore& git, const std::string& branch) { return codecOf(git, branch) == kCodec; }

// ---- ingest: texts read into facts by the English program, each fact kept once -- by agents (qecga/agents.hpp): the
// grammar agents, one a worker, read each text (OP_SENTENCES, OP_READ, OP_REFER: english.hpp), side by side; the store
// agent keeps each text's facts in the texts' order (OP_KEEP), and writes the store when a write is due (OP_WRITE)

class Ingest : public synstore::Ingestor {
 public:
  Ingest(synstore::GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)), kept_(git, branch_) {
    const std::string codec = codecOf(*git_, branch_);
    if (!codec.empty() && codec != kCodec)
      throw std::runtime_error("ingest: '" + branch_ + "' holds a store of format " + codec + "; upgrade it first (synaptic upgrade)");
    base_ = git_->tip(branch_);
    program_.code = {{OP_SENTENCES, 0, 0}, {OP_READ, 0, 0}, {OP_REFER, 0, 0}, {OP_KEEP, 0, 0}, {OP_WRITE, 0, 0}};
    agents_.serve(Kind::Grammar, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
      for (Note& m : in) {
        const std::size_t i = std::size_t(m.of);
        en::grammar::step(prog, m, reads_[i], batch_[i]);
        if (prog.code[m.pc].op == OP_KEEP) m.receiver = agentId(Kind::Store, 0);   // its facts read: to the store agent
        out.push_back(std::move(m));
      }
    });
    agents_.serve(Kind::Store, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
      if (in.empty()) return;
      if (prog.code[in.front().pc].op == OP_WRITE) return write();
      std::vector<std::size_t> texts;   // every text read arrives in one epoch: kept in the texts' order
      for (const Note& m : in)
        if (m.of != kNoText) texts.push_back(std::size_t(m.of));
      std::sort(texts.begin(), texts.end());
      for (const std::size_t i : texts) keep(reads_[i].facts);
      unwritten_ += bytes_, read_ += bytes_, batch_.clear(), bytes_ = 0;
      progress(false);
      // The first batch is committed at once, so a new store is served within minutes, and the batch after the source's
      // first mark, so how far it is in is kept early; then every kWriteEvery bytes.
      if (!final_ && committed_ && (markKept_ || marks_.empty()) && unwritten_ < kWriteEvery) return;
      Note w;
      w.receiver = agentId(Kind::Store, 0), w.pc = 4;
      out.push_back(std::move(w));
    });
  }
  void mark(const std::string& key, const std::string& value) { marks_[key] = value, at_ = value; }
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
  static constexpr std::uint64_t kNoText = ~std::uint64_t(0);
  synstore::GitStore* git_;
  std::string branch_, base_;
  Kept kept_;
  std::vector<std::string> batch_;
  std::size_t bytes_ = 0, unwritten_ = 0, read_ = 0;
  std::map<std::string, std::string> marks_;
  std::string at_;   // the source's last mark seen (a byte offset), for the progress line
  bool committed_ = false, markKept_ = false;
  std::chrono::steady_clock::time_point began_ = std::chrono::steady_clock::now(), said_ = began_;
  bool final_ = false;
  std::vector<en::TextRead> reads_;   // each text's reading, while its batch is read
  Program program_;
#if defined(__wasi__)
  Agents agents_{1};
#else
  Agents agents_{std::max(1u, std::thread::hardware_concurrency())};
#endif

  // A progress line at most once a minute, so a long ingest shows it is moving between its commits (64 MiB apart).
  void progress(bool always) {
    const auto now = std::chrono::steady_clock::now();
    if (!always && now - said_ < std::chrono::minutes(1)) return;
    said_ = now;
    const double s = std::chrono::duration<double>(now - began_).count();
    std::fprintf(stderr, "progress: %zu bytes of text read (%.3f MB/s)%s%s; the store holds %zu capsules\n", read_,
                 s > 0 ? double(read_) / s / 1e6 : 0.0, at_.empty() ? "" : ", the source at byte ", at_.c_str(),
                 kept_.stored());
  }

  static std::string saidAs(const synaptic::Concept& c, const std::string& head) {
    std::string out;
    for (auto it = c.mods.rbegin(); it != c.mods.rend(); ++it) out += *it + " ";
    return out + (head.empty() ? c.name : head);
  }
  // The store agent's OP_KEEP for one text: its facts, each kept once; a concept its modifiers turn is a kind of its
  // head ("sexual reproduction" is a reproduction): kept as an operator of its own, "kind" -- not a "be" a text says,
  // but the operator a question's kind ("what type of reproduction") is checked by.
  void keep(const std::vector<en::Fact>& doc) {
    for (const auto& f : doc) {
      const auto& st = f.fact;
      if (st.op.terms.size() != 1 || st.op.terms[0].inner || st.op.terms[0].verb.empty()) continue;
      if (st.subject.name.empty() || st.object.name.empty() || st.subject.query || st.object.query) continue;
      const auto& t = st.op.terms[0];
      const std::uint64_t s = kept_.make(en::phrase(st.subject), st.subject.name, saidAs(st.subject, f.subject)).cap.id;
      const std::uint64_t o = kept_.make(en::phrase(st.object), st.object.name, saidAs(st.object, f.object)).cap.id;
      kept_.add(s, kept_.pred(t.verb, t.role, true), o, t.denied ? kPi : 0.0);
      for (const auto* c : {&st.subject, &st.object})
        if (!c->mods.empty() && !c->name.empty()) {
          const std::uint64_t whole = c == &st.subject ? s : o;
          const std::uint64_t kind = kept_.make(c->name, c->name, c->name).cap.id;
          kept_.add(whole, kept_.pred("kind", "", true), kind, 0.0);
        }
    }
  }
  // A batch read and kept: each text to a grammar agent (one a worker), its facts then to the store agent; with no
  // text, straight to the store agent (a final write).
  void flush(bool final) {
    final_ = final;
    reads_.assign(batch_.size(), {});
    std::vector<Note> each;
    const std::uint32_t readers = std::max<std::uint32_t>(1, std::uint32_t(std::min<std::size_t>(batch_.size(), agentsOfGrammar())));
    for (std::size_t i = 0; i < batch_.size(); ++i) {
      Note m;
      m.receiver = agentId(Kind::Grammar, std::uint32_t(i % readers)), m.of = i;
      each.push_back(std::move(m));
    }
    if (each.empty()) {
      Note m;
      m.receiver = agentId(Kind::Store, 0), m.pc = 3, m.of = kNoText;
      each.push_back(std::move(m));
    }
    agents_.deliver(program_, std::move(each));
    reads_.clear();
  }
  static std::uint32_t agentsOfGrammar() {
#if defined(__wasi__)
    return 1;
#else
    return std::max(1u, std::thread::hardware_concurrency());
#endif
  }
  // The store agent's OP_WRITE: the base written whole with what its facts changed, committed with the source's marks.
  void write() {
    unwritten_ = 0;
    std::vector<synstore::GitStore::Put> puts = kept_.puts();
    const std::size_t files = puts.size();
    if (!present(*git_, branch_)) puts.push_back({kCodecPath, kCodec});
    for (const auto& [key, value] : marks_) puts.push_back({"p/" + key, value});
    if (puts.empty()) return;
    std::string err;
    if (!git_->commit(branch_, puts, kept_.dels(), "ingest: meaning", nullptr, &err)) throw std::runtime_error("ingest: commit failed: " + err);
    kept_.open();
    std::fprintf(stderr, "written: %zu files; the store holds %zu capsules (this ingest read %zu bytes of text so far)\n", files, kept_.stored(), read_);
    markKept_ = markKept_ || !marks_.empty();
    marks_.clear(), committed_ = true;
  }
};

inline bool keepVerdictNow(synstore::GitStore& git, const std::string& branch, std::uint64_t s, std::uint16_t p, std::uint64_t o, bool accepted);
// The store agent's one op (qecga/agents.hpp): what it writes to the store, run as its program.
inline void byStoreAgent(Op op, const std::function<void()>& work) {
  Agents agents(1);
  Program prog;
  prog.code = {{op, 0, 0}};
  agents.serve(Kind::Store, [&](const Program& pr, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& ) {
    for (const Note& m : in) {
      if (m.pc >= pr.code.size() || pr.code[m.pc].op != op) throw std::runtime_error("store agent: no such op");
      work();
    }
  });
  Note m;
  m.receiver = agentId(Kind::Store, 0);
  agents.deliver(prog, {m});
}

// ---- a verdict on an answer, kept as meaning by the store agent (OP_VERDICT): accepted, its fact kept; rejected,
// that fact taken out, its denial kept

inline bool keepVerdict(synstore::GitStore& git, const std::string& branch, std::uint64_t s, std::uint16_t p, std::uint64_t o, bool accepted) {
  bool kept = false;
  byStoreAgent(OP_VERDICT, [&] { kept = keepVerdictNow(git, branch, s, p, o, accepted); });
  return kept;
}
inline bool keepVerdictNow(synstore::GitStore& git, const std::string& branch, std::uint64_t s, std::uint16_t p, std::uint64_t o, bool accepted) {
  if (!present(git, branch)) return false;
  Kept k(&git, branch);
  if (!k.find(s) || !k.find(o)) return false;
  bool changed;
  if (accepted) changed = k.add(s, p, o, 0) | k.remove(s, p, o, kPi);
  else changed = k.remove(s, p, o, 0) | k.add(s, p, o, kPi);
  if (!changed) return false;
  std::string err;
  auto puts = k.puts();
  if (!git.commit(branch, puts, k.dels(), accepted ? "witness: kept" : "witness: denied", nullptr, &err))
    throw std::runtime_error("witness: commit failed: " + err);
  return true;
}

// ---- a session


class Session : public synstore::Session {
 public:
  // The session's agents, one system (qecga/agents.hpp): each kind's handler, and the store read by the store agent.
  Session(synstore::GitStore* git, const std::string& branch) : kept_(git && present(*git, branch) ? git : nullptr, branch) {
    answering_.serve(Kind::Orchestrator, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
      orchestrate(prog, in, out);
    });
    answering_.serve(Kind::Question, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
      questionAgent(prog, in, out);
    });
    answering_.serve(Kind::Store, [this, git, branch](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
      storeAgent(prog, in, out, git, branch);
    });
    answering_.serve(Kind::Concept, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
      conceptAgent(prog, in, out);
    });
    answering_.serve(Kind::Answer, [this](const Program& prog, std::uint32_t, std::uint32_t id, std::vector<Note>& in, std::vector<Note>& out) {
      answerAgent(prog, id, in, out);
    });
    answering_.serve(Kind::Grammar, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
      grammarAgent(prog, in, out);
    });
    trace_.on = std::getenv("QECGA_TRACE") != nullptr;
    if (git && present(*git, branch)) {
      Program load;
      load.code = {{OP_LOAD, 0, 0}};
      Note m;
      m.receiver = agentId(Kind::Store, 0);
      answering_.deliver(load, {m});
    }
  }
  // The store agent's OP_LOAD in a session: every capsule the store holds and every fact, in the dimension the settle
  // said (q/n; S^15 where nothing is settled yet): each point where the settle placed it; every other one (ingested or
  // uploaded since, or never moved) placed by its facts by the settle's gradient seek, the settled points held, its key's
  // frame point where it starts. (The senses' adaptation the settle keeps, q/a, is not read: answering reads no sense.)
  // The concept agents' own: each concept's facts as a row (compute walk_n: each fact twice, from its subject and from
  // its object, named by itself), each fact's tag (its verb and polarity), each concept's agent (its kind-tree family).
  void loadGeometry(synstore::GitStore& git, const std::string& branch) {
    std::string err;
    const auto points = git.map(branch, nsphere::kPointsPath, &err);   // the settled points, read in place
    const bool settled = points && nsphere::Geometry::dimsOf(points->bytes());
    geo_ = std::make_unique<nsphere::Geometry>(settled ? nsphere::Geometry::dimsOf(points->bytes()) : nsphere::kDims);
    kept_.forEachHeld([&](const Entry& e) {
      geo_->add(e.cap.id);
      for (const auto& [p, o, pol] : e.out) geo_->fact(e.cap.id, p, o, pol != 0);
    });
    geo_->index();
    if (settled) geo_->read(points->bytes());
    {   // what the settle did not place (read since, or never moved) placed by its facts, the settled points held; owned
        // by the kind tree's families
      std::vector<const Entry*> es;
      kept_.forEachHeld([&](const Entry& e) { es.push_back(&e); });
      const auto fam = familiesOf(es, kept_.verbs());
      for (std::size_t i = 0; i < es.size(); ++i) geo_->family[es[i]->cap.id] = fam[i];
      geo_->placeUnsettled();
    }
    kept_.release();   // the geometry holds the facts now: one copy
    const nsphere::Geometry& g = *geo_;
    std::vector<walk::Fact> fs;
    fs.reserve(g.facts.size());
    concepts_.tag.resize(g.facts.size());
    for (std::size_t k = 0; k < g.facts.size(); ++k) fs.push_back({g.facts[k].s, g.facts[k].o, std::uint32_t(k)}), concepts_.tag[k] = g.facts[k].verb;
    concepts_.rows = walk::rowsOf(g.X.size(), fs);
    concepts_.owner.assign(g.X.size(), 0);
    std::map<std::uint32_t, std::uint32_t> agentOf;   // each family its agent, in the order its concepts come
    for (std::size_t i = 0; i < g.X.size(); ++i) {
      const auto it = g.family.find(g.ids[i]);
      const std::uint32_t fam = it == g.family.end() ? 0u : it->second;
      concepts_.owner[i] = agentOf.try_emplace(fam, std::uint32_t(agentOf.size())).first->second;
    }
    tags_ = 0;
    for (const std::uint32_t t : concepts_.tag) tags_ = std::max<std::size_t>(tags_, t + 1);
    for (const auto& [p, vr] : kept_.preds()) tags_ = std::max<std::size_t>(tags_, 2 * std::size_t(p) + 2);
  }
  struct Said {
    std::uint64_t s = 0, o = 0;
    std::uint16_t p = 0;
  };
  const std::vector<Said>& lastSaid() const { return last_; }
  const ReasoningTrace& trace() const { return trace_; }
  const nsphere::Geometry& geometry() const { return *geo_; }   // read only (tests)

  // ---- a question, by the session's agents (qecga/agents.hpp): one system, each agent of one purpose, the agents
  // talking only by notes -- a note names the question in hand and, to a concept agent, what it is asked. Every fact is
  // read as its own operator, through compute's fused kernels -- no verb's versor and no cap (the owner, 2026-12-03) --
  // and the answer is said as a sentence. The program is the orchestrator's; each op is done by the agent whose purpose
  // it is, and handed back to the orchestrator, which passes the question on to the next op, or to its end:
  //   OP_ASK    the question agent: the question's reads (english.hpp asksOf), how two concepts are related where it
  //             asks that, and whether it asks a test (a copula or an auxiliary first, no wh-word)
  //   OP_NAMES  the store agent: the concepts the question names, by the store's word index -- each read's known side
  //             (a clause fed on: its reads, innermost first), what a test tests, the question's phrases. A question
  //             naming a word the store holds nothing of (not a verb the store relates by, nor a word of a clause whose
  //             answer is fed on) ends: no answer can be checked against that part of it
  //   OP_CLOSE  the answer agent (one a question in hand): it asks the concept agents (one a kind-tree family) what a
  //             concept's facts reach (OP_REACH: compute walk_n reach, the fact's rotor and incidence fused, one pass
  //             over the concept's row), in rounds -- a clause fed on first, a level at a time, then the reads -- and
  //             decides from their replies. A gap: the facts of the read's verb and polarity, in its role, else in any,
  //             close it at their peers. A test: the facts of its verb joining its two concepts, yes or no by their
  //             polarity; where none is stated, through a kind fact ("x is a y") of either -- both ends named by the
  //             question. A relation: the facts joining its two concepts
  //   OP_MEET   the answer agent: several closing the gap, the concept agents' walk (compute walk_n run, kIncidence)
  //             from every phrase of the question keeps the one each reaches by one stated fact (none or several kept:
  //             nothing is said); a relation no fact states, the walk's ways between its two. A gap is closed only by
  //             what is stated: a composed way ends where its facts lead, which nothing the question names decides
  //   OP_SAY    the grammar agent (english.hpp): the answer as the capsules hold it -- the facts that answer, the
  //             concepts by their names -- said as a sentence in the question's own form, the facts beside it
  synstore::Answer answer(std::string_view query, std::size_t k) override {
    rest();
    Question& q = open(Question::Answering);
    q.q = std::string(query), q.k = k;
    run(answerProgram());
    synstore::Answer out = std::move(q.out);
    close();
    return out;
  }
  std::vector<synstore::Activation> ask(std::string_view query) override { return answer(query, 8).support; }

  // ---- judging an answer by meaning (the owner, 2026-11-23: compare meaning when testing the golden sets): what an
  // answer to `question` says, against what `gold` says, each read into the store's concepts -- by the store agent
  // (OP_NAMES) -- and compared by the answer agent (OP_JUDGE). Two concepts mean the same where they are one capsule,
  // or the store's stated "be" or "kind" facts join the one to the other (each fact its own rotor, asked of the concept
  // agents: never a word or a spelling). The gold's meaning: the concepts it names beyond the question's; the
  // answer's (a sentence): the concepts it names beyond the question's words, a word of the question in another form
  // its own. right: every concept the answer says means one of the gold's, and every one of the gold's is meant;
  // wrong: otherwise; silent: it says nothing; uncheckable: the gold names no concept the store holds. A yes / no
  // gold: the verdict the answer's first word says, or none.
  struct Judgement {
    std::string meaning, said;
    std::vector<std::string> gold, answered;
  };
  Judgement judge(const std::string& question, const std::string& gold, const std::string& answer) {
    Question& q = open(Question::Judging);
    q.q = question, q.gold = gold, q.answered = answer;
    run(judgeProgram());
    Judgement j = std::move(q.judged);
    close();
    return j;
  }
  // A golden question probed (a diagnostic, `synaptic-engine probe`), by the same agents and program as an answer: the
  // question read or not, its concepts and the gold's held or not; a stated fact of the read's verb closing the gap
  // with the gold (the gold alone, or among others: kept by the meeting or not), or closing it with others only; else
  // how many stated facts lie between the question's known concepts and the gold (the concept agents' walk from
  // both), or that no way joins them.
  std::string probe(const std::string& question, const std::string& gold) {
    Question& q = open(Question::Probing);
    q.q = question, q.gold = gold;
    run(probeProgram());
    std::string out = std::move(q.probed);
    close();
    return out;
  }
  std::vector<std::string> name(synstore::NodeId id, std::size_t k) override {
    if (k == 0) return {};
    if (Entry* e = kept_.find(id)) return {e->cap.label};
    return {};
  }

 private:
  // ---- the question in hand: the orchestrator's, each of its parts written by the one agent whose op makes it
  struct Closing {   // a concept closing a read's gap, the fact that closes it, and the read
    std::uint32_t c = 0, fact = 0;
    std::size_t ask = 0;
  };
  enum class Want : std::uint8_t { Clause, Read, Kinds, TestedKinds, Inherited, Related, IsA };
  struct Request {   // what a concept agent is asked (OP_REACH): what one concept's facts reach; and its reply
    std::uint32_t at = 0;             // the concept asked of
    walk::Ways ways = walk::kComposed;
    std::size_t filter = 0;           // the facts it takes: the question's filter of their tags
    Want want = Want::Read;           // what the answer agent asks it for
    std::size_t ask = 0;              // the read it serves
    std::uint32_t from = 0, via = ~0u;   // Inherited: the known concept, and the kind fact it is reached through
    std::vector<walk::Reached> reached;   // the reply: written by the concept agent alone
  };
  struct Known {   // a read's known side: the clauses fed on, innermost first, and the concepts it stands for
    std::vector<const synaptic::Statement*> clauses;
    std::size_t at = 0;               // the clauses whose gap is closed
    std::vector<std::uint32_t> K;
    bool read = false;                // a read the answer agent can close
  };
  enum Stage : std::uint8_t { kStart, kClauses, kGap, kTest, kInherit, kRelated, kKinds, kKindsOfKinds };
  struct Question {
    enum Purpose { Answering, Judging, Probing } purpose = Answering;
    std::string q, gold, answered;    // the question; a judgement's gold and answer, a probe's gold
    std::size_t k = 0;
    // the question agent's (OP_ASK)
    std::vector<en::Ask> asks;
    std::optional<synaptic::Statement> rel;
    bool test = false;
    // the store agent's (OP_NAMES)
    std::vector<Known> known;         // each read's (resolved by the answer agent, a clause at a time)
    std::vector<std::set<std::uint32_t>> tested;
    std::set<std::uint32_t> given;    // every concept the question names: never its answer
    std::vector<std::vector<std::uint32_t>> phrases;   // each phrase the question names: its concepts a fact relates
    std::vector<std::uint32_t> relA, relB;
    std::set<std::uint32_t> goals;    // a probe's: the gold's concepts
    std::vector<std::vector<std::vector<std::uint64_t>>> readings;   // a judgement's: the gold's readings, each its concepts
    std::vector<std::vector<std::uint64_t>> says;                     // ... what the answer says, each concept its senses
    // the answer agent's
    std::vector<std::vector<char>> filters;
    std::map<std::string, std::size_t> filterOf;
    std::vector<Request> requests;
    std::size_t sent = 0, round = 0;  // requests asked of the concept agents; the first of the last round
    std::size_t tests = 0;            // a test's: the first request of its first round
    Stage stage = kStart;
    std::vector<Closing> closing;     // what closes the gap
    int polar = 0;                    // a test: +1 the joining facts say it as asked, -1 turned
    std::size_t polarAsk = 0;
    bool joined = false;
    std::vector<std::uint32_t> joining, way, met;
    std::string how;
    en::Saying say, source, chain;    // what the grammar agent is given to say
    std::vector<std::uint32_t> factsSaid;
    std::vector<std::string> lines;   // the trace of its answer
    synstore::Answer out;
    Judgement judged;
    std::string probed;
  };
  enum class Step : std::uint8_t { Asks, Done, Ends };   // an op's turn: concept agents asked, the op done, the question ended
  static constexpr std::uint32_t kNoRequest = ~0u;
  static std::uint64_t noteOf(std::uint32_t slot, std::uint32_t request = kNoRequest) { return (std::uint64_t(request) << 32) | slot; }
  static std::uint32_t slotOf(std::uint64_t of) { return std::uint32_t(of & 0xFFFFFFFFu); }
  static std::uint32_t requestOf(std::uint64_t of) { return std::uint32_t(of >> 32); }

  static const Program& answerProgram() {
    static const Program p = [] {
      Program x;
      x.code = {{OP_ASK, 0, 0}, {OP_NAMES, 0, 0}, {OP_CLOSE, 0, 0}, {OP_MEET, 0, 0}, {OP_SAY, 0, 0}};
      return x;
    }();
    return p;
  }
  static const Program& judgeProgram() {
    static const Program p = [] {
      Program x;
      x.code = {{OP_NAMES, 0, 0}, {OP_JUDGE, 0, 0}};
      return x;
    }();
    return p;
  }
  static const Program& probeProgram() {
    static const Program p = [] {
      Program x;
      x.code = {{OP_ASK, 0, 0}, {OP_NAMES, 0, 0}, {OP_CLOSE, 0, 0}, {OP_MEET, 0, 0}};
      return x;
    }();
    return p;
  }
  // A question handed to the orchestrator (one in hand at a time; one asked while another is answered has its own).
  Question& open(Question::Purpose p) {
    slots_.push_back(std::make_unique<Question>());
    slots_.back()->purpose = p;
    return *slots_.back();
  }
  void close() { slots_.pop_back(); }
  void run(const Program& prog) {
    Note m;
    m.receiver = agentId(Kind::Orchestrator, 0), m.of = noteOf(std::uint32_t(slots_.size() - 1));
    answering_.deliver(prog, {m});
  }
  Question& slot(const Note& m) { return *slots_.at(slotOf(m.of)); }

  // ---- the orchestrator: each note is a question at an op of its program -- passed to the agent that does that op; at
  // the program's end, or ended by an agent, the question is answered (its answer kept where it said one)
  void orchestrate(const Program& prog, std::vector<Note>& in, std::vector<Note>& out) {
    for (Note& m : in) {
      Question& q = slot(m);
      if (m.pc >= prog.code.size()) {   // the program's end, or ended by an agent
        finish(q);
        continue;
      }
      const Op op = prog.code[m.pc].op;
      std::uint32_t to = 0;
      switch (op) {
        case OP_ASK: to = agentId(Kind::Question, 0); break;
        case OP_NAMES: to = agentId(Kind::Store, 0); break;
        case OP_CLOSE:
        case OP_MEET:
        case OP_JUDGE: to = agentId(Kind::Answer, slotOf(m.of)); break;
        case OP_SAY: to = agentId(Kind::Grammar, 0); break;
        default: throw std::runtime_error(std::string("orchestrator: no agent does ") + opName(op));
      }
      if (trace_.on) q.lines.push_back(std::string("orchestrator: ") + opName(op) + " to the " + kindName(kindOf(to)) + " agent");
      m.receiver = to;
      out.push_back(m);
    }
  }
  // an op done: the question back to the orchestrator, at the next op (or, ended, at the end)
  static void doneWith(Note m, bool ended, const Program& prog, std::vector<Note>& out) {
    m.receiver = agentId(Kind::Orchestrator, 0);
    m.pc = ended ? std::uint32_t(prog.code.size()) : m.pc + 1;
    m.of = noteOf(slotOf(m.of));
    out.push_back(m);
  }
  void finish(Question& q) {
    if (q.purpose != Question::Answering) return;
    last_.clear();
    if (q.out.phrase.empty()) {   // nothing said: no answer, only the words the store holds nothing of
      synstore::Answer none;
      none.missing = std::move(q.out.missing);
      q.out = std::move(none);
      return;
    }
    for (std::uint32_t fk : q.factsSaid) {
      const nsphere::Fact& f = geo_->facts[fk];
      last_.push_back({geo_->ids[f.s], geo_->ids[f.o], std::uint16_t(f.verb / 2)});
    }
    for (std::string& l : q.lines) trace_.add(std::move(l));
  }

  // ---- the question agent's OP_ASK
  void questionAgent(const Program& prog, std::vector<Note>& in, std::vector<Note>& out) {
    for (Note& m : in) {
      Question& q = slot(m);
      q.asks = en::asksOf(q.q), q.rel = en::relationOf(q.q), q.test = en::testAsked(q.q);
      doneWith(m, false, prog, out);
    }
  }

  // ---- the store agent: OP_LOAD (above), OP_NAMES
  void storeAgent(const Program& prog, std::vector<Note>& in, std::vector<Note>& out, synstore::GitStore* git, const std::string& branch) {
    for (Note& m : in) {
      if (m.pc >= prog.code.size()) continue;
      const Op op = prog.code[m.pc].op;
      if (op == OP_LOAD) {
        loadGeometry(*git, branch);
        continue;
      }
      if (op != OP_NAMES) throw std::runtime_error("store agent: no such op in a session");
      Question& q = slot(m);
      doneWith(m, q.purpose == Question::Judging ? namesJudged(q) : names(q), prog, out);
    }
  }
  static bool readable(const en::Ask& x) { return !x.read.op.terms.empty() && !x.read.op.terms[0].inner; }
  std::vector<std::uint32_t> indices(const std::vector<std::uint64_t>& ids) const {
    std::vector<std::uint32_t> out;
    for (std::uint64_t id : ids)
      if (ix(id) >= 0) out.push_back(std::uint32_t(ix(id)));
    return out;
  }
  // OP_NAMES on a question: true where it ends here
  bool names(Question& q) {
    if (!geo_) return true;   // no store: nothing to answer from
    for (const auto& words : en::sentencesOf(q.q))
      for (const auto& w : words) {
        const std::string l = lowered(w);
        if (l == "_c" || en::Grammar::functionWords().count(l)) continue;
        if (!kept_.word(l) && !kept_.word(en::singular(l))) q.out.missing.push_back(w);   // a plural names its singular
      }
    if (q.purpose == Question::Answering) {   // a probe asks where the path stands, words held or not
      bool fedOn = false;
      for (const en::Ask& x : q.asks) fedOn = fedOn || x.read.subject.query || x.read.object.query;
      std::set<std::string> verbs;
      for (const auto& [pp, vr] : kept_.preds()) verbs.insert(vr.first);
      for (const std::string& w : fedOn ? std::vector<std::string>{} : q.out.missing) {
        const std::string l = lowered(w);
        if (!(verbs.count(l) || verbs.count(en::Grammar::here().base(l)) || verbs.count(en::singular(l)))) return true;
      }
    }
    // each read's known side -- its subject, or asked of its object, its object; a clause fed on ("the animal that
    // chased the mouse"): its own known side in turn, innermost first -- and what a test tests
    q.known.resize(q.asks.size()), q.tested.resize(q.asks.size());
    for (std::size_t i = 0; i < q.asks.size(); ++i) {
      const en::Ask& x = q.asks[i];
      if (!readable(x)) continue;
      Known& kn = q.known[i];
      kn.read = true;
      const synaptic::Concept* c = x.back && !x.polar ? &x.read.object : &x.read.subject;
      while (c && c->query) {
        const synaptic::Statement& inner = *c->query;
        if (inner.op.terms.empty() || inner.op.terms[0].inner) { c = nullptr; break; }
        kn.clauses.push_back(&inner);
        c = inner.askSubject ? &inner.object : &inner.subject;
      }
      std::reverse(kn.clauses.begin(), kn.clauses.end());
      if (c) kn.K = indices(named(en::phrase(*c), c->name));
      else kn.clauses.clear(), kn.read = false;
      if (x.polar) {
        const auto T = indices(named(en::phrase(x.read.object), x.read.object.name));
        q.tested[i] = std::set<std::uint32_t>(T.begin(), T.end());
      }
    }
    // the question's phrases, each the concepts it names (the given: never the answer); a meeting's directions: those a
    // fact relates
    std::map<std::string, std::vector<std::uint32_t>> byPhrase;
    std::set<std::string> asked;
    for (const auto& [id, phrase] : namedPhrases(q.q)) {
      asked.insert(phrase);
      if (ix(id) < 0) continue;
      const std::uint32_t c = std::uint32_t(ix(id));
      q.given.insert(c);
      if (concepts_.rows.start[c + 1] > concepts_.rows.start[c]) byPhrase[phrase].push_back(c);
    }
    for (auto& [phrase, cs] : byPhrase) q.phrases.push_back(std::move(cs));
    if (q.rel) q.relA = indices(named(en::phrase(q.rel->subject), q.rel->subject.name)), q.relB = indices(named(en::phrase(q.rel->object), q.rel->object.name));
    if (q.purpose == Question::Probing)
      for (const auto& [id, phrase] : namedPhrases(q.gold))
        if (!asked.count(phrase) && ix(id) >= 0) q.goals.insert(std::uint32_t(ix(id)));
    return false;
  }
  // OP_NAMES on a judgement: the gold's readings and what the answer says, each in the store's concepts; true where the
  // judgement is made here (a yes / no gold, an answer that says nothing, a gold the store holds nothing of)
  bool namesJudged(Question& q) {
    Judgement& j = q.judged;
    const std::string& answer = q.answered;
    j.said = answer;
    const bool found = answer.find_first_not_of(" \t") != std::string::npos;
    std::string g = lowered(q.gold);
    while (!g.empty() && std::isspace(static_cast<unsigned char>(g.back()))) g.pop_back();
    while (!g.empty() && std::isspace(static_cast<unsigned char>(g.front()))) g.erase(g.begin());
    if (g == "yes" || g == "no" || g == "maybe") {
      // the verdict an answer says: its first word ("Yes, antibiotics kill bacteria.")
      std::string first;
      for (const char c : answer) {
        if (std::isalpha(static_cast<unsigned char>(c))) first += char(std::tolower(static_cast<unsigned char>(c)));
        else if (!first.empty()) break;
      }
      j.gold = {g};
      j.meaning = !found ? "silent" : first == g ? "right" : "wrong";
      return true;
    }
    // the words the question says, each with its base and its singular (an answer said as a sentence says the
    // question's verb in another form: "what does penicillin kill" -- "Penicillin kills bacteria."): a concept all of
    // whose words the question says is the question's, not the answer's
    en::Grammar& gr = en::Grammar::here();
    std::set<std::string> asked, said;
    for (const auto& words : en::sentencesOf(q.q))
      for (const std::string& w : words)
        asked.insert(lowered(w)), said.insert(lowered(w)), said.insert(gr.base(lowered(w))), said.insert(en::singular(lowered(w)));
    const auto ofQuestion = [&](const std::string& phrase) {
      for (const auto& words : en::sentencesOf(phrase))
        for (const std::string& w : words) {
          const std::string l = lowered(w);
          if (!said.count(l) && !said.count(gr.base(l)) && !said.count(en::singular(l))) return false;
        }
      return true;
    };
    // the gold's readings: bare (the concepts it names beyond the question), and in the question's frame -- the gold a
    // modifier of a word the question says ("carotid", asked "what artery": the carotid artery), where the store holds
    // that concept. A reading is concepts, each the senses one phrase was read into (a phrase's senses are
    // alternatives: the concept is meant where any of its senses is)
    using Concept_ = std::vector<std::uint64_t>;
    q.readings.assign(1, {});
    std::vector<std::uint64_t> wanted;
    const auto group = [](std::vector<Concept_>& reading, std::map<std::string, std::size_t>& byPhrase, const std::string& phrase,
                          std::uint64_t id) {
      const auto [it, made] = byPhrase.try_emplace(lowered(phrase), reading.size());
      if (made) reading.emplace_back();
      Concept_& c = reading[it->second];
      if (std::find(c.begin(), c.end(), id) == c.end()) c.push_back(id);
    };
    const auto want = [&](std::uint64_t id) {
      if (std::find(wanted.begin(), wanted.end(), id) == wanted.end()) wanted.push_back(id), j.gold.push_back(label(id));
    };
    {
      std::map<std::string, std::size_t> byPhrase;
      for (const auto& [id, phrase] : namedPhrases(q.gold))
        if (!ofQuestion(phrase)) group(q.readings[0], byPhrase, phrase, id), want(id);
    }
    for (const std::string& kind : asked) {
      if (en::Grammar::functionWords().count(kind)) continue;
      const std::string framed = g + " " + kind;
      std::vector<Concept_> framedReading;
      std::map<std::string, std::size_t> byPhrase;
      if (const auto* lines = kept_.word(kind))
        for (const WordLine& l : *lines)
          if (lowered(l.phrase) == framed && capsule(l.id)) group(framedReading, byPhrase, l.phrase, l.id), want(l.id);
      if (!framedReading.empty()) q.readings.push_back(std::move(framedReading));
    }
    if (std::getenv("QECGA_TRACE"))
      for (std::uint64_t id : wanted) std::fprintf(stderr, "judge: the gold means %s\n", label(id).c_str());
    if (!found) { j.meaning = wanted.empty() ? "uncheckable" : "silent"; return true; }
    {   // what the answer says: the concepts its words name, beyond the question's, each with its senses
      std::map<std::string, std::size_t> byPhrase;
      for (const auto& [id, phrase] : namedPhrases(answer))
        if (!ofQuestion(phrase)) group(q.says, byPhrase, phrase, id), j.answered.push_back(label(id));
    }
    if (wanted.empty()) { j.meaning = "uncheckable"; return true; }
    return false;
  }

  // ---- the concept agents' OP_REACH: for each request, what its concept's facts reach -- the fused kernel over the
  // concept's row (compute walk_n reach) -- written into the request, and the answer agent told
  void conceptAgent(const Program&, std::vector<Note>& in, std::vector<Note>& out) {
    for (Note& m : in) {
      Question& q = slot(m);
      Request& r = q.requests.at(requestOf(m.of));
      walk::reach(geo_->X, concepts_.rows, r.at, r.ways, concepts_.tag, q.filters[r.filter], r.reached);
      m.receiver = agentId(Kind::Answer, slotOf(m.of));
      out.push_back(m);
    }
  }

  // ---- the answer agent (one a question in hand): its op, a round at a time -- the concept agents asked, their replies
  // read the next epoch (each answers in the epoch it is asked, so a round's replies arrive together)
  void answerAgent(const Program& prog, std::uint32_t id, std::vector<Note>& in, std::vector<Note>& out) {
    if (in.empty()) return;
    const std::uint32_t s = qecga::indexOf(id);
    Question& q = *slots_.at(s);
    Note m = in.front();
    bool begins = false;   // the orchestrator's note: the op begins
    for (const Note& n : in) begins = begins || requestOf(n.of) == kNoRequest;
    const Op op = prog.code.at(m.pc).op;
    Step st = Step::Done;
    switch (op) {
      case OP_CLOSE: st = begins ? closeBegin(q) : closeOn(q); break;
      case OP_MEET: st = meet(q); break;
      case OP_JUDGE: st = begins ? judgeBegin(q) : judgeOn(q); break;
      default: throw std::runtime_error(std::string("answer agent: no such op: ") + opName(op));
    }
    if (st == Step::Asks) {
      q.round = q.sent;
      for (std::size_t r = q.sent; r < q.requests.size(); ++r) {
        Note n = m;
        n.receiver = agentId(Kind::Concept, concepts_.owner[q.requests[r].at]), n.of = noteOf(s, std::uint32_t(r));
        out.push_back(n);
        if (trace_.on) q.lines.push_back("answer agent: OP_REACH asked of the concept agent of " + label(geo_->ids[q.requests[r].at]));
      }
      q.sent = q.requests.size();
      return;
    }
    if (st == Step::Ends && q.purpose == Question::Probing && op == OP_CLOSE) st = Step::Done;   // a probe goes on to classify
    doneWith(m, st == Step::Ends, prog, out);
  }
  // the question's filter of fact tags (a tag: the fact's verb and polarity, pred * 2 + denied), named once
  std::size_t filter(Question& q, const std::string& name, const std::function<bool(const std::string&, const std::string&, bool)>& takes) {
    if (const auto it = q.filterOf.find(name); it != q.filterOf.end()) return it->second;
    std::vector<char> accept(tags_, 0);
    for (const auto& [p, vr] : kept_.preds())
      for (int denied = 0; denied < 2; ++denied)
        if (2 * std::size_t(p) + denied < accept.size() && takes(vr.first, vr.second, denied != 0)) accept[2 * std::size_t(p) + denied] = 1;
    q.filters.push_back(std::move(accept));
    return q.filterOf[name] = q.filters.size() - 1;
  }
  std::size_t ofVerb(Question& q, const std::string& verb) {   // a verb's facts, in any role, either polarity
    return filter(q, "verb " + verb, [&](const std::string& v, const std::string&, bool) { return v == verb; });
  }
  std::size_t ofKinds(Question& q) {   // a kind fact: "x is a y" (be, in no role, affirmed)
    return filter(q, "kinds", [](const std::string& v, const std::string& r, bool d) { return !d && r.empty() && v == "be"; });
  }
  std::size_t ofIsA(Question& q) {     // the judge's: "be" or "kind", in no role, affirmed
    return filter(q, "is a", [](const std::string& v, const std::string& r, bool d) { return !d && r.empty() && (v == "be" || v == "kind"); });
  }
  std::size_t ofAll(Question& q) {
    return filter(q, "all", [](const std::string&, const std::string&, bool) { return true; });
  }
  static walk::Ways waysOf(bool back, const std::string& role) {   // "s v ?": forward; "? v o": back; "? v@by o": both
    const bool agent = back && role == "by";
    return walk::Ways(((!back || agent) ? 1u << walk::kForward : 0u) | (back ? 1u << walk::kBack : 0u));
  }
  void request(Question& q, Want want, std::uint32_t c, std::size_t flt, walk::Ways ways, std::size_t ask, std::uint32_t from = 0, std::uint32_t via = ~0u) {
    Request r;
    r.at = c, r.ways = ways, r.filter = flt, r.want = want, r.ask = ask, r.from = from, r.via = via;
    q.requests.push_back(std::move(r));
  }
  // the requests of the last round, of one kind, for one read
  template <class F>
  void eachReplied(Question& q, Want want, std::size_t ask, F&& f) {
    for (std::size_t r = q.round; r < q.requests.size(); ++r)
      if (q.requests[r].want == want && q.requests[r].ask == ask) f(q.requests[r]);
  }
  // What closes a read's gap from one concept's reached facts: for "s v ?" the objects of its facts forward, for
  // "? v o" the subjects of its facts back -- each fact of the read's verb and polarity, in the read's role (none: a
  // fact in no role), or (`wide`) in any role; "? v@by o" (what a passive's agent did) read actively too, o its subject.
  // Never a concept the question names.
  void closingsOf(const synaptic::Statement& read, bool back, bool wide, const Request& r, const std::set<std::uint32_t>& given,
                  std::size_t ask, std::vector<Closing>& out) const {
    const synaptic::Term& t = read.op.terms[0];
    const bool agent = back && t.role == "by";
    const auto says = [&](std::uint32_t fk, bool active) {
      const auto [verb, role] = verbOf(fk);
      if (verb != t.verb || ((geo_->facts[fk].verb & 1) != 0) != t.denied) return false;
      return wide || role == (active ? std::string() : t.role);
    };
    if (!back || agent)
      for (const walk::Reached& x : r.reached)
        if (x.way == walk::kForward && says(x.fact, agent) && !given.count(x.peer)) out.push_back({x.peer, x.fact, ask});
    if (back)
      for (const walk::Reached& x : r.reached)
        if (x.way == walk::kBack && says(x.fact, false) && !given.count(x.peer)) out.push_back({x.peer, x.fact, ask});
  }
  // OP_CLOSE begun: a relation's two concepts, else the clauses fed on
  Step closeBegin(Question& q) {
    if (q.rel) {
      if (q.relA.empty() || q.relB.empty()) return Step::Ends;
      q.stage = kRelated;
      for (std::uint32_t a : q.relA) request(q, Want::Related, a, ofAll(q), walk::kComposedAndBack, 0);
      return Step::Asks;
    }
    q.stage = kClauses;
    return clauses(q);
  }
  // a clause fed on, a level at a time (innermost first): its gap closed from what the level below stands for
  Step clauses(Question& q) {
    bool asked = false;
    for (std::size_t i = 0; i < q.known.size(); ++i) {
      Known& kn = q.known[i];
      if (kn.at >= kn.clauses.size()) continue;
      if (kn.K.empty()) { kn.at = kn.clauses.size(); continue; }   // nothing to close it from
      const synaptic::Statement& in = *kn.clauses[kn.at];
      for (std::uint32_t k : kn.K) request(q, Want::Clause, k, ofVerb(q, in.op.terms[0].verb), waysOf(in.askSubject, in.op.terms[0].role), i);
      asked = true;
    }
    return asked ? Step::Asks : reads(q);
  }
  // the reads, their known sides resolved: a test's facts, or the gap's
  Step reads(Question& q) {
    bool anyPolar = false, any = false;
    for (std::size_t i = 0; i < q.asks.size(); ++i)
      if (q.known[i].read) {
        q.given.insert(q.known[i].K.begin(), q.known[i].K.end());
        anyPolar = anyPolar || q.asks[i].polar;
      }
    if (anyPolar || q.test) {   // a test is answered yes or no, never by a gap
      if (!anyPolar) return Step::Ends;
      q.stage = kTest;
      bool first = true;
      for (std::size_t i = 0; i < q.asks.size(); ++i) {
        const en::Ask& x = q.asks[i];
        if (!x.polar || !q.known[i].read) continue;
        if (first) q.polarAsk = i, first = false;
        for (std::uint32_t k : q.known[i].K) {
          request(q, Want::Read, k, ofVerb(q, x.read.op.terms[0].verb), walk::kComposed, i);
          request(q, Want::Kinds, k, ofKinds(q), walk::kComposed, i);
        }
        for (std::uint32_t tc : q.tested[i]) request(q, Want::TestedKinds, tc, ofKinds(q), walk::kComposed, i);
      }
      if (q.sent == q.requests.size()) return Step::Ends;
      return Step::Asks;
    }
    q.stage = kGap;
    for (std::size_t i = 0; i < q.asks.size(); ++i) {
      const en::Ask& x = q.asks[i];
      if (x.polar || !q.known[i].read) continue;
      const synaptic::Term& t = x.read.op.terms[0];
      for (std::uint32_t k : q.known[i].K) request(q, Want::Read, k, ofVerb(q, t.verb), waysOf(x.back, t.role), i), any = true;
    }
    return any ? Step::Asks : Step::Ends;
  }
  // OP_CLOSE, the concept agents replied
  Step closeOn(Question& q) {
    switch (q.stage) {
      case kRelated: {   // the facts joining the relation's two concepts: forward from each, then back
        const std::set<std::uint32_t> B(q.relB.begin(), q.relB.end());
        for (int way : {walk::kForward, walk::kBack})
          for (std::size_t r = q.round; r < q.requests.size(); ++r)
            for (const walk::Reached& x : q.requests[r].reached)
              if (x.way == way && B.count(x.peer)) q.way.push_back(x.fact);
        return Step::Done;   // none stated: the walk's ways (OP_MEET)
      }
      case kClauses: {   // each clause's gap closed: what it stands for, the next level's known
        for (std::size_t i = 0; i < q.known.size(); ++i) {
          Known& kn = q.known[i];
          if (kn.at >= kn.clauses.size()) continue;
          const synaptic::Statement& in = *kn.clauses[kn.at];
          std::vector<Closing> cs;
          for (int wide = 0; wide < 2 && cs.empty(); ++wide)
            eachReplied(q, Want::Clause, i, [&](const Request& r) { closingsOf(in, in.askSubject, wide != 0, r, {}, i, cs); });
          kn.K.clear();
          for (const Closing& c : cs)
            if (std::find(kn.K.begin(), kn.K.end(), c.c) == kn.K.end()) kn.K.push_back(c.c);
          ++kn.at;
        }
        return clauses(q);
      }
      case kGap: {   // the reads in the roles they say, and only where none closes it, in any role
        for (int wide = 0; wide < 2 && q.closing.empty(); ++wide)
          for (std::size_t i = 0; i < q.asks.size(); ++i)
            if (!q.asks[i].polar && q.known[i].read)
              eachReplied(q, Want::Read, i, [&](const Request& r) { closingsOf(q.asks[i].read, q.asks[i].back, wide != 0, r, q.given, i, q.closing); });
        return q.closing.empty() ? Step::Ends : Step::Done;
      }
      case kTest: return tested(q, false);
      case kInherit: return tested(q, true);
      default: throw std::runtime_error("answer agent: OP_CLOSE at no stage");
    }
  }
  // A test decided: the facts of its verb (in any role) that join its known concept to the one it tests, each its own
  // rotor (the concept agents' replies); where none is stated, the way composed through a kind fact ("x is a y"), of the
  // known (what is said of y is said of x: "ampicillin is an antibiotic; antibiotics kill bacteria") or of the tested
  // -- both ends named by the question. Yes where every one says it with the question's polarity, no where every one
  // says it turned (a denial turns the phase); neither where none joins them or both do.
  Step tested(Question& q, bool inherited) {
    bool yes = false, no = false;
    const auto joins = [&](std::uint32_t fk, const synaptic::Term& t) { (((geo_->facts[fk].verb & 1) != 0) == t.denied ? yes : no) = true; };
    if (!inherited) {
      for (std::size_t i = 0; i < q.asks.size(); ++i) {
        const en::Ask& x = q.asks[i];
        if (!x.polar || !q.known[i].read) continue;
        eachReplied(q, Want::Read, i, [&](const Request& r) {
          for (const walk::Reached& f : r.reached)
            if (q.tested[i].count(f.peer)) joins(f.fact, x.read.op.terms[0]), q.joining.push_back(f.fact);
        });
        if (!q.joined && (yes || no)) q.polarAsk = i, q.joined = true;   // said in the form of the read that joins
      }
      if (!yes && !no) {   // none stated: through what the known is a kind of
        const std::size_t kinds = q.round;
        q.stage = kInherit;
        for (std::size_t i = 0; i < q.asks.size(); ++i) {
          const en::Ask& x = q.asks[i];
          if (!x.polar || !q.known[i].read || x.read.op.terms[0].verb == "be") continue;
          for (std::size_t r = kinds, end = q.requests.size(); r < end; ++r) {
            const Request rq = q.requests[r];   // a copy: asking appends to the requests
            if (rq.want != Want::Kinds || rq.ask != i) continue;
            for (const walk::Reached& y : rq.reached)
              if (y.peer != rq.at) request(q, Want::Inherited, y.peer, ofVerb(q, x.read.op.terms[0].verb), walk::kComposed, i, rq.at, y.fact);
          }
        }
        q.tests = kinds;
        if (q.sent != q.requests.size()) return Step::Asks;
        return tested(q, true);
      }
    } else {
      for (std::size_t i = 0; i < q.asks.size(); ++i) {
        const en::Ask& x = q.asks[i];
        if (!x.polar || !q.known[i].read || x.read.op.terms[0].verb == "be") continue;
        const synaptic::Term& t = x.read.op.terms[0];
        for (std::uint32_t k : q.known[i].K) {
          // of the known: y's facts into the tested
          for (std::size_t r = q.tests; r < q.requests.size(); ++r) {
            const Request& rq = q.requests[r];
            if (rq.want != Want::Inherited || rq.ask != i || rq.from != k) continue;
            for (const walk::Reached& f : rq.reached)
              if (q.tested[i].count(f.peer)) joins(f.fact, t), q.joining.push_back(rq.via), q.joining.push_back(f.fact);
          }
          // of the tested: k's facts into what the tested is a kind of
          for (std::uint32_t tc : q.tested[i])
            for (std::size_t r = q.tests; r < q.requests.size(); ++r) {
              const Request& kinds = q.requests[r];
              if (kinds.want != Want::TestedKinds || kinds.ask != i || kinds.at != tc) continue;
              for (const walk::Reached& y : kinds.reached)
                for (std::size_t r2 = q.tests; r2 < q.requests.size(); ++r2) {
                  const Request& reads = q.requests[r2];
                  if (reads.want != Want::Read || reads.ask != i || reads.at != k) continue;
                  for (const walk::Reached& f : reads.reached)
                    if (f.peer == y.peer) joins(f.fact, t), q.joining.push_back(f.fact), q.joining.push_back(y.fact);
                }
            }
        }
        if (!q.joined && (yes || no)) q.polarAsk = i, q.joined = true;
      }
      if (yes || no) q.how = "inherited";
    }
    q.polar = yes && !no ? 1 : no && !yes ? -1 : 0;
    return q.polar ? Step::Done : Step::Ends;
  }

  // ---- OP_MEET
  Step meet(Question& q) {
    if (q.purpose == Question::Probing) return probed(q);
    if (q.rel) {
      if (q.way.empty()) relatedByWalk(q);
      if (q.way.empty()) return Step::Ends;
    } else if (!q.polar && !kept(q)) {
      return Step::Ends;
    }
    prepare(q);
    return Step::Done;
  }
  // several closing the gap: each phrase of the question a direction of the concept agents' walk (its concepts that a
  // fact relates), the candidates one direction more; kept, a candidate every other phrase reaches by one stated fact
  // (a step from one of its own concepts, the fact the step names). True where one is kept, or one closed it.
  bool kept(Question& q) {
    std::vector<std::uint32_t> C;
    for (const Closing& c : q.closing)
      if (std::find(C.begin(), C.end(), c.c) == C.end()) C.push_back(c.c);
    q.how = "stated";
    if (C.size() == 1) return true;
    std::vector<std::vector<std::uint32_t>> dirs = q.phrases;
    dirs.push_back(C);
    std::vector<std::uint32_t> keep;
    std::vector<std::vector<std::uint32_t>> joins;
    if (dirs.size() > 1 && dirs.size() <= walk::kDirections) {
      const walk::Walk w = walkFrom(dirs);
      for (std::uint32_t c : C) {
        std::vector<std::uint32_t> by;
        for (std::uint32_t d = 0; d + 1 < dirs.size(); ++d) {
          const walk::Arrival* ar = w.of(c, d);
          std::uint32_t one = ~0u;
          if (ar)
            for (const walk::Step& st : ar->steps)
              if (one == ~0u && std::find(dirs[d].begin(), dirs[d].end(), st.from) != dirs[d].end()) one = st.sense;
          if (one == ~0u) break;
          by.push_back(one);
        }
        if (by.size() + 1 == dirs.size()) keep.push_back(c), joins.push_back(std::move(by));
      }
    }
    if (keep.size() != 1) return false;
    std::erase_if(q.closing, [&](const Closing& c) { return c.c != keep[0]; });
    q.met = joins[0], q.how = "met";
    return true;
  }
  // How two concepts are related where no fact joins them: the ways the concept agents' walk from both finds --
  // through each concept both reach by one fact where there is one, else through every concept they first meet at --
  // each way its facts in turn.
  void relatedByWalk(Question& q) {
    const std::vector<std::vector<std::uint32_t>> dirs = {q.relA, q.relB};
    const walk::Walk w = walkFrom(dirs);
    std::vector<std::uint32_t> through = walk::adjacentMeetings(w, dirs);
    if (through.empty())
      for (const auto& [m, deep] : walk::meetings(w, 2))
        if (std::find(q.relA.begin(), q.relA.end(), m) == q.relA.end() && std::find(q.relB.begin(), q.relB.end(), m) == q.relB.end()) through.push_back(m);
    for (std::uint32_t m : through) {
      const std::vector<std::uint32_t> to = wayOf(w, m, 0, q.relA), from = wayOf(w, m, 1, q.relB);
      if (to.empty() || from.empty()) continue;
      q.way.insert(q.way.end(), to.begin(), to.end());
      q.way.insert(q.way.end(), from.rbegin(), from.rend());
    }
  }
  // the probe's classes (see probe)
  Step probed(Question& q) {
    std::string cls = "question not read", verb;
    std::size_t facts = 0;
    std::vector<std::uint32_t> known;
    for (std::size_t i = 0; i < q.asks.size(); ++i) {
      if (!readable(q.asks[i])) continue;
      if (verb.empty()) verb = q.asks[i].verbSaid;
      if (i < q.known.size()) known.insert(known.end(), q.known[i].K.begin(), q.known[i].K.end());
    }
    if (!q.asks.empty()) cls = "question's concept not in the store";
    if (!known.empty()) cls = q.goals.empty() ? "gold has no capsule" : "";
    if (cls.empty()) {
      std::set<std::uint32_t> closing;
      for (const Closing& c : q.closing) closing.insert(c.c);
      bool closesGold = false;
      for (std::uint32_t x : q.goals) closesGold = closesGold || closing.count(x);
      if (closesGold && closing.size() == 1) {
        cls = "closed: the gold alone";
      } else if (closesGold) {
        cls = kept(q) && q.goals.count(q.closing.front().c) ? "closed among others: the meeting keeps the gold"
                                                            : "closed among others: the meeting keeps no one";
      } else {
        cls = closing.empty() ? "nothing closes the gap" : "closed by others only";
        const std::vector<std::vector<std::uint32_t>> dirs = {known, std::vector<std::uint32_t>(q.goals.begin(), q.goals.end())};
        const walk::Walk w = walkFrom(dirs);
        for (const auto& [m, deep] : walk::meetings(w, 2)) {
          const std::size_t n = wayOf(w, m, 0, dirs[0]).size() + wayOf(w, m, 1, dirs[1]).size();
          if (n && (!facts || n < facts)) facts = n;
        }
        for (std::uint32_t k : dirs[0])
          if (q.goals.count(k)) facts = 0;
        if (!facts) cls += "; no way joins the gold";
      }
    }
    const auto quoted = [](const std::string& t) {
      std::string o = "\"";
      for (char c : t) o += c == '"' || c == '\\' ? ' ' : c;
      return o + "\"";
    };
    q.probed = "{\"cls\":" + quoted(cls) + ",\"verb\":" + quoted(verb) + ",\"facts\":" + std::to_string(facts) + "}";
    return Step::Done;
  }
  // The answer as the capsules hold it, for the grammar agent to say (english.hpp, Saying): the facts that answer and
  // the concepts they name; the facts said back beside it; what the answer names, and the facts it said.
  void prepare(Question& q) {
    const nsphere::Geometry& g = *geo_;
    synstore::Answer& out = q.out;
    en::Saying& say = q.say;
    std::vector<std::uint32_t> facts, named;
    if (!q.way.empty()) {
      say.kind = en::Saying::Way, facts = q.way, q.how = "related";
      for (std::uint32_t fk : q.way) named.push_back(g.facts[fk].o);
    } else if (q.polar) {
      say.kind = en::Saying::Test, say.said = q.asks[q.polarAsk].said, say.asAsked = q.polar > 0, facts = q.joining;
      if (q.how != "inherited") q.how = "polar";
    } else {
      const Closing& c = q.closing.front();
      const en::Ask& x = q.asks[c.ask];
      say.kind = en::Saying::Query, say.said = x.said, say.askedRole = x.read.op.terms[0].role;
      if (!x.back)   // the question's auxiliary, which agrees with the subject it asks of
        for (const auto& words : en::sentencesOf(q.q))
          if (words.size() > 2 && (lowered(words[1]) == "do" || lowered(words[1]) == "does" || lowered(words[1]) == "did")) {
            say.aux = lowered(words[1]);
            break;
          }
      // the answer: the concept closing the gap, by each fact that closes it (OP_MEET leaves one concept)
      for (const Closing& o : q.closing)
        if (std::find(named.begin(), named.end(), o.c) == named.end()) named.push_back(o.c), facts.push_back(o.fact);
      for (std::size_t i = 0; i < named.size(); ++i)
        say.answer += (i == 0 ? "" : i + 1 == named.size() ? " and " : ", ") + label(g.ids[named[i]]);
    }
    for (std::uint32_t fk : facts) say.facts.push_back(statementOf(fk));
    q.source.kind = q.chain.kind = en::Saying::Way;
    q.source.facts = say.facts;
    for (std::uint32_t fk : q.met) q.chain.facts.push_back(statementOf(fk));
    out.stage = q.how == "stated" || q.how == "polar" ? 2 : 1;
    out.how = q.how;
    if (q.polar) {
      out.terms = {q.polar > 0 ? "yes" : "no"};
    } else {
      for (std::uint32_t c : named)
        for (const auto& words : en::sentencesOf(label(g.ids[c])))
          for (const auto& w : words) out.terms.push_back(w);
    }
    for (std::uint32_t c : named)
      if (out.support.size() < std::max<std::size_t>(q.k, 1)) out.support.push_back({g.ids[c], 1.0f});
    q.factsSaid = facts;
    if (trace_.on)
      for (std::uint32_t fk : facts)
        q.lines.push_back("OP_CLOSE " + label(g.ids[g.facts[fk].s]) + " -" + kept_.verbSaid(std::uint16_t(g.facts[fk].verb / 2), (g.facts[fk].verb & 1) ? kPi : 0.0) +
                          "-> " + label(g.ids[g.facts[fk].o]) + ": the fact's rotor turns the one point onto the other (incident)");
  }

  // ---- the grammar agent's OP_SAY (english.hpp GrammarAgent): the answer, and the facts beside it
  void grammarAgent(const Program& prog, std::vector<Note>& in, std::vector<Note>& out) {
    for (Note& m : in) {
      Question& q = slot(m);
      en::GrammarAgent& g = en::GrammarAgent::here();
      q.out.phrase = g.say(q.say);
      if (!q.out.phrase.empty()) {
        q.out.source = g.say(q.source);
        q.out.chain = q.chain.facts.empty() ? q.out.source : q.out.source + " " + g.say(q.chain);
        q.out.found = q.out.confident = true;
      }
      doneWith(m, false, prog, out);
    }
  }

  // ---- OP_JUDGE: the answer agent asks the concept agents what each concept the answer says, and each of the gold's,
  // is (its "be" and "kind" facts, each its own rotor), then what those are; and judges
  Step judgeBegin(Question& q) {
    q.stage = kKinds;
    std::set<std::uint32_t> asked;
    const auto ask = [&](std::uint64_t id) {
      if (ix(id) < 0 || !asked.insert(std::uint32_t(ix(id))).second) return;
      request(q, Want::IsA, std::uint32_t(ix(id)), ofIsA(q), walk::kComposed, 0);
    };
    for (const auto& c : q.says)
      for (std::uint64_t id : c) ask(id);
    for (const auto& reading : q.readings)
      for (const auto& c : reading)
        for (std::uint64_t id : c) ask(id);
    if (q.sent == q.requests.size()) return judged(q);
    return Step::Asks;
  }
  Step judgeOn(Question& q) {
    if (q.stage == kKinds) {   // what the answer's kinds are, in turn
      q.stage = kKindsOfKinds;
      std::set<std::uint32_t> asked;
      for (const Request& r : q.requests) asked.insert(r.at);
      std::vector<std::uint32_t> more;
      for (const auto& c : q.says)
        for (std::uint64_t id : c)
          if (const Request* r = isA(q, id))
            for (const walk::Reached& m : r->reached)
              if (asked.insert(m.peer).second) more.push_back(m.peer);
      for (std::uint32_t m : more) request(q, Want::IsA, m, ofIsA(q), walk::kComposed, 0);
      if (q.sent != q.requests.size()) return Step::Asks;
    }
    return judged(q);
  }
  const Request* isA(const Question& q, std::uint64_t id) const {
    if (ix(id) < 0) return nullptr;
    const std::uint32_t c = std::uint32_t(ix(id));
    for (const Request& r : q.requests)
      if (r.want == Want::IsA && r.at == c) return &r;
    return nullptr;
  }
  const Request* isAAt(const Question& q, std::uint32_t c) const {
    for (const Request& r : q.requests)
      if (r.want == Want::IsA && r.at == c) return &r;
    return nullptr;
  }
  // The answer `a` means the gold `b` -- by the stated facts of "be" and "kind" (in no role, affirmed), each its own
  // operator (the concept agents' replies); never by spelling. One capsule; a fact "a be b" or "a kind b"; such a fact
  // from a to m and another from m to b; or "b kind a" (the gold a kind of what the answer names). A "be" from b to a is
  // not the same meaning: it says a property of b.
  bool sameMeaning(const Question& q, std::uint64_t a, std::uint64_t b) const {
    if (a == b) return true;
    if (!geo_ || ix(a) < 0 || ix(b) < 0) return false;
    const std::uint32_t ib = std::uint32_t(ix(b)), ia = std::uint32_t(ix(a));
    if (const Request* ra = isA(q, a))
      for (const walk::Reached& m : ra->reached) {
        if (m.peer == ib) return true;
        if (const Request* rm = isAAt(q, m.peer))
          for (const walk::Reached& x : rm->reached)
            if (x.peer == ib) return true;
      }
    if (const Request* rb = isA(q, b))
      for (const walk::Reached& x : rb->reached)
        if (x.peer == ia && verbOf(x.fact).first == "kind") return true;
    return false;
  }
  // right where, for one of the gold's readings, every concept the answer says means one of the reading's and every
  // concept of the reading is meant by one the answer says: the whole gold, nothing more
  Step judged(Question& q) {
    const auto means = [&](const std::vector<std::uint64_t>& a, const std::vector<std::uint64_t>& w) {
      for (std::uint64_t x : a)
        for (std::uint64_t y : w)
          if (sameMeaning(q, x, y)) return true;
      return false;
    };
    bool all = false;
    for (const auto& reading : q.readings) {
      if (reading.empty() || q.says.empty()) continue;
      bool both = true;
      for (const auto& a : q.says) {
        bool one = false;
        for (const auto& w : reading) one = one || means(a, w);
        both = both && one;
      }
      for (const auto& w : reading) {
        bool one = false;
        for (const auto& a : q.says) one = one || means(a, w);
        both = both && one;
      }
      all = all || both;
    }
    q.judged.meaning = all ? "right" : "wrong";
    return Step::Done;
  }

  Kept kept_;
  std::unique_ptr<nsphere::Geometry> geo_;   // the store's points on S^n (frame points where not yet settled)
  ReasoningTrace trace_;
  std::vector<Said> last_;
  Agents answering_{1};   // the session's agents: orchestrator, question, store, concept, answer, grammar
  struct ConceptAgents {  // the concept agents' own: each concept's facts as a row, each fact's tag, each concept's agent
    walk::Rows rows;
    std::vector<std::uint32_t> tag, owner;
  } concepts_;
  std::size_t tags_ = 0;  // the facts' tags: pred * 2 + denied, below this
  std::vector<std::unique_ptr<Question>> slots_;   // the orchestrator's: the questions in hand

  std::string label(std::uint64_t id) {
    if (Entry* e = kept_.find(id)) return e->cap.label;
    return hex(id);
  }
  // Between questions: the store read again from its mapped base once more is held than a session keeps at once.
  void rest() {
    if (kept_.loaded() > 400000) kept_.forget(), kept_.release();
  }
  bool capsule(std::uint64_t id) { return kept_.find(id) != nullptr; }
  std::int64_t ix(std::uint64_t id) const {   // a concept's index in the geometry, or -1
    if (!geo_) return -1;
    const auto it = geo_->at.find(id);
    return it == geo_->at.end() ? -1 : std::int64_t(it->second);
  }
  // A fact's verb as the store says it: its lemma and its role.
  std::pair<std::string, std::string> verbOf(std::uint32_t fk) const {
    const auto it = kept_.preds().find(std::uint16_t(geo_->facts[fk].verb / 2));
    return it == kept_.preds().end() ? std::pair<std::string, std::string>{} : it->second;
  }
  // A fact as the capsules hold it, for the grammar agent to say: its concepts by their names, its verb, role, polarity.
  synaptic::Statement statementOf(std::uint32_t fk) {
    const nsphere::Fact& f = geo_->facts[fk];
    synaptic::Statement st;
    st.kind = synaptic::Statement::Fact;
    synaptic::Term t;
    std::tie(t.verb, t.role) = verbOf(fk);
    t.denied = (f.verb & 1) != 0;
    st.op.terms.push_back(t);
    st.subject.name = label(geo_->ids[f.s]), st.object.name = label(geo_->ids[f.o]);
    return st;
  }
  // The concept agents' walk (compute walk_n) from each of `dirs`, with no verb and no cap (kIncidence): each fact its
  // own rotor, each step decided by incidence and naming its fact; the concept agents the kind tree's families; one
  // lane (a session holds no idle lanes). It stops in the first epoch a concept that is no direction's own holds every
  // direction.
  walk::Walk walkFrom(const std::vector<std::vector<std::uint32_t>>& dirs) {
    walk::Senses none({}, {});
    compute::Team one(1);
    return walk::run(geo_->X, geo_->base, sp::Radius::of(0), concepts_.rows, none, concepts_.owner, dirs, one, walk::kComposedAndBack,
                     walk::kBaseSphere, walk::kIncidence);
  }
  // The facts of a way the walk took to concept m in direction d, from one of its own concepts (seeds) to m: each
  // arrival's first step back, the fact it names (equally short ways: the first said, the saying's order only).
  std::vector<std::uint32_t> wayOf(const walk::Walk& w, std::uint32_t m, std::uint32_t d, const std::vector<std::uint32_t>& seeds) const {
    std::vector<std::uint32_t> fs;
    for (std::uint32_t at = m; std::find(seeds.begin(), seeds.end(), at) == seeds.end();) {
      const walk::Arrival* ar = w.of(at, d);
      if (!ar || ar->steps.empty()) return {};
      fs.push_back(ar->steps.front().sense), at = ar->steps.front().from;
    }
    std::reverse(fs.begin(), fs.end());
    return fs;
  }
  std::vector<std::uint64_t> named(const std::string& phrase, const std::string& base) {
    std::vector<std::uint64_t> out;
    // the phrase names its concept and each sense a settle parted from it (one phrase, several keys): every one
    if (const auto* w = kept_.word(lowered(lastWord(phrase))))
      for (const WordLine& l : *w)
        if (l.phrase == phrase && capsule(l.id)) out.push_back(l.id);
    if (!out.empty()) return out;
    // not held as said: the concept its modifiers turn, the head itself ("cardinal direction opposite": opposite) --
    // never the head's other concepts, each turned by other modifiers ("exact opposite"), which mean something else
    if (const auto* w = kept_.word(lowered(lastWord(base))))
      for (const WordLine& l : *w)
        if (l.phrase == base && capsule(l.id)) out.push_back(l.id);
    return out;
  }
  // The same, each with the phrase of the question it was named by.
  std::vector<std::pair<std::uint64_t, std::string>> namedPhrases(const std::string& q) {
    std::vector<std::string> w;
    std::string cur;
    for (char c : q) {
      if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '\'' || (c & 0x80)) cur += char(std::tolower(static_cast<unsigned char>(c)));
      else if (!cur.empty()) w.push_back(cur), cur.clear();
    }
    if (!cur.empty()) w.push_back(cur);
    const auto& fw = en::Grammar::functionWords();
    for (auto& x : w)   // a plural names its singular's concept, as the store writes it ("does" is no plural of "doe")
      if (!fw.count(x)) x = en::singular(x);
    std::vector<std::pair<std::uint64_t, std::string>> out;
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
              if (std::none_of(out.begin(), out.end(), [&](const auto& x) { return x.first == l.id; })) out.push_back({l.id, phrase});
              took = n;
            }
      }
      i += took ? took : 1;
    }
    return out;
  }
};

// ---- senses: a concept grouped by meaning, not by its name. Its neighbours (what its facts relate it to, either way;
// its kinds aside) are grouped where a fact relates two of them without passing through it -- incidence among
// capsules, no count, no threshold. Each group of more than one is a sense: a capsule of its own (the same phrase,
// its own key) holding those facts, either way. A neighbour alone says nothing of which sense, and stays with the
// concept. Parting again parts nothing: each sense's neighbours are one group, the concept keeps only lone ones.
// Each new sense is returned: its key, the key of the concept it was parted from, its phrase (for the word index).
struct Sense {
  std::uint64_t id, of;
  std::string phrase;
};
inline std::vector<Sense> partSenses(std::vector<Entry>& es, std::uint16_t kindOp, std::FILE* say = nullptr) {
  std::vector<Sense> made;
  std::unordered_map<std::uint64_t, std::size_t> idx;
  for (std::size_t i = 0; i < es.size(); ++i) idx[es[i].cap.id] = i;
  std::vector<std::set<std::size_t>> adj(es.size());
  for (std::size_t i = 0; i < es.size(); ++i)
    for (const auto& [p, o, pol] : es[i].out)
      if (idx.count(o) && p != kindOp && idx[o] != i) adj[i].insert(idx[o]), adj[idx[o]].insert(i);
  const std::size_t base = es.size();
  std::size_t parted = 0;
  for (std::size_t c = 0; c < base; ++c) {
    if (adj[c].size() < 4) continue;   // two groups of two need four neighbours
    std::map<std::size_t, int> comp;
    int n = 0;
    for (std::size_t s0 : adj[c])
      if (!comp.count(s0)) {
        std::vector<std::size_t> st{s0};
        comp[s0] = n;
        while (!st.empty()) {
          const std::size_t k = st.back();
          st.pop_back();
          for (std::size_t j : adj[k])
            if (j != c && adj[c].count(j) && !comp.count(j)) comp[j] = n, st.push_back(j);
        }
        ++n;
      }
    std::map<int, std::vector<std::size_t>> groups;
    for (const auto& [i, k] : comp) groups[k].push_back(i);
    std::vector<std::vector<std::size_t>> senses;
    for (auto& [k, v] : groups)
      if (v.size() > 1) senses.push_back(v);
    if (senses.size() < 2) continue;   // one sense: the concept is whole
    ++parted;
    const std::uint64_t cid = es[c].cap.id;
    for (std::size_t k = 0; k < senses.size(); ++k) {
      std::uint64_t id = compute::senseKey(cid, k);
      while (idx.count(id)) ++id;
      Entry e;
      e.cap = es[c].cap, e.cap.id = id, e.phrase = es[c].phrase, e.head = es[c].head;
      std::set<std::uint64_t> members;
      for (std::size_t i : senses[k]) members.insert(es[i].cap.id);
      for (auto it = es[c].out.begin(); it != es[c].out.end();)   // its facts to this sense's neighbours
        if (members.count(std::get<1>(*it))) {
          const std::uint64_t o = std::get<1>(*it);
          e.out.insert(*it);
          Entry& O = es[idx[o]];
          O.in.erase(cid), O.in.insert(id);
          it = es[c].out.erase(it);
        } else {
          ++it;
        }
      for (std::size_t i : senses[k]) {   // this sense's neighbours' facts into it
        std::vector<std::tuple<std::uint16_t, std::uint64_t, double>> moved;
        for (const auto& f : es[i].out)
          if (std::get<1>(f) == cid) moved.push_back(f);
        for (const auto& f : moved) {
          es[i].out.erase(f), es[i].out.insert({std::get<0>(f), id, std::get<2>(f)});
          es[c].in.erase(es[i].cap.id), e.in.insert(es[i].cap.id);
        }
      }
      idx[id] = es.size(), made.push_back({id, cid, e.phrase});
      es.push_back(std::move(e));
    }
  }
  if (say) std::fprintf(say, "senses: %zu concepts parted into %zu senses\n", parted, made.size());
  return made;
}

// A settle, by agents (qecga/agents.hpp): the store agent reads the store's capsules (OP_LOAD); the settle agent parts
// each concept's senses (OP_PART) and settles the points on S^n by the sense and concept agents, the senses adapted
// (OP_SPHERE); the store agent writes what they made (OP_WRITE).
inline bool settle(synstore::GitStore& git, const std::string& branch, std::FILE* say = stderr) {
  if (!present(git, branch)) return false;
  std::vector<Entry> es;
  std::string err;
  std::uint16_t kindOp = 0;
  std::vector<std::string> earlier;
  std::map<std::uint16_t, VerbCap> verbs;
  // knowledge as conformal mappings of S^n (qecga/nsphere.hpp; S^15 as it starts), its points found by the owner's
  // gradient seek, the concept agents the kind tree's families; every sense of several subjects then adapted -- lifted
  // to a higher sphere while lifting takes strangers out of its basin, split where it no longer does -- and kept with
  // the points (the owner: adaptive S^n)
  nsphere::Geometry geo(nsphere::kDims);
  enum Step : std::uint32_t { kLoad, kPart, kSphere, kWrite };
  Program prog;
  prog.code = {{OP_LOAD, 0, 0}, {OP_PART, 0, 0}, {OP_SPHERE, 0, 0}, {OP_WRITE, 0, 0}};
  const auto send = [](std::vector<Note>& out, Kind k, std::uint32_t pc) {
    Note m;
    m.receiver = agentId(k, 0), m.pc = pc;
    out.push_back(std::move(m));
  };
  Agents agents(1);
  agents.serve(Kind::Store, [&](const Program& pr, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
    for (const Note& m : in) {
      if (m.pc >= pr.code.size()) continue;
      if (pr.code[m.pc].op == OP_LOAD) {
        Holding h = holdingOf(git, branch, &err);   // in key order: the same store settles alike however it was filed
        es = std::move(h.entries), verbs = std::move(h.verbs), earlier = std::move(h.earlier);
        for (const auto& [p, v] : verbs)
          if (v.verb == "kind" && v.role.empty()) kindOp = p;
        send(out, Kind::Settle, kPart);
      } else if (pr.code[m.pc].op == OP_WRITE) {
        // every capsule and every verb into the base (in its kind tree's order), the points and the senses' adaptation
        // beside it; an earlier store's parts removed
        std::vector<synstore::GitStore::Put> puts = {{kBasePath, baseOf(es, verbs)}, {nsphere::kPointsPath, geo.blob()},
                                                     {nsphere::kAdaptedPath, geo.adaptedBlob()}};
        if (!git.commit(branch, puts, earlier, "settle: heads built from what is said of them", nullptr, &err))
          throw std::runtime_error("settle: commit failed: " + err);
      } else {
        throw std::runtime_error("store agent: no such op in a settle");
      }
    }
  });
  agents.serve(Kind::Settle, [&](const Program& pr, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
    for (const Note& m : in) {
      if (m.pc >= pr.code.size()) continue;
      switch (pr.code[m.pc].op) {
        case OP_PART:   // a concept's senses parted first (grouped by meaning), each then settled by its own facts
          partSenses(es, kindOp, say);
          send(out, Kind::Settle, kSphere);
          break;
        case OP_SPHERE: {
          for (const Entry& e : es) {
            geo.add(e.cap.id);
            for (const auto& [p, o, pol] : e.out) geo.fact(e.cap.id, p, o, pol != 0);
          }
          const auto fam = familiesOf(es, verbs);   // the concept agents: the kind tree's families
          for (std::size_t i = 0; i < es.size(); ++i) geo.family[es[i].cap.id] = fam[i];
          geo.settle(say);
          geo.adaptAll(say);
          send(out, Kind::Store, kWrite);
          break;
        }
        default: throw std::runtime_error("settle agent: no such op");
      }
    }
  });
  std::vector<Note> start;
  send(start, Kind::Store, kLoad);
  agents.deliver(prog, std::move(start));
  return true;
}

// ---- upgrade: a store of an earlier format (operators-3, -4, -5: each concept's file of facts by name) written as one
// base in place, without reading any text again; the earlier files removed.
inline bool upgradeNow(synstore::GitStore& git, const std::string& branch, std::FILE* say);
// by the store agent (OP_UPGRADE)
inline bool upgrade(synstore::GitStore& git, const std::string& branch, std::FILE* say = stderr) {
  bool done = false;
  byStoreAgent(OP_UPGRADE, [&] { done = upgradeNow(git, branch, say); });
  return done;
}
inline bool upgradeNow(synstore::GitStore& git, const std::string& branch, std::FILE* say) {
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
