// What reads must not say (issues #10, #15): a test says "no" only where the memory denies that verb of the test's
// subject -- never of a pair nothing denies (before the fix, "zebra eat lion?" answered no because some other
// verb was denied somewhere, the one denial part being every verb's) -- and every denial written still answers no.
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

namespace {

const char* kMemory = R"(
penicillin kill bacteria
bacteria cause infection
mould make penicillin
fleming discover penicillin
penicillin discover@in 1928
antibiotic kill bacteria
antibiotic kill! virus
virus cause flu
plant+green use sunlight
plant need water
lion eat zebra; tiger eat deer; dog chase cat; cat chase mouse
bird eat! stone
cure := kill . cause
)";

}  // namespace

int main() {
  for (std::uint64_t seed : {11, 3, 7}) {
    synaptic::Interpreter in(seed);
    in.run(kMemory);
    auto said = [&](const std::string& p) {
      const std::string s = in.run(p).back();
      std::printf("  seed %2llu  %-28s -> %s\n", static_cast<unsigned long long>(seed), p.c_str(), s.c_str());
      return s;
    };
    // nothing denies these: never "no" (reversed facts, pairs never stated, a denied verb of other concepts)
    for (const char* t : {"zebra eat lion?", "deer eat tiger?", "cat chase dog?", "mouse chase cat?", "bacteria kill penicillin?",
                          "virus kill antibiotic?", "infection cause bacteria?", "zebra eat deer?", "lion eat stone?"})
      CHECK(said(t) != "no");
    // what is denied: no
    CHECK(said("antibiotic kill virus?") == "no");
    CHECK(said("bird eat stone?") == "no");
    // what is said: yes
    CHECK(said("antibiotic kill bacteria?") == "yes");
    CHECK(said("lion eat zebra?") == "yes");
  }
  // ---- a query never answers the concept it asks about, through a composition either (#15: "lion cure ?" answered lion)
  for (std::uint64_t seed : {11, 3, 7}) {
    synaptic::Interpreter in(seed);
    in.run(kMemory);
    for (const char* q : {"lion cure ?", "penicillin cure ?", "antibiotic cure ?", "? cure infection", "? cure flu", "fleming cure ?", "zebra eat ?",
                          "? make (? discover^ fleming)", "penicillin kill ?", "? kill bacteria"}) {
      const std::string s = in.run(q).back();
      const std::string q1 = q;
      const std::string asked = q1[0] == '?' ? q1.substr(q1.rfind(' ') + 1) : q1.substr(0, q1.find(' '));
      const bool self = s.rfind(asked + " (", 0) == 0 || s.find(", " + asked + " (") != std::string::npos;
      if (self) std::printf("  seed %2llu  %-28s -> %s\n", static_cast<unsigned long long>(seed), q, s.c_str());
      CHECK(asked == "(?" || !self);
    }
  }

  if (fails) std::printf("answers: %d checks failed\n", fails);
  else std::printf("answers: all checks passed\n");
  return fails ? 1 : 0;
}
