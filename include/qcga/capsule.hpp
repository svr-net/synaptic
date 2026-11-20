// qcga/capsule.hpp -- a meaning capsule: a concept as geometry.
//
// Its identity is a 64-bit key in three bit-fields, [Domain 16 | Predicate 16 | Entity 32]: 2^64 = exp(64 ln 2)
// concepts addressed by 64 bits. Its point is placed by those fields alone: the domain's direction weighted most, then
// the predicate's, then the entity's -- so concepts of one domain lie near one another (a domain is a region of the
// sphere), and nothing is learned. Its cap's radius is its semantic scope: what lies within it, it covers. Its bivector
// is the oriented plane of its causal or modal sense; its phase its polarity (0 affirmed, pi denied); its complex weight
// |w| e^(i phase) its amplitude; its owner the virtual actor that runs its micro-programs.
//
// Between two capsules:
//   containment  A's cap holds B's: angle(cA, cB) + rhoB <= rhoA
//   overlap      the caps meet: angle(cA, cB) < rhoA + rhoB; its fraction, how much of the smaller cap's diameter
//   similarity   conformal: (1 + cos d) / 2 = 1 + X.Y / 2, in [0, 1]
//   interference two capsules' amplitudes added as far as their caps overlap: wA + o wB -- in phase they reinforce,
//                opposed (phases pi apart) they attenuate, and cancel where they are equal
//   tension      (1 - cos(phiA - phiB)) / 2: 0 in phase, 1 opposed; orientation <BA, BB>: their planes' cosine
#pragma once

#include <algorithm>
#include <complex>
#include <cstdint>

#include "cga.hpp"

namespace qcga {

using Complex = std::complex<double>;

// ---- the key's bit-fields

namespace field {
inline constexpr int kEntityBits = 32, kPredicateBits = 16, kDomainBits = 16;
inline constexpr std::uint64_t pack(std::uint16_t domain, std::uint16_t predicate, std::uint32_t entity) {
  return std::uint64_t(domain) << 48 | std::uint64_t(predicate) << 32 | entity;
}
inline constexpr std::uint16_t domain(std::uint64_t id) { return std::uint16_t(id >> 48); }
inline constexpr std::uint16_t predicate(std::uint64_t id) { return std::uint16_t(id >> 32); }
inline constexpr std::uint32_t entity(std::uint64_t id) { return std::uint32_t(id); }
inline constexpr std::uint16_t kClass = 0xFFFF;   // the predicate field of a capsule induced over others
// How many keys n bits address: 2^n = exp(n ln 2).
inline double capacity(int bits) { return std::exp(bits * std::log(2.0)); }
}  // namespace field

// The point a key is placed at: 2 * the domain's direction + the predicate's + the entity's, made unit.
inline Vec placeOf(std::uint64_t id) {
  const Vec d = directionOf(mix(0xD0D0ULL << 32 | field::domain(id)));
  const Vec p = directionOf(mix(0x9E9EULL << 32 | field::predicate(id)));
  const Vec e = directionOf(mix(0xE7E7ULL << 32 | field::entity(id)) ^ id);
  return point(plus(plus(scaled(d, 2.0), p), e));
}

struct Capsule {
  std::uint64_t id = 0;
  Vec X{};            // its conformal point
  double rho = 0.05;  // its cap's radius: its semantic scope
  Bivector B;         // its oriented plane
  double phase = 0;   // its polarity
  Complex w{1, 0};    // its complex weight, |w| e^(i phase)
  std::uint32_t owner = 0;

  static Capsule at(std::uint64_t id, double rho = 0.05, double phase = 0, double magnitude = 1, std::uint32_t owner = 0) {
    Capsule c;
    c.id = id, c.X = placeOf(id), c.rho = rho, c.phase = phase, c.w = std::polar(magnitude, phase), c.owner = owner;
    c.B = plane(c.X, directionOf(mix(id ^ 0xB1B1B1B1ULL)));
    return c;
  }
  Vec S() const { return cap(X, rho); }
  void setWeight(Complex nw) { w = nw, phase = std::arg(nw); }
};

inline double angleBetween(const Capsule& a, const Capsule& b) { return angle(a.X, b.X); }
inline bool contains(const Capsule& a, const Capsule& b) { return angleBetween(a, b) + b.rho <= a.rho + kEps; }
inline bool covers(const Capsule& a, const Vec& X) { return dot(normalized(X), a.S()) >= -kEps; }
inline bool overlaps(const Capsule& a, const Capsule& b) { return angleBetween(a, b) < a.rho + b.rho - kEps; }
inline double overlapFraction(const Capsule& a, const Capsule& b) {
  const double m = std::min(a.rho, b.rho);
  if (m <= 0) return angleBetween(a, b) <= kEps ? 1.0 : 0.0;
  return std::clamp((a.rho + b.rho - angleBetween(a, b)) / (2 * m), 0.0, 1.0);
}
inline double similarity(const Capsule& a, const Capsule& b) { return 1 + dot(a.X, b.X) / 2; }
inline Complex interference(const Capsule& a, const Capsule& b) { return a.w + overlapFraction(a, b) * b.w; }
// Whether b attenuates a: their caps overlap and the sum is weaker than a alone.
inline bool attenuates(const Capsule& a, const Capsule& b) { return std::abs(interference(a, b)) < std::abs(a.w) - kEps; }
inline double tension(const Capsule& a, const Capsule& b) { return (1 - std::cos(a.phase - b.phase)) / 2; }
inline double orientation(const Capsule& a, const Capsule& b) { return inner(a.B, b.B); }

}  // namespace qcga
