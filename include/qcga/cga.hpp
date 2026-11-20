// qcga/cga.hpp -- elliptic conformal geometric algebra: the geometry every meaning capsule lives in.
//
// The space: directions x in R^N on the unit sphere S^(N-1), of radius R (curvature kappa = 1/R^2 > 0), and one more
// basis vector e with e.e = -1. A conformal vector is (x_1 .. x_N, x_e); its inner product is x.y - x_e y_e.
//
//   a point     X = x + e        (x unit): X.X = 0, and X.Y = cos d - 1 for the geodesic angle d between them
//   a cap       S = c + cos(rho) e   (c unit, 0 < rho < pi): X.S = x.c - cos(rho) >= 0  <=>  X lies in the cap; a cap
//               of radius pi/2 is a great sphere (S = c), the hyperplane through the centre normal to c
//   a versor    any non-null vector V acts on X by its reflection  X -> X - 2 (X.V)/(V.V) V:
//               V a great sphere: a reflection of the sphere (an isometry); V a cap: the inversion in that cap
//               (tan(d'/2) tan(d/2) = tan^2(rho/2) about its centre). Every reflection is its own inverse.
//   a rotor     exp(-theta/2 B) for a unit bivector B = u ^ v: two reflections (in u, then in cos(theta/2) u +
//               sin(theta/2) v), the rotation by theta in the plane of B; undone by exp(+theta/2 B), the same two
//               reflections in the reverse order
//   a dilation  exp(sigma) about a centre c: two inversions in caps about c (radius pi/2, then 2 atan(sqrt(lambda))),
//               tan(d'/2) = lambda tan(d/2), lambda = exp(sigma); undone by the same two in the reverse order
//
// Everything is bounded (the sphere is compact: no point goes to infinity) and exactly reversible: a versor applied
// back (back = true) is its reflections in the reverse order. Nothing here is drawn at random or learned.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace qcga {

inline constexpr std::size_t kN = 64;     // the directions' dimensions
inline constexpr double kEps = 1e-9;      // the slack every geometric test allows
inline constexpr double kPi = 3.14159265358979323846;

using Vec = std::array<double, kN + 1>;   // a conformal vector: x_1 .. x_N, then x_e

// The metric: x.y - x_e y_e.
inline double dot(const Vec& a, const Vec& b) {
  double s = 0;
  for (std::size_t i = 0; i < kN; ++i) s += a[i] * b[i];
  return s - a[kN] * b[kN];
}
// The Euclidean inner product of two directions (the parts off e).
inline double dirDot(const Vec& a, const Vec& b) {
  double s = 0;
  for (std::size_t i = 0; i < kN; ++i) s += a[i] * b[i];
  return s;
}
inline Vec scaled(const Vec& a, double k) {
  Vec r = a;
  for (double& x : r) x *= k;
  return r;
}
inline Vec plus(const Vec& a, const Vec& b) {
  Vec r;
  for (std::size_t i = 0; i <= kN; ++i) r[i] = a[i] + b[i];
  return r;
}
// A direction (e part 0) made unit; the zero vector stays zero.
inline Vec unitDir(Vec a) {
  a[kN] = 0;
  const double n = std::sqrt(dirDot(a, a));
  if (n > 0)
    for (std::size_t i = 0; i < kN; ++i) a[i] /= n;
  return a;
}

// ---- points and caps

inline Vec point(const Vec& direction) {   // X = x + e, x made unit
  Vec X = unitDir(direction);
  X[kN] = 1;
  return X;
}
// A null vector a x + b e said as its point: x / b, made unit (b's sign carried, so a reflection's image reads right).
inline Vec normalized(const Vec& X) {
  const double b = X[kN];
  Vec d = X;
  if (std::fabs(b) > 1e-300)
    for (std::size_t i = 0; i < kN; ++i) d[i] /= b;
  return point(d);
}
inline Vec cap(const Vec& centre, double rho) {   // S = c + cos(rho) e
  Vec S = unitDir(centre);
  S[kN] = std::cos(rho);
  return S;
}
inline Vec capCentre(const Vec& S) { return unitDir(S); }
inline double capRadius(const Vec& S) {
  const double c = S[kN] / std::sqrt(dirDot(S, S));
  return std::acos(c < -1 ? -1 : c > 1 ? 1 : c);
}
inline bool inside(const Vec& X, const Vec& S) { return dot(normalized(X), cap(capCentre(S), capRadius(S))) >= -kEps; }
// The geodesic angle between two points: X.Y = cos d - 1.
inline double angle(const Vec& X, const Vec& Y) {
  const double c = dirDot(unitDir(X), unitDir(Y));
  return std::acos(c < -1 ? -1 : c > 1 ? 1 : c);
}
// The geodesic length of an angle on the sphere of radius R (curvature 1/R^2).
inline double arc(double angleRad, double R = 1.0) { return R * angleRad; }

// ---- versors: products of reflections, each by a non-null vector

inline Vec reflect(const Vec& X, const Vec& V) {
  const double vv = dot(V, V);
  if (std::fabs(vv) < 1e-300) return X;
  return plus(X, scaled(V, -2 * dot(X, V) / vv));
}

