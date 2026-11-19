// operators/common/turn.hpp -- an operator's versor as the turn it makes in the span of its facts' points, and the
// fused batch of that turn: what the factory settles points and versors with, fast.
//
// An operator's facts name a few concepts; their points span a subspace of the frame (Q: an orthonormal basis, from
// a QR of the points). Within it the operator's versor is a rotation R -- its facts' mappings summed (M = sum o s^T,
// each fact's subject coordinates carried onto its object's) and taken to the nearest rotation (M = U S W^T, R = U W^T),
// in closed form -- and outside it the identity. Every fact's carried point is then R's turn of its coordinates, and
// lifting them all back to the frame is one fused pass (compute/kernels_cga.hpp, addComb). The reflections that are
// the versor itself (Householder: R's columns carried to the axes one at a time, each lifted by Q) are written once, at
// the end, from the settled turn: the same mapping, as the elliptic CGA's versor.
#pragma once

#include <array>
#include <chrono>
#include <cmath>
#include <mutex>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <vector>

#include "kernels_cga.hpp"
#include "linalg.hpp"
#include "operator.hpp"


namespace operators {

using Coords = std::vector<double>;

struct Turn {
  std::size_t D = 0, m = 0;
  std::vector<std::uint32_t> ids;        // the concepts the facts name, a column each
  std::map<std::uint32_t, std::size_t> column;
  std::vector<double> Q;                 // D x m, column-major: the span's basis
  std::vector<double> C;                 // m x m, column-major: each concept's coordinates in it (column j: ids[j])
  std::vector<double> R;                 // m x m, column-major: the rotation
  // R's turn of the coordinates of concept `id` (forward), or R undone's (back): m numbers.
  std::vector<double> turned(std::uint32_t id, bool back) const {
    const double* c = &C[column.at(id) * m];
    std::vector<double> y(m, 0.0);
    for (std::size_t r = 0; r < m; ++r)
      for (std::size_t k = 0; k < m; ++k) y[r] += (back ? R[r * m + k] : R[k * m + r]) * c[k];
    return y;
  }
  const double* coords(std::uint32_t id) const { return &C[column.at(id) * m]; }
};


inline std::array<double, 4>& times() { static std::array<double, 4> t{}; return t; }   // basis, coordinates, sum, rotation (s)
inline std::mutex& timesMutex() { static std::mutex m; return m; }
inline std::pair<std::size_t, double>& biggest() { static std::pair<std::size_t, double> b{0, 0}; return b; }

// The turn of an operator whose facts are `facts` (subject, object), its points `pts` (D each): the span's basis from
// the points (linalg.hpp), each point's coordinates in it, and the nearest rotation to the facts' summed mappings.
inline Turn turnOf(const std::vector<std::pair<std::uint32_t, std::uint32_t>>& facts, const std::vector<Coords>& pts, std::size_t D) {
  Turn t;
  t.D = D;
  for (const auto& [a, b] : facts)
    for (const std::uint32_t c : {a, b})
      if (t.column.emplace(c, t.ids.size()).second) t.ids.push_back(c);
  std::vector<linalg::Vector> vs;
  for (const std::uint32_t id : t.ids) vs.push_back(pts[id]);
  const auto t0 = std::chrono::steady_clock::now();
  const linalg::Rows Q = linalg::orthonormalBasis(vs);
  const auto t1 = std::chrono::steady_clock::now();
  t.m = Q.size();
  t.Q.assign(D * t.m, 0.0);
  for (std::size_t j = 0; j < t.m; ++j)
    for (std::size_t i = 0; i < D; ++i) t.Q[j * D + i] = Q[j][i];
  t.C.assign(t.ids.size() * t.m, 0.0);   // column j: the coordinates of ids[j]
  for (std::size_t j = 0; j < t.ids.size(); ++j)
    for (std::size_t r = 0; r < t.m; ++r) {
      double d = 0;
      for (std::size_t i = 0; i < D; ++i) d += Q[r][i] * pts[t.ids[j]][i];
      t.C[j * t.m + r] = d;
    }
  const auto t2 = std::chrono::steady_clock::now();
  std::vector<linalg::Vector> Sc, Oc;   // the facts' coordinates in the span
  for (const auto& [a, b] : facts) Sc.emplace_back(t.coords(a), t.coords(a) + t.m), Oc.emplace_back(t.coords(b), t.coords(b) + t.m);
  const auto t3 = std::chrono::steady_clock::now();
  const linalg::Rows R = linalg::nearestRotationOfFacts(Sc, Oc, t.m);
  const auto t4 = std::chrono::steady_clock::now();
  {
    const auto d = [](auto a, auto b) { return std::chrono::duration<double>(b - a).count(); };
    std::lock_guard<std::mutex> g(timesMutex());
    times()[0] += d(t0, t1), times()[1] += d(t1, t2), times()[2] += d(t2, t3), times()[3] += d(t3, t4);
    if (t.m > biggest().first) biggest() = {t.m, d(t3, t4)};
  }
  t.R.assign(t.m * t.m, 0.0);   // column-major
  for (std::size_t r = 0; r < t.m; ++r)
    for (std::size_t c = 0; c < t.m; ++c) t.R[c * t.m + r] = R[r][c];
  return t;
}

// Coordinates in the turn's span, lifted to the frame (D each), many at once: one fused pass (addComb, X = 0).
inline std::vector<float> lifted(const Turn& t, const std::vector<std::vector<double>>& coords) {
  const std::size_t k = coords.size();
  std::vector<float> Qr(t.m * t.D), U(k * t.m), X(k * t.D, 0.0f), Y(k * t.D);
  for (std::size_t a = 0; a < t.m; ++a)
    for (std::size_t i = 0; i < t.D; ++i) Qr[a * t.D + i] = float(t.Q[a * t.D + i]);   // the basis, a row each
  for (std::size_t j = 0; j < k; ++j)
    for (std::size_t a = 0; a < t.m; ++a) U[j * t.m + a] = float(coords[j][a]);
  compute::kernels::addComb(X.data(), U.data(), Qr.data(), k, t.m, int(t.D), Y.data());
  return Y;
}

// The angle between two coordinate vectors of unit length.
inline double angleOf(const std::vector<double>& x, const double* y, std::size_t m) {
  double c = 0;
  for (std::size_t i = 0; i < m; ++i) c += (x[i] - y[i]) * (x[i] - y[i]);
  return 2 * std::asin(std::min(1.0, std::sqrt(c) / 2));
}

// The turn as the elliptic CGA's versor: its reflections, lifted to the frame (D coordinates and e's, 0).
inline Versor versorOf(const Turn& t) {
  const std::size_t m = t.m;
  std::vector<Coords> R(m, Coords(m));
  for (std::size_t r = 0; r < m; ++r)
    for (std::size_t c = 0; c < m; ++c) R[r][c] = t.R[c * m + r];
  // H_r ... H_1 R = diag(+-1), so R = H_1 ... H_r diag: the diagonal's reflections act first, then H_r, ..., H_1.
  std::vector<Coords> hs;
  for (std::size_t j = 0; j < m; ++j) {
    Coords v(m, 0.0);
    double a = 0;
    for (std::size_t r = j; r < m; ++r) v[r] = R[r][j], a += v[r] * v[r];
    a = std::sqrt(a);
    v[j] -= R[j][j] >= 0 ? a : -a;
    double n = 0;
    for (double x : v) n += x * x;
    if (n < 1e-24) continue;
    for (std::size_t c = 0; c < m; ++c) {
      double d = 0;
      for (std::size_t r = 0; r < m; ++r) d += v[r] * R[r][c];
      for (std::size_t r = 0; r < m; ++r) R[r][c] -= 2 * d / n * v[r];
    }
    hs.push_back(v);
  }
  const auto lift = [&](const Coords& h) {
    Vec n(t.D + 1, 0.0);
    for (std::size_t j = 0; j < m; ++j)
      if (h[j] != 0)
        for (std::size_t i = 0; i < t.D; ++i) n[i] += h[j] * t.Q[j * t.D + i];
    return n;
  };
  Versor V;
  for (std::size_t j = 0; j < m; ++j)
    if (R[j][j] < 0) {
      Coords e(m, 0.0);
      e[j] = 1;
      V.by.push_back(lift(e));
    }
  for (auto it = hs.rbegin(); it != hs.rend(); ++it) V.by.push_back(lift(*it));
  return V;
}

}  // namespace operators
