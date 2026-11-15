// A capsule kept in the store (svr-net/store's git store) as segments, and read concept by concept.
//
// A write adds a segment: a capsule of what it said, split into parts by its facts' subjects (`g/<level>/<seq>/<width>/
// <part>`: the part a concept's facts are in is its name's hash modulo the segment's width), with an object index beside
// them (`x/...`, the same widths, by the object's name: each object concept, and the hashes of the subjects whose facts
// end at it -- where to look, not the facts again) and the definitions apart (`d/<level>/<seq>`). The store's codec is
// at `c/codec`.
//
// Segments of one level, when there are kFanIn of them, are merged into one of the next, whose width is four times
// theirs (to kMostParts): a part keeps about the same size however large the store grows. A merge goes residue by
// residue -- the parts of one residue modulo the narrowest width, merged and split anew -- and commits as it goes, each
// commit writing the merged parts of some residues and removing the parts they came from: memory holds a few parts at a
// time, and every fact is in exactly one place between any two commits. A fact said in more than one segment merged is
// kept once.
//
// Read: a concept's facts are its part in each segment (as subject) and, through each segment's object index, the parts
// of the subjects that say something of it (as object) -- a few parts a segment, never the store (Reader). Read whole,
// the segments are merged into one capsule, each fact once (read: the tools', and small stores').
//
// An earlier store (capsule-segments-1: every segment 256 parts wide, no object index, definitions and aliases in part
// 0) is read as it is and given its index by upgrade() -- in passes, each within the memory it is given.
#pragma once

#include <algorithm>
#include <cstdio>
#include <list>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "capsule/capsule.hpp"
#include "synstore/git_store.hpp"

