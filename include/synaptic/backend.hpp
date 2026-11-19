// synaptic -- the backend: the memory and the machine, behind an interface the runtime is given (injected). A backend
// learns facts into a memory, takes a memory as a capsule kept it, gives its geometry back, and runs a program on it.
// There is one: svr-net/compute's adaptive operator network (compute/operators_cga.hpp) and the machine run on it
// (operators_program.hpp), on the CPU's fused kernels (kernels_cga.hpp) and, where the process has a GPU of its own,
// with the network's scans on it (qpu.hpp). Elliptic CGA only: a concept's point is a codeword of a
// maximum-orthonormality code, fixed by its name; an operator (its turns in a row) is a verb's rotations, each the
// nearest versor (a rotation, or with a reflection where facts swap two concepts) carrying a matching of its facts (no stage carries one subject to two objects or two subjects to
// one object); a concept's cap holds what lands on it, both ways. The facts determine the geometry directly.
//
// Learning is incremental: facts written wake only their verbs (compute's operators::add); a memory learned whole is
// the one build() makes from its names and facts, so what is kept does not depend on the order anything was written
// in. The rotations are not kept in a capsule: they follow from its facts, and a memory taken is learned from them
// again (no scan: seconds).
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "capsule/capsule.hpp"
#include "kernels_cga.hpp"
#include "operators_cga.hpp"
#include "operators_program.hpp"
#include "program_cga.hpp"
#if defined(COMPUTE_QPU)
#include "qpu.hpp"
#endif

namespace synaptic {

namespace prog = compute::program;
namespace kern = compute::kernels;

inline constexpr std::uint32_t kNone = prog::kNone;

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
  // more than it last learned are learned into it; anything else, or `whole`, learns it whole -- what does not depend
  // on the order anything was written in.
  virtual void learn(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
                     bool whole) = 0;
  // A memory taken as a capsule kept it: its names and facts (the geometry follows from them).
  virtual void take(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
                    const Geometry& g) = 0;
  // The memory's geometry, in the order of its names: each concept's point and cap.
  virtual Geometry geometry() = 0;
  // Each concept's place (concepts said only alike have one place: one meaning).
  virtual std::vector<std::uint32_t> places() const = 0;
  // The inner product of two concepts' points.
  virtual float inner(std::uint32_t a, std::uint32_t b) const = 0;
  virtual int qubits() const = 0;
  virtual prog::Run run(const prog::Program& p) const = 0;
  // The concepts the runs since the last call turned from or checked (by name), each once: where reasoning went.
  virtual std::vector<std::string> reached() = 0;
};


// The device the network's scans run on (compute's operators::device(), injectable): in a build with compute's GPU
// kernels (COMPUTE_QPU), the process's GPU where it has one of its own; else the CPU's. Chosen once.
inline void chooseDevice() {
#if defined(COMPUTE_QPU)
  static const bool once = (compute::operators::device() = compute::qpu::best(), true);
  (void)once;
#endif
}

class Operators final : public Backend {
  // The network is laid out (each verb's facts in stages) when a read first needs it, not as facts are written or a
  // capsule is taken: an ingest only writes, and keeping a capsule needs none of it. Learning and taking only say what
  // the network is to be. Each stage's rotation is learned when a read first turns through it, and held within the
  // memory budget (compute's operators::budget(), SYNAPTIC_MEMORY_LIMIT): past it, the least recently read are let go
  // and learned again when needed -- slower, never stopped.
  mutable compute::operators::Network net_;
  mutable std::vector<compute::operators::Fact> pending_;   // facts written since it was learned, to add (only their verbs)
  mutable bool whole_ = true;                               // learned again from all its facts instead
  mutable std::atomic<bool> ready_{false}, busy_{false};
  std::vector<std::string> names_;                                       // the network's concepts, in its order
  std::unordered_map<std::string, std::uint32_t> conceptAt_, partAt_, verbAt_;
  std::vector<std::string> parts_;
  std::vector<std::uint32_t> toMem_, toInterp_, toPart_;
  std::vector<compute::operators::Fact> facts_;                          // the network's facts, sorted, once each
  std::vector<compute::operators::Fact> given_;                          // the facts last given, in the order given
  std::vector<compute::operators::Fact> learned_;                        // ... and each read without the far end's modifiers
  // each concept of the network: whether a run since reached() reached it (set by runs side by side: no lock)
  mutable std::unique_ptr<std::atomic<std::uint8_t>[]> reached_;
  mutable std::size_t reachedN_ = 0;

