// operators/common/fast.hpp -- the programs on compute's fused kernels (kernels_cga.hpp): a batch of points carried by
// a program, and every cap test of the batch, in a few passes over whole rows.
//
// A program's reflections all lie in the span of its facts' points, so its versor is, exactly, a rotation of that span
// (the product of its reflections there) and the identity elsewhere. Packed once, as floats: the span's basis Q (rows,
// padded to sixteen coordinates), the rotation R, and its caps' centres. Then a batch X of points is carried as
// Y = X + (C R^T - C) Q with C = X Q^T: one innersTile (every point against the basis), a small m x m turn, one addComb
// (the change lifted back); and every cap test of Y is one more innersTile (every carried point against every centre).
//
// A float's sum of D products is within D epsilon of the exact one (kernels::slack): a cap test the floats leave within
// a margin of the cap's edge is taken again exactly, with the program's reflections in doubles (operator.hpp), so what
// the fast path decides is what the exact one decides.
#pragma once

#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <memory>
#include <vector>

#include "kernels_cga.hpp"
#include "operator.hpp"

namespace operators::fast {

namespace k = compute::kernels;

inline std::size_t padded(std::size_t D) { return (D + 15) / 16 * 16; }

// A space's points, packed: their unit directions, a row of padded(D) floats each.
struct Points {
  std::size_t D = 0, W = 0;
  std::vector<float> rows;
  explicit Points(const Space& s) : D(s.D), W(padded(s.D)), rows(s.points.size() * W, 0.0f) {
    for (std::size_t i = 0; i < s.points.size(); ++i) {
      const Vec x = cga::said(s.points[i]);
      for (std::size_t j = 0; j < D; ++j) rows[i * W + j] = float(x[j]);
    }
  }
};

// A program, packed.
struct Packed {
  std::size_t D = 0, W = 0, m = 0;
  std::vector<float> Q, R;        // m rows of W; m x m (row-major)
  std::vector<float> centres;     // a cap's unit centre, a row of W each, in the program's caps' order
  std::vector<double> cosRho;     // each cap's cos(radius)
  std::vector<float> margin;      // within this of an edge, a test is taken again exactly
  std::vector<float> points;      // the program's own points, a row of W each, in its points' order
};

// The program's own points, packed as rows.
inline void packPoints(Packed& f, const OperatorProgram& p) {
  f.points.assign(p.points.size() * f.W, 0.0f);
  for (std::size_t i = 0; i < p.points.size(); ++i) {
    const Vec x = cga::said(p.points[i].second);
    for (std::size_t j = 0; j < f.D; ++j) f.points[i * f.W + j] = float(x[j]);
  }
}

inline Packed packOwn(const OperatorProgram& p);
inline Packed pack(const OperatorProgram& p, std::size_t D) {
  if (p.m > 0) return packOwn(p);
  Packed f;
  f.D = D, f.W = padded(D);
  // the span of the reflections: an orthonormal basis (Gram-Schmidt in doubles)
  std::vector<std::vector<double>> Q;
  for (const Vec& n : p.versor.by) {
    std::vector<double> v(n.begin(), n.begin() + std::ptrdiff_t(D));
    for (int pass = 0; pass < 2; ++pass)
      for (const auto& q : Q) {
        double d = 0;
        for (std::size_t i = 0; i < D; ++i) d += v[i] * q[i];
        for (std::size_t i = 0; i < D; ++i) v[i] -= d * q[i];
      }
    double l = 0;
    for (double a : v) l += a * a;
    if (l < 1e-20) continue;
    l = std::sqrt(l);
    for (double& a : v) a /= l;
    Q.push_back(std::move(v));
  }
  f.m = Q.size();
  // the rotation there: the reflections in turn, the first acting first (R = H_last ... H_first)
  std::vector<std::vector<double>> R(f.m, std::vector<double>(f.m, 0.0));
  for (std::size_t i = 0; i < f.m; ++i) R[i][i] = 1;
  for (const Vec& n : p.versor.by) {
    std::vector<double> c(f.m, 0.0);
    double cc = 0;
    for (std::size_t j = 0; j < f.m; ++j) {
      for (std::size_t i = 0; i < D; ++i) c[j] += Q[j][i] * n[i];
      cc += c[j] * c[j];
    }
    if (cc == 0) continue;
    for (std::size_t col = 0; col < f.m; ++col) {
      double d = 0;
      for (std::size_t r = 0; r < f.m; ++r) d += c[r] * R[r][col];
      for (std::size_t r = 0; r < f.m; ++r) R[r][col] -= 2 * d / cc * c[r];
    }
  }
  f.Q.assign(f.m * f.W, 0.0f), f.R.assign(f.m * f.m, 0.0f);
  for (std::size_t j = 0; j < f.m; ++j)
    for (std::size_t i = 0; i < D; ++i) f.Q[j * f.W + i] = float(Q[j][i]);
  for (std::size_t r = 0; r < f.m; ++r)
    for (std::size_t c = 0; c < f.m; ++c) f.R[r * f.m + c] = float(R[r][c]);
  // the caps: centre and cos(radius) (a cap S = c + cos(rho) e, its centre of unit length)
  for (const auto& [c, S] : p.caps) {
    double l = 0;
    for (std::size_t i = 0; i < D; ++i) l += S[i] * S[i];
    l = std::sqrt(l);
    std::vector<float> row(f.W, 0.0f);
    for (std::size_t i = 0; i < D; ++i) row[i] = float(S[i] / l);
    f.centres.insert(f.centres.end(), row.begin(), row.end());
    f.cosRho.push_back(S[D] / l);
  }
  // the floats' error: the carry (two passes of m rows) and the test (one of D), each within D epsilon a pass
  const float e = k::slack(int(f.W));
  f.margin.assign(p.caps.size(), 4 * e * float(1 + f.m));
  packPoints(f, p);
  return f;
}

// A program packed from the turn the factory settled (turn.hpp: Q column-major D x m, R column-major m x m) -- the same
// rotation as its reflections, with no basis to rebuild.
template <class TurnT>
inline Packed packTurn(const TurnT& t, const OperatorProgram& p, std::size_t D) {
  Packed f;
  f.D = D, f.W = padded(D), f.m = t.m;
  f.Q.assign(f.m * f.W, 0.0f), f.R.assign(f.m * f.m, 0.0f);
  for (std::size_t j = 0; j < f.m; ++j)
    for (std::size_t i = 0; i < D; ++i) f.Q[j * f.W + i] = float(t.Q[j * D + i]);
  for (std::size_t a = 0; a < f.m; ++a)
    for (std::size_t b = 0; b < f.m; ++b) f.R[a * f.m + b] = float(t.R[b * f.m + a]);
  for (const auto& [c, S] : p.caps) {
    double l = 0;
    for (std::size_t i = 0; i < D; ++i) l += S[i] * S[i];
    l = std::sqrt(l);
    std::vector<float> row(f.W, 0.0f);
    for (std::size_t i = 0; i < D; ++i) row[i] = float(S[i] / l);
    f.centres.insert(f.centres.end(), row.begin(), row.end());
    f.cosRho.push_back(S[D] / l);
  }
  f.margin.assign(p.caps.size(), 4 * k::slack(int(f.W)) * float(1 + f.m));
  packPoints(f, p);
  return f;
}

// The packed form on disk, beside its program (programs/<n>.fast).
inline void save(const Packed& f, const std::string& path) {
  std::ofstream o(path, std::ios::binary);
  const std::uint64_t h[4] = {f.D, f.W, f.m, f.cosRho.size()};
  o.write(reinterpret_cast<const char*>(h), sizeof h);
  o.write(reinterpret_cast<const char*>(f.Q.data()), std::streamsize(f.Q.size() * 4));
  o.write(reinterpret_cast<const char*>(f.R.data()), std::streamsize(f.R.size() * 4));
  o.write(reinterpret_cast<const char*>(f.centres.data()), std::streamsize(f.centres.size() * 4));
  o.write(reinterpret_cast<const char*>(f.cosRho.data()), std::streamsize(f.cosRho.size() * 8));
  o.write(reinterpret_cast<const char*>(f.margin.data()), std::streamsize(f.margin.size() * 4));
  const std::uint64_t n = f.points.size();
  o.write(reinterpret_cast<const char*>(&n), 8);
  o.write(reinterpret_cast<const char*>(f.points.data()), std::streamsize(f.points.size() * 4));
}
inline bool load(Packed& f, const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::uint64_t h[4];
  if (!in.read(reinterpret_cast<char*>(h), sizeof h)) return false;
  f.D = h[0], f.W = h[1], f.m = h[2];
  f.Q.resize(f.m * f.W), f.R.resize(f.m * f.m), f.centres.resize(h[3] * f.W), f.cosRho.resize(h[3]), f.margin.resize(h[3]);
  in.read(reinterpret_cast<char*>(f.Q.data()), std::streamsize(f.Q.size() * 4));
  in.read(reinterpret_cast<char*>(f.R.data()), std::streamsize(f.R.size() * 4));
  in.read(reinterpret_cast<char*>(f.centres.data()), std::streamsize(f.centres.size() * 4));
  in.read(reinterpret_cast<char*>(f.cosRho.data()), std::streamsize(f.cosRho.size() * 8));
  in.read(reinterpret_cast<char*>(f.margin.data()), std::streamsize(f.margin.size() * 4));
  std::uint64_t n = 0;
  in.read(reinterpret_cast<char*>(&n), 8);
  f.points.resize(n);
  in.read(reinterpret_cast<char*>(f.points.data()), std::streamsize(n * 4));
  return bool(in);
}

// A program packed from its own turn (OperatorProgram::Q, R): nothing to rebuild.
inline Packed packOwn(const OperatorProgram& p) {
  Packed f;
  f.D = p.D, f.W = padded(p.D), f.m = p.m;
  f.Q.assign(f.m * f.W, 0.0f), f.R.assign(f.m * f.m, 0.0f);
  for (std::size_t j = 0; j < f.m; ++j)
    for (std::size_t i = 0; i < p.D; ++i) f.Q[j * f.W + i] = float(p.Q[j * p.D + i]);
  for (std::size_t a = 0; a < f.m; ++a)
    for (std::size_t b = 0; b < f.m; ++b) f.R[a * f.m + b] = float(p.R[b * f.m + a]);
  for (const auto& [c, S] : p.caps) {
    double l = 0;
    for (std::size_t i = 0; i < p.D; ++i) l += S[i] * S[i];
    l = std::sqrt(l);
    std::vector<float> row(f.W, 0.0f);
    for (std::size_t i = 0; i < p.D; ++i) row[i] = float(S[i] / l);
    f.centres.insert(f.centres.end(), row.begin(), row.end());
    f.cosRho.push_back(S[p.D] / l);
  }
  f.margin.assign(p.caps.size(), 4 * k::slack(int(f.W)) * float(1 + f.m));
  packPoints(f, p);
  return f;
}

// Points (rows of W floats) carried by the packed program: Y = X + (C R^T - C) Q, C = X Q^T.
inline std::vector<float> carryRows(const Packed& f, const float* X, std::size_t n) {
  std::vector<float> Y(n * f.W);
  if (f.m == 0) {
    std::copy(X, X + n * f.W, Y.begin());
    return Y;
  }
  std::vector<float> C(n * f.m), U(n * f.m, 0.0f);
  k::innersTile(X, n, f.Q.data(), f.m, int(f.W), C.data());   // C[j][a] = x_j . q_a
  for (std::size_t j = 0; j < n; ++j)
    for (std::size_t a = 0; a < f.m; ++a) {
      float v = -C[j * f.m + a];
      for (std::size_t b = 0; b < f.m; ++b) v += f.R[a * f.m + b] * C[j * f.m + b];
      U[j * f.m + a] = v;
    }
  k::addComb(X, U.data(), f.Q.data(), n, f.m, int(f.W), Y.data());
  return Y;
}

// What carry() finds for each start: the caps (under this program) its carried point lies in -- the floats first, a
// test near an edge again exactly. A start the program's facts never name is in no cap.
inline std::vector<std::vector<std::uint32_t>> carryMany(const OperatorProgram& p, const Packed& f, const std::vector<std::uint32_t>& starts) {
  std::vector<std::vector<std::uint32_t>> out(starts.size());
  if (p.caps.empty() || starts.empty()) return out;
  std::vector<std::size_t> which, row;   // the starts in this program's frame, and their rows
  for (std::size_t j = 0; j < starts.size(); ++j) {
    const auto it = std::lower_bound(p.points.begin(), p.points.end(), starts[j], [](const auto& x, std::uint32_t k) { return x.first < k; });
    if (it != p.points.end() && it->first == starts[j]) which.push_back(j), row.push_back(std::size_t(it - p.points.begin()));
  }
  if (which.empty()) return out;
  std::vector<float> X(which.size() * f.W);
  for (std::size_t j = 0; j < which.size(); ++j) std::copy(&f.points[row[j] * f.W], &f.points[row[j] * f.W] + f.W, &X[j * f.W]);
  const std::vector<float> Y = carryRows(f, X.data(), which.size());
  std::vector<float> dots(which.size() * p.caps.size());
  k::innersTile(Y.data(), which.size(), f.centres.data(), p.caps.size(), int(f.W), dots.data());
  for (std::size_t j = 0; j < which.size(); ++j) {
    Vec exact;   // the exact carried point, made only where a test is close
    for (std::size_t c = 0; c < p.caps.size(); ++c) {
      if (p.caps[c].first == starts[which[j]]) continue;
      const double v = double(dots[j * p.caps.size() + c]) - f.cosRho[c];
      bool in = v >= 0;
      if (std::fabs(v) <= f.margin[c]) {
        if (exact.empty()) exact = p.act(p.points[row[j]].second);
        in = cga::inside(exact, p.caps[c].second);
      }
      if (in) out[which[j]].push_back(p.caps[c].first);
    }
  }
  return out;
}

// What carriedInto() finds: every concept of the program's frame it carries into `target`'s cap -- that cap carried
// back (one vector, exactly), then the program's points against it in one pass, a point near its edge again exactly.
inline std::vector<std::uint32_t> carriedIntoFast(const OperatorProgram& p, const Packed& f, std::uint32_t target) {
  const Vec* S = p.capOf(target);
  if (!S) return {};
  const Vec back = p.act(*S, true);
  double l = 0;
  for (std::size_t i = 0; i < f.D; ++i) l += back[i] * back[i];
  l = std::sqrt(l);
  std::vector<float> centre(f.W, 0.0f);
  for (std::size_t i = 0; i < f.D; ++i) centre[i] = float(back[i] / l);
  const double cosRho = back[f.D] / l;
  const std::size_t n = p.points.size();
  std::vector<float> dots(n);
  k::innersTile(centre.data(), 1, f.points.data(), n, int(f.W), dots.data());
  const float margin = 4 * k::slack(int(f.W));
  std::vector<std::uint32_t> out;
  for (std::size_t i = 0; i < n; ++i) {
    if (p.points[i].first == target) continue;
    const double v = double(dots[i]) - cosRho;
    const bool in = std::fabs(v) <= margin ? cga::inside(p.points[i].second, back) : v >= 0;
    if (in) out.push_back(p.points[i].first);
  }
  return out;
}

}  // namespace operators::fast