namespace capsule {

inline constexpr const char* kCodec = "capsule-segments-2";
inline constexpr const char* kSegments1 = "capsule-segments-1";   // read; upgrade() gives it its index
inline constexpr const char* kOlder = "capsule-geometry-5";       // one blob, at kPath
inline constexpr const char* kPath = "capsule";
inline constexpr const char* kCodecPath = "c/codec";
inline constexpr std::uint32_t kParts = 256;        // a level-0 segment's parts
inline constexpr std::uint32_t kMostParts = 65536;  // the most a segment has
inline constexpr std::size_t kFanIn = 4;            // segments of a level merged into one of the next

// A name's hash (FNV-1a), the same on every machine; the part of a segment of `width` parts it is in.
inline std::uint64_t nameHash(std::string_view name) {
  std::uint64_t h = 1469598103934665603ull;
  for (const unsigned char ch : name) h = (h ^ ch) * 1099511628211ull;
  return h;
}
inline std::uint32_t partOf(std::string_view name, std::uint32_t width = kParts) { return std::uint32_t(nameHash(name) % width); }
// The parts of a segment of `level`: four times the level's below it (a merge of kFanIn), to kMostParts.
inline std::uint32_t widthAt(int level) {
  std::uint64_t w = kParts;
  for (int l = 0; l < level && w < kMostParts; ++l) w *= 4;
  return std::uint32_t(std::min<std::uint64_t>(w, kMostParts));
}

// ---- an object index part: each object concept's name and the low 32 bits of the hashes of the subjects whose facts
// end at it (sorted, each once): enough to find the subjects' parts at any width (a width divides 2^32)
using ObjectIndex = std::map<std::string, std::vector<std::uint32_t>>;
namespace detail {
inline void putNum(std::string& b, std::uint64_t v) {
  do {
    unsigned char c = v & 0x7f;
    v >>= 7;
    b.push_back(char(v ? c | 0x80 : c));
  } while (v);
}
inline bool getNum(std::string_view b, std::size_t& at, std::uint64_t& v) {
  v = 0;
  for (int shift = 0; at < b.size() && shift < 64; shift += 7) {
    const unsigned char c = static_cast<unsigned char>(b[at++]);
    v |= std::uint64_t(c & 0x7f) << shift;
    if (!(c & 0x80)) return true;
  }
  return false;
}
}  // namespace detail
inline constexpr char kIndexMagic[] = "XIDX1";
inline std::string encodeIndex(const ObjectIndex& x) {
  std::string b(kIndexMagic, 5);
  detail::putNum(b, x.size());
  for (const auto& [name, hs] : x) {
    detail::putNum(b, name.size()), b += name, detail::putNum(b, hs.size());
    std::uint32_t was = 0;
    for (const std::uint32_t h : hs) detail::putNum(b, h - was), was = h;
  }
  return b;
}
inline bool decodeIndex(std::string_view b, ObjectIndex& out) {
  out.clear();
  if (b.size() < 5 || b.substr(0, 5) != std::string_view(kIndexMagic, 5)) return false;
  std::size_t at = 5;
  std::uint64_t n = 0, len = 0, k = 0, d = 0;
  if (!detail::getNum(b, at, n)) return false;
  for (std::uint64_t i = 0; i < n; ++i) {
    if (!detail::getNum(b, at, len) || at + len > b.size()) return false;
    std::vector<std::uint32_t>& hs = out[std::string(b.substr(at, len))];
    at += len;
    if (!detail::getNum(b, at, k)) return false;
    std::uint32_t was = 0;
    for (std::uint64_t j = 0; j < k; ++j) {
      if (!detail::getNum(b, at, d)) return false;
      hs.push_back(was += std::uint32_t(d));
    }
  }
  return at == b.size();
}
inline void unite(std::vector<std::uint32_t>& into, const std::vector<std::uint32_t>& more) {
  std::vector<std::uint32_t> out;
  std::set_union(into.begin(), into.end(), more.begin(), more.end(), std::back_inserter(out));
  into.swap(out);
}

// Several capsules as one: their names and operators united, every index moved with them, each fact once, in the
// canonical order. (An older capsule's geometry is let go: it follows from the names and facts.)
inline Capsule merged(std::vector<Capsule> parts) {
  Capsule out;
  std::unordered_map<std::string, std::uint32_t> cAt, pAt;
  const auto conceptOf = [&](const std::string& n, const std::string& said) {
    const auto [it, fresh] = cAt.try_emplace(n, std::uint32_t(out.concepts.size()));
    if (fresh) out.concepts.push_back(n), out.said.push_back(said);
    else if (out.said[it->second].empty()) out.said[it->second] = said;
    return it->second;
  };
  const auto operatorOf = [&](const std::string& n) {
    const auto [it, fresh] = pAt.try_emplace(n, std::uint32_t(out.operators.size()));
    if (fresh) out.operators.push_back(n);
    return it->second;
  };
  for (Capsule& c : parts) {
    c.said.resize(c.concepts.size());
    std::vector<std::uint32_t> cTo(c.concepts.size()), pTo(c.operators.size());
    for (std::size_t i = 0; i < c.concepts.size(); ++i) cTo[i] = conceptOf(c.concepts[i], c.said[i]);
    for (std::size_t i = 0; i < c.operators.size(); ++i) pTo[i] = operatorOf(c.operators[i]);
    for (Fact f : c.facts) {
      f.s = cTo[f.s], f.o = cTo[f.o];
      for (int t = 0; t < f.n; ++t) f.turn[t].part = pTo[f.turn[t].part];
      out.facts.push_back(f);
    }
    for (const auto& [name, at] : c.aliases) out.aliases.push_back({name, cTo[at]});
    for (auto& [name, chain] : c.definitions) {
      for (Turns& t : chain)
        for (Turn& x : t) x.part = pTo[x.part];
      out.definitions.emplace(name, std::move(chain));
    }
    for (const auto& [name, part] : c.compiled) out.compiled.emplace(name, pTo[part]);
  }
  canonical(out);
  const auto same = [](const Fact& a, const Fact& b) {
    if (a.s != b.s || a.o != b.o || a.n != b.n) return false;
    for (int t = 0; t < a.n; ++t)
      if (a.turn[t].part != b.turn[t].part || a.turn[t].back != b.turn[t].back) return false;
    return true;
  };
  out.facts.erase(std::unique(out.facts.begin(), out.facts.end(), same), out.facts.end());
  out.aliases.erase(std::unique(out.aliases.begin(), out.aliases.end()), out.aliases.end());
  return out;
}

// A capsule's parts at `width`: each fact with its subject's part, each with the names and operators its facts use; a
// concept of no fact with its own; an alias with its name's part (with the concept it reads as). Definitions apart
// (definitionsOf). A part with nothing in it is empty.
inline std::vector<Capsule> split(const Capsule& c, std::uint32_t width) {
  std::vector<Capsule> parts(width);
  std::vector<std::unordered_map<std::uint32_t, std::uint32_t>> cAt(width), pAt(width);
  const auto conceptIn = [&](std::uint32_t p, std::uint32_t i) {
    const auto [it, fresh] = cAt[p].try_emplace(i, std::uint32_t(parts[p].concepts.size()));
    if (fresh) parts[p].concepts.push_back(c.concepts[i]), parts[p].said.push_back(i < c.said.size() ? c.said[i] : std::string());
    return it->second;
  };
  const auto operatorIn = [&](std::uint32_t p, std::uint32_t i) {
    const auto [it, fresh] = pAt[p].try_emplace(i, std::uint32_t(parts[p].operators.size()));
    if (fresh) parts[p].operators.push_back(c.operators[i]);
    return it->second;
  };
  std::vector<std::uint8_t> said(c.concepts.size(), 0);
  for (Fact f : c.facts) {
    const std::uint32_t p = partOf(c.concepts[f.s], width);
    said[f.s] = said[f.o] = 1;
    f.s = conceptIn(p, f.s), f.o = conceptIn(p, f.o);
    for (int t = 0; t < f.n; ++t) f.turn[t].part = operatorIn(p, f.turn[t].part);
    parts[p].facts.push_back(f);
  }
  for (std::uint32_t i = 0; i < c.concepts.size(); ++i)
    if (!said[i]) conceptIn(partOf(c.concepts[i], width), i);
  for (const auto& [name, at] : c.aliases) {
    const std::uint32_t p = partOf(name, width);
    parts[p].aliases.push_back({name, conceptIn(p, at)});
  }
  return parts;
}
// A capsule's definitions and compiled operators, with the operators they use: the part kept apart.
inline Capsule definitionsOf(const Capsule& c) {
  Capsule d;
  std::unordered_map<std::uint32_t, std::uint32_t> pAt;
  const auto operatorIn = [&](std::uint32_t i) {
    const auto [it, fresh] = pAt.try_emplace(i, std::uint32_t(d.operators.size()));
    if (fresh) d.operators.push_back(c.operators[i]);
    return it->second;
  };
  for (auto [name, chain] : c.definitions) {
    for (Turns& t : chain)
      for (Turn& x : t) x.part = operatorIn(x.part);
    d.definitions.emplace(name, std::move(chain));
  }
  for (const auto& [name, part] : c.compiled) d.compiled.emplace(name, operatorIn(part));
  return d;
}
// The object index of a part's facts at `width`: each fact's object, by its own part, with its subject's hash.
inline void indexInto(const Capsule& part, std::uint32_t width, std::vector<ObjectIndex>& out) {
  std::vector<std::uint32_t> sh(part.concepts.size());
  for (std::size_t i = 0; i < part.concepts.size(); ++i) sh[i] = std::uint32_t(nameHash(part.concepts[i]));
  for (const Fact& f : part.facts) {
    const std::string& o = part.concepts[f.o];
    auto& hs = out[partOf(o, width)][o];
    const auto at = std::lower_bound(hs.begin(), hs.end(), sh[f.s]);
    if (at == hs.end() || *at != sh[f.s]) hs.insert(at, sh[f.s]);
  }
}
inline bool emptyPart(const Capsule& p) { return p.concepts.empty() && p.operators.empty() && p.aliases.empty() && p.definitions.empty(); }

// ---- the segments on a branch

struct Segment {
  int level = 0;
  std::uint64_t seq = 0;
  std::uint32_t width = kParts;
  bool older = false;                  // capsule-segments-1: `g/<level>/<seq>/<part>`, no index, definitions in part 0
  std::vector<std::uint32_t> parts;    // the parts it has
  std::vector<std::uint32_t> indexed;  // the object index parts it has
  bool defs = false;                   // it has definitions apart
};
inline std::string segmentPath(const Segment& s, std::uint32_t part) {
  char b[80];
  if (s.older) std::snprintf(b, sizeof b, "g/%02d/%012llu/%03u", s.level, static_cast<unsigned long long>(s.seq), part);
  else std::snprintf(b, sizeof b, "g/%02d/%012llu/%05u/%05u", s.level, static_cast<unsigned long long>(s.seq), s.width, part);
  return b;
}
inline std::string indexPath(const Segment& s, std::uint32_t part) {
  char b[80];
  std::snprintf(b, sizeof b, "x/%02d/%012llu/%05u/%05u", s.level, static_cast<unsigned long long>(s.seq), s.width, part);
  return b;
}
inline std::string defsPath(const Segment& s) {
  char b[64];
  std::snprintf(b, sizeof b, "d/%02d/%012llu", s.level, static_cast<unsigned long long>(s.seq));
  return b;
}
// Every segment on `branch`, by level then sequence.
inline std::vector<Segment> segments(synstore::GitStore& git, const std::string& branch, std::string* err) {
  std::map<std::pair<int, std::uint64_t>, Segment> by;
  const auto at = [&](int level, unsigned long long seq) -> Segment& {
    Segment& s = by[{level, std::uint64_t(seq)}];
    s.level = level, s.seq = seq;
    return s;
  };
  for (const std::string& path : git.list(branch, "g", err)) {
    int level = 0;
    unsigned long long seq = 0;
    unsigned width = 0, part = 0;
    if (std::sscanf(path.c_str(), "g/%d/%llu/%u/%u", &level, &seq, &width, &part) == 4) {
      Segment& s = at(level, seq);
      s.width = width, s.parts.push_back(part);
    } else if (std::sscanf(path.c_str(), "g/%d/%llu/%u", &level, &seq, &part) == 3) {
      Segment& s = at(level, seq);
      s.older = true, s.width = kParts, s.parts.push_back(part);
    }
  }
  for (const std::string& path : git.list(branch, "x", err)) {
    int level = 0;
    unsigned long long seq = 0;
    unsigned width = 0, part = 0;
    if (std::sscanf(path.c_str(), "x/%d/%llu/%u/%u", &level, &seq, &width, &part) == 4) {
      Segment& s = at(level, seq);
      s.width = width, s.indexed.push_back(part);
    }
  }
  for (const std::string& path : git.list(branch, "d", err)) {
    int level = 0;
    unsigned long long seq = 0;
    if (std::sscanf(path.c_str(), "d/%d/%llu", &level, &seq) == 2) at(level, seq).defs = true;
  }
  std::vector<Segment> out;
  for (auto& [k, s] : by) {
    std::sort(s.parts.begin(), s.parts.end()), std::sort(s.indexed.begin(), s.indexed.end());
    out.push_back(std::move(s));
  }
  return out;
}
inline bool has(const std::vector<std::uint32_t>& v, std::uint32_t p) { return std::binary_search(v.begin(), v.end(), p); }

// The store's codec on `branch` ("" where none).
inline std::string codecOf(synstore::GitStore& git, const std::string& branch) {
  std::string codec, err;
  return git.readBlob(branch, kCodecPath, &codec, &err) ? codec : std::string();
}
// Whether `branch` holds a capsule this engine reads.
inline bool kept(synstore::GitStore& git, const std::string& branch) {
  const std::string c = codecOf(git, branch);
  return c == kCodec || c == kSegments1 || c == kOlder;
}

inline bool readPart(synstore::GitStore& git, const std::string& branch, const Segment& s, std::uint32_t part, Capsule& out, std::string* err) {
  std::string bytes;
  return git.readBlob(branch, segmentPath(s, part), &bytes, err) && decode(bytes, out);
}
inline bool readIndex(synstore::GitStore& git, const std::string& branch, const Segment& s, std::uint32_t part, ObjectIndex& out, std::string* err) {
  std::string bytes;
  return git.readBlob(branch, indexPath(s, part), &bytes, err) && decodeIndex(bytes, out);
}
inline bool readDefs(synstore::GitStore& git, const std::string& branch, const Segment& s, Capsule& out, std::string* err) {
  std::string bytes;
  return git.readBlob(branch, defsPath(s), &bytes, err) && decode(bytes, out);
}

// The capsule on `branch`, whole, into `out` (every segment merged, each fact once): true when there is one and it
// decodes; `out` as it was otherwise, `err` saying why when one is there but is not good. All of it in memory: the
// tools', and a small store's -- a session reads concept by concept (Reader).
inline bool read(synstore::GitStore& git, const std::string& branch, Capsule& out, std::string* err) {
  const std::string codec = codecOf(git, branch);
  if (codec != kCodec && codec != kSegments1 && codec != kOlder) {
    if (err && !codec.empty()) *err = "the branch " + branch + " holds another format (" + codec + ")";
    return false;
  }
  if (codec == kOlder) {
    std::string bytes;
    if (!git.readBlob(branch, kPath, &bytes, err)) return false;
    if (!decode(bytes, out)) {
      if (err) *err = "the capsule on " + branch + " is damaged: it does not decode";
      return false;
    }
    return true;
  }
  std::vector<Capsule> all;
  for (const Segment& s : segments(git, branch, err)) {
    for (const std::uint32_t p : s.parts) {
      Capsule c;
      if (!readPart(git, branch, s, p, c, err)) {
        if (err && err->empty()) *err = "a segment of the capsule on " + branch + " is damaged: " + segmentPath(s, p);
        return false;
      }
      all.push_back(std::move(c));
    }
    Capsule d;
    if (s.defs && readDefs(git, branch, s, d, err)) all.push_back(std::move(d));
  }
  out = merged(std::move(all));
  return true;
}

// The bytes the capsule on `branch` takes, every part of every segment (its index too).
inline std::size_t bytes(synstore::GitStore& git, const std::string& branch) {
  std::string b, err;
  if (codecOf(git, branch) == kOlder) return git.readBlob(branch, kPath, &b, &err) ? b.size() : 0;
  std::size_t n = 0;
  for (const Segment& s : segments(git, branch, &err)) {
    for (const std::uint32_t p : s.parts)
      if (git.readBlob(branch, segmentPath(s, p), &b, &err)) n += b.size();
    for (const std::uint32_t p : s.indexed)
      if (git.readBlob(branch, indexPath(s, p), &b, &err)) n += b.size();
    if (s.defs && git.readBlob(branch, defsPath(s), &b, &err)) n += b.size();
  }
  return n;
}
// The facts the segments on `branch` hold, read a part at a time (a fact said in two segments not yet merged is in
// each): what the store holds now, worked out as asked, never kept.
inline std::size_t factsHeld(synstore::GitStore& git, const std::string& branch) {
  std::string err;
  if (codecOf(git, branch) == kOlder) {
    Capsule c;
    return read(git, branch, c, &err) ? c.facts.size() : 0;
  }
  std::size_t n = 0;
  for (const Segment& s : segments(git, branch, &err))
    for (const std::uint32_t p : s.parts) {
      Capsule c;
      if (readPart(git, branch, s, p, c, &err)) n += c.facts.size();
    }
  return n;
}

namespace detail {
// Commits made as the puts reach kCommitBytes, at a point where what is committed is whole (a merge: after a residue):
// a merge or an upgrade holds about that much at a time.
inline constexpr std::size_t kCommitBytes = std::size_t(64) << 20;
struct Batch {
  synstore::GitStore& git;
  const std::string& branch;
  std::string message;
  std::vector<synstore::GitStore::Put> puts;
  std::vector<std::string> dels;
  std::size_t held = 0;
  void put(std::string path, std::string bytes) { held += bytes.size(), puts.push_back({std::move(path), std::move(bytes)}); }
  bool whole(std::string* err) { return held < kCommitBytes || flush(err); }   // a point where it may commit
  bool flush(std::string* err) {
    if (puts.empty() && dels.empty()) return true;
    const bool ok = git.commit(branch, puts, dels, message, nullptr, err);
    puts.clear(), dels.clear(), held = 0;
    return ok;
  }
};
// `c` as segment (level, seq): its parts, its object index, its definitions.
inline void putSegment(const Capsule& c, int level, std::uint64_t seq, std::vector<synstore::GitStore::Put>& puts) {
  Segment s;
  s.level = level, s.seq = seq, s.width = widthAt(level);
  std::vector<Capsule> parts = split(c, s.width);
  std::vector<ObjectIndex> index(s.width);
  for (std::uint32_t p = 0; p < s.width; ++p) {
    Capsule& part = parts[p];
    if (emptyPart(part)) continue;
    canonical(part);
    indexInto(part, s.width, index);
    puts.push_back({segmentPath(s, p), encode(part)});
  }
  for (std::uint32_t p = 0; p < s.width; ++p)
    if (!index[p].empty()) puts.push_back({indexPath(s, p), encodeIndex(index[p])});
  Capsule d = definitionsOf(c);
  if (!d.definitions.empty() || !d.compiled.empty()) canonical(d), puts.push_back({defsPath(s), encode(d)});
}
inline std::uint64_t nextSeq(const std::vector<Segment>& segs) {
  std::uint64_t n = 0;
  for (const Segment& s : segs) n = std::max(n, s.seq + 1);
  return n;
}
// What a branch an earlier engine kept as one blob turns into: that capsule as the first segment, the blob gone.
inline bool fromOlder(synstore::GitStore& git, const std::string& branch, std::vector<synstore::GitStore::Put>& puts,
                      std::vector<std::string>& dels, std::uint64_t& seq, std::string* err) {
  std::string bytes;
  if (codecOf(git, branch) != kOlder) return true;
  Capsule old;
  if (!git.readBlob(branch, kPath, &bytes, err) || !decode(bytes, old)) return false;
  putSegment(merged({std::move(old)}), 0, seq++, puts);
  dels.push_back(kPath);
  return true;
}
}  // namespace detail

// A store kept as capsule-segments-1 given what this codec keeps beside its parts, segment by segment: each segment's
// object index (built in passes over its parts, each pass the objects of some index parts, as many as `memory` bytes
// hold), its definitions apart, and its aliases in their names' parts. Its parts stay where they are (256 wide). Then
// the codec is this one's. Resumable: a segment is done when its definitions are apart (written last, even none);
// each step before that may be done again.
inline bool upgrade(synstore::GitStore& git, const std::string& branch, std::size_t memory, std::string* err) {
  if (codecOf(git, branch) != kSegments1) return true;
  for (const Segment& s : segments(git, branch, err)) {
    if (!s.older || s.defs) continue;
    detail::Batch batch{git, branch, "upgrade: segment " + std::to_string(s.seq) + " indexed"};
    // part 0's definitions apart, its aliases each to its name's part
    Capsule zero;
    if (has(s.parts, 0) && !readPart(git, branch, s, 0, zero, err)) return false;
    std::map<std::uint32_t, Aliases> moved;
    std::vector<std::pair<std::string, std::string>> aliasTo;   // (alias, the concept's name)
    for (const auto& [name, at] : zero.aliases)
      if (partOf(name) != 0) aliasTo.push_back({name, zero.concepts[at]});
    std::map<std::uint32_t, std::vector<std::pair<std::string, std::string>>> byPart;
    for (auto& a : aliasTo) byPart[partOf(a.first)].push_back(a);
    Capsule d = definitionsOf(zero);
    std::erase_if(zero.aliases, [](const auto& a) { return partOf(a.first) != 0; });
    zero.definitions.clear(), zero.compiled.clear();
    for (auto& [p, list] : byPart) {
      Capsule part;
      if (has(s.parts, p) && !readPart(git, branch, s, p, part, err)) return false;
      Capsule add;
      for (const auto& [alias, to] : list) add.concepts.push_back(to), add.said.push_back(""), add.aliases.push_back({alias, std::uint32_t(add.concepts.size() - 1)});
      batch.put(segmentPath(s, p), encode(merged({std::move(part), std::move(add)})));
      if (!batch.whole(err)) return false;
    }
    if (has(s.parts, 0)) batch.put(segmentPath(s, 0), encode(merged({std::move(zero)})));
    // the object index, in passes: each the index parts in [lo, hi), as many as `memory` holds (a guess of the index
    // made from the parts' facts as it goes: when a pass grows past it, it ends there and the next pass starts)
    for (std::uint32_t lo = 0; lo < s.width;) {
      std::vector<ObjectIndex> index(s.width);
      std::size_t held = 0;
      std::uint32_t hi = s.width;
      for (const std::uint32_t p : s.parts) {
        Capsule part;
        if (!readPart(git, branch, s, p, part, err)) return false;
        std::vector<ObjectIndex> one(s.width);
        indexInto(part, s.width, one);
        for (std::uint32_t q = lo; q < hi; ++q)
          for (auto& [name, hs] : one[q]) {
            auto& into = index[q][name];
            held += into.empty() ? name.size() + 64 : 0;
            const std::size_t was = into.size();
            unite(into, hs), held += 4 * (into.size() - was);
          }
        while (held > memory && hi > lo + 1) {   // too much: the last index parts left to the next pass
          --hi;
          for (const auto& [name, hs] : index[hi]) held -= std::min(held, name.size() + 64 + 4 * hs.size());
          index[hi].clear();
        }
      }
      for (std::uint32_t q = lo; q < hi; ++q)
        if (!index[q].empty()) batch.put(indexPath(s, q), encodeIndex(index[q]));
      if (!batch.whole(err)) return false;
      lo = hi;
    }
    canonical(d);
    batch.put(defsPath(s), encode(d));
    if (!batch.flush(err)) return false;
  }
  return git.commit(branch, {{kCodecPath, kCodec}}, {}, "upgrade: " + std::string(kCodec), nullptr, err);
}

// The segments of each level, kFanIn at a time, merged into one of the next level until no level has kFanIn: residue by
// residue modulo the narrowest of them, each residue's parts merged (each fact once) and split at the next level's
// width, its object index parts united and split the same; committed as the puts reach detail::kCommitBytes.
inline bool tier(synstore::GitStore& git, const std::string& branch, std::string* err) {
  for (;;) {
    const std::vector<Segment> segs = segments(git, branch, err);
    std::map<int, std::vector<const Segment*>> byLevel;
    for (const Segment& s : segs) byLevel[s.level].push_back(&s);
    const std::vector<const Segment*>* full = nullptr;
    for (const auto& [level, v] : byLevel)
      if (v.size() >= kFanIn) {
        full = &v;
        break;
      }
    if (!full) return true;
    const std::vector<const Segment*> merging(full->begin(), full->begin() + kFanIn);
    Segment out;
    out.level = merging.front()->level + 1, out.seq = detail::nextSeq(segs), out.width = widthAt(out.level);
    std::uint32_t m = out.width;
    for (const Segment* s : merging) m = std::min(m, s->width), out.width = std::max(out.width, s->width);
    detail::Batch batch{git, branch, "segments merged into level " + std::to_string(out.level)};
    std::vector<Capsule> defs;
    std::vector<std::string> defsGone;   // (removed with the last commit, as the merged definitions are written)
    for (const Segment* s : merging)
      if (s->defs) {
        Capsule d;
        if (!readDefs(git, branch, *s, d, err)) return false;
        defs.push_back(std::move(d)), defsGone.push_back(defsPath(*s));
      }
    for (std::uint32_t r = 0; r < m; ++r) {
      std::vector<Capsule> these;
      std::vector<ObjectIndex> index(out.width);
      for (const Segment* s : merging) {
        for (std::uint32_t p = r; p < s->width; p += m) {
          if (has(s->parts, p)) {
            Capsule c;
            if (!readPart(git, branch, *s, p, c, err)) return false;
            if (s->older) {   // its definitions apart, as this codec keeps them
              Capsule d = definitionsOf(c);
              if (!d.definitions.empty() || !d.compiled.empty()) defs.push_back(std::move(d));
              c.definitions.clear(), c.compiled.clear();
            }
            these.push_back(std::move(c)), batch.dels.push_back(segmentPath(*s, p));
          }
          if (has(s->indexed, p)) {
            ObjectIndex x;
            if (!readIndex(git, branch, *s, p, x, err)) return false;
            for (auto& [name, hs] : x) unite(index[partOf(name, out.width)][name], hs);
            batch.dels.push_back(indexPath(*s, p));
          }
        }
      }
      if (!these.empty()) {
        std::vector<Capsule> parts = split(merged(std::move(these)), out.width);
        for (std::uint32_t q = r; q < out.width; q += m) {
          Capsule& part = parts[q];
          if (emptyPart(part)) continue;
          canonical(part);
          batch.put(segmentPath(out, q), encode(part));
        }
      }
      for (std::uint32_t q = r; q < out.width; q += m)
        if (!index[q].empty()) batch.put(indexPath(out, q), encodeIndex(index[q]));
      if (!batch.whole(err)) return false;   // this residue whole: its inputs gone, its parts written
    }
    Capsule d = merged(std::move(defs));
    canonical(d);
    batch.put(defsPath(out), encode(d));
    batch.dels.insert(batch.dels.end(), defsGone.begin(), defsGone.end());
    if (!batch.flush(err)) return false;
  }
}

// `c` added to `branch` as a segment of its own, with what else the commit carries (`also`), then the segments merged as
// their levels fill. The cost is `c`'s, and a merge's: never the whole store at once. A capsule-segments-1 store is
// upgraded first (in passes within `memory`).
inline bool append(synstore::GitStore& git, const std::string& branch, const Capsule& c, std::vector<synstore::GitStore::Put> also,
                   const std::string& message, std::string* err, std::size_t memory = std::size_t(256) << 20) {
  if (!upgrade(git, branch, memory, err)) return false;
  const std::vector<Segment> segs = segments(git, branch, err);
  std::uint64_t seq = detail::nextSeq(segs);
  std::vector<std::string> dels;
  if (!detail::fromOlder(git, branch, also, dels, seq, err)) return false;
  detail::putSegment(c, 0, seq, also);
  also.push_back({kCodecPath, kCodec});
  return git.commit(branch, also, dels, message, nullptr, err) && tier(git, branch, err);
}

// `c` as the whole capsule on `branch`: every segment replaced by one holding it (a small store's, and the tools').
inline bool write(synstore::GitStore& git, const std::string& branch, Capsule c, const std::string& message, std::string* err,
                  std::string* oid = nullptr) {
  std::vector<synstore::GitStore::Put> puts;
  std::vector<std::string> dels;
  std::string ignored;
  if (codecOf(git, branch) == kOlder) dels.push_back(kPath);
  const std::vector<Segment> segs = segments(git, branch, &ignored);
  for (const Segment& s : segs) {
    for (const std::uint32_t p : s.parts) dels.push_back(segmentPath(s, p));
    for (const std::uint32_t p : s.indexed) dels.push_back(indexPath(s, p));
    if (s.defs) dels.push_back(defsPath(s));
  }
  detail::putSegment(merged({std::move(c)}), 0, detail::nextSeq(segs), puts);
  puts.push_back({kCodecPath, kCodec});
  return git.commit(branch, puts, dels, message, oid, err);
}

// One fact taken out of `branch` and/or one put in, where they are: the subject's part in each segment that holds the
// fact rewritten without it; the fact to keep added as a segment of its own. (A verdict: never the whole store.) Facts
// as names: the subject's and object's names and the turns' operators' names.
struct NamedFact {
  std::string s, o;
  std::vector<std::pair<std::string, bool>> turns;
};
inline bool amend(synstore::GitStore& git, const std::string& branch, const NamedFact* goes, const NamedFact* keep, const std::string& message,
                  std::string* err) {
  if (!upgrade(git, branch, std::size_t(256) << 20, err)) return false;
  const auto is = [](const Capsule& c, const Fact& f, const NamedFact& n) {
    if (c.concepts[f.s] != n.s || c.concepts[f.o] != n.o || f.n != n.turns.size()) return false;
    for (int t = 0; t < f.n; ++t)
      if (c.operators[f.turn[t].part] != n.turns[std::size_t(t)].first || f.turn[t].back != n.turns[std::size_t(t)].second) return false;
    return true;
  };
  std::vector<synstore::GitStore::Put> puts;
  if (goes)
    for (const Segment& s : segments(git, branch, err)) {
      const std::uint32_t p = partOf(goes->s, s.width);
      if (!has(s.parts, p)) continue;
      Capsule part;
      if (!readPart(git, branch, s, p, part, err)) return false;
      const std::size_t was = part.facts.size();
      std::erase_if(part.facts, [&](const Fact& f) { return is(part, f, *goes); });
      if (part.facts.size() != was) puts.push_back({segmentPath(s, p), encode(part)});
    }
  if (keep) {
    Capsule c;
    c.concepts = {keep->s, keep->o}, c.said = {"", ""};
    Fact f;
    f.s = 0, f.o = 1, f.n = std::uint8_t(keep->turns.size());
    for (std::size_t t = 0; t < keep->turns.size(); ++t) {
      c.operators.push_back(keep->turns[t].first);
      f.turn[t] = {std::uint32_t(t), keep->turns[t].second};
    }
    c.facts.push_back(f);
    return append(git, branch, merged({std::move(c)}), std::move(puts), message, err);
  }
  return puts.empty() || git.commit(branch, puts, {}, message, nullptr, err);
}

// ---- the store read concept by concept

// What the store on a branch says of the concepts asked: each one's facts as subject (its part in each segment) and as
// object (each segment's object index, then the subjects' parts), the concept an alias reads as with it, and the names
// and operators those facts use -- a capsule of them. The parts read are held, the least recently read let go past
// `memory` bytes; nothing else is kept between asks.
class Reader {
 public:
  Reader(synstore::GitStore& git, std::string branch, std::size_t memory) : git_(git), branch_(std::move(branch)), memory_(memory) {
    std::string err;
    codec_ = codecOf(git_, branch_);
    segs_ = segments(git_, branch_, &err);
  }
  const std::string& codec() const { return codec_; }
  // Whether it is read concept by concept (a capsule-segments-1 store has no object index until upgraded).
  bool indexed() const { return codec_ == kCodec; }
  // The definitions and compiled operators of every segment.
  Capsule definitions() {
    std::vector<Capsule> all;
    std::string err;
    for (const Segment& s : segs_) {
      Capsule d;
      if (s.defs && readDefs(git_, branch_, s, d, &err)) all.push_back(std::move(d));
    }
    return merged(std::move(all));
  }
  // What the store says of `names` (as above), at most `most` facts of each name (all of them where 0) -- the first in
  // the canonical order, the same on every read; and of what others say of a name, read from at most `reach` parts
  // (all of them where 0) -- the first in the segments' and parts' order, the same on every read: a common word is
  // said of by subjects in most of a store's parts.
  Capsule about(const std::vector<std::string>& names, std::size_t most = 0, std::size_t reach = 0) {
    std::vector<Capsule> found;
    std::unordered_set<std::string> asked;
    std::vector<std::string> todo(names.begin(), names.end());
    for (std::size_t i = 0; i < todo.size(); ++i) {
      const std::string name = todo[i];
      if (!asked.insert(name).second) continue;
      Capsule mine;   // its facts, as names into a capsule of its own
      std::unordered_map<std::string, std::uint32_t> cAt, pAt;
      const auto conceptIn = [&](const Capsule& from, std::uint32_t c) {
        const auto [it, fresh] = cAt.try_emplace(from.concepts[c], std::uint32_t(mine.concepts.size()));
        if (fresh) mine.concepts.push_back(from.concepts[c]), mine.said.push_back(c < from.said.size() ? from.said[c] : std::string());
        return it->second;
      };
      const auto take = [&](const Capsule& from, Fact f) {
        if (most && mine.facts.size() >= most) return;
        f.s = conceptIn(from, f.s), f.o = conceptIn(from, f.o);
        for (int t = 0; t < f.n; ++t) {
          const auto [it, fresh] = pAt.try_emplace(from.operators[f.turn[t].part], std::uint32_t(mine.operators.size()));
          if (fresh) mine.operators.push_back(from.operators[f.turn[t].part]);
          f.turn[t].part = it->second;
        }
        mine.facts.push_back(f);
      };
      const std::uint64_t h = nameHash(name);
      std::size_t reached = 0;   // the parts read for what is said of it by others
      for (const Segment& s : segs_) {
        const std::uint32_t p = std::uint32_t(h % s.width);
        if (const Capsule* part = has(s.parts, p) ? partAt(s, p) : nullptr) {
          const std::uint32_t c = find(*part, name);
          if (c != kNone) {
            conceptIn(*part, c);
            for (const Fact& f : part->facts)
              if (f.s == c) take(*part, f);
          }
          for (const auto& [alias, at] : part->aliases)
            if (alias == name) {
              mine.aliases.push_back({name, conceptIn(*part, at)});
              todo.push_back(part->concepts[at]);
            }
        }
        if (!has(s.indexed, p)) continue;
        const ObjectIndex* x = indexAt(s, p);
        const auto it = x ? x->find(name) : ObjectIndex::const_iterator{};
        if (!x || it == x->end()) continue;
        std::vector<std::uint32_t> ps;
        for (const std::uint32_t sh : it->second) ps.push_back(sh % s.width);
        std::sort(ps.begin(), ps.end()), ps.erase(std::unique(ps.begin(), ps.end()), ps.end());
        for (const std::uint32_t q : ps) {
          if ((most && mine.facts.size() >= most) || (reach && reached >= reach)) break;
          const Capsule* part = has(s.parts, q) ? partAt(s, q) : nullptr;
          if (!part) continue;
          ++reached;
          const std::uint32_t c = find(*part, name);
          if (c == kNone) continue;
          for (const Fact& f : part->facts)
            if (f.o == c && f.s != c) take(*part, f);
        }
      }
      if (!mine.concepts.empty()) found.push_back(std::move(mine));
    }
    return merged(std::move(found));
  }
  // Whether the store holds a concept (or an alias) of that name.
  bool holds(const std::string& name) {
    const std::uint64_t h = nameHash(name);
    for (const Segment& s : segs_) {
      const std::uint32_t p = std::uint32_t(h % s.width);
      if (const Capsule* part = has(s.parts, p) ? partAt(s, p) : nullptr) {
        if (find(*part, name) != kNone) return true;
        for (const auto& a : part->aliases)
          if (a.first == name) return true;
      }
      if (has(s.indexed, p))
        if (const ObjectIndex* x = indexAt(s, p); x && x->count(name)) return true;
    }
    return false;
  }
  std::size_t held() const { return held_; }

