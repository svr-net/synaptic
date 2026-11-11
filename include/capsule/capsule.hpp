// capsule -- the unit of knowledge, in the form of meaning.
//
// A capsule holds what is said of what: concepts, operators, and the facts between them -- each fact once, in which
// role and with which polarity (its operator's turns: a verb, its denial "!", its role "@in"), grouped by concept --
// and the definitions said of operators. Nothing else but the size of its space: no point, no cap, no sphere. The elliptic CGA geometry follows
// from the names and the facts (compute's geometric learning: each concept's point from its name's place, moved by
// what is said of it; each fact one reflection), so a memory taken from a capsule settles it again. It holds no text
// and no order of anything said: names sorted, facts grouped by concept, so the same meaning, said in any order or
// many times, is the same capsule, byte for byte. It counts nothing and links to nothing.
//
// Within a bound (a thousandth of the text read) a capsule is grouped by meaning: the concepts that settled together
// are one concept, the others' names read as it (`aliases`), their facts one fact; and of the facts between the
// groups, as many as the bound holds.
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

namespace capsule {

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

struct Capsule {
  std::vector<std::string> concepts;               // names, sorted
  std::vector<std::string> said;                   // how each concept is said, where not as its name ("" if so)
  Aliases aliases;                                 // the names read as another concept, sorted (grouped by meaning)
  std::vector<std::string> operators;              // names, sorted: verbs, roles ("!", "@in"), modifiers ("+green")
  std::map<std::string, Chain> definitions;        // an operator defined as others composed
  std::map<std::string, std::uint32_t> compiled;   // a definition's own operator
  std::vector<Fact> facts;                         // each once, grouped by concept
  int qubits = 6;                                  // the space its memory last settled in (2^qubits dimensions): where
                                                   // settling it again begins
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
// together (a subject as its step on from the one before).
inline constexpr char kMagic[] = "CAPS3";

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
  put(kMagic, 5), num(std::uint64_t(c.qubits));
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
  const std::uint64_t Q = num();
  if (!ok || Q < 6 || Q > 10) return false;   // no space a memory settles in
  const std::size_t C = count(3), A = count(2), P = count(2), DF = count(4), K = count(2), F = count(3);
  if (!ok) return false;
  Capsule c;
  c.qubits = int(Q);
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
  if (!ok || at != b.size()) return false;   // the capsule whole, and nothing after it
  canonical(c);   // as kept, whatever wrote it
  out = std::move(c);
  return true;
}

}  // namespace capsule
