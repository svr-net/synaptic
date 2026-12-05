// qecga/names.hpp -- names as capsules of the multivector elliptic CGA engine, and the facts between them as rotors
// under named predicates: the memory the English program's grammar (qecga/grammar.hpp), its automata and its rules'
// actions (qecga/acts.hpp) are each held in.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "qecga/store.hpp"

namespace qecga {

// Names as capsules and the facts between them as rotors under named predicates.
class Names {
 public:
  explicit Names(std::uint16_t domain) : domain_(domain) { store.keepTurns = false; }   // each step deduced once, its result kept
  Store store;

  std::uint64_t made(const std::string& n) {
    if (const auto it = at_.find(n); it != at_.end()) return it->second;
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : n) h = (h ^ c) * 1099511628211ULL;
    std::uint64_t id = field::pack(domain_, 0, std::uint32_t(mix(h)));
    while (store.has(id)) id = field::pack(domain_, 0, field::entity(id) + 1);   // a fold shared: the next key
    store.put(Capsule::make(store.space, id, n));
    at_[n] = id, name_[id] = n;
    return id;
  }
  std::uint64_t found(const std::string& n) const {
    const auto it = at_.find(n);
    return it == at_.end() ? 0 : it->second;
  }
  bool holds(const std::string& n) const { return at_.count(n) != 0; }
  // Whether a capsule is the subject of a fact: some rotor of the memory carries its point.
  bool says(std::uint64_t id) const { return id && store.has(id) && !store.factsOf(id).empty(); }
  // Each name held, and its capsule.
  template <class F>
  void each(F&& f) const {
    for (const auto& [n, id] : at_) f(n, id);
  }
  const std::string& name(std::uint64_t id) const { return name_.at(id); }
  std::uint16_t predicate(const std::string& v) {
    if (const auto it = pred_.find(v); it != pred_.end()) return it->second;
    const auto p = std::uint16_t(pred_.size() + 1);
    store.predicates[p] = v;
    return pred_[v] = p;
  }
  std::uint16_t predicateFound(const std::string& v) const {
    const auto it = pred_.find(v);
    return it == pred_.end() ? 0 : it->second;
  }
  void fact(const std::string& s, const std::string& v, const std::string& o) { store.fact({made(s), predicate(v), made(o), 0, 1}); }

  // The capsules s's point lands in, carried by the rotors of its facts under v: each where the carried point lies in
  // the capsule's cap (the conformal test); the reverse (abduced) carries o's point back by the reversed rotors.
  std::vector<std::uint64_t> deduced(std::uint64_t s, const std::string& v) const { return step(s, v, false); }
  std::vector<std::uint64_t> abduced(std::uint64_t o, const std::string& v) const { return step(o, v, true); }

 private:
  std::uint16_t domain_;
  std::unordered_map<std::string, std::uint64_t> at_;
  std::unordered_map<std::uint64_t, std::string> name_;
  std::unordered_map<std::string, std::uint16_t> pred_;

  std::vector<std::uint64_t> step(std::uint64_t from, const std::string& v, bool back) const {
    const std::uint16_t p = predicateFound(v);
    return p ? store.landed(from, p, back) : std::vector<std::uint64_t>{};
  }
};

}  // namespace qecga
