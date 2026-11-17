// operators/common/linalg.hpp -- the two factorisations the operators need, in plain C++ (no LAPACK, so the one static
// engine binary needs nothing more):
//
//   orthonormalBasis(cols)  an orthonormal basis of the span of some vectors, and each vector's coordinates in it
//                           (modified Gram-Schmidt, twice over for exactness)
//   nearestRotation(M)      the rotation nearest a square matrix -- its polar factor U W^T, from M = U S W^T --
//                           by the one-sided Jacobi method: plane rotations of M's columns until every pair is
//                           orthogonal to the last bit a double holds (a fixed point, not a count of sweeps)
//
// Exact linear algebra on the facts' own numbers: nothing is learned, sampled or tuned.
#pragma once

#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

#include "parallel.hpp"

namespace operators::linalg {

using Vector = std::vector<double>;
using Rows = std::vector<Vector>;   // a matrix as its rows

// An orthonormal basis Q (rows) of the span of `vs`; a vector adds a direction only where it leaves the span by more
// than the precision its own length allows.
inline Rows orthonormalBasis(const std::vector<Vector>& vs) {
  Rows Q;
  for (const Vector& x : vs) {
    Vector v = x;
    double len = 0;
    for (double a : x) len += a * a;
    for (int pass = 0; pass < 2; ++pass)
      for (const Vector& q : Q) {
        double d = 0;
        for (std::size_t i = 0; i < v.size(); ++i) d += v[i] * q[i];
        for (std::size_t i = 0; i < v.size(); ++i) v[i] -= d * q[i];
      }
    double n = 0;
    for (double a : v) n += a * a;
    if (n <= 1e-20 * len || Q.size() >= x.size()) continue;
    n = std::sqrt(n);
    for (double& a : v) a /= n;
    Q.push_back(std::move(v));
  }
  return Q;
}

// The rotation nearest M (m x m, rows): with M = U S W^T, U W^T. One-sided Jacobi on the columns of A = M: rotate
// column pairs (p, q) until A^T A is diagonal, accumulating the rotations in W; then A = U S, so U = A S^-1 (a column
// of zero length -- M short of full rank -- completed to an orthonormal set), and U W^T is the polar factor.
inline Rows nearestRotation(const Rows& M) {
  const std::size_t m = M.size();
  if (m == 0) return {};
  // columns of A, and W (columns), as column-major vectors
  std::vector<Vector> A(m, Vector(m)), W(m, Vector(m, 0.0));
  for (std::size_t r = 0; r < m; ++r)
    for (std::size_t c = 0; c < m; ++c) A[c][r] = M[r][c];
  for (std::size_t c = 0; c < m; ++c) W[c][c] = 1;
  const double eps = std::numeric_limits<double>::epsilon();
  for (bool rotated = true; rotated;) {   // until no pair of columns needs turning: a fixed point
    rotated = false;
    for (std::size_t p = 0; p + 1 < m; ++p)
      for (std::size_t q = p + 1; q < m; ++q) {
        double a = 0, b = 0, g = 0;
        for (std::size_t i = 0; i < m; ++i) a += A[p][i] * A[p][i], b += A[q][i] * A[q][i], g += A[p][i] * A[q][i];
        if (std::fabs(g) <= eps * std::sqrt(a * b) || g == 0) continue;
        rotated = true;
        const double zeta = (b - a) / (2 * g);
        const double t = (zeta >= 0 ? 1.0 : -1.0) / (std::fabs(zeta) + std::sqrt(1 + zeta * zeta));
        const double c = 1 / std::sqrt(1 + t * t), s = c * t;
        for (std::size_t i = 0; i < m; ++i) {
          const double x = A[p][i], y = A[q][i];
          A[p][i] = c * x - s * y, A[q][i] = s * x + c * y;
          const double u = W[p][i], v = W[q][i];
          W[p][i] = c * u - s * v, W[q][i] = s * u + c * v;
        }
      }
  }
  // U's columns: A's normalised; those of no length completed to an orthonormal set (Gram-Schmidt against the rest)
  double largest = 0;
  for (const Vector& col : A) {
    double n = 0;
    for (double x : col) n += x * x;
    largest = std::max(largest, std::sqrt(n));
  }
  std::vector<Vector> U(m);
  std::vector<char> have(m, 0);
  for (std::size_t c = 0; c < m; ++c) {
    double n = 0;
    for (double x : A[c]) n += x * x;
    n = std::sqrt(n);
    if (n > largest * double(m) * eps) {
      U[c] = A[c];
      for (double& x : U[c]) x /= n;
      have[c] = 1;
    }
  }
  for (std::size_t c = 0; c < m; ++c) {
    if (have[c]) continue;
    for (std::size_t e = 0; e < m && !have[c]; ++e) {   // the axes in turn, each off the columns made so far
      Vector v(m, 0.0);
      v[e] = 1;
      for (int pass = 0; pass < 2; ++pass)
        for (std::size_t k = 0; k < m; ++k)
          if (have[k]) {
            double d = 0;
            for (std::size_t i = 0; i < m; ++i) d += v[i] * U[k][i];
            for (std::size_t i = 0; i < m; ++i) v[i] -= d * U[k][i];
          }
      double n = 0;
      for (double x : v) n += x * x;
      if (n < 1e-12) continue;
      n = std::sqrt(n);
      for (double& x : v) x /= n;
      U[c] = std::move(v), have[c] = 1;
    }
    if (!have[c]) throw std::runtime_error("nearestRotation: no completion");
  }
  // R = U W^T: R[r][c] = sum_k U_k[r] W_k[c]
  Rows R(m, Vector(m, 0.0));
  for (std::size_t k = 0; k < m; ++k)
    for (std::size_t r = 0; r < m; ++r)
      if (U[k][r] != 0)
        for (std::size_t c = 0; c < m; ++c) R[r][c] += U[k][r] * W[k][c];
  return R;
}

// ---- the polar factor from the facts themselves
//
// With M = sum_f o_f s_f^T = O S^T (S, O: the facts' subject and object coordinates, a column each, m long), only the
// facts' spans matter: S = Qs Rs, O = Qo Ro (orthonormal bases from the columns, and each column's coordinates in them),
// so M = Qo (Ro Rs^T) Qs^T and its polar factor is Qo U W^T Qs^T from the small core B = Ro Rs^T = U S W^T -- at most
// facts x facts, however wide the span -- completed to a rotation of the whole span (the directions no fact fixes
// paired in turn, the identity's way). The same rotation as nearestRotation(M) on every fact; it differs only where the
// facts leave the choice free.

// One-sided Jacobi on the columns of A (n columns of length r, column-major), returning W (n x n) with A W = U S: the
// columns turned in pairs until each pair is orthogonal to the precision a double holds. Pairs are taken in rounds of
// disjoint pairs (a round-robin tournament), each round's pairs on every core at once; the columns' squared lengths
// are carried along rather than summed again.
inline std::vector<Vector> jacobi(std::vector<Vector>& A) {
  const std::size_t n = A.size();
  std::vector<Vector> W(n, Vector(n, 0.0));
  for (std::size_t c = 0; c < n; ++c) W[c][c] = 1;
  if (n < 2) return W;
  std::vector<double> len(n, 0.0);
  for (std::size_t c = 0; c < n; ++c)
    for (double x : A[c]) len[c] += x * x;
  const double eps = std::numeric_limits<double>::epsilon();
  const std::size_t players = n + (n & 1);   // a bye when odd
  std::vector<std::size_t> seat(players);
  for (std::size_t i = 0; i < players; ++i) seat[i] = i;
  const auto turnPair = [&](std::size_t p, std::size_t q) -> bool {
    Vector &x = A[p], &y = A[q];
    double g = 0;
    for (std::size_t i = 0; i < x.size(); ++i) g += x[i] * y[i];
    if (g == 0 || std::fabs(g) <= eps * std::sqrt(len[p] * len[q])) return false;
    const double zeta = (len[q] - len[p]) / (2 * g);
    const double t = (zeta >= 0 ? 1.0 : -1.0) / (std::fabs(zeta) + std::sqrt(1 + zeta * zeta));
    const double c = 1 / std::sqrt(1 + t * t), s = c * t;
    for (std::size_t i = 0; i < x.size(); ++i) {
      const double u = x[i], v = y[i];
      x[i] = c * u - s * v, y[i] = s * u + c * v;
    }
    Vector &wp = W[p], &wq = W[q];
    for (std::size_t i = 0; i < n; ++i) {
      const double u = wp[i], v = wq[i];
      wp[i] = c * u - s * v, wq[i] = s * u + c * v;
    }
    len[p] -= t * g, len[q] += t * g;
    return true;
  };
  for (bool rotated = true; rotated;) {   // sweeps until no pair needs turning: a fixed point
    rotated = false;
    for (std::size_t round = 0; round + 1 < players; ++round) {
      std::vector<std::pair<std::size_t, std::size_t>> pairs;
      for (std::size_t i = 0; i < players / 2; ++i) {
        const std::size_t a = seat[i], b = seat[players - 1 - i];
        if (a < n && b < n) pairs.push_back({std::min(a, b), std::max(a, b)});
      }
      std::vector<char> did(pairs.size(), 0);
      const std::size_t work = pairs.size() * (A[0].size() + n);
      if (work > 200000) compute::lanes(pairs.size(), [&](std::size_t k) { did[k] = turnPair(pairs[k].first, pairs[k].second); });
      else
        for (std::size_t k = 0; k < pairs.size(); ++k) did[k] = turnPair(pairs[k].first, pairs[k].second);
      for (char d : did) rotated = rotated || d;
      // the tournament's next round: the first seat stays, the rest turn by one
      const std::size_t last = seat[players - 1];
      for (std::size_t i = players - 1; i > 1; --i) seat[i] = seat[i - 1];
      seat[1] = last;
    }
    for (std::size_t c = 0; c < n; ++c) {   // lengths afresh between sweeps, so carried rounding cannot build up
      len[c] = 0;
      for (double x : A[c]) len[c] += x * x;
    }
  }
  return W;
}

// The coordinates of vectors (each m long) in an orthonormal basis Q (rows): one column each.
inline std::vector<Vector> coordinates(const Rows& Q, const std::vector<Vector>& vs) {
  std::vector<Vector> out(vs.size(), Vector(Q.size(), 0.0));
  for (std::size_t j = 0; j < vs.size(); ++j)
    for (std::size_t r = 0; r < Q.size(); ++r) {
      double d = 0;
      for (std::size_t i = 0; i < vs[j].size(); ++i) d += Q[r][i] * vs[j][i];
      out[j][r] = d;
    }
  return out;
}

// The rotation (m x m, rows) nearest M = sum_f o_f s_f^T, from the facts' coordinates (each m long).
inline Rows nearestRotationOfFacts(const std::vector<Vector>& S, const std::vector<Vector>& O, std::size_t m) {
  const Rows Qs = orthonormalBasis(S), Qo = orthonormalBasis(O);
  const std::vector<Vector> Rs = coordinates(Qs, S), Ro = coordinates(Qo, O);   // a column a fact
  const std::size_t rs = Qs.size(), ro = Qo.size(), k = S.size();
  // the core B = Ro Rs^T (ro x rs); Jacobi on its columns, or on B^T's where that has fewer
  const bool flip = rs > ro;
  const std::size_t rows = flip ? rs : ro, cols = flip ? ro : rs;
  std::vector<Vector> A(cols, Vector(rows, 0.0));   // columns of B (or of B^T)
  for (std::size_t f = 0; f < k; ++f)
    for (std::size_t c = 0; c < cols; ++c) {
      const double w = flip ? Ro[f][c] : Rs[f][c];
      if (w == 0) continue;
      for (std::size_t r = 0; r < rows; ++r) A[c][r] += (flip ? Rs[f][r] : Ro[f][r]) * w;
    }
  const std::vector<Vector> W = jacobi(A);   // A W = U S
  double largest = 0;
  for (const Vector& col : A) {
    double n = 0;
    for (double x : col) n += x * x;
    largest = std::max(largest, std::sqrt(n));
  }
  // the pairs u_i -> v_i the facts fix: for B (no flip) U's columns in Qo's span to W's in Qs's; flipped, the other way
  std::vector<Vector> from, to;   // from: in the subjects' span (m long); to: in the objects'
  const double eps = std::numeric_limits<double>::epsilon();
  for (std::size_t c = 0; c < cols; ++c) {
    double n = 0;
    for (double x : A[c]) n += x * x;
    n = std::sqrt(n);
    if (n <= largest * double(std::max<std::size_t>(cols, 1)) * eps * 16 || n == 0) continue;
    Vector u(m, 0.0), w(m, 0.0);   // A[c]/n lifted by its basis, W[c] lifted by the other
    const Rows& QU = flip ? Qs : Qo;
    const Rows& QW = flip ? Qo : Qs;
    for (std::size_t r = 0; r < rows; ++r)
      for (std::size_t i = 0; i < m; ++i) u[i] += QU[r][i] * A[c][r] / n;
    for (std::size_t r = 0; r < cols; ++r)
      for (std::size_t i = 0; i < m; ++i) w[i] += QW[r][i] * W[c][r];
    if (flip) from.push_back(u), to.push_back(w);   // B^T = W S U^T: polar(B) = W U^T maps u (subjects) to w (objects)
    else from.push_back(w), to.push_back(u);        // B = U S W^T: polar(B) = U W^T maps w (subjects) to u (objects)
  }
  // completed: the remaining directions of the span, on either side, paired in turn (the axes off what is fixed)
  const auto complete = [&](std::vector<Vector> base) {
    std::vector<Vector> extra;
    for (std::size_t e = 0; e < m && base.size() < m; ++e) {
      Vector v(m, 0.0);
      v[e] = 1;
      for (int pass = 0; pass < 2; ++pass)
        for (const Vector& b : base) {
          double d = 0;
          for (std::size_t i = 0; i < m; ++i) d += v[i] * b[i];
          for (std::size_t i = 0; i < m; ++i) v[i] -= d * b[i];
        }
      double n = 0;
      for (double x : v) n += x * x;
      if (n < 1e-12) continue;
      n = std::sqrt(n);
      for (double& x : v) x /= n;
      base.push_back(v), extra.push_back(v);
    }
    return extra;
  };
  const std::vector<Vector> fromRest = complete(from), toRest = complete(to);
  Rows R(m, Vector(m, 0.0));   // R = sum to_i from_i^T
  const auto add = [&](const Vector& t, const Vector& f) {
    for (std::size_t r = 0; r < m; ++r)
      if (t[r] != 0)
        for (std::size_t c = 0; c < m; ++c) R[r][c] += t[r] * f[c];
  };
  for (std::size_t i = 0; i < from.size(); ++i) add(to[i], from[i]);
  for (std::size_t i = 0; i < fromRest.size() && i < toRest.size(); ++i) add(toRest[i], fromRest[i]);
  return R;
}

}  // namespace operators::linalg
