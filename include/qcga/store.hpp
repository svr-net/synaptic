// qcga/store.hpp -- capsules and the facts between them, and the reasoning over them, each step traced.
//
// A fact "s p o" (predicate p, polarity 0 or pi, a weight) is the rotor exp(-theta/2 B) carrying s's point onto o's
// along the great circle between them -- a conformal isometry, so s's cap is carried onto a cap of the same radius about
// o. Reasoning is those rotors and the caps:
//
//   deduction    a point X with amplitude a, under predicate p: every capsule s whose cap covers X (X itself, or a
//                class induced over it -- what a class has, its members have) and each fact s p o: X carried by the
//                fact's rotor; it holds where the carried point lies in s's cap carried (the conformal test X'.S' >=
//                0), and o is reached with amplitude a w e^(i polarity) / sqrt(k), k the facts s p has (the fan-out
//                keeps the norm). Amplitudes reaching one capsule add: in phase they reinforce, opposed they cancel.
//   abduction    the same, back: a point X and the facts s p o whose object's cap covers X, X carried by the rotor
//                undone (exp(+theta/2 B)); s is a cause where the back-projected point lies in o's cap carried back
//   induction    a parent cap over phase-coherent capsules: about their weighted mean direction, as wide as the
//                farthest member's cap reaches; its weight their weights summed
//   constraints  candidates kept only inside every inclusion sphere and outside every exclusion sphere
//   fusion       past a capacity, the most similar pair (conformal similarity times phase coherence) fused into the
//                cap enclosing both, weights added -- an opposed pair cancels and both are let go
#pragma once

#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "capsule.hpp"

namespace qcga {

// The audit trail: every step said, in order; its digest is the run's fingerprint (FNV-1a over the lines).
struct Trace {
  std::vector<std::string> lines;
  bool on = true;
  void add(std::string line) {
    if (on) lines.push_back(std::move(line));
  }
  std::uint64_t digest() const {
    std::uint64_t h = 1469598103934665603ULL;
    for (const auto& l : lines) {
      for (unsigned char c : l) h = (h ^ c) * 1099511628211ULL;
      h = (h ^ '\n') * 1099511628211ULL;
    }
    return h;
  }
};
inline std::string hex(std::uint64_t id) {
  char b[24];
  std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(id));
  return b;
}
inline std::string num(double x) {
  char b[32];
  std::snprintf(b, sizeof b, "%.6f", x);
  return b;
}
inline std::string amp(Complex a) { return num(std::abs(a)) + "@" + num(std::arg(a)); }

struct Fact {
  std::uint64_t s = 0;
  std::uint16_t p = 0;
  std::uint64_t o = 0;
  double polarity = 0;   // 0 affirmed, pi denied
  double weight = 1;
};

// One point reached by a step: the capsule, where the carried point lies, its amplitude, how it got there.
struct Reached {
  std::uint64_t id = 0;
  Vec X{};
  Complex a{0, 0};
  std::string how;
};

class Store {
 public:
  std::size_t capacity = 1u << 20;   // capsules held before fusion
  Trace trace;

  Capsule& put(const Capsule& c) { return capsules_[c.id] = c; }
  bool has(std::uint64_t id) const { return capsules_.count(id) != 0; }
  const Capsule& get(std::uint64_t id) const { return capsules_.at(id); }
  Capsule& get(std::uint64_t id) { return capsules_.at(id); }
  const std::map<std::uint64_t, Capsule>& capsules() const { return capsules_; }
  const std::vector<Fact>& facts() const { return facts_; }
  void fact(const Fact& f) { facts_.push_back(f); }

  // The fact's rotor: s's point onto o's.
  Versor rotorOf(const Fact& f) const { return rotorBetween(get(f.s).X, get(f.o).X); }
  std::size_t fanOut(std::uint64_t s, std::uint16_t p) const {
    std::size_t k = 0;
    for (const Fact& f : facts_) k += f.s == s && f.p == p;
    return k;
  }

  // One deductive step from (capsule c, point X, amplitude a) under p: what it reaches.
  // Read only (it writes to `t`): actors run it side by side.
  std::vector<Reached> deduce(std::uint64_t c, const Vec& X, Complex a, std::uint16_t p, Trace& t) const {
    std::vector<Reached> out;
    for (const auto& [sid, s] : capsules_) {
      if (sid != c && !covers(s, X)) continue;
      const std::size_t k = fanOut(sid, p);
      if (!k) continue;
      for (const Fact& f : facts_) {
        if (f.s != sid || f.p != p) continue;
        const Versor R = rotorOf(f);
        const Vec X2 = R.carry(X), S2 = R.carryCap(s.S());
        const bool holds = dot(X2, S2) >= -kEps;
        const Complex a2 = a * std::polar(f.weight / std::sqrt(double(k)), f.polarity);
        t.add("deduce " + hex(c) + (sid == c ? "" : " in the cap of " + hex(sid)) + " -p" + std::to_string(p) + "-> " + hex(f.o) +
                  ": " + R.what + "; X'.S' " + num(dot(X2, S2)) + (holds ? " holds" : " fails") + "; amplitude " + amp(a2));
        if (holds) out.push_back({f.o, X2, a2, hex(c) + (sid == c ? "" : " in " + hex(sid)) + " -p" + std::to_string(p) + (f.polarity != 0 ? "!" : "") + "-> " + hex(f.o)});
      }
    }
    return out;
  }
  // One abductive step back from (capsule c, point X, amplitude a) under p: its causes.
  std::vector<Reached> abduce(std::uint64_t c, const Vec& X, Complex a, std::uint16_t p, Trace& t) const {
    std::vector<Reached> out;
    for (const Fact& f : facts_) {
      if (f.p != p) continue;
      const Capsule& o = get(f.o);
      if (f.o != c && !covers(o, X)) continue;
      const Versor R = rotorOf(f);
      const Vec X2 = R.carry(X, true), S2 = R.carryCap(o.S(), true);
      const bool holds = dot(X2, S2) >= -kEps;
      const Complex a2 = a * std::polar(f.weight / std::sqrt(double(fanOut(f.s, p))), f.polarity);
      t.add("abduce " + hex(c) + " <-p" + std::to_string(p) + "- " + hex(f.s) + ": " + R.what + " undone; X''.S'' " +
                num(dot(X2, S2)) + (holds ? " holds" : " fails") + "; amplitude " + amp(a2));
      if (holds) out.push_back({f.s, X2, a2, hex(f.s) + " -p" + std::to_string(p) + (f.polarity != 0 ? "!" : "") + "-> " + hex(c)});
    }
    return out;
  }

