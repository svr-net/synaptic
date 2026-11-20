// qecga/mv.hpp -- the multivectors of the conformal geometric algebra Cl(4,1): 2^5 = 32 basis blades.
//
// The basis: e1, e2, e3 (+1), e+ (+1), e- (-1); a blade is a bitmask over them (bit 0 e1 .. bit 4 e-), its grade the
// bits set. The null basis: e0 = (e- - e+) / 2 and einf = e- + e+, so e0^2 = einf^2 = 0 and e0 . einf = -1. The
// pseudoscalar I = e1 e2 e3 e+ e- squares to -1 and commutes with every multivector (the space is odd), so a + b I is a
// complex number the algebra carries exactly: the amplitude of a meaning capsule.
//
// Products: the geometric product (each blade pair's sign from reordering and the metric, tabled once), the outer
// product (the grades adding), the left contraction (the grades subtracting), the scalar product; the reverse ~M
// (grade k signed (-1)^(k(k-1)/2)), the grade involution, the dual M I^-1; a versor's inverse ~V / <V ~V>_0 and its
// sandwich: V^ M V^-1 (V^ the grade involution of V -- so a vector's reflection, an odd versor, reads with its sign).
// exp of a bivector B with B^2 scalar: cos/sin (B^2 < 0), cosh/sinh (B^2 > 0), 1 + B (B^2 = 0).
#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace qecga {

inline constexpr int kBlades = 32;
inline constexpr std::array<double, 5> kMetric = {1, 1, 1, 1, -1};   // e1 e2 e3 e+ e-
enum : unsigned { E1 = 1, E2 = 2, E3 = 4, EP = 8, EM = 16, PSEUDO = 31 };

inline constexpr int grade(unsigned blade) { return std::popcount(blade); }

namespace detail {
// The sign of the product of blades a and b: the swaps reordering a b into a ^ b, and the metric of each shared vector.
inline constexpr double sign(unsigned a, unsigned b) {
  int swaps = 0;
  for (unsigned x = a >> 1; x; x >>= 1) swaps += std::popcount(x & b);
  double s = (swaps & 1) ? -1.0 : 1.0;
  for (int i = 0; i < 5; ++i)
    if ((a & b) & (1u << i)) s *= kMetric[std::size_t(i)];
  return s;
}
struct Table {
  double s[kBlades][kBlades];
  constexpr Table() : s() {
    for (unsigned a = 0; a < kBlades; ++a)
      for (unsigned b = 0; b < kBlades; ++b) s[a][b] = sign(a, b);
  }
};
inline constexpr Table kTable{};
}  // namespace detail

struct MV {
  std::array<double, kBlades> c{};

  static MV scalar(double s) {
    MV m;
    m.c[0] = s;
    return m;
  }
  static MV blade(unsigned b, double s = 1) {
    MV m;
    m.c[b] = s;
    return m;
  }
  static MV vector(double x1, double x2, double x3, double xp = 0, double xm = 0) {
    MV m;
    m.c[E1] = x1, m.c[E2] = x2, m.c[E3] = x3, m.c[EP] = xp, m.c[EM] = xm;
    return m;
  }
  double operator[](unsigned b) const { return c[b]; }

  MV operator+(const MV& o) const {
    MV r;
    for (int i = 0; i < kBlades; ++i) r.c[std::size_t(i)] = c[std::size_t(i)] + o.c[std::size_t(i)];
    return r;
  }
  MV operator-(const MV& o) const {
    MV r;
    for (int i = 0; i < kBlades; ++i) r.c[std::size_t(i)] = c[std::size_t(i)] - o.c[std::size_t(i)];
    return r;
  }
  MV operator-() const { return *this * -1.0; }
  MV operator*(double k) const {
    MV r = *this;
    for (double& x : r.c) x *= k;
    return r;
  }
  // the geometric product
  MV operator*(const MV& o) const {
    MV r;
    for (unsigned a = 0; a < kBlades; ++a) {
      if (c[a] == 0) continue;
      for (unsigned b = 0; b < kBlades; ++b)
        if (o.c[b] != 0) r.c[a ^ b] += detail::kTable.s[a][b] * c[a] * o.c[b];
    }
    return r;
  }
  bool operator==(const MV& o) const { return c == o.c; }
};
inline MV operator*(double k, const MV& m) { return m * k; }

