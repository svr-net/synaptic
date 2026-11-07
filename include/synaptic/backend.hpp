// synaptic -- the backends: the machine's kernels behind an interface the runtime is given (injected). A backend runs
// a program on the memory, simulates one (the Monte Carlo simulator), and learns facts into the memory -- growing its
// space, 2^n dimensions, as far as the facts show it needs to. The one there
// is is the CPU's: svr-net/compute's fused kernels, built three ways -- plain x86-64, AVX2, AVX-512 -- the widest the
// CPU has chosen as it starts.
#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "network_cga.hpp"
#include "program_cga.hpp"

namespace synaptic {

namespace net = compute::network;
namespace prog = compute::program;

inline constexpr int kTurns = net::kMirrors / net::kSpheres;   // the turns a fact composes, at most

// A turn: a part, reflected in forward or in reverse.
struct Turn {
  std::uint32_t part = 0;
  bool back = false;
};
// A fact: its subject and object, and the turns that take the one to the other.
struct Fact {
  std::uint32_t s = 0, o = 0;
  std::uint8_t n = 0;
  Turn turn[kTurns];
};

class Backend {
 public:
  virtual ~Backend() = default;
  virtual std::string name() const = 0;
  virtual prog::Run run(const net::State& m, const prog::Program& p) = 0;
  virtual prog::Estimate simulate(const net::State& m, const prog::Program& p, std::uint64_t seed) = 0;
  // The facts learned into the memory, as long as it helps -- and its space grown, a qubit at a time, as long as that
  // helps (compute's learnGrowing: 2^n dimensions, n learned) -- within `budget` facts each space.
  virtual void learn(net::State& m, const std::vector<Fact>& facts, std::size_t budget, std::uint64_t seed) = 0;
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
  void learn(net::State& m, const std::vector<Fact>& facts, std::size_t budget, std::uint64_t seed) override {
    net::learnGrowing(
        m, facts,
        [](const Fact& f, bool back, std::uint32_t* s) {
          int n = 0;
          for (int t = 0; t < f.n; ++t)
            for (int k = 0; k < net::kSpheres; ++k) s[n++] = f.turn[t].part * net::kSpheres + std::uint32_t(f.turn[t].back ? net::kSpheres - 1 - k : k);
          if (back) std::reverse(s, s + n);
          return n;
        },
        budget, seed);
  }
};

// The backends there are, by name; the first is the default.
inline std::vector<std::string> backends() { return {"cpu"}; }
inline std::shared_ptr<Backend> backend(const std::string& name = "cpu") {
  if (name == "cpu") return std::make_shared<Cpu>();
  throw std::invalid_argument("no backend \"" + name + "\" (there is: cpu)");
}

}  // namespace synaptic