  // A parent cap over the members phase-coherent with the first (phases within `tolerance` of it); its id is the
  // first's domain, the class predicate, and an entity folded from the members. None (0) where fewer than two cohere.
  std::uint64_t induce(std::vector<std::uint64_t> members, double tolerance = kPi / 4, double margin = 1e-6) {
    std::sort(members.begin(), members.end());
    std::vector<const Capsule*> in;
    for (std::uint64_t m : members) {
      const Capsule& c = get(m);
      if (in.empty() || std::cos(c.phase - in.front()->phase) >= std::cos(tolerance)) in.push_back(&c);
      else trace.add("induce: " + hex(m) + " left out (phase " + num(c.phase) + " against " + num(in.front()->phase) + ")");
    }
    if (in.size() < 2) return 0;
    Vec centre{};
    Complex w{0, 0};
    std::uint64_t fold = 0xC1A55ULL;
    for (const Capsule* c : in) centre = plus(centre, scaled(unitDir(c->X), std::abs(c->w))), w += c->w, fold = mix(fold ^ c->id);
    Capsule parent = Capsule::at(field::pack(field::domain(in.front()->id), field::kClass, std::uint32_t(fold)));
    parent.X = point(centre);
    double rho = 0;
    for (const Capsule* c : in) rho = std::max(rho, angle(parent.X, c->X) + c->rho);
    parent.rho = std::min(rho + margin, kPi - 1e-6);
    parent.setWeight(w);
    parent.owner = in.front()->owner;
    put(parent);
    trace.add("induce " + hex(parent.id) + " over " + std::to_string(in.size()) + " capsules: radius " + num(parent.rho) + ", weight " + amp(w));
    return parent.id;
  }

  // Candidates kept only inside every inclusion sphere and outside every exclusion sphere.
  std::vector<Reached> constrain(const std::vector<Reached>& candidates, const std::vector<Vec>& include, const std::vector<Vec>& exclude) {
    std::vector<Reached> out;
    for (const Reached& r : candidates) {
      const Vec P = get(r.id).X;
      bool ok = true;
      for (const Vec& S : include) ok = ok && dot(P, S) >= -kEps;
      for (const Vec& S : exclude) ok = ok && dot(P, S) < -kEps;
      trace.add("constrain " + hex(r.id) + (ok ? ": kept" : ": filtered"));
      if (ok) out.push_back(r);
    }
    return out;
  }

  // Fuse until within capacity: the most similar pair (similarity x phase coherence cos^2(dphi/2); ties: the smallest
  // ids) into the cap enclosing both, weights added; an opposed pair whose sum is nothing cancels, both let go. Facts
  // follow the fused capsule.
  void fuse() {
    while (capsules_.size() > capacity && capsules_.size() >= 2) {
      double best = -1;
      std::uint64_t a = 0, b = 0;
      for (auto i = capsules_.begin(); i != capsules_.end(); ++i)
        for (auto j = std::next(i); j != capsules_.end(); ++j) {
          const double d = std::cos((i->second.phase - j->second.phase) / 2);
          const double score = similarity(i->second, j->second) * d * d;
          if (score > best + 1e-15) best = score, a = i->first, b = j->first;
        }
      const Capsule A = get(a), Bc = get(b);
      const Complex w = A.w + Bc.w;
      capsules_.erase(b);
      if (std::abs(w) < 1e-9 * (std::abs(A.w) + std::abs(Bc.w))) {
        capsules_.erase(a);
        facts_.erase(std::remove_if(facts_.begin(), facts_.end(), [&](const Fact& f) { return f.s == a || f.o == a || f.s == b || f.o == b; }), facts_.end());
        trace.add("fuse " + hex(a) + " + " + hex(b) + ": opposed, cancelled");
        continue;
      }
      Capsule F = A;
      F.X = point(plus(scaled(unitDir(A.X), std::abs(A.w)), scaled(unitDir(Bc.X), std::abs(Bc.w))));
      F.rho = std::min(std::max(angle(F.X, A.X) + A.rho, angle(F.X, Bc.X) + Bc.rho), kPi - 1e-6);
      F.setWeight(w);
      capsules_[a] = F;
      for (Fact& f : facts_) {
        if (f.s == b) f.s = a;
        if (f.o == b) f.o = a;
      }
      facts_.erase(std::remove_if(facts_.begin(), facts_.end(), [](const Fact& f) { return f.s == f.o; }), facts_.end());
      trace.add("fuse " + hex(a) + " + " + hex(b) + " (similarity " + num(best) + "): radius " + num(F.rho) + ", weight " + amp(w));
    }
  }

 private:
  std::map<std::uint64_t, Capsule> capsules_;
  std::vector<Fact> facts_;
};

}  // namespace qcga
