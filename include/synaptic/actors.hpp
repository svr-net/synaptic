// synaptic -- the actors: the orchestration and processing engine, virtual actors run in parallel, asynchronously,
// with no lock anywhere (compare-exchange and spin-waits only: compute/parallel.hpp's relax, spin and Lazy).
//
//   * An actor is virtual: addressed by its type and a key, it is made on its first turn -- once, whoever sent first
//     -- and is there from then on; nothing creates, finds or keeps track of one.
//   * Each actor takes its messages one at a time, in the order they came (its turn): what it holds is never touched
//     by two threads at once. Different actors' turns run at once, on every core.
//   * `tell` sends a message and goes on; `ask` sends one and returns a Future of what it answers. A thread that waits
//     on a Future runs other actors' turns meanwhile (it helps): no thread ever sleeps on a lock, and waiting never
//     takes a core from the work it waits on. An actor must not wait on an answer of its own (its turn is the one
//     running).
//   * A worker with nothing to do spins a little, then parks: it waits on the runtime's work epoch (C++20
//     std::atomic::wait, the OS's futex -- no mutex), and a message sent wakes one. An idle runtime burns no core.
//
// The pieces: an actor's mailbox is a stack pushed by compare-exchange and taken whole by its turn (in the order it
// came); the actors with messages wait in a ring (one slot each at most) claimed by compare-exchange on its positions,
// each slot's sequence number telling the turn it is for -- so a slot taken is never taken again by a stale reader.
// The runtime keeps nothing of what passes through it.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

#include "parallel.hpp"

namespace synaptic::actors {

class Runtime;

// What an answer will be: ready once the actor's turn has given it. `get` waits, helping meanwhile.
template <class T>
class Future {
 public:
  struct Shared {
    std::atomic<std::uint8_t> ready{0};
    std::optional<T> value;
    std::exception_ptr error;
  };
  Future(Runtime* rt, std::shared_ptr<Shared> s) : rt_(rt), s_(std::move(s)) {}
  bool ready() const { return s_->ready.load(std::memory_order_acquire) != 0; }
  T get();

 private:
  Runtime* rt_;
  std::shared_ptr<Shared> s_;
};

class Runtime {
 public:
  // `workers` threads beside the ones that wait on Futures (which help): by default one fewer than the CPU's cores.
  static std::size_t defaultWorkers() { return std::max(1u, std::thread::hardware_concurrency()) - 1; }
  explicit Runtime(std::size_t workers = defaultWorkers()) {
    for (std::size_t i = 0; i < workers; ++i)
      threads_.emplace_back([this] {
        for (unsigned idle = 0; !stop_.load(std::memory_order_acquire);) {
          const std::uint32_t seen = epoch_.load(std::memory_order_seq_cst);   // before looking for work
          if (turn()) idle = 0;
          else if (++idle < 64) compute::relax();
          else if (idle < 128) std::this_thread::yield();
          else {   // park until a message is sent (or the runtime stops): the epoch moved since `seen` wakes it
            sleepers_.fetch_add(1, std::memory_order_seq_cst);
            if (!stop_.load(std::memory_order_seq_cst)) epoch_.wait(seen, std::memory_order_seq_cst);
            sleepers_.fetch_sub(1, std::memory_order_seq_cst);
            idle = 0;
          }
        }
      });
  }
  ~Runtime() {
    help([] { return false; }, true);   // what is queued is run
    stop_.store(true, std::memory_order_seq_cst);
    epoch_.fetch_add(1, std::memory_order_seq_cst), epoch_.notify_all();
    for (auto& t : threads_) t.join();
  }
  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;
  std::size_t workers() const { return threads_.size(); }

  // A message to actor A of `key`: `f(a)` on its turn.
  template <class A, class F>
  void tell(std::uint64_t key, F&& f) {
    send(activation<A>(key), [g = std::forward<F>(f)](void* a) mutable { g(*static_cast<A*>(a)); });
  }
  // ... and what it answers, as a Future.
  template <class A, class F, class R = std::invoke_result_t<F&, A&>>
  Future<R> ask(std::uint64_t key, F&& f) {
    auto s = std::make_shared<typename Future<R>::Shared>();
    send(activation<A>(key), [s, g = std::forward<F>(f)](void* a) mutable {
      try {
        s->value.emplace(g(*static_cast<A*>(a)));
      } catch (...) {
        s->error = std::current_exception();
      }
      s->ready.store(1, std::memory_order_release);
    });
    return Future<R>(this, std::move(s));
  }
  // Runs turns on this thread until `done()` holds; with `drained`, until no turn is left either.
  template <class Done>
  void help(Done&& done, bool drained = false) {
    for (unsigned idle = 0; !done();) {
      if (turn()) idle = 0;
      else if (drained && pending_.load(std::memory_order_acquire) == 0) return;
      else if (++idle < 64) compute::relax();
      else std::this_thread::yield();
    }
  }
  // Every message sent so far taken (this thread helps).
  void drain() { help([] { return false; }, true); }
  // The actors made so far.
  std::size_t actors() const { return made_.load(std::memory_order_relaxed); }

 private:
  struct Note {
    std::function<void(void*)> run;
    Note* next = nullptr;
  };
  struct Activation {
    std::atomic<Note*> mail{nullptr};          // pushed by compare-exchange, newest first
    std::atomic<std::uint8_t> queued{0};       // 1 while it waits in the ring or takes its turn
    std::shared_ptr<void> (*make)(std::uint64_t) = nullptr;
    std::uint64_t key = 0;
    std::shared_ptr<void> actor;               // made on its first turn (an activation two senders raced to publish
                                               // and the directory dropped never makes one)
  };
  struct Key {
    std::size_t type;
    std::uint64_t key;
    bool operator==(const Key& k) const { return type == k.type && key == k.key; }
  };
  struct KeyHash {
    std::size_t operator()(const Key& k) const { return k.type * 0x9e3779b97f4a7c15ull ^ (k.key + 0x7f4a7c15ull + (k.type << 6)); }
  };

