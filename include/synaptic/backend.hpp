// synaptic -- the backend: the memory's geometry and the machine, behind an interface the runtime is given (injected).
// A backend learns facts into a memory, takes a memory's geometry as a capsule kept it, gives it back, and runs a
// program on it. There is one: svr-net/compute's geometric learning (compute/geometric_cga.hpp, LEARNING.md) and its
// machine (program_cga.hpp), on the CPU's fused kernels (kernels_cga.hpp) -- elliptic CGA only: a concept is a point
// and a cap, a fact one reflection, and the facts determine the geometry directly.
//
// Learning is incremental: facts written into a memory already learned move only the concepts they touch
// (compute's learnMore); a capsule is made from the memory learned whole, so what is kept does not depend on the
// order anything was written in.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "capsule/capsule.hpp"
#include "geometric_cga.hpp"
#include "kernels_cga.hpp"
#include "parallel.hpp"
#include "program_cga.hpp"
#if defined(COMPUTE_QPU)
#include "qpu.hpp"
#endif

namespace synaptic {

namespace prog = compute::program;
namespace geo = compute::geometric;
namespace kern = compute::kernels;

inline constexpr std::uint32_t kNone = geo::kNone;

// The memory's own units: a capsule's (capsule/capsule.hpp) -- a turn, a fact, a definition's chain, its geometry.
using capsule::kTurns;
using capsule::Turn;
using capsule::Fact;
using capsule::Geometry;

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
  // Another of its kind, with no memory: for a memory read beside this one.
  virtual std::shared_ptr<Backend> another() const = 0;
  // Whose memory it holds: a backend given to more than one interpreter holds the last one's, and each gives it its
  // own again before it reads.
  const void* reader = nullptr;
  // The memory learned: its concepts' and operators' names and its facts, as the interpreter numbers them now. Facts
  // more than it last learned are learned into it; anything else, or `whole`, learns it whole, from the names' places
  // in the first space -- what does not depend on the order anything was written in.
  virtual void learn(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
                     bool whole) = 0;
  // A memory taken as a capsule kept it: its geometry as it is, nothing learned.
  virtual void take(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
                    const Geometry& g) = 0;
  // The memory's geometry, in the order of its names, each point in the fewest bits a coordinate it needs: so that
  // every fact is answered and nothing answers that the floats' memory does not.
  virtual Geometry geometry() = 0;
  // Each concept's place (concepts at one point have one place) and its cap's radius.
  virtual std::vector<std::uint32_t> places() const = 0;
  virtual std::vector<float> radii() const = 0;
  virtual int qubits() const = 0;
  virtual prog::Run run(const prog::Program& p) const = 0;
};

// Whether learning's scans go to a GPU: in a build with compute's GPU kernels (COMPUTE_QPU), where the process has a
// GPU of its own (compute's qpu::shared: QPU=off none, QPU=any a software one too). Asked once.
inline const char* gpuScans() {
#if defined(COMPUTE_QPU)
  static const std::string on = [] {
    compute::qpu::Device* d = compute::qpu::shared();
    if (d) compute::qpu::learnOn(d);
    return d ? d->name() : std::string();
  }();
  return on.empty() ? nullptr : on.c_str();
#else
  return nullptr;
#endif
}

// The CPU's fused kernels -- and, for learning's largest scan, the GPU's where there is one.
class Cpu final : public Backend {
  geo::Memory mem_;
  bool learned_ = false;     // it holds what learning goes by (a memory taken holds its geometry alone)
  bool canonical_ = false;   // ... learned whole, from the first space
  int bits_ = 32;            // the bits a coordinate a memory taken was kept in
  Geometry given_;           // ... and each point's (bitsOf alone is kept of it)
  std::unordered_map<std::string, std::uint32_t> conceptAt_, verbAt_;   // a name, an operator as said: its number in the memory
  std::vector<std::uint32_t> toMem_, toInterp_;                         // the interpreter's concepts and the memory's
  // A run of turns, read: the memory's verbs it turns there, and those it turns back. A fact is read by its key, and by
  // its key less the modifiers of its answer (the turns at the end of the way read that undo a modifier): a question
  // does not know them, and a modifier only narrows -- "plant hormones be ?" reads the fact that says chemical signals.
  std::map<Key, std::vector<std::uint32_t>> there_, back_;

