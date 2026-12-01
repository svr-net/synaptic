// qecga/live.hpp -- the knowledge store as meaning capsules on a branch of the git store, and the live engine over it:
// text read into capsules and facts, questions answered by the agents' micro-programs, verdicts kept, earlier stores
// upgraded in place.
//
// On the branch (format "qecga-1", at c/codec):
//   q/c/<key>    a capsule's file, by its 64-bit key [Domain | Predicate | Entity] in hex: its multivector exactly (hex
//                floats: amplitude, point, orientation, link, cap), its agent and cap radius; its classes (whose facts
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
// A session reads a capsule's file the first time a question reaches it, into a working store the agents run on. A
// question is answered by its reads (synaptic's English program), in turn, the first that answers -- the reads as said,
// the verb in the roles the question did not say, the converse, the verb with no role, the verb in each role; then the
// relations composed to where it is asked; then navigation from the concepts it names -- each a micro-program:
// OP_CAP_FOCUS (what a subject does) or OP_ABDUCE_STEP (what does it to an object), and OP_INTERFERE_LOCAL. An answer's
// path is its decomposition, each hop a fact said back.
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

#include "parallel.hpp"
#include "qecga/agents.hpp"
#include "qecga/kernels.hpp"
#include "qecga/nsphere.hpp"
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
  std::set<std::uint64_t> in;   // the subjects of facts into it: each fact kept once, in its subject; this the way back
};
// ---- a multivector written compactly and exactly: '@', the blades it holds (a 32-bit mask in hex), ':', and their
// values -- the doubles' own eight bytes each, little-endian, in base64 -- only the blades that are not zero
inline std::string packedOf(const MV& m) {
  static const char* k64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::uint32_t mask = 0;
  std::string bytes;
  for (int i = 0; i < kBlades; ++i) {
    const double x = m.c[std::size_t(i)];
    if (x == 0) continue;
    mask |= 1u << i;
    std::uint64_t u;
    std::memcpy(&u, &x, 8);
    for (int b = 0; b < 8; ++b) bytes.push_back(char((u >> (8 * b)) & 0xFF));
  }
  char h[16];
  std::snprintf(h, sizeof h, "%x", mask);
  std::string out = std::string("@") + h + ":";
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const std::uint32_t n = (std::uint32_t(std::uint8_t(bytes[i])) << 16) |
                            (i + 1 < bytes.size() ? std::uint32_t(std::uint8_t(bytes[i + 1])) << 8 : 0) |
                            (i + 2 < bytes.size() ? std::uint32_t(std::uint8_t(bytes[i + 2])) : 0);
    out += k64[(n >> 18) & 63], out += k64[(n >> 12) & 63];
    out += i + 1 < bytes.size() ? k64[(n >> 6) & 63] : '=';
    out += i + 2 < bytes.size() ? k64[n & 63] : '=';
  }
  return out;
}
// A multivector read back: the compact form ('@mask:base64'), or the earlier one (32 hex floats, space-separated).
inline bool multivectorOf(const std::string& text, MV* m) {
  *m = MV{};
  if (!text.empty() && text[0] == '@') {
    const std::size_t colon = text.find(':');
    if (colon == std::string::npos) return false;
    const std::uint32_t mask = std::uint32_t(std::stoul(text.substr(1, colon - 1), nullptr, 16));
    std::string bytes;
    std::uint32_t acc = 0;
    int bits = 0;
    for (std::size_t i = colon + 1; i < text.size(); ++i) {
      const char c = text[i];
      int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
      if (v < 0) continue;   // '=' and anything else
      acc = (acc << 6) | std::uint32_t(v), bits += 6;
      if (bits >= 8) bits -= 8, bytes.push_back(char((acc >> bits) & 0xFF));
    }
    std::size_t at = 0;
    for (int i = 0; i < kBlades; ++i) {
      if (!(mask & (1u << i))) continue;
      if (at + 8 > bytes.size()) return false;
      std::uint64_t u = 0;
      for (int b = 0; b < 8; ++b) u |= std::uint64_t(std::uint8_t(bytes[at + std::size_t(b)])) << (8 * b);
      std::memcpy(&m->c[std::size_t(i)], &u, 8);
      at += 8;
    }
    return true;
  }
  std::istringstream cs(text);
  for (double& c : m->c) {
    std::string v;
    if (!(cs >> v)) return false;
    c = std::strtod(v.c_str(), nullptr);
  }
  return true;
}
// A capsule's state, written by its free part only: its amplitude, orientation and link, and its point's direction
// (e1 e2 e3). The rest -- the point's e+ and e-, and the whole cap (grade 4) -- follow from that direction and the cap's
// radius, and are made again when it is read, as Capsule::place makes them.
inline MV freePartOf(const Capsule& c) {
  MV f = c.state - gradePart(c.state, 4);
  f.c[EP] = 0, f.c[EM] = 0;
  return f;
}
inline MV stateOfFree(const MV& f, double rho) {
  static const Space sp;
  const V3 u = unit3({f.c[E1], f.c[E2], f.c[E3]});
  MV s = f;
  s.c[E1] = 0, s.c[E2] = 0, s.c[E3] = 0;
  return s + sp.point(u) + sp.capOpns(u, rho);
}

// Keys packed: each its eight bytes, little-endian, in base64 (as packedOf writes doubles).
inline std::string base64Of(const std::string& bytes) {
  static const char* k64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const std::uint32_t n = (std::uint32_t(std::uint8_t(bytes[i])) << 16) |
                            (i + 1 < bytes.size() ? std::uint32_t(std::uint8_t(bytes[i + 1])) << 8 : 0) |
                            (i + 2 < bytes.size() ? std::uint32_t(std::uint8_t(bytes[i + 2])) : 0);
    out += k64[(n >> 18) & 63], out += k64[(n >> 12) & 63];
    out += i + 1 < bytes.size() ? k64[(n >> 6) & 63] : '=';
    out += i + 2 < bytes.size() ? k64[n & 63] : '=';
  }
  return out;
}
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
inline std::string keysPacked(const std::set<std::uint64_t>& keys) {
  std::string bytes;
  for (std::uint64_t k : keys)
    for (int b = 0; b < 8; ++b) bytes.push_back(char((k >> (8 * b)) & 0xFF));
  return base64Of(bytes);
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

// ---- shards: capsules grouped into a few large files, each owned by the capsule's virtual agent (qecga/agents.hpp:
// every capsule has one, its key mod 16, as Capsule::make gives it) -- q/s/<agent>/<bucket>, the bucket the key's mix
// mod 256: 4,096 files at most, found from a key alone. A shard is its capsules' blobs one after another, by key.
inline constexpr const char* kShardsDir = "q/s";
inline constexpr double kCapFloor = 0.005;   // a capsule's cap as it starts (Capsule::make), and the narrowest a settle draws
inline constexpr std::uint32_t kAgents = 16, kBuckets = 256;
inline std::string shardDirOf(std::uint64_t id) {
  char b[8];
  std::snprintf(b, sizeof b, "%x", unsigned(id % kAgents));
  return std::string(kShardsDir) + "/" + b;
}
inline std::string shardNameOf(std::uint64_t id) {
  char b[8];
  std::snprintf(b, sizeof b, "%02x", unsigned((mix(id) >> 56) % kBuckets));
  return b;
}
inline std::string shardOf(std::uint64_t id) { return shardDirOf(id) + "/" + shardNameOf(id); }

// ---- verbs as capsules: each verb (in a role: "kill", "discover@in") a capsule owned by its agent (its predicate mod 16),
// kept in that agent's verb shard, q/s/<agent>/v -- what it is said as, and the operator it is: its versor, as a settle
// built it from the rotors its facts say (with its angle, the program OP_BIVECTOR_EXP runs). A verb's capsule is all
// that is kept of it: no count, no source; an earlier store's predicate table (q/p) and verbs file (q/v) are read and
// moved into these.
//   qv1
//   k PRED AGENT        its predicate, its agent
//   p VERB              how it is said
//   r ROLE              the role a preposition gives it, where it has one
//   x VERSOR ANGLE      a sense's versor (packedOf) and angle, one line each, where a settle built them
inline constexpr const char* kVerbShard = "v";
// A verb's senses: the versors its facts' groups are carried by (one where one versor carries them all into their
// objects' caps; more as the facts would need wider caps). Empty where the verb was never settled.
using Senses = std::vector<MV>;
using VerbSenses = std::map<std::uint16_t, Senses>;
struct VerbCap {
  std::string verb, role;
  Senses senses;
};
inline std::string verbShardOf(std::uint16_t p) { return shardDirOf(p) + "/" + kVerbShard; }
inline std::string verbAngle(const MV& U) {
  const MV G = gradePart(U, 2);
  const double g = std::sqrt(std::max(0.0, -scalarProduct(G, G)));
  return fmt(2 * std::atan2(g, U[0]));
}
inline std::string verbBlobOf(std::uint16_t p, const VerbCap& v) {
  std::string s = "qv1\nk " + std::to_string(p) + " " + std::to_string(p % kAgents) + "\np " + v.verb + "\n";
  if (!v.role.empty()) s += "r " + v.role + "\n";
  for (const MV& U : v.senses) s += "x " + packedOf(U) + " " + verbAngle(U) + "\n";
  return s;
}
// Every verb's capsule, one agent's shard after another (each sorted by predicate).
inline std::map<std::string, std::string> verbShards(const std::map<std::uint16_t, VerbCap>& verbs) {
  std::map<std::string, std::string> out;
  for (std::uint32_t a = 0; a < kAgents; ++a) out[shardDirOf(a) + "/" + kVerbShard];   // every agent's, empty or not
  for (const auto& [p, v] : verbs) out[verbShardOf(p)] += verbBlobOf(p, v);
  return out;
}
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
    else if (tag == "r") (*out)[p].role = rest;
    else if (tag == "x") {
      const std::size_t e = rest.find(' ');
      MV U;
      if (multivectorOf(rest.substr(0, e), &U)) (*out)[p].senses.push_back(U);
    }
  }
}
// A shard's capsules, each read as its own blob ("qc3" opens each).
// How many capsules a shard holds: its lines that are "qc3" alone (each capsule's first line; no other line is).
inline std::size_t capsulesInShard(std::string_view text) {
  std::size_t n = text.starts_with("qc3\n") ? 1 : 0;
  for (std::size_t at = text.find("\nqc3\n"); at != std::string_view::npos; at = text.find("\nqc3\n", at + 4)) ++n;
  return n;
}
inline std::vector<std::string> blobsOfShard(std::string_view text) {
  std::vector<std::string> out;
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t next = text.find("\nqc3\n", at);
    const std::size_t end = next == std::string_view::npos ? text.size() : next + 1;
    out.emplace_back(text.substr(at, end - at));
    at = end;
  }
  return out;
}

