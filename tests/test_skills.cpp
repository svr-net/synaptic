// Skills (the owner's: a skill a generic inference engine in elliptic CGA, the memory its input): an operator -- a
// definition, or terms composed -- run on a memory's concepts. The same skill, given another memory, gives that
// memory's context:
//   * its context from a concept: the facts on its way, each step to every cap its turned point lands in at its centre;
//     a context branches as the facts do, and a skill that reaches nothing from a concept gives none;
//   * its domain: the concepts it reaches something from;
//   * the skills a memory holds: its definitions, and those its reasoning fused (v.w);
//   * nothing of a run is kept: the memory is the same after it.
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
std::string one(synaptic::Interpreter& in, const std::string& p) {
  const auto out = in.run(p);
  return out.empty() ? "" : out.back();
}
}  // namespace

int main() {
  const std::string skill = "harm := kill . spread\nhunt := chase . chase\n";
  synaptic::Interpreter medicine(5), farm(5);
  medicine.run("penicillin kill bacteria\nantibiotic kill bacteria\nbacteria spread disease\nantibiotic kill! virus\nvirus spread cold\n" + skill);
  farm.run("fox kill hen\nhen spread mite\nhen spread seed\ndog chase cat\ncat chase mouse\n" + skill);

  // ---- the same skill, two memories: each its own context
  CHECK(one(medicine, "context harm penicillin") == "[<@ penicillin kill bacteria @>; <@ bacteria spread disease @>]");
  CHECK(one(farm, "context harm fox") == "[<@ fox kill hen @>; <@ hen spread mite @>; <@ hen spread seed @>]");   // it branches
  CHECK(one(medicine, "domain harm") == "[antibiotic; penicillin]");
  CHECK(one(farm, "domain harm") == "[fox]");
  CHECK(one(farm, "context hunt dog") == "[<@ dog chase cat @>; <@ cat chase mouse @>]");
  CHECK(one(medicine, "context hunt dog") == "[]");          // a skill that reaches nothing: no context
  CHECK(one(medicine, "context harm bacteria") == "[]");     // nor from a concept it does not start from
  // a denial and an inverse are terms of a skill as any verb is
  CHECK(one(medicine, "spare := kill!\ncontext spare antibiotic") == "[<@ antibiotic kill! virus @>]");
  CHECK(one(farm, "prey := chase^\ncontext prey mouse") == "[<@ cat chase mouse @>]");

  // ---- the skills a memory holds: its definitions, and what its reasoning fused
  const std::string held = one(farm, "skills all");
  CHECK(held.find("harm") != std::string::npos && held.find("hunt") != std::string::npos);
  synaptic::Interpreter grown(5);
  grown.run("ant eat leaf\nleaf hold water\n");
  CHECK(grown.fuse() == 1);
  grown.run("learn");
  CHECK(one(grown, "skills all") == "[eat.hold]");

  // ---- nothing of a run is kept
  const std::size_t facts = farm.facts();
  farm.run("context harm fox\ndomain harm");
  CHECK(farm.facts() == facts);

  if (fails) std::printf("skills: %d checks failed\n", fails);
  else std::printf("skills: all checks passed\n");
  return fails ? 1 : 0;
}