  // The interpreter's facts as the memory's, the names and operators it has not met given numbers; the reads' keys.
  std::vector<geo::Fact> translated(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts) {
    toMem_.assign(names.size(), kNone);
    for (std::uint32_t i = 0; i < names.size(); ++i) {
      const auto [at, fresh] = conceptAt_.try_emplace(names[i], std::uint32_t(mem_.names.size()));
      if (fresh) mem_.names.push_back(names[i]);
      toMem_[i] = at->second;
    }
    toInterp_.assign(mem_.names.size(), kNone);
    for (std::uint32_t i = 0; i < names.size(); ++i) toInterp_[toMem_[i]] = i;
    there_.clear(), back_.clear();
    const auto bare = [&](Key k) {   // less the modifiers undone at its end
      while (k.size() > 1 && (k.back() & 1u) && parts[k.back() >> 1][0] == '+') k.pop_back();
      return k;
    };
    const auto read = [](std::map<Key, std::vector<std::uint32_t>>& by, const Key& k, std::uint32_t v) { by[k].push_back(v); };
    std::vector<geo::Fact> out;
    std::map<Key, std::uint32_t> seen;
    for (const Fact& f : facts) {
      const Key k = keyOf(f);
      auto it = seen.find(k);
      if (it == seen.end()) {
        std::string said;   // the operator as said: its parts' names, each turned back marked
        for (std::uint32_t x : k) said += parts[x >> 1] + (x & 1 ? "^ " : " ");
        const std::uint32_t v = verbAt_.try_emplace(said, std::uint32_t(verbAt_.size())).first->second;
        it = seen.emplace(k, v).first;
        read(there_, k, v), read(there_, bare(k), v), read(back_, undone(k), v), read(back_, bare(undone(k)), v);
      }
      out.push_back({toMem_[f.s], it->second, toMem_[f.o]});
    }
    for (auto* by : {&there_, &back_})
      for (auto& [k, ids] : *by) std::sort(ids.begin(), ids.end()), ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    std::sort(out.begin(), out.end()), out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }
  void forget() { mem_ = geo::Memory{}, conceptAt_.clear(), verbAt_.clear(), learned_ = canonical_ = false, bits_ = 32; }
  // A memory's geometry in the interpreter's order; `bitsOf`: each point's bits, in the memory's.
  Geometry given(const geo::Memory& m, int bits, const std::vector<std::uint8_t>& bitsOf) const {
    Geometry g;
    const std::size_t D = std::size_t(m.dims());
    g.qubits = m.qubits, g.bits = bits;
    g.point.resize(toMem_.size() * D), g.radius.resize(toMem_.size()), g.wide.resize(toMem_.size());
    if (!bitsOf.empty()) g.bitsOf.resize(toMem_.size());
    for (std::size_t i = 0; i < toMem_.size(); ++i) {
      std::copy(m.at(toMem_[i]), m.at(toMem_[i]) + D, &g.point[i * D]);
      g.radius[i] = m.radius[toMem_[i]], g.wide[i] = m.wide[toMem_[i]];
      if (!bitsOf.empty()) g.bitsOf[i] = bitsOf[toMem_[i]];
    }
    return g;
  }

 public:
  Cpu() { gpuScans(); }
  std::string name() const override {
    const char* gpu = gpuScans();
    return std::string("cpu (geometric; ") + kern::widest() + (gpu ? std::string("; learning's scans on ") + gpu : std::string()) + ")";
  }
  std::shared_ptr<Backend> another() const override { return std::make_shared<Cpu>(); }
  int qubits() const override { return mem_.qubits; }

