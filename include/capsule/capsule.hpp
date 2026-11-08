// capsule -- the unit of knowledge, in the form of meaning.
//
// A capsule holds what is said of what: concepts, operators, and the facts between them -- each fact once, in which
// role and with which polarity (its operator's turns: a verb, its denial "!", its role "@in"), grouped by concept --
// and the definitions said of operators. Everything sits in the elliptic CGA space: a concept a point with its cap, an
// operator kSpheres spheres to reflect in (compute's network state). It holds no text and no order of anything said:
// names sorted, facts grouped by concept, so the same meaning, said in any order or many times, is the same capsule,
// byte for byte. It counts nothing and links to nothing.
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

struct Capsule {
  std::vector<std::string> concepts;               // names, sorted
  std::vector<std::string> said;                   // how each concept is said, where not as its name ("" if so)
  std::vector<std::string> operators;              // names, sorted: verbs, roles ("!", "@in"), modifiers ("+green")
  std::map<std::string, Chain> definitions;        // an operator defined as others composed
  std::map<std::string, std::uint32_t> compiled;   // a definition's own operator, learned
  std::vector<Fact> facts;                         // each once, grouped by concept
  net::State network;                              // a point and a cap per concept, kSpheres spheres per operator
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

// ---- the capsule as bytes: each field written as itself (little-endian; no struct's padding), in the canonical order
inline constexpr char kMagic[] = "CAPS1";

inline std::string encode(const Capsule& c) {
  std::string b;
  const auto put = [&](const void* p, std::size_t n) { b.append(static_cast<const char*>(p), n); };
  const auto u8 = [&](std::uint8_t v) { put(&v, 1); };
  const auto u32 = [&](std::uint32_t v) { put(&v, 4); };
  const auto u64 = [&](std::uint64_t v) { put(&v, 8); };
  const auto str = [&](const std::string& v) { u64(v.size()), put(v.data(), v.size()); };
  const auto turn = [&](const Turn& t) { u32(t.part), u8(t.back ? 1 : 0); };
  const auto floats = [&](const auto& v) { put(v.data(), v.size() * sizeof(float)); };
  put(kMagic, 5), u64(std::uint64_t(c.network.qubits));
  u64(c.concepts.size()), u64(c.operators.size()), u64(c.definitions.size()), u64(c.facts.size()), u64(c.compiled.size());
  for (std::size_t i = 0; i < c.concepts.size(); ++i) str(c.concepts[i]), str(i < c.said.size() ? c.said[i] : std::string());
  for (const auto& n : c.operators) str(n);
  for (const auto& [n, chain] : c.definitions) {
    str(n), u64(chain.size());
    for (const Turns& t : chain) {
      u64(t.size());
      for (const Turn& x : t) turn(x);
    }
  }
  for (const Fact& f : c.facts) {
    u32(f.s), u32(f.o), u8(f.n);
    for (int t = 0; t < f.n; ++t) turn(f.turn[t]);
  }
  for (const auto& [n, part] : c.compiled) str(n), u32(part);
  const net::State& s = c.network;
  floats(s.point), floats(s.radius), floats(s.mirror), floats(s.mirrorR);
  for (float v : {s.sharp, s.sharpPushed, s.reach, s.reachPushed, s.reachWay}) put(&v, 4);
  return b;
}

// Bytes read back as a capsule: every count checked against the bytes there are, every index against what it names,
// every number finite, each name and fact once, the bytes ending where the capsule does. `out` as it was unless the
// whole capsule is good.
inline bool decode(std::string_view b, Capsule& out) {
  std::size_t at = 0;
  bool ok = true;
  const auto get = [&](void* p, std::size_t n) {
    if (!ok || n > b.size() - at) return ok = false, void();
    std::memcpy(p, b.data() + at, n), at += n;
  };
  const auto u8 = [&] { std::uint8_t v = 0; get(&v, 1); return v; };
  const auto u32 = [&] { std::uint32_t v = 0; get(&v, 4); return v; };
  const auto u64 = [&] { std::uint64_t v = 0; get(&v, 8); return v; };
  const auto count = [&](std::size_t least) {   // no more things, each `least` bytes at the least, than there is room for
    const std::uint64_t n = u64();
    if (ok && n > (b.size() - at) / std::max<std::size_t>(1, least)) ok = false;
    return ok ? std::size_t(n) : 0;
  };
  const auto str = [&] {
    std::string v(count(1), '\0');
    get(v.data(), v.size());
    return v;
  };
  char magic[5] = {};
  get(magic, 5);
  if (!ok || std::string_view(magic, 5) != std::string_view(kMagic, 5)) return false;
  const std::uint64_t Q = u64();
  if (!ok || Q < std::uint64_t(net::kQubits) || Q > std::uint64_t(net::kMaxQubits)) return false;   // no space this machine has
  const std::size_t C = count(16), P = count(8), D = count(8), F = count(9), K = count(12);
  Capsule c;
  const auto distinct = [&](const std::vector<std::string>& v) {
    std::unordered_set<std::string_view> seen;
    for (const auto& s : v)
      if (s.empty() || !seen.insert(s).second) return false;   // a name is one name, once
    return true;
  };
  for (std::size_t i = 0; ok && i < C; ++i) c.concepts.push_back(str()), c.said.push_back(str());
  for (std::size_t i = 0; ok && i < P; ++i) c.operators.push_back(str());
  if (!ok || !distinct(c.concepts) || !distinct(c.operators)) return false;
  const auto turn = [&] {
    Turn t;
    t.part = u32();
    const std::uint8_t back = u8();
    if (t.part >= P || back > 1) ok = false;
    t.back = back == 1;
    return t;
  };
  for (std::size_t i = 0; ok && i < D; ++i) {
    std::string n = str();
    Chain chain(count(8));
    for (Turns& t : chain) {
      t.resize(count(5));
      for (Turn& x : t) x = turn();
    }
    if (n.empty() || chain.empty() || !c.definitions.emplace(std::move(n), std::move(chain)).second) ok = false;
  }
  c.facts.resize(F);
  std::unordered_set<std::string> seen;
  for (Fact& f : c.facts) {
    if (!ok) break;
    f.s = u32(), f.o = u32(), f.n = u8();
    if (f.s >= C || f.o >= C || f.n == 0 || f.n > kTurns) ok = false;
    std::string key = std::to_string(f.s) + ' ' + std::to_string(f.o);
    for (int t = 0; ok && t < f.n; ++t) {
      f.turn[t] = turn();
      key += ' ' + std::to_string(f.turn[t].part) + (f.turn[t].back ? "^" : "");
    }
    if (ok && !seen.insert(std::move(key)).second) ok = false;   // each fact once
  }
  for (std::size_t i = 0; ok && i < K; ++i) {
    std::string n = str();
    const std::uint32_t part = u32();
    if (part >= P || !c.compiled.emplace(std::move(n), part).second) ok = false;
  }
  if (!ok) return false;
  net::State& s = c.network;
  s.qubits = int(Q);
  const std::size_t dims = s.dims();
  const auto floats = [&](auto& v, std::size_t n) {
    if (!ok || n > (b.size() - at) / sizeof(float)) return ok = false, void();
    v.resize(n), get(v.data(), n * sizeof(float));
    for (float x : v) ok = ok && std::isfinite(x);
  };
  floats(s.point, C * dims), floats(s.radius, C);
  floats(s.mirror, P * net::kSpheres * dims), floats(s.mirrorR, P * net::kSpheres);
  for (float* v : {&s.sharp, &s.sharpPushed, &s.reach, &s.reachPushed, &s.reachWay}) get(v, 4);
  if (!ok || at != b.size()) return false;   // the capsule whole, and nothing after it
  net::signsFromPoints(s);
  canonical(c);   // as kept, whatever wrote it
  out = std::move(c);
  return true;
}

}  // namespace capsule