  // A row of turns as a key: each turn's part (the memory's number) and whether it is undone.
  static std::string key(const std::vector<std::pair<std::uint32_t, bool>>& turns) {
    std::string k;
    for (const auto& [p, b] : turns) k.append(reinterpret_cast<const char*>(&p), 4), k.push_back(b ? '1' : '0');
    return k;
  }
  static std::vector<std::pair<std::uint32_t, bool>> undone(std::vector<std::pair<std::uint32_t, bool>> t) {
    std::reverse(t.begin(), t.end());
    for (auto& x : t) x.second = !x.second;
    return t;
  }
  std::uint32_t verbOf(const std::vector<std::pair<std::uint32_t, bool>>& turns) {
    return verbAt_.try_emplace(key(turns), std::uint32_t(verbAt_.size())).first->second;
  }
  // the interpreter's names, parts and facts as the network's
  void translate(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts) {
    toMem_.assign(names.size(), kNone);
    for (std::uint32_t i = 0; i < names.size(); ++i) {
      const auto [at, fresh] = conceptAt_.try_emplace(names[i], std::uint32_t(names_.size()));
      if (fresh) names_.push_back(names[i]);
      toMem_[i] = at->second;
    }
    toInterp_.assign(names_.size(), kNone);
    for (std::uint32_t i = 0; i < names.size(); ++i) toInterp_[toMem_[i]] = i;
    toPart_.assign(parts.size(), kNone);
    for (std::uint32_t j = 0; j < parts.size(); ++j) {
      const auto [at, fresh] = partAt_.try_emplace(parts[j], std::uint32_t(parts_.size()));
      if (fresh) parts_.push_back(parts[j]);
      toPart_[j] = at->second;
    }
    given_.clear(), learned_.clear();
    const auto narrows = [&](const std::pair<std::uint32_t, bool>& t) { return !parts_[t.first].empty() && parts_[t.first][0] == '+'; };
    for (const Fact& f : facts) {
      std::vector<std::pair<std::uint32_t, bool>> t;
      for (int k = 0; k < f.n; ++k) t.push_back({toPart_[f.turn[k].part], f.turn[k].back});
      const std::uint32_t s = toMem_[f.s], o = toMem_[f.o];
      given_.push_back({s, o, verbOf(t)}), learned_.push_back(given_.back());
      // a modifier only narrows: the fact is read too by an operator that does not know the far end's modifiers --
      // decoding, without the object's (the turns at the end); encoding, without the subject's (those at the start)
      std::size_t lead = 0, trail = 0;
      while (lead < t.size() && narrows(t[lead])) ++lead;
      while (trail < t.size() - lead && narrows(t[t.size() - 1 - trail])) ++trail;
      if (lead + trail == t.size()) continue;   // of modifiers alone
      if (trail) learned_.push_back({s, o, verbOf({t.begin(), t.end() - std::ptrdiff_t(trail)})});
      if (lead) learned_.push_back({s, o, verbOf({t.begin() + std::ptrdiff_t(lead), t.end()})});
    }
  }
  static bool less(const compute::operators::Fact& a, const compute::operators::Fact& b) {
    return std::tie(a.s, a.o, a.verb) < std::tie(b.s, b.o, b.verb);
  }
  static bool same(const compute::operators::Fact& a, const compute::operators::Fact& b) { return a.s == b.s && a.o == b.o && a.verb == b.verb; }
  // The network as learning and taking said it is to be, laid out now where it is not yet: the first read to need it
  // lays it out, while any other reading at once waits on a flag (no lock). Reads run only between writes.
  void ready() const {
    if (ready_.load(std::memory_order_acquire)) return;
    for (bool free = false; !busy_.compare_exchange_weak(free, true, std::memory_order_acquire); free = false) {
      if (ready_.load(std::memory_order_acquire)) return;
      compute::relax();
    }
    if (!ready_.load(std::memory_order_relaxed)) {
      std::vector<std::string> names = names_;
      if (whole_ || compute::operators::qubitsFor(names.size()) != net_.n)
        net_ = compute::operators::build(names, facts_, verbAt_.size(), compute::operators::qubitsFor(names.size()));
      else if (!pending_.empty() || net_.word.size() != names.size())
        compute::operators::add(net_, names, pending_, verbAt_.size());
      pending_.clear(), whole_ = false;
      if (reachedN_ != names_.size()) {   // (what was reached kept: concepts keep their numbers)
        auto more = std::make_unique<std::atomic<std::uint8_t>[]>(names_.size());
        for (std::size_t i = 0; i < names_.size(); ++i) more[i].store(i < reachedN_ ? reached_[i].load() : 0);
        reached_ = std::move(more), reachedN_ = names_.size();
      }
      ready_.store(true, std::memory_order_release);
    }
    busy_.store(false, std::memory_order_release);
  }
  void forget() {
    net_ = {}, pending_.clear(), whole_ = true, ready_ = false;
    names_.clear(), conceptAt_.clear(), partAt_.clear(), verbAt_.clear(), parts_.clear(), facts_.clear();
    reached_.reset(), reachedN_ = 0;
  }

