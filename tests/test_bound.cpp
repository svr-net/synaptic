// A memory within a bound (Interpreter::bounded; the owner's: a store keeps a thousandth of the text it read, and
// within it groups concepts by meaning until the facts fit):
//   * with room, the whole memory: every fact;
//   * with less, grouped by meaning -- the concepts that settled together one concept, the others' names read as it,
//     their facts one fact -- and of the facts between the groups as many as the bound holds: always within the
//     bound, read back whole;
//   * what is kept is what was said: every fact kept tests yes in a memory taken from the capsule, and it says nothing
//     the whole memory does not;
//   * a kept capsule read back and kept again within the same bound is no larger;
//   * a capsule is judged by reasoning too: each fact read both ways, and where a fact goes on from its object, the
//     step on (s v o, o w x: s v w ? -- x), both ways;
//   * reasoning grows operators: a fact going on from another's object is fused into one operator (v.w), compiled,
//     kept in the capsule, held by a memory read on from it, and fused on (v.w.u);
//   * what the store already answers stays answered: a capsule's facts, read on and written over by many more, are
//     still answered by the capsule kept within a tight bound (they are kept first, their concepts never made one).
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
    CHECK(f.reads > 0 && f.kept == f.whole);   // the capsule answers what the memory does
  }
  // ---- less room: grouped by meaning, and as many of the facts as it holds -- always within it, always whole
  const std::size_t full = capsule::encode(mem.bounded(std::size_t(1) << 20)).size();
  const auto last = [](synaptic::Interpreter& in, const std::string& q) { const auto out = in.run(q); return out.empty() ? std::string() : out.back(); };
  for (const std::size_t bound : {full - 1, full / 2, full / 4, full / 8}) {
    const capsule::Capsule c = mem.bounded(bound);
    const std::string b = capsule::encode(c);
    CHECK(b.size() <= bound);
    capsule::Capsule back;
    CHECK(capsule::decode(b, back));
    const auto& f = mem.fit();
    std::printf("  within %zu bytes: %zu, %zu concepts (+%zu read as one), %zu operators, %zu facts; reads %zu of %zu (the whole memory %zu)\n",
                bound, b.size(), c.concepts.size(), c.aliases.size(), c.operators.size(), c.facts.size(), f.kept, f.reads, f.whole);
    CHECK(!c.facts.empty() && c.facts.size() < facts && c.concepts.size() <= concepts);
    CHECK(f.kept > 0 && f.kept <= f.whole);
    synaptic::Interpreter again(5);
    CHECK(again.take(back));
    for (const auto& [name, to] : c.aliases) CHECK(to < c.concepts.size() && again.nearest(name) == c.concepts[to]);
    // what is kept is what was said: each fact kept tests yes, there and in the whole memory
    for (const auto& kf : c.facts) {
      std::string op;
      for (int t = 0; t < kf.n; ++t) {
        const std::string& n = c.operators[kf.turn[t].part];
        if (n[0] == '+') { op.clear(); break; }   // a modifier's fact: said with its concept, not as a verb
        op += n;
      }
      if (op.empty()) continue;
      const std::string q = c.concepts[kf.s] + " " + op + " " + c.concepts[kf.o] + "?";
      CHECK(last(again, q) == "yes");
      CHECK(last(mem, q) == "yes");
    }
    CHECK(capsule::encode(again.bounded(bound)).size() <= bound);   // read back and kept again: still within it
  }
  // ---- grouped by meaning: two concepts said only alike are one, the other's name read as it, their fact once
  {
    synaptic::Interpreter g(5);
    g.run("fox eat hare\nwolf eat hare\nowl hunt mouse\nseal swim ocean\nbear climb tree\n");
    const std::size_t all = capsule::encode(g.bounded(std::size_t(1) << 20)).size();
    const capsule::Capsule c = g.bounded(all - 1);
    CHECK(c.aliases.size() == 1 && (c.aliases[0].first == "fox" || c.aliases[0].first == "wolf"));
    int eats = 0;
    for (const auto& f : c.facts) eats += c.operators[f.turn[0].part] == "eat";
    CHECK(eats == 1);
    synaptic::Interpreter back(5);
    CHECK(back.take(c));
    CHECK(last(back, "fox eat hare?") == "yes" && last(back, "wolf eat hare?") == "yes");
    CHECK(last(back, "hare eat fox?") != "yes");
  }

  // ---- judged by reasoning too: three facts, one going on from another's object -- 3 facts and 1 step on, both ways
  {
    synaptic::Interpreter r(5);
    r.run("ant eat leaf\nleaf hold water\nfrog live pond\n");
    r.bounded(std::size_t(1) << 20);
    CHECK(r.fit().reads == 2 * 3 + 2 * 1);
  }

  // ---- reasoning grows operators: fused, compiled, kept, held on and fused on
  {
    synaptic::Interpreter g(5);
    g.run("ant eat leaf\nleaf hold water\nfrog live pond\n");
    CHECK(g.fuse() == 1);
    g.run("learn");
    CHECK(g.compiled("eat.hold"));
    const auto first = [](synaptic::Interpreter& in, const std::string& q) { const auto out = in.run(q); return out.empty() ? std::string() : out.back(); };
    CHECK(first(g, "ant ?? water").rfind("eat.hold ", 0) == 0);   // reasoning takes the fused operator as one step
    const capsule::Capsule c = g.bounded(std::size_t(1) << 20);
    CHECK(c.definitions.count("eat.hold") && c.compiled.count("eat.hold"));
    synaptic::Interpreter h(5);
    CHECK(h.take(c));
    h.run("water fill lake\nbee visit flower\n");
    CHECK(h.fuse() >= 1);
    h.run("learn");
    CHECK(h.compiled("eat.hold") && h.compiled("eat.hold.fill"));   // held on, and fused on from it
    CHECK(g.fuse() == 0);   // nothing fused twice
  }

  // ---- what the store answers stays answered: a taught capsule read on, then many more facts, within a tight bound
  {
    synaptic::Interpreter taught(5);
    taught.run("lion eat zebra\nowl hunt mouse\nseal swim ocean\n");
    const capsule::Capsule held = taught.bounded(std::size_t(1) << 20);
    CHECK(held.facts.size() == 3);
    synaptic::Interpreter store(5);
    CHECK(store.take(held));
    std::string more;
    for (int i = 0; i < 1500; ++i) more += "c" + std::to_string(i) + " r" + std::to_string(i % 7) + " c" + std::to_string((i * 7919 + 13) % 1500) + "\n";
    store.run(more);
    const std::size_t tight = 4 << 10;
    const capsule::Capsule c = store.bounded(tight);
    CHECK(capsule::encode(c).size() <= tight && !c.facts.empty() && c.facts.size() < 1503);
    synaptic::Interpreter back(5);
    CHECK(back.take(c));
    const auto first = [&](const std::string& q) { const auto out = back.run(q); return out.empty() ? std::string() : out.back(); };
    int answered = 0;
    for (const auto& [q, a] : std::vector<std::pair<std::string, std::string>>{{"lion eat ?", "zebra"}, {"owl hunt ?", "mouse"}, {"seal swim ?", "ocean"}})
      answered += first(q).rfind(a + " ", 0) == 0;
    std::printf("  a taught capsule read on, 1,500 facts more, %zu bytes kept: %d/3 of what it answered still answered\n",
                capsule::encode(c).size(), answered);
    CHECK(answered == 3);
  }

  if (fails) std::printf("bound: %d checks failed\n", fails);
  else std::printf("bound: all checks passed\n");
  return fails ? 1 : 0;
}
