// qecga/live.hpp -- the knowledge store on a branch of the git store, and the engine over it: texts read into facts,
// the store settled on S^n, questions answered by the senses' cap tests, verdicts kept, earlier stores upgraded -- every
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
// about o that carries every subject into o's cap (nsphere.hpp). The settle places the points by the owner's gradient
// seek; a session places what was read since the same way, the settled points held.
//
// A question (synaptic's English program reads it into its reads) is answered by the answer agent: each read a sense's
// cap test -- "s v ?" each sense of v applied to s, "? v o" what the sense of (v, o) carries into o's cap, "s v o?" that
// test -- or two senses composed (V2 V1); the sense agents adapt what they carry (lifted, split); the answer said only
// where a stated fact backs it and it meets everything else the question names. The answer's facts are said back.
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
#include "qecga/walk.hpp"   // compute: the multi-directional walk, one fused kernel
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
  Session(synstore::GitStore* git, const std::string& branch) : kept_(git && present(*git, branch) ? git : nullptr, branch) {
    answering_.serve(Kind::Answer, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& out) {
      answerStep(prog, in, out);
    });
    // each sense of the store a sense agent, its program on a candidate it carried: OP_LIFT (the base sphere, then each
    // doubling while it takes strangers away), OP_SPLIT (a basin still holding one parted), OP_BASIN (the candidate's cap
    // test in the adapted sense, into the question's verdicts). One at a time: the adapted senses are the geometry's,
    // kept as each agent finds them.
    answering_.serve(Kind::Sense, [this](const Program& prog, std::uint32_t, std::uint32_t id, std::vector<Note>& in, std::vector<Note>& out) {
      nsphere::Geometry& g = *geo_;
      const auto [sv, so] = g.senseOf(qecga::indexOf(id));
      for (Note& m : in) {
        if (m.pc >= prog.code.size()) continue;
        switch (prog.code[m.pc].op) {
          case OP_LIFT: g.lift(sv, so); break;
          case OP_SPLIT: g.splitDown(sv, so); break;
          case OP_BASIN: (*verdict_)[{qecga::indexOf(id), std::uint32_t(m.of)}] = g.adaptedDepth(sv, so, std::uint32_t(m.of)); break;
          default: throw std::runtime_error("sense agent: no such op");
        }
        ++m.pc;
        out.push_back(m);
      }
    });
    trace_.on = std::getenv("QECGA_TRACE") != nullptr;
    // the geometry the answer walks (qecga/nsphere.hpp), built by the store agent (OP_LOAD)
    answering_.serve(Kind::Store, [this, git, branch](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Note>& in, std::vector<Note>& ) {
      for (const Note& m : in) {
        if (m.pc >= prog.code.size() || prog.code[m.pc].op != OP_LOAD) throw std::runtime_error("store agent: no such op in a session");
        loadGeometry(*git, branch);
      }
    });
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
  // frame point where it starts -- in any dimension a sense is lifted to; then the senses' adaptation where the store
  // keeps it (a sense whose subjects have changed since adapts again on its first use).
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
    if (const auto adapted = git.map(branch, nsphere::kAdaptedPath, &err)) geo_->readAdapted(adapted->bytes());
  }
  struct Said {
    std::uint64_t s = 0, o = 0;
    std::uint16_t p = 0;
  };
  const std::vector<Said>& lastSaid() const { return last_; }
  const ReasoningTrace& trace() const { return trace_; }
  const nsphere::Geometry& geometry() const { return *geo_; }   // read only (tests)
  // The multi-directional walk by agents (a diagnostic, `synaptic-engine agentwalk`): each phrase the question names is a
  // direction; a concept agent a capsule. A note is an arrival -- its direction (pc), the capsule it came from (of), its
  // epoch the steps walked. On a direction's first arrival a capsule's agent keeps it (its own slot: no lock) and walks
  // on along every stated fact whose own sense carries the point into the next capsule's cap, to `most` steps. Where
  // every direction arrives, the gap can close: the best walk the fewest steps in all, then the deepest (each walk as
  // deep as its shallowest cap test). Said: the candidates, the gold's place among them, the steps.
  std::string agentWalk(const std::string& question, const std::string& gold, std::uint32_t most) {
    nsphere::Geometry& g = *geo_;
    g.index();
    const std::size_t N = g.X.size();
    if (walkDepth_.size() != g.facts.size()) {   // each fact's own sense, its cap test of its subject: once
      walkDepth_.assign(g.facts.size(), -2);
      for (std::size_t k = 0; k < g.facts.size(); ++k) walkDepth_[k] = g.carries(g.facts[k].verb, g.facts[k].o, g.facts[k].s);
    }
    const auto ix = [&](std::uint64_t id) -> std::int64_t { const auto it = g.at.find(id); return it == g.at.end() ? -1 : std::int64_t(it->second); };
    std::map<std::string, std::set<std::uint32_t>> phrases;
    std::set<std::uint32_t> named;
    for (const auto& [id, phrase] : namedPhrases(question))
      if (ix(id) >= 0) phrases[phrase].insert(std::uint32_t(ix(id))), named.insert(std::uint32_t(ix(id)));
    std::set<std::uint32_t> goals;
    for (const auto& [id, phrase] : namedPhrases(gold))
      if (!phrases.count(phrase) && ix(id) >= 0) goals.insert(std::uint32_t(ix(id)));
    // steered (WALK_STEER): the question's graph from its reads -- each read's known capsule a direction, walking only the
    // read's verb (any role, either way: a passive is its active read back), and with WALK_STEER=1 "be" / "kind" too
    static const int steer = std::getenv("WALK_STEER") ? std::atoi(std::getenv("WALK_STEER")) : 0;
    std::map<std::string, std::set<std::uint32_t>> relsOf;   // each direction (its phrase): the verb keys it may walk
    if (steer) {
      phrases.clear();
      std::map<std::string, std::vector<std::uint16_t>> predsOfVerb;
      for (const auto& [pp, vr] : kept_.preds()) predsOfVerb[vr.first].push_back(pp);
      for (const en::Ask& x : en::asksOf(question)) {
        if (x.read.op.terms.empty() || x.read.op.terms[0].inner || x.polar) continue;
        if (x.read.subject.query || x.read.object.query) continue;
        const auto& t = x.read.op.terms[0];
        std::set<std::uint32_t> ks;
        for (std::uint64_t id : this->named(x.known, x.knownLemma)) if (ix(id) >= 0) ks.insert(std::uint32_t(ix(id)));
        if (ks.empty()) continue;
        auto& rel = relsOf[x.known];
        phrases[x.known].insert(ks.begin(), ks.end());
        for (std::uint16_t pp : predsOfVerb[t.verb]) rel.insert(nsphere::verbKey(pp, t.denied));
        if (steer == 1)
          for (const char* v : {"be", "kind"})
            if (const std::uint16_t pp = kept_.pred(v, "", false)) rel.insert(nsphere::verbKey(pp, false));
      }
    }
    const std::uint32_t D = std::uint32_t(phrases.size());
    if (!D) return "{\"directions\":0}";
    // each direction's arrivals: steps (-1: none) and the walk's depth, each slot written only by its capsule's agent
    // the walk: compute's fused kernel (qecga/walk.hpp), the concept agents' program its row rule -- every relation
    // walked (unsteered), each fact's own cap test made once
    if (walkGraph_.size() != N) {
      std::vector<qecga::walk::Fact> fs;
      fs.reserve(g.facts.size());
      for (std::size_t k = 0; k < g.facts.size(); ++k) fs.push_back({g.facts[k].s, g.facts[k].o, g.facts[k].verb, float(walkDepth_[k])});
      walkGraph_ = qecga::walk::build(N, fs);
    }
    qecga::walk::State st;
    st.reset(N, D);
    {
      std::uint32_t d = 0;
      for (const auto& [phrase, ks] : phrases) {
        for (std::uint32_t k : ks) st.seed(k, d);
        ++d;
      }
    }
    const std::uint64_t everyDirection = D >= 64 ? ~0ull : (std::uint64_t(1) << D) - 1;
    std::unordered_map<std::uint32_t, std::uint64_t> allowed;   // each verb key: the directions that may walk it
    {
      std::uint32_t d = 0;
      for (const auto& [phrase, ks] : phrases) {
        for (std::uint32_t v : relsOf[phrase]) allowed[v] |= std::uint64_t(1) << d;
        ++d;
      }
    }
    st = qecga::walk::run(walkGraph_, std::move(st), std::int8_t(most), [&](std::uint32_t rel) -> std::uint64_t {
          if (!steer) return everyDirection;
          const auto it = allowed.find(rel);
          return it == allowed.end() ? 0 : it->second;
        },
                          [](std::size_t n, auto&& f) { Lanes::here().forEach(n, f); });
    std::vector<std::vector<std::int8_t>> steps(D, std::vector<std::int8_t>(N, -1));
    std::vector<std::vector<float>> deep(D, std::vector<float>(N, 2.0f));
    for (std::uint32_t k = 0; k < D; ++k)
      for (std::size_t x = 0; x < N; ++x) steps[k][x] = st.steps[x * D + k], deep[k][x] = st.deep[x * D + k];
    // the question word a direction of its own (WALK_WH): what it asks of the gap, by the English program's classes -- a
    // time or an amount ("when", "what year", "how many / old / much / long"): a numeral heads it; a person or a place
    // ("who", "where"): a proper name, as the program joins one (said with capitals)
    enum class Wh { Any, Numeral, Proper } wh = Wh::Any;
    if (std::getenv("WALK_WH")) {
      std::string first, second;
      for (const auto& ws : en::sentencesOf(question))
        for (const auto& w : ws) {
          const std::string l = lowered(w);
          if (l == "commasep") continue;
          if (first.empty()) first = l;
          else if (second.empty()) second = l;
        }
      if (first == "when" || (first == "what" && second == "year") || (first == "how" && (second == "many" || second == "old" || second == "much" || second == "long")))
        wh = Wh::Numeral;
      else if (first == "who" || first == "whom" || first == "where")
        wh = Wh::Proper;
    }
    const auto typed = [&](std::uint32_t x) {
      if (wh == Wh::Any) return true;
      const std::string said = label(g.ids[x]);
      if (wh == Wh::Proper) return !said.empty() && std::isupper(static_cast<unsigned char>(said[0]));
      for (const auto& ws : en::sentencesOf(said))
        for (const auto& w : ws)
          if (std::isdigit(static_cast<unsigned char>(w[0])) || en::Grammar::here().is(lowered(w), "numeral")) return true;
      return false;
    };
    // where every direction arrived: the candidates, best first
    struct Cand { int total; float depth; std::uint32_t x; };
    std::vector<Cand> cands;
    for (std::uint32_t x = 0; x < N; ++x) {
      if (named.count(x)) continue;
      bool seed = false;   // a capsule a direction starts from is no answer to it
      for (std::uint32_t k = 0; k < D; ++k) seed = seed || steps[k][x] == 0;
      if (seed) continue;
      int total = 0;
      float dp = 2.0f;
      bool all = true;
      for (std::uint32_t k = 0; k < D && all; ++k) {
        if (steps[k][x] < 0) all = false;
        else total += steps[k][x], dp = std::min(dp, deep[k][x]);
      }
      if (all && typed(x)) cands.push_back({total, dp, x});
    }
    static const bool byDepth = std::getenv("WALK_RANK") && std::string(std::getenv("WALK_RANK")) == "depth";   // measured both ways
    std::sort(cands.begin(), cands.end(), [&](const Cand& a, const Cand& b) {
      if (byDepth && a.depth != b.depth) return a.depth > b.depth;
      return a.total != b.total ? a.total < b.total : a.depth != b.depth ? a.depth > b.depth : g.ids[a.x] < g.ids[b.x];
    });
    int goldRank = -1, goldTotal = -1, tiedWithGold = 0, bestTotal = cands.empty() ? -1 : cands[0].total, atBest = 0;
    for (std::size_t r = 0; r < cands.size(); ++r) {
      if (cands[r].total == bestTotal && cands[r].depth == cands[0].depth) ++atBest;
      if (goldRank < 0 && goals.count(cands[r].x)) goldRank = int(r), goldTotal = cands[r].total;
    }
    if (goldRank >= 0)
      for (const Cand& c : cands) tiedWithGold += c.total == goldTotal && c.depth == cands[std::size_t(goldRank)].depth;
    std::string top = cands.empty() ? "" : label(g.ids[cands[0].x]);
    for (char& c : top) if (c == '"' || c == '\\') c = ' ';
    return "{\"directions\":" + std::to_string(D) + ",\"candidates\":" + std::to_string(cands.size()) + ",\"bestSteps\":" + std::to_string(bestTotal) +
           ",\"atBest\":" + std::to_string(atBest) + ",\"goldRank\":" + std::to_string(goldRank) + ",\"goldSteps\":" + std::to_string(goldTotal) +
           ",\"tiedWithGold\":" + std::to_string(tiedWithGold) + ",\"top\":\"" + top + "\"}";
  }
  // A question as an operator with a multi-directional gap (a diagnostic, `synaptic-engine meet`): every phrase the
  // question names is a constraint on the one capsule X it asks for -- X and the phrase's capsule related by a stated
  // fact, either way, under any relation, whose own sense carries the one into the other's cap (the cap test). A
  // constraint no capsule one step away satisfies cannot decide and is set aside. The meet: the capsules every
  // constraint holds, each as deep as its shallowest constraint; with `byVerb`, one of its constraints must hold under a
  // verb the question reads (either way). Said: how many constraints, the meet's size, whether the gold is in it, alone,
  // or deepest.
  std::string meet(const std::string& question, const std::string& gold, bool byVerb) {
    nsphere::Geometry& g = *geo_;
    g.index();
    const auto ix = [&](std::uint64_t id) -> std::int64_t { const auto it = g.at.find(id); return it == g.at.end() ? -1 : std::int64_t(it->second); };
    std::map<std::string, std::set<std::uint32_t>> phrases;
    std::set<std::uint32_t> named;
    for (const auto& [id, phrase] : namedPhrases(question))
      if (ix(id) >= 0) phrases[phrase].insert(std::uint32_t(ix(id))), named.insert(std::uint32_t(ix(id)));
    std::set<std::uint32_t> goals;
    for (const auto& [id, phrase] : namedPhrases(gold))
      if (!phrases.count(phrase) && ix(id) >= 0) goals.insert(std::uint32_t(ix(id)));
    std::set<std::string> verbs;   // the verbs the question reads (any role)
    for (const en::Ask& x : en::asksOf(question))
      for (const auto& t : x.read.op.terms)
        if (!t.inner) verbs.insert(t.verb);
    const auto verbName = [&](std::uint32_t v) {
      const auto it = kept_.preds().find(std::uint16_t(v / 2));
      return it == kept_.preds().end() ? std::string() : it->second.first;
    };
    // each constraint: the capsules one step away that satisfy it, with their depth, and whether under a question verb
    struct Sat { double depth = -2; bool verb = false; };
    std::vector<std::unordered_map<std::uint32_t, Sat>> sats;
    for (const auto& [phrase, ks] : phrases) {
      std::unordered_map<std::uint32_t, Sat> m;
      for (std::uint32_t k : ks) {
        const auto take = [&](std::uint32_t x, std::uint32_t v, double d) {
          if (d < 0 || named.count(x)) return;
          Sat& s = m[x];
          s.depth = std::max(s.depth, d), s.verb = s.verb || verbs.count(verbName(v));
        };
        for (std::uint32_t f : g.factsOf(k)) take(g.facts[f].o, g.facts[f].verb, g.carries(g.facts[f].verb, g.facts[f].o, k));
        for (std::uint32_t f : g.factsInto(k)) take(g.facts[f].s, g.facts[f].verb, g.carries(g.facts[f].verb, k, g.facts[f].s));
      }
      if (!m.empty()) sats.push_back(std::move(m));
    }
    std::vector<std::pair<double, std::uint32_t>> inMeet;   // (shallowest depth, capsule)
    if (!sats.empty()) {
      std::size_t smallest = 0;
      for (std::size_t i = 1; i < sats.size(); ++i) if (sats[i].size() < sats[smallest].size()) smallest = i;
      for (const auto& [x, s0] : sats[smallest]) {
        double d = 2;
        bool all = true, verb = false;
        for (const auto& m : sats) {
          const auto it = m.find(x);
          if (it == m.end()) { all = false; break; }
          d = std::min(d, it->second.depth), verb = verb || it->second.verb;
        }
        if (all && (!byVerb || verb)) inMeet.push_back({d, x});
      }
    }
    // the frame (MEET_FRAME): X one step from a question capsule K, every other phrase one step from K itself or from X --
    // the question's capsules a frame the gap attaches to
    if (inMeet.empty() && std::getenv("MEET_FRAME") && sats.size() > 1) {
      std::unordered_map<std::uint32_t, double> best;
      for (const auto& [phrase, ks] : phrases)
        for (std::uint32_t k : ks) {
          bool frame = true;   // every other phrase one step from k
          for (const auto& [p2, ks2] : phrases) {
            if (p2 == phrase) continue;
            bool linked = false;
            for (std::uint32_t k2 : ks2) {
              for (std::uint32_t f : g.factsOf(k)) linked = linked || g.facts[f].o == k2;
              for (std::uint32_t f : g.factsInto(k)) linked = linked || g.facts[f].s == k2;
            }
            if (!linked) { frame = false; break; }
          }
          if (!frame) continue;
          for (std::uint32_t f : g.factsOf(k)) if (!named.count(g.facts[f].o)) { const double d = g.carries(g.facts[f].verb, g.facts[f].o, k); if (d >= 0) best[g.facts[f].o] = std::max(best[g.facts[f].o], d); }
          for (std::uint32_t f : g.factsInto(k)) if (!named.count(g.facts[f].s)) { const double d = g.carries(g.facts[f].verb, k, g.facts[f].s); if (d >= 0) best[g.facts[f].s] = std::max(best[g.facts[f].s], d); }
        }
      for (const auto& [x, d] : best) inMeet.push_back({d, x});
    }
    std::sort(inMeet.begin(), inMeet.end(), [&](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : g.ids[a.second] < g.ids[b.second]; });
    bool goldIn = false, goldTop = false, topTie = false;
    for (const auto& [d, x] : inMeet) goldIn = goldIn || goals.count(x);
    if (!inMeet.empty()) {
      goldTop = goals.count(inMeet[0].second) > 0;
      topTie = inMeet.size() > 1 && qecga::sphere::sameDepth(inMeet[0].first, inMeet[1].first);
    }
    std::string top = inMeet.empty() ? "" : label(g.ids[inMeet[0].second]);
    std::string t;
    for (char c : top) t += c == '"' || c == '\\' ? ' ' : c;
    return "{\"constraints\":" + std::to_string(sats.size()) + ",\"phrases\":" + std::to_string(phrases.size()) + ",\"meet\":" + std::to_string(inMeet.size()) +
           ",\"goals\":" + std::to_string(goals.size()) + ",\"goldIn\":" + (goldIn ? "true" : "false") + ",\"goldTop\":" + (goldTop ? "true" : "false") +
           ",\"topTie\":" + (topTie ? "true" : "false") + ",\"top\":\"" + t + "\"}";
  }
  // What a question needs in the store to be answered, found from its gold answer (a diagnostic, `synaptic-engine
  // require`): each read of the question with its gap filled by a capsule the gold names is the operator required -- the
  // sense of the read's verb (its role, its polarity) carrying the known capsule into the gold's cap (or, a yes / no
  // question, the read's own sense carrying its subject into its object's cap: yes; its denial's: no). Said: whether the
  // store holds that operator; else the relations its facts do hold between the same capsules, or that only two steps
  // reach the gold, or which side the store holds no capsule of.
  std::string require(const std::string& question, const std::string& gold) {
    nsphere::Geometry& g = *geo_;
    g.index();
    const auto q = [](const std::string& t) {
      std::string o = "\"";
      for (char c : t) o += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
      return o + "\"";
    };
    const auto ix = [&](std::uint64_t id) -> std::int64_t { const auto it = g.at.find(id); return it == g.at.end() ? -1 : std::int64_t(it->second); };
    std::string gl = lowered(gold);
    while (!gl.empty() && std::isspace(static_cast<unsigned char>(gl.back()))) gl.pop_back();
    const bool polarGold = gl == "yes" || gl == "no" || gl == "maybe";
    std::set<std::string> ofQ;
    for (const auto& [id, phrase] : namedPhrases(question)) ofQ.insert(phrase);
    std::set<std::uint32_t> goals;
    for (const auto& [id, phrase] : namedPhrases(gold))
      if (!ofQ.count(phrase) && ix(id) >= 0) goals.insert(std::uint32_t(ix(id)));
    const auto asks = en::asksOf(question);
    const auto verbOf = [&](std::uint32_t v) { return kept_.verbSaid(std::uint16_t(v / 2), (v & 1) ? kPi : 0.0); };
    std::string cls, need, have;
    bool knownHeld = false;
    std::set<std::string> others;
    bool twoSteps = false;
    for (const en::Ask& x : asks) {
      if (x.read.op.terms.empty() || x.read.op.terms[0].inner) continue;
      if (x.read.subject.query || x.read.object.query) continue;
      const auto& t = x.read.op.terms[0];
      const std::uint16_t p = kept_.pred(t.verb, t.role, false);
      const std::uint32_t v = nsphere::verbKey(p, t.denied);
      const std::string said = t.verb + (t.role.empty() ? "" : "@" + t.role) + (t.denied ? "!" : "");
      std::vector<std::uint32_t> known;
      for (std::uint64_t id : named(x.known, x.knownLemma)) if (ix(id) >= 0) known.push_back(std::uint32_t(ix(id)));
      if (known.empty()) continue;
      knownHeld = true;
      std::vector<std::uint32_t> targets;
      if (x.polar) {
        for (std::uint64_t id : named(en::phrase(x.read.object), x.read.object.name)) if (ix(id) >= 0) targets.push_back(std::uint32_t(ix(id)));
      } else {
        targets.assign(goals.begin(), goals.end());
      }
      for (std::uint32_t k : known)
        for (std::uint32_t o : targets) {
          const std::uint32_t s0 = x.back && !x.polar ? o : k, o0 = x.back && !x.polar ? k : o;   // the fact the read asks: s0 v o0
          if (need.empty()) need = label(g.ids[s0]) + " -" + said + "-> " + label(g.ids[o0]);
          if (p && g.subjectsOf(v, o0) && g.carries(v, o0, s0) >= 0) {
            if (cls.empty()) cls = x.polar ? "held: yes" : "held";
          }
          if (x.polar && p && g.subjectsOf(nsphere::verbKey(p, !t.denied), o0) && g.carries(nsphere::verbKey(p, !t.denied), o0, s0) >= 0)
            if (cls.empty()) cls = "held: no";
          for (std::uint32_t f : g.factsOf(s0)) if (g.facts[f].o == o0) others.insert(verbOf(g.facts[f].verb));
          for (std::uint32_t f : g.factsOf(o0)) if (g.facts[f].o == s0) others.insert("(back) " + verbOf(g.facts[f].verb));
          if (!twoSteps) {
            std::set<std::uint32_t> one;
            for (std::uint32_t f : g.factsOf(k)) one.insert(g.facts[f].o);
            for (std::uint32_t f : g.factsInto(k)) one.insert(g.facts[f].s);
            for (std::uint32_t f : g.factsOf(o)) if (one.count(g.facts[f].o)) twoSteps = true;
            for (std::uint32_t f : g.factsInto(o)) if (one.count(g.facts[f].s)) twoSteps = true;
          }
        }
    }
    for (const auto& o : others) have += (have.empty() ? "" : "; ") + o;
    if (cls.empty()) {
      if (asks.empty()) cls = "question not read";
      else if (!knownHeld) cls = "question's concept not in the store";
      else if (!polarGold && goals.empty()) cls = "answer not in the store";
      else if (!others.empty()) cls = "held under another relation";
      else if (twoSteps) cls = "only two steps reach it";
      else cls = "not held";
    }
    return "{\"cls\":" + q(cls) + ",\"need\":" + q(need) + ",\"have\":" + q(have) + ",\"reads\":" + std::to_string(asks.size()) + "}";
  }
  // The walk that reaches a gold answer, found backwards (a diagnostic, `synaptic-engine walk`): from the capsules the
  // question names, each step a stated fact whose own sense carries the one capsule into the other's cap (either way),
  // breadth first, at most three steps, to the first capsule the gold names. Said: the steps, and how many capsules
  // every walk of that length reaches -- what a walk of that shape would have to choose the answer from.
  std::string walk(const std::string& question, const std::string& gold) {
    nsphere::Geometry& g = *geo_;
    g.index();
    std::set<std::uint32_t> starts, goals;
    for (const auto& [id, phrase] : namedPhrases(question))
      if (g.at.count(id)) starts.insert(g.at.at(id));
    for (const auto& [id, phrase] : namedPhrases(gold))
      if (g.at.count(id) && !starts.count(g.at.at(id))) goals.insert(g.at.at(id));
    std::string verbs;
    for (const en::Ask& x : en::asksOf(question))
      for (const auto& t : x.read.op.terms)
        if (!t.inner) verbs += (verbs.empty() ? "" : " ") + t.verb + (t.role.empty() ? "" : "@" + t.role) + (x.back ? "<" : ">");
    struct Step { std::uint32_t from, fact; bool forward; };
    std::unordered_map<std::uint32_t, Step> came;
    std::vector<std::uint32_t> front(starts.begin(), starts.end());
    std::set<std::uint32_t> seen(starts.begin(), starts.end());
    int depth = -1;
    std::uint32_t hit = 0;
    std::size_t reached = 0;
    for (int d = 1; d <= 3 && depth < 0 && !front.empty(); ++d) {
      std::vector<std::uint32_t> next;
      for (std::uint32_t x : front) {
        for (std::uint32_t k : g.factsOf(x)) {
          const auto& f = g.facts[k];
          if (!seen.count(f.o) && g.carries(f.verb, f.o, x) >= 0) seen.insert(f.o), came[f.o] = {x, k, true}, next.push_back(f.o);
        }
        for (std::uint32_t k : g.factsInto(x)) {
          const auto& f = g.facts[k];
          if (!seen.count(f.s) && g.carries(f.verb, x, f.s) >= 0) seen.insert(f.s), came[f.s] = {x, k, false}, next.push_back(f.s);
        }
      }
      for (std::uint32_t y : next)
        if (goals.count(y)) { depth = d, hit = y, reached = next.size(); break; }
      front = std::move(next);
    }
    std::string path;
    if (depth > 0)
      for (std::uint32_t y = hit; came.count(y);) {
        const Step st = came.at(y);
        const auto& f = g.facts[st.fact];
        const std::string v = kept_.verbSaid(std::uint16_t(f.verb / 2), (f.verb & 1) ? kPi : 0.0);
        path = std::string(st.forward ? " -" : " <-") + v + (st.forward ? "-> " : "- ") + label(g.ids[y]) + path;
        y = st.from;
        if (!came.count(y)) path = label(g.ids[y]) + path;
      }
    const auto q = [](const std::string& t) {
      std::string o = "\"";
      for (char c : t) o += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
      return o + "\"";
    };
    // one step from each of the question's phrases: each capsule reached, and how many of the phrases reach it
    std::map<std::string, std::set<std::uint32_t>> byPhrase;
    for (const auto& [id, phrase] : namedPhrases(question))
      if (g.at.count(id)) byPhrase[phrase].insert(g.at.at(id));
    std::unordered_map<std::uint32_t, int> cover;
    for (const auto& [phrase, xs] : byPhrase) {
      std::set<std::uint32_t> mine;
      for (std::uint32_t x : xs) {
        for (std::uint32_t k : g.factsOf(x)) if (g.carries(g.facts[k].verb, g.facts[k].o, x) >= 0) mine.insert(g.facts[k].o);
        for (std::uint32_t k : g.factsInto(x)) if (g.carries(g.facts[k].verb, x, g.facts[k].s) >= 0) mine.insert(g.facts[k].s);
      }
      for (std::uint32_t y : mine) if (!starts.count(y)) ++cover[y];
    }
    int most = 0, goalCover = 0, tied = 0;
    for (const auto& [y, c] : cover) most = std::max(most, c);
    for (const auto& [y, c] : cover) tied += c == most;
    for (std::uint32_t y : goals) if (cover.count(y)) goalCover = std::max(goalCover, cover.at(y));
    const std::string covers = ",\"phrases\":" + std::to_string(byPhrase.size()) + ",\"most\":" + std::to_string(most) +
                               ",\"tied\":" + std::to_string(tied) + ",\"goalCover\":" + std::to_string(goalCover);
    return "{\"verbs\":" + q(verbs) + covers + ",\"starts\":" + std::to_string(starts.size()) + ",\"goals\":" +
           std::to_string(goals.size()) + ",\"depth\":" + std::to_string(depth) + ",\"reached\":" + std::to_string(reached) +
           ",\"path\":" + q(path) + "}";
  }

  synstore::Answer answer(std::string_view query, std::size_t k) override { return answerOf(query, k); }
  // ---- a question answered by the answer agent (qecga/agents.hpp), its program on the question in turn, each op
  // answering it or passing it on:
  //   OP_NAMES    the words it names that the store holds nothing of
  //   OP_SPHERE   on S^n: the senses' cap tests and their compositions, the sense agents adapting (answerOnSphere)
  struct Asking {
    std::string q;
    std::size_t k = 0;
    synstore::Answer out;
  };
  synstore::Answer answerOf(std::string_view query, std::size_t k) {
    Asking a;
    a.q = std::string(query), a.k = k;
    rest();
    Asking* const outer = asking_;   // a question asked while another is answered: that one's state kept
    asking_ = &a;
    Note m;
    m.receiver = agentId(Kind::Answer, 0);
    answering_.deliver(answerProgram(), {m});
    asking_ = outer;
    return std::move(a.out);
  }
  static const Program& answerProgram() {
    static const Program p = [] {
      Program x;
      x.code = {{OP_NAMES, 0, 0}, {OP_SPHERE, 0, 0}};
      return x;
    }();
    return p;
  }
  // The answer agent's epoch: the op at the message, then the question on to the next op unless it was answered.
  void answerStep(const Program& prog, std::vector<Note>& in, std::vector<Note>& out) {
    for (Note& m : in) {
      if (m.pc >= prog.code.size()) continue;
      bool done = false;
      switch (prog.code[m.pc].op) {
        case OP_NAMES: namesOf(*asking_); break;
        case OP_SPHERE: onSphere(*asking_), done = true; break;
        case OP_JUDGE: judged_ = meaningOf(judging_[0], judging_[1], judging_[2]), done = true; break;
        case OP_ANSWER_STEP: steps_[prog.code[m.pc].a](prog.code[m.pc].a); break;   // the choice among the candidates
        default: throw std::runtime_error("answer agent: no such op");
      }
      if (done) continue;
      ++m.pc;
      out.push_back(std::move(m));
    }
  }
  void namesOf(Asking& a) {
    std::string& q = a.q;
    std::size_t& k = a.k;
    synstore::Answer& out = a.out;
    (void)k;
    for (const auto& words : en::sentencesOf(q))
      for (const auto& w : words) {
        const std::string l = lowered(w);
        if (l == "commasep" || en::Grammar::functionWords().count(l)) continue;
        if (!kept_.word(l) && !kept_.word(en::singular(l))) out.missing.push_back(w);   // a plural names its singular
      }
    last_.clear();
  }
  // On S^n: a question that names what the store holds nothing of is not answered (no answer can be checked against
  // that part of it); a missing word that is a verb the store relates by is no unknown concept, nor one that stands
  // for a clause's answer fed on ("the animal that chased the mouse": the clause says which).
  void onSphere(Asking& a) {
    bool fedOn = false;
    for (const en::Ask& x : en::asksOf(a.q)) fedOn = fedOn || x.read.subject.query || x.read.object.query;
    std::set<std::string> verbs;
    for (const auto& [pp, vr] : kept_.preds()) verbs.insert(vr.first);
    for (const std::string& w : fedOn ? std::vector<std::string>{} : a.out.missing) {
      const std::string l = lowered(w);
      if (!(verbs.count(l) || verbs.count(en::Grammar::here().base(l)) || verbs.count(en::singular(l)))) return;
    }
    a.out = answerOnSphere(a.q, a.k, std::move(a.out));
  }
  std::vector<synstore::Activation> ask(std::string_view query) override { return answer(query, 8).support; }

  // ---- judging an answer by meaning (the owner, 2026-11-23: compare meaning when testing the golden sets): what an
  // answer to `question` says, against what `gold` says, each read into the store's concepts. Two concepts mean the
  // same where they are one capsule, or the store's "be" or "kind" senses carry the one into the other's cap
  // (sameMeaning: adapted cap tests on S^n, never a word or a spelling). The gold's meaning: the concepts it names beyond the question's. right: every concept
  // the answer says means one of the gold's; wrong: it says one that means none of them; silent: it says nothing;
  // uncheckable: the gold names no concept the store holds. A yes / no gold: the verdict said, or none.
  struct Judgement {
    std::string meaning, said;
    std::vector<std::string> gold, answered;
  };
  // judged by the answer agent's OP_JUDGE
  Judgement judge(const std::string& question, const std::string& gold, const std::string& answer) {
    judging_ = {question, gold, answer};
    Note m;
    m.receiver = agentId(Kind::Answer, 0);
    answering_.deliver(judgeProgram(), {m});
    return std::move(judged_);
  }
  static const Program& judgeProgram() {
    static const Program p = [] {
      Program x;
      x.code = {{OP_JUDGE, 0, 0}};
      return x;
    }();
    return p;
  }
  Judgement meaningOf(const std::string& question, const std::string& gold, const std::string& answer) {
    Judgement j;
    j.said = answer;
    const bool found = answer.find_first_not_of(" \t") != std::string::npos;
    std::string g = lowered(gold);
    while (!g.empty() && std::isspace(static_cast<unsigned char>(g.back()))) g.pop_back();
    while (!g.empty() && std::isspace(static_cast<unsigned char>(g.front()))) g.erase(g.begin());
    if (g == "yes" || g == "no" || g == "maybe") {
      j.gold = {g};
      j.meaning = !found ? "silent" : lowered(answer) == g ? "right" : "wrong";
      return j;
    }
    // the words the question says: a gold concept all of whose words it says is the question's, not the answer's
    std::set<std::string> said;
    for (const auto& words : en::sentencesOf(question))
      for (const std::string& w : words) said.insert(lowered(w));
    const auto ofQuestion = [&](const std::string& phrase) {
      for (const auto& words : en::sentencesOf(phrase))
        for (const std::string& w : words)
          if (!said.count(lowered(w))) return false;
      return true;
    };
    // the gold's readings: bare (the concepts it names beyond the question), and in the question's frame -- the gold a
    // modifier of a word the question says ("carotid", asked "what artery": the carotid artery), where the store holds
    // that concept
    // a reading is concepts, each the senses one phrase was read into (a phrase's senses are alternatives: the
    // concept is meant where any of its senses is)
    using Concept_ = std::vector<std::uint64_t>;
    std::vector<std::vector<Concept_>> readings(1);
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
      for (const auto& [id, phrase] : namedPhrases(gold))
        if (!ofQuestion(phrase)) group(readings[0], byPhrase, phrase, id), want(id);
    }
    for (const std::string& kind : said) {
      if (en::Grammar::functionWords().count(kind)) continue;
      const std::string framed = g + " " + kind;
      std::vector<Concept_> framedReading;
      std::map<std::string, std::size_t> byPhrase;
      if (const auto* lines = kept_.word(kind))
        for (const WordLine& l : *lines)
          if (lowered(l.phrase) == framed && capsule(l.id)) group(framedReading, byPhrase, l.phrase, l.id), want(l.id);
      if (!framedReading.empty()) readings.push_back(std::move(framedReading));
    }
    if (std::getenv("QECGA_TRACE"))
      for (std::uint64_t id : wanted) std::fprintf(stderr, "judge: the gold means %s\n", label(id).c_str());
    if (!found) { j.meaning = wanted.empty() ? "uncheckable" : "silent"; return j; }
    // what the answer says: the concepts its words name, beyond the question's, each with its senses
    std::vector<Concept_> says;
    {
      std::map<std::string, std::size_t> byPhrase;
      for (const auto& [id, phrase] : namedPhrases(answer))
        if (!ofQuestion(phrase)) group(says, byPhrase, phrase, id), j.answered.push_back(label(id));
    }
    if (wanted.empty()) { j.meaning = "uncheckable"; return j; }
    const auto means = [&](const Concept_& a, const Concept_& w) {
      for (std::uint64_t x : a)
        for (std::uint64_t y : w)
          if (sameMeaning(x, y)) return true;
      return false;
    };
    // right where, for one of the gold's readings, every concept the answer says means one of the reading's and every
    // concept of the reading is meant by one the answer says: the whole gold, nothing more
    bool all = false;
    for (const auto& reading : readings) {
      if (reading.empty() || says.empty()) continue;
      bool both = true;
      for (const Concept_& a : says) {
        bool one = false;
        for (const Concept_& w : reading) one = one || means(a, w);
        both = both && one;
      }
      for (const Concept_& w : reading) {
        bool one = false;
        for (const Concept_& a : says) one = one || means(a, w);
        both = both && one;
      }
      all = all || both;
    }
    j.meaning = all ? "right" : "wrong";
    return j;
  }
  std::vector<std::string> name(synstore::NodeId id, std::size_t k) override {
    if (k == 0) return {};
    if (Entry* e = kept_.find(id)) return {e->cap.label};
    return {};
  }

 private:
  Kept kept_;
  std::unique_ptr<nsphere::Geometry> geo_;
  std::vector<double> walkDepth_;   // agentWalk: each fact's own sense, its cap test of its subject
  qecga::walk::Graph walkGraph_;    // agentWalk: the facts as the walk kernel's rows, both ways   // the store's points on S^n (frame points where not yet settled)
  ReasoningTrace trace_;
  std::vector<Said> last_;
  Agents answering_{1};   // the session's agents (store, answer, sense): a question, or a judgement, at a time
  std::map<std::pair<std::uint32_t, std::uint32_t>, double>* verdict_ = nullptr;   // the sense agents' verdicts, this question
  const std::function<void(std::uint32_t)>* steps_ = nullptr;                      // the answer agent's choosing steps, this question
  Asking* asking_ = nullptr;
  std::array<std::string, 3> judging_;
  Judgement judged_;

  std::string label(std::uint64_t id) {
    if (Entry* e = kept_.find(id)) return e->cap.label;
    return hex(id);
  }
  // Between questions: the store read again from its mapped base once more is held than a session keeps at once.
  void rest() {
    if (kept_.loaded() > 400000) kept_.forget(), kept_.release();
  }
  bool capsule(std::uint64_t id) { return kept_.find(id) != nullptr; }
  // ---- answering on S^n (qecga/nsphere.hpp): a question is its reads, each a verb's senses applied to a point; an
  // answer holds where a cap test does. "s v ?": each sense of v applied to s, the objects whose cap holds where it
  // lands; "? v o": the concepts the sense of (v, o) carries into o's cap; "s v o?": that cap test (and the denial's).
  // The question's own concepts answer nothing; the answers said deepest first, each by the operator that carried it.
  // How two concepts are related, on S^n: a fact's sense carrying a into b's cap, else a into some concept m's cap and
  // m's sense carrying m into b's -- each step a stated fact whose sense holds (the cap test); the way said back.
  synstore::Answer relatedOnSphere(const synaptic::Statement& rel, synstore::Answer out) {
    nsphere::Geometry& g = *geo_;
    const auto ix = [&](const synaptic::Concept& c) {
      std::set<std::uint32_t> got;
      for (std::uint64_t id : named(en::phrase(c), c.name))
        if (const auto it = g.at.find(id); it != g.at.end()) got.insert(it->second);
      return got;
    };
    const std::set<std::uint32_t> A = ix(rel.subject), B = ix(rel.object);
    const auto holds = [&](std::uint32_t s, std::uint32_t verb, std::uint32_t o) { return g.states(s, verb, o) && g.carries(verb, o, s) >= 0; };
    const auto said = [&](std::uint32_t s, std::uint32_t verb, std::uint32_t o) {
      return label(g.ids[s]) + " " + kept_.verbSaid(std::uint16_t(verb / 2), (verb & 1) ? kPi : 0.0) + " " + label(g.ids[o]);
    };
    const auto verbOf = [&](std::uint32_t verb) { return kept_.verbSaid(std::uint16_t(verb / 2), (verb & 1) ? kPi : 0.0); };
    for (std::uint32_t a : A) {
      for (std::uint32_t k : g.factsOf(a)) {
        const nsphere::Fact& f1 = g.facts[k];
        if (!holds(a, f1.verb, f1.o)) continue;
        if (B.count(f1.o)) {
          out.found = out.confident = true, out.stage = 2, out.how = "related", out.phrase = verbOf(f1.verb) + " " + label(g.ids[f1.o]);
          out.source = out.chain = said(a, f1.verb, f1.o);
          last_.push_back({g.ids[a], g.ids[f1.o], std::uint16_t(f1.verb / 2)});
          return out;
        }
      }
      for (std::uint32_t k : g.factsOf(a)) {
        const nsphere::Fact& f1 = g.facts[k];
        if (!holds(a, f1.verb, f1.o)) continue;
        for (std::uint32_t k2 : g.factsOf(f1.o)) {
          const nsphere::Fact& f2 = g.facts[k2];
          if (!B.count(f2.o) || !holds(f1.o, f2.verb, f2.o)) continue;
          out.found = out.confident = true, out.stage = 2, out.how = "related";
          out.phrase = verbOf(f1.verb) + " " + label(g.ids[f1.o]) + ", then " + verbOf(f2.verb) + " " + label(g.ids[f2.o]);
          out.source = out.chain = said(a, f1.verb, f1.o) + "; " + said(f1.o, f2.verb, f2.o);
          last_.push_back({g.ids[a], g.ids[f1.o], std::uint16_t(f1.verb / 2)}), last_.push_back({g.ids[f1.o], g.ids[f2.o], std::uint16_t(f2.verb / 2)});
          return out;
        }
      }
    }
    return out;
  }
  synstore::Answer answerOnSphere(const std::string& q, std::size_t k, synstore::Answer out) {
    nsphere::Geometry& g = *geo_;
    struct Reached { double depth; std::uint32_t i; std::uint64_t s, o; std::uint16_t p; bool denied; std::uint64_t s0 = 0; std::uint16_t p0 = 0; bool d0 = false; int read = 0;
                     std::uint32_t sv = 0, so = 0, tested = 0; };   // the sense that carried it (verb, object), the concept it tested
    std::vector<Reached> got;
    std::set<std::uint32_t> given;
    const auto indexOf = [&](std::uint64_t id) -> std::int64_t { const auto it = g.at.find(id); return it == g.at.end() ? -1 : std::int64_t(it->second); };
    const auto stated = [&](std::uint32_t s, std::uint32_t v, std::uint32_t o) { return g.states(s, v, o); };
    // the concepts a read starts from: those its known side names -- or, a clause's answer fed on ("the animal that
    // chased the mouse"), the concepts the clause's own sense carries into its cap and a fact of it states
    const auto knownOf = [&](const en::Ask& x) -> std::vector<std::uint64_t> {
      const synaptic::Concept& c = x.back ? x.read.object : x.read.subject;
      if (!c.query) return named(x.known, x.knownLemma);
      std::vector<std::uint64_t> found;
      const synaptic::Statement& in = *c.query;
      if (in.op.terms.empty() || in.op.terms[0].inner) return found;
      const auto& ti = in.op.terms[0];
      const std::uint16_t pi = kept_.pred(ti.verb, ti.role, false);
      if (!pi) return found;
      const std::uint32_t vi = nsphere::verbKey(pi, ti.denied);
      if (in.askSubject) {
        for (std::uint64_t oid : named(en::phrase(in.object), in.object.name)) {
          const std::int64_t oi = indexOf(oid);
          if (oi < 0 || !g.subjectsOf(vi, std::uint32_t(oi))) continue;
          g.eachCarried(vi, std::uint32_t(oi), [&](std::uint32_t i, double) {
            if (i != std::uint32_t(oi) && stated(i, vi, std::uint32_t(oi))) found.push_back(g.ids[i]);
          });
        }
      } else if (const auto* os = g.objectsOf(vi)) {
        for (std::uint64_t sid : named(en::phrase(in.subject), in.subject.name)) {
          const std::int64_t si = indexOf(sid);
          if (si < 0) continue;
          for (std::uint32_t o : *os)
            if (stated(std::uint32_t(si), vi, o) && g.carries(vi, o, std::uint32_t(si)) >= 0) found.push_back(g.ids[o]);
        }
      }
      std::sort(found.begin(), found.end());
      found.erase(std::unique(found.begin(), found.end()), found.end());
      return found;
    };
    // how two concepts are related ("how is penicillin related to disease"): a sense carrying the one into the other's
    // cap, or into a concept's cap from which a sense carries it into the other's -- each a stated fact, said back
    if (const auto rel = en::relationOf(q)) return relatedOnSphere(*rel, std::move(out));
    const auto asks = en::asksOf(q);
    for (const en::Ask& x : asks)
      for (std::uint64_t id : knownOf(x))
        if (indexOf(id) >= 0) given.insert(std::uint32_t(indexOf(id)));
    std::string polar;
    int readNo = 0;
    for (int pass = 0; pass < 2 && got.empty() && polar.empty(); ++pass)
      for (const en::Ask& x : asks) {
        ++readNo;
        if (x.wider != (pass == 1) || x.read.op.terms.empty() || x.read.op.terms[0].inner) continue;
        const auto& t = x.read.op.terms[0];
        const std::uint16_t p = kept_.pred(t.verb, t.role, false);
        const bool agent = x.back && t.role == "by";   // a passive's agent: read actively below, whatever "v@by" holds
        if (!p && !agent) continue;
        const std::uint32_t v = nsphere::verbKey(p, t.denied);
        for (std::uint64_t id : knownOf(x)) {
          const std::int64_t ki = indexOf(id);
          if (ki < 0) continue;
          const std::uint32_t kk = std::uint32_t(ki);
          // a passive's agent asked of ("? v@by o": what was affected by the refurbishment): what o does, read actively
          if (agent)
            if (const std::uint16_t pa = kept_.pred(t.verb, "", false))
              if (const auto* os = g.objectsOf(nsphere::verbKey(pa, t.denied))) {
                const std::uint32_t va = nsphere::verbKey(pa, t.denied);
                for (std::uint32_t o : *os)
                  if (!given.count(o))
                    if (const double d = g.carries(va, o, kk); d >= 0) got.push_back({d, o, id, g.ids[o], pa, t.denied, 0, 0, false, readNo, va, o, kk});
              }
          if (!p) continue;
          if (x.polar) {   // "s v o?": the sense of (v, o) carries s into o's cap -- yes; the denial's -- no
            for (std::uint64_t oid : named(en::phrase(x.read.object), x.read.object.name)) {
              const std::int64_t oi = indexOf(oid);
              if (oi < 0) continue;
              // the adapted sense's cap test (lifted, split: a stranger to its facts is carried by neither)
              if (g.holdsAdapted(v, std::uint32_t(oi), kk)) polar = "yes";
              else if (g.holdsAdapted(nsphere::verbKey(p, !t.denied), std::uint32_t(oi), kk)) polar = "no";
              if (!polar.empty()) got.push_back({1, std::uint32_t(oi), id, oid, p, t.denied, 0, 0, false, 0, 0, 0, 0});
            }
          } else if (!x.back) {   // "s v ?"
            if (const auto* os = g.objectsOf(v))
              for (std::uint32_t o : *os)
                if (!given.count(o))
                  if (const double d = g.carries(v, o, kk); d >= 0) got.push_back({d, o, id, g.ids[o], p, t.denied, 0, 0, false, readNo, v, o, kk});
          } else if (g.subjectsOf(v, kk)) {   // "? v o": every concept the sense carries into o's cap
            g.eachCarried(v, kk, [&](std::uint32_t i, double d) {
              if (i != kk && !given.count(i)) got.push_back({d, i, g.ids[i], id, p, t.denied, 0, 0, false, readNo, v, kk, i});
            });
          }
        }
      }
    // composition: where no one sense answers "s v ?", two composed -- each sense of a verb s does that carries s into
    // a cap (V1 X_s, in m's cap), then each sense of v applied to that carried point (V2 V1 X_s): the objects whose caps
    // hold it. The chain holds where both cap tests do; it is said back as the two facts. The step the question does
    // not name is a doing: a verb in no role (a role's object is a circumstance of the verb, not what it acts on), and
    // not "be" or "kind" (what a thing is says nothing of what it does)
    const auto doing = [&](std::uint32_t verb) {
      const auto it = kept_.preds().find(std::uint16_t(verb / 2));
      return it != kept_.preds().end() && it->second.second.empty() && it->second.first != "be" && it->second.first != "kind";
    };
    bool chained = false;
    if (got.empty() && polar.empty())
      for (const en::Ask& x : asks) {
        if (x.wider || x.polar || x.back || x.read.op.terms.empty() || x.read.op.terms[0].inner) continue;
        const auto& t = x.read.op.terms[0];
        const std::uint16_t p = kept_.pred(t.verb, t.role, false);
        if (!p) continue;
        const std::uint32_t v = nsphere::verbKey(p, t.denied);
        const auto* os = g.objectsOf(v);
        if (!os) continue;
        for (std::uint64_t id : knownOf(x)) {
          const std::int64_t ki = indexOf(id);
          if (ki < 0) continue;
          std::set<std::uint32_t> firstVerbs;   // the verbs s has facts of
          for (std::uint32_t k : g.factsOf(std::uint32_t(ki))) firstVerbs.insert(g.facts[k].verb);
          for (std::uint32_t v1 : firstVerbs)
            for (std::uint32_t m : doing(v1) ? *g.objectsOf(v1) : std::vector<std::uint32_t>{}) {
              const double d1 = g.carries(v1, m, std::uint32_t(ki));
              if (d1 < 0 || given.count(m)) continue;
              nsphere::sp::Vec P1;
              g.carries(v1, m, std::uint32_t(ki), &P1);   // V1 X_s
              for (std::uint32_t o : *os) {
                if (given.count(o) || o == m) continue;
                const double d2 = g.carriesPoint(v, o, P1);   // V2 V1 X_s, tested in o's cap
                if (d2 >= 0) got.push_back({std::min(d1, d2), o, g.ids[m], g.ids[o], p, t.denied, id, std::uint16_t(v1 / 2), (v1 & 1) != 0, 0, v, o, m}), chained = true,
                             last_.push_back({id, g.ids[m], std::uint16_t(v1 / 2)});
              }
            }
        }
      }
    // composed back: where no one sense answers "? v o", the asked sense first -- each concept m a sense of o carries
    // into o's cap (a fact "m v2 o"), then each x the sense of (v, m) carries into m's cap: V2 V1 X_x, tested in o's cap
    if (got.empty() && polar.empty())
      for (const en::Ask& x : asks) {
        if (x.wider || x.polar || !x.back || x.read.op.terms.empty() || x.read.op.terms[0].inner) continue;
        const auto& t = x.read.op.terms[0];
        const std::uint16_t p = kept_.pred(t.verb, t.role, false);
        if (!p) continue;
        const std::uint32_t v = nsphere::verbKey(p, t.denied);
        for (std::uint64_t id : knownOf(x)) {
          const std::int64_t oi = indexOf(id);
          if (oi < 0) continue;
          const std::uint32_t o = std::uint32_t(oi);
          for (std::uint32_t fk : g.factsInto(o)) {
            const nsphere::Fact& f = g.facts[fk];
            if (f.s == o || given.count(f.s) || !g.subjectsOf(v, f.s)) continue;
            const std::uint32_t m = f.s, v2 = f.verb;
            if (!doing(v2)) continue;
            g.eachCarried(v, m, [&](std::uint32_t xi, double d1) {
              if (xi == m || xi == o || given.count(xi) || !stated(xi, v, m)) return;
              nsphere::sp::Vec P1;
              g.carries(v, m, xi, &P1);   // V1 X_x
              const double d2 = g.carriesPoint(v2, o, P1);   // V2 V1 X_x, tested in o's cap
              if (d2 >= 0) got.push_back({std::min(d1, d2), xi, g.ids[m], id, std::uint16_t(v2 / 2), (v2 & 1) != 0, g.ids[xi], p, t.denied, 0, v2, o, m}), chained = true;
            });
          }
        }
      }
    // ---- the sense agents (qecga/agents.hpp, Kind::Sense): each sense that carried a candidate runs its program --
    // OP_LIFT (the base sphere, then each doubling for as long as it takes strangers away), OP_SPLIT (a basin still holding one parted
    // about its farthest subjects), OP_BASIN (the candidate's cap test in the adapted sense). A sense adapts once, on its
    // first use in the session, and keeps what it found; a candidate it no longer carries is let go.
    if (!got.empty()) {
      std::map<std::pair<std::uint32_t, std::uint32_t>, double> verdict;   // (sense agent, concept) -> depth
      auto* const outerVerdict = verdict_;   // a question asked within another's turn keeps that one's
      verdict_ = &verdict;
      static const Program adapt = [] {
        Program x;
        x.code = {{OP_LIFT, 0, 0}, {OP_SPLIT, 0, 0}, {OP_BASIN, 0, 0}};
        return x;
      }();
      std::vector<Note> each;
      std::set<std::pair<std::uint32_t, std::uint32_t>> asked;
      for (const Reached& r : got) {
        if (!g.subjectsOf(r.sv, r.so)) continue;
        const std::uint32_t ix = g.senseIndex(r.sv, r.so);
        if (!asked.insert({ix, r.tested}).second) continue;
        Note m;
        m.receiver = agentId(Kind::Sense, ix), m.of = r.tested;
        each.push_back(std::move(m));
      }
      answering_.deliver(adapt, std::move(each));
      verdict_ = outerVerdict;
      std::erase_if(got, [&](const Reached& r) {
        if (!g.subjectsOf(r.sv, r.so)) return false;
        const auto it = verdict.find({g.senseIndex(r.sv, r.so), r.tested});
        return it != verdict.end() && it->second < 0;
      });
      if (got.empty() && !polar.empty()) polar.clear();
    }
    if (got.empty()) return out;
    // ---- the answer agent's choice among what the senses reached (OP_ANSWER_STEP): the question's parts are its reads
    //   0 refine  the deepest of the first read that reaches anything stands, unless a candidate more of the question
    //             reaches (its reads strictly holding the pick's) outranks it -- among those, the deepest; none where
    //             another sense of the question's concept carries another answer exactly as deep
    //   1 own     said only where a fact of the asked relation states it (a chain: both its facts); else nothing
    //   2 one     with it, the others that same fact's subject and verb state, reached by the same reads ("eggs and
    //             sperm"): one concept's facts naming several, never what separate reads or concepts reach
    //   3 meets   what the question names beyond the reads that answered it ("what part of the eye allows light to
    //             enter": light) is what the answer must meet -- such a concept met where stated facts whose senses
    //             carry it reach it from the answer (either way, kHops at most). Said: the answers that meet every
    //             one; none where a preposition of the question opens a word the store holds nothing of
    if (polar.empty() && !got.empty()) {
      constexpr int kHops = 3;
      const auto at = [&](std::uint64_t id) { return g.at.count(id) ? g.at.at(id) : ~0u; };
      const auto own = [&](const Reached& r) {
        if (!g.states(at(r.s), nsphere::verbKey(r.p, r.denied), at(r.o))) return false;
        return !r.s0 || g.states(at(r.s0), nsphere::verbKey(r.p0, r.d0), at(r.s));
      };
      std::map<std::uint32_t, std::set<int>> support;   // each candidate: the reads that reach it
      for (const Reached& r : got) support[r.i].insert(r.read);
      std::size_t pick = got.size();
      const std::function<void(std::uint32_t)> steps[] = {
          [&](std::uint32_t) {   // refine
            int first = got.front().read;
            for (const Reached& r : got) first = std::min(first, r.read);
            for (std::size_t j = 0; j < got.size(); ++j)
              if (got[j].read == first && (pick == got.size() || got[j].depth > got[pick].depth)) pick = j;
            const auto outranks = [&](std::uint32_t x, std::uint32_t y) {
              const auto &X = support[x], &Y = support[y];
              return X.size() > Y.size() && std::includes(X.begin(), X.end(), Y.begin(), Y.end());
            };
            std::size_t b = pick;
            for (std::size_t j = 0; j < got.size(); ++j)
              if (outranks(got[j].i, got[pick].i) && (b == pick || got[j].depth > got[b].depth)) b = j;
            pick = b;
            // as deep as another sense of the question's concept carries another answer: nothing in the geometry tells
            // the two apart, so neither is said (never decided by the keys' order)
            const auto asked = [&](const Reached& r) {   // the question's concept the read started from
              return r.read > 0 && asks[std::size_t(r.read - 1) % asks.size()].back ? r.o : r.s;
            };
            for (std::size_t j = 0; j < got.size() && pick < got.size(); ++j)
              if (got[j].read == got[pick].read && asked(got[j]) != asked(got[pick]) && got[j].i != got[pick].i &&
                  qecga::sphere::sameDepth(got[j].depth, got[pick].depth) && !outranks(got[pick].i, got[j].i))
                pick = got.size();
          },
          [&](std::uint32_t) {   // own
            if (pick < got.size() && !own(got[pick])) pick = got.size();
          },
          [&](std::uint32_t) {   // one
            if (pick == got.size()) return got.clear();
            const Reached p = got[pick];
            std::erase_if(got, [&](const Reached& r) {
              if (r.i == p.i) return false;
              return !(own(r) && r.s == p.s && r.p == p.p && r.denied == p.denied && r.s0 == p.s0 && support[r.i] == support[p.i]);
            });
          },
          [&](std::uint32_t) {   // meets
            if (got.empty()) return;
            std::set<std::string> used, verbs;   // the words the answering reads use: their concepts' and verbs' forms
            // a concept the store holds only by its head ("the Norman religion": religion): its modifiers are no part
            // of what answered, so the answer must meet them -- and none can where one names nothing the store holds
            bool unheld = false;
            const auto heldAsSaid = [&](const std::string& phrase) {
              if (const auto* w = kept_.word(lowered(lastWord(phrase))))
                for (const WordLine& l : *w)
                  if (l.phrase == phrase) return true;
              return false;
            };
            const std::function<void(const synaptic::Statement&)> use = [&](const synaptic::Statement& st) {
              for (const synaptic::Concept* c : {&st.subject, &st.object}) {
                for (const auto& words : en::sentencesOf(c->name))
                  for (const std::string& w : words) used.insert(lowered(w));
                if (heldAsSaid(en::phrase(*c)))
                  for (const std::string& m : c->mods) used.insert(lowered(m));
                else
                  for (const std::string& m : c->mods)
                    if (!kept_.word(lowered(m)) && !kept_.word(en::singular(lowered(m)))) unheld = true;
                if (c->query) use(*c->query);
              }
              for (const auto& t : st.op.terms)
                if (!t.inner) verbs.insert(t.verb);
            };
            for (const Reached& r : got)
              if (r.read > 0) use(asks[std::size_t(r.read - 1) % asks.size()].read);
              else for (const en::Ask& x : asks) use(x.read);
            if (unheld) return got.clear();
            const auto spare = [&](const std::string& phrase) {   // a word of the phrase no answering read used
              for (const auto& words : en::sentencesOf(phrase))
                for (const std::string& w : words) {
                  const std::string l = lowered(w);
                  if (l == "commasep" || en::Grammar::functionWords().count(l) || used.count(l) || used.count(en::singular(l))) continue;
                  if (verbs.count(l) || verbs.count(en::Grammar::here().base(l))) continue;
                  return true;
                }
              return false;
            };
            const auto& preps = en::Grammar::prepositions();
            for (const auto& words : en::sentencesOf(q))
              for (std::size_t i = 0; i + 1 < words.size(); ++i) {
                if (std::find(preps.begin(), preps.end(), lowered(words[i])) == preps.end()) continue;
                std::size_t j = i + 1;
                while (j < words.size() && en::Grammar::functionWords().count(lowered(words[j]))) ++j;   // its determiners
                for (; j < words.size() && words[j] != "commasep" && !en::Grammar::functionWords().count(lowered(words[j])); ++j)
                  if (spare(words[j]) && !kept_.word(lowered(words[j])) && !kept_.word(en::singular(lowered(words[j])))) return got.clear();
              }
            std::set<std::uint32_t> onWay(given.begin(), given.end());
            for (const Reached& r : got)
              for (std::uint64_t id : {r.s, r.o, r.s0})
                if (id && g.at.count(id)) onWay.insert(g.at.at(id));
            std::map<std::string, std::set<std::uint32_t>> anchors;   // each phrase: the concepts (senses) it names
            for (const auto& [id, phrase] : namedPhrases(q))
              if (g.at.count(id) && !onWay.count(g.at.at(id)) && spare(phrase)) anchors[phrase].insert(g.at.at(id));
            if (anchors.empty()) return;
            std::map<std::uint32_t, std::set<std::string>> meets;   // each answer: the phrases it meets
            for (const Reached& r : got) {
              if (meets.count(r.i)) continue;
              std::set<std::uint32_t> reach{r.i};
              std::vector<std::uint32_t> front{r.i};
              for (int hop = 0; hop < kHops && !front.empty(); ++hop) {
                std::vector<std::uint32_t> next;
                for (std::uint32_t x : front) {
                  for (std::uint32_t k : g.factsOf(x))
                    if (!reach.count(g.facts[k].o) && g.carries(g.facts[k].verb, g.facts[k].o, x) >= 0) reach.insert(g.facts[k].o), next.push_back(g.facts[k].o);
                  for (std::uint32_t k : g.factsInto(x))
                    if (!reach.count(g.facts[k].s) && g.carries(g.facts[k].verb, x, g.facts[k].s) >= 0) reach.insert(g.facts[k].s), next.push_back(g.facts[k].s);
                }
                front = std::move(next);
              }
              auto& met = meets[r.i];
              for (const auto& [phrase, ids] : anchors)
                for (std::uint32_t a : ids)
                  if (reach.count(a)) met.insert(phrase);
            }
            std::set<std::string> every;
            for (const auto& [phrase, ids] : anchors) every.insert(phrase);
            std::erase_if(got, [&](const Reached& r) { return meets[r.i] != every; });
          }};
      static const Program choose = [] {
        Program x;
        for (std::uint32_t k = 0; k < 4; ++k) x.code.push_back({OP_ANSWER_STEP, k, 0});
        return x;
      }();

      const auto* const outerSteps = steps_;
      steps_ = steps;
      answering_.ask(choose, Kind::Answer);
      steps_ = outerSteps;
      if (got.empty()) return out;
    }
    if (trace_.on)   // the reasoning, as the trace says it: each sense's cap test on what it carried
      for (const Reached& r : got)
        trace_.add("OP_BASIN " + label(r.s) + " -" + kept_.verbSaid(r.p, r.denied ? kPi : 0.0) + "-> " + label(r.o) + ": " +
                        label(g.ids[r.i]) + " carried into the cap, depth " + num(r.depth));
    // deepest first; concepts equally deep said in their keys' order (the saying's order only, nothing decided by it)
    std::sort(got.begin(), got.end(), [&](const Reached& a, const Reached& b) { return a.depth != b.depth ? a.depth > b.depth : g.ids[a.i] < g.ids[b.i]; });
    std::set<std::uint32_t> said;
    out.found = true, out.confident = true, out.stage = chained ? 1 : 2, out.how = chained ? "chain" : "cap test";
    for (const Reached& r : got) {
      if (!polar.empty() || said.insert(r.i).second) {
        if (polar.empty()) out.phrase += (out.phrase.empty() ? "" : " and ") + label(g.ids[r.i]);
        std::string fact = label(r.s) + " " + kept_.verbSaid(r.p, r.denied ? kPi : 0.0) + " " + label(r.o);
        if (r.s0) fact = label(r.s0) + " " + kept_.verbSaid(r.p0, r.d0 ? kPi : 0.0) + " " + label(r.s) + "; " + fact;   // the chain, said back
        out.source += (out.source.empty() ? "" : "; ") + fact;
        if (out.support.size() < std::max<std::size_t>(k, 1)) out.support.push_back({g.ids[r.i], float(r.depth)});
        last_.push_back({r.s, r.o, r.p});
      }
      if (!polar.empty()) break;
    }
    if (!polar.empty()) out.phrase = polar;
    out.chain = out.source;
    for (const auto& words : en::sentencesOf(out.phrase))
      for (const auto& w : words) out.terms.push_back(w);
    return out;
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
  // The answer `a` means the gold `b` -- compared on S^n by the senses' cap tests, adapted by the sense agents, never by
  // spelling: one capsule; or the gold's "be"/"kind" sense carries the answer into the gold's cap; or one of the
  // answer's own "be"/"kind" facts carries it into m, whose sense then carries m into the gold's (V2 V1); or the
  // answer's "kind" sense carries the gold into the answer's cap (the gold a kind of what the answer names). A "be" from
  // b into a is not the same meaning: it says a property of b.
  bool sameMeaning(std::uint64_t a, std::uint64_t b) {
    if (a == b) return true;
    nsphere::Geometry& g = *geo_;
    if (!g.at.count(a) || !g.at.count(b)) return false;
    const std::uint16_t be = kept_.pred("be", "", false), kind = kept_.pred("kind", "", false);
    const std::uint32_t ia = g.at.at(a), ib = g.at.at(b);
    std::vector<std::uint32_t> vs;
    if (be) vs.push_back(nsphere::verbKey(be, false));
    if (kind) vs.push_back(nsphere::verbKey(kind, false));
    for (std::uint32_t v : vs)
      if (g.holdsAdapted(v, ib, ia)) return true;
    for (std::uint32_t k : g.factsOf(ia)) {
      const nsphere::Fact& f = g.facts[k];
      if (std::find(vs.begin(), vs.end(), f.verb) == vs.end() || f.o == ib) continue;
      if (!g.holdsAdapted(f.verb, f.o, ia)) continue;
      for (std::uint32_t v : vs)
        if (g.holdsAdapted(v, ib, f.o)) return true;
    }
    return kind && g.holdsAdapted(nsphere::verbKey(kind, false), ia, ib);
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