 public:
  Operators() { chooseDevice(); }
  std::string name() const override {
    return "operators (adaptive operator network; " + std::to_string(qubits()) + " qubits; scans on " + compute::operators::device()->name() + ")";
  }
  std::shared_ptr<Backend> another() const override { return std::make_shared<Operators>(); }
  int qubits() const override { return compute::operators::qubitsFor(names_.size()); }

  // The facts given, as the network is to hold them: those more than it holds are added as a read next needs it (only
  // their verbs relearn); anything else -- a name or a fact it held gone -- learns it again from all of them. Learned
  // whole or not, it is the same network: build() from the names and facts, where no codeword was taken out of order.
  void learn(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
             bool) override {
    if (!conceptAt_.empty()) {   // a name it held no longer among them: learned again from nothing
      const std::unordered_set<std::string> now(names.begin(), names.end());
      for (const auto& [n, at] : conceptAt_)
        if (!now.count(n)) {
          forget();
          break;
        }
    }
    translate(names, parts, facts);
    std::vector<compute::operators::Fact> now = learned_;
    std::sort(now.begin(), now.end(), less), now.erase(std::unique(now.begin(), now.end(), same), now.end());
    if (!std::includes(now.begin(), now.end(), facts_.begin(), facts_.end(), less)) {
      whole_ = true, pending_.clear();
    } else if (!whole_) {
      std::vector<compute::operators::Fact> fresh;
      std::set_difference(now.begin(), now.end(), facts_.begin(), facts_.end(), std::back_inserter(fresh), less);
      pending_.insert(pending_.end(), fresh.begin(), fresh.end());
    }
    if (whole_ || !pending_.empty() || net_.word.size() != names_.size()) ready_ = false;
    facts_ = std::move(now);
  }
  void take(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
            const Geometry&) override {
    forget();
    translate(names, parts, facts);
    facts_ = learned_;
    std::sort(facts_.begin(), facts_.end(), less), facts_.erase(std::unique(facts_.begin(), facts_.end(), same), facts_.end());
  }
  // No geometry is kept: a concept's point follows from its name (its codeword), the rotations and caps from the
  // facts -- a capsule is its names and facts, and a memory taken is learned from them again.
  Geometry geometry() override { return Geometry{}; }
  // Each concept's place: concepts said only alike -- every fact of one, the same verb to the same other end the same
  // way, is a fact of the other, and nothing more -- are one meaning, at one place (the owner's: grouped by meaning);
  // a concept of no fact is a place of its own.
  std::vector<std::uint32_t> places() const override {
    std::vector<std::vector<std::array<std::uint32_t, 3>>> said(names_.size());   // (verb, other end, way)
    for (const auto& f : given_) said[f.s].push_back({f.verb, f.o, 0}), said[f.o].push_back({f.verb, f.s, 1});
    for (auto& v : said) std::sort(v.begin(), v.end()), v.erase(std::unique(v.begin(), v.end()), v.end());
    std::map<std::vector<std::array<std::uint32_t, 3>>, std::uint32_t> at;
    std::vector<std::uint32_t> out(toMem_.size());
    for (std::size_t i = 0; i < toMem_.size(); ++i) {
      const auto& v = said[toMem_[i]];
      out[i] = v.empty() ? std::uint32_t(toMem_.size() + i) : at.try_emplace(v, std::uint32_t(at.size())).first->second;
    }
    return out;
  }
  float inner(std::uint32_t a, std::uint32_t b) const override {
    ready();
    std::vector<float> x(net_.D), y(net_.D);
    net_.pointOf(toMem_[a], x.data()), net_.pointOf(toMem_[b], y.data());
    return kern::inner(x.data(), y.data(), int(net_.D));
  }
  std::vector<std::string> reached() override;
  prog::Run run(const prog::Program& program) const override {
    ready();
    prog::Program p = program;
    for (prog::Instr& in : p)
      if (in.op == prog::Op::Load || in.op == prog::Op::Test || in.op == prog::Op::Check || in.op == prog::Op::CheckAny) in.at = toMem_.at(in.at);
      else if (in.op == prog::Op::Turn) in.at = toPart_.at(in.at);
    const auto resolve = [&](const std::vector<prog::Instr>& row) -> std::pair<std::uint32_t, bool> {
      std::vector<std::pair<std::uint32_t, bool>> t;
      for (const prog::Instr& in : row) t.push_back({in.at, in.back});
      if (const auto it = verbAt_.find(key(t)); it != verbAt_.end()) return {it->second, false};
      if (const auto it = verbAt_.find(key(undone(t))); it != verbAt_.end()) return {it->second, true};
      return {compute::operators::kNoVerb, false};
    };
    const auto ways = [&](std::uint32_t c) {
      std::vector<std::pair<std::uint32_t, bool>> out;
      for (const auto& f : facts_) {
        if (f.s == c) out.push_back({f.verb, false});
        if (f.o == c) out.push_back({f.verb, true});
      }
      std::sort(out.begin(), out.end()), out.erase(std::unique(out.begin(), out.end()), out.end());
      return out;
    };
    prog::Run r = compute::operators::run(net_, p, resolve, ways);
    for (const std::uint32_t c : r.reached)
      if (c < reachedN_) reached_[c].store(1, std::memory_order_relaxed);
    if (r.from != kNone) r.from = toInterp_[r.from];
    for (auto& [d, c] : r.ranked) c = toInterp_[c];
    std::sort(r.ranked.begin(), r.ranked.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    return r;
  }
};

inline std::vector<std::string> Operators::reached() {
  std::vector<std::string> out;
  for (std::size_t i = 0; i < reachedN_; ++i)
    if (reached_[i].exchange(0, std::memory_order_relaxed)) out.push_back(names_[i]);
  return out;
}

inline std::shared_ptr<Backend> backend() { return std::make_shared<Operators>(); }

}  // namespace synaptic