 private:
  static constexpr std::uint32_t kNone = 0xffffffffu;
  static std::uint32_t find(const Capsule& c, const std::string& name) {   // its concepts are sorted (canonical)
    const auto it = std::lower_bound(c.concepts.begin(), c.concepts.end(), name);
    return it != c.concepts.end() && *it == name ? std::uint32_t(it - c.concepts.begin()) : kNone;
  }
  struct Held {
    std::string path;
    Capsule part;
    ObjectIndex index;
    std::size_t bytes = 0;
  };
  const Held* get(const std::string& path, bool isIndex) {
    if (const auto it = at_.find(path); it != at_.end()) {
      lru_.splice(lru_.begin(), lru_, it->second);
      return &*it->second;
    }
    std::string bytes, err;
    if (!git_.readBlob(branch_, path, &bytes, &err)) return nullptr;
    Held h;
    h.path = path, h.bytes = 3 * bytes.size() + 256;
    if (isIndex ? !decodeIndex(bytes, h.index) : !decode(bytes, h.part)) return nullptr;
    lru_.push_front(std::move(h)), at_[path] = lru_.begin(), held_ += lru_.front().bytes;
    while (held_ > memory_ && lru_.size() > 1) {   // the least recently read let go
      held_ -= lru_.back().bytes, at_.erase(lru_.back().path), lru_.pop_back();
    }
    return &lru_.front();
  }
  const Capsule* partAt(const Segment& s, std::uint32_t p) {
    const Held* h = get(segmentPath(s, p), false);
    return h ? &h->part : nullptr;
  }
  const ObjectIndex* indexAt(const Segment& s, std::uint32_t p) {
    const Held* h = get(indexPath(s, p), true);
    return h ? &h->index : nullptr;
  }
  synstore::GitStore& git_;
  std::string branch_, codec_;
  std::size_t memory_, held_ = 0;
  std::vector<Segment> segs_;
  std::list<Held> lru_;
  std::unordered_map<std::string, std::list<Held>::iterator> at_;
};

}  // namespace capsule
