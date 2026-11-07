// The actors (synaptic/actors.hpp): virtual -- made by the first message, once; each its messages one at a time, in
// the order each sender sent them (plain counters, no atomics, come out exact under eight senders and every core);
// answers as Futures, errors through them; an actor asking another, its wait helping.
#include <atomic>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "synaptic/actors.hpp"

static int fails = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++fails;                                                    \
    }                                                             \
  } while (0)

namespace {

std::atomic<int> made{0};

struct Counter {
  explicit Counter(std::uint64_t k) : key(k) { made.fetch_add(1); }
  std::uint64_t key;
  long total = 0;                 // touched only on the actor's turns: no atomics
  std::vector<int> lastFrom = std::vector<int>(8, -1);
  bool ordered = true;            // each sender's messages came in the order it sent them
};
struct Doubler {
  explicit Doubler(std::uint64_t) {}
};

}  // namespace

int main() {
  synaptic::actors::Runtime rt;
  std::printf("  workers: %zu (and every waiting thread)\n", rt.workers());

  // ---- eight senders, 64 actors, 200000 messages: each actor's turns one at a time, each sender's order kept
  const int kSenders = 8, kActors = 64, kEach = 25000;
  std::vector<std::thread> senders;
  for (int t = 0; t < kSenders; ++t)
    senders.emplace_back([&, t] {
      for (int i = 0; i < kEach; ++i)
        rt.tell<Counter>(std::uint64_t(i % kActors), [t, i](Counter& c) {
          c.total += 1;
          if (i < c.lastFrom[std::size_t(t)]) c.ordered = false;
          c.lastFrom[std::size_t(t)] = i;
        });
    });
  for (auto& s : senders) s.join();
  rt.drain();
  long total = 0;
  bool ordered = true;
  for (int a = 0; a < kActors; ++a) {
    total += rt.ask<Counter>(std::uint64_t(a), [](Counter& c) { return c.total; }).get();
    ordered = ordered && rt.ask<Counter>(std::uint64_t(a), [](Counter& c) { return c.ordered; }).get();
  }
  CHECK(total == long(kSenders) * kEach);
  CHECK(ordered);
  CHECK(made.load() == kActors);   // virtual: made by the first message, once each

  // ---- answers and errors, as Futures
  auto two = rt.ask<Doubler>(1, [](Doubler&) { return 2 * 21; });
  CHECK(two.get() == 42);
  auto bad = rt.ask<Doubler>(1, [](Doubler&) -> int { throw std::runtime_error("no"); });
  bool threw = false;
  try {
    bad.get();
  } catch (const std::runtime_error& e) {
    threw = std::string(e.what()) == "no";
  }
  CHECK(threw);

  // ---- an actor asking others: its wait helps, so it never holds a core the answers need
  auto sum = rt.ask<Doubler>(2, [&rt](Doubler&) {
    std::vector<synaptic::actors::Future<long>> parts;
    for (int a = 0; a < kActors; ++a) parts.push_back(rt.ask<Counter>(std::uint64_t(a), [](Counter& c) { return c.total; }));
    long s = 0;
    for (auto& p : parts) s += p.get();
    return s;
  });
  CHECK(sum.get() == long(kSenders) * kEach);
  CHECK(rt.actors() == std::size_t(kActors) + 2);

  if (fails) std::printf("actors: %d checks failed\n", fails);
  else std::printf("actors: all checks passed\n");
  return fails ? 1 : 0;
}
