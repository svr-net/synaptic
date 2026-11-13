// A memory as it is kept (Interpreter::kept; the owner's: meaning grouped by meaning, the compression adaptive -- no
// bound of bytes):
//   * nothing said alike: every fact, every concept, read back as it was meant;
//   * grouped by meaning: concepts said only alike are one concept, the others' names read as it, their facts one
//     fact -- so a memory that says more alike keeps less;
//   * what is kept is what was said: every fact kept tests yes in a memory taken from the capsule, and in the whole
//     memory; a kept capsule read back and kept again is no larger;
//   * a capsule is judged by reasoning too: each fact read both ways, and where a fact goes on from its object, the
//     step on (s v o, o w x: s v w ? -- x), both ways;
//   * reasoning grows operators: a fact going on from another's object is fused into one operator (v.w), reused
//     through its terms (never composed into facts), not kept, fused again by a memory read on from it, and fused on
//     (v.w.u);
//   * what the store already answers stays answered when many more facts are read on.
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

  const auto last = [](synaptic::Interpreter& in, const std::string& q) { const auto out = in.run(q); return out.empty() ? std::string() : out.back(); };
  // ---- as it is kept: what was said, read back as it was meant
  {
    const capsule::Capsule c = mem.kept();
    const std::string b = capsule::encode(c);
    capsule::Capsule back;
    CHECK(capsule::decode(b, back));
    const auto& f = mem.fit();
    std::printf("  kept: %zu bytes, %zu concepts (+%zu read as one), %zu operators, %zu facts of %zu (%zu let go: said by a wider concept's)\n",
                b.size(), c.concepts.size(), c.aliases.size(), c.operators.size(), c.facts.size(), facts, f.letGo);
    CHECK(!c.facts.empty() && c.facts.size() <= facts && c.concepts.size() <= concepts);
    (void)operators;
    CHECK(f.bytes == b.size() && f.facts == c.facts.size() && f.concepts == c.concepts.size());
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
    CHECK(capsule::encode(again.kept()).size() <= b.size());   // read back and kept again: no larger
  }
  // ---- the compression adapts: the more is said alike, the less is kept
  {
    synaptic::Interpreter alike(5), apart(5);
    std::string a, p;
    for (int i = 0; i < 40; ++i) {
      a += "beast" + std::to_string(i) + " eat hare\n";
      p += "beast" + std::to_string(i) + " eat hare" + std::to_string(i) + "\n";
    }
    alike.run(a), apart.run(p);
    const capsule::Capsule ca = alike.kept(), cp = apart.kept();
    const std::size_t ba = capsule::encode(ca).size(), bp = capsule::encode(cp).size();
    std::printf("  40 beasts said alike: %zu bytes, %zu concepts (+%zu read as one), %zu facts; said apart: %zu bytes, %zu facts\n",
                ba, ca.concepts.size(), ca.aliases.size(), ca.facts.size(), bp, cp.facts.size());
    CHECK(ca.facts.size() == 1 && ca.aliases.size() == 39 && ba < bp);
  }
  // ---- grouped by meaning: two concepts said only alike are one, the other's name read as it, their fact once
  {
    synaptic::Interpreter g(5);
    g.run("fox eat hare\nwolf eat hare\nowl hunt mouse\nseal swim ocean\nbear climb tree\n");
    const capsule::Capsule c = g.kept();
    CHECK(c.aliases.size() == 1 && (c.aliases[0].first == "fox" || c.aliases[0].first == "wolf"));
    int eats = 0;
    for (const auto& f : c.facts) eats += c.operators[f.turn[0].part] == "eat";
    CHECK(eats == 1);
    synaptic::Interpreter back(5);
    CHECK(back.take(c));
    CHECK(last(back, "fox eat hare?") == "yes" && last(back, "wolf eat hare?") == "yes");
    CHECK(last(back, "hare eat fox?") != "yes");
  }

  // ---- each meaning once: three facts of three meanings -- none said by another, none let go
  {
    synaptic::Interpreter r(5);
    r.run("ant eat leaf\nleaf hold water\nfrog live pond\n");
    r.kept();
    CHECK(r.fit().facts == 3 && r.fit().letGo == 0);
  }

  // ---- reasoning grows operators: fused, reused (its versors composed as a read goes, never into facts), not kept
  // (it follows from the facts), fused again on reading on
  {
    synaptic::Interpreter g(5);
    g.run("ant eat leaf\nleaf hold water\nfrog live pond\n");
    CHECK(g.fuse() == 1);
    g.run("learn");
    const auto has = [](synaptic::Interpreter& in, const std::string& n) { const auto k = in.skills(); return std::find(k.begin(), k.end(), n) != k.end(); };
    CHECK(has(g, "eat.hold") && !g.compiled("eat.hold"));   // a skill held, and reused: no facts composed for it
    const auto first = [](synaptic::Interpreter& in, const std::string& q) { const auto out = in.run(q); return out.empty() ? std::string() : out.back(); };
    CHECK(first(g, "ant ?? water").rfind("eat.hold ", 0) == 0);   // reasoning takes the fused operator as one step
    const capsule::Capsule c = g.kept();
    CHECK(!c.definitions.count("eat.hold"));   // a fused skill is not kept: it follows from the facts
    synaptic::Interpreter h(5);
    CHECK(h.take(c));
    h.run("water fill lake\nbee visit flower\n");
    CHECK(h.fuse() >= 2);   // fused again from the facts read on, and on from it
    h.run("learn");
    CHECK(has(h, "eat.hold") && has(h, "hold.fill"));
    CHECK(h.fuse() >= 1);   // and fused on from those (eat.hold.fill)
    h.run("learn");
    CHECK(has(h, "eat.hold.fill"));
    CHECK(first(h, "ant eat.hold.fill ?").rfind("lake", 0) == 0);   // reused: its three versors in turn
    CHECK(g.fuse() == 0);   // nothing fused twice
  }

  // ---- a capsule taken and kept again is that capsule, byte for byte, however often -- nothing learned or packed again
  // -- and through questions asked of it (a skill fused as asked is no write); a fact written is kept
  {
    synaptic::Interpreter a(5);
    std::string text;
    for (int i = 0; i < 300; ++i) text += "k" + std::to_string(i) + " v" + std::to_string(i % 5) + " k" + std::to_string((i * 31 + 7) % 300) + "\n";
    a.run(text);
    const std::string once = capsule::encode(a.kept());
    synaptic::Interpreter b(5);
    capsule::Capsule read;
    CHECK(capsule::decode(once, read) && b.take(read));
    CHECK(capsule::encode(b.kept()) == once);
    b.fusingAsAsked();
    b.run("k1 v1 ?\n");
    (void)b.contextFor({"k1", "k2"}, 8);
    CHECK(capsule::encode(b.kept()) == once);
    CHECK(capsule::encode(b.kept()) == once);
    b.run("k1 v9 k2\n");
    const capsule::Capsule more = b.kept();
    CHECK(capsule::encode(more) != once && more.facts.size() >= read.facts.size());
  }

  // ---- a little added to a memory kept (addingOn): the capsule taken with the new facts on it and nothing of it
  // touched -- every point, cap and fact it held as they were -- the new facts answered, the old still answered
  {
    synaptic::Interpreter a(5);
    std::string text;
    for (int i = 0; i < 300; ++i) text += "k" + std::to_string(i) + " v" + std::to_string(i % 5) + " k" + std::to_string((i * 31 + 7) % 300) + "\n";
    a.run(text);
    const capsule::Capsule base = a.kept();
    synaptic::Interpreter b(5);
    b.addingOn();
    CHECK(b.take(base));
    b.run("glarnex store flywheel\nk1 hold glarnex\n");
    const capsule::Capsule more = b.kept();
    CHECK(more.concepts.size() == base.concepts.size() + 2 && more.facts.size() == base.facts.size() + 2);
    const std::size_t D = base.geometry.dims();
    bool same = more.geometry.of(more.concepts.size());
    for (std::size_t i = 0; same && i < base.concepts.size(); ++i) {
      const std::size_t j = std::size_t(std::lower_bound(more.concepts.begin(), more.concepts.end(), base.concepts[i]) - more.concepts.begin());
      same = j < more.concepts.size() && more.concepts[j] == base.concepts[i] && more.geometry.radius[j] == base.geometry.radius[i] &&
             more.geometry.wide[j] == base.geometry.wide[i] &&
             std::equal(&base.geometry.point[i * D], &base.geometry.point[i * D] + D, &more.geometry.point[j * D]);
    }
    CHECK(same);   // no point or cap of the capsule taken moved
    synaptic::Interpreter c(5);
    capsule::Capsule read;
    CHECK(capsule::decode(capsule::encode(more), read) && c.take(read));
    const auto first = [](synaptic::Interpreter& in, const std::string& q) { const auto out = in.run(q); return out.empty() ? std::string() : out.back(); };
    CHECK(first(c, "glarnex store ?").rfind("flywheel", 0) == 0);
    CHECK(first(c, "k1 hold ?").rfind("glarnex", 0) == 0);
    synaptic::Interpreter d(5);
    CHECK(d.take(base));
    CHECK(first(c, "k2 v2 ?") == first(d, "k2 v2 ?"));   // what it answered, it answers
  }

  // ---- what the store answers stays answered: a taught capsule read on, then many more facts
  {
    synaptic::Interpreter taught(5);
    taught.run("lion eat zebra\nowl hunt mouse\nseal swim ocean\n");
    const capsule::Capsule held = taught.kept();
    CHECK(held.facts.size() == 3);
    synaptic::Interpreter store(5);
    CHECK(store.take(held));
    std::string more;
    for (int i = 0; i < 1500; ++i) more += "c" + std::to_string(i) + " r" + std::to_string(i % 7) + " c" + std::to_string((i * 7919 + 13) % 1500) + "\n";
    store.run(more);
    const capsule::Capsule c = store.kept();
    CHECK(!c.facts.empty() && c.facts.size() <= 1503);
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

  if (fails) std::printf("kept: %d checks failed\n", fails);
  else std::printf("kept: all checks passed\n");
  return fails ? 1 : 0;
}
