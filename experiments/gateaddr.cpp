// gateaddr -- the store as gate programs (the owner, 2026-11-29: "exponential expansion 2^n = exp(n ln 2), quantum gate
// instructions"). Each concept is placed by a program from the root: at each level a slot rotation R_k then a dilation
// by 2 = exp(ln 2) toward the parent (its cap inside the parent's cap, its siblings' caps apart). A kind fact "s be o"
// holds where o's program is a prefix of s's -- its cap holds s's (composition: the chain V2 V1 inside V1) -- and is not
// stored. Measured: how many kind facts the tree implies, that the cap test agrees with the prefix test where doubles
// resolve it, and what the store weighs as programs (tree, facts as references, spellings) against the source.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include "qecga/live.hpp"
#include "qecga/sphere.hpp"
using namespace qecga; using namespace qecga::live;
namespace S = qecga::sphere;
static std::size_t varint(std::uint64_t x) { std::size_t n = 1; while (x >= 128) x >>= 7, ++n; return n; }
int main(int argc, char** argv) {
  const double text = std::atof(argv[2]);
  const std::size_t D = 8;   // S^7
  std::string err; auto git = synstore::GitStore::open(argv[1], "", &err);
  std::vector<Entry> es; forEachCapsule(*git, "main", [&](Entry&& e) { es.push_back(std::move(e)); }, &err);
  std::sort(es.begin(), es.end(), [](const Entry& a, const Entry& b) { return a.cap.id < b.cap.id; });
  const auto verbs = verbsOf(*git, "main");
  std::set<std::uint16_t> kindOps;
  for (const auto& [p, v] : verbs) if ((v.verb == "be" || v.verb == "kind") && v.role.empty()) kindOps.insert(p);
  const std::size_t N = es.size();
  std::unordered_map<std::uint64_t, std::uint32_t> at; for (std::uint32_t i = 0; i < N; ++i) at[es[i].cap.id] = i;
  std::vector<std::set<std::uint32_t>> kinds(N);
  std::size_t facts = 0, kindFacts = 0;
  for (std::uint32_t i = 0; i < N; ++i)
    for (const auto& [p, o, pol] : es[i].out) {
      if (!at.count(o) || at[o] == i) continue;
      ++facts;
      if (pol == 0 && kindOps.count(p)) kinds[i].insert(at[o]), ++kindFacts;
    }
  // ---- the tree: each concept's parent one of its kinds -- the most specific (a kind that is itself a kind of another
  // of them), never one of its own descendants; ties by key (an experiment's choice, for the owner)
  std::vector<std::int64_t> parent(N, -1);
  std::vector<std::vector<std::uint32_t>> children(N);
  const auto ancestorOf = [&](std::uint32_t a, std::uint32_t b) {   // a above b on the tree so far
    for (std::int64_t x = parent[b]; x >= 0; x = parent[std::size_t(x)]) if (std::uint32_t(x) == a) return true;
    return false;
  };
  for (std::uint32_t i = 0; i < N; ++i) {
    std::int64_t pick = -1;
    for (std::uint32_t k : kinds[i]) {
      if (k == i || ancestorOf(i, k)) continue;   // a loop: kept as a fact
      bool specific = false;
      for (std::uint32_t j : kinds[i]) specific = specific || (j != k && kinds[k].count(j));
      if (pick < 0 || (specific && !kinds[std::size_t(pick)].empty() && !kinds[k].empty())) pick = k;
      if (specific) { pick = k; break; }
    }
    parent[i] = pick;
  }
  // a cycle can still close through later choices: cut where it does (the concept then hangs from the root)
  for (std::uint32_t i = 0; i < N; ++i) { std::set<std::uint32_t> seen{i}; for (std::int64_t x = parent[i]; x >= 0; x = parent[std::size_t(x)]) if (!seen.insert(std::uint32_t(x)).second) { parent[i] = -1; break; } }
  std::vector<std::uint32_t> roots;
  for (std::uint32_t i = 0; i < N; ++i) (parent[i] >= 0 ? children[std::size_t(parent[i])] : roots).push_back(i);
  // ---- programs: each concept's slots from the root (one root above every top concept)
  std::vector<std::vector<std::uint32_t>> prog(N);
  std::vector<std::uint32_t> depth(N, 0);
  std::function<void(std::uint32_t, const std::vector<std::uint32_t>&)> walk = [&](std::uint32_t c, const std::vector<std::uint32_t>& pr) {
    prog[c] = pr;
    for (std::uint32_t k = 0; k < children[c].size(); ++k) { auto next = pr; next.push_back(k); walk(children[c][k], next); }
  };
  for (std::uint32_t k = 0; k < roots.size(); ++k) walk(roots[k], {k});
  std::size_t maxDepth = 0; for (const auto& p : prog) maxDepth = std::max(maxDepth, p.size());
  const auto prefix = [&](std::uint32_t o, std::uint32_t s) { return prog[o].size() < prog[s].size() && std::equal(prog[o].begin(), prog[o].end(), prog[s].begin()); };
  std::size_t implied = 0;
  for (std::uint32_t i = 0; i < N; ++i) for (std::uint32_t k : kinds[i]) implied += prefix(k, i);
  // ---- the geometry, where doubles resolve it: each level a slot rotation then a dilation by 2 toward the parent; the
  // cap test of a concept's point in an ancestor's cap against the prefix test, for concepts up to depth 6
  const std::size_t T = D - 1;
  std::map<std::size_t, std::vector<S::Vec>> codes;   // each family size's slot directions in the tangent space
  const auto code = [&](std::size_t K) -> const std::vector<S::Vec>& {
    auto& c = codes[K];
    if (c.empty()) for (std::size_t k = 0; k < K; ++k) c.push_back(S::directionOf(mix(0x51077ULL + k), T));
    return c;
  };
  std::vector<S::Vec> pt(N); std::vector<double> rho(N, 0);
  std::function<void(std::uint32_t, const S::Vec&, double)> place = [&](std::uint32_t c, const S::Vec& p, double r) {
    pt[c] = p, rho[c] = r;
    const std::size_t K = children[c].size();
    if (!K || prog[c].size() >= 6) return;
    const auto& cd = code(K);
    double sep = kPi;   // the code's narrowest separation: siblings' caps kept apart by it
    for (std::size_t a = 0; a < K && K > 1; ++a) for (std::size_t b = a + 1; b < K; ++b) sep = std::min(sep, std::acos(std::max(-1.0, std::min(1.0, S::dot(cd[a], cd[b])))));
    // a tangent frame at p: the first T of the coordinate axes made orthogonal to p
    std::vector<S::Vec> frame;
    for (std::size_t ax = 0; ax < D && frame.size() < T; ++ax) {
      S::Vec e(D, 0); e[ax] = 1; const double d0 = S::dot(e, p); for (std::size_t i = 0; i < D; ++i) e[i] -= d0 * p[i];
      for (const auto& f : frame) { const double d = S::dot(e, f); for (std::size_t i = 0; i < D; ++i) e[i] -= d * f[i]; }
      double n = std::sqrt(S::dot(e, e)); if (n < 1e-9) continue; for (double& x : e) x /= n; frame.push_back(e);
    }
    const double off = r / 2;                                     // the dilation by 2: each child centred half way out
    const double cr = std::min(off, off * std::sin(sep / 2)) * 0.99;   // inside the parent, apart from its siblings
    for (std::size_t k = 0; k < K; ++k) {
      S::Vec t(D, 0); for (std::size_t j = 0; j < T; ++j) for (std::size_t i = 0; i < D; ++i) t[i] += cd[k][j] * frame[j][i];
      const S::Vec q = S::carry(S::Map::of(S::rotor(p, t, off), D + 1), p);
      place(children[c][k], q, cr);
    }
  };
  for (std::uint32_t k = 0; k < roots.size(); ++k) {}   // the roots hang from one root cap: the whole sphere's half
  {
    // the top: every root a child of the one root at the pole, its cap a hemisphere
    S::Vec pole(D, 0); pole[0] = 1;
    children.push_back(roots); prog.push_back({});
    const std::uint32_t top = std::uint32_t(N);
    pt.resize(N + 1), rho.resize(N + 1);
    place(top, pole, kPi / 2);
  }
  std::size_t agree = 0, checked = 0;
  for (std::uint32_t i = 0; i < N && checked < 200000; ++i)
    for (std::uint32_t k : kinds[i]) {
      if (prog[i].size() > 6 || prog[k].size() > 6 || rho[k] <= 0 || pt[i].empty()) continue;
      const bool capTest = S::Cap{pt[k], rho[k]}.depth(pt[i]) >= 0, pre = prefix(k, i);
      agree += capTest == pre, ++checked;
    }
  // ---- what it weighs: the tree (each concept's family position, DFS: 2 bits a node), the facts not implied (each a
  // verb and an object reference), the spellings (each word once, a phrase as references), the verbs' names
  std::size_t refBits = 1; while ((std::size_t(1) << refBits) < N) ++refBits;
  const double tree = 2.0 * double(N) / 8;
  const std::size_t stated = facts - implied;
  std::size_t factBytes = 0;
  for (std::uint32_t i = 0; i < N; ++i) {
    std::size_t own = 0;
    for (const auto& [p, o, pol] : es[i].out) { if (!at.count(o) || at[o] == i) continue; if (pol == 0 && kindOps.count(p) && prefix(at[o], i)) continue; factBytes += varint(p) + (refBits + 7) / 8 + (pol != 0); ++own; }
    factBytes += varint(own);
  }
  std::map<std::string, std::size_t> words; std::size_t refB = 0;
  for (const Entry& e : es) for (const std::string& w : wordsOf(e.phrase)) { auto [it, f] = words.try_emplace(w, words.size()); refB += varint(it->second); }
  std::size_t dict = 0; for (const auto& [w, k] : words) dict += w.size() + 1;
  const std::size_t spell = dict + refB + N;
  std::size_t verbNames = 0; for (const auto& [p, v] : verbs) verbNames += v.verb.size() + v.role.size() + 2;
  const double total = tree + double(factBytes) + double(spell) + double(verbNames);
  std::printf("concepts %zu, facts %zu, kind facts %zu (%.1f%%); tree: %zu roots, depth up to %zu\n", N, facts, kindFacts, 100.0 * double(kindFacts) / double(facts), roots.size(), maxDepth);
  std::printf("kind facts the programs imply (prefix = cap nesting): %zu of %zu (%.1f%%); facts kept %zu\n", implied, kindFacts, 100.0 * double(implied) / double(kindFacts), stated);
  std::printf("cap test against prefix test, to depth 6: %zu of %zu agree\n", agree, checked);
  std::printf("bytes: tree %.0f, facts %zu, spellings %zu (words %zu), verb names %zu; total %.0f = 1/%.2f of the source (%.0f)\n",
              tree, factBytes, spell, words.size(), verbNames, total, text / total, text);
}