// A number written in the shortest form that reads back to the same double (exact).
inline std::string exactOf(double x) {
  char b[40];
  const auto r = std::to_chars(b, b + sizeof b, x);
  return std::string(b, r.ptr);
}
// A capsule's blob (format 3, compact): "qc3", then a line each, tagged --
//   k KEY AGENT RHO      its key (hex), its agent, its cap's radius
//   m FREE               its state's free part, packed (packedOf): the rest is made again from it and the radius
//   p PHRASE             the phrase it names
//   h HEAD               its head, where it is not the phrase's last word
//   s SAID               how it is said, where that is not the phrase
//   c CLASS              a class it is of (hex key)
//   f PRED OBJ [POL]     a fact of it (the object's key in hex; the polarity where it is not 0)
//   r KEYS               the subjects of facts into it, their keys packed (keysPacked): the fact itself is kept once,
//                        in its subject
// Earlier stores' blobs ("qecga-capsule 1": every line spelled out, the state whole) are still read.
inline std::string blobOf(const Entry& e) {
  std::string s = "qc3\nk " + hex(e.cap.id) + " " + std::to_string(e.cap.agent) + " " + exactOf(e.cap.rho) + "\nm " +
                  packedOf(freePartOf(e.cap)) + "\np " + e.phrase + "\n";
  if (e.head != lastWord(e.phrase)) s += "h " + e.head + "\n";
  if (e.cap.label != e.phrase) s += "s " + e.cap.label + "\n";
  for (std::uint64_t k : e.classes) s += "c " + hex(k) + "\n";
  for (const auto& [p, o, pol] : e.out) s += "f " + std::to_string(p) + " " + hex(o) + (pol == 0 ? "" : " " + exactOf(pol)) + "\n";
  if (!e.in.empty()) s += "r " + keysPacked(e.in) + "\n";
  return s;
}
inline std::string shardText(const std::vector<const Entry*>& es) {
  std::string out;
  for (const Entry* e : es) out += blobOf(*e);
  return out;
}
inline bool parseBlob(const std::string& blob, Entry& e) {
  std::istringstream in(blob);
  std::string line;
  if (!std::getline(in, line)) return false;
  const bool v3 = line == "qc3";
  if (!v3 && line != "qecga-capsule 1") return false;
  MV free;
  bool byFree = false, head = false, said = false;
  while (std::getline(in, line)) {
    const std::size_t sp = line.find(' ');
    std::string kind = line.substr(0, sp);
    const std::string rest = sp == std::string::npos ? "" : line.substr(sp + 1);
    std::istringstream r(rest);
    if (v3) {   // the compact tags, read as the spelled-out ones
      static const std::map<std::string, std::string> tag = {{"p", "phrase"}, {"h", "head"}, {"s", "said"},
                                                             {"c", "class"}, {"f", "fact"}, {"i", "into"}};   // "i": format 3 before the way back was keys
      if (kind == "k") {
        std::string k, rho;
        r >> k >> e.cap.agent >> rho;
        e.cap.id = std::stoull(k, nullptr, 16), e.cap.rho = std::strtod(rho.c_str(), nullptr);
        continue;
      }
      if (kind == "m") {
        if (!multivectorOf(rest, &free)) return false;
        byFree = true;
        continue;
      }
      if (const auto t = tag.find(kind); t != tag.end()) kind = t->second;
    }
    if (kind == "key") {
      std::string k, a, rho, w;
      r >> k >> a >> e.cap.agent >> rho >> w;
      e.cap.id = std::stoull(k, nullptr, 16), e.cap.rho = std::strtod(w.c_str(), nullptr);
    } else if (kind == "state") {
      if (!multivectorOf(rest, &e.cap.state)) return false;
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
  if (byFree) e.cap.state = stateOfFree(free, e.cap.rho);
  e.cap.refresh();
  return true;
}

// Every verb's capsule a branch keeps: its agents' verb shards, else an earlier store's predicate table and verbs file
// (*old: those files, to remove once the verbs are written as capsules).
inline std::map<std::uint16_t, VerbCap> verbsOf(synstore::GitStore& git, const std::string& branch, std::vector<std::string>* old = nullptr) {
  std::map<std::uint16_t, VerbCap> out;
  std::string b, err;
  bool any = false;
  for (std::uint32_t a = 0; a < kAgents; ++a)
    if (git.readBlob(branch, shardDirOf(a) + "/" + kVerbShard, &b, &err)) verbsOfShard(b, &out), any = true;
  if (any) return out;
  if (git.readBlob(branch, kPredsPath, &b, &err)) {
    if (old) old->push_back(kPredsPath);
    std::istringstream in(b);
    for (std::string line; std::getline(in, line);) {
      const auto f = fieldsOf(line);
      if (f.size() >= 2) out[std::uint16_t(std::stoul(f[0]))].verb = f[1], out[std::uint16_t(std::stoul(f[0]))].role = f.size() > 2 ? f[2] : "";
    }
  }
  if (git.readBlob(branch, "q/v", &b, &err)) {
    if (old) old->push_back("q/v");
    std::istringstream in(b);
    for (std::string l; std::getline(in, l);) {
      const auto f = fieldsOf(l);
      if (f.size() < 2) continue;
      MV U;
      if (multivectorOf(f[1], &U)) out[std::uint16_t(std::stoul(f[0]))].senses = {U};
    }
  }
  return out;
}



// ---- the base (the owner, 2026-11-29: the store as gate programs): every capsule a settle settled, in one blob, in
// the order of its kind tree -- each concept under the kind it is most specifically of, siblings by key -- written
// compactly and exactly:
//   qb1, a token dictionary (each token of a phrase once), the keys (each eight bytes), then each concept:
//     its agent; its point (the three Euclidean components) and its cap's radius, as doubles; flags; its phrase as
//     token numbers; its parent (how many concepts before it); its kind facts as "up k levels, verb" -- the kind each
//     names is an ancestor on the tree, its program a prefix of the concept's, so no object is kept for it; its classes
//     and every other fact as references (a concept's number, or an outside key); its head and how it is said where
//     they differ from the phrase's
//   An orientation and an amplitude are not kept: Capsule::make gives them again from the key (checked exactly as it
//   is written; where they differ, the free part is kept). The way back and the word index are not kept: they are
//   built again as the base is read. Nothing counted, no source.
inline constexpr const char* kBasePath = "q/b";
namespace base {
inline void putU8(std::string& b, std::uint8_t x) { b.push_back(char(x)); }
inline void putVar(std::string& b, std::uint64_t x) { while (x >= 128) b.push_back(char((x & 127) | 128)), x >>= 7; b.push_back(char(x)); }
inline void putU64(std::string& b, std::uint64_t x) { for (int i = 0; i < 8; ++i) b.push_back(char((x >> (8 * i)) & 255)); }
inline void putF64(std::string& b, double d) { std::uint64_t x; std::memcpy(&x, &d, 8); putU64(b, x); }
inline void putStr(std::string& b, const std::string& t) { putVar(b, t.size()); b += t; }
inline void putF32(std::string& b, float f) { std::uint32_t x; std::memcpy(&x, &f, 4); for (int i = 0; i < 4; ++i) b.push_back(char((x >> (8 * i)) & 255)); }
inline float up32(double d) { float f = float(d); if (double(f) < d) f = std::nextafter(f, 1e30f); return f; }   // never below d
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
// The free part Capsule::make gives a key, with these Euclidean components: what a base keeps of a capsule.
inline MV madeFree(std::uint64_t id, std::uint32_t agent, double e1, double e2, double e3) {
  static const Space sp;
  MV f = freePartOf(Capsule::make(sp, id, "", kRho, 0, 1, agent));
  f.c[E1] = e1, f.c[E2] = e2, f.c[E3] = e3;
  return f;
}
enum : std::uint8_t { kHead = 1, kSaid = 2, kFree = 4, kRaw = 8, kOrient = 16, kKeySense = 64, kKeyWhole = 128 };
inline constexpr std::uint64_t kSenseMix = 0x9E3779B97F4A7C15ull;   // partSenses': a sense's key from its concept's
}  // namespace base

// The base of a store's capsules (each as a settle wrote it) and the verbs whose facts are kinds ("be", "kind").
inline std::string baseOf(const std::vector<Entry>& es, const std::set<std::uint16_t>& kindOps) {
  using namespace base;
  std::unordered_map<std::uint64_t, std::size_t> at;
  for (std::size_t i = 0; i < es.size(); ++i) at[es[i].cap.id] = i;
  const auto isKind = [&](const auto& f) { return std::get<2>(f) == 0 && kindOps.count(std::get<0>(f)) && at.count(std::get<1>(f)); };
  // the tree: each concept's parent the kind it is most specifically of (one that is itself of another of its kinds),
  // never a descendant of it; ties by key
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
  std::unordered_map<std::string, std::vector<std::size_t>> byPhrase;   // a sense's orientation: its concept's key's
  for (std::size_t i = 0; i < N; ++i) byPhrase[es[i].phrase].push_back(i);
  // the dictionary
  std::map<std::string, std::size_t> tok;
  std::vector<std::string> toks;
  for (const Entry& e : es)
    for (const std::string& t : tokensOf(e.phrase))
      if (tok.try_emplace(t, toks.size()).second) toks.push_back(t);
  // qb3: a point and a cap's radius as four-byte numbers (the point made unit as it is read; the radius rounded up, so
  // no point a fact carries into the cap falls out of it)
  // qb4: qb3's, and no key kept where it is made again -- a concept's from its phrase and head (keyFor), a sense's from
  // its concept's and its number (partSenses)
  std::string b = "qb4\n";
  putVar(b, toks.size());
  for (const std::string& t : toks) putStr(b, t);
  putVar(b, N);
  const auto ref = [&](std::string& out, std::uint64_t key) {   // a concept's number + 1, or 0 and its key
    if (const auto it = at.find(key); it != at.end()) putVar(out, pos[it->second] + 1);
    else putVar(out, 0), putU64(out, key);
  };
  for (std::size_t k = 0; k < N; ++k) {
    const Entry& e = es[order[k]];
    const MV free = freePartOf(e.cap);
    const std::uint32_t agent = e.cap.agent;
    std::uint8_t flags = 0;
    const MV made = madeFree(e.cap.id, agent, free.c[E1], free.c[E2], free.c[E3]);
    std::int64_t orient = -1;   // a sense parted from a concept keeps that concept's orientation: made from its key
    if (std::memcmp(made.c.data(), free.c.data(), sizeof(double) * free.c.size()) != 0) {
      for (std::size_t j : byPhrase[e.phrase]) {
        const MV other = madeFree(es[j].cap.id, agent, free.c[E1], free.c[E2], free.c[E3]);
        if (j != order[k] && std::memcmp(other.c.data(), free.c.data(), sizeof(double) * free.c.size()) == 0) { orient = std::int64_t(j); break; }
      }
      flags |= orient >= 0 ? kOrient : kFree;
    }
    if (e.head != lastWord(e.phrase)) flags |= kHead;
    if (e.cap.label != e.phrase) flags |= kSaid;
    std::string joined;
    for (const std::string& t : tokensOf(e.phrase)) joined += (joined.empty() ? "" : " ") + t;
    if (joined != e.phrase) flags |= kRaw;
    // its key: from its phrase; or a sense's, from its concept's (the one its orientation is made from) and its number
    std::uint64_t senseNo = 0, bump = 0;
    if (e.cap.id != keyFor(e.phrase, e.head)) {
      bool sense = false;
      if (orient >= 0)
        for (std::uint64_t n = 0; n < 4096 && !sense; ++n)
          for (std::uint64_t m = 0; m < 64 && !sense; ++m)
            if ((es[std::size_t(orient)].cap.id ^ (kSenseMix * (n + 1))) + m == e.cap.id) senseNo = n, bump = m, sense = true;
      flags |= sense ? kKeySense : kKeyWhole;
    }
    putU8(b, std::uint8_t(agent)), putU8(b, flags);
    if (flags & kKeySense) putVar(b, senseNo), putVar(b, bump);
    if (flags & kKeyWhole) putU64(b, e.cap.id);
    putF32(b, float(free.c[E1])), putF32(b, float(free.c[E2])), putF32(b, float(free.c[E3])), putF32(b, up32(e.cap.rho));
    if (flags & kFree) putStr(b, packedOf(free));
    if (flags & kOrient) putVar(b, pos[std::size_t(orient)]);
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
inline bool entriesOfBase(std::string_view blob, std::vector<Entry>* out);
inline std::vector<std::uint64_t> keysOfBase(std::string_view blob) {
  if (blob.substr(0, 4) == "qb4\n") {   // its keys are made again from what it keeps: read it whole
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
inline bool entriesOfBase(std::string_view blob, std::vector<Entry>* out) {
  using namespace base;
  Reader r{blob};
  const std::string_view v = blob.substr(0, 4);
  const bool f32 = v == "qb3\n" || v == "qb4\n", keyless = v == "qb4\n";
  if (!f32 && v != "qb1\n") return false;
  r.at = 4;
  std::vector<std::string> toks(std::size_t(r.var()));
  for (auto& t : toks) t = r.str();
  const std::size_t N = std::size_t(r.var());
  std::vector<std::uint64_t> keys(N, 0);
  if (!keyless)
    for (auto& k : keys) k = r.u64();
  // every record first, its references as positions; the keys then, and every reference resolved
  struct Ref { std::uint64_t pos = 0, key = 0; };   // pos: a concept's number + 1; 0: key, an outside key
  struct Rec {
    std::uint32_t agent = 0;
    std::uint8_t flags = 0;
    double e[3] = {0, 0, 0}, rho = 0;
    std::string free;
    std::int64_t orient = -1;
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
    c.agent = r.u8(), c.flags = r.u8();
    if (c.flags & kKeySense) c.senseNo = r.var(), c.bump = r.var();
    if (c.flags & kKeyWhole) keys[k] = r.u64();
    if (f32) {
      c.e[0] = r.f32(), c.e[1] = r.f32(), c.e[2] = r.f32(), c.rho = r.f32();
      const V3 u = unit3({c.e[0], c.e[1], c.e[2]});
      c.e[0] = u.x, c.e[1] = u.y, c.e[2] = u.z;
    } else {
      c.e[0] = r.f64(), c.e[1] = r.f64(), c.e[2] = r.f64(), c.rho = r.f64();
    }
    if (c.flags & kFree) c.free = r.str();
    if (c.flags & kOrient) c.orient = std::int64_t(r.var());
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
        keys[k] = (keys[std::size_t(rec[k].orient)] ^ (kSenseMix * (rec[k].senseNo + 1))) + rec[k].bump;
      }
  }
  const auto key = [&](const Ref& x) { return x.pos ? keys.at(std::size_t(x.pos - 1)) : x.key; };
  for (std::size_t k = 0; k < N; ++k) {
    Entry& e = (*out)[k];
    const Rec& c = rec[k];
    MV free = madeFree(keys[k], c.agent, c.e[0], c.e[1], c.e[2]);
    if (c.flags & kFree && !multivectorOf(c.free, &free)) return false;
    if (c.flags & kOrient) free = madeFree(keys.at(std::size_t(c.orient)), c.agent, c.e[0], c.e[1], c.e[2]);
    e.cap.id = keys[k], e.cap.agent = c.agent, e.cap.rho = c.rho;
    e.cap.state = stateOfFree(free, c.rho);
    e.cap.refresh();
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

// Every capsule a branch holds, each once: the base's, replaced by its shards' (changed since the settle that wrote the
// base) and an earlier store's one-file-per-capsule ones.
inline bool forEachCapsule(synstore::GitStore& git, const std::string& branch, const std::function<void(Entry&&)>& each,
                           std::string* err) {
  std::map<std::uint64_t, Entry> all;
  {
    std::string b;
    std::vector<Entry> es;
    if (git.readBlob(branch, kBasePath, &b, err) && entriesOfBase(b, &es))
      for (Entry& e : es) all[e.cap.id] = std::move(e);
  }
  bool ok = git.readAll(branch, kShardsDir, [&](const std::string&, std::string_view b) {
    for (const std::string& blob : blobsOfShard(b)) {
      Entry e;
      if (parseBlob(blob, e)) all[e.cap.id] = std::move(e);
    }
  }, err);
  git.readAll(branch, kCapsDir, [&](const std::string&, std::string_view b) {
    Entry e;
    if (parseBlob(std::string(b), e)) all[e.cap.id] = std::move(e);
  }, err);
  for (auto& [id, e] : all) each(std::move(e));
  return ok;
}

struct WordLine {
  std::uint64_t id;
  std::string phrase, head;
  bool base = false;   // built from the base as it was read: never written to a word file
};

// ---- the branch, read as it is reached and written as it changes

class Kept {
 public:
  Space space;

  Kept(synstore::GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)) { open(); }
  void open() {
    entries_.clear(), words_.clear(), dirty_.clear(), dirtyWords_.clear(), predsDirty_ = false, wordRead_.clear();
    loaded_.clear(), shardIds_.clear(), shardDirs_.clear(), old_.clear(), dels_.clear();
    settled_.clear();
    preds_.clear(), byKey_.clear();
    std::string err, b;
    caps_ = git_ ? git_->dir(branch_, kCapsDir, &err) : nullptr;
    wordDir_ = git_ ? git_->dir(branch_, kWordsDir, &err) : nullptr;
    loadBase();
    if (git_) {   // every verb's capsule: what it is said as, and its versor where a settle built it
      oldVerbs_.clear();
      for (auto& [p, v] : verbsOf(*git_, branch_, &oldVerbs_)) {
        preds_[p] = {v.verb, v.role}, byKey_[v.verb + "@" + v.role] = p;
        if (!v.senses.empty()) settled_[p] = v.senses;
      }
      predsDirty_ = !oldVerbs_.empty();   // an earlier store's: written as capsules with the next write
    }
  }
  // the verbs' versors a store-wide settle wrote into their capsules; null where the store was never settled
  const VerbSenses* settledVerbs() { return settled_.empty() ? nullptr : &settled_; }
  // The parts the store is kept in: its shard files, and an earlier store's capsule files (the listing alone).
  std::size_t stored() const {
    std::size_t n = caps_ ? caps_->size() : 0;
    std::string err;
    for (std::uint32_t a = 0; a < kAgents && git_; ++a) {
      char b[8];
      std::snprintf(b, sizeof b, "%x", a);
      if (const auto d = git_->dir(branch_, std::string(kShardsDir) + "/" + b, &err)) n += d->size();
    }
    return n;
  }
  std::size_t loaded() const { return entries_.size() + words_.size(); }

  Entry* find(std::uint64_t id) {
    // a capsule of the base: changed since the settle that wrote it where its shard holds it (that read first)
    if (baseIds_.count(id) && !loaded_.count(shardOf(id))) loadShard(id);
    if (const auto it = entries_.find(id); it != entries_.end()) return &it->second;
    loadShard(id);   // the whole shard its agent keeps it in, once
    if (const auto it = entries_.find(id); it != entries_.end()) return &it->second;
    std::string b;   // an earlier store: a capsule a file
    if (!caps_ || !caps_->read(hex(id), &b)) return nullptr;
    Entry e;
    if (!parseBlob(b, e)) return nullptr;
    shardIds_[shardOf(id)].insert(id), old_.insert(id);
    return &entries_.emplace(id, std::move(e)).first->second;
  }
  // The shard a key is kept in, read once: every capsule in it cached (those changed here kept as changed).
  void loadShard(std::uint64_t id) {
    const std::string path = shardOf(id);
    if (!loaded_.insert(path).second || !git_) return;
    std::string err, b;
    const std::string dir = shardDirOf(id);
    auto& d = shardDirs_[dir];
    if (!d) d = git_->dir(branch_, dir, &err);
    if (!d || !d->read(shardNameOf(id), &b)) return;
    for (const std::string& blob : blobsOfShard(b)) {
      Entry e;
      if (!parseBlob(blob, e)) continue;
      shardIds_[path].insert(e.cap.id);
      // a shard's capsule changed since the base was written: it replaces the base's (unless changed here since)
      if (baseIds_.erase(e.cap.id) && !dirty_.count(e.cap.id)) entries_[e.cap.id] = std::move(e);
      else entries_.try_emplace(e.cap.id, std::move(e));
    }
  }
  const std::vector<WordLine>* word(const std::string& w) {
    const auto it = words_.find(w);
    if (it != words_.end() && wordRead_.count(w)) return &it->second;
    wordRead_.insert(w);
    // the base's lines (built as it was read), and the word file's: concepts made since the settle that wrote it
    std::string b;
    const bool file = wordDir_ && wordDir_->read(pathOf(w), &b);
    if (!file && it == words_.end()) return nullptr;
    auto& lines = words_[w];
    std::set<std::uint64_t> have;
    for (const WordLine& l : lines) have.insert(l.id);
    std::istringstream in(b);
    for (std::string line; std::getline(in, line);) {
      const auto f = fieldsOf(line);
      if (f.size() >= 3 && !have.count(std::stoull(f[0], nullptr, 16))) lines.push_back({std::stoull(f[0], nullptr, 16), f[1], f[2]});
    }
    if (file) std::sort(lines.begin(), lines.end(), [](const WordLine& a, const WordLine& b) { return a.id < b.id; });
    return &lines;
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

  // A concept as a text names it: read, or new (its words indexed); how it is said: the phrase itself where a text
  // spells it so, else a spelling in lower case, else the first spelling in sort order.
  Entry& make(const std::string& phrase, const std::string& head, const std::string& said) {
    std::uint64_t id = keyFor(phrase, head);
    for (Entry* e; (e = find(id)) && e->phrase != phrase;) id = field::pack(field::domain(id), 0, field::entity(id) + 1);
    if (Entry* e = find(id)) {
      const std::string& candidate = said.empty() ? phrase : said;
      // the phrase itself where a text spells it so; else a spelling in lower case (as a text says it mid-sentence)
      // before one a capital starts; else the first in sort order
      const auto plain = [](const std::string& w) { return lowered(w) == w; };
      const bool better = candidate == phrase ||
                          (plain(candidate) != plain(e->cap.label) ? plain(candidate) : candidate < e->cap.label);
      if (e->cap.label != phrase && better) e->cap.label = candidate, dirty_.insert(id);
      return *e;
    }
    loadShard(id);   // its shard read before it joins it, so the shard is written whole
    Entry& e = entries_[id];
    shardIds_[shardOf(id)].insert(id);
    e.cap = Capsule::make(space, id, said.empty() ? phrase : said, kRho, 0, 1, std::uint32_t(id % 16));
    e.phrase = phrase, e.head = head.empty() ? lastWord(phrase) : head;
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
    O->in.insert(s);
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
    bool other = false;   // the way back stays while another fact of the subject into it holds
    for (const auto& [q, x, pol] : S->out) other = other || x == o;
    if (!other) O->in.erase(s);
    dirty_.insert(s), dirty_.insert(o);
    return true;
  }
  std::vector<synstore::GitStore::Put> puts() {
    std::vector<synstore::GitStore::Put> out;
    // each shard a changed capsule is kept in, written whole: every capsule of it, by key
    std::set<std::string> shards;
    for (std::uint64_t id : dirty_) {
      loadShard(id);
      shards.insert(shardOf(id)), shardIds_[shardOf(id)].insert(id);
      if (old_.count(id)) dels_.push_back(std::string(kCapsDir) + "/" + hex(id));   // moved into its shard
    }
    for (const std::string& path : shards) {
      std::vector<const Entry*> es;
      for (std::uint64_t id : shardIds_[path])
        if (const auto it = entries_.find(id); it != entries_.end()) es.push_back(&it->second);
      out.push_back({path, shardText(es)});
    }
    for (const std::string& w : dirtyWords_) {
      auto& lines = words_.at(w);
      std::sort(lines.begin(), lines.end(), [](const WordLine& a, const WordLine& b) { return a.id < b.id; });
      std::string b;
      for (const WordLine& l : lines)
        if (!l.base) b += hex(l.id) + "\t" + l.phrase + "\t" + l.head + "\n";
      if (!b.empty()) out.push_back({std::string(kWordsDir) + "/" + pathOf(w), b});
    }
    if (predsDirty_) {   // every verb's capsule, its versor kept where a settle built it
      std::map<std::uint16_t, VerbCap> vs;
      for (const auto& [p, vr] : preds_) {
        VerbCap& v = vs[p];
        v.verb = vr.first, v.role = vr.second;
        if (const auto it = settled_.find(p); it != settled_.end()) v.senses = it->second;
      }
      for (auto& [path, text] : verbShards(vs)) out.push_back({path, text});
      for (const std::string& o : oldVerbs_) dels_.push_back(o);
      oldVerbs_.clear();
    }
    dirty_.clear(), dirtyWords_.clear(), predsDirty_ = false;
    return out;
  }
  // The earlier store's capsule files moved into shards by the last puts(): to remove in the same commit.
  std::vector<std::string> dels() {
    std::vector<std::string> d;
    d.swap(dels_);
    return d;
  }
  void forget() {
    if (!dirty_.empty() || !dirtyWords_.empty()) return;
    entries_.clear(), words_.clear(), loaded_.clear(), shardIds_.clear(), shardDirs_.clear(), old_.clear(), wordRead_.clear();
    loadBase();   // the base, read again whole (it is small): only what was read since is let go
  }
  // How many capsules the base holds (0: none).
  std::size_t inBase() const { return baseSize_; }

 private:
  synstore::GitStore* git_;
  std::string branch_;
  std::unique_ptr<synstore::GitStore::Dir> caps_, wordDir_;
  std::set<std::string> loaded_;                                     // the shards read
  std::map<std::string, std::set<std::uint64_t>> shardIds_;          // each shard's capsules (read or made here)
  std::map<std::string, std::unique_ptr<synstore::GitStore::Dir>> shardDirs_;
  std::set<std::uint64_t> old_;                                      // read from an earlier store's capsule files
  std::set<std::uint64_t> baseIds_;                                  // read from the base and not replaced since
  std::set<std::string> wordRead_;                                   // words whose file was read (merged with the base's)
  std::size_t baseSize_ = 0;
  // The base, read whole: every capsule a settle wrote, the word index built from their phrases.
  void loadBase() {
    baseIds_.clear(), baseSize_ = 0;
    std::string b, err;
    if (!git_ || !git_->readBlob(branch_, kBasePath, &b, &err)) return;
    std::vector<Entry> es;
    if (!entriesOfBase(b, &es)) return;
    baseSize_ = es.size();
    for (Entry& e : es) {
      const std::uint64_t id = e.cap.id;
      for (const std::string& w : wordsOf(e.phrase)) words_[w].push_back({id, e.phrase, e.head, true});
      baseIds_.insert(id);
      entries_.emplace(id, std::move(e));
    }
    for (auto& [w, lines] : words_)   // each word's concepts by key, as the word files held them
      std::sort(lines.begin(), lines.end(), [](const WordLine& a, const WordLine& b) { return a.id < b.id; });
  }
  std::vector<std::string> dels_;
  VerbSenses settled_;
  std::vector<std::string> oldVerbs_;                                // an earlier store's q/p and q/v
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
    agents_.serve(Kind::Grammar, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>& out,
                                        std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
      for (Message& m : in) {
        const std::size_t i = std::size_t(m.b.capsule);
        en::grammar::step(prog, m, reads_[i], batch_[i]);
        if (prog.code[m.pc].op == OP_KEEP) m.receiver = agentId(Kind::Store, 0);   // its facts read: to the store agent
        out.push_back(std::move(m));
      }
    });
    agents_.serve(Kind::Store, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>& out,
                                      std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
      if (in.empty()) return;
      if (prog.code[in.front().pc].op == OP_WRITE) return write();
      std::vector<std::size_t> texts;   // every text read arrives in one epoch: kept in the texts' order
      for (const Message& m : in)
        if (m.b.capsule != kNoText) texts.push_back(std::size_t(m.b.capsule));
      std::sort(texts.begin(), texts.end());
      for (const std::size_t i : texts) keep(reads_[i].facts);
      unwritten_ += bytes_, read_ += bytes_, batch_.clear(), bytes_ = 0;
      progress(false);
      // The first batch is committed at once, so a new store is served within minutes, and the batch after the source's
      // first mark, so how far it is in is kept early; then every kWriteEvery bytes.
      if (!final_ && committed_ && (markKept_ || marks_.empty()) && unwritten_ < kWriteEvery) return;
      Message w;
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
  Store none_;
#if defined(__wasi__)
  Runtime agents_{none_, 1};
#else
  Runtime agents_{none_, std::max(1u, std::thread::hardware_concurrency())};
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
    std::vector<Message> each;
    const std::uint32_t readers = std::max<std::uint32_t>(1, std::uint32_t(std::min<std::size_t>(batch_.size(), agentsOfGrammar())));
    for (std::size_t i = 0; i < batch_.size(); ++i) {
      Message m;
      m.receiver = agentId(Kind::Grammar, std::uint32_t(i % readers)), m.b.capsule = i;
      each.push_back(std::move(m));
    }
    if (each.empty()) {
      Message m;
      m.receiver = agentId(Kind::Store, 0), m.pc = 3, m.b.capsule = kNoText;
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
  // The store agent's OP_WRITE: the files its facts changed committed, with the source's marks.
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
  Store none;
  Runtime agents(none, 1);
  Program prog;
  prog.code = {{op, 0, 0}};
  agents.serve(Kind::Store, [&](const Program& pr, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>&,
                                std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
    for (const Message& m : in) {
      if (m.pc >= pr.code.size() || pr.code[m.pc].op != op) throw std::runtime_error("store agent: no such op");
      work();
    }
  });
  Message m;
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

inline void settleIn(std::vector<Entry>& es, VerbSenses* verbsOut, std::FILE* say = nullptr, bool place = true);
}  // namespace qecga::live
#include "qecga/answer.hpp"
namespace qecga::live {

class Session : public synstore::Session {
 public:
  Session(synstore::GitStore* git, const std::string& branch) : kept_(git && present(*git, branch) ? git : nullptr, branch) {
    answering_.serve(Kind::Answer, [this](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>& out,
                                          std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
      answerStep(prog, in, out);
    });
    work_.trace.on = std::getenv("QECGA_TRACE") != nullptr;
    // the geometry the answer walks (qecga/nsphere.hpp), built by the store agent (OP_LOAD)
    answering_.serve(Kind::Store, [this, git, branch](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Message>& in,
                                                      std::vector<Message>&, std::vector<Answer>&, ReasoningTrace&,
                                                      std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
      for (const Message& m : in) {
        if (m.pc >= prog.code.size() || prog.code[m.pc].op != OP_LOAD) throw std::runtime_error("store agent: no such op in a session");
        loadGeometry(*git, branch);
      }
    });
    if (git && present(*git, branch)) {
      Program load;
      load.code = {{OP_LOAD, 0, 0}};
      Message m;
      m.receiver = agentId(Kind::Store, 0);
      answering_.deliver(load, {m});
    }
  }
  // The store agent's OP_LOAD in a session: every capsule the store holds and every fact, in the dimension the settle
  // said (q/n; S^15 where nothing is settled yet): each point where the settle placed it, else its key's frame point
  // there -- a capsule ingested or uploaded since the settle, or a store never settled, is in the geometry at once, in
  // any dimension a sense is lifted to; the senses' adaptation where the store keeps it (a sense whose subjects have
  // changed since adapts again on its first use).
  void loadGeometry(synstore::GitStore& git, const std::string& branch) {
    std::string b, err;
    const bool settled = git.readBlob(branch, nsphere::kPointsPath, &b, &err) && nsphere::Geometry::dimsOf(b);
    geo_ = std::make_unique<nsphere::Geometry>(settled ? nsphere::Geometry::dimsOf(b) : nsphere::kDims);
    forEachCapsule(git, branch, [&](Entry&& e) {
      geo_->add(e.cap.id);
      for (const auto& [p, o, pol] : e.out) geo_->fact(e.cap.id, p, o, pol != 0);
    }, &err);
    geo_->index();
    if (settled) geo_->read(b);
    std::string a;
    if (git.readBlob(branch, nsphere::kAdaptedPath, &a, &err)) geo_->readAdapted(a);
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
  // ---- a question answered by the answer agent (qecga/agents.hpp), its program on the question in turn, each op
  // answering it or passing it on:
  //   OP_NAMES    the words it names that the store holds nothing of
  //   OP_SPHERE   on S^n, where the store holds its points: the adaptive senses' walk, the sense agents adapting
  //               (answerOnSphere) -- the answer wherever the geometry is held
  //   OP_FACTS    a question that asks what: the facts' operators (qecga/answer.hpp: the verb agents carry, the answer
  //               agent chooses), the draft checked by the concept agents' steps (OP_CAP_FOCUS, OP_INTERFERE_LOCAL)
  //   OP_EARLIER  the earlier path: the concept agents' steps forward and back, a relation's way, a yes or no
  struct Asking {
    std::string q;
    std::size_t k = 0;
    synstore::Answer out;
    const char* mode = nullptr;
    bool composedOnly = false;
  };
  synstore::Answer answerOf(std::string_view query, std::size_t k) {
    Asking a;
    a.q = std::string(query), a.k = k, a.mode = std::getenv("QECGA_ANSWER");
    rest();
    Asking* const outer = asking_;   // a question asked while another is answered: that one's state kept
    asking_ = &a;
    Message m;
    m.receiver = agentId(Kind::Answer, 0);
    answering_.deliver(answerProgram(), {m});
    asking_ = outer;
    return std::move(a.out);
  }
  static const Program& answerProgram() {
    static const Program p = [] {
      Program x;
      x.code = {{OP_NAMES, 0, 0}, {OP_SPHERE, 0, 0}, {OP_FACTS, 0, 0}, {OP_EARLIER, 0, 0}};
      return x;
    }();
    return p;
  }
  // The answer agent's epoch: the op at the message, then the question on to the next op unless it was answered.
  void answerStep(const Program& prog, std::vector<Message>& in, std::vector<Message>& out) {
    for (Message& m : in) {
      if (m.pc >= prog.code.size()) continue;
      bool done = false;
      switch (prog.code[m.pc].op) {
        case OP_NAMES: namesOf(*asking_); break;
        case OP_SPHERE: done = onSphere(*asking_); break;
        case OP_FACTS: done = byFacts(*asking_); break;
        case OP_EARLIER: earlier(*asking_), done = true; break;
        case OP_JUDGE: judged_ = meaningOf(judging_[0], judging_[1], judging_[2]), done = true; break;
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
  bool onSphere(Asking& a) {
    std::string& q = a.q;
    std::size_t& k = a.k;
    synstore::Answer& out = a.out;
    (void)k;
    // on S^n: a question that names what the store holds nothing of is not answered (no answer can be checked against
    // that part of it); a missing word that is a verb the store relates by is no unknown concept, nor one that stands
    // for a clause's answer fed on ("the animal that chased the mouse": the clause says which)
    if (geo_) {
      bool fedOn = false;
      for (const en::Ask& x : en::asksOf(q)) fedOn = fedOn || x.read.subject.query || x.read.object.query;
      std::set<std::string> verbs;
      for (const auto& [pp, vr] : kept_.preds()) verbs.insert(vr.first);
      for (const std::string& w : fedOn ? std::vector<std::string>{} : out.missing) {
        const std::string l = lowered(w);
        if (!(verbs.count(l) || verbs.count(en::Grammar::here().base(l)) || verbs.count(en::singular(l)))) return true;
      }
      out = answerOnSphere(q, k, std::move(out));
      return true;
    }
    return false;
  }
  bool byFacts(Asking& a) {
    std::string& q = a.q;
    std::size_t& k = a.k;
    synstore::Answer& out = a.out;
    (void)k;
    // a question that asks what (not yes or no, not how two concepts are related) is answered by the facts' operators:
    // the region of the store it opens (settled, or answered on the store's settled geometry), answered there
    // (qecga/answer.hpp), abstaining unless a fact of the asked relation backs the answer; where it abstains, the
    // earlier path may answer by a composition of two or more facts. QECGA_ANSWER=old: only the earlier path;
    // =fallback: the earlier path whole where the facts abstain
    const std::string how = a.mode ? a.mode : "facts";
    bool& composedOnly = a.composedOnly;
    if (how != "old" && !en::relationOf(q)) {
      // the facts answer a question that asks what: not one that asks yes or no, nor one that asks of a denial ("what
      // do antibiotics not kill") or of another clause's answer ("what chased the animal that chased the mouse") --
      // those the earlier path answers whole
      bool whole = false;
      for (const auto& x : en::asksOf(q))
        whole = whole || x.polar || (!x.read.op.terms.empty() && (x.read.op.terms[0].inner || x.read.op.terms[0].denied)) ||
                x.read.subject.query || x.read.object.query;
      // a missing word that is a verb the store relates by is no unknown concept ("border" in "what does Corvane
      // border": the relation, not a thing)
      std::set<std::string> verbs;
      for (const auto& [pp, vr] : kept_.preds()) verbs.insert(vr.first);
      bool unknown = false;
      for (const std::string& w : out.missing) {
        const std::string l = lowered(w);
        unknown = unknown || !(verbs.count(l) || verbs.count(en::Grammar::here().base(l)) || verbs.count(en::singular(l)));
      }
      if (!whole && unknown) {
        // the question names what the store holds nothing of: no answer can be checked against that part of it
        if (how == "facts") return true;
      } else if (!whole) {
        answering::Said told = answering::answerFacts(kept_, q);
        // the draft verified by the agents (speculative decoding: drafting is the hard part, checking is a cap test):
        // each fact behind the answer run as one step of the agents' micro-programs from its subject under its
        // relation (OP_CAP_FOCUS, OP_INTERFERE_LOCAL); a concept the agents do not reach is not said
        if (!told.ids.empty()) {
          std::set<std::uint64_t> confirmed;
          // a concept not yet settled (an upload, a new ingest) is not in the settled geometry the agents step in: its
          // fact is confirmed by its own operator, which carries its subject into its object's cap exactly
          const auto unsettled = [&](std::uint64_t id) {
            const Entry* e = kept_.find(id);
            if (!e) return false;
            const MV P = e->cap.point();
            return std::acos(std::clamp(dot3(unit3({P[E1], P[E2], P[E3]}), placeOf(id)), -1.0, 1.0)) < 1e-6;   // acos resolves no finer than ~1.5e-8
          };
          for (const auto& [fs, fp, fo] : told.facts) {
            bool reached = false;
            static const bool sphereCheck = std::getenv("QECGA_CHECK") && std::string(std::getenv("QECGA_CHECK")) == "sphere";
            if (sphereCheck && geo_ && geo_->at.count(fs) && geo_->at.count(fo)) {
              // on S^15: the sense agents check the draft -- the fact's sense carries its subject into its object's
              // cap, adapted (lifted, split) where its basin holds a stranger (qecga/nsphere.hpp)
              reached = geo_->holdsAdapted(nsphere::verbKey(fp, false), geo_->at.at(fo), geo_->at.at(fs));
            } else {
              for (const Answer& a : step(seedsOf({fs}), fp, false)) reached = reached || a.capsule == fo;
            }
            if (reached || unsettled(fs) || unsettled(fo)) confirmed.insert(fo), confirmed.insert(fs);
          }
          if (!confirmed.count(told.ids[0])) told = {};
          else {
            answering::Said kept;
            kept.text = label(told.ids[0]), kept.ids.push_back(told.ids[0]);
            for (std::size_t i = 1; i < told.ids.size(); ++i)
              if (confirmed.count(told.ids[i])) kept.text += " and " + label(told.ids[i]), kept.ids.push_back(told.ids[i]);
            for (const auto& f : told.facts)
              if (confirmed.count(std::get<2>(f)) && confirmed.count(std::get<0>(f))) kept.facts.push_back(f);
            told = std::move(kept);
          }
        }
        if (!told.text.empty()) {
          std::string said = told.text;
          for (char& c : said) if (c == '\t' || c == '\n') c = ' ';
          out.found = true, out.how = "cap test", out.phrase = said, out.confident = true, out.stage = 2;
          // a fan-out keeps the norm: n answers of one concept's facts each carry 1/sqrt(n) of it
          const float share = float(1 / std::sqrt(double(told.ids.size())));
          for (std::size_t i = 0; i < told.ids.size() && i < k; ++i) out.support.push_back({told.ids[i], share});
          for (const auto& [s, p, o] : told.facts) {
            out.source += (out.source.empty() ? "" : "; ") + label(s) + " " + kept_.verbSaid(p, 0) + " " + label(o);
            last_.push_back({s, o, p});
          }
          out.chain = out.source;
          for (const auto& words : en::sentencesOf(out.phrase))
            for (const auto& w : words) out.terms.push_back(w);
          return true;
        }
        if (how == "facts") composedOnly = true;   // the facts abstained: only a composition of facts may answer
      }
    }
    return false;
  }
  void earlier(Asking& a) {
    std::string& q = a.q;
    std::size_t& k = a.k;
    synstore::Answer& out = a.out;
    (void)k;
    Result r;
    if (const auto rel = en::relationOf(q)) r = related(*rel);
    else r = ask(q), backwards(r, q);
    if (r.answers.empty() && r.polar.empty()) return;
    // where the facts abstained, the earlier path answers only by a composition of two or more facts (its single facts
    // the facts-first answering has already weighed and declined)
    if (a.composedOnly && r.polar.empty() && r.facts.size() < 2) return;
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
  }
  std::vector<synstore::Activation> ask(std::string_view query) override { return answer(query, 8).support; }

  // ---- judging an answer by meaning (the owner, 2026-11-23: compare meaning when testing the golden sets): what an
  // answer to `question` says, against what `gold` says, each read into the store's concepts. Two concepts mean the same where they are one capsule, or
  // the store's "be" carries the one's point into the other's cap, either way (a cap test on a conformal mapping;
  // never a word or a spelling). The gold's meaning: the concepts it names beyond the question's. right: every concept
  // the answer says means one of the gold's; wrong: it says one that means none of them; silent: it says nothing;
  // uncheckable: the gold names no concept the store holds. A yes / no gold: the verdict said, or none.
  struct Judgement {
    std::string meaning, said;
    std::vector<std::string> gold, answered;
  };
  // judged by the answer agent's OP_JUDGE
  Judgement judge(const std::string& question, const std::string& gold, const std::string& answer) {
    judging_ = {question, gold, answer};
    Message m;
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
  struct Result {
    std::vector<Answer> answers;
    std::vector<Hop> facts;
    std::string how, chain, polar, relation;
    std::optional<synaptic::Statement> from;   // the read that answered: what of the question it took
  };
  Kept kept_;
  std::unique_ptr<nsphere::Geometry> geo_;   // S^15, where the store holds its points
  Store work_;
  std::set<std::uint64_t> full_;
  std::set<std::tuple<std::uint64_t, std::uint16_t, std::uint64_t, double>> facts_;
  std::vector<Said> last_;
  Store none_;
  Runtime answering_{none_, 1};   // the answer agent's runtime: a question, or a judgement, at a time
  Asking* asking_ = nullptr;
  std::array<std::string, 3> judging_;
  Judgement judged_;
  static constexpr std::size_t kComposedSteps = 6, kComposedHops = 2, kWidth = 4096;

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
    for (std::uint64_t s : e.in) {   // each fact into it, read from its subject, where it is kept
      if (!capsule(s)) continue;
      Entry* se = kept_.find(s);
      for (const auto& [q, o, pol] : se->out)
        if (o == id && facts_.insert({s, q, id, pol}).second) work_.fact({s, q, id, pol, 1});
    }
    auto& ks = work_.classes[id];
    for (std::uint64_t c : e.classes)
      if (std::find(ks.begin(), ks.end(), c) == ks.end() && capsule(c)) ks.push_back(c);
    return true;
  }
  // One step from seeds under p, forward or back, run by the agents: OP_CAP_FOCUS (OP_ABDUCE_STEP), OP_INTERFERE_LOCAL.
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
  // ---- answering on S^15 (qecga/nsphere.hpp): a question is its reads, each a verb's senses applied to a point; an
  // answer holds where a cap test does. "s v ?": each sense of v applied to s, the objects whose cap holds where it
  // lands; "? v o": the concepts the sense of (v, o) carries into o's cap; "s v o?": that cap test (and the denial's).
  // The question's own concepts answer nothing; the answers said deepest first, each by the operator that carried it.
  // How two concepts are related, on S^n: a fact's sense carrying a into b's cap, else a into some concept m's cap and
  // m's sense carrying m into b's -- each step a stated fact whose sense holds (the cap test); the way said back.
  synstore::Answer relatedOnSphere(const synaptic::Statement& rel, synstore::Answer out,
                                   const std::set<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>>& stated) {
    nsphere::Geometry& g = *geo_;
    const auto ix = [&](const synaptic::Concept& c) {
      std::set<std::uint32_t> got;
      for (std::uint64_t id : named(en::phrase(c), c.name))
        if (const auto it = g.at.find(id); it != g.at.end()) got.insert(it->second);
      return got;
    };
    const std::set<std::uint32_t> A = ix(rel.subject), B = ix(rel.object);
    const auto holds = [&](std::uint32_t s, std::uint32_t verb, std::uint32_t o) { return stated.count({s, verb, o}) && g.carries(verb, o, s) >= 0; };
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
    std::set<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>> stated;   // every fact, as (subject, verb, object)
    for (const nsphere::Fact& f : g.facts) stated.insert({f.s, f.verb, f.o});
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
            if (i != std::uint32_t(oi) && stated.count({i, vi, std::uint32_t(oi)})) found.push_back(g.ids[i]);
          });
        }
      } else if (const auto* os = g.objectsOf(vi)) {
        for (std::uint64_t sid : named(en::phrase(in.subject), in.subject.name)) {
          const std::int64_t si = indexOf(sid);
          if (si < 0) continue;
          for (std::uint32_t o : *os)
            if (stated.count({std::uint32_t(si), vi, o}) && g.carries(vi, o, std::uint32_t(si)) >= 0) found.push_back(g.ids[o]);
        }
      }
      std::sort(found.begin(), found.end());
      found.erase(std::unique(found.begin(), found.end()), found.end());
      return found;
    };
    // how two concepts are related ("how is penicillin related to disease"): a sense carrying the one into the other's
    // cap, or into a concept's cap from which a sense carries it into the other's -- each a stated fact, said back
    if (const auto rel = en::relationOf(q)) return relatedOnSphere(*rel, std::move(out), stated);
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
              if (g.subjectsOf(v, std::uint32_t(oi)) && g.carries(v, std::uint32_t(oi), kk) >= 0) polar = "yes";
              else if (g.subjectsOf(nsphere::verbKey(p, !t.denied), std::uint32_t(oi)) && g.carries(nsphere::verbKey(p, !t.denied), std::uint32_t(oi), kk) >= 0) polar = "no";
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
    // composition: where no one sense answers "s v ?", two composed -- each sense of any verb s has facts of that
    // carries s into a cap (V1 X_s, in m's cap), then each sense of v applied to that carried point (V2 V1 X_s): the
    // objects whose caps hold it. The chain holds where both cap tests do; it is said back as the two facts.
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
          for (const nsphere::Fact& f : g.facts)
            if (f.s == std::uint32_t(ki)) firstVerbs.insert(f.verb);
          for (std::uint32_t v1 : firstVerbs)
            for (std::uint32_t m : *g.objectsOf(v1)) {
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
          for (const nsphere::Fact& f : g.facts) {
            if (f.o != o || f.s == o || given.count(f.s) || !g.subjectsOf(v, f.s)) continue;
            const std::uint32_t m = f.s, v2 = f.verb;
            g.eachCarried(v, m, [&](std::uint32_t xi, double d1) {
              if (xi == m || xi == o || given.count(xi) || !stated.count({xi, v, m})) return;
              nsphere::sp::Vec P1;
              g.carries(v, m, xi, &P1);   // V1 X_x
              const double d2 = g.carriesPoint(v2, o, P1);   // V2 V1 X_x, tested in o's cap
              if (d2 >= 0) got.push_back({std::min(d1, d2), xi, g.ids[m], id, std::uint16_t(v2 / 2), (v2 & 1) != 0, g.ids[xi], p, t.denied, 0, v2, o, m}), chained = true;
            });
          }
        }
      }
    // ---- the sense agents (qecga/agents.hpp, Kind::Sense): each sense that carried a candidate runs its program --
    // OP_LIFT (the lowest of S^15, S^31, S^63 whose basin holds no stranger), OP_SPLIT (a basin still holding one parted
    // about its farthest subjects), OP_BASIN (the candidate's cap test in the adapted sense). A sense adapts once, on its
    // first use in the session, and keeps what it found; a candidate it no longer carries is let go.
    if (!got.empty() && !(std::getenv("QECGA_ADAPT") && std::string(std::getenv("QECGA_ADAPT")) == "0")) {
      std::map<std::pair<std::uint32_t, std::uint32_t>, double> verdict;   // (sense agent, concept) -> depth
      Store none;
      Runtime senses(none, 1);   // one thread: the senses' adapted geometry is shared, kept as each agent finds it
      senses.serve(Kind::Sense, [&](const Program& prog, std::uint32_t, std::uint32_t id, std::vector<Message>& in, std::vector<Message>& outMsgs,
                                    std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
        const auto [sv, so] = g.senseOf(qecga::indexOf(id));   // the agent's own index (not the concepts' lookup above)
        for (Message& m : in) {
          if (m.pc >= prog.code.size()) continue;
          switch (prog.code[m.pc].op) {
            case OP_LIFT: g.lift(sv, so); break;
            case OP_SPLIT: g.splitDown(sv, so); break;
            case OP_BASIN: verdict[{qecga::indexOf(id), std::uint32_t(m.b.capsule)}] = g.adaptedDepth(sv, so, std::uint32_t(m.b.capsule)); break;
            default: throw std::runtime_error("sense agent: no such op");
          }
          ++m.pc;
          outMsgs.push_back(std::move(m));
        }
      });
      Program adapt;
      adapt.code = {{OP_LIFT, 0, 0}, {OP_SPLIT, 0, 0}, {OP_BASIN, 0, 0}};
      std::vector<Message> each;
      std::set<std::pair<std::uint32_t, std::uint32_t>> asked;
      for (const Reached& r : got) {
        if (!g.subjectsOf(r.sv, r.so)) continue;
        const std::uint32_t ix = g.senseIndex(r.sv, r.so);
        if (!asked.insert({ix, r.tested}).second) continue;
        Message m;
        m.receiver = agentId(Kind::Sense, ix), m.b.capsule = r.tested;
        each.push_back(std::move(m));
      }
      senses.deliver(adapt, std::move(each));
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
    //             reaches (its reads strictly holding the pick's) outranks it -- among those, the deepest
    //   1 own     said only where a fact of the asked relation states it (a chain: both its facts); else nothing
    //   2 one     with it, the others that same fact's subject and verb state, reached by the same reads ("eggs and
    //             sperm"): one concept's facts naming several, never what separate reads or concepts reach
    if (polar.empty() && !got.empty()) {
      std::set<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>> facts;
      for (const nsphere::Fact& f : g.facts) facts.insert({f.s, f.verb, f.o});
      const auto at = [&](std::uint64_t id) { return g.at.count(id) ? g.at.at(id) : ~0u; };
      const auto stated = [&](const Reached& r) {
        if (!facts.count({at(r.s), nsphere::verbKey(r.p, r.denied), at(r.o)})) return false;
        return !r.s0 || facts.count({at(r.s0), nsphere::verbKey(r.p0, r.d0), at(r.s)}) != 0;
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
          },
          [&](std::uint32_t) {   // own
            if (pick < got.size() && !stated(got[pick])) pick = got.size();
          },
          [&](std::uint32_t) {   // one
            if (pick == got.size()) return got.clear();
            const Reached p = got[pick];
            std::erase_if(got, [&](const Reached& r) {
              if (r.i == p.i) return false;
              return !(stated(r) && r.s == p.s && r.p == p.p && r.denied == p.denied && r.s0 == p.s0 && support[r.i] == support[p.i]);
            });
          }};
      Store none;
      Runtime choosing(none, 1);
      Program choose;
      for (std::uint32_t k = 0; k < 3; ++k) choose.code.push_back({OP_ANSWER_STEP, k, 0});
      choosing.serve(Kind::Answer, [&](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>& outMsgs,
                                       std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
        for (Message& m : in) {
          if (m.pc >= prog.code.size()) continue;
          if (prog.code[m.pc].op != OP_ANSWER_STEP) throw std::runtime_error("answer agent: no such op");
          steps[prog.code[m.pc].a](prog.code[m.pc].a);
          ++m.pc;
          outMsgs.push_back(std::move(m));
        }
      });
      Message m;
      m.receiver = agentId(Kind::Answer, 0);
      choosing.deliver(choose, {m});
      if (got.empty()) return out;
    }
    if (work_.trace.on)   // the reasoning, as the trace says it: each sense's cap test on what it carried
      for (const Reached& r : got)
        work_.trace.add("OP_BASIN " + label(r.s) + " -" + kept_.verbSaid(r.p, r.denied ? kPi : 0.0) + "-> " + label(r.o) + ": " +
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
    if (std::getenv("QECGA_TRACE")) {
      std::string held;
      for (std::uint64_t i : starts) held += (held.empty() ? "" : ", ") + label(i);
      std::fprintf(stderr, "read: %s %s%s from '%s': %s\n", x.back ? "? " : "", verb.c_str(), role.empty() ? "" : ("@" + role).c_str(), x.known.c_str(), held.empty() ? "(no capsule)" : held.c_str());
    }
    if (starts.empty()) return std::nullopt;
    const double want = denied ? kPi : 0.0;
    Result r;
    r.from = x.read;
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
      // Not carried is not denied: "no" only where the store carries the denial (the test above, at phase pi); a relation
      // that carries the start elsewhere says nothing of the tested.
      return std::nullopt;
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
    // no fact under the verb carries it: a verb chained with itself carries its meaning only where the verb is
    // transitive, which no fact says -- not answered here (composition, below, may)
    return std::nullopt;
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
    // one relation, then the asked verb ("penicillin kills bacteria; bacteria cause infection"): a longer way runs through
    // concepts that most of the store is said of, and carries no meaning of the question
    for (std::size_t k = 0; k < kComposedHops && !front.empty(); ++k) {
      std::vector<Answer> held;
      for (const Answer& a : front)
        if (!seen.count(a.capsule) || k > 0)
          if (std::find(starts.begin(), starts.end(), a.capsule) == starts.end() && holds(a.capsule, p)) held.push_back(a);
      if (!held.empty()) {
        Result r;
        r.from = x.read;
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
    std::vector<std::uint64_t> out;
    for (const auto& [id, phrase] : namedPhrases(q)) out.push_back(id);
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
    for (auto& x : w) x = en::singular(x);   // a plural names its singular's concept, as the store writes it
    const auto& fw = en::Grammar::functionWords();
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
  // ---- answering backwards: compute's adaptive nested Monte Carlo (anmc_cga.hpp), its design here, deterministic.
  // A read takes one clause of a question; what the question says besides it (the kind asked for, a place, what it is
  // done to) are its anchors, each a capsule with its cap. Every candidate the read carried into a cap is carried back
  // by the store's inverse versors (OP_ABDUCE_STEP) and on by its versors (OP_CAP_FOCUS), one step a round, each step a
  // conformal mapping and a cap test; its value is the blend of the amplitudes with which its carried points land in
  // the anchors' caps, each anchor once at its strongest. As in anmc's rounds, only the candidates the leader has not
  // left behind go on -- their value and the amplitude still on their frontier (the most a later round can add, every
  // step carrying at most the amplitude it was given) reaching the leader's. The answer is the leader, or those it
  // cannot be told from; where no candidate lands in any anchor's cap, the clause answered another question, and
  // nothing is said. No count, no sampling: amplitudes and cap tests only.
  static constexpr std::size_t kRounds = 3, kBackWidth = 64, kCandidates = 32;
  void backwards(Result& r, const std::string& q) {
    if (r.answers.empty()) return;
    std::set<std::uint64_t> onWay;
    for (const Hop& h : r.facts) onWay.insert(h.s), onWay.insert(h.o);
    // The words the question's reads use: their concepts' (a clause's too) and their verbs' forms.
    std::set<std::string> used, verbs;
    const std::function<void(const synaptic::Statement&)> use = [&](const synaptic::Statement& st) {
      for (const synaptic::Concept* c : {&st.subject, &st.object}) {
        for (const auto& words : en::sentencesOf(c->name)) used.insert(words.begin(), words.end());
        used.insert(c->mods.begin(), c->mods.end());
        if (c->query) use(*c->query);
      }
      for (const auto& t : st.op.terms)
        if (!t.inner) verbs.insert(t.verb);
    };
    if (r.from) use(*r.from);   // the read that answered: the rest of the question is what the answer must meet
    else
      for (const synaptic::Statement& st : en::readsOf(q)) use(st);
    const auto spare = [&](const std::string& phrase) {   // a word of the phrase no read used
      for (const auto& words : en::sentencesOf(phrase))
        for (const std::string& w : words) {
          const std::string l = lowered(w);
          if (l == "commasep" || en::Grammar::functionWords().count(l) || used.count(l)) continue;
          if (verbs.count(l) || verbs.count(en::Grammar::here().base(l))) continue;
          return true;
        }
      return false;
    };
    // what a preposition of the question opens, beyond its read ("to the lungs"), naming nothing the store holds: no
    // answer can meet it (a kind the question names, "what artery", may be one the store does not hold)
    {
      const auto& preps = en::Grammar::prepositions();
      for (const auto& words : en::sentencesOf(q))
        for (std::size_t i = 0; i + 1 < words.size(); ++i) {
          if (std::find(preps.begin(), preps.end(), lowered(words[i])) == preps.end()) continue;
          std::size_t j = i + 1;
          while (j < words.size() && en::Grammar::functionWords().count(lowered(words[j]))) ++j;   // its determiners
          for (; j < words.size() && words[j] != "commasep" && !en::Grammar::functionWords().count(lowered(words[j])); ++j)
            if (spare(words[j]) && !kept_.word(lowered(words[j]))) {
              if (std::getenv("QECGA_TRACE")) std::fprintf(stderr, "backwards: '%s' names nothing held\n", words[j].c_str());
              r = Result{};
              return;
            }
        }
    }
    std::vector<std::uint64_t> asked;
    for (const auto& [n, phrase] : namedPhrases(q))
      if (!onWay.count(n) && spare(phrase)) asked.push_back(n);
    if (asked.empty()) return;   // the read took all the question says: its answer is the question's
    const std::set<std::uint64_t> anchors(asked.begin(), asked.end());
    if (std::getenv("QECGA_TRACE"))
      for (std::uint64_t n : anchors) std::fprintf(stderr, "backwards: anchor %s\n", label(n).c_str());
    // the rounds spent where the read's own amplitude is strongest: its kCandidates strongest candidates (a longer list
    // means nothing on its own), in the read's order
    if (r.answers.size() > kCandidates) {
      std::vector<std::size_t> order(r.answers.size());
      for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
      std::stable_sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return magnitude(r.answers[x].a) > magnitude(r.answers[y].a); });
      order.resize(kCandidates);
      std::sort(order.begin(), order.end());
      std::vector<Answer> answers;
      std::vector<Hop> facts;
      for (std::size_t i : order) {
        answers.push_back(r.answers[i]);
        if (i < r.facts.size() && r.how != "composed" && r.how != "chain") facts.push_back(r.facts[i]);
      }
      r.answers = std::move(answers);
      if (r.how != "composed" && r.how != "chain") r.facts = std::move(facts);
    }
    struct Candidate {
      std::vector<Answer> front;
      std::set<std::uint64_t> seen;
      std::map<std::uint64_t, double> met;   // anchor -> the strongest amplitude landing in its cap
      double value = 0, still = 0;
      bool open = true;
    };
    std::vector<Candidate> cs(r.answers.size());
    for (std::size_t i = 0; i < cs.size(); ++i) {
      const std::uint64_t id = r.answers[i].capsule;
      cs[i].front = seedsOf({id}), cs[i].seen = {id}, cs[i].still = double(anchors.size());
    }
    const auto leader = [&] {
      double lead = 0;
      for (const Candidate& c : cs) lead = std::max(lead, c.value);
      return lead;
    };
    for (std::size_t round = 0; round < kRounds; ++round) {
      const double lead = leader();
      bool any = false;
      for (Candidate& c : cs) {
        if (!c.open) continue;
        if (lead > 0 && c.value + c.still < lead * (1 - 1e-9)) { c.open = false; continue; }   // left behind
        std::vector<Answer> next;
        for (bool back : {true, false})
          for (const Answer& a : step(c.front, kAny, back)) {
            if (!c.seen.insert(a.capsule).second) continue;
            if (anchors.count(a.capsule)) {
              double& m = c.met[a.capsule];
              m = std::max(m, magnitude(a.a));
            } else {
              next.push_back(a);
            }
          }
        double top = 0;   // the width bounded: the strongest kBackWidth, each at least 1/32 of the strongest
        for (const Answer& a : next) top = std::max(top, magnitude(a.a));
        std::vector<Answer> front;
        for (const Answer& a : next)
          if (magnitude(a.a) >= top / 32) front.push_back(a);
        std::stable_sort(front.begin(), front.end(), [](const Answer& a, const Answer& b) { return magnitude(a.a) > magnitude(b.a); });
        if (front.size() > kBackWidth) front.resize(kBackWidth);
        c.front = std::move(front);
        c.value = 0;
        for (const auto& [anchor, m] : c.met) c.value += m;
        c.still = c.front.empty() ? 0 : double(anchors.size() - c.met.size()) * magnitude(c.front.front().a);
        c.open = !c.front.empty() && c.met.size() < anchors.size();
        any = any || c.open;
      }
      if (!any) break;
    }
    const double lead = leader();
    if (std::getenv("QECGA_TRACE"))
      for (std::size_t i = 0; i < cs.size(); ++i) std::fprintf(stderr, "backwards: %s value %.6g\n", label(r.answers[i].capsule).c_str(), cs[i].value);
    if (lead <= 0) {
      r = Result{};
      return;
    }
    std::vector<Answer> kept;
    std::vector<Hop> facts;
    for (std::size_t i = 0; i < cs.size(); ++i) {
      if (cs[i].value < lead * (1 - 1e-9)) continue;
      kept.push_back(r.answers[i]);
      if (i < r.facts.size() && r.how != "composed" && r.how != "chain") facts.push_back(r.facts[i]);
    }
    if (r.how == "cap test") r.facts = std::move(facts);
    r.answers = std::move(kept);
    if (r.answers.size() > 1) r = Result{};   // the rounds could not tell the leader from the others: undecided, not said
  }
  // The answer `a` means the gold `b` -- compared in qecga space, by operators alone, never by spelling: one capsule; or
  // a carried into b by its own "be" and "kind" operators, one or composed (V2 V1: "enzyme be catalyst", "smooth
  // muscle kind muscle"); or b a kind of a by "kind" operators composed (the gold names a kind of what the answer
  // names: "minor plates" for "plates"). A "be" from b into a is not the same meaning: it says a property of b
  // ("elevation be consistent"). The operators are the facts the store holds (their caps carry no decision while the
  // settled points coincide).
  static constexpr int kMeaningHops = 3;
  bool carriedBy(std::uint64_t from, std::uint64_t to, const std::set<std::uint16_t>& ops) {
    std::set<std::uint64_t> seen{from};
    std::vector<std::uint64_t> front{from};
    for (int hop = 0; hop < kMeaningHops && !front.empty(); ++hop) {
      std::vector<std::uint64_t> next;
      for (std::uint64_t x : front)
        if (const Entry* e = kept_.find(x))
          for (const auto& [p, o, pol] : e->out) {
            if (pol != 0 || !ops.count(p)) continue;
            if (o == to) return true;
            if (seen.insert(o).second) next.push_back(o);
          }
      front.swap(next);
    }
    return false;
  }
  bool sameMeaning(std::uint64_t a, std::uint64_t b) {
    if (a == b) return true;
    const std::uint16_t be = kept_.pred("be", "", false), kind = kept_.pred("kind", "", false);
    // on S^15 (where the store holds it): compared by the senses' cap tests, adapted by the sense agents -- the gold's
    // "be"/"kind" sense carries the answer into the gold's cap; or one of the answer's own "be"/"kind" facts carries it
    // into m, whose sense then carries m into the gold's (V2 V1); or the answer's "kind" sense carries the gold into the
    // answer's cap (the gold a kind of what the answer names)
    if (geo_ && geo_->at.count(a) && geo_->at.count(b)) {
      nsphere::Geometry& g = *geo_;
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
    std::set<std::uint16_t> beKind, kindOnly;
    if (be) beKind.insert(be);
    if (kind) beKind.insert(kind), kindOnly.insert(kind);
    return (!beKind.empty() && carriedBy(a, b, beKind)) || (!kindOnly.empty() && carriedBy(b, a, kindOnly));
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
    return {};   // no composition carries the question's start into a target's cap: nothing is said

  }
};

// ---- settle: every head built from what is said of it (the owner, 2026-11-24). A head is a concept's whole capsule
// multivector; until settled, its point and cap are where its key placed them -- a frame. Settling makes them meaning:
//   a verb's versor   the normalized sum of the rotors its facts say (each carrying its subject's point to its object's)
//   a head's point    pass after pass, in place, the blend of where its facts put it -- its objects carried back by its
//                     verbs' inverse versors, its subjects carried forward by theirs -- and where it is, until no point
//                     moves farther than the narrowest cap held (the owner's exception to the rule on method: settled
//                     placement); the verbs then derived again from the settled points, and the points settled again,
//                     until the verbs turn no point farther than that
//   a head's cap      the sphere its facts' carried points lie in (and its own point)
// Orientation, link and amplitude are kept. Each verb's versor is kept as a program, its plane and angle, at q/v.
// The settling of any set of heads, in memory (the whole store, or the region of it a question opens): each head's point
// and cap placed, each verb's versor into `verbsOut`.
// place = false: the verbs derived once from the points as they are, and the caps drawn -- no point moved
inline void settleIn(std::vector<Entry>& es, VerbSenses* verbsOut, std::FILE* say, bool place) {
  const Space sp;
  std::unordered_map<std::uint64_t, std::uint32_t> at;
  for (std::size_t i = 0; i < es.size(); ++i) at[es[i].cap.id] = std::uint32_t(i);
  struct F {
    std::uint32_t s, o;
    std::uint16_t p;
  };
  std::vector<F> fs;
  for (std::size_t i = 0; i < es.size(); ++i)
    for (const auto& [p, o, pol] : es[i].out)
      if (pol == 0 && at.count(o)) fs.push_back({std::uint32_t(i), at[o], p});   // a denial is its own operator
  std::vector<std::vector<std::uint32_t>> outs(es.size()), ins(es.size());
  for (std::uint32_t k = 0; k < fs.size(); ++k) outs[fs[k].s].push_back(k), ins[fs[k].o].push_back(k);
  const auto dir = [](const MV& P) {
    const V5 u = unitWeight(v5(P));
    return unit3({u.c[0], u.c[1], u.c[2]});
  };
  const auto ang = [](V3 a, V3 b) { return std::acos(std::max(-1.0, std::min(1.0, dot3(a, b)))); };
  std::vector<V3> pt(es.size());
  for (std::size_t i = 0; i < es.size(); ++i) pt[i] = dir(es[i].cap.point());
  // ---- each verb's senses (the owner, 2026-11-25: "a verb a few versors, their number adaptive as caps grow"): a
  // fact stays in the sense whose versor carries its subject into its object's bound; one no sense so carries starts a
  // sense of its own. A sense's versor is the normalized sum of the rotors its facts say. A concept's bound is half
  // the angle to the nearest other concept's point (a cap no wider than that holds no other concept), never below the
  // floor a capsule's cap starts at -- so where concepts lie close, caps stay narrow and a verb has more senses.
  // ---- a settle, run by agents (qecga/agents.hpp): the settle agent sends each round's programs; each verb agent puts
  // its own verb's facts into senses and steps their versors (OP_SENSES); each concept agent moves the points it owns
  // (OP_PLACE) and draws their caps (OP_CAP). Each writes only what it owns -- a verb's senses and its facts' places, a
  // concept's point and cap -- from what the last round left, so the agents run side by side, the run the same.
  struct SenseOf {
    MV sum, U;
    VersorMap f, b;
    Carrier c;            // the sum's action on directions, made once while the sum stays as it is
    bool fresh = false;
  };
  struct VerbStep { MV last; double size = 1; };
  // the verbs, one agent each (in predicate order): its facts (in their order), senses, versors' steps, last change
  struct VerbAgent {
    std::uint16_t p = 0;
    std::vector<std::uint32_t> facts;
    std::vector<SenseOf> senses;
    std::vector<VerbStep> steps;
    double changed = 0;
  };
  std::vector<VerbAgent> verbAgents;
  {
    std::vector<std::uint32_t> order(fs.size());
    for (std::uint32_t k = 0; k < fs.size(); ++k) order[k] = k;
    std::stable_sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return fs[a].p < fs[b].p; });
    for (const std::uint32_t k : order) {
      if (verbAgents.empty() || verbAgents.back().p != fs[k].p) verbAgents.push_back({}), verbAgents.back().p = fs[k].p;
      verbAgents.back().facts.push_back(k);
    }
  }
  std::vector<std::int32_t> sk(fs.size(), -1);   // each fact's sense (by position in its verb's senses)
  std::vector<double> bound(fs.size(), kCapFloor);
  bool split = false;   // first one versor a verb, settled as a whole; then its senses parted where caps would grow
  // each fact's bound: half the angle from its object to the nearest other object of its verb -- a verb's objects'
  // caps then overlap none of each other's points -- never below the floor a capsule's cap starts at
  const auto bounds = [&](const VerbAgent& v) {
    constexpr int G = 32;
    const auto cell = [&](V3 d) {
      const auto q = [&](double x) { return std::min(G - 1, std::max(0, int((x + 1) * 0.5 * G))); };
      return std::array<int, 3>{q(d.x), q(d.y), q(d.z)};
    };
    std::vector<std::uint32_t> objs;
    for (const std::uint32_t k : v.facts) objs.push_back(fs[k].o);
    std::sort(objs.begin(), objs.end());
    objs.erase(std::unique(objs.begin(), objs.end()), objs.end());
    const auto packed = [](int x, int y, int z) { return std::uint32_t((x * G + y) * G + z); };
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> grid;
    for (std::uint32_t o : objs) {
      const auto c = cell(pt[o]);
      grid[packed(c[0], c[1], c[2])].push_back(o);
    }
    std::unordered_map<std::uint32_t, double> near;
    for (std::uint32_t o : objs) {
      double best = kPi;
      if (objs.size() > 1) {   // one object alone has no neighbour
        const auto c = cell(pt[o]);
        const auto visit = [&](int x, int y, int z) {
          const auto it = grid.find(packed(x, y, z));
          if (it == grid.end()) return;
          for (std::uint32_t j : it->second)
            if (j != o) best = std::min(best, ang(pt[o], pt[j]));
        };
        // rings of cells outward, each only its shell (the cells r away), inside the grid: once a neighbour is met,
        // one ring more holds anything nearer
        for (int r = 0, met = -1; r <= G && (met < 0 || r <= met + 1); ++r) {
          for (int x = std::max(0, c[0] - r); x <= std::min(G - 1, c[0] + r); ++x)
            for (int y = std::max(0, c[1] - r); y <= std::min(G - 1, c[1] + r); ++y) {
              if (std::abs(x - c[0]) == r || std::abs(y - c[1]) == r) {
                for (int z = std::max(0, c[2] - r); z <= std::min(G - 1, c[2] + r); ++z) visit(x, y, z);
              } else {
                if (c[2] - r >= 0) visit(x, y, c[2] - r);
                if (r > 0 && c[2] + r < G) visit(x, y, c[2] + r);
              }
            }
          if (best < kPi && met < 0) met = r;
        }
      }
      near[o] = best;
    }
    for (const std::uint32_t k : v.facts) bound[k] = std::max(kCapFloor, near[fs[k].o] / 2);
  };
  // A verb agent's OP_SENSES: first every fact that stays -- in the sense it was in, while that sense's versor (as
  // last built) still carries it into its object's bound; then each other fact, into the first sense (as summed so
  // far) that so carries it, else a sense of its own. A sense's versor is the normalized sum of its facts' rotors,
  // stepped toward by gradient seek by conformal mapping (the owner, 2026-11-30): the step the versor D = U~ U^-1, taken
  // to a part of its angle in its own plane and composed, U <- D^s U -- the part halved where the step's bivector turns
  // against the last step's, doubled (to the whole step) where it does not.
  const auto senses = [&](VerbAgent& v) {
    if (split) bounds(v);
    std::vector<SenseOf> S;
    std::vector<std::uint32_t> rest;
    for (const std::uint32_t k : v.facts) {
      const F& f = fs[k];
      if (sk[k] >= 0 && std::size_t(sk[k]) < v.senses.size() && (!split || ang(carry(v.senses[std::size_t(sk[k])].f, pt[f.s]), pt[f.o]) <= bound[k])) {
        if (S.size() <= std::size_t(sk[k])) S.resize(std::size_t(sk[k]) + 1);
        S[std::size_t(sk[k])].sum = S[std::size_t(sk[k])].sum + sp.rotor(pt[f.s], pt[f.o], ang(pt[f.s], pt[f.o]));
        S[std::size_t(sk[k])].fresh = false;
      } else {
        sk[k] = -1, rest.push_back(k);
      }
    }
    for (const std::uint32_t k : rest) {
      const F& f = fs[k];
      std::int32_t at = -1;
      for (std::size_t j = 0; j < S.size() && at < 0; ++j) {
        SenseOf& x = S[j];
        if (!x.fresh) x.c = Carrier::of(x.sum), x.fresh = true;   // the sum examined once, not once a fact
        if (std::fabs(x.c.norm) > 1e-24 && (!split || ang(x.c(pt[f.s]), pt[f.o]) <= bound[k])) at = std::int32_t(j);
      }
      if (at < 0) at = std::int32_t(S.size()), S.push_back({});
      S[std::size_t(at)].sum = S[std::size_t(at)].sum + sp.rotor(pt[f.s], pt[f.o], ang(pt[f.s], pt[f.o]));
      S[std::size_t(at)].fresh = false;
      sk[k] = at;
    }
    // senses no fact stays in are let go, the facts' places renumbered
    std::vector<std::int32_t> renum(S.size(), -1);
    std::vector<SenseOf> kept;
    for (std::size_t j = 0; j < S.size(); ++j)
      if (std::fabs(norm2(S[j].sum)) > 1e-24) renum[j] = std::int32_t(kept.size()), kept.push_back(S[j]);
    S = std::move(kept);
    for (const std::uint32_t k : v.facts)
      if (sk[k] >= 0) sk[k] = renum[std::size_t(sk[k])];
    const bool same = v.senses.size() == S.size();
    if (!same) v.steps.assign(S.size(), {});
    for (std::size_t j = 0; j < S.size(); ++j) {
      SenseOf& x = S[j];
      const double n = std::sqrt(std::fabs(norm2(x.sum)));
      MV U = n > 1e-12 ? x.sum * (1 / n) : MV::scalar(1);
      if (same) {
        const MV old = v.senses[j].U;
        const MV D = U * inverse(old);   // the versor from the last to U
        std::pair<V3, V3> plane;
        double theta = 0;
        if (answering::planeOf(D, &plane, &theta)) {
          const MV B = gradePart(D, 2);   // the step's plane
          VerbStep& st = v.steps[j];
          if (std::fabs(norm2(st.last)) > 1e-24 && scalarProduct(B, reverse(st.last)) < 0) st.size *= 0.5;
          else st.size = std::min(1.0, st.size * 2);
          st.last = B;
          U = Space::rotor(plane.first, plane.second, theta * st.size) * old;   // D^s U
        }
      }
      x.U = U, x.f = VersorMap::of(x.U), x.b = x.f.inverse();
    }
    v.changed = 0;
    if (!same || v.senses.empty()) v.changed = 1;
    else
      for (std::size_t j = 0; j < S.size(); ++j) v.changed = std::max(v.changed, 1 - std::fabs(scalarProduct(S[j].U, reverse(v.senses[j].U))));
    v.senses = std::move(S);
  };
  // each fact's sense's maps, found once a round (the passes then read them directly)
  std::vector<std::uint32_t> verbOf(fs.size());
  for (std::uint32_t v = 0; v < verbAgents.size(); ++v)
    for (const std::uint32_t k : verbAgents[v].facts) verbOf[k] = v;
  std::vector<const VersorMap*> fwdK(fs.size()), backK(fs.size());
  const auto resolve = [&] {
    for (std::uint32_t k = 0; k < fs.size(); ++k) {
      const SenseOf& x = verbAgents[verbOf[k]].senses[std::size_t(sk[k])];
      fwdK[k] = &x.f, backK[k] = &x.b;
    }
  };
  const auto fwdOf = [&](std::uint32_t k) -> const VersorMap& { return *fwdK[k]; };
  const auto backOf = [&](std::uint32_t k) -> const VersorMap& { return *backK[k]; };
  // each concept owned by its agent (its key's): the ones with facts placed, every one's cap drawn
  std::vector<std::vector<std::uint32_t>> ofAgent(kAgents), allOf(kAgents);
  for (std::uint32_t i = 0; i < es.size(); ++i) {
    allOf[es[i].cap.agent % kAgents].push_back(i);
    if (!outs[i].empty() || !ins[i].empty()) ofAgent[es[i].cap.agent % kAgents].push_back(i);
  }
  std::vector<V3> next;
  std::vector<double> movedBy;
  // gradient seek by conformal mapping (the owner, 2026-11-30): each point is turned along its geodesic toward the
  // blend of its own frame point and where its facts put it, by a part of the way it learns -- halved where it turns
  // back on its last move, doubled (to the whole way) where it does not
  std::vector<double> stepOf(es.size(), 1.0);
  std::vector<MV> lastPlane(es.size());   // each point's last step's bivector
  // A concept agent's OP_PLACE: each point it owns moved to the blend of where its facts put it, from where every point
  // lay when the pass began; how far its farthest moved.
  const auto placeAll = [&](std::uint32_t a) {
    double far = 0;
    for (std::uint32_t i : ofAgent[a]) {
      V3 m = placeOf(es[i].cap.id);   // its own frame point, and where its facts put it (the fused kernel)
      for (std::uint32_t k : outs[i]) m = add3(m, carry(backOf(k), pt[fs[k].o]));
      for (std::uint32_t k : ins[i]) m = add3(m, carry(fwdOf(k), pt[fs[k].s]));
      if (dot3(m, m) < 1e-24) continue;
      const V3 t = unit3(m), x = pt[i];
      const double whole = ang(x, t);
      if (whole < 1e-12) continue;
      // the gradient's step: the rotor exp(-a/2 B) in the plane B of the point and where the blend puts it, its part of
      // the angle learned; applied by the sandwich (the fused 5x5 map)
      const MV whole_ = Space::rotor(x, t, whole);
      const MV B = gradePart(whole_, 2);
      if (std::fabs(norm2(lastPlane[i])) > 1e-24 && scalarProduct(B, reverse(lastPlane[i])) < 0) stepOf[i] *= 0.5;
      else stepOf[i] = std::min(1.0, stepOf[i] * 2);
      lastPlane[i] = B;
      const V3 n = carry(VersorMap::of(Space::rotor(x, t, whole * stepOf[i])), x);
      far = std::max(far, ang(n, x));
      next[i] = n;
    }
    movedBy[a] = far;
  };
  // A concept agent's OP_CAP: each head's cap the sphere its facts' carried points lie in (each by its own fact's
  // sense), and its own point -- from the floor, so a cap an earlier settle drew wide is drawn again from what its facts
  // now say.
  const auto capsOf = [&](std::uint32_t a) {
    for (const std::uint32_t i : allOf[a]) {
      double rho = kCapFloor;
      for (std::uint32_t k : ins[i]) rho = std::max(rho, ang(pt[i], carry(fwdOf(k), pt[fs[k].s])) * (1 + 1e-9) + 1e-12);
      es[i].cap.place(sp, pt[i], rho);
    }
  };
  // settled: no point moves farther than the narrowest cap held -- a smaller move carries no point across any cap's
  // rim, so no cap test, and no answer, changes (moves below it are the arithmetic's, not the meaning's)
  double still = kPi;
  for (const Entry& e : es) still = std::min(still, e.cap.rho);
  const auto sensesSaid = [&] {
    std::size_t n = 0;
    for (const VerbAgent& v : verbAgents) n += v.senses.size();
    return n;
  };
  // The settle agent's OP_SETTLE, on its inbox (the start, or every reply of the agents it last sent to): the verbs'
  // round (OP_SENSES to each verb agent) until no verb turns a point farther than the narrowest cap, first as one
  // versor a verb, then its senses parted; between rounds, passes (OP_PLACE to each concept agent) until no point moves
  // as far; then every cap drawn (OP_CAP to each concept agent).
  enum Step : std::uint32_t { kSettle = 0, kSenses = 1, kPlace = 2, kCap = 3 };
  Program settling;
  settling.code = {{OP_SETTLE, 0, 0}, {OP_SENSES, 0, 0}, {OP_PLACE, 0, 0}, {OP_CAP, 0, 0}};
  enum class Phase { Start, Senses, Place, Cap } phase = Phase::Start;
  int round = 0, pass = 0;
  const auto toAll = [&](Kind k, std::uint32_t n, std::uint32_t pc, std::vector<Message>& out, const std::vector<std::vector<std::uint32_t>>* only = nullptr) {
    for (std::uint32_t a = 0; a < n; ++a)
      if (!only || !(*only)[a].empty()) {
        Message m;
        m.receiver = agentId(k, a), m.pc = pc;
        out.push_back(std::move(m));
      }
  };
  const auto sendSenses = [&](std::vector<Message>& out) {
    ++round, phase = Phase::Senses;
    toAll(Kind::Verb, std::uint32_t(verbAgents.size()), kSenses, out);
  };
  const auto sendPass = [&](std::vector<Message>& out) {
    ++pass, phase = Phase::Place;
    next = pt, movedBy.assign(kAgents, 0.0);
    toAll(Kind::Concept, kAgents, kPlace, out, &ofAgent);
  };
  const auto sendCaps = [&](std::vector<Message>& out) {
    phase = Phase::Cap;
    toAll(Kind::Concept, kAgents, kCap, out, &allOf);
  };
  const auto settleStep = [&](std::vector<Message>& out) {
    if (phase == Phase::Start) return sendSenses(out);
    if (phase == Phase::Senses) {
      double changed = 0;
      for (const VerbAgent& v : verbAgents) changed = std::max(changed, v.changed);
      resolve();
      if (say) std::fprintf(say, "settle: round %d, %zu senses of %zu verbs, the verbs changed by %.3g\n", round, sensesSaid(), verbAgents.size(), changed);
      if (changed < 1 - std::cos(still / 2) || !place) {   // the verbs turn no point farther than the narrowest cap
        if (split) return sendCaps(out);
        split = true;   // settled as one versor a verb: now each verb's facts its caps would need wider are parted off
        return sendSenses(out);
      }
      pass = 0;
      return sendPass(out);
    }
    if (phase == Phase::Place) {
      pt.swap(next);
      double moved = 0;
      for (double x : movedBy) moved = std::max(moved, x);
      if (say && (pass & (pass - 1)) == 0) std::fprintf(say, "settle: round %d, pass %d, the farthest point moved %.3g rad\n", round, pass, moved);
      if (moved < still) return sendSenses(out);
      return sendPass(out);
    }
  };
  Store none;
#if defined(__wasi__)
  Runtime agents(none, 1, ~0u);   // one thread (a browser's WebAssembly)
#else
  Runtime agents(none, std::max(1u, std::thread::hardware_concurrency()), ~0u);
#endif
  const auto opAt = [&](const Program& prog, const Message& m, Op want, const char* who) {
    if (m.pc >= prog.code.size() || prog.code[m.pc].op != want) throw std::runtime_error(std::string(who) + ": no such op in a settle");
  };
  agents.serve(Kind::Settle, [&](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>& out,
                                 std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
    for (const Message& m : in) opAt(prog, m, OP_SETTLE, "settle agent");
    if (!in.empty()) settleStep(out);   // every reply of a round arrives in one epoch: one step on them all
  });
  const auto reply = [](std::vector<Message>& out) {
    Message m;
    m.receiver = agentId(Kind::Settle, 0), m.pc = kSettle;
    out.push_back(std::move(m));
  };
  agents.serve(Kind::Verb, [&](const Program& prog, std::uint32_t, std::uint32_t id, std::vector<Message>& in, std::vector<Message>& out,
                               std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
    for (const Message& m : in) opAt(prog, m, OP_SENSES, "verb agent"), senses(verbAgents[indexOf(id)]), reply(out);
  });
  agents.serve(Kind::Concept, [&](const Program& prog, std::uint32_t, std::uint32_t id, std::vector<Message>& in, std::vector<Message>& out,
                                  std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
    for (const Message& m : in) {
      if (m.pc < prog.code.size() && prog.code[m.pc].op == OP_PLACE) placeAll(indexOf(id)), reply(out);
      else if (m.pc < prog.code.size() && prog.code[m.pc].op == OP_CAP) capsOf(indexOf(id));
      else throw std::runtime_error("concept agent: no such op in a settle");
    }
  });
  {
    Message start;
    start.receiver = agentId(Kind::Settle, 0), start.pc = kSettle;
    agents.deliver(settling, {start});
  }
  if (say) std::fprintf(say, "settle: %zu heads, %zu facts, %zu verbs, %zu senses\n", es.size(), fs.size(), verbAgents.size(), sensesSaid());
  if (verbsOut) {
    verbsOut->clear();
    for (const VerbAgent& v : verbAgents)
      for (const SenseOf& x : v.senses) (*verbsOut)[v.p].push_back(x.U);
  }
}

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
      std::uint64_t id = cid ^ (0x9E3779B97F4A7C15ull * (k + 1));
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
// each concept's senses (OP_PART), settles the verbs' senses on S^2 by its rounds over the verb and concept agents
// (OP_SETTLE) and, where asked, the points on S^n by the sense and concept agents (OP_SPHERE); the store agent writes
// what they made (OP_WRITE).
inline bool settle(synstore::GitStore& git, const std::string& branch, std::FILE* say = stderr) {
  if (!present(git, branch)) return false;
  std::vector<Entry> es;
  std::string err;
  std::uint16_t kindOp = 0;
  std::vector<std::string> oldVerbs;
  std::map<std::uint16_t, VerbCap> verbs;
  VerbSenses verb;
  // knowledge as conformal mappings of S^n (qecga/nsphere.hpp; S^15 as it starts), its points found by the owner's
  // gradient seek; every sense of several subjects then adapted -- lifted to a higher sphere while lifting takes
  // strangers out of its basin, split where it no longer does -- and kept with the points (the owner: adaptive S^n)
  const bool sphere = true;
  nsphere::Geometry geo(nsphere::kDims);
  enum Step : std::uint32_t { kLoad, kPart, kSettle, kSphere, kWrite };
  Program prog;
  prog.code = {{OP_LOAD, 0, 0}, {OP_PART, 0, 0}, {OP_SETTLE, 0, 0}, {OP_SPHERE, 0, 0}, {OP_WRITE, 0, 0}};
  const auto send = [](std::vector<Message>& out, Kind k, std::uint32_t pc) {
    Message m;
    m.receiver = agentId(k, 0), m.pc = pc;
    out.push_back(std::move(m));
  };
  Store none;
  Runtime agents(none, 1);
  agents.serve(Kind::Store, [&](const Program& pr, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>& out,
                                std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
    for (const Message& m : in) {
      if (m.pc >= pr.code.size()) continue;
      if (pr.code[m.pc].op == OP_LOAD) {
        forEachCapsule(git, branch, [&](Entry&& e) { es.push_back(std::move(e)); }, &err);
        // in key order, whatever shard each came from: the same store settles alike however it is filed
        std::sort(es.begin(), es.end(), [](const Entry& x, const Entry& y) { return x.cap.id < y.cap.id; });
        verbs = verbsOf(git, branch, &oldVerbs);
        for (const auto& [p, v] : verbs)
          if (v.verb == "kind" && v.role.empty()) kindOp = p;
        send(out, Kind::Settle, kPart);
      } else if (pr.code[m.pc].op == OP_WRITE) {
        std::vector<synstore::GitStore::Put> puts;
        {   // every capsule into the base (in its kind tree's order); the capsule shards and the word index it replaces
            // removed -- the word index is built again from the base as it is read
          std::set<std::uint16_t> kindOps;
          for (const auto& [p, v] : verbs)
            if ((v.verb == "be" || v.verb == "kind") && v.role.empty()) kindOps.insert(p);
          puts.push_back({kBasePath, baseOf(es, kindOps)});
        }
        if (sphere) puts.push_back({nsphere::kPointsPath, geo.blob()}), puts.push_back({nsphere::kAdaptedPath, geo.adaptedBlob()});
        // each verb's capsule given the versor its facts built (as a program: OP_BIVECTOR_EXP's plane and angle); a verb
        // no fact says any more keeps none
        for (auto& [p, v] : verbs) {
          const auto it = verb.find(p);
          v.senses = it != verb.end() ? it->second : Senses{};
        }
        for (auto& [path, text] : verbShards(verbs)) puts.push_back({path, text});
        std::vector<std::string> dels = oldVerbs;
        if (!sphere)   // an earlier settle's S^n points and adaptation
          for (const char* path : {nsphere::kPointsPath, nsphere::kAdaptedPath}) {
            std::string x;
            if (git.readBlob(branch, path, &x, &err)) dels.push_back(path);
          }
        if (const auto d = git.dir(branch, kCapsDir, &err)) dels.push_back(kCapsDir);
        if (const auto d = git.dir(branch, kWordsDir, &err)) dels.push_back(kWordsDir);
        for (std::uint32_t a = 0; a < kAgents; ++a)   // each agent's capsule shards (its verb shard kept, written above)
          for (const std::string& path : git.list(branch, shardDirOf(a), &err))
            if (path.substr(path.rfind('/') + 1) != kVerbShard) dels.push_back(path);
        if (!git.commit(branch, puts, dels, "settle: heads built from what is said of them", nullptr, &err))
          throw std::runtime_error("settle: commit failed: " + err);
      } else {
        throw std::runtime_error("store agent: no such op in a settle");
      }
    }
  });
  agents.serve(Kind::Settle, [&](const Program& pr, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>& out,
                                 std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
    for (const Message& m : in) {
      if (m.pc >= pr.code.size()) continue;
      switch (pr.code[m.pc].op) {
        case OP_PART:   // a concept's senses parted first (grouped by meaning), each then settled by its own facts
          partSenses(es, kindOp, say);
          send(out, Kind::Settle, kSettle);
          break;
        case OP_SETTLE:   // the verbs' senses on S^2 as the base keeps them, no point moved there (meaning is placed on S^n)
          settleIn(es, &verb, say, false);
          send(out, Kind::Settle, kSphere);
          break;
        case OP_SPHERE:
          if (sphere) {
            for (const Entry& e : es) {
              geo.add(e.cap.id);
              for (const auto& [p, o, pol] : e.out) geo.fact(e.cap.id, p, o, pol != 0);
            }
            geo.settle(say);
            geo.adaptAll(say);
          }
          send(out, Kind::Store, kWrite);
          break;
        default: throw std::runtime_error("settle agent: no such op");
      }
    }
  });
  std::vector<Message> start;
  send(start, Kind::Store, kLoad);
  agents.deliver(prog, std::move(start));
  return true;
}

// ---- upgrade: a store of an earlier format (operators-3, -4, -5: each concept's file of facts by name) written as
// capsules in place, without reading any text again; the earlier files removed.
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
