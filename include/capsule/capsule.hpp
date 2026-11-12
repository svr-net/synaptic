// capsule -- the unit of knowledge, in the form of meaning: geometry of the elliptic conformal model.
//
// A capsule holds what is said of what, in the elliptic CGA space: each concept a point X = x + e on the unit sphere
// of 2^n dimensions and the cap around it (S = c + cos rho e), and each fact -- once, in which role and with which
// polarity (its operator's turns: a verb, its denial "!", its role "@in") -- the reflection in the sphere that bisects
// its subject's point and its object's: it follows from the two points, so a fact names them. The concepts' and the
// operators' names are labels: what an answer is said with. The definitions said of operators are kept beside them.
// It holds no text and no order of anything said: names sorted, facts grouped by concept, so the same meaning, said in
// any order or many times, is the same capsule, byte for byte. It counts nothing and links to nothing.
//
// Each point is kept in the fewest bits a coordinate it needs (2 to 16, or as floats): so that, read both ways, every
// fact is answered and nothing answers that the floats' memory does not; its cap as it is for the points so kept. A memory taken from a capsule reads its geometry as it is: nothing is
// learned again until something is written.
//
// Within a bound (a thousandth of the text read) a capsule is grouped by meaning: the concepts at one point are one
// concept, the others' names read as it (`aliases`), their facts one fact; and of the facts between them, as many
// as the bound holds.
//
// A capsule does not read, learn or answer: the engine (synaptic/knowledge.hpp) does, and the store (svr-net/store) keeps
// it (capsule/kept.hpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "kernels_cga.hpp"

