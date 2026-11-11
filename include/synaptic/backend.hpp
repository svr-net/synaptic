// synaptic -- the backend: the machine's kernels behind an interface the runtime is given (injected). A backend runs
// a program on the memory and learns facts into the memory. There is one,
// svr-net/compute's geometric learning on the CPU (compute/geometric_cga.hpp; compute/LEARNING.md): the owner's rule
// on method -- elliptic CGA only, the facts determining the geometry directly.
//
// Not ported yet: the GPU's backend (compute's simulated QPU ran the old learning's kernels).
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>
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
  // Whose memory it holds: a backend given to more than one interpreter holds the last settled, and each settles its
  // own again before it reads.
  const void* reader = nullptr;
  // The memory the reads that follow read, as the interpreter settled it (written, learned, or read from an image)
  // before they go out: its points and caps (m), its concepts' and operators' names and its facts. No reads are under way while it
  // is called.
  virtual void settled(const net::State& m, const std::vector<std::string>& names, const std::vector<std::string>& parts,
               const std::vector<Fact>& facts) = 0;
  virtual prog::Run run(const net::State& m, const prog::Program& p) = 0;
  // The facts learned into the memory: its points and caps as the facts determine them (compute's geometric learning:
  // no rate, no rival, no loss, no budget).
  virtual void learn(net::State& m, const std::vector<std::string>& names, const std::vector<std::string>& parts,
               const std::vector<Fact>& facts) = 0;
};

// The CPU's: compute's geometric learning (geometric_cga.hpp) and the machine read on it. A fact is one reflection in
// the sphere bisecting its subject and object, kept on its own; an operator is its facts' reflections. A program's
// turns in a row are one operator (a fact's key, or a key undone: the fact read back): the point is turned by each
// fact of it whose subject's cap (its object's, read back) holds the point -- so a turn may give several points, and
// an Ask answers the caps any of them lies in.
class Cpu final : public Backend {
  geo::Memory mem_;
  // A run of turns, read: the facts (their numbers in the memory) it turns there, and those it turns back. A fact is
  // read by its key, and by its key less the modifiers of its answer (the turns at the end of the way read that undo a
  // modifier): a question does not know them, and a modifier only narrows -- "plant hormones be ?" reads the fact that
  // says chemical signals.
  std::map<Key, std::vector<std::uint32_t>> there_, back_;

  void fill(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts) {
    mem_ = geo::Memory{};
    there_.clear(), back_.clear();
    mem_.names = names;
    std::map<Key, std::uint32_t> verb;   // each key said, its number in the memory
    const auto bare = [&](Key k) {       // less the modifiers undone at its end
      while (k.size() > 1 && (k.back() & 1u) && parts[k.back() >> 1][0] == '+') k.pop_back();
      return k;
    };
    const auto read = [](std::map<Key, std::vector<std::uint32_t>>& by, const Key& k, std::uint32_t v) {
      auto& ids = by[k];
      if (std::find(ids.begin(), ids.end(), v) == ids.end()) ids.push_back(v);
    };
    for (const Fact& f : facts) {
      const Key k = keyOf(f);
      const auto [at, fresh] = verb.emplace(k, std::uint32_t(verb.size()));
      mem_.facts.push_back({f.s, at->second, f.o});
      if (!fresh) continue;
      read(there_, k, at->second), read(there_, bare(k), at->second);
      read(back_, undone(k), at->second), read(back_, bare(undone(k)), at->second);
    }
    std::sort(mem_.facts.begin(), mem_.facts.end());
    mem_.facts.erase(std::unique(mem_.facts.begin(), mem_.facts.end()), mem_.facts.end());
  }
 public:
  std::string name() const override { return "cpu (geometric)"; }
  void settled(const net::State& m, const std::vector<std::string>& names, const std::vector<std::string>& parts,
               const std::vector<Fact>& facts) override {
    fill(names, parts, facts);
    mem_.qubits = m.qubits;
    mem_.point.assign(m.point.begin(), m.point.end()), mem_.radius.assign(m.radius.begin(), m.radius.end());
    geo::index(mem_);
  }
  // Learned from the names' places, in the names' first space -- and the space grown, a qubit at a time, while a cap
  // holds what nothing says belongs in it and a qubit more keeps more apart (compute's settleGrowing).
  void learn(net::State& m, const std::vector<std::string>& names, const std::vector<std::string>& parts,
             const std::vector<Fact>& facts) override {
    fill(names, parts, facts);
    geo::settleGrowing(mem_, mostQubits());
    m.qubits = mem_.qubits;
    m.point.assign(mem_.point.begin(), mem_.point.end()), m.radius.assign(mem_.radius.begin(), mem_.radius.end());
    m.sign.resize(names.size());
    for (std::size_t c = 0; c < names.size(); ++c) m.sign[c] = geo::signs(mem_.at(std::uint32_t(c)), 64);
  }
  prog::Run run(const net::State&, const prog::Program& p) override { return runOn(p); }

