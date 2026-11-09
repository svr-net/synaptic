// Learning a memory as it grows (issue #8): a fact written into a memory larger than learning's check sample (kCheck
// facts) is learned -- written in one go or one at a time, each read after -- and what the memory knew stays known.
// Before the fix a memory of 1,000 facts answered 0 of 20 new facts first: its learning checked itself on a sample the
// new facts were seldom in, and its step's length had shrunk too far to move anything. More new facts than the sample
// (as an ingest's write of a capsule read on: all its facts new) are learned with the whole, from a step's first
// length: learned fact by fact, a few hundred at a time, a 13 MB write took hours.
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

namespace {

constexpr int kFacts = 1000, kNew = 20, kMany = 800;
static_assert(kFacts > int(compute::network::kCheck), "larger than learning's check sample");
static_assert(kMany > int(compute::network::kCheck), "more new facts than learning's check sample");

std::string last(synaptic::Interpreter& in, const std::string& p) {
  const auto out = in.run(p);
  return out.empty() ? "" : out.back();
}
std::string object(int i) { return "c" + std::to_string((i * 7919 + 13) % kFacts); }
std::string base() {
  std::string text;
  for (int i = 0; i < kFacts; ++i) text += "c" + std::to_string(i) + " r" + std::to_string(i % 7) + " " + object(i) + "\n";
  return text;
}
// Of a hundred of the memory's facts, those it answers first.
int baseKnown(synaptic::Interpreter& in) {
  int good = 0;
  for (int i = 0; i < kFacts; i += kFacts / 100)
    good += last(in, "c" + std::to_string(i) + " r" + std::to_string(i % 7) + " ?").rfind(object(i) + " ", 0) == 0;
  return good;
}
std::string fresh(int k) { return "novel" + std::to_string(k) + " zap target" + std::to_string(k); }
int freshKnown(synaptic::Interpreter& in) {
  int good = 0;
  for (int k = 0; k < kNew; ++k) good += last(in, "novel" + std::to_string(k) + " zap ?").rfind("target" + std::to_string(k) + " ", 0) == 0;
  return good;
}

}  // namespace

int main(int argc, char** argv) {
  // a part alone (base, batch, single: ctest runs them side by side), or all of them
  const std::string part = argc > 1 ? argv[1] : "all";
  auto runs = [&](const char* p) { return part == "all" || part == p; };
  int before = 0;
  {
    synaptic::Interpreter in(5);
    in.run(base()), in.run("learn");
    before = baseKnown(in);
    std::printf("  %d facts learned: %d/100 answered first\n", kFacts, before);
    CHECK(before >= 85);
  }
  if (runs("batch"))
  // ---- new facts written in one go, then read (one interpreter at a time: each has its own actors)
  {
    synaptic::Interpreter in(5);
    in.run(base()), in.run("learn");
    std::string text;
    for (int k = 0; k < kNew; ++k) text += fresh(k) + "\n";
    in.run(text);
    const int got = freshKnown(in), kept = baseKnown(in);
    std::printf("  %d new facts in one go: %d answered first; the memory's: %d/100\n", kNew, got, kept);
    CHECK(got >= kNew - 2);
    CHECK(kept >= before - 5);
  }
  // ---- new facts one at a time, each read straight after (as a REPL would)
  if (runs("single")) {
    synaptic::Interpreter in(5);
    in.run(base()), in.run("learn");
    int got = 0;
    for (int k = 0; k < kNew; ++k) {
      in.run(fresh(k));
      got += last(in, "novel" + std::to_string(k) + " zap ?").rfind("target" + std::to_string(k) + " ", 0) == 0;
    }
    const int kept = baseKnown(in);
    std::printf("  %d new facts one at a time: %d answered first; the memory's: %d/100\n", kNew, got, kept);
    CHECK(got >= kNew - 2);
    CHECK(freshKnown(in) >= kNew - 2);   // and still known once all are written
    CHECK(kept >= before - 5);
  }

  // ---- more new facts than the check sample, in one go: learned with the whole
  if (runs("many")) {
    synaptic::Interpreter in(5);
    in.run(base()), in.run("learn");
    std::string text;
    for (int k = 0; k < kMany; ++k) text += "many" + std::to_string(k) + " zip goal" + std::to_string(k) + "\n";
    in.run(text);
    int got = 0;
    for (int k = 0; k < kMany; k += kMany / 100)
      got += last(in, "many" + std::to_string(k) + " zip ?").rfind("goal" + std::to_string(k) + " ", 0) == 0;
    const int kept = baseKnown(in);
    std::printf("  %d new facts in one go: %d/100 answered first; the memory's: %d/100\n", kMany, got, kept);
    CHECK(got >= 85);
    CHECK(kept >= before - 5);
  }

  if (fails) std::printf("learning: %d checks failed\n", fails);
  else std::printf("learning: all checks passed\n");
  return fails ? 1 : 0;
}
