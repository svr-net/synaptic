// capsule -- the unit of knowledge, in the form of meaning.
//
// A capsule holds what is said of what: concepts, operators, and the facts between them -- each fact once, in which
// role and with which polarity (its operator's turns: a verb, its denial "!", its role "@in"), grouped by concept --
// and the definitions said of operators. Everything sits in the elliptic CGA space: a concept a point with its cap, an
// operator kSpheres spheres to reflect in (compute's network state). It holds no text and no order of anything said:
// names sorted, facts grouped by concept, so the same meaning, said in any order or many times, is the same capsule,
// byte for byte. It counts nothing and links to nothing.
//
// Within a bound (a thousandth of the text read) a capsule keeps less of the same: its points and spheres in fewer
// bits (`bits`), its facts left out -- learned into the network, then let go -- and concepts grouped by meaning: a
// concept not kept is read as the kept cap its point lies in (`aliases`), an operator not kept as the kept one acting
// most like it (`operatorAliases`); or kept as where it lies -- a kept concept turned by kept operators, one of its own
// facts (`derived`: its point expands from theirs when read). The grammar's units -- concepts, operators,
// definitions -- are all still there.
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

#include "network_cga.hpp"

namespace capsule {

namespace net = compute::network;

inline constexpr int kTurns = net::kMirrors / net::kSpheres;   // the turns a fact composes, at most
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
// A concept kept as where it lies: its point is `base`'s turned by `turns` (at most two), its cap's radius its own.
struct Derived {
  std::uint32_t concept_ = 0, base = 0;
  Turns turns;
};

struct Capsule {
  std::vector<std::string> concepts;               // names, sorted: each a cap of its own
  std::vector<std::string> said;                   // how each concept is said, where not as its name ("" if so)
  Aliases aliases;                                 // the names read as another's cap, sorted
  std::vector<std::string> operators;              // names, sorted: verbs, roles ("!", "@in"), modifiers ("+green")
  Aliases operatorAliases;                         // the names read as another's operator, sorted
  std::map<std::string, Chain> definitions;        // an operator defined as others composed
  std::map<std::string, std::uint32_t> compiled;   // a definition's own operator, learned
  std::vector<Derived> derived;                    // concepts kept as where they lie, by concept
  std::vector<Fact> facts;                         // each once, grouped by concept (none within a bound)
  net::State network;                              // a point and a cap per concept, kSpheres spheres per operator
  int bits = 32;                                   // the bits of each coordinate kept (2 to 8; 32: as floats)
};

// What the canonical order moved: each old concept's and operator's new place.
struct Moved {
  std::vector<std::uint32_t> concepts, operators;
};
// The canonical order: names sorted, every row and index moved with them, facts sorted by subject, turns, object --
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
  const auto rows = [](auto& v, std::size_t width, const std::vector<std::uint32_t>& from) {
    if (v.size() < from.size() * width) return;
    auto out = v;
    for (std::size_t i = 0; i < from.size(); ++i) std::copy(&v[from[i] * width], &v[from[i] * width] + width, &out[i * width]);
    v.swap(out);
  };
  net::State& n = c.network;
  const std::size_t D = n.dims(), S = net::kSpheres;
  rows(n.point, D, cFrom), rows(n.radius, 1, cFrom), rows(n.sign, 1, cFrom);
  rows(n.mirror, S * D, pFrom), rows(n.mirrorR, S, pFrom);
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
  aliases(c.aliases, cTo), aliases(c.operatorAliases, pTo);
  for (Derived& d : c.derived) {
    d.concept_ = cTo[d.concept_], d.base = cTo[d.base];
    for (Turn& t : d.turns) t.part = pTo[t.part];
  }
  std::sort(c.derived.begin(), c.derived.end(), [](const Derived& a, const Derived& b) { return a.concept_ < b.concept_; });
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
// list of names front-coded (what it shares with the name before it, then the rest), every point and sphere's centre
// in `bits` bits a coordinate (compute's pack), every radius in 8 (as floats at 32 bits). The operators' spheres are
// written each once where that is smaller -- those that pack alike (an alphabet's letters, compute's alphabetOf) one
// row, each operator's then the letters it reads as.
inline constexpr char kMagic[] = "CAPS2";

inline std::string encode(const Capsule& c) {
  std::string b;
  const auto put = [&](const void* p, std::size_t n) { b.append(static_cast<const char*>(p), n); };
  const auto num = [&](std::uint64_t v) {
    do {
      const std::uint8_t x = std::uint8_t(v & 0x7f) | (v > 0x7f ? 0x80 : 0);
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
  const net::State& s = c.network;
  const std::size_t D = s.dims(), S = net::kSpheres;
  const int bits = c.bits >= 32 ? 32 : std::clamp(c.bits, 2, 8);
  put(kMagic, 5), num(std::uint64_t(s.qubits)), num(std::uint64_t(bits));
  num(c.concepts.size()), num(c.aliases.size()), num(c.operators.size()), num(c.operatorAliases.size());
  num(c.definitions.size()), num(c.compiled.size()), num(c.facts.size()), num(c.derived.size());
  sorted(c.concepts, self);
  for (std::size_t i = 0; i < c.concepts.size(); ++i) str(i < c.said.size() ? c.said[i] : std::string());
  sorted(c.aliases, first);
  for (const auto& a : c.aliases) num(a.second);
  sorted(c.operators, self);
  sorted(c.operatorAliases, first);
  for (const auto& a : c.operatorAliases) num(a.second);
  for (const auto& [n, chain] : c.definitions) {
    str(n), num(chain.size());
    for (const Turns& t : chain) {
      num(t.size());
      for (const Turn& x : t) turn(x);
    }
  }
  for (const auto& [n, part] : c.compiled) str(n), num(part);
  for (const Fact& f : c.facts) {
    num(f.s), num(f.o), num(f.n);
    for (int t = 0; t < f.n; ++t) turn(f.turn[t]);
  }
  std::vector<std::uint8_t> isDerived(c.concepts.size(), 0);
  for (const Derived& d : c.derived) {   // each in turn after the one before it: the gap, its base, its turns
    num(d.concept_), num(d.base), num(d.turns.size());
    for (const Turn& t : d.turns) turn(t);
    isDerived[d.concept_] = 1;
  }
  std::vector<std::uint8_t> row(net::packedBytes(D, bits));
  const auto rowOf = [&](const float* x) { net::pack(x, D, bits, row.data()), put(row.data(), row.size()); };
  const auto radius = [&](float r) {
    if (bits == 32) return put(&r, 4);
    const std::int8_t q = net::packRadius(r);
    put(&q, 1);
  };
  for (std::size_t i = 0; i < c.concepts.size(); ++i) {
    if (!isDerived[i]) rowOf(&s.point[i * D]);
    radius(s.radius[i]);
  }
  // the spheres: as they come, or each that packs alike once and the letters each operator reads as
  std::vector<std::string> spheres(c.operators.size() * S);
  std::map<std::string, std::uint32_t> letter;
  std::size_t lettered = 0;
  for (std::size_t j = 0; j < spheres.size(); ++j) {
    const std::size_t at = b.size();
    rowOf(&s.mirror[j * D]), radius(s.mirrorR[j]);
    spheres[j] = b.substr(at), b.resize(at);
    if (letter.emplace(spheres[j], std::uint32_t(letter.size())).second) lettered += spheres[j].size();
  }
  std::string indices;
  for (const auto& sp : spheres)
    for (std::uint64_t v = letter.at(sp);; v >>= 7) {
      indices += char(std::uint8_t(v & 0x7f) | (v > 0x7f ? 0x80 : 0));
      if (v <= 0x7f) break;
    }
  const bool shared = lettered + indices.size() < spheres.size() * (spheres.empty() ? 0 : spheres[0].size());
  num(shared ? letter.size() : 0);
  if (shared) {
    std::vector<const std::string*> byLetter(letter.size());
    for (const auto& [sp, k] : letter) byLetter[k] = &sp;
    for (const std::string* sp : byLetter) b += *sp;
    b += indices;
  } else {
    for (const auto& sp : spheres) b += sp;
  }
  for (float v : {s.sharp, s.sharpPushed, s.reach, s.reachPushed, s.reachWay}) put(&v, 4);
  return b;
}

// Bytes read back as a capsule: every count checked against the bytes there are, every index against what it names,
// every number finite, each name once (as a concept's or an alias, an operator's or an alias) and each fact once, the
// bytes ending where the capsule does. `out` as it was unless the whole capsule is good.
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
  const std::uint64_t Q = num(), bits = num();
  if (!ok || Q < std::uint64_t(net::kQubits) || Q > std::uint64_t(net::kMaxQubits)) return false;   // no space this machine has
  if (bits != 32 && (bits < 2 || bits > 8)) return false;
  const std::size_t C = count(3), A = count(2), P = count(2), PA = count(2), DF = count(4), K = count(2), F = count(3), DV = count(3);
  if (!ok) return false;
  Capsule c;
  c.bits = int(bits);
  c.concepts = sorted(C);
  for (std::size_t i = 0; ok && i < C; ++i) c.said.push_back(str());
  const auto aliases = [&](std::size_t n, std::size_t of) {
    Aliases a;
    for (auto& name : sorted(n)) a.push_back({std::move(name), 0});
    for (auto& x : a) {
      x.second = std::uint32_t(num());
      if (x.second >= of) ok = false;
    }
    return a;
  };
  c.aliases = aliases(A, C);
  c.operators = sorted(P);
  c.operatorAliases = aliases(PA, P);
  if (!ok) return false;
  const auto distinct = [](const std::vector<std::string>& heads, const Aliases& a) {   // a name is one name, once
    for (const auto& [name, to] : a)
      if (std::binary_search(heads.begin(), heads.end(), name)) return false;
    return true;
  };
  if (!distinct(c.concepts, c.aliases) || !distinct(c.operators, c.operatorAliases)) return false;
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
  for (Fact& f : c.facts) {
    if (!ok) break;
    const std::uint64_t s = num(), o = num(), n = num();
    if (s >= C || o >= C || n == 0 || n > std::uint64_t(kTurns)) ok = false;
    f.s = std::uint32_t(s), f.o = std::uint32_t(o), f.n = std::uint8_t(n);
    std::string key = std::to_string(f.s) + ' ' + std::to_string(f.o);
    for (int t = 0; ok && t < f.n; ++t) {
      f.turn[t] = turn();
      key += ' ' + std::to_string(f.turn[t].part) + (f.turn[t].back ? "^" : "");
    }
    if (ok && !seen.insert(std::move(key)).second) ok = false;   // each fact once
  }
  std::vector<std::uint8_t> isDerived(C, 0);
  for (std::size_t i = 0; ok && i < DV; ++i) {
    Derived d;
    const std::uint64_t at = num(), base = num(), n = num();
    if (!ok || at >= C || base >= C || n == 0 || n > 2 || isDerived[at]) return false;
    d.concept_ = std::uint32_t(at), d.base = std::uint32_t(base), d.turns.resize(n);
    for (Turn& t : d.turns) t = turn();
    isDerived[at] = 1;
    c.derived.push_back(std::move(d));
  }
  for (const Derived& d : c.derived)
    if (isDerived[d.base]) return false;   // from a concept kept as its own point
  if (!ok) return false;
  net::State& s = c.network;
  s.qubits = int(Q);
  const std::size_t D = s.dims(), S = net::kSpheres, rowBytes = net::packedBytes(D, int(bits)) + (bits == 32 ? 4 : 1);
  if (C - DV > (b.size() - at) / rowBytes) return false;
  std::vector<std::uint8_t> row(net::packedBytes(D, int(bits)));
  const auto rowOf = [&](float* x) {
    get(row.data(), row.size());
    if (ok) net::unpack(row.data(), D, int(bits), x);
    for (std::size_t i = 0; ok && i < D; ++i) ok = std::isfinite(x[i]);
  };
  const auto radius = [&](float& r) {
    if (bits == 32) return get(&r, 4), void(ok = ok && std::isfinite(r) && std::fabs(r) <= 1);
    std::int8_t q = 0;
    get(&q, 1);
    r = net::unpackRadius(q);
  };
  s.point.resize(C * D), s.radius.resize(C), s.mirror.resize(P * S * D), s.mirrorR.resize(P * S);
  for (std::size_t i = 0; ok && i < C; ++i) {
    if (!isDerived[i]) rowOf(&s.point[i * D]);
    radius(s.radius[i]);
  }
  const std::size_t letters = std::size_t(num());   // 0: the spheres as they come; else an alphabet, then each one's letter
  if (!ok || letters > P * S || (letters ? letters : P * S) > (b.size() - at) / rowBytes) return false;
  if (letters == 0) {
    for (std::size_t j = 0; ok && j < P * S; ++j) rowOf(&s.mirror[j * D]), radius(s.mirrorR[j]);
  } else {
    std::vector<float> centre(letters * D), r(letters);
    for (std::size_t m = 0; ok && m < letters; ++m) rowOf(&centre[m * D]), radius(r[m]);
    for (std::size_t j = 0; ok && j < P * S; ++j) {
      const std::uint64_t m = num();
      if (m >= letters) return false;
      std::copy(&centre[m * D], &centre[m * D] + D, &s.mirror[j * D]), s.mirrorR[j] = r[m];
    }
  }
  for (float* v : {&s.sharp, &s.sharpPushed, &s.reach, &s.reachPushed, &s.reachWay}) get(v, 4), ok = ok && std::isfinite(*v);
  if (!ok || at != b.size()) return false;   // the capsule whole, and nothing after it
  net::inSpace(s.qubits, [&](auto l) {   // the concepts kept as where they lie: their bases' points turned
    constexpr int L = decltype(l)::value;
    for (const Derived& d : c.derived) {
      std::vector<float> x(&s.point[std::size_t(d.base) * D], &s.point[std::size_t(d.base) * D] + D), y(D);
      for (const Turn& t : d.turns) {
        const float* sp[S];
        float rr[S];
        for (std::size_t k = 0; k < S; ++k) {
          const std::size_t j = std::size_t(t.part) * S + (t.back ? S - 1 - k : k);
          sp[k] = &s.mirror[j * D], rr[k] = s.mirrorR[j];
        }
        net::through<L>(sp, rr, int(S), x.data(), y.data());
        x.swap(y);
      }
      std::copy(x.begin(), x.end(), &s.point[std::size_t(d.concept_) * D]);
    }
  });
  net::signsFromPoints(s);
  canonical(c);   // as kept, whatever wrote it
  out = std::move(c);
  return true;
}

}  // namespace capsule