  void learn(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
             bool whole) override {
    std::vector<geo::Fact> now = translated(names, parts, facts);
    // learned whole where it never was, where a name or a fact it held is gone, or where it is asked to be
    bool again = !learned_ || mem_.names.size() != names.size() || !std::includes(now.begin(), now.end(), mem_.facts.begin(), mem_.facts.end());
    if (again) {
      forget();
      now = translated(names, parts, facts);
    } else {
      std::vector<geo::Fact> fresh;
      std::set_difference(now.begin(), now.end(), mem_.facts.begin(), mem_.facts.end(), std::back_inserter(fresh));
      if (!fresh.empty() || mem_.radius.size() != mem_.names.size()) geo::learnMore(mem_, std::move(fresh)), canonical_ = false;
      again = whole && !canonical_;
    }
    if (again) mem_.facts = std::move(now), geo::learnGrowing(mem_), learned_ = canonical_ = true, bits_ = 32;
  }
  void take(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
            const Geometry& g) override {
    forget();
    mem_.facts = translated(names, parts, facts);
    const std::size_t C = names.size();
    mem_.qubits = g.qubits, bits_ = g.bits, given_ = Geometry{}, given_.bitsOf = g.bitsOf;
    if (g.point.size() != C * std::size_t(mem_.dims()) || g.radius.size() != C || g.wide.size() != C)
      throw std::runtime_error("a memory's geometry is not of its concepts");
    mem_.point = g.point, mem_.radius = g.radius, mem_.wide = g.wide;   // (the memory's numbers are the interpreter's here)
    geo::index(mem_);
  }
  // Each point in the fewest bits it needs. All begin at 2; the memory so kept is read, every fact both ways, against
  // the floats'; where a read says what the floats do not, or misses its fact, the points it goes by -- the concept
  // read from, the fact's other end, what was said amiss -- are given the next more bits; until no read does.
  Geometry geometry() override {
    if (!learned_) return given(mem_, bits_, given_.bitsOf);   // taken, not learned since: as it was kept
    const std::size_t D = std::size_t(mem_.dims()), C = mem_.concepts();
    std::vector<std::uint8_t> code(C, 0), row(kern::packedBytes(D, 32));
    geo::Memory q = mem_;
    for (;;) {
      for (std::uint32_t c = 0; c < C; ++c) {
        std::copy(mem_.at(c), mem_.at(c) + D, q.at(c));
        kern::pack(q.at(c), D, capsule::kBits[code[c]], row.data()), kern::unpack(row.data(), D, capsule::kBits[code[c]], q.at(c));
      }
      std::fill(q.strangerKnown.begin(), q.strangerKnown.end(), std::uint8_t(0));
      geo::caps(q), geo::index(q);
      std::vector<std::uint8_t> more(C, 0);
      compute::lanes(mem_.facts.size(), [&](std::size_t i) {
        const geo::Fact& f = mem_.facts[i];
        for (const bool back : {false, true}) {
          const std::uint32_t from = back ? f.o : f.s, own = back ? f.s : f.o;
          const auto x = geo::read(mem_, mem_.at(from), f.v, back), y = geo::read(q, q.at(from), f.v, back);
          bool has = false, amiss = false;
          for (const auto& [d, c] : y) {
            has = has || c == own;
            if (std::none_of(x.begin(), x.end(), [&, c = c](const auto& p) { return p.second == c; })) amiss = true, more[c] = 1;
          }
          if (!has || amiss) more[from] = more[own] = 1;   // (a byte each: two lanes may both set one)
        }
      });
      bool any = false;
      for (std::uint32_t c = 0; c < C; ++c)
        if (more[c] && code[c] < 5) ++code[c], any = true;
      if (!any) break;
    }
    std::vector<std::uint8_t> bitsOf(C);
    int most = 2;
    for (std::uint32_t c = 0; c < C; ++c) bitsOf[c] = std::uint8_t(capsule::kBits[code[c]]), most = std::max(most, int(bitsOf[c]));
    return given(q, most, bitsOf);
  }
  std::vector<std::uint32_t> places() const override {
    const std::size_t D = std::size_t(mem_.dims());
    std::map<std::string, std::uint32_t> at;
    std::vector<std::uint32_t> out(toMem_.size());
    for (std::size_t i = 0; i < toMem_.size(); ++i)
      out[i] = at.try_emplace(std::string(reinterpret_cast<const char*>(mem_.at(toMem_[i])), D * sizeof(float)), std::uint32_t(at.size())).first->second;
    return out;
  }
  std::vector<float> radii() const override {
    std::vector<float> out(toMem_.size());
    for (std::size_t i = 0; i < toMem_.size(); ++i) out[i] = mem_.radius[toMem_[i]];
    return out;
  }
  // A program run: its concepts the memory's, its answers the interpreter's again (those as deep in the order of
  // their names).
  prog::Run run(const prog::Program& program) const override {
    prog::Program p = program;
    for (prog::Instr& in : p)
      if (in.op == prog::Op::Load || in.op == prog::Op::Test) in.at = toMem_.at(in.at);
    prog::Run r = prog::run(mem_, p, [&](const Key& k, bool back) -> const std::vector<std::uint32_t>* {
      const auto& by = back ? back_ : there_;
      const auto it = by.find(k);
      return it == by.end() ? nullptr : &it->second;
    });
    if (r.from != kNone) r.from = toInterp_[r.from];
    for (auto& [d, c] : r.ranked) c = toInterp_[c];
    std::sort(r.ranked.begin(), r.ranked.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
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
