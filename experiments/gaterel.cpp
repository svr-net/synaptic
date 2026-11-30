// gaterel -- gate programs per relation (the owner, 2026-11-30: "use the concept in programs with different concepts,
// not just one"): each verb (in its role) its own forest, a subject under its object; a concept's address is its path
// in every relation it is in. A fact is an edge of its relation's forest (an operator step of that relation's program);
// for the kind relations (be, kind), every ancestor's fact is implied too. Measured: facts held as edges, implied, kept
// as references; and the store's weight with no point, no verb sense and no per-fact verb stored.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <unordered_map>
#include "qecga/live.hpp"
using namespace qecga; using namespace qecga::live;
static std::size_t varint(std::uint64_t x) { std::size_t n = 1; while (x >= 128) x >>= 7, ++n; return n; }
int main(int argc, char** argv) {
  const double text = std::atof(argv[2]);
  std::string err; auto git = synstore::GitStore::open(argv[1], "", &err);
  std::vector<Entry> es; forEachCapsule(*git, "main", [&](Entry&& e) { es.push_back(std::move(e)); }, &err);
  std::sort(es.begin(), es.end(), [](const Entry& a, const Entry& b) { return a.cap.id < b.cap.id; });
  const auto verbs = verbsOf(*git, "main");
  std::set<std::uint16_t> kindOps;
  for (const auto& [p, v] : verbs) if ((v.verb == "be" || v.verb == "kind") && v.role.empty()) kindOps.insert(p);
  const std::size_t N = es.size();
  std::unordered_map<std::uint64_t, std::uint32_t> at; for (std::uint32_t i = 0; i < N; ++i) at[es[i].cap.id] = i;
  // each relation's facts: subject -> its objects (by key)
  std::map<std::uint16_t, std::map<std::uint32_t, std::vector<std::uint32_t>>> rel;
  std::size_t facts = 0, outside = 0, denied = 0;
  for (std::uint32_t i = 0; i < N; ++i)
    for (const auto& [p, o, pol] : es[i].out) {
      ++facts;
      if (!at.count(o) || at[o] == i) { ++outside; continue; }
      if (pol != 0) { ++denied; continue; }
      rel[p][i].push_back(at[o]);
    }
  std::size_t edges = 0, implied = 0, kept = 0, forestBytes = 0, keptBytes = 0, nodes = 0, forests = 0;
  std::size_t refBits = 1; while ((std::size_t(1) << refBits) < N) ++refBits;
  const std::size_t ref = (refBits + 7) / 8;
  for (auto& [p, subj] : rel) {
    ++forests;
    // the forest: each subject under one of its objects -- the one itself under another of its objects (the most
    // specific), else the first by key; never under its own descendant
    std::unordered_map<std::uint32_t, std::int64_t> parent;
    const auto ancestorOf = [&](std::uint32_t a, std::uint32_t b) {
      std::int64_t x = parent.count(b) ? parent[b] : -1;
      for (int g = 0; x >= 0 && g < 100000; ++g) { if (std::uint32_t(x) == a) return true; x = parent.count(std::uint32_t(x)) ? parent[std::uint32_t(x)] : -1; }
      return false;
    };
    for (auto& [s, os] : subj) {
      std::sort(os.begin(), os.end(), [&](std::uint32_t a, std::uint32_t b) { return es[a].cap.id < es[b].cap.id; });
      std::int64_t pick = -1;
      for (std::uint32_t o : os) {
        if (ancestorOf(s, o)) continue;
        bool specific = false;
        if (subj.count(o)) for (std::uint32_t q : subj.at(o)) specific = specific || (q != o && std::find(os.begin(), os.end(), q) != os.end());
        if (pick < 0 || specific) pick = o;
        if (specific) break;
      }
      parent[s] = pick;
    }
    std::set<std::uint32_t> members;
    for (auto& [s, os] : subj) { members.insert(s); for (std::uint32_t o : os) members.insert(o); }
    nodes += members.size();
    // its weight: each member once, depth first (its concept's number, and two bits of shape)
    forestBytes += varint(members.size()) + varint(p);
    for (std::uint32_t m : members) forestBytes += ref, (void)m;
    forestBytes += (2 * members.size() + 7) / 8;
    const bool transitive = kindOps.count(p);
    for (auto& [s, os] : subj)
      for (std::uint32_t o : os) {
        if (parent[s] == std::int64_t(o)) { ++edges; continue; }
        bool anc = false;
        if (transitive) anc = ancestorOf(o, s);
        if (anc) ++implied;
        else ++kept, keptBytes += ref;   // a further object of the subject in this relation: its number, by the subject
      }
  }
  keptBytes += denied * (ref + 3) + outside * (8 + 3);
  // spellings: each word once, a phrase as references; the keys (eight bytes each); each cap's radius as a double
  std::map<std::string, std::size_t> words; std::size_t refB = 0;
  for (const Entry& e : es) for (const std::string& w : wordsOf(e.phrase)) { auto [it, f] = words.try_emplace(w, words.size()); refB += varint(it->second); }
  std::size_t dict = 0; for (const auto& [w, k] : words) dict += w.size() + 1;
  const std::size_t spell = dict + refB + N, keys = 8 * N, radii = 8 * N;
  std::size_t verbNames = 0; for (const auto& [p, v] : verbs) verbNames += v.verb.size() + v.role.size() + 2;
  const double total = double(forestBytes + keptBytes + spell + keys + radii + verbNames);
  std::printf("facts %zu: %zu as forest edges, %zu implied by ancestry (kind), %zu kept as references, %zu denials, %zu to outside keys\n",
              facts, edges, implied, kept, denied, outside);
  std::printf("forests %zu, members %zu (a concept in %.2f relations on average)\n", forests, nodes, double(nodes) / double(N));
  std::printf("bytes: forests %zu, kept facts %zu, spellings %zu, keys %zu, cap radii %zu, verb names %zu; total %.0f = 1/%.2f of the source (%.0f)\n",
              forestBytes, keptBytes, spell, keys, radii, verbNames, total, text / total, text);
}
