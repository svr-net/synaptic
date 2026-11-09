// A memory within a bound (Interpreter::bounded; the owner's: a store keeps a thousandth of the text it read):
//   * with room, the whole memory: every fact, and the fewest bits that read what it reads;
//   * with less, its facts let go but its denials, then all; then fewer bits; then grouped by meaning -- always within
//     the bound, read back whole, its grammar's units there: concepts, operators, the roles, definitions;
//   * grouped: the concepts and operators not kept read as the kept ones (aliases), and a kept capsule read back and
//     kept again within the same bound is no larger;
//   * the reads kept: of the sampled reads, the capsule answers no more than the whole memory, and some.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "synaptic/synaptic.hpp"

static int fails = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++fails;                                                    \
    }                                                             \
  } while (0)

int main() {
  synaptic::Interpreter mem(5);
  std::string program;
  // a small world: animals that eat, chase and live somewhere, said of each other, with a denial and a definition
  const std::vector<std::string> animals = {"lion", "tiger", "wolf", "fox", "hawk", "owl", "cat", "dog", "bear", "eagle", "shark", "seal"};
  const std::vector<std::string> foods = {"zebra", "deer", "rabbit", "mouse", "fish", "snake", "bird", "berry", "seed", "insect", "crab", "squid"};
  for (std::size_t i = 0; i < animals.size(); ++i) {
    program += animals[i] + " eat " + foods[i] + "\n";
    program += animals[i] + " chase " + foods[(i + 1) % foods.size()] + "\n";
    program += animals[i] + " live@in " + (i % 2 ? "forest" : "plain") + "\n";
    program += foods[i] + " fear " + animals[i] + "\n";
  }
  program += "lion eat! grass\nlion+old hunt deer\nprey := fear . chase\n";
  mem.run(program);
  const std::size_t concepts = mem.concepts(), operators = mem.operators(), facts = mem.facts();

  // ---- room for all of it: every fact, read back as it was meant
  {
    const capsule::Capsule c = mem.bounded(std::size_t(1) << 20);
    CHECK(c.facts.size() == facts && c.concepts.size() == concepts && c.aliases.empty());
    CHECK(capsule::encode(c).size() <= (std::size_t(1) << 20));
    const auto& f = mem.fit();
    CHECK(f.reads > 0 && f.kept == f.whole);   // the fewest bits that read what it reads
  }
  // ---- less room: the facts go (its denials last), then bits, then grouped -- always within it, always whole
  const std::size_t full = capsule::encode(mem.bounded(std::size_t(1) << 20)).size();
  {
    const capsule::Capsule c = mem.bounded(full - 1);   // all but room for every fact: those it denies, or none
    CHECK(capsule::encode(c).size() < full && c.facts.size() < facts);
    for (const auto& f : c.facts) CHECK(std::any_of(f.turn, f.turn + f.n, [&](const capsule::Turn& t) { return c.operators[t.part] == "!"; }));
  }
  for (const std::size_t bound : {full / 2, full / 4, full / 8}) {
    const capsule::Capsule c = mem.bounded(bound);
    const std::string b = capsule::encode(c);
    CHECK(b.size() <= bound);
    capsule::Capsule back;
    CHECK(capsule::decode(b, back));
    const bool roles = std::find(c.operators.begin(), c.operators.end(), "!") != c.operators.end() &&
                       std::find(c.operators.begin(), c.operators.end(), "@in") != c.operators.end();
    CHECK(!c.concepts.empty() && roles);   // the grammar's roles are always kept
    const auto& f = mem.fit();
    std::printf("  within %zu bytes: %zu (%d bits), %zu concepts (+%zu read as one), %zu operators (+%zu), %zu facts; reads %zu of %zu "
                "(the whole memory %zu)\n",
                bound, b.size(), c.bits, c.concepts.size(), c.aliases.size(), c.operators.size(), c.operatorAliases.size(), c.facts.size(),
                f.kept, f.reads, f.whole);
    CHECK(f.kept <= f.reads && f.whole <= f.reads);
    if (bound == full / 2) CHECK(f.kept > 0);
    if (bound <= full / 4) {   // grouped: fewer caps, no facts; the names not kept read as the caps they were grouped into
      CHECK(c.facts.empty() && c.concepts.size() < concepts && c.operators.size() < operators);
      synaptic::Interpreter again(5);
      CHECK(again.take(back));
      for (const auto& [name, to] : c.aliases) CHECK(to < c.concepts.size() && again.nearest(name) == c.concepts[to]);
      CHECK(capsule::encode(again.bounded(bound)).size() <= bound);   // read back and kept again: still within it
    }
  }

  if (fails) std::printf("bound: %d checks failed\n", fails);
  else std::printf("bound: all checks passed\n");
  return fails ? 1 : 0;
}
