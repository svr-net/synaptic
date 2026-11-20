// qecga/conformal.hpp -- the elliptic space the capsules live in, and the versors that act on it.
//
// The space: the sphere S^2 of radius R about the origin of R^3 (curvature kappa = 1/R^2 > 0), held conformally:
//
//   a point   P(u) = u + |u|^2/2 einf + e0, u on the sphere; P . Q = -|u - v|^2 / 2 (the chord), so the geodesic angle
//             is 2 asin(|u - v| / 2R)
//   a cap     the circle at geodesic radius rho about c, as the IPNS sphere S = P(R c^) - r^2/2 einf of chord radius
//             r = 2R sin(rho/2): P . S = (r^2 - |u - R c^|^2) / 2 >= 0 <=> P lies in the cap; held dual as the grade-4
//             OPNS S I^-1
//   versors   keep the sphere where it is, each undone by its reverse:
//             a rotor exp(-theta/2 B), B a unit bivector of e1 e2 e3: the rotation about the origin by theta
//             a reflection in the plane through the origin normal to n (the vector n: odd)
//             the inversion in the sphere orthogonal to S^2 that meets it in the cap's circle (centre R c^ / cos rho,
//             radius R tan rho): tan(d'/2) tan(d/2) = tan^2(rho/2) about c^
//             a dilation exp(lambda) about a pole c^: the reflection in the plane through the origin normal to c^, then
//             the inversion in the orthogonal sphere at d0 = 2 atan(sqrt(lambda)): tan(d'/2) = lambda tan(d/2)
//
// A concept's point is placed by its 64-bit key's bit-fields alone (splitmix64, a fixed mixer: nothing drawn, nothing
// learned): 2 x its domain's direction + its predicate's + its entity's, on the sphere -- a domain a region.
#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "mv.hpp"

