// A capsule kept in the store (svr-net/store's git store) as segments: each a capsule of what one write said, split
// into parts by its facts' subjects (`g/<level>/<seq>/<part>`), with the store's codec beside them (`c/codec`).
//
// A write adds a segment: the cost of a write is what it says, never the whole store. Segments of one level, when
// there are kFanIn of them, are merged into one of the next level -- part by part, so a merge holds one part of them at
// a time -- and a fact said in more than one of them is kept once. So the store streams: a text of any size is read in
// one pass, written as it goes, and the store is grouped by concept (a part holds every fact of its subjects that the
// segment holds). Read whole, the segments are merged into one capsule, each fact once.
//
// A store an earlier engine kept as one blob (`capsule`, codec kOlder) is read as it is and turned into a segment at the
// first write.
#pragma once

#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "capsule/capsule.hpp"
#include "synstore/git_store.hpp"

namespace capsule {

inline constexpr const char* kCodec = "capsule-segments-1";
inline constexpr const char* kOlder = "capsule-geometry-5";   // one blob, at kPath
inline constexpr const char* kPath = "capsule";
inline constexpr const char* kCodecPath = "c/codec";
inline constexpr std::uint32_t kParts = 256;   // a segment's parts, by its facts' subjects
inline constexpr std::size_t kFanIn = 4;       // segments of a level merged into one of the next

// The part a concept's facts go in: its name's hash (FNV-1a), the same on every machine.
inline std::uint32_t partOf(std::string_view name) {
  std::uint64_t h = 1469598103934665603ull;
  for (const unsigned char ch : name) h = (h ^ ch) * 1099511628211ull;
  return std::uint32_t(h % kParts);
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

// A capsule split into its parts: each fact with its subject's part, each with the names and operators its facts use;
// a concept of no fact with its own; the aliases and definitions with part 0. A part with nothing in it is none.
inline std::vector<Capsule> split(const Capsule& c) {
  std::vector<Capsule> parts(kParts);
  std::vector<std::unordered_map<std::uint32_t, std::uint32_t>> cAt(kParts), pAt(kParts);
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
    const std::uint32_t p = partOf(c.concepts[f.s]);
    said[f.s] = said[f.o] = 1;
    f.s = conceptIn(p, f.s), f.o = conceptIn(p, f.o);
    for (int t = 0; t < f.n; ++t) f.turn[t].part = operatorIn(p, f.turn[t].part);
    parts[p].facts.push_back(f);
  }
  for (std::uint32_t i = 0; i < c.concepts.size(); ++i)
    if (!said[i]) conceptIn(partOf(c.concepts[i]), i);
  for (const auto& [name, at] : c.aliases) parts[0].aliases.push_back({name, conceptIn(0, at)});
  for (auto [name, chain] : c.definitions) {
    for (Turns& t : chain)
      for (Turn& x : t) x.part = operatorIn(0, x.part);
    parts[0].definitions.emplace(name, std::move(chain));
  }
  for (const auto& [name, part] : c.compiled) parts[0].compiled.emplace(name, operatorIn(0, part));
  return parts;
}

// ---- the segments on a branch

struct Segment {
  int level = 0;
  std::uint64_t seq = 0;
  std::vector<std::uint32_t> parts;   // the parts it has
};
inline std::string segmentPath(int level, std::uint64_t seq, std::uint32_t part) {
  char b[64];
  std::snprintf(b, sizeof b, "g/%02d/%012llu/%03u", level, static_cast<unsigned long long>(seq), part);
  return b;
}
// Every segment on `branch`, oldest first by level then sequence.
inline std::vector<Segment> segments(synstore::GitStore& git, const std::string& branch, std::string* err) {
  std::map<std::pair<int, std::uint64_t>, Segment> by;
  for (const std::string& path : git.list(branch, "g", err)) {
    int level = 0;
    unsigned long long seq = 0;
    unsigned part = 0;
    if (std::sscanf(path.c_str(), "g/%d/%llu/%u", &level, &seq, &part) != 3) continue;
    Segment& s = by[{level, std::uint64_t(seq)}];
    s.level = level, s.seq = seq, s.parts.push_back(part);
  }
  std::vector<Segment> out;
  for (auto& [k, s] : by) std::sort(s.parts.begin(), s.parts.end()), out.push_back(std::move(s));
  return out;
}

// Whether `branch` holds a capsule this engine reads.
inline bool kept(synstore::GitStore& git, const std::string& branch) {
  std::string codec, err;
  return git.readBlob(branch, kCodecPath, &codec, &err) && (codec == kCodec || codec == kOlder);
}

// One part of a segment, decoded (false where it is not there or does not decode).
inline bool readPart(synstore::GitStore& git, const std::string& branch, const Segment& s, std::uint32_t part, Capsule& out, std::string* err) {
  std::string bytes;
  return git.readBlob(branch, segmentPath(s.level, s.seq, part), &bytes, err) && decode(bytes, out);
}

// The capsule on `branch`, whole, into `out` (every segment merged, each fact once): true when there is one and it
// decodes; `out` as it was otherwise, `err` saying why when one is there but is not good.
inline bool read(synstore::GitStore& git, const std::string& branch, Capsule& out, std::string* err) {
  std::string codec;
  if (!git.readBlob(branch, kCodecPath, &codec, err) || (codec != kCodec && codec != kOlder)) {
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
  for (const Segment& s : segments(git, branch, err))
    for (const std::uint32_t p : s.parts) {
      Capsule c;
      if (!readPart(git, branch, s, p, c, err)) {
        if (err && err->empty()) *err = "a segment of the capsule on " + branch + " is damaged: " + segmentPath(s.level, s.seq, p);
        return false;
      }
      all.push_back(std::move(c));
    }
  out = merged(std::move(all));
  return true;
}

// The bytes the capsule on `branch` takes, every part of every segment.
inline std::size_t bytes(synstore::GitStore& git, const std::string& branch) {
  std::string b, err;
  if (git.readBlob(branch, kCodecPath, &b, &err) && b == kOlder) return git.readBlob(branch, kPath, &b, &err) ? b.size() : 0;
  std::size_t n = 0;
  for (const Segment& s : segments(git, branch, &err))
    for (const std::uint32_t p : s.parts)
      if (git.readBlob(branch, segmentPath(s.level, s.seq, p), &b, &err)) n += b.size();
  return n;
}

namespace detail {
// `c`'s parts as the puts of segment (level, seq).
inline void putSegment(const Capsule& c, int level, std::uint64_t seq, std::vector<synstore::GitStore::Put>& puts) {
  std::vector<Capsule> parts = split(c);
  for (std::uint32_t p = 0; p < kParts; ++p) {
    Capsule& part = parts[p];
    if (part.concepts.empty() && part.operators.empty() && part.aliases.empty() && part.definitions.empty()) continue;
    canonical(part);
    puts.push_back({segmentPath(level, seq, p), encode(part)});
  }
}
inline std::uint64_t nextSeq(const std::vector<Segment>& segs) {
  std::uint64_t n = 0;
  for (const Segment& s : segs) n = std::max(n, s.seq + 1);
  return n;
}
// What a branch an earlier engine kept as one blob turns into: that capsule as the first segment, the blob gone.
inline bool fromOlder(synstore::GitStore& git, const std::string& branch, std::vector<synstore::GitStore::Put>& puts,
                      std::vector<std::string>& dels, std::uint64_t& seq, std::string* err) {
  std::string codec, bytes;
  if (!git.readBlob(branch, kCodecPath, &codec, err) || codec != kOlder) return true;
  Capsule old;
  if (!git.readBlob(branch, kPath, &bytes, err) || !decode(bytes, old)) return false;
  putSegment(merged({std::move(old)}), 0, seq++, puts);
  dels.push_back(kPath);
  return true;
}
}  // namespace detail

// The segments of each level, kFanIn at a time, merged into one of the next level -- part by part, so a merge holds
// one part of kFanIn segments at a time -- until no level has kFanIn; a commit each merge.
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
    const int level = merging.front()->level + 1;
    const std::uint64_t seq = detail::nextSeq(segs);
    std::vector<synstore::GitStore::Put> puts;
    std::vector<std::string> dels;
    for (std::uint32_t p = 0; p < kParts; ++p) {
      std::vector<Capsule> these;
      for (const Segment* s : merging) {
        if (!std::binary_search(s->parts.begin(), s->parts.end(), p)) continue;
        Capsule c;
        if (!readPart(git, branch, *s, p, c, err)) return false;
        these.push_back(std::move(c)), dels.push_back(segmentPath(s->level, s->seq, p));
      }
      if (!these.empty()) puts.push_back({segmentPath(level, seq, p), encode(merged(std::move(these)))});
    }
    if (!git.commit(branch, puts, dels, "segments merged into level " + std::to_string(level), nullptr, err)) return false;
  }
}

