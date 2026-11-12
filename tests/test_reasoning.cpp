// The reasoning engine on a verb of many objects (issue #14): field is grazed by four, each giving its own; the chain
// from field to what one of them gives goes through the second, third or fourth cap graze^ lands in, not only the
// deepest. Before the fix the engine followed the deepest cap alone: on these five seeds it found the true chain
// (graze^ . give, or graze^ . pull) among its first three 3 times in 20, and no chain at all 4 times; it now finds it
// 9 times, and a chain 19 times. (The memory tells a verb's direction poorly -- issue #19 -- which bounds what any
// search finds; the thresholds here sit between the two.)
// On the geometric learning (compute/LEARNING.md) a step goes to every cap the turned point lies in: a chain 20 of 20,
// the true chain 20 of 20.
#include <cstdio>
#include <string>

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
  int found = 0, right = 0, all = 0;
  for (std::uint64_t seed : {7, 11, 3, 5, 13}) {
    synaptic::Interpreter in(seed);
    in.run("cow graze field; sheep graze field; goat graze field; horse graze field\ncow give milk\nsheep give wool\ngoat give cheese\nhorse pull cart");
    for (const char* q : {"field ?? milk", "field ?? wool", "field ?? cheese", "field ?? cart"}) {
      const std::string a = in.run(q).back();
      ++all, found += a != "no chain";
      right += a.find("graze^ . give") != std::string::npos || a.find("graze^ . pull") != std::string::npos;
    }
  }
  std::printf("  a chain found %d/%d; the true chain among the first three %d/%d\n", found, all, right, all);
  CHECK(found >= 18);
  CHECK(right >= 6);

  // what was found before stays found: a definition's compiled operator in one step, the composition it grows
  synaptic::Interpreter med(11);
  med.run("penicillin kill bacteria\nantibiotic kill bacteria\nbacteria cause infection\nmould make penicillin\nfleming discover penicillin\nvirus cause flu\nplant need water");
  CHECK(med.run("penicillin ?? infection").back().rfind("kill . cause (", 0) == 0);
  CHECK(med.run("fleming ?? mould").back().rfind("discover . make^ (", 0) == 0);
  med.run("cure := kill . cause");
  {   // found, as one step (first in a memory larger than this one: tests/test_synaptic.cpp)
    const std::string a = med.run("penicillin ?? infection").back();
    std::printf("  penicillin ?? infection, with cure: %s\n", a.c_str());
    CHECK(a.rfind("cure (", 0) == 0 || a.find("; cure (") != std::string::npos);
  }

  if (fails) std::printf("reasoning: %d checks failed\n", fails);
  else std::printf("reasoning: all checks passed\n");
  return fails ? 1 : 0;
}
