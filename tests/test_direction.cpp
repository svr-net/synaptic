// Which way a verb goes (#19): learned, a memory tells a fact from its reverse -- on several seeds, of the medicine and
// the animals, every fact said one way:
//   * a fact tests yes; its reverse does not (never "no" either: nothing denies it, #10);
//   * the reverse's query does not answer the fact's subject first;
//   * a relation said both ways (meet) tests yes both ways;
//   * a pair never said tests yes seldom.
// Measured, 3 seeds: facts yes 48 of 48; reverses yes 0, answered first 0, of 48; both ways yes 18 of 18; never said
// yes 1 of 30. Before the steps away (compute's stepAway), tests by their query and the way (testAnswers) and answers
// by the way (theWay): reverses yes 48, answered first 15, of 48; never said yes 7 of 30.
#include <cstdio>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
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

const char* kFacts[] = {"penicillin kill bacteria", "bacteria cause infection", "mould make penicillin", "fleming discover penicillin",
                        "antibiotic kill bacteria", "virus cause flu",        "lion eat zebra",         "tiger eat deer",
                        "wolf hunt deer",           "dog chase cat",          "cat chase mouse",        "cow eat grass",
                        "sheep eat grass",          "grass cover hill",       "lion hunt zebra",        "owl hunt mouse"};
const char* kBoth[] = {"lion meet tiger", "dog meet wolf", "cow meet sheep"};   // said both ways

std::string first(const std::string& said) { return said.substr(0, said.find_first_of(" ,")); }
std::string one(synaptic::Interpreter& in, const std::string& p) {
  const auto out = in.run(p);
  return out.empty() ? "" : out.back();
}

}  // namespace

int main() {
  int facts = 0, factYes = 0, reverses = 0, reverseYes = 0, reverseNo = 0, reverseFirst = 0, both = 0, bothYes = 0, never = 0, neverYes = 0;
  for (std::uint64_t seed : {1, 5, 11}) {
    synaptic::Interpreter in(seed);
    std::string program;
    std::set<std::tuple<std::string, std::string, std::string>> said;
    for (const char* f : kFacts) {
      program += std::string(f) + "\n";
      std::istringstream w(f);
      std::string s, v, o;
      w >> s >> v >> o;
      said.insert({s, v, o});
    }
    for (const char* f : kBoth) {
      std::istringstream w(f);
      std::string s, v, o;
      w >> s >> v >> o;
      program += s + " " + v + " " + o + "\n" + o + " " + v + " " + s + "\n";
    }
    in.run(program);
    for (const char* f : kFacts) {
      std::istringstream w(f);
      std::string s, v, o;
      w >> s >> v >> o;
      ++facts, factYes += one(in, s + " " + v + " " + o + "?") == "yes";
      if (said.count({o, v, s})) continue;
      const std::string back = one(in, o + " " + v + " " + s + "?");
      ++reverses, reverseYes += back == "yes", reverseNo += back == "no";
      reverseFirst += first(one(in, o + " " + v + " ?")) == s;
    }
    for (const char* f : kBoth) {
      std::istringstream w(f);
      std::string s, v, o;
      w >> s >> v >> o;
      both += 2, bothYes += (one(in, s + " " + v + " " + o + "?") == "yes") + (one(in, o + " " + v + " " + s + "?") == "yes");
    }
    // pairs never said by a verb, either way
    for (const char* p : {"lion chase mouse", "dog eat zebra", "fleming hunt deer", "virus kill mould", "cat cover hill", "owl eat bacteria",
                          "cow chase dog", "mouse cause flu", "tiger discover penicillin", "fleming eat grass"}) {
      ++never, neverYes += one(in, std::string(p) + "?") == "yes";
    }
  }
  std::printf("  facts yes %d of %d; reverses yes %d, no %d, answered first %d, of %d; both ways yes %d of %d; never said yes %d of %d\n", factYes,
              facts, reverseYes, reverseNo, reverseFirst, reverses, bothYes, both, neverYes, never);
  CHECK(10 * factYes >= 9 * facts);            // facts: yes
  CHECK(10 * reverseYes <= reverses);          // reverses: yes at most one in ten
  CHECK(reverseNo == 0);                       // ... and never a "no": nothing denies them (#10)
  CHECK(10 * reverseFirst <= reverses);        // the reverse's query: the subject first at most one in ten
  CHECK(10 * bothYes >= 8 * both);             // said both ways: yes both ways
  CHECK(10 * neverYes <= 2 * never);           // never said: yes seldom
  if (fails) std::printf("direction: %d checks failed\n", fails);
  else std::printf("direction: all checks passed\n");
  return fails ? 1 : 0;
}