// `c` added to `branch` as a segment of its own, with what else the commit carries (`also`), then the segments merged as
// their levels fill. The cost is `c`'s, and a merge's: never the whole store at once.
inline bool append(synstore::GitStore& git, const std::string& branch, const Capsule& c, std::vector<synstore::GitStore::Put> also,
                   const std::string& message, std::string* err) {
  const std::vector<Segment> segs = segments(git, branch, err);
  std::uint64_t seq = detail::nextSeq(segs);
  std::vector<std::string> dels;
  if (!detail::fromOlder(git, branch, also, dels, seq, err)) return false;
  detail::putSegment(c, 0, seq, also);
  also.push_back({kCodecPath, kCodec});
  return git.commit(branch, also, dels, message, nullptr, err) && tier(git, branch, err);
}

// `c` as the whole capsule on `branch`: every segment replaced by one holding it (a change to what is kept, not an
// addition: a verdict that takes a fact out).
inline bool write(synstore::GitStore& git, const std::string& branch, Capsule c, const std::string& message, std::string* err,
                  std::string* oid = nullptr) {
  std::vector<synstore::GitStore::Put> puts;
  std::vector<std::string> dels;
  std::string codec, ignored;
  if (git.readBlob(branch, kCodecPath, &codec, &ignored) && codec == kOlder) dels.push_back(kPath);
  const std::vector<Segment> segs = segments(git, branch, &ignored);
  for (const Segment& s : segs)
    for (const std::uint32_t p : s.parts) dels.push_back(segmentPath(s.level, s.seq, p));
  detail::putSegment(merged({std::move(c)}), 0, detail::nextSeq(segs), puts);
  puts.push_back({kCodecPath, kCodec});
  return git.commit(branch, puts, dels, message, oid, err);
}

}  // namespace capsule
