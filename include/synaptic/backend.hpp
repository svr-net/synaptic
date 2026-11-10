// synaptic -- the backend: the machine's kernels behind an interface the runtime is given (injected). A backend runs
// a program on the memory, simulates one (the Monte Carlo simulator), and learns facts into the memory. There is one,
// svr-net/compute's geometric learning on the CPU (compute/geometric_cga.hpp; compute/LEARNING.md): the owner's rule
// on method -- elliptic CGA only, the facts determining the geometry directly.
//
// Not ported yet: the GPU's backend (compute's simulated QPU ran the old learning's kernels), and the space growing.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <map>
#include <random>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "capsule/capsule.hpp"
#include "network_cga.hpp"
#include "program_cga.hpp"
#include "geometric_cga.hpp"

namespace synaptic {

namespace net = compute::network;
namespace prog = compute::program;
namespace geo = compute::geometric;

// The memory's own units: a capsule's (capsule/capsule.hpp) -- a turn, a fact, a definition's chain.
using capsule::kTurns;
using capsule::Turn;
using capsule::Fact;

// A fact's operator: its turns as it is said, in turn -- a verb, its denial, its role, the modifiers of its ends -- one
// key (a turn as its part twice, plus one when turned back). The fact read back is its key undone: in reverse, each
// turn turned.
using Key = std::vector<std::uint32_t>;
inline Key keyOf(const Fact& f) {
  Key k;
  for (int t = 0; t < f.n; ++t) k.push_back(f.turn[t].part * 2 + std::uint32_t(f.turn[t].back));
  return k;
}
inline Key undone(Key k) {
  std::reverse(k.begin(), k.end());
  for (std::uint32_t& x : k) x ^= 1u;
  return k;
}

class Backend {
 public:
  virtual ~Backend() = default;
  virtual std::string name() const = 0;
  // The memory the reads that follow read, as the interpreter settled it (written, learned, or read from an image)
  // before they go out: its points and caps (m), its concepts' names and its facts. No reads are under way while it
  // is called.
  virtual void settled(const net::State& m, const std::vector<std::string>& names, const std::vector<Fact>& facts) = 0;
  virtual prog::Run run(const net::State& m, const prog::Program& p) = 0;
  virtual prog::Estimate simulate(const net::State& m, const prog::Program& p, std::uint64_t seed) = 0;
  // The facts learned into the memory: its points and caps as the facts determine them (compute's geometric learning:
  // no rate, no rival, no loss, no budget).
  virtual void learn(net::State& m, const std::vector<std::string>& names, const std::vector<Fact>& facts) = 0;
};

// The CPU's: compute's geometric learning (geometric_cga.hpp) and the machine read on it. A fact is one reflection in
// the sphere bisecting its subject and object, kept on its own; an operator is its facts' reflections. A program's
// turns in a row are one operator (a fact's key, or a key undone: the fact read back): the point is turned by each
// fact of it whose subject's cap (its object's, read back) holds the point -- so a turn may give several points, and
// an Ask answers the caps any of them lies in.
class Cpu final : public Backend {
  geo::Memory mem_;
  std::map<Key, std::uint32_t> verb_;   // each key said, its number in the memory

  void fill(const std::vector<std::string>& names, const std::vector<Fact>& facts) {
    mem_ = geo::Memory{};
    verb_.clear();
    mem_.names = names;
    for (const Fact& f : facts) {
      const auto v = verb_.emplace(keyOf(f), std::uint32_t(verb_.size())).first->second;
      mem_.facts.push_back({f.s, v, f.o});
    }
    std::sort(mem_.facts.begin(), mem_.facts.end());
    mem_.facts.erase(std::unique(mem_.facts.begin(), mem_.facts.end()), mem_.facts.end());
  }
  static void sameSpace(const net::State& m) {
    if (m.dims() != std::size_t(geo::kDims)) throw std::runtime_error("the memory's space is not the names' (2^6 dimensions)");
  }

