// qecga/capsule.hpp -- a meaning capsule: one multivector holding a concept, grade by grade.
//
//   grade 0 + grade 5   its amplitude w (cos phi + I sin phi): weight and phase (I^2 = -1, central -- a complex number
//                       the algebra carries); phase pi is its parity turned over: denied
//   grade 1             its conformal point P(u), u on the elliptic sphere, placed by its key's bit-fields
//   grade 2             its orientation: the unit bivector of the plane its causal sense turns in
//   grade 3             its link: P ^ P(parent) ^ einf, the line through it and the class induced over it (else 0)
//   grade 4             its cap, OPNS: the semantic scope it covers
//
// Beside the multivector: its geodesic cap radius, its 64-bit key [Domain 16 | Predicate 16 | Entity 32], its label (how
// a text says it -- at the edge only) and the agent that owns it.
//
// Between capsules: containment (one cap within the other), coverage (a point within a cap: P . S >= 0), overlap,
// conformal similarity (1 + cos d) / 2, phase alignment <a b^>_0 / |a||b| = cos(dphi) (b^ conjugates: I is odd), interference (amplitudes added as
// far as their caps overlap: antiphase ones attenuate, equal and opposed they cancel), tension (1 - cos dphi) / 2.
#pragma once

#include <algorithm>
#include <string>

#include "qecga/kernels.hpp"   // qecga's algebra core and its fused kernels, from svr-net/compute

namespace qecga {

// Every number here is made by svr-net/compute's kernels (qecga/kernels.hpp: amplitude, magnitude, phaseOf,
// orientationOf, capsuleState, capVectors, capContains, overlapFraction, similarity, alignment, interference, ...): a
// capsule keeps what they return, and compares by them.

struct Capsule {
  std::uint64_t id = 0;
  std::string label;
  std::uint32_t agent = 0;
  double rho = 0.005;   // its cap's geodesic radius
  MV state;
  V5 p5, s5;            // its point and its cap's IPNS sphere as grade-1 vectors (the fused kernel's): kept with state

  static Capsule make(const Space& sp, std::uint64_t id, std::string label, double rho = 0.005, double phase = 0, double w = 1,
                      std::uint32_t agent = 0) {
    Capsule c;
    c.id = id, c.label = std::move(label), c.rho = rho, c.agent = agent;
    c.state = capsuleState(sp, amplitude(w, phase), placeOf(id), orientationOf(id), nullptr, rho);
    c.refresh();
    return c;
  }
  // the kernel's vectors read again from the multivector (after it is set whole): its point and its cap's sphere, made
  // by compute's fused kernel from its point and radius -- what undual(capOpns) gives (tests/test_qecga.cpp checks it)
  void refresh() { capVectors(point(), rho, &p5, &s5); }
  MV point() const { return gradePart(state, 1); }
  MV amp() const { return amplitudePart(state); }
  MV orientation() const { return gradePart(state, 2); }
  MV link() const { return gradePart(state, 3); }
  MV capOpns() const { return gradePart(state, 4); }
  MV capIpns() const { return undual(capOpns()); }
  double weight() const { return magnitude(amp()); }
  double phase() const { return phaseOf(amp()); }
  void setAmp(const MV& a) { state = withAmplitude(state, a); }
  void setLink(const MV& L) { state = withLink(state, L); }
  void place(const Space& sp, V3 u, double r) {   // a new point and cap (orientation and amplitude kept)
    rho = r;
    const MV L = link();
    state = capsuleState(sp, amp(), u, orientation(), &L, r);
    refresh();
  }
};

inline bool covers(const Capsule& c, const V5& P) { return coversV5(P, c.s5); }   // P . S >= 0, five terms
inline bool covers(const Capsule& c, const MV& P) { return covers(c, v5(P)); }
inline bool contains(const Space& sp, const Capsule& a, const Capsule& b) { return capContains(sp, a.point(), a.rho, b.point(), b.rho); }
inline bool overlaps(const Space& sp, const Capsule& a, const Capsule& b) { return capOverlaps(sp, a.point(), a.rho, b.point(), b.rho); }
inline double overlapFraction(const Space& sp, const Capsule& a, const Capsule& b) { return overlapFraction(sp, a.point(), a.rho, b.point(), b.rho); }
inline double similarity(const Space& sp, const Capsule& a, const Capsule& b) { return similarity(sp, a.point(), b.point()); }
inline double alignment(const Capsule& a, const Capsule& b) { return alignment(a.amp(), a.weight(), b.amp(), b.weight()); }
inline MV interference(const Space& sp, const Capsule& a, const Capsule& b) { return interference(a.amp(), b.amp(), overlapFraction(sp, a, b)); }
inline bool attenuates(const Space& sp, const Capsule& a, const Capsule& b) { return attenuates(interference(sp, a, b), a.weight()); }
inline double tension(const Capsule& a, const Capsule& b) { return tension(alignment(a, b)); }

}  // namespace qecga
