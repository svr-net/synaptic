// The actors (synaptic/actors.hpp): virtual -- made by the first message, once; each its messages one at a time, in
// the order each sender sent them (plain counters, no atomics, come out exact under eight senders and every core);
// answers as Futures, errors through them; an actor asking another, its wait helping; an idle runtime parked, burning
// no core (issue #12: its workers once spun on every core forever), and woken by the next message.
#include <atomic>
#include <chrono>
#include <ctime>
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

  // ---- idle: the workers park (a second of nothing, a small share of a core's second), and a message wakes them
  {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));   // past the spin
    const std::clock_t was = std::clock();
    std::this_thread::sleep_for(std::chrono::seconds(1));
    const double cpu = double(std::clock() - was) / CLOCKS_PER_SEC;
    std::printf("  idle for a second: %.3f s of CPU across %zu workers\n", cpu, rt.workers());
    CHECK(cpu < 0.2);
    std::atomic<int> woke{0};
    for (int a = 0; a < kActors; ++a) rt.tell<Counter>(std::uint64_t(a), [&](Counter&) { woke.fetch_add(1); });
    const auto from = std::chrono::steady_clock::now();
    while (woke.load() < kActors && std::chrono::steady_clock::now() - from < std::chrono::seconds(5)) std::this_thread::yield();
    CHECK(woke.load() == kActors);   // run by the woken workers, no thread here helping
    CHECK(rt.ask<Doubler>(9, [](Doubler&) { return 7; }).get() == 7);
  }

  // ---- more actors waiting at once than the ring holds, sent from a runtime with no workers: the sender takes turns
  // as it sends (#16: it spun on the full ring forever, nobody else there to take one)
  {
    synaptic::actors::Runtime alone(0);
    const int kMany = 70000;   // past the ring's 65,536
    std::atomic<int> ran{0};
    for (int a = 0; a < kMany; ++a) alone.tell<Doubler>(std::uint64_t(a), [&](Doubler&) { ran.fetch_add(1); });
    alone.drain();
    std::printf("  %d actors sent to with no workers: %d turns run\n", kMany, ran.load());
    CHECK(ran.load() == kMany);
  }

  if (fails) std::printf("actors: %d checks failed\n", fails);
  else std::printf("actors: all checks passed\n");
  return fails ? 1 : 0;
}