// the outer product: only the blade pairs that share no vector
inline MV outer(const MV& x, const MV& y) {
  MV r;
  for (unsigned a = 0; a < kBlades; ++a) {
    if (x.c[a] == 0) continue;
    for (unsigned b = 0; b < kBlades; ++b)
      if (y.c[b] != 0 && (a & b) == 0) r.c[a | b] += detail::kTable.s[a][b] * x.c[a] * y.c[b];
  }
  return r;
}
// the left contraction x _| y: the pairs whose product's grade is grade(b) - grade(a)
inline MV lcont(const MV& x, const MV& y) {
  MV r;
  for (unsigned a = 0; a < kBlades; ++a) {
    if (x.c[a] == 0) continue;
    for (unsigned b = 0; b < kBlades; ++b)
      if (y.c[b] != 0 && (a & b) == a) r.c[a ^ b] += detail::kTable.s[a][b] * x.c[a] * y.c[b];
  }
  return r;
}
inline double scalarProduct(const MV& x, const MV& y) {   // <x y>_0
  double s = 0;
  for (unsigned a = 0; a < kBlades; ++a) s += detail::kTable.s[a][a] * x.c[a] * y.c[a];
  return s;
}
inline MV gradePart(const MV& m, int k) {
  MV r;
  for (unsigned b = 0; b < kBlades; ++b)
    if (grade(b) == k) r.c[b] = m.c[b];
  return r;
}
inline MV reverse(const MV& m) {   // ~M
  MV r = m;
  for (unsigned b = 0; b < kBlades; ++b) {
    const int k = grade(b);
    if ((k * (k - 1) / 2) & 1) r.c[b] = -r.c[b];
  }
  return r;
}
inline MV involute(const MV& m) {   // M^: odd grades negated
  MV r = m;
  for (unsigned b = 0; b < kBlades; ++b)
    if (grade(b) & 1) r.c[b] = -r.c[b];
  return r;
}
inline const MV& pseudoscalar() {
  static const MV I = MV::blade(PSEUDO);
  return I;
}
inline MV dual(const MV& m) { return m * pseudoscalar() * -1.0; }   // M I^-1, I^-1 = -I
inline MV undual(const MV& m) { return m * pseudoscalar(); }        // M I
// The squared norm <M ~M>_0 (a versor's: never zero).
inline double norm2(const MV& m) { return scalarProduct(m, reverse(m)); }
inline MV inverse(const MV& v) { return reverse(v) * (1.0 / norm2(v)); }
// A versor's action on a multivector: V^ M V^-1.
inline MV sandwich(const MV& v, const MV& m) { return involute(v) * m * inverse(v); }

// exp of a bivector whose square is a scalar.
inline MV expBivector(const MV& B) {
  const double s = (B * B).c[0];
  if (s < -1e-300) {
    const double a = std::sqrt(-s);
    return MV::scalar(std::cos(a)) + B * (std::sin(a) / a);
  }
  if (s > 1e-300) {
    const double a = std::sqrt(s);
    return MV::scalar(std::cosh(a)) + B * (std::sinh(a) / a);
  }
  return MV::scalar(1) + B;
}

// ---- the null basis
inline const MV& e0() {
  static const MV v = MV::vector(0, 0, 0, -0.5, 0.5);
  return v;
}
inline const MV& einf() {
  static const MV v = MV::vector(0, 0, 0, 1, 1);
  return v;
}

// The coefficients, exactly (C99 hex floats): what is saved, read back bit for bit.
inline std::string hexOf(const MV& m) {
  std::string s;
  char b[40];
  for (int i = 0; i < kBlades; ++i) std::snprintf(b, sizeof b, "%s%a", i ? " " : "", m.c[std::size_t(i)]), s += b;
  return s;
}

}  // namespace qecga
