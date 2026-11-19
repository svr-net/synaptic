// operators/concept.hpp -- one concept's program under one operator, held as the little geometry it is.
//
// The program of the facts of operator v naming concept c (c -v-> o, s -v-> c) has a frame of its own concepts, an axis
// each (e_x: a frame, it means nothing). Its summed mapping is M = a e_c^T + e_c b^T, with a = sum of c's objects' axes
// and b = sum of c's subjects' axes, so its nearest rotation moves only the span of e_c, a and b -- three dimensions at
// most, however many facts the concept has -- and is the identity off it. Its caps' centres lie in that span too (a cap
// is about the mean of its facts' mapped points: c's own, or its subjects', whose parts off the span sum to nothing). So
// every cap test X . S >= 0 is decided there: a point's part in the span is fixed by where it stands -- c itself, one
// of c's objects, one of its subjects -- its part off the span is turned by nothing and meets no cap's centre.
//
// The same program as the frame of axes (build.hpp, programOf) computes, exactly: its rotation from the same small core
// (linalg.hpp, rotationOfFactors), in the span's coordinates instead of the frame's. Held: an orthonormal basis of the
// span (as combinations of e_c, a, b), the rotation's span in it and the rotation there, and two caps -- each object's
// (about c's mapped point) and c's own (about its subjects' mapped points). Nothing else: no fact, no count, no source;
// which concepts are c's objects and subjects is read from the facts the store holds.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "linalg.hpp"

namespace operators {

struct ConceptTurn {
  std::uint32_t c = 0;
  std::vector<std::uint32_t> objects, subjects;   // sorted: c's objects (c among them for c -v-> c), its other subjects
  std::size_t k = 0;                              // the span's dimensions (<= 3)
  double G[3][3] = {};                            // the span's basis g_r = sum_i G[r][i] u_i, u = (e_c, a, b)
  std::size_t v = 0;                              // the rotation's span (<= 3), its basis B (rows, in g coordinates)
  double B[3][3] = {}, R[3][3] = {};              // and the rotation there (rows)
  bool capO = false, capC = false;                // each object's cap; c's own cap
  double mO[3] = {}, cosO = 1, mC[3] = {}, cosC = 1;

