// qecga/store.hpp -- the reasoning over the grammar's capsules, and its trace. The capsules, the facts between them and
// their state saved and read are svr-net/store's (synstore/qecga/capsules.hpp, Capsules); Store is built on them.
//
// A fact "s p o" is the rotor carrying s's point onto o's (Capsules), and its link P(s) ^ P(o) ^ einf:
//
//   deduction    a point P with amplitude a under p (kAny: every relation, denials aside): the capsule P is at and each
//                class it belongs to, wherever that capsule's cap covers P (the cap test decides), and each fact s p o: P carried by the rotor (R P ~R); it holds where the carried point lies in s's cap
//                carried (R S ~R, the cap's OPNS sandwiched: the conformal test), and o is reached with amplitude
//                a w e^(I polarity) / sqrt(k), k the facts s p has (the fan-out keeps the norm)
//   abduction    the same back: the facts s p o into the capsule P is at, P carried by the reverse (~R P R)
//   induction    induce_parent_cap: over the capsules phase-aligned with the first (cos dphi >= cos tolerance), the cap
//                about their weighted mean direction as wide as the farthest member's cap reaches, its amplitude their
//                sum; each member's link set to the line through it and the parent, the parent one of its classes
//   constraints  candidates kept only inside every inclusion sphere and outside every exclusion sphere
//   fusion       past a budget, the most similar pair (similarity x alignment^2) fused into the cap enclosing both,
//                amplitudes added; an antiphase pair whose sum is nothing cancels, both let go
//
// The state saved and read back (Capsules::save, load): the same store bit for bit, and the same answers.
#pragma once

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "arith.hpp"   // compute: the trace's digest
#include "synstore/qecga/capsules.hpp"   // svr-net/store: the capsules and the facts between them

namespace qecga {

struct ReasoningTrace {
  std::vector<std::string> lines;
  bool on = true;
  void add(std::string l) {
    if (on) lines.push_back(std::move(l));
  }
  std::uint64_t digest() const {   // FNV-1a over the lines: the run's fingerprint
    compute::Fnv h;   // compute's
    for (const auto& l : lines) h.add(l), h.add('\n');
    return h.h;
  }
};
inline std::string num(double x) {
  char b[32];
  std::snprintf(b, sizeof b, "%.6f", x);
  return b;
}
inline std::string ampSaid(const MV& a) { return num(magnitude(a)) + "@" + num(phaseOf(a)); }

inline constexpr std::uint16_t kAny = 0;   // a predicate that is every relation (denials aside)

struct Branch {   // a point a step reached: its capsule, the carried point, its amplitude, how
  std::uint64_t capsule = 0;
  MV P, a;
  std::string how;
};

// The reasoning over the capsules: each step an operator of a fact, decided by the cap test.
class Store : public Capsules {
 public:
  ReasoningTrace trace;

  MV rotorOf(const Fact& f) const { return space.rotorBetween(get(f.s).point(), get(f.o).point()); }
  MV linkOf(const Fact& f) const { return outer(outer(get(f.s).point(), get(f.o).point()), einf()); }
  static bool under(const Fact& f, std::uint16_t p) { return p == kAny ? f.polarity == 0 : f.p == p; }
  std::size_t fanOut(std::uint64_t s, std::uint16_t p) const {
    std::size_t k = 0;
    for (std::size_t i : factsOf(s)) k += under(facts_[i], p);
    return k;
  }
  // The capsules whose facts may reach point P of a branch at c: while P lies in c's cap, c and its classes (each still
  // tested by its cap); once an instruction has moved P off it, the capsules whose caps cover P where it is now.
  std::vector<std::uint64_t> reaching(std::uint64_t c, const MV& P) const {
    std::vector<std::uint64_t> out;
    if (caps_.count(c) && covers(get(c), P)) {
      out.push_back(c);
      if (const auto it = classes.find(c); it != classes.end())
        for (std::uint64_t k : it->second)
          if (caps_.count(k)) out.push_back(k);
      return out;
    }
    for (const auto& [id, cap] : caps_)
      if (covers(cap, P)) out.push_back(id);
    return out;
  }