  template <class A>
  Activation& activation(std::uint64_t key) {
    return directory_.get(Key{typeid(A).hash_code(), key}, [&] {   // made in place: an activation never moves
      return Activation{{nullptr}, {0}, [](std::uint64_t k) -> std::shared_ptr<void> { return std::make_shared<A>(k); }, key, nullptr};
    });
  }
  void send(Activation& a, std::function<void(void*)> run) {
    pending_.fetch_add(1, std::memory_order_acq_rel);
    Note* n = new Note{std::move(run), nullptr};
    Note* head = a.mail.load(std::memory_order_relaxed);
    do n->next = head;
    while (!a.mail.compare_exchange_weak(head, n, std::memory_order_seq_cst, std::memory_order_relaxed));
    schedule(a);
  }
  // Into the ring, once: the thread that turns `queued` from 0 to 1 puts it there. (A sender's mail then `queued`,
  // a turn's `queued` then mail: sequentially consistent both ways, so one of the two always sees the other -- no
  // message is left in a mailbox no turn will take.)
  void schedule(Activation& a) {
    std::uint8_t idle = 0;
    if (a.queued.compare_exchange_strong(idle, 1, std::memory_order_seq_cst)) {
      // a full ring: this thread takes a turn of an actor waiting in it, so a slot frees (#16: it spun, and when every
      // thread was sending, nobody took a turn)
      while (!ring_.push(&a))
        if (!turn()) compute::relax();
      // a parked worker woken: the epoch moved after the push, then the sleepers read (both sequentially consistent:
      // a worker that registered too late to be seen here sees the epoch moved, and does not wait)
      epoch_.fetch_add(1, std::memory_order_seq_cst);
      if (sleepers_.load(std::memory_order_seq_cst)) epoch_.notify_one();
    }
  }
  // One actor's turn, when one waits: its messages taken whole and run in the order they came; then, if more came
  // meanwhile, back into the ring.
  bool turn() {
    Activation* a = ring_.pop();
    if (!a) return false;
    Note* n = a->mail.load(std::memory_order_acquire);
    while (n && !a->mail.compare_exchange_weak(n, nullptr, std::memory_order_acq_rel, std::memory_order_acquire)) {}
    Note* order = nullptr;   // oldest first
    while (n) {
      Note* next = n->next;
      n->next = order, order = n, n = next;
    }
    if (!a->actor) a->actor = a->make(a->key), made_.fetch_add(1, std::memory_order_relaxed);   // its first turn
    std::size_t ran = 0;
    for (Note* m = order; m;) {
      Note* next = m->next;
      m->run(a->actor.get());
      delete m, ++ran, m = next;
    }
    a->queued.store(0, std::memory_order_seq_cst);
    if (a->mail.load(std::memory_order_seq_cst)) schedule(*a);
    pending_.fetch_sub(ran, std::memory_order_acq_rel);
    return true;
  }

  // The ring of actors that wait for their turn: each slot's sequence number says whose turn it is -- a writer's at
  // position p when it is p, a reader's when it is p + 1 -- and positions are claimed by compare-exchange.
  class Ring {
   public:
    Ring() : slot_(kSize) {
      for (std::size_t i = 0; i < kSize; ++i) slot_[i].seq.store(i, std::memory_order_relaxed);
    }
    // Into the ring, or false when it is full (the caller takes a turn meanwhile).
    bool push(Activation* a) {
      for (std::size_t pos = tail_.load(std::memory_order_relaxed);;) {
        Slot& s = slot_[pos & (kSize - 1)];
        const std::size_t seq = s.seq.load(std::memory_order_acquire);
        if (seq == pos) {
          if (tail_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
            s.a = a, s.seq.store(pos + 1, std::memory_order_release);
            return true;
          }
        } else if (seq < pos) {   // full: a reader is behind
          return false;
        } else {
          pos = tail_.load(std::memory_order_relaxed);
        }
      }
    }
    Activation* pop() {
      for (std::size_t pos = head_.load(std::memory_order_relaxed);;) {
        Slot& s = slot_[pos & (kSize - 1)];
        const std::size_t seq = s.seq.load(std::memory_order_acquire);
        if (seq == pos + 1) {
          if (head_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
            Activation* a = s.a;
            s.seq.store(pos + kSize, std::memory_order_release);
            return a;
          }
        } else if (seq < pos + 1) {
          return nullptr;   // empty
        } else {
          pos = head_.load(std::memory_order_relaxed);
        }
      }
    }

   private:
    static constexpr std::size_t kSize = std::size_t(1) << 16;   // actors waiting at once, at most (a sender past it takes turns)
    struct Slot {
      std::atomic<std::size_t> seq{0};
      Activation* a = nullptr;
    };
    std::vector<Slot> slot_;
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
  };

  compute::Lazy<Key, Activation, KeyHash> directory_{1 << 14};
  Ring ring_;
  std::atomic<std::size_t> pending_{0}, made_{0};
  std::atomic<std::uint32_t> epoch_{0}, sleepers_{0};   // work sent (a count that wraps), and the workers parked
  std::atomic<bool> stop_{false};
  std::vector<std::thread> threads_;
};

template <class T>
T Future<T>::get() {
  rt_->help([this] { return ready(); });
  if (s_->error) std::rethrow_exception(s_->error);
  return std::move(*s_->value);
}

}  // namespace synaptic::actors