namespace capsule {

namespace kern = compute::kernels;

inline constexpr int kTurns = 7;   // the turns a fact composes, at most
struct Turn {
  std::uint32_t part = 0;   // an operator
  bool back = false;        // turned back: its inverse
};
using Turns = std::vector<Turn>;
using Chain = std::vector<Turns>;   // a definition: its terms' turns, term by term
// A fact: its subject and object, and the turns that take the one to the other.
struct Fact {
  std::uint32_t s = 0, o = 0;
  std::uint8_t n = 0;
  Turn turn[kTurns];
};
using Aliases = std::vector<std::pair<std::string, std::uint32_t>>;   // a name, and the one it is read as

// A memory's geometry: its space (2^qubits dimensions), each concept's point (on the unit sphere), its cap's radius
// (cos rho) and whether the cap holds more than its own point -- in the order of the concepts -- and the bits a
// coordinate each point is kept in (2, 3, 4, 6, 8, 12, 16, or 32: as floats; `bits`: the most of them).
// A point's bits a coordinate, by the code its head byte keeps (codes 0-5 as capsule-geometry-5 first wrote them; 12
// and 16 added after, codes 6 and 7); kWidths: the widths in the order a point is given more. (20 and 24 bits were
// tried: on 1 MB of text no point took them -- a point 16 bits do not hold needs a float's own.)
inline constexpr int kBits[] = {2, 3, 4, 6, 8, 32, 12, 16};
inline constexpr std::uint8_t kWidths[] = {0, 1, 2, 3, 4, 6, 7, 5};
inline constexpr std::uint8_t kCodes = 8;
// The code of the fewest bits at least `bits`; the code of the next more bits than `code`'s (itself at the most).
inline std::uint8_t codeFor(int bits) {
  for (const std::uint8_t c : kWidths)
    if (kBits[c] >= bits) return c;
  return 5;
}
inline std::uint8_t widerCode(std::uint8_t code) {
  for (std::size_t k = 0; k + 1 < sizeof kWidths; ++k)
    if (kWidths[k] == code) return kWidths[k + 1];
  return code;
}
struct Geometry {
  int qubits = 6, bits = 32;
  std::vector<float> point, radius;
  std::vector<std::uint8_t> wide;
  std::vector<std::uint8_t> bitsOf;   // each point's bits (none: `bits` for all)
  int bitsAt(std::size_t i) const { return i < bitsOf.size() ? int(bitsOf[i]) : bits; }
  std::size_t dims() const { return std::size_t(1) << qubits; }
  bool of(std::size_t concepts) const { return concepts > 0 && point.size() == concepts * dims() && radius.size() == concepts && wide.size() == concepts; }
};

struct Capsule {
  std::vector<std::string> concepts;               // names, sorted: each a label of a point and its cap
  std::vector<std::string> said;                   // how each concept is said, where not as its name ("" if so)
  Aliases aliases;                                 // the names read as another concept, sorted (grouped by meaning)
  std::vector<std::string> operators;              // names, sorted: verbs, roles ("!", "@in"), modifiers ("+green")
  std::map<std::string, Chain> definitions;        // an operator defined as others composed
  std::map<std::string, std::uint32_t> compiled;   // a definition's own operator
  std::vector<Fact> facts;                         // each once, grouped by concept: a reflection between two points
  Geometry geometry;                               // the points and the caps (none: a capsule not learned yet)
};

// What the canonical order moved: each old concept's and operator's new place.
struct Moved {
  std::vector<std::uint32_t> concepts, operators;
};
// The canonical order: names sorted, every index moved with them, facts sorted by subject, turns, object --
// each concept's facts together. What a capsule holds then depends on what was said, not on the order it came in.
inline Moved canonical(Capsule& c) {
  const auto order = [](const std::vector<std::string>& names) {   // old place of each new place, and new of each old
    std::vector<std::uint32_t> from(names.size()), to(names.size());
    for (std::uint32_t i = 0; i < from.size(); ++i) from[i] = i;
    std::sort(from.begin(), from.end(), [&](std::uint32_t a, std::uint32_t b) { return names[a] < names[b]; });
    for (std::uint32_t i = 0; i < from.size(); ++i) to[from[i]] = i;
    return std::make_pair(from, to);
  };
  const auto [cFrom, cTo] = order(c.concepts);
  const auto [pFrom, pTo] = order(c.operators);
  if (c.geometry.of(c.concepts.size())) {   // every row moved with its name
    Geometry& g = c.geometry;
    const std::size_t D = g.dims();
    const Geometry was = g;
    for (std::size_t i = 0; i < cFrom.size(); ++i) {
      std::copy(&was.point[cFrom[i] * D], &was.point[cFrom[i] * D] + D, &g.point[i * D]);
      g.radius[i] = was.radius[cFrom[i]], g.wide[i] = was.wide[cFrom[i]];
      if (!was.bitsOf.empty()) g.bitsOf[i] = was.bitsOf[cFrom[i]];
    }
  }
  const auto names = [](std::vector<std::string>& v, const std::vector<std::uint32_t>& from) {
    if (v.size() != from.size()) return;
    std::vector<std::string> out(v.size());
    for (std::size_t i = 0; i < from.size(); ++i) out[i] = std::move(v[from[i]]);
    v.swap(out);
  };
  c.said.resize(c.concepts.size());
  names(c.concepts, cFrom), names(c.said, cFrom), names(c.operators, pFrom);
  const auto aliases = [](Aliases& a, const std::vector<std::uint32_t>& to) {
    for (auto& [name, at] : a) at = to[at];
    std::sort(a.begin(), a.end());
  };
  aliases(c.aliases, cTo);
  for (Fact& f : c.facts) {
    f.s = cTo[f.s], f.o = cTo[f.o];
    for (int t = 0; t < f.n; ++t) f.turn[t].part = pTo[f.turn[t].part];
  }
  std::sort(c.facts.begin(), c.facts.end(), [](const Fact& a, const Fact& b) {
    if (a.s != b.s) return a.s < b.s;
    for (int t = 0; t < std::min(a.n, b.n); ++t) {
      if (a.turn[t].part != b.turn[t].part) return a.turn[t].part < b.turn[t].part;
      if (a.turn[t].back != b.turn[t].back) return b.turn[t].back;
    }
    if (a.n != b.n) return a.n < b.n;
    return a.o < b.o;
  });
  for (auto& [name, chain] : c.definitions)
    for (Turns& t : chain)
      for (Turn& x : t) x.part = pTo[x.part];
  for (auto& [name, part] : c.compiled) part = pTo[part];
  return {cTo, pTo};
}

// ---- the capsule as bytes, in the canonical order: every number a varint (7 bits a byte, low first), every sorted
// list of names front-coded (what it shares with the name before it, then the rest), the facts each concept's
// together (a subject as its step on from the one before); then the geometry: its qubits (0: none), and for each
// concept a byte (whether its cap is wide; its point's bits), its point (compute's pack) and, for a wide cap, its radius (a float):
// a cap of its point alone has the radius its point gives it (radiusOf), so none is kept.
inline constexpr char kMagic[] = "CAPS5";

// The radius of a cap of its point alone, from x . x (in doubles, in order): the float just below it -- compute's
// below(dot(x, x)), what the learning gives such a cap -- so the point holds itself and nothing a float's step from it.
inline float radiusOf(double xx) {
  float f = float(xx);
  if (double(f) > xx) f = std::nextafter(f, -2.0f);
  return std::nextafter(f, -2.0f);
}
inline std::string encode(const Capsule& c) {
  std::string b;
  const auto put = [&](const void* p, std::size_t n) { b.append(static_cast<const char*>(p), n); };
  const auto num = [&](std::uint64_t v) {
    do {
      std::uint8_t x = std::uint8_t(v & 0x7f) | (v > 0x7f ? 0x80 : 0);
      put(&x, 1), v >>= 7;
    } while (v);
  };
  const auto str = [&](const std::string& v) { num(v.size()), put(v.data(), v.size()); };
  const auto sorted = [&](const auto& names, auto nameOf) {   // front-coded: shared with the one before, then the rest
    std::string_view last;
    for (const auto& x : names) {
      const std::string& n = nameOf(x);
      std::size_t same = 0;
      while (same < last.size() && same < n.size() && last[same] == n[same]) ++same;
      num(same), num(n.size() - same), put(n.data() + same, n.size() - same), last = n;
    }
  };
  const auto self = [](const std::string& n) -> const std::string& { return n; };
  const auto first = [](const auto& a) -> const std::string& { return a.first; };
  const auto turn = [&](const Turn& t) { num(std::uint64_t(t.part) << 1 | (t.back ? 1 : 0)); };
  put(kMagic, 5);
  num(c.concepts.size()), num(c.aliases.size()), num(c.operators.size());
  num(c.definitions.size()), num(c.compiled.size()), num(c.facts.size());
  sorted(c.concepts, self);
  for (std::size_t i = 0; i < c.concepts.size(); ++i) str(i < c.said.size() ? c.said[i] : std::string());
  sorted(c.aliases, first);
  for (const auto& a : c.aliases) num(a.second);
  sorted(c.operators, self);
  for (const auto& [n, chain] : c.definitions) {
    str(n), num(chain.size());
    for (const Turns& t : chain) {
      num(t.size());
      for (const Turn& x : t) turn(x);
    }
  }
  for (const auto& [n, part] : c.compiled) str(n), num(part);
  std::uint32_t last = 0;
  for (const Fact& f : c.facts) {   // sorted by subject: each its step on from the one before
    num(f.s - last), num(f.o), num(f.n), last = f.s;
    for (int t = 0; t < f.n; ++t) turn(f.turn[t]);
  }
  const Geometry& g = c.geometry;
  if (!g.of(c.concepts.size())) return num(0), b;   // no geometry
  num(std::uint64_t(g.qubits));
  const std::size_t D = g.dims();
  std::vector<std::uint8_t> row(kern::packedBytes(D, 32));
  for (std::size_t i = 0; i < c.concepts.size(); ++i) {   // a byte (whether its cap is wide, and its bits), its point, its radius
    const std::uint8_t code = codeFor(g.bitsAt(i));
    const std::uint8_t head = std::uint8_t((g.wide[i] ? 1 : 0) | code << 1);
    put(&head, 1);
    kern::pack(&g.point[i * D], D, kBits[code], row.data()), put(row.data(), kern::packedBytes(D, kBits[code]));
    if (g.wide[i]) put(&g.radius[i], 4);   // a cap of its point alone: its radius follows from the point (radiusOf)
  }
  return b;
}

// Bytes read back as a capsule: every count checked against the bytes there are, every index against what it names,
// each name once (as a concept's or an alias) and each fact once, in their order, the bytes ending where the capsule
// does. `out` as it was unless the whole capsule is good.
inline bool decode(std::string_view b, Capsule& out) {
  std::size_t at = 0;
  bool ok = true;
  const auto get = [&](void* p, std::size_t n) {
    if (!ok || n > b.size() - at) return ok = false, void();
    std::memcpy(p, b.data() + at, n), at += n;
  };
  const auto num = [&]() -> std::uint64_t {
    std::uint64_t v = 0;
    for (int shift = 0; ok; shift += 7) {
      std::uint8_t x = 0;
      get(&x, 1);
      if (!ok || shift > 63 || (shift == 63 && (x & 0x7e))) return ok = false, 0;
      v |= std::uint64_t(x & 0x7f) << shift;
      if (!(x & 0x80)) return v;
    }
    return 0;
  };
  const auto count = [&](std::size_t least) {   // no more things, each `least` bytes at the least, than there is room for
    const std::uint64_t n = num();
    if (ok && n > (b.size() - at) / std::max<std::size_t>(1, least)) ok = false;
    return ok ? std::size_t(n) : 0;
  };
  const auto str = [&] {
    std::string v(count(1), '\0');
    get(v.data(), v.size());
    return v;
  };
  const auto sorted = [&](std::size_t n) {   // front-coded names, each after the one before it
    std::vector<std::string> v;
    for (std::size_t i = 0; ok && i < n; ++i) {
      const std::size_t same = std::size_t(num());
      if (!ok || same > (v.empty() ? 0 : v.back().size())) return ok = false, v;
      std::string name = v.empty() ? std::string() : v.back().substr(0, same);
      name += str();
      if (name.empty() || (!v.empty() && !(v.back() < name))) return ok = false, v;   // sorted, each once
      v.push_back(std::move(name));
    }
    return v;
  };
  char magic[5] = {};
  get(magic, 5);
  if (!ok || std::string_view(magic, 5) != std::string_view(kMagic, 5)) return false;
  const std::size_t C = count(3), A = count(2), P = count(2), DF = count(4), K = count(2), F = count(3);
  if (!ok) return false;
  Capsule c;
  c.concepts = sorted(C);
  for (std::size_t i = 0; ok && i < C; ++i) c.said.push_back(str());
  for (auto& name : sorted(A)) c.aliases.push_back({std::move(name), 0});
  for (auto& x : c.aliases) {
    x.second = std::uint32_t(num());
    if (x.second >= C) ok = false;
  }
  c.operators = sorted(P);
  if (!ok) return false;
  for (const auto& [name, to] : c.aliases)   // a name is one name, once
    if (std::binary_search(c.concepts.begin(), c.concepts.end(), name)) return false;
  const auto turn = [&] {
    const std::uint64_t v = num();
    Turn t;
    t.part = std::uint32_t(v >> 1), t.back = v & 1;
    if ((v >> 1) >= P) ok = false;
    return t;
  };
  for (std::size_t i = 0; ok && i < DF; ++i) {
    std::string n = str();
    Chain chain(count(1));
    for (Turns& t : chain) {
      t.resize(count(1));
      for (Turn& x : t) x = turn();
    }
    if (n.empty() || chain.empty() || !c.definitions.emplace(std::move(n), std::move(chain)).second) ok = false;
  }
  for (std::size_t i = 0; ok && i < K; ++i) {
    std::string n = str();
    const std::uint64_t part = num();
    if (part >= P || !c.compiled.emplace(std::move(n), std::uint32_t(part)).second) ok = false;
  }
  c.facts.resize(F);
  std::unordered_set<std::string> seen;
  std::uint64_t last = 0;
  for (Fact& f : c.facts) {
    if (!ok) break;
    const std::uint64_t s = last + num(), o = num(), n = num();
    if (!ok || s >= C || o >= C || n == 0 || n > std::uint64_t(kTurns)) {
      ok = false;
      break;
    }
    f.s = std::uint32_t(s), f.o = std::uint32_t(o), f.n = std::uint8_t(n), last = s;
    std::string key = std::to_string(f.s) + ' ' + std::to_string(f.o);
    for (int t = 0; ok && t < f.n; ++t) {
      f.turn[t] = turn();
      key += ' ' + std::to_string(f.turn[t].part) + (f.turn[t].back ? "^" : "");
    }
    if (ok && !seen.insert(std::move(key)).second) ok = false;   // each fact once
  }
  if (const std::uint64_t Q = num(); ok && Q != 0) {   // its geometry
    if (C == 0 || Q < 6 || Q > 10) return false;   // no space a memory lies in
    Geometry& g = c.geometry;
    g.qubits = int(Q), g.bits = 2;
    const std::size_t D = g.dims();
    if (C > (b.size() - at) / (kern::packedBytes(D, 2) + 1)) return false;
    g.point.resize(C * D), g.radius.resize(C), g.wide.resize(C), g.bitsOf.resize(C);
    std::vector<std::uint8_t> row(kern::packedBytes(D, 32));
    for (std::size_t i = 0; ok && i < C; ++i) {
      std::uint8_t head = 0;
      get(&head, 1);
      if (!ok || (head >> 1) >= kCodes) return false;
      const int bits = kBits[head >> 1];
      g.wide[i] = head & 1, g.bitsOf[i] = std::uint8_t(bits), g.bits = std::max(g.bits, bits);
      get(row.data(), kern::packedBytes(D, bits));
      if (ok) kern::unpack(row.data(), D, bits, &g.point[i * D]);
      double n = 0;
      for (std::size_t k = 0; ok && k < D; ++k) ok = std::isfinite(g.point[i * D + k]), n += double(g.point[i * D + k]) * g.point[i * D + k];
      if (g.wide[i]) get(&g.radius[i], 4);
      else g.radius[i] = radiusOf(n);
      ok = ok && std::isfinite(g.radius[i]) && std::fabs(g.radius[i]) <= 1 && std::fabs(n - 1) < 1e-3;   // a point on the sphere
    }
  }
  if (!ok || at != b.size()) return false;   // the capsule whole, and nothing after it
  canonical(c);   // as kept, whatever wrote it
  out = std::move(c);
  return true;
}

}  // namespace capsule