struct Versor {
  std::vector<Vec> reflections;   // applied in order; back: in the reverse order
  std::string what;               // what it is, for the trace

  Vec apply(const Vec& X, bool back = false) const {
    Vec Y = X;
    if (!back)
      for (const Vec& V : reflections) Y = reflect(Y, V);
    else
      for (auto it = reflections.rbegin(); it != reflections.rend(); ++it) Y = reflect(Y, *it);
    return Y;
  }
  // A point carried: its image read back as a point.
  Vec carry(const Vec& X, bool back = false) const { return normalized(apply(X, back)); }
  // A cap carried: its centre and a point of its rim carried, the cap about the one through the other (a versor maps
  // caps onto caps).
  Vec carryCap(const Vec& S, bool back = false) const {
    const Vec c = capCentre(S);
    const double rho = capRadius(S);
    Vec off{};   // a direction square to c
    std::size_t k = 0;
    for (std::size_t i = 1; i < kN; ++i)
      if (std::fabs(c[i]) < std::fabs(c[k])) k = i;
    off[k] = 1;
    off = unitDir(plus(off, scaled(c, -dirDot(off, c))));
    const Vec rim = point(plus(scaled(c, std::cos(rho)), scaled(off, std::sin(rho))));
    const Vec c2 = carry(point(c), back), rim2 = carry(rim, back);
    return cap(c2, angle(c2, rim2));
  }
  Versor then(const Versor& next) const {   // next after this
    Versor r{reflections, what + " ; " + next.what};
    r.reflections.insert(r.reflections.end(), next.reflections.begin(), next.reflections.end());
    return r;
  }
};

// A unit bivector u ^ v (u, v orthonormal directions): an oriented plane.
struct Bivector {
  Vec u{}, v{};
};
// The plane from a toward b (a, b not parallel); a degenerate pair gives the plane of a and the first axis square to it.
inline Bivector plane(const Vec& a, const Vec& b) {
  Bivector B;
  B.u = unitDir(a);
  Vec w = plus(unitDir(b), scaled(B.u, -dirDot(unitDir(b), B.u)));
  if (dirDot(w, w) < 1e-24) {
    w = Vec{};
    std::size_t k = 0;
    for (std::size_t i = 1; i < kN; ++i)
      if (std::fabs(B.u[i]) < std::fabs(B.u[k])) k = i;
    w[k] = 1;
    w = plus(w, scaled(B.u, -dirDot(w, B.u)));
  }
  B.v = unitDir(w);
  return B;
}
// <A, B> for unit bivectors: the cosine between the oriented planes (1 the same, -1 the same plane turned over, 0
// square).
inline double inner(const Bivector& A, const Bivector& B) {
  return dirDot(A.u, B.u) * dirDot(A.v, B.v) - dirDot(A.u, B.v) * dirDot(A.v, B.u);
}

// exp(-theta/2 B): the rotation by theta in B's plane, from u toward v -- two reflections.
inline Versor rotor(const Bivector& B, double theta) {
  Versor R;
  const Vec n1 = B.u, n2 = unitDir(plus(scaled(B.u, std::cos(theta / 2)), scaled(B.v, std::sin(theta / 2))));
  R.reflections = {n1, n2};
  char buf[64];
  std::snprintf(buf, sizeof buf, "rotor exp(-%.4f/2 B)", theta);
  R.what = buf;
  return R;
}
// The rotor carrying direction a onto direction b along the great circle between them.
inline Versor rotorBetween(const Vec& a, const Vec& b) { return rotor(plane(a, b), angle(a, b)); }
// The inversion in a cap: one reflection.
inline Versor inversion(const Vec& S) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "inversion in a cap of radius %.4f", capRadius(S));
  return Versor{{S}, buf};
}
// exp(sigma) about centre c: two inversions in caps about c, tan(d'/2) = exp(sigma) tan(d/2).
inline Versor dilation(const Vec& c, double sigma) {
  const double lambda = std::exp(sigma);
  Versor D{{cap(c, kPi / 2), cap(c, 2 * std::atan(std::sqrt(lambda)))}, ""};
  char buf[64];
  std::snprintf(buf, sizeof buf, "dilation exp(%.4f) = %.4f", sigma, lambda);
  D.what = buf;
  return D;
}

// ---- deterministic directions: a 64-bit key spread over the sphere by splitmix64 (a fixed bijective mixer -- the
// same bits on every machine, nothing drawn)

inline std::uint64_t mix(std::uint64_t z) {
  z += 0x9e3779b97f4a7c15ULL;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}
inline Vec directionOf(std::uint64_t key) {
  Vec d{};
  std::uint64_t s = key;
  for (std::size_t i = 0; i < kN; ++i) {
    s = mix(s);
    d[i] = double(std::int64_t(s >> 11) - (std::int64_t(1) << 52)) / double(std::int64_t(1) << 52);   // in [-1, 1)
  }
  return unitDir(d);
}

}  // namespace qcga