  bool isObject(std::uint32_t x) const { return std::binary_search(objects.begin(), objects.end(), x); }
  bool isSubject(std::uint32_t x) const { return std::binary_search(subjects.begin(), subjects.end(), x); }
  bool holds(std::uint32_t x) const { return x == c || isObject(x) || isSubject(x); }
  // x's axis, its part in the span (g coordinates)
  void part(bool isC, bool inO, bool inS, double p[3]) const {
    const double ind[3] = {isC ? 1.0 : 0.0, inO ? 1.0 : 0.0, inS ? 1.0 : 0.0};
    for (std::size_t r = 0; r < 3; ++r) p[r] = r < k ? G[r][0] * ind[0] + G[r][1] * ind[1] + G[r][2] * ind[2] : 0.0;
  }
  // the rotation applied (back: undone) to a part in the span
  void turn(const double p[3], double y[3], bool back = false) const {
    double cv[3] = {}, rv[3] = {};
    for (std::size_t j = 0; j < v; ++j)
      for (std::size_t r = 0; r < k; ++r) cv[j] += B[j][r] * p[r];
    for (std::size_t i = 0; i < v; ++i)
      for (std::size_t j = 0; j < v; ++j) rv[i] += (back ? R[j][i] : R[i][j]) * cv[j];
    for (std::size_t r = 0; r < 3; ++r) y[r] = p[r];
    for (std::size_t j = 0; j < v; ++j)
      for (std::size_t r = 0; r < k; ++r) y[r] += (rv[j] - cv[j]) * B[j][r];
  }
  static bool in(const double y[3], const double m[3], double cosRho) {
    const double slack = 64 * std::numeric_limits<double>::epsilon();
    return y[0] * m[0] + y[1] * m[1] + y[2] * m[2] - cosRho >= -slack;
  }
  // whether x's mapped point lies in o's cap
  bool test(std::uint32_t x, std::uint32_t o) const {
    if (!holds(x)) return false;
    const bool own = o == c;
    if (own ? !capC : !(capO && isObject(o))) return false;
    double p[3], y[3];
    part(x == c, isObject(x), x != c && isSubject(x), p);
    turn(p, y);
    return in(y, own ? mC : mO, own ? cosC : cosO);
  }
  bool hasCap(std::uint32_t o) const { return o == c ? capC : capO && isObject(o); }
  // x's axis mapped by this program (back: by its inverse), as a point over the concept axes: e_x, plus what the rotation
  // moves its part in the span by, written back on the axes the span is made of (e_c, each object, each subject). The
  // same span and rotation the cap tests use, so a point carried through it lands where they say. Empty where the
  // program does not hold x.
  std::vector<std::pair<std::uint32_t, double>> image(std::uint32_t x, bool back = false) const {
    std::vector<std::pair<std::uint32_t, double>> out;
    if (!holds(x)) return out;
    double p[3], y[3], du[3] = {};
    part(x == c, isObject(x), x != c && isSubject(x), p);
    turn(p, y, back);
    for (std::size_t r = 0; r < k; ++r)
      for (int i = 0; i < 3; ++i) du[i] += (y[r] - p[r]) * G[r][i];
    std::map<std::uint32_t, double> m;
    m[x] += 1;
    m[c] += du[0];
    for (std::uint32_t o : objects) m[o] += du[1];
    for (std::uint32_t s : subjects) m[s] += du[2];
    for (const auto& [axis, w] : m)
      if (w != 0) out.push_back({axis, w});
    return out;
  }
  // the concepts into whose caps it carries `start` (sorted)
  std::vector<std::uint32_t> carry(std::uint32_t start) const {
    std::vector<std::uint32_t> out;
    if (!holds(start)) return out;
    double p[3], y[3];
    part(start == c, isObject(start), start != c && isSubject(start), p);
    turn(p, y);
    const bool toO = capO && in(y, mO, cosO), toC = capC && start != c && in(y, mC, cosC);
    if (toO)
      for (std::uint32_t o : objects)
        if (o != start && o != c) out.push_back(o);
    if (toC) out.insert(std::lower_bound(out.begin(), out.end(), c), c);
    return out;
  }
  // the concepts it carries into `target`'s cap (sorted)
  std::vector<std::uint32_t> carriedInto(std::uint32_t target) const {
    std::vector<std::uint32_t> out;
    if (!hasCap(target)) return out;
    std::vector<std::uint32_t> all = objects;
    all.insert(all.end(), subjects.begin(), subjects.end());
    all.push_back(c);
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    int cls[2][2] = {{-1, -1}, {-1, -1}};   // the answer for each (object?, subject?) among concepts other than c
    for (std::uint32_t x : all) {
      if (x == target) continue;
      bool hit;
      if (x == c) hit = test(x, target);
      else {
        int& h = cls[isObject(x)][isSubject(x)];
        if (h < 0) h = test(x, target) ? 1 : 0;
        hit = h == 1;
      }
      if (hit) out.push_back(x);
    }
    return out;
  }
};

// A program written as its numbers: the span's dimensions and basis, the rotation's span and the rotation, the two
// caps -- the operator itself; what it carries into is named beside it (store.hpp).
inline std::string written(const ConceptTurn& t) {
  std::string out;
  char b[40];
  const auto num = [&](double x) { std::snprintf(b, sizeof b, "%.17g", x), out += (out.empty() ? "" : " "), out += b; };
  num(double(t.k));
  for (std::size_t r = 0; r < t.k; ++r)
    for (int i = 0; i < 3; ++i) num(t.G[r][i]);
  num(double(t.v));
  for (std::size_t j = 0; j < t.v; ++j)
    for (std::size_t r = 0; r < t.k; ++r) num(t.B[j][r]);
  for (std::size_t i = 0; i < t.v; ++i)
    for (std::size_t j = 0; j < t.v; ++j) num(t.R[i][j]);
  num(t.capO ? 1 : 0);
  for (int r = 0; r < 3; ++r) num(t.mO[r]);
  num(t.cosO), num(t.capC ? 1 : 0);
  for (int r = 0; r < 3; ++r) num(t.mC[r]);
  num(t.cosC);
  return out;
}
inline bool readInto(ConceptTurn& t, const std::string& text) {
  std::istringstream in(text);
  double x = 0;
  const auto get = [&]() { return bool(in >> x); };
  if (!get()) return false;
  t.k = std::size_t(x);
  for (std::size_t r = 0; r < t.k; ++r)
    for (int i = 0; i < 3; ++i) { if (!get()) return false; t.G[r][i] = x; }
  if (!get()) return false;
  t.v = std::size_t(x);
  for (std::size_t j = 0; j < t.v; ++j)
    for (std::size_t r = 0; r < t.k; ++r) { if (!get()) return false; t.B[j][r] = x; }
  for (std::size_t i = 0; i < t.v; ++i)
    for (std::size_t j = 0; j < t.v; ++j) { if (!get()) return false; t.R[i][j] = x; }
  if (!get()) return false;
  t.capO = x != 0;
  for (int r = 0; r < 3; ++r) { if (!get()) return false; t.mO[r] = x; }
  if (!get()) return false;
  t.cosO = x;
  if (!get()) return false;
  t.capC = x != 0;
  for (int r = 0; r < 3; ++r) { if (!get()) return false; t.mC[r] = x; }
  if (!get()) return false;
  t.cosC = x;
  return t.k <= 3 && t.v <= 3;
}

// Compile the program of operator facts `fs` (each naming c) at c.
inline ConceptTurn compileConcept(const std::vector<std::pair<std::uint32_t, std::uint32_t>>& fs, std::uint32_t c) {
  ConceptTurn t;
  t.c = c;
  for (const auto& [s, o] : fs) {
    if (s == c) t.objects.push_back(o);
    else t.subjects.push_back(s);
  }
  for (auto* l : {&t.objects, &t.subjects}) std::sort(l->begin(), l->end()), l->erase(std::unique(l->begin(), l->end()), l->end());
  const bool cInO = t.isObject(c);
  std::size_t inBoth = 0;
  for (std::uint32_t x : t.subjects) inBoth += t.isObject(x) ? 1 : 0;
  // the inner products of u = (e_c, a, b): which axes they share
  const double gram[3][3] = {{1, cInO ? 1.0 : 0.0, 0},
                             {cInO ? 1.0 : 0.0, double(t.objects.size()), double(inBoth)},
                             {0, double(inBoth), double(t.subjects.size())}};
  const bool use[3] = {true, !t.objects.empty(), !t.subjects.empty()};
  const auto ip = [&](const double x[3], const double y[3]) {
    double d = 0;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) d += x[i] * gram[i][j] * y[j];
    return d;
  };
  for (int i = 0; i < 3; ++i) {   // Gram-Schmidt in those inner products, twice over
    if (!use[i]) continue;
    double w[3] = {}, u[3] = {};
    w[i] = u[i] = 1;
    for (int pass = 0; pass < 2; ++pass)
      for (std::size_t r = 0; r < t.k; ++r) {
        const double d = ip(w, t.G[r]);
        for (int j = 0; j < 3; ++j) w[j] -= d * t.G[r][j];
      }
    const double n = ip(w, w);
    if (n <= 1e-20 * ip(u, u)) continue;
    for (int j = 0; j < 3; ++j) t.G[t.k][j] = w[j] / std::sqrt(n);
    ++t.k;
  }
  const auto coord = [&](int i) {   // u_i in g coordinates
    linalg::Vector x(t.k, 0.0);
    double u[3] = {};
    u[i] = 1;
    for (std::size_t r = 0; r < t.k; ++r) x[r] = ip(u, t.G[r]);
    return x;
  };
  std::vector<linalg::Vector> X, Y;
  if (use[1]) X.push_back(coord(1)), Y.push_back(coord(0));
  if (use[2]) X.push_back(coord(0)), Y.push_back(coord(2));
  const linalg::SpanRotation sr = linalg::rotationOfFactors(X, Y, t.k);
  t.v = sr.basis.size();
  for (std::size_t j = 0; j < t.v; ++j)
    for (std::size_t r = 0; r < t.k; ++r) t.B[j][r] = sr.basis[j][r], t.R[j][r] = 0;
  for (std::size_t i = 0; i < t.v; ++i)
    for (std::size_t j = 0; j < t.v; ++j) t.R[i][j] = sr.R[i][j];
  // the caps: about the mean of their facts' mapped points, as wide as the farthest (operator.hpp, capAround)
  const auto image = [&](bool isC, bool inO, bool inS, double y[3]) {
    double p[3];
    t.part(isC, inO, inS, p);
    t.turn(p, y);
  };
  const auto chord = [](const double y[3], const double m[3]) {   // angle(y, m) for y, m unit, as angle() takes it
    double d = 0;
    for (int r = 0; r < 3; ++r) d += y[r] * m[r];
    return 2 * std::asin(std::min(1.0, std::sqrt(std::max(0.0, 2 - 2 * d)) / 2));
  };
  double yc[3];
  image(true, cInO, false, yc);
  bool otherObject = false;
  for (std::uint32_t o : t.objects) otherObject = otherObject || o != c;
  if (otherObject) {   // each object's cap: about c's mapped point, of no width
    t.capO = true;
    for (int r = 0; r < 3; ++r) t.mO[r] = yc[r];
    t.cosO = std::cos(chord(yc, t.mO));
  }
  if (!t.subjects.empty() || cInO) {   // c's own: about its subjects' mapped points (and its own, for c -v-> c)
    t.capC = true;
    double sum[3] = {}, yb[3], b[3];
    for (int r = 0; r < 3; ++r) b[r] = 0;
    if (use[2]) {   // b mapped: the subjects' mapped points summed
      const linalg::Vector cb = coord(2);
      for (std::size_t r = 0; r < t.k; ++r) b[r] = cb[r];
      t.turn(b, yb);
      for (int r = 0; r < 3; ++r) sum[r] += yb[r];
    }
    if (cInO)
      for (int r = 0; r < 3; ++r) sum[r] += yc[r];
    const double l = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
    for (int r = 0; r < 3; ++r) t.mC[r] = sum[r] / l;
    double rho = 0, y[3];
    if (cInO) rho = std::max(rho, chord(yc, t.mC));
    for (int o = 0; o < 2; ++o) {   // the subjects, as each kind stands: one of c's objects as well, or not
      bool present = false;
      for (std::uint32_t x : t.subjects) present = present || t.isObject(x) == bool(o);
      if (!present) continue;
      image(false, bool(o), true, y);
      // its part in the span; the rest (off it, untouched) meets no centre
      double d = 0;
      for (int r = 0; r < 3; ++r) d += y[r] * t.mC[r];
      rho = std::max(rho, 2 * std::asin(std::min(1.0, std::sqrt(std::max(0.0, 2 - 2 * d)) / 2)));
    }
    t.cosC = std::cos(rho);
  }
  return t;
}

}  // namespace operators
