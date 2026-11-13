// What reads must not say (issues #10, #15), and what a program too long to write leaves (#17): a test says "no" only where the memory denies that verb of the test's
// subject -- never of a pair nothing denies (before the fix, "zebra eat lion?" answered no because some other
// verb was denied somewhere, the one denial part being every verb's) -- and every denial written still answers no.
#include <cstdio>
#include <algorithm>
#include <set>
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

  // ---- a fact of too many turns: refused before anything of the program runs (#17)
  {
    synaptic::Interpreter in(11);
    in.run("lion eat zebra");
    const std::size_t had = in.facts(), concepts = in.concepts();
    const std::string tooLong = "tiger eat deer\nlong := a . b . c . d . e . f\nx long . g . h y\nwolf hunt deer";
    bool refused = false;
    try {
      in.run(tooLong);
    } catch (const synaptic::SyntaxError& e) {
      refused = std::string(e.what()).find("line 3") != std::string::npos;
    }
    CHECK(refused);
    CHECK(in.facts() == had && in.concepts() == concepts);   // tiger eat deer, before it, not written either
    bool refusedAgain = false;
    try {
      in.run("x a!@in . b!@in . c!@in y");   // three terms, nine turns
    } catch (const synaptic::SyntaxError&) {
      refusedAgain = true;
    }
    CHECK(refusedAgain && in.facts() == had);
  }

  // ---- a number with a decimal point is one name; a fact's final '.' still ends it (#18)
  {
    synaptic::Interpreter in(11);
    in.run("water boil@at 100.5\nice melt@at 0. pi equal 3.14159");
    CHECK(in.concepts() == 6);   // water, 100.5, ice, 0, pi, 3.14159
    CHECK(in.run("water boil@at ?").back().rfind("100.5 (", 0) == 0);
    CHECK(in.run("pi equal ?").back().rfind("3.14159 (", 0) == 0);
  }

  // ---- the reasoning engine's actors: a few, whatever the memory (#16: one a concept, kept for good, before)
  {
    synaptic::Interpreter in(5);
    std::string text;
    for (int i = 0; i < 300; ++i) text += "k" + std::to_string(i) + " r" + std::to_string(i % 3) + " k" + std::to_string((i * 37 + 1) % 300) + "\n";
    in.run(text);
    for (int i = 0; i < 20; ++i) in.run("k" + std::to_string(i) + " ?? k" + std::to_string(299 - i));
    std::printf("  actors after 20 searches of 300 concepts: %zu\n", in.actors().actors());
    CHECK(in.actors().actors() <= 4 * (in.actors().workers() + 1));
  }

  // ---- an operator and its inverse over a concept said with a modifier (meaning, not what was said: nothing here is
  // read out of a text). A fact of a modified concept is a reflection to that concept as modified: the inverse
  // operator reaches the fact's subject from it so modified, and from the bare concept it does not. Two subjects the
  // inverse reaches equally deep are both reached -- which is listed first is the order of their names, and decides
  // nothing: each reads back.
  {
    synaptic::Interpreter in(5);
    in.run("energy store@in chemical\nenergy store@in flywheel+ceramic\nreactor+glarnex store@in flywheel+ceramic\n");
    const auto names = [&](const std::string& q) {
      std::set<std::string> out;
      for (const auto& [depth, n] : in.answersOf(synaptic::read(q).front()))
        if (depth > 0) out.insert(n);
      return out;
    };
    CHECK(names("reactor+glarnex store@in ?").count("flywheel") == 1);
    CHECK(names("? store@in flywheel+ceramic") == (std::set<std::string>{"energy", "reactor"}));   // the inverse, from the concept as modified
    CHECK(names("? store@in flywheel").count("reactor") == 0);                                     // not from the bare concept
    const synaptic::Statement ofReactor = synaptic::read("reactor+glarnex store@in ?").front(), ofEnergy = synaptic::read("energy store@in ?").front();
    CHECK(in.readsBack(ofReactor, "flywheel", {"ceramic"}));   // the inverse from the answer as modified reaches the reactor ...
    CHECK(in.readsBack(ofEnergy, "flywheel", {"ceramic"}));    // ... and energy, as deep: no order of names decides
    CHECK(!in.readsBack(ofReactor, "flywheel"));               // the bare concept is not what the fact is of
    CHECK(in.readsBack(ofEnergy, "chemical"));
    CHECK(!in.readsBack(ofReactor, "chemical"));               // the inverse from chemical does not reach the reactor
  }

  // ---- the canvas, one program of the machine: what a read reaches, met with what another named concept reaches by
  // any of its operators, each answer checked back along the read. Amoxicillin kills bacteria and fungus; of those,
  // only bacteria is reached from infection (bacteria cause it), so the two sides meet at bacteria alone.
  {
    synaptic::Interpreter in(5);
    in.run("penicillin kill bacteria\namoxicillin kill bacteria\namoxicillin kill fungus\nbacteria cause infection\nfungus cause rot\n");
    const synaptic::Statement read = synaptic::read("amoxicillin kill ?").front();
    const auto met = in.canvasAnswer(&read, {"infection"});
    CHECK(met.answers == std::vector<std::string>{"bacteria"});
    CHECK(in.canvasAnswer(&read, {"rot"}).answers == std::vector<std::string>{"fungus"});
    CHECK(in.canvasAnswer(&read, {}).answers.empty());   // one side alone is a read, not a canvas
    const auto none = in.canvasAnswer(nullptr, {"penicillin", "rot"});   // two sides meeting at no answer's centre
    CHECK(std::none_of(none.answers.begin(), none.answers.end(), [](const std::string& a) { return a == "bacteria" || a == "fungus"; }) || none.depth < 0.5f);
    std::printf("  canvas: %zu instructions, answered %s\n", met.program.size(), met.answers.empty() ? "nothing" : met.answers[0].c_str());
  }

  if (fails) std::printf("answers: %d checks failed\n", fails);
  else std::printf("answers: all checks passed\n");
  return fails ? 1 : 0;
}
