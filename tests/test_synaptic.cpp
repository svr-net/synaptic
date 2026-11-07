// synaptic's tests: a program's writes learned, its reads answered -- a query each way, a test (yes, no, unknown), a
// query fed on as a concept, a definition (a composition of operators), modifiers and roles as operators, a misspelt
// name read as the name nearest it, the Monte Carlo simulator's shares, the reasoning engine's chains and what it grows,
// a program's reads run on the actors all at once and said in order, the image kept and read back, and the
// instructions a program compiles to.
#include <cstdio>
#include <filesystem>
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

// The first answer a read said: its first name (before " (" or ", "), or the whole line.
std::string first(const std::string& said) { return said.substr(0, said.find_first_of(" ,")); }

const char* kAnimals = R"(
# the animals: who eats, hunts and chases whom
lion eat zebra.   lion hunt zebra.   lion chase zebra
tiger eat deer;   tiger hunt deer;   tiger chase deer
wolf hunt deer;   wolf chase deer
cow eat grass;    sheep eat grass;   goat eat grass
cow graze field;  sheep graze field; goat graze field; horse graze field
grass cover hill
zebra run fast;   deer run fast
dog chase cat;    cat chase mouse
)";

}  // namespace

int main() {
  synaptic::Interpreter in(7);
  CHECK(in.run(kAnimals).empty());   // writes say nothing
  CHECK(in.concepts() == 16 && in.operators() == 6 && in.facts() == 20);
  CHECK(in.run("lion eat zebra").empty() && in.facts() == 20);   // a meaning written again is the one fact

  auto ask = [&](const std::string& program) {
    const auto out = in.run(program);
    const std::string said = out.empty() ? "" : out.back();
    std::printf("  %-34s -> %s\n", program.c_str(), said.c_str());
    return said;
  };
  // ---- queries: forward, and the inverse
  CHECK(first(ask("lion eat ?")) == "zebra");
  CHECK(first(ask("dog chase ?")) == "cat");
  CHECK(first(ask("? chase mouse")) == "cat");
  const std::string grazer = first(ask("? graze field"));
  CHECK(grazer == "cow" || grazer == "sheep" || grazer == "goat" || grazer == "horse");
  // ---- a query fed on: what chases the one that chases the mouse
  CHECK(first(ask("? chase (? chase mouse)")) == "dog");
  // ---- tests
  CHECK(ask("lion eat zebra?") == "yes");
  CHECK(ask("dog chase cat?") == "yes");
  // ---- a misspelt name: read as the name nearest it, inside its cell; a name nothing is near, unknown
  CHECK(first(ask("lionn eat ?")) == "zebra");
  CHECK(ask("quorvelline eat ?") == "unknown: quorvelline");

  // ---- a definition: a composition, the first term turning first; a denial; modifiers and roles
  synaptic::Interpreter med(11);
  med.run(R"(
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
cure := kill . cause
)");
  auto said = [&](const std::string& p) {
    const auto out = med.run(p);
    const std::string s = out.empty() ? "" : out.back();
    std::printf("  %-34s -> %s\n", p.c_str(), s.c_str());
    return s;
  };
  CHECK(first(said("penicillin kill ?")) == "bacteria");
  CHECK(first(said("? discover penicillin")) == "fleming");
  CHECK(first(said("penicillin discover@in ?")) == "1928");
  CHECK(first(said("plant+green use ?")) == "sunlight");
  CHECK(first(said("? make (? discover^ fleming)")) == "mould");   // what makes what fleming discovered
  CHECK(said("antibiotic kill virus?") == "no");
  CHECK(said("antibiotic kill bacteria?") == "yes");
  CHECK(first(said("penicillin cure ?")) == "infection");   // kill, then cause: through bacteria
  {   // the inverse: cause undone, then kill -- both kill bacteria, which cause infection
    const std::string c = said("? cure infection");
    CHECK((first(c) == "penicillin" || first(c) == "antibiotic") && c.find("penicillin") != std::string::npos && c.find("antibiotic") != std::string::npos);
  }
  // ---- what a program compiles to
  const auto code = med.compile("penicillin cure ?\n? discover penicillin\nantibiotic kill virus?");
  CHECK(code.size() == 3 && code[0] == "Load penicillin; Turn kill; Ask; Snap; Turn cause; Ask");
  CHECK(code[1] == "Load penicillin; Turn discover^; Ask");
  CHECK(code[2] == "Load antibiotic; Turn kill; Test virus");

  // ---- the Monte Carlo simulator: draws from the subject's cap, the shares they land in
  {
    const std::string sh = said("penicillin kill ?~");
    CHECK(first(sh) == "bacteria" && sh.find("draws)") != std::string::npos);
    const std::string in = said("antibiotic kill bacteria?~");
    CHECK(std::stof(in) > 0.5f && in.find("inside") != std::string::npos);
  }
  // ---- the reasoning engine: the chains from one concept to another, shortest first; and what it finds, grown into
  // an operator of its own
  {
    synaptic::Interpreter why(11);   // the memory without cure: what reasoning composes
    why.run("penicillin kill bacteria\nbacteria cause infection\nmould make penicillin\nfleming discover penicillin\nvirus cause flu\nplant need water");
    const std::string because = why.run("penicillin ?? infection").back();
    std::printf("  %-34s -> %s\n", "penicillin ?? infection (no cure)", because.c_str());
    CHECK(because.rfind("kill . cause (", 0) == 0);
    const std::string who = said("fleming ?? mould");   // fleming discovered what mould makes
    CHECK(who.rfind("discover . make^ (", 0) == 0);
    CHECK(said("penicillin ?? infection").rfind("cure (", 0) == 0);   // with cure grown: one step
    CHECK(said("explains := fleming ?? mould") == "explains := discover . make^");
    CHECK(first(said("fleming explains ?")) == "mould");
    CHECK(med.compiled("cure") && med.compiled("explains"));   // each compiled into an operator of its own
    med.run("aspirin kill bacteria");   // the memory grows: what cure composes grows with it
    CHECK(first(said("aspirin cure ?")) == "infection");
    CHECK(said("penicillin ?? quorvelline") == "unknown: quorvelline");
  }
  CHECK(med.machine().name().rfind("cpu", 0) == 0);   // the backend it was given
  CHECK(said("space") == "6 qubits, 64 dimensions");   // a small memory its facts all known in the first space: no growth

  // ---- the actors: a program's reads all at once, said in the order they stand -- the same as each alone
  {
    const std::vector<std::string> reads = {"penicillin kill ?", "? discover penicillin", "antibiotic kill virus?", "penicillin cure ?",
                                            "? make (? discover^ fleming)", "fleming ?? mould", "plant+green use ?", "penicillin kill ?~"};
    std::string together;
    for (int round = 0; round < 4; ++round)
      for (const auto& r : reads) together += r + "\n";
    const auto all = med.run(together);
    bool same = all.size() == 4 * reads.size();
    for (std::size_t i = 0; same && i < all.size(); ++i) same = all[i] == med.run(reads[i % reads.size()]).front();
    CHECK(same);
    CHECK(med.actors().actors() > 1);   // the reads, and the concepts reasoning reached, each on an actor
  }

  // ---- the image: the memory kept, read back by another run, answering as it did
  const std::string image = (std::filesystem::temp_directory_path() / "synaptic-test.syni").string();
  CHECK(med.save(image));
  synaptic::Interpreter again(11);
  CHECK(again.load(image));
  CHECK(again.concepts() == med.concepts() && again.facts() == med.facts());
  CHECK(again.run("penicillin kill ?") == med.run("penicillin kill ?"));
  CHECK(again.run("penicillin cure ?") == med.run("penicillin cure ?"));   // the definition kept too
  std::filesystem::remove(image);

  if (fails) std::printf("synaptic: %d checks failed\n", fails);
  else std::printf("synaptic: all checks passed\n");
  return fails ? 1 : 0;
}
