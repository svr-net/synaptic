// The decoder (the owner's: programs talk elliptic CGA, English only at the edges): a fact said by the English
// program's say rules, walked forwards through their automata's memory -- the verb in its present form, a denial with
// "does not", a copula with "is", a role's preposition before its object.
#include <cstdio>
#include <string>

#include "synaptic/english.hpp"

static int fails = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++fails;                                                    \
    }                                                             \
  } while (0)

int main() {
  const auto said = [](const char* fact) {
    const std::string out = synaptic::english::sayFact(synaptic::read(fact).front(), [](const std::string& n) { return n; });
    std::printf("  %s -> %s\n", fact, out.c_str());
    return out;
  };
  CHECK(said("penicillin kill bacteria") == "Penicillin kills bacteria");
  CHECK(said("antibiotics kill! viruses") == "Antibiotics does not kill viruses");
  CHECK(said("penicillin discover@in 1928") == "Penicillin discovers in 1928");
  CHECK(said("humidity be amount") == "Humidity is amount");
  CHECK(said("plants+green use sunlight") == "Green plants uses sunlight");   // no number agreement yet
  CHECK(said("panthers beat seahawks") == "Panthers beat seahawks");          // a verb the program does not teach: as written
  // a word the English program holds as an operator, not a concept ("tense": kills tense present), read in a text:
  // its base form is the word itself, nothing thrown (the 13 MB harness corpus once aborted on one)
  {
    bool threw = false;
    try {
      synaptic::english::factsOf("Word vectors capture properties such as gender tense plurality and capital city of");
    } catch (...) {
      threw = true;
    }
    CHECK(!threw);
  }
  if (fails) std::printf("say: %d checks failed\n", fails);
  else std::printf("say: all checks passed\n");
  return fails ? 1 : 0;
}
