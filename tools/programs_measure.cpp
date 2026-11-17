// programs-measure STORE [BRANCH]: every (operator, concept) program of a store compiled in its span's form
// (operators/concept.hpp) -- how long that takes, how many bytes each would be stored as -- against reading blobs of that
// size back from the store (its smallest fact blobs, read as a stored program would be).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "operators/store.hpp"

int main(int argc, char** argv) {
  if (argc < 2) return std::fprintf(stderr, "usage: programs-measure STORE [BRANCH]\n"), 2;
  const std::string branch = argc > 2 ? argv[2] : "main";
  std::string err;
  auto git = synstore::GitStore::open(argv[1], "", &err);
  if (!git) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
  using clock = std::chrono::steady_clock;
  const auto ms = [](clock::time_point a) { return std::chrono::duration<double, std::milli>(clock::now() - a).count(); };
  auto t0 = clock::now();
  const operators::store::Held held = operators::store::Held::read(*git, branch);
  std::printf("facts read: %.0f ms (%zu concepts, %zu operators)\n", ms(t0), held.facts.concepts.size(), held.facts.ops.size());
  // each (operator, concept): the facts of the operator naming it
  struct Unit { const std::vector<std::pair<std::uint32_t, std::uint32_t>>* fs; std::uint32_t c; std::vector<std::uint32_t> mine; };
  std::vector<Unit> units;
  std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>> mine;
  for (const auto& [key, op] : held.facts.ops) {
    std::map<std::uint32_t, std::vector<std::pair<std::uint32_t, std::uint32_t>>> by;
    for (const auto& f : op.second) {
      by[f.first].push_back(f);
      if (f.second != f.first) by[f.second].push_back(f);
    }
    for (auto& [c, fs] : by) mine.push_back(std::move(fs)), units.push_back({nullptr, c, {}});
  }
  t0 = clock::now();
  std::size_t bytes = 0, largestFacts = 0;
  for (std::size_t i = 0; i < units.size(); ++i) {
    const operators::ConceptTurn t = operators::compileConcept(mine[i], units[i].c);
    // stored as: k, v, G (k x 3), B (v x k), R (v x v), the two caps (3 + 1 each), as doubles
    bytes += 2 + 8 * (3 * t.k + t.v * t.k + t.v * t.v + 8);
    largestFacts = std::max(largestFacts, mine[i].size());
  }
  const double compile = ms(t0);
  std::printf("compiled: %zu programs in %.0f ms (%.2f us each; the largest from %zu facts); stored they would be %.1f MB (%.0f bytes each)\n",
              units.size(), compile, 1000 * compile / double(units.size()), largestFacts, bytes / 1e6, double(bytes) / double(units.size()));
  // reading back: the smallest fact blobs, as many as 20,000
  std::vector<std::pair<std::size_t, std::string>> small;
  for (const auto& [key, op] : held.facts.ops) small.push_back({op.second.size(), key});
  std::sort(small.begin(), small.end());
  const std::vector<std::string> paths = git->list(branch, "o/f", &err);
  std::vector<std::string> read;
  for (const std::string& p : paths) if (read.size() < 20000) read.push_back(p);
  t0 = clock::now();
  std::size_t got = 0, total = 0;
  for (const std::string& p : read) {
    std::string out;
    if (git->readBlob(branch, p, &out, &err)) ++got, total += out.size();
  }
  const double load = ms(t0);
  std::printf("read back: %zu blobs (%.0f bytes on average) in %.0f ms (%.2f us each)\n", got, double(total) / double(std::max<std::size_t>(got, 1)), load,
              1000 * load / double(std::max<std::size_t>(got, 1)));
  return 0;
}
