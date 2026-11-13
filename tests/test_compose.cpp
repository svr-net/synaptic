// Composing definitions incrementally (compileDefinitions): a memory told its facts a batch at a time, learned after
// each, composes every definition into what one told them all at once composes -- the same facts of the definition's
// operator, so the same answers to every read through it. And a definition said again composes as it now says (#13).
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
  // a memory of chains: each a eat b, b hold c, c fill d -- definitions of two and three terms, one through another
  std::vector<std::string> batches;
  for (int b = 0; b < 6; ++b) {
    std::string t;
    for (int i = 0; i < 6; ++i) {
      const std::string k = std::to_string(b * 6 + i);
      t += "beast" + k + " eat leaf" + std::to_string((b * 6 + i) % 7) + "\n";
      t += "leaf" + std::to_string((b * 6 + i) % 7) + " hold drop" + std::to_string((b * 6 + i) % 5) + "\n";
      t += "drop" + std::to_string((b * 6 + i) % 5) + " fill pond" + std::to_string(i % 3) + "\n";
    }
    batches.push_back(t);
  }
  const std::string defs = "feed := eat . hold\nwet := eat . soak\nsoak := hold . fill\n";
  synaptic::Interpreter whole(5), grown(5);
  std::string all = defs;
  for (const auto& b : batches) all += b;
  whole.run(all + "learn\n");
  grown.run(defs);
  for (const auto& b : batches) grown.run(b + "learn\n");   // learned after each batch: composed incrementally
  const auto last = [](synaptic::Interpreter& in, const std::string& q) {
    const auto out = in.run(q);
    return out.empty() ? std::string() : out.back();
  };
  int asked = 0, same = 0;
  for (int k = 0; k < 36; ++k)
    for (const std::string op : {"feed", "wet", "soak"}) {
      const std::string s = op == "soak" ? "leaf" + std::to_string(k % 7) : "beast" + std::to_string(k);
      const std::string q = s + " " + op + " ?";
      ++asked, same += last(whole, q) == last(grown, q);
      if (last(whole, q) != last(grown, q)) std::printf("  differs: %s -> whole \"%s\", grown \"%s\"\n", q.c_str(), last(whole, q).c_str(), last(grown, q).c_str());
    }
  std::printf("  %d of %d reads through the definitions the same, composed whole and grown\n", same, asked);
  CHECK(asked > 0 && same == asked);
  std::printf("  compiled: whole feed %d wet %d, grown feed %d wet %d\n", whole.compiled("feed"), whole.compiled("wet"), grown.compiled("feed"), grown.compiled("wet"));
  CHECK(whole.compiled("feed") == grown.compiled("feed") && whole.compiled("wet") == grown.compiled("wet") && whole.compiled("soak") == grown.compiled("soak"));
  // said again: it composes as it now says
  grown.run("feed := eat . hold . fill\nlearn\n");
  whole.run("feed := eat . hold . fill\nlearn\n");
  CHECK(last(grown, "beast3 feed ?") == last(whole, "beast3 feed ?"));
  std::printf("  said again: beast3 feed ? -> \"%s\", wet ? -> \"%s\"\n", last(grown, "beast3 feed ?").c_str(), last(grown, "beast3 wet ?").c_str());
  std::printf(fails ? "compose: %d checks failed\n" : "compose: all checks passed\n", fails);
  return fails ? 1 : 0;
}
