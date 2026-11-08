// synaptic -- the backends: the machine's kernels behind an interface the runtime is given (injected). A backend runs
// a program on the memory, simulates one (the Monte Carlo simulator), and learns facts into the memory -- growing its
// space, 2^n dimensions, as far as the facts show it needs to. There are two, both svr-net/compute's:
//   cpu     the fused CPU kernels, built three ways -- plain x86-64, AVX2, AVX-512 -- the widest the CPU has chosen as
//           it starts;
//   webgpu  the simulated QPU (compute/qpu.hpp): the same machine on the GPU's kernels (compute/webgpu), natively
//           through wgpu -- any GPU, a software one where there is no other. Built with -DSYNAPTIC_WEBGPU=ON.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "capsule/capsule.hpp"
#include "network_cga.hpp"
#include "program_cga.hpp"
#if defined(COMPUTE_QPU)
#include "qpu.hpp"
#endif

namespace synaptic {

namespace net = compute::network;
namespace prog = compute::program;

// The memory's own units: a capsule's (capsule/capsule.hpp) -- a turn, a fact, a definition's chain.
using capsule::kTurns;
using capsule::Turn;
using capsule::Fact;

// A fact's spheres, in turn: each turn's part's, in reverse for a turn back; all in reverse for the fact back.
inline int spheresOf(const Fact& f, bool back, std::uint32_t* s) {
  int n = 0;
  for (int t = 0; t < f.n; ++t)
    for (int k = 0; k < net::kSpheres; ++k) s[n++] = f.turn[t].part * net::kSpheres + std::uint32_t(f.turn[t].back ? net::kSpheres - 1 - k : k);
  if (back) std::reverse(s, s + n);
  return n;
}

class Backend {
 public:
  virtual ~Backend() = default;
  virtual std::string name() const = 0;
  // The memory the reads that follow read, as the interpreter settled it (written, learned) before they go out -- a
  // backend that holds its own copy of it (the GPU's) takes it here. No reads are under way while it is called.
  virtual void settled(const net::State&) {}
  virtual prog::Run run(const net::State& m, const prog::Program& p) = 0;
  virtual prog::Estimate simulate(const net::State& m, const prog::Program& p, std::uint64_t seed) = 0;
  // The facts learned into the memory, as long as it helps -- and its space grown, a qubit at a time, as long as that
  // helps (compute's learnGrowing: 2^n dimensions, n learned) -- within `budget` facts each space, and 2^most
  // dimensions at most (most = m.qubits: learned in the space as it is). `reversed[i]`: fact i's reverse is said (it
  // learns no step away), for a learning given a part of the memory; by default, as the facts given say.
  virtual void learn(net::State& m, const std::vector<Fact>& facts, std::size_t budget, std::uint64_t seed, int most = net::kMaxQubits,
                     const std::vector<std::uint8_t>* reversed = nullptr) = 0;
};

// The CPU's fused kernels.
class Cpu final : public Backend {
  // the memory as the machine reads it
  static constexpr auto none = [](std::uint32_t) { return false; };
  static auto cap(const net::State& m) {
    return [&m](std::uint32_t c) { return static_cast<const float*>(&m.point[std::size_t(c) * m.dims()]); };
  }
  static auto radius(const net::State& m) {
    return [&m](std::uint32_t c) { return m.radius[c]; };
  }
  static auto sign(const net::State& m) {
    return [&m](std::uint32_t c) { return m.sign[c]; };
  }
  static auto sphere(const net::State& m) {
    return [&m](std::uint32_t q, int k) {
      const std::size_t s = std::size_t(q) * net::kSpheres + std::size_t(k);
      return std::pair<const float*, float>{&m.mirror[s * m.dims()], m.mirrorR[s]};
    };
  }