namespace qecga {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kEps = 1e-9;

struct V3 {
  double x = 0, y = 0, z = 0;
};
inline double dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 add3(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 mul3(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline V3 unit3(V3 a) {
  const double n = std::sqrt(dot3(a, a));
  return n > 0 ? mul3(a, 1 / n) : V3{1, 0, 0};
}
inline MV vec(V3 a) { return MV::vector(a.x, a.y, a.z); }

struct Space {
  double R = 1.0;   // the sphere's radius: curvature 1 / R^2

  double kappa() const { return 1 / (R * R); }
  MV point(V3 dir) const {   // P(u), u = R dir^
    const V3 u = mul3(unit3(dir), R);
    return vec(u) + einf() * (0.5 * dot3(u, u)) + e0();
  }
  // A null vector read back as its point: scaled so -P . einf = 1, its Euclidean part u put on the sphere.
  MV normalized(const MV& X) const {
    const double s = -scalarProduct(X, einf());
    const MV P = std::fabs(s) > 1e-300 ? X * (1 / s) : X;
    return point(where(P));
  }
  static V3 where(const MV& P) { return {P[E1], P[E2], P[E3]}; }
  // The geodesic angle between two points: from their inner product, the chord.
  double angle(const MV& P, const MV& Q) const {
    const double chord = std::sqrt(std::max(0.0, -2 * scalarProduct(P, Q)));
    return 2 * std::asin(std::min(1.0, chord / (2 * R)));
  }
  double arc(double angleRad) const { return R * angleRad; }

  // The cap about direction c of geodesic radius rho: its IPNS sphere (grade 1), and dual (grade 4).
  MV capIpns(V3 c, double rho) const {
    const double r = 2 * R * std::sin(rho / 2);
    return point(c) - einf() * (0.5 * r * r);
  }
  MV capOpns(V3 c, double rho) const { return dual(capIpns(c, rho)); }
  static bool covers(const MV& P, const MV& capIpns) { return scalarProduct(P, capIpns) >= -kEps; }
  // A cap read back from its OPNS: centre direction and geodesic radius.
  std::pair<V3, double> capOf(const MV& opns) const {
    MV S = undual(opns);
    S = S * (1 / -scalarProduct(S, einf()));
    const V3 c = where(S);
    const double r2 = scalarProduct(S, S);   // S . S = r^2 for a normalized sphere
    const double rho = 2 * std::asin(std::min(1.0, std::sqrt(std::max(0.0, r2)) / (2 * R)));
    return {unit3(c), rho};
  }

  // ---- versors
  // exp(-theta/2 B) for the unit bivector of the plane from a toward b.
  static MV rotor(V3 a, V3 b, double theta) {
    a = unit3(a);
    V3 w = add3(unit3(b), mul3(a, -dot3(unit3(b), a)));
    if (dot3(w, w) < 1e-24) w = std::fabs(a.x) < 0.9 ? V3{1, 0, 0} : V3{0, 1, 0}, w = add3(w, mul3(a, -dot3(w, a)));
    const MV B = outer(vec(a), vec(unit3(w)));   // B^2 = -1
    return expBivector(B * (-theta / 2));
  }
  MV rotorBetween(const MV& P, const MV& Q) const { return rotor(where(P), where(Q), angle(P, Q)); }
  static MV reflection(V3 n) { return vec(unit3(n)); }
  // The sphere orthogonal to S^2 meeting it in the circle at rho about c (0 < rho < pi/2): its inversion.
  MV inversion(V3 c, double rho) const {
    const V3 centre = mul3(unit3(c), R / std::cos(rho));
    const double r = R * std::tan(rho);
    return vec(centre) + einf() * (0.5 * (dot3(centre, centre) - r * r)) + e0();
  }
  // exp(lambda) about the pole c: the plane's reflection, then the inversion at d0 = 2 atan(sqrt(lambda)) -- as one versor.
  MV dilation(V3 c, double lambda) const {
    const double L = std::exp(lambda);
    if (std::fabs(L - 1) < 1e-15) return MV::scalar(1);
    const double d0 = 2 * std::atan(std::sqrt(L));
    MV sphere;
    if (d0 < kPi / 2) sphere = inversion(c, d0);
    else sphere = inversion(mul3(c, -1), kPi - d0);   // past the equator: the sphere about the antipode
    return sphere * reflection(c);                     // the reflection first, then the inversion
  }
  MV apply(const MV& V, const MV& P, bool back = false) const { return normalized(sandwich(back ? inverse(V) : V, P)); }
};

// ---- the fused kernel: a versor's action on grade 1 compiled once into a 5x5 matrix
//
// Points and IPNS caps are grade-1 vectors, and a versor acts on grade 1 linearly: V^ x V^-1 for x = sum x_i e_i is
// sum x_i (V^ e_i V^-1). So a versor is compiled once -- each basis vector e1, e2, e3, e+, e- sandwiched -- into a 5x5
// matrix, and every point or cap it carries afterwards costs 25 multiply-adds instead of two 32-blade products. The
// conformal test P . S is then a 5-term metric product (e- negative), and a carried point's weight -P . einf is P- - P+.
struct V5 {
  double c[5] = {};   // e1 e2 e3 e+ e-
};
inline V5 v5(const MV& m) { return {{m[E1], m[E2], m[E3], m[EP], m[EM]}}; }
inline MV mv(const V5& v) { return MV::vector(v.c[0], v.c[1], v.c[2], v.c[3], v.c[4]); }
inline double mdot(const V5& a, const V5& b) { return a.c[0] * b.c[0] + a.c[1] * b.c[1] + a.c[2] * b.c[2] + a.c[3] * b.c[3] - a.c[4] * b.c[4]; }
inline double weightOf(const V5& x) { return x.c[4] - x.c[3]; }   // -x . einf
inline V5 unitWeight(V5 x) {
  const double w = weightOf(x);
  if (std::fabs(w) > 1e-300)
    for (double& c : x.c) c /= w;
  return x;
}
struct VersorMap {
  double m[5][5] = {};
  static VersorMap of(const MV& V) {
    static constexpr unsigned basis[5] = {E1, E2, E3, EP, EM};
    VersorMap M;
    for (int j = 0; j < 5; ++j) {
      const MV y = sandwich(V, MV::blade(basis[j]));
      for (int i = 0; i < 5; ++i) M.m[i][j] = y[basis[i]];
    }
    return M;
  }
  V5 operator()(const V5& x) const {
    V5 y;
    for (int i = 0; i < 5; ++i) y.c[i] = m[i][0] * x.c[0] + m[i][1] * x.c[1] + m[i][2] * x.c[2] + m[i][3] * x.c[3] + m[i][4] * x.c[4];
    return y;
  }
};

// ---- deterministic directions from a key
inline std::uint64_t mix(std::uint64_t z) {
  z += 0x9e3779b97f4a7c15ULL;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}
inline V3 directionOf(std::uint64_t key) {
  double d[3];
  std::uint64_t s = key;
  for (double& x : d) s = mix(s), x = double(std::int64_t(s >> 11) - (std::int64_t(1) << 52)) / double(std::int64_t(1) << 52);
  return unit3({d[0], d[1], d[2]});
}

namespace field {
inline constexpr std::uint64_t pack(std::uint16_t domain, std::uint16_t predicate, std::uint32_t entity) {
  return std::uint64_t(domain) << 48 | std::uint64_t(predicate) << 32 | entity;
}
inline constexpr std::uint16_t domain(std::uint64_t id) { return std::uint16_t(id >> 48); }
inline constexpr std::uint16_t predicate(std::uint64_t id) { return std::uint16_t(id >> 32); }
inline constexpr std::uint32_t entity(std::uint64_t id) { return std::uint32_t(id); }
inline constexpr std::uint16_t kClass = 0xFFFF;   // the predicate field of a capsule induced over others
inline double capacity(int bits) { return std::exp(bits * std::log(2.0)); }   // 2^n = exp(n ln 2)
}  // namespace field

inline V3 placeOf(std::uint64_t id) {
  const V3 d = directionOf(mix(0xD0D0ULL << 32 | field::domain(id)));
  const V3 p = directionOf(mix(0x9E9EULL << 32 | field::predicate(id)));
  const V3 e = directionOf(mix(0xE7E7ULL << 32 | field::entity(id)) ^ id);
  return unit3(add3(add3(mul3(d, 2.0), mul3(p, 0.5)), mul3(e, 0.5)));
}

// A phrase's place: its words' directions combined, the head twice (each word's direction from its own fold alone),
// and a trace of its key so that two phrases of the same words are two points. Phrases that share words lie near each
// other, the nearer the more they share: a distance between two concepts is a distance between what they say.
inline V3 wordDirection(const std::string& w) {
  std::uint64_t h = 1469598103934665603ULL;
  for (unsigned char c : w) h = (h ^ c) * 1099511628211ULL;
  return directionOf(mix(h ^ 0x57A7EULL));
}
inline V3 phraseDirection(const std::vector<std::string>& words, const std::string& head, std::uint64_t key) {
  V3 d{};
  for (const std::string& w : words) d = add3(d, mul3(wordDirection(w), w == head ? 2.0 : 1.0));
  if (words.empty()) d = wordDirection(head);
  return unit3(add3(unit3(d), mul3(directionOf(mix(key)), 0.02)));
}

// ---- distances as multivectors
// A rotor's logarithm: R = cos(t/2) - sin(t/2) B gives -t/2 B, a bivector whose size is half the angle it turns by.
inline MV logRotor(const MV& R) {
  const MV B = gradePart(R, 2);
  const double s = std::sqrt(std::max(0.0, -scalarProduct(B, B))), c = R[0];
  if (s < 1e-15) return MV{};
  return B * (std::atan2(s, c) / s);
}
// The unit bivector of the plane through the origin spanned by a and b.
inline MV planeOf(V3 a, V3 b) {
  a = unit3(a);
  V3 w = add3(unit3(b), mul3(a, -dot3(unit3(b), a)));
  if (dot3(w, w) < 1e-24) w = std::fabs(a.x) < 0.9 ? V3{1, 0, 0} : V3{0, 1, 0}, w = add3(w, mul3(a, -dot3(w, a)));
  return outer(vec(a), vec(unit3(w)));
}
// The rotor turning the unit plane B1 onto B2 (B^2 = -1): (1 - B2 B1), normalised.
inline MV rotorBetweenPlanes(const MV& B1, const MV& B2) {
  const MV R = MV::scalar(1) - B2 * B1;
  const double n = std::sqrt(std::max(0.0, scalarProduct(R, reverse(R))));
  return n > 1e-12 ? R * (1 / n) : MV::scalar(1);
}
// A multivector's size: the square root of the sum of its blades' squares.
inline double sizeOf(const MV& m) {
  double s = 0;
  for (double x : m.c) s += x * x;
  return std::sqrt(s);
}

}  // namespace qecga
