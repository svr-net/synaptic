// qecga/flow.hpp -- the conformal flow network: meaning in the elliptic conformal model of n = 2^m dimensions, moved
// by what the facts say, and the facts as control points of conformal flows.
//
//   a point     P(u) = u + |u|^2/2 einf + e0, u on S^(n-1): held as u (n numbers); P . Q = -|u - v|^2 / 2, so u . v is
//               the cosine of the geodesic angle and every cap test is an inner product
//   a concept   its meaning head's direction turned toward each of its modifiers' (each word's direction its fold
//               alone), then moved by its facts: a fact X -V-> Y turns X toward the point of the property (V, Y) -- V's
//               direction with Y's point -- and Y toward (V^-1, X); concepts that share a property come to lie near
//   a control   a fact X -p-> Y: under predicate p, the rotor carrying X's point onto Y's, acting within the cap of
//   point       geodesic radius rho about X's point
//   the flow    of p: a point u carried by every control point of p whose cap holds it -- each one's rotor applied to u,
//               weighted by u's depth in its cap (1 at the centre, 0 on the rim) -- the sum put back on the sphere. Within
//               one fact's cap alone it is that fact's rotor exactly; between them it turns smoothly, so a concept near
//               a fact's source is carried as that source is: what no text stated, reached.
//
// Nothing is fitted: each fact read is one closed-form change -- a control point placed, two concepts moved.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "conformal.hpp"

namespace qecga::flow {

using Vec = std::vector<double>;

inline double dot(const Vec& a, const Vec& b) {
  double s = 0;
  for (std::size_t i = 0; i < a.size(); ++i) s += a[i] * b[i];
  return s;
}
inline void unit(Vec& v) {
  const double n = std::sqrt(dot(v, v));
  if (n > 0)
    for (double& x : v) x /= n;
}
inline void add(Vec& a, const Vec& b, double k = 1) {
  for (std::size_t i = 0; i < a.size(); ++i) a[i] += k * b[i];
}
// A direction on S^(n-1) from a fold alone (splitmix64 over it, coordinate by coordinate).
inline Vec direction(std::uint64_t fold, int n) {
  Vec v(static_cast<std::size_t>(n));
  std::uint64_t s = fold;
  for (int i = 0; i < n; ++i) s = mix(s + std::uint64_t(i)), v[std::size_t(i)] = double(std::int64_t(s >> 11) - (std::int64_t(1) << 52)) / double(std::int64_t(1) << 52);
  unit(v);
  return v;
}
// The rotor carrying unit s onto unit t (the plane of s and t, turned by their angle), applied to u.
inline Vec carry(const Vec& s, const Vec& t, const Vec& u) {
  const double c = std::clamp(dot(s, t), -1.0, 1.0);
  Vec b(t);
  add(b, s, -c);
  const double bn = std::sqrt(std::max(0.0, dot(b, b)));
  if (bn < 1e-12) return u;
  for (double& x : b) x /= bn;
  const double th = std::acos(c), ua = dot(u, s), ub = dot(u, b), ct = std::cos(th) - 1, st = std::sin(th);
  Vec y(u);
  for (std::size_t i = 0; i < y.size(); ++i) y[i] += ct * (ua * s[i] + ub * b[i]) + st * (ua * b[i] - ub * s[i]);
  return y;
}
struct Control {
  const Vec* s;   // the source's point
  const Vec* t;   // the target's point
};
// u carried by the flow of the control points; `held`: whether any cap held u.
inline Vec carried(const std::vector<Control>& cps, const Vec& u, double rho, bool& held) {
  const double cr = std::cos(rho);
  Vec y(u.size(), 0.0);
  held = false;
  for (const Control& c : cps) {
    const double d = dot(u, *c.s);
    if (d < cr) continue;
    add(y, carry(*c.s, *c.t, u), (d - cr) / (1 - cr));
    held = true;
  }
  unit(y);
  return y;
}

}  // namespace qecga::flow