  // One step forward (read only: it writes to `t`).
  std::vector<Branch> deduce(const Branch& b, std::uint16_t p, ReasoningTrace& t) const {
    std::vector<Branch> out;
    const V5 P = v5(b.P);
    for (const std::uint64_t sid : reaching(b.capsule, b.P)) {
      const Capsule& s = get(sid);
      if (!covers(s, P)) continue;
      const std::size_t k = fanOut(sid, p);
      if (!k) continue;
      for (std::size_t i : factsOf(sid)) {
        const Fact& f = facts_[i];
        if (!under(f, p) || !caps_.count(f.o)) continue;
        const Turn T = turnOf(i);   // R P ~R and R S ~R, each 25 multiply-adds (the fused kernel)
        const V5 P2 = unitWeight(T.fwd(P)), S2 = unitWeight(T.fwd(s.s5));
        const double test = mdot(P2, S2);
        const bool holds = test >= -kEps;
        const MV a2 = b.a * factAmplitude(f.weight, k, f.polarity);
        if (t.on)
          t.add("deduce " + hex(b.capsule) + (sid == b.capsule ? "" : " in " + hex(sid)) + " -p" + std::to_string(p) + "-> " + hex(f.o) +
                ": R P ~R, theta " + num(T.theta) + "; P'.S' " + num(test) + (holds ? " holds" : " fails") + "; amplitude " + ampSaid(a2));
        if (holds)
          out.push_back({f.o, mv(P2), a2, hex(b.capsule) + (sid == b.capsule ? "" : " in " + hex(sid)) + " -p" + std::to_string(f.p) + (f.polarity != 0 ? "!" : "") + "-> " + hex(f.o)});
      }
    }
    return out;
  }
  // Where a capsule's own point lands under predicate p (back: by the facts into it, undone): deduce and abduce fused,
  // keeping only the capsules landed in -- each fact's map applied to the point and to its subject's cap, the cap test
  // on what it carries, and the carried point in the capsule's cap; no branch, amplitude or trace made.
  std::vector<std::uint64_t> landed(std::uint64_t from, std::uint16_t p, bool back) const {
    std::vector<std::uint64_t> out;
    if (!has(from)) return out;
    const Capsule& c = get(from);
    const V5 P = v5(c.point());
    const auto in = [&](std::uint64_t id, const V5& at) {
      if (covers(get(id), at) && std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
    };
    if (!back) {
      for (const std::uint64_t sid : reaching(from, c.point())) {
        const Capsule& s = get(sid);
        if (!covers(s, P)) continue;
        for (const std::size_t i : factsOf(sid)) {
          const Fact& f = facts_[i];
          if (!under(f, p) || !caps_.count(f.o)) continue;
          const Turn T = turnOf(i);
          const V5 P2 = unitWeight(T.fwd(P));
          if (mdot(P2, unitWeight(T.fwd(s.s5))) >= -kEps) in(f.o, P2);
        }
      }
    } else {
      for (const std::size_t i : factsInto(from)) {
        const Fact& f = facts_[i];
        if (!under(f, p) || !caps_.count(f.s)) continue;
        const Turn T = turnOf(i);
        const V5 P2 = unitWeight(T.back(P));
        if (mdot(P2, unitWeight(T.back(c.s5))) >= -kEps) in(f.s, P2);
      }
    }
    return out;
  }
  // One step back: the reverse versor.
  std::vector<Branch> abduce(const Branch& b, std::uint16_t p, ReasoningTrace& t) const {
    std::vector<Branch> out;
    const V5 P = v5(b.P);
    for (std::size_t i : factsInto(b.capsule)) {
      const Fact& f = facts_[i];
      if (!under(f, p) || !caps_.count(f.s)) continue;
      const Capsule& o = get(f.o);
      const Turn T = turnOf(i);   // ~R P R and ~R S R by the inverse matrix
      const V5 P2 = unitWeight(T.back(P)), S2 = unitWeight(T.back(o.s5));
      const double test = mdot(P2, S2);
      const bool holds = test >= -kEps;
      const MV a2 = b.a * factAmplitude(f.weight, fanOut(f.s, p), f.polarity);
      if (t.on)
        t.add("abduce " + hex(b.capsule) + " <-p" + std::to_string(p) + "- " + hex(f.s) + ": ~R P R; P''.S'' " + num(test) + (holds ? " holds" : " fails") +
              "; amplitude " + ampSaid(a2));
      if (holds) out.push_back({f.s, mv(P2), a2, hex(f.s) + " -p" + std::to_string(f.p) + (f.polarity != 0 ? "!" : "") + "-> " + hex(b.capsule)});
    }
    return out;
  }

  // The parent cap over the members phase-aligned with the first; 0 where fewer than two align.
  std::uint64_t induce_parent_cap(std::vector<std::uint64_t> members, double tolerance = kPi / 4, std::uint32_t agent = 0) {
    std::sort(members.begin(), members.end());
    members.erase(std::unique(members.begin(), members.end()), members.end());
    std::vector<const Capsule*> in;
    for (std::uint64_t m : members) {
      const Capsule& c = get(m);
      if (in.empty() || alignment(c, *in.front()) >= alignedWithin(tolerance)) in.push_back(&c);
      else trace.add("induce: " + hex(m) + " left out (phase " + num(c.phase()) + ")");
    }
    if (in.size() < 2) return 0;
    V3 mean{};
    MV a;
    std::uint64_t fold = 0xC1A55ULL;
    for (const Capsule* c : in) mean = addWeighted(mean, c->point(), c->weight()), a = a + c->amp(), fold = mix(fold ^ c->id);
    const std::uint64_t id = field::pack(field::domain(in.front()->id), field::kClass, std::uint32_t(fold));
    Capsule parent = Capsule::make(space, id, "", 0.005, 0, 1, agent ? agent : in.front()->agent);
    double rho = 0;
    const MV centre = space.point(mean);
    for (const Capsule* c : in) rho = std::max(rho, reach(space, centre, c->point(), c->rho));
    parent.place(space, mean, inducedRadius(rho));
    parent.setAmp(a);
    std::string label;
    for (const Capsule* c : in) label += (label.empty() ? "{" : ",") + c->label;
    parent.label = label + "}";
    put(parent);
    for (const Capsule* c : in) {
      get(c->id).setLink(outer(outer(c->point(), parent.point()), einf()));
      auto& k = classes[c->id];
      if (std::find(k.begin(), k.end(), id) == k.end()) k.push_back(id);
    }
    trace.add("induce " + hex(id) + " over " + std::to_string(in.size()) + ": radius " + num(parent.rho) + ", amplitude " + ampSaid(a));
    return id;
  }

  bool admitted(std::uint64_t id, const std::vector<MV>& include, const std::vector<MV>& exclude) const {
    const MV P = get(id).point();
    for (const MV& S : include)
      if (!Space::covers(P, S)) return false;
    for (const MV& S : exclude)
      if (Space::covers(P, S)) return false;
    return true;
  }

  void fuse() {
    while (caps_.size() > budget && caps_.size() >= 2) {
      double best = -1;
      std::uint64_t a = 0, b = 0;
      for (auto i = caps_.begin(); i != caps_.end(); ++i)
        for (auto j = std::next(i); j != caps_.end(); ++j) {
          const double score = fuseScore(similarity(space, i->second, j->second), alignment(i->second, j->second));
          if (score > best + 1e-15) best = score, a = i->first, b = j->first;
        }
      const Capsule A = get(a), Bc = get(b);
      Interference met = Interference::of(A.amp());
      met.add(Bc.amp());
      const MV sum = met.sum;
      caps_.erase(b);
      if (met.cancelled()) {
        caps_.erase(a);
        facts_.erase(std::remove_if(facts_.begin(), facts_.end(), [&](const Fact& f) { return f.s == a || f.o == a || f.s == b || f.o == b; }), facts_.end());
        reindex();
        trace.add("fuse " + hex(a) + " + " + hex(b) + ": antiphase, cancelled");
        continue;
      }
      Capsule F = A;
      const V3 mean = weightedPair(A.point(), A.weight(), Bc.point(), Bc.weight());
      const MV c = space.point(mean);
      F.place(space, mean, fusedRadius(reach(space, c, A.point(), A.rho), reach(space, c, Bc.point(), Bc.rho)));
      F.setAmp(sum);
      F.label = A.label + "+" + Bc.label;
      caps_[a] = F;
      for (Fact& f : facts_) {
        if (f.s == b) f.s = a;
        if (f.o == b) f.o = a;
      }
      facts_.erase(std::remove_if(facts_.begin(), facts_.end(), [](const Fact& f) { return f.s == f.o; }), facts_.end());
      reindex();
      trace.add("fuse " + hex(a) + " + " + hex(b) + " (score " + num(best) + "): radius " + num(F.rho) + ", amplitude " + ampSaid(sum));
    }
  }

};

}  // namespace qecga
