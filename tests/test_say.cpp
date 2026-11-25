// The decoder (the owner's: programs talk elliptic CGA, English only at the edges): a fact said by the English
// program's say rules, walked forwards through their automata's memory -- the verb in its present form, a denial with
// "does not", a copula with "is", a role's preposition before its object.
#include <cstdio>
#include <set>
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
  // a subordinate clause opens a role of the verb before it, its object the clause's subject (each of a list); the
  // clause read as its own, of its own subject -- in a text, and in the question that asks it
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("Nitrogen oxides form when nitrogen and oxygen combine at high temperatures. "
                                                    "Cancer is a disease that occurs when the cell cycle is no longer regulated."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("oxide+nitrogen form@when nitrogen") && got.count("oxide+nitrogen form@when oxygen"));
    CHECK(got.count("nitrogen combine@at temperature+high") && got.count("oxygen combine@at temperature+high"));
    CHECK(got.count("cancer be disease") && got.count("cancer occur@when cycle+cell"));
    CHECK(!got.count("oxide+nitrogen combine@at temperature+high"));   // the clause is never said of the main subject
    bool asked = false;
    for (const auto& a : synaptic::english::asksOf("What disease occurs when the cell cycle is no longer regulated?"))
      asked = asked || (!a.wider && synaptic::source(a.read) == "? occur@when cycle+cell");
    CHECK(asked);
  }
  // naming (a clause of type SVOC): a naming verb in the passive, or "is known as", says what its subject is; a
  // question for a name asks what the named thing is; an adverb between a verb and its role keeps the role
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("The cavity of the intestine is called the lumen. A copy is known as a clone. "
                                                    "Nerve cells are found mainly in the skin."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("cavity be lumen") && got.count("copy be clone") && got.count("cell+nerve find@in skin"));
    bool asked = false;
    for (const auto& a : synaptic::english::asksOf("What is another name for the vertebral column?"))
      asked = asked || synaptic::source(a.read) == "column+vertebral be ?";
    CHECK(asked);
    CHECK(synaptic::english::Grammar::here().base("known") == "know");   // an irregular participle taught
  }
  // a list after a colon, with no verb of its own: each item one of what the clause before counted (the concept a
  // number modifies), else of its last concept
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("Plants need three things: water, light, and carbon dioxide. "
                                                    "Eight states had never reached the final: Alaska, Colorado, and Utah."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("water be thing") && got.count("light be thing") && got.count("dioxide+carbon be thing"));
    CHECK(got.count("alaska be state") && got.count("utah be state") && !got.count("alaska be final"));
  }
  if (fails) std::printf("say: %d checks failed\n", fails);
  else std::printf("say: all checks passed\n");
  return fails ? 1 : 0;
}