 public:
  std::string name() const override { return "cpu (geometric)"; }
  void settled(const net::State& m, const std::vector<std::string>& names, const std::vector<Fact>& facts) override {
    sameSpace(m);
    fill(names, facts);
    mem_.point.assign(m.point.begin(), m.point.end()), mem_.radius.assign(m.radius.begin(), m.radius.end());
    geo::reflections(mem_);
  }
  void learn(net::State& m, const std::vector<std::string>& names, const std::vector<Fact>& facts) override {
    sameSpace(m);
    fill(names, facts);
    mem_.point.assign(names.size() * geo::kDims, 0.0f), mem_.radius.assign(names.size(), 1.0f);
    geo::settle(mem_);
    std::copy(mem_.point.begin(), mem_.point.end(), m.point.begin());
    std::copy(mem_.radius.begin(), mem_.radius.end(), m.radius.begin());
    net::signsFromPoints(m);
  }
  prog::Run run(const net::State&, const prog::Program& p) override { return runOn(p, nullptr); }
  prog::Estimate simulate(const net::State&, const prog::Program& p, std::uint64_t seed) override {
    return prog::settle([&](std::size_t from, std::size_t count, std::uint32_t* first, std::uint8_t* in) {
      compute::lanes(count, [&](std::size_t k) {
        const std::size_t i = from + k;
        std::mt19937_64 rng(seed * 0x9e3779b97f4a7c15ull + i);
        const prog::Run r = runOn(p, &rng);
        first[i] = r.ok && !r.ranked.empty() ? r.ranked.front().second : prog::kNone;
        in[i] = r.ok && r.depth > 0;
      });
    });
  }

 private:
  prog::Run runOn(const prog::Program& program, std::mt19937_64* rng) const {
    constexpr std::size_t D = geo::kDims;
    prog::Run r;
    std::vector<float> pts, out;   // the points the program is at (D each)
    for (std::size_t at = 0; at < program.size() && r.ok; ++at) {
      const prog::Instr& in = program[at];
      switch (in.op) {
        case prog::Op::Load:
          pts.assign(mem_.at(in.at), mem_.at(in.at) + D), r.from = in.at;
          break;
        case prog::Op::Turn: {   // the turns in a row: one operator
          Key k;
          for (; at < program.size() && program[at].op == prog::Op::Turn; ++at) k.push_back(program[at].at * 2 + std::uint32_t(program[at].back));
          --at;
          const auto there = verb_.find(k), back = verb_.find(undone(k));
          out.clear();
          for (std::size_t q = 0; q < pts.size(); q += D) {
            if (there != verb_.end()) geo::turn(mem_, &pts[q], there->second, false, out);
            if (back != verb_.end()) geo::turn(mem_, &pts[q], back->second, true, out);
          }
          pts.swap(out);
          break;
        }
        case prog::Op::Ask:
          r.ranked = geo::ask(mem_, pts, [&](std::uint32_t c) { return c == r.from; });
          r.ok = !r.ranked.empty();
          break;
        case prog::Op::Snap:
          r.ok = !r.ranked.empty();
          if (r.ok) r.from = r.ranked.front().second, pts.assign(mem_.at(r.from), mem_.at(r.from) + D);
          break;
        case prog::Op::Test: {
          double deepest = -1;
          for (std::size_t q = 0; q < pts.size(); q += D) deepest = std::max(deepest, geo::depth(geo::dot(&pts[q], mem_.at(in.at)), mem_.radius[in.at]));
          r.depth = float(deepest);
          break;
        }
        case prog::Op::Sample:
          if (rng && r.from != prog::kNone) {
            float x[geo::kDims];
            prog::sample(mem_.at(r.from), mem_.radius[r.from], *rng, x, D);
            pts.assign(x, x + D);
          }
          break;
      }
    }
    if (!pts.empty()) std::copy(pts.begin(), pts.begin() + std::ptrdiff_t(D), r.q);
    return r;
  }
};

// The backends there are, by name; the first is the default.
inline std::vector<std::string> backends() { return {"cpu"}; }
inline std::shared_ptr<Backend> backend(const std::string& name = "cpu") {
  if (name == "cpu") return std::make_shared<Cpu>();
  std::string there;
  for (const auto& b : backends()) there += (there.empty() ? "" : ", ") + b;
  throw std::invalid_argument("no backend \"" + name + "\" (there is: " + there + ")");
}

}  // namespace synaptic
