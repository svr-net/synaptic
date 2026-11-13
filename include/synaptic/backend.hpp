// synaptic -- the backend: the memory's geometry and the machine, behind an interface the runtime is given (injected).
// A backend learns facts into a memory, takes a memory's geometry as a capsule kept it, gives it back, and runs a
// program on it. There is one: svr-net/compute's geometric learning (compute/geometric_cga.hpp, LEARNING.md) and its
// machine (program_cga.hpp), on the CPU's fused kernels (kernels_cga.hpp) -- elliptic CGA only: a concept is a point
// and a cap, an operator a versor (its parts composed), a fact one reflection found where its operator turns the point
// read, and the facts determine the geometry directly.
//
// Learning is incremental: facts written into a memory already learned move only the concepts they touch
// (compute's learnMore); a capsule is made from the memory learned whole, so what is kept does not depend on the
// order anything was written in.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
  // The inner product of two concepts' points, as learned.
  virtual float inner(std::uint32_t a, std::uint32_t b) const = 0;
  virtual int qubits() const = 0;
  virtual prog::Run run(const prog::Program& p) const = 0;
  // For each fact last learned or taken, in the order they were given: 1 where the memory answers it, every way it is
  // read, without it being kept (compute's letGo: another fact's anchor reaches it -- a concept said alike whose cap
  // holds the point read). What a capsule may leave out and still answer every fact said; the more the concepts group
  // by meaning, the more it is. `centred`: answered at the centre only (what an exact recall still finds), not merely
  // inside a cap. Nothing is kept of a call.
  virtual std::vector<std::uint8_t> letGo(bool centred = true) const = 0;
  // For each fact last learned or taken, in the order given: 1 where its meaning is said already -- the same turns said
  // of a wider concept whose cap holds this fact's subject (to the same object), or to a wider concept whose cap holds
  // its object (from the same subject). A fact of a narrower concept, inside a wider one that the same is said of,
  // says nothing more (the owner's: each meaning once). Points and caps only: no fact is read back.
  virtual std::vector<std::uint8_t> implied() const = 0;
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
  std::unordered_map<std::string, std::uint32_t> conceptAt_, partAt_;   // a name: its number in the memory
  std::vector<std::uint32_t> toMem_, toInterp_, toPart_;                // the interpreter's concepts and parts, and the memory's
  std::vector<geo::Fact> given_facts_;                                  // the facts last given, as the memory's, in the order given

  // The interpreter's facts as the memory's, the names and parts it has not met given numbers. An operator is its
  // turns: a verb, its denial, its role, the modifiers of its ends -- each part a versor of the memory's (compute's
  // versorOf), composed in turn. A part that is a modifier ("+green") only narrows: a fact said with one undone at its
  // end is read without it too (a question does not know it -- "plant hormones be ?" reads the fact that says
  // chemical signals).
  std::vector<geo::Fact> translated(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts) {
    toMem_.assign(names.size(), kNone);
    for (std::uint32_t i = 0; i < names.size(); ++i) {
      const auto [at, fresh] = conceptAt_.try_emplace(names[i], std::uint32_t(mem_.names.size()));
      if (fresh) mem_.names.push_back(names[i]);
      toMem_[i] = at->second;
    }
    toInterp_.assign(mem_.names.size(), kNone);
    for (std::uint32_t i = 0; i < names.size(); ++i) toInterp_[toMem_[i]] = i;
    toPart_.assign(parts.size(), kNone);
    for (std::uint32_t j = 0; j < parts.size(); ++j) {
      const auto [at, fresh] = partAt_.try_emplace(parts[j], std::uint32_t(mem_.parts.size()));
      if (fresh) mem_.parts.push_back(parts[j]), mem_.narrows.push_back(!parts[j].empty() && parts[j][0] == '+');
      toPart_[j] = at->second;
    }
    std::vector<geo::Fact> out;
    for (const Fact& f : facts) {
      geo::Fact g;
      g.s = toMem_[f.s], g.o = toMem_[f.o], g.n = f.n;
      for (int t = 0; t < f.n; ++t) g.turn[t] = {toPart_[f.turn[t].part], f.turn[t].back};
      out.push_back(g);
    }
    given_facts_ = out;
    std::sort(out.begin(), out.end()), out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }
  void forget() { mem_ = geo::Memory{}, conceptAt_.clear(), partAt_.clear(), learned_ = canonical_ = false, bits_ = 32; }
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
  // Each point in the fewest bits it needs to keep its meaning: the caps it lies in. All begin at 2; the memory so kept
  // is compared with the floats', point by point: where a point lies in caps it did not, or out of caps it lay in, it
  // and those caps' concepts are given the next more bits; until none does. No fact is read back: what a point means
  // is where it lies among the caps, not what it says back.
  Geometry geometry() override {
    if (!learned_) return given(mem_, bits_, given_.bitsOf);   // taken, not learned since: as it was kept
    const std::size_t D = std::size_t(mem_.dims()), C = mem_.concepts();
    const auto holders = [&](const geo::Memory& m, std::uint32_t c) {   // the caps c's point lies in, but its own
      std::vector<std::uint32_t> out;
      geo::holding(m, m.at(c), [&](std::uint32_t t, double a) {
        if (t != c && geo::depth(a, m.radius[t], m.wide[t], int(D)) > 0) out.push_back(t);
      });
      std::sort(out.begin(), out.end()), out.erase(std::unique(out.begin(), out.end()), out.end());
      return out;
    };
    std::vector<std::vector<std::uint32_t>> lies(C);
    compute::lanes(C, [&](std::size_t c) { lies[c] = holders(mem_, std::uint32_t(c)); });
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
      compute::lanes(C, [&](std::size_t c) {
        const std::vector<std::uint32_t> now = holders(q, std::uint32_t(c));
        if (now == lies[c]) return;
        more[c] = 1;   // (a byte each: two lanes may both set one)
        std::vector<std::uint32_t> moved;
        std::set_symmetric_difference(now.begin(), now.end(), lies[c].begin(), lies[c].end(), std::back_inserter(moved));
        for (const std::uint32_t t : moved) more[t] = 1;
      });
    bool any = false;
      for (std::uint32_t c = 0; c < C; ++c)
        if (more[c] && code[c] != capsule::widerCode(code[c])) code[c] = capsule::widerCode(code[c]), any = true;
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
  float inner(std::uint32_t a, std::uint32_t b) const override {
    return kern::inner(mem_.at(toMem_[a]), mem_.at(toMem_[b]), mem_.dims());   // compute's fused kernel
  }
  std::vector<float> radii() const override {
    std::vector<float> out(toMem_.size());
    for (std::size_t i = 0; i < toMem_.size(); ++i) out[i] = mem_.radius[toMem_[i]];
    return out;
  }
  std::vector<std::uint8_t> letGo(bool centred = true) const override {
    const std::vector<std::uint8_t> gone = geo::letGo(mem_, centred);
    std::vector<std::uint8_t> out(given_facts_.size(), 0);
    for (std::size_t k = 0; k < given_facts_.size(); ++k) {
      const auto at = std::lower_bound(mem_.facts.begin(), mem_.facts.end(), given_facts_[k]);
      if (at != mem_.facts.end() && *at == given_facts_[k]) out[k] = gone[std::size_t(at - mem_.facts.begin())];
    }
    return out;
  }
  std::vector<std::uint8_t> implied() const override {
    const int D = mem_.dims();
    const auto inside = [&](std::uint32_t a, std::uint32_t t) {   // a's point in t's cap, t's cap the wider
      if (a == t || !mem_.wide[t] || !(mem_.radius[t] < mem_.radius[a])) return false;
      return geo::depth(double(kern::inner(mem_.at(a), mem_.at(t), D)), mem_.radius[t], true, D) > 0;
    };
    const std::size_t F = mem_.facts.size();
    std::vector<std::uint8_t> gone(F, 0);
    std::map<std::pair<std::string, std::uint32_t>, std::vector<std::uint32_t>> toSame, fromSame;
    for (std::uint32_t i = 0; i < F; ++i) {
      const geo::Fact& f = mem_.facts[i];
      const std::string turns(reinterpret_cast<const char*>(f.turn), f.n * sizeof(geo::Turn));
      toSame[{turns, f.o}].push_back(i), fromSame[{turns, f.s}].push_back(i);
    }
    for (const auto& [k, fs] : toSame)
      for (const std::uint32_t i : fs)
        for (const std::uint32_t j : fs)
          if (inside(mem_.facts[i].s, mem_.facts[j].s)) gone[i] = 1;
    for (const auto& [k, fs] : fromSame)
      for (const std::uint32_t i : fs)
        for (const std::uint32_t j : fs)
          if (inside(mem_.facts[i].o, mem_.facts[j].o)) gone[i] = 1;
    std::vector<std::uint8_t> out(given_facts_.size(), 0);
    for (std::size_t k = 0; k < given_facts_.size(); ++k) {
      const auto at = std::lower_bound(mem_.facts.begin(), mem_.facts.end(), given_facts_[k]);
      if (at != mem_.facts.end() && *at == given_facts_[k]) out[k] = gone[std::size_t(at - mem_.facts.begin())];
    }
    return out;
  }
  // A program run: its concepts the memory's, its answers the interpreter's again (those as deep in the order of
  // their names).
  prog::Run run(const prog::Program& program) const override {
    prog::Program p = program;
    for (prog::Instr& in : p) {
      if (in.op == prog::Op::Load || in.op == prog::Op::Test || in.op == prog::Op::Check || in.op == prog::Op::CheckAny) in.at = toMem_.at(in.at);
      else if (in.op == prog::Op::Turn) in.at = toPart_.at(in.at);
    }
    prog::Run r = prog::run(mem_, p);
    if (r.from != kNone) r.from = toInterp_[r.from];
    for (auto& [d, c] : r.ranked) c = toInterp_[c];
    std::sort(r.ranked.begin(), r.ranked.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    return r;
  }
};

// The backends there are, by name; the first is the default.
// PROTOTYPE: concepts as product states (product_backend.hpp), where SYNAPTIC_PRODUCT=1.
inline std::shared_ptr<Backend> productBackend();
inline std::vector<std::string> backends() { return {"cpu", "geometric", "product"}; }
inline std::shared_ptr<Backend> backend(const std::string& name = "cpu") {
  if (name == "product" || (name == "cpu" && std::getenv("SYNAPTIC_PRODUCT") && std::string(std::getenv("SYNAPTIC_PRODUCT")) == "1"))
    return productBackend();
  if (name == "cpu" || name == "geometric") return std::make_shared<Cpu>();   // geometric: never the prototype
  std::string there;
  for (const auto& b : backends()) there += (there.empty() ? "" : ", ") + b;
  throw std::invalid_argument("no backend \"" + name + "\" (there is: " + there + ")");
}

}  // namespace synaptic
