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
// a text says it -- at the edge only) and the actor that owns it.
//
// Between capsules: containment (one cap within the other), coverage (a point within a cap: P . S >= 0), overlap,
// conformal similarity (1 + cos d) / 2, phase alignment <a b^>_0 / |a||b| = cos(dphi) (b^ conjugates: I is odd), interference (amplitudes added as
// far as their caps overlap: antiphase ones attenuate, equal and opposed they cancel), tension (1 - cos dphi) / 2.
#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "conformal.hpp"

namespace qecga {

inline MV amplitude(double w, double phase) { return MV::scalar(w * std::cos(phase)) + MV::blade(PSEUDO, w * std::sin(phase)); }
inline double magnitude(const MV& a) { return std::hypot(a[0], a[PSEUDO]); }
inline double phaseOf(const MV& a) { return std::atan2(a[PSEUDO], a[0]); }
inline MV amplitudePart(const MV& m) { return gradePart(m, 0) + gradePart(m, 5); }

struct Capsule {
  std::uint64_t id = 0;
  std::string label;
  std::uint32_t actor = 0;
  double rho = 0.005;   // its cap's geodesic radius
  MV state;
  V5 p5, s5;            // its point and its cap's IPNS sphere as grade-1 vectors (the fused kernel's): kept with state

  static Capsule make(const Space& sp, std::uint64_t id, std::string label, double rho = 0.005, double phase = 0, double w = 1,
                      std::uint32_t actor = 0) {
    Capsule c;
    c.id = id, c.label = std::move(label), c.rho = rho, c.actor = actor;
    const V3 u = placeOf(id), v = directionOf(mix(id ^ 0xB1B1B1B1ULL));
    V3 w2 = add3(v, mul3(u, -dot3(v, u)));
    const MV B = outer(vec(u), vec(unit3(w2)));
    c.state = amplitude(w, phase) + sp.point(u) + B + sp.capOpns(u, rho);
    c.refresh();
    return c;
  }
  // A capsule of a meaning head h (a direction; hp the second direction of its plane) turned by its modifiers: each
  // modifier m a rotor in the plane of h and m by kModTurn. Every grade relative to the head: its point and orientation
  // the head's carried by those rotors, its link the line to the head (P ^ P_head ^ einf), its cap about its point.
  static constexpr double kModTurn = 0.1;
  static Capsule ofMeaning(const Space& sp, std::uint64_t id, V3 h, V3 hp, const std::vector<V3>& mods, std::string label, double rho,
                           double phase = 0, double w = 1, std::uint32_t actor = 0) {
    Capsule c;
    c.id = id, c.label = std::move(label), c.rho = rho, c.actor = actor;
    MV R = MV::scalar(1);
    for (const V3& m : mods) R = Space::rotor(h, m, kModTurn) * R;
    const MV PH = sp.point(h);
    const MV P = sp.normalized(sandwich(R, PH));
    V3 w2 = add3(unit3(hp), mul3(unit3(h), -dot3(unit3(hp), unit3(h))));
    const MV BH = outer(vec(unit3(h)), vec(unit3(w2)));
    c.state = amplitude(w, phase) + P + gradePart(sandwich(R, BH), 2) + outer(outer(P, PH), einf()) + sp.capOpns(Space::where(P), rho);
    c.refresh();
    return c;
  }
  // the kernel's vectors read again from the multivector (after it is set whole: a load)
  void refresh() { p5 = v5(point()), s5 = unitWeight(v5(capIpns())); }
  MV point() const { return gradePart(state, 1); }
  MV amp() const { return amplitudePart(state); }
  MV orientation() const { return gradePart(state, 2); }
  MV link() const { return gradePart(state, 3); }
  MV capOpns() const { return gradePart(state, 4); }
  MV capIpns() const { return undual(capOpns()); }
  double weight() const { return magnitude(amp()); }
  double phase() const { return phaseOf(amp()); }
  void setAmp(const MV& a) { state = state - amp() + amplitudePart(a); }
  void setLink(const MV& L) { state = state - link() + gradePart(L, 3); }
  void place(const Space& sp, V3 u, double r) {   // a new point and cap (orientation and amplitude kept)
    rho = r;
    state = amp() + sp.point(u) + orientation() + link() + sp.capOpns(u, r);
    refresh();
  }
};

inline bool covers(const Capsule& c, const V5& P) { return mdot(P, c.s5) >= -kEps; }   // P . S >= 0, five terms
inline bool covers(const Capsule& c, const MV& P) { return covers(c, v5(P)); }
inline bool contains(const Space& sp, const Capsule& a, const Capsule& b) { return sp.angle(a.point(), b.point()) + b.rho <= a.rho + kEps; }
inline bool overlaps(const Space& sp, const Capsule& a, const Capsule& b) { return sp.angle(a.point(), b.point()) < a.rho + b.rho - kEps; }
inline double overlapFraction(const Space& sp, const Capsule& a, const Capsule& b) {
  const double m = std::min(a.rho, b.rho);
  if (m <= 0) return sp.angle(a.point(), b.point()) <= kEps ? 1.0 : 0.0;
  return std::clamp((a.rho + b.rho - sp.angle(a.point(), b.point())) / (2 * m), 0.0, 1.0);
}
inline double similarity(const Space& sp, const Capsule& a, const Capsule& b) { return (1 + std::cos(sp.angle(a.point(), b.point()))) / 2; }
inline double alignment(const Capsule& a, const Capsule& b) {
  const double n = a.weight() * b.weight();
  return n > 0 ? scalarProduct(a.amp(), involute(b.amp())) / n : 0;   // b conjugated: I is odd
}
inline MV interference(const Space& sp, const Capsule& a, const Capsule& b) { return a.amp() + b.amp() * overlapFraction(sp, a, b); }
inline bool attenuates(const Space& sp, const Capsule& a, const Capsule& b) { return magnitude(interference(sp, a, b)) < a.weight() - kEps; }
inline double tension(const Capsule& a, const Capsule& b) { return (1 - alignment(a, b)) / 2; }

}  // namespace qecga