 public:
  std::string name() const override {
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
    return net::kWidest == 2 ? "cpu (x86-64-v4: AVX-512)" : net::kWidest == 1 ? "cpu (x86-64-v3: AVX2)" : "cpu (x86-64)";
#else
    return "cpu";
#endif
  }
  prog::Run run(const net::State& m, const prog::Program& p) override {
    return prog::run(p, m.concepts(), cap(m), radius(m), sign(m), sphere(m), none, nullptr, m.qubits);
  }
  prog::Estimate simulate(const net::State& m, const prog::Program& p, std::uint64_t seed) override {
    return prog::simulate(p, m.concepts(), cap(m), radius(m), sign(m), sphere(m), none, seed, m.qubits);
  }
  // Learning, the heaviest thing a memory does: in a build with the GPU's (COMPUTE_QPU), each space learned on the
  // process's GPU where it has one of its own (compute's qpu::shared: QPU=off none, QPU=any a software one too) -- on
  // an error there (its memory too small for the network), that space on every core instead, from the memory as it
  // was. Reads stay on the cores.
  void learn(net::State& m, const std::vector<Fact>& facts, std::size_t budget, std::uint64_t seed, int most,
             const std::vector<std::uint8_t>* reversed) override {
#if defined(COMPUTE_QPU)
    if (const compute::qpu::Device* gpu = compute::qpu::shared()) {
      const auto here = [gpu, reversed](net::State& n, const std::vector<Fact>& f, auto s, std::size_t b, std::uint64_t sd) {
        try {
          return gpu->learn(n, f, s, b, sd, reversed);
        } catch (const std::exception& e) {
          std::fprintf(stderr, "synaptic: learning on the GPU: %s -- on the CPU instead\n", e.what());
          return net::learn(n, f, s, b, sd, reversed);
        }
      };
      net::learnGrowingWith(m, facts, spheresOf, budget, seed, here, most);
      return;
    }
#endif
    net::learnGrowing(m, facts, spheresOf, budget, seed, most, reversed);
  }
};

#if defined(COMPUTE_QPU)
// The GPU's: compute's simulated QPU. The memory taken onto the GPU as it settles; runs and simulations of it there,
// from every actor at once; learning there too, the space grown as on the CPU (compute's learnGrowingWith).
class Gpu final : public Backend {
  std::unique_ptr<compute::qpu::Device> d_;
  // The reads under way, gathered: each actor's run waits here with the rest, and the first to find the GPU free takes
  // them all as one batch (compute's runs(): each shape of program one dispatch an instruction, one read back) -- so
  // the reads that come while a batch is on the GPU go together in the next. A compare-exchange and a spin, no lock.
  struct Ask {
    const net::State* m;
    const prog::Program* p;
    prog::Run out;
    std::exception_ptr error;
    std::atomic<int> done{0};
    Ask* next = nullptr;
  };
  std::atomic<Ask*> asks_{nullptr};
  std::atomic<bool> busy_{false};
  // The asks gathered so far, run as one batch (those on another memory, were there any, after it, each alone).
  void serve() {
    std::vector<Ask*> all;
    for (Ask* a = asks_.exchange(nullptr, std::memory_order_acquire); a; a = a->next) all.push_back(a);
    std::reverse(all.begin(), all.end());   // in the order they came
    while (!all.empty()) {
      std::vector<Ask*> one, rest;
      for (Ask* a : all) (a->m == all.front()->m ? one : rest).push_back(a);
      std::vector<prog::Program> ps;
      for (Ask* a : one) ps.push_back(*a->p);
      try {
        std::vector<prog::Run> rs = d_->runs(*one.front()->m, ps);
        for (std::size_t i = 0; i < one.size(); ++i) one[i]->out = std::move(rs[i]);
      } catch (...) {
        for (Ask* a : one) a->error = std::current_exception();
      }
      for (Ask* a : one) a->done.store(1, std::memory_order_release);   // its owner may go on at once: not touched again
      all = std::move(rest);
    }
  }

 public:
  Gpu() {
    std::string why;
    if (!(d_ = compute::qpu::Device::open(&why))) throw std::runtime_error("no GPU: " + why);
  }
  std::string name() const override { return "webgpu (" + d_->name() + ")"; }
  void settled(const net::State& m) override { d_->memory(m); }
  prog::Run run(const net::State& m, const prog::Program& p) override {
    Ask a{&m, &p};
    Ask* head = asks_.load(std::memory_order_relaxed);
    do a.next = head;
    while (!asks_.compare_exchange_weak(head, &a, std::memory_order_release, std::memory_order_relaxed));
    while (a.done.load(std::memory_order_acquire) == 0) {
      bool free = false;
      if (busy_.compare_exchange_strong(free, true, std::memory_order_acquire)) {
        serve();
        busy_.store(false, std::memory_order_release);
      } else {
        std::this_thread::yield();
      }
    }
    if (a.error) std::rethrow_exception(a.error);
    return std::move(a.out);
  }
  prog::Estimate simulate(const net::State& m, const prog::Program& p, std::uint64_t seed) override { return d_->simulate(m, p, seed); }
  void learn(net::State& m, const std::vector<Fact>& facts, std::size_t budget, std::uint64_t seed, int most,
             const std::vector<std::uint8_t>* reversed) override {
    d_->learnGrowing(m, facts, spheresOf, budget, seed, most, reversed);
  }
};
#endif

// The backends there are, by name; the first is the default.
inline std::vector<std::string> backends() {
#if defined(COMPUTE_QPU)
  return {"cpu", "webgpu"};
#else
  return {"cpu"};
#endif
}
inline std::shared_ptr<Backend> backend(const std::string& name = "cpu") {
  if (name == "cpu") return std::make_shared<Cpu>();
#if defined(COMPUTE_QPU)
  if (name == "webgpu") return std::make_shared<Gpu>();
#endif
  std::string there;
  for (const auto& b : backends()) there += (there.empty() ? "" : ", ") + b;
  throw std::invalid_argument("no backend \"" + name + "\" (there is: " + there + ")");
}

}  // namespace synaptic