 private:
  // Whether a cap of radius `rho` (cos) about a point at inner product `a` with a cap's centre lies wholly inside that
  // cap, of radius `r`: the angle between the centres and the cap's own, together, within the other's -- cos of their
  // sum at least r. A cap of one point: inside when the point is.
  // The largest space a memory may grow to: compute's (2^10 dimensions), or fewer qubits where SYNAPTIC_QUBITS says so
  // (6: the first space, never grown) -- for the owner to set, and to measure by; unset, growth is as decided.
  static int mostQubits() {
    const char* q = std::getenv("SYNAPTIC_QUBITS");
    return q && *q ? std::clamp(std::atoi(q), geo::kQubits, geo::kMaxQubits) : geo::kMaxQubits;
  }
  static bool within(double a, float rho, float r) {
    if (1.0 - double(rho) < 1e-6) return a >= r;
    if (a < -double(rho)) return false;   // the two angles together pass the sphere's far side
    return a * rho - std::sqrt(std::max(0.0, 1.0 - a * a)) * std::sqrt(std::max(0.0, 1.0 - double(rho) * rho)) >= r;
  }
  prog::Run runOn(const prog::Program& program) const {
    const std::size_t D = std::size_t(mem_.dims());
    prog::Run r;
    std::vector<float> pts, out;   // the points the program is at (D each)
    float rho = 1;                 // the cap they carry: that of the concept they came from (a turn keeps its angle)
    bool whole = true;             // so far, each concept gone through held the whole cap carried to it
    for (std::size_t at = 0; at < program.size() && r.ok; ++at) {
      const prog::Instr& in = program[at];
      switch (in.op) {
        case prog::Op::Load:
          pts.assign(mem_.at(in.at), mem_.at(in.at) + D), r.from = in.at, rho = mem_.radius[in.at];
          break;
        case prog::Op::Turn: {   // the turns in a row: one operator
          Key k;
          for (; at < program.size() && program[at].op == prog::Op::Turn; ++at) k.push_back(program[at].at * 2 + std::uint32_t(program[at].back));
          --at;
          out.clear();
          for (std::size_t q = 0; q < pts.size(); q += D) {
            if (const auto v = there_.find(k); v != there_.end())
              for (const std::uint32_t id : v->second) geo::turn(mem_, &pts[q], id, false, out);
            if (const auto v = back_.find(k); v != back_.end())
              for (const std::uint32_t id : v->second) geo::turn(mem_, &pts[q], id, true, out);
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
          if (r.ok) {
            const std::uint32_t c = r.ranked.front().second;
            bool held = false;
            for (std::size_t q = 0; q < pts.size(); q += D) held = held || within(geo::dot(&pts[q], mem_.at(c), int(D)), rho, mem_.radius[c]);
            whole = whole && held;
            r.from = c, rho = mem_.radius[c], pts.assign(mem_.at(c), mem_.at(c) + D);
          }
          break;
        case prog::Op::Test: {
          double deepest = -1;
          bool held = false;
          for (std::size_t q = 0; q < pts.size(); q += D) {
            const double a = geo::dot(&pts[q], mem_.at(in.at), int(D));
            deepest = std::max(deepest, geo::depth(a, mem_.radius[in.at]));
            held = held || within(a, rho, mem_.radius[in.at]);
          }
          r.depth = float(deepest), r.whole = whole && held;
          break;
        }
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
