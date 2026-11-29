// settle_n -- the golden store's facts settled in S^n (anchored: each point the blend of its frame point and where its
// facts put it; each verb the rotation nearest the sum of its facts' rotations), for one n: does it converge, how far
// apart are the points, and how selective is the cap test (what a verb carries a subject into that no text said).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <unordered_map>
#include "qecga/live.hpp"
#include "qecga/sphere.hpp"
using namespace qecga; using namespace qecga::live;
using Mat = std::vector<double>;
static std::size_t D;
static Mat eye() { Mat I(D * D, 0); for (std::size_t i = 0; i < D; ++i) I[i * D + i] = 1; return I; }
static Mat mul(const Mat& A, const Mat& B) { Mat C(D * D, 0); for (std::size_t i = 0; i < D; ++i) for (std::size_t k = 0; k < D; ++k) { const double a = A[i * D + k]; if (a == 0) continue; for (std::size_t j = 0; j < D; ++j) C[i * D + j] += a * B[k * D + j]; } return C; }
static Mat tr(const Mat& A) { Mat T(D * D); for (std::size_t i = 0; i < D; ++i) for (std::size_t j = 0; j < D; ++j) T[j * D + i] = A[i * D + j]; return T; }
static void apply(const Mat& A, const double* x, double* y) { for (std::size_t i = 0; i < D; ++i) { double s = 0; for (std::size_t j = 0; j < D; ++j) s += A[i * D + j] * x[j]; y[i] = s; } }
static void applyT(const Mat& A, const double* x, double* y) { for (std::size_t i = 0; i < D; ++i) y[i] = 0; for (std::size_t j = 0; j < D; ++j) for (std::size_t i = 0; i < D; ++i) y[i] += A[j * D + i] * x[j]; }
// the rotation carrying a to b in their plane, added into A
static void addRot(Mat& A, const double* a, const double* b) {
  double c = 0; for (std::size_t i = 0; i < D; ++i) c += a[i] * b[i]; c = std::max(-1.0, std::min(1.0, c));
  std::vector<double> w(D); double n = 0; for (std::size_t i = 0; i < D; ++i) w[i] = b[i] - c * a[i], n += w[i] * w[i]; n = std::sqrt(n);
  for (std::size_t i = 0; i < D; ++i) A[i * D + i] += 1;
  if (n < 1e-12) return;
  for (double& x : w) x /= n;
  const double s = std::sin(std::acos(c)), cm = c - 1;
  for (std::size_t i = 0; i < D; ++i) for (std::size_t j = 0; j < D; ++j) A[i * D + j] += s * (w[i] * a[j] - a[i] * w[j]) + cm * (a[i] * a[j] + w[i] * w[j]);
}
// the rotation nearest A (its polar factor, by Newton-Schulz), its determinant kept +1
static Mat nearest(Mat A) {
  double f = 0; for (double x : A) f += x * x; f = std::sqrt(f); if (f < 1e-300) return eye();
  for (double& x : A) x /= f;
  for (std::size_t i = 0; i < D; ++i) A[i * D + i] += 1e-9;
  for (int it = 0; it < 40; ++it) { const Mat B = mul(mul(A, tr(A)), A); for (std::size_t k = 0; k < A.size(); ++k) A[k] = 1.5 * A[k] - 0.5 * B[k]; }
  return A;
}
static double ang(const double* a, const double* b) { double c = 0; for (std::size_t i = 0; i < D; ++i) c += a[i] * b[i]; return std::acos(std::max(-1.0, std::min(1.0, c))); }
static void unitv(double* x) { double n = 0; for (std::size_t i = 0; i < D; ++i) n += x[i] * x[i]; n = std::sqrt(n); if (n > 1e-300) for (std::size_t i = 0; i < D; ++i) x[i] /= n; }
int main(int argc, char** argv) {
  D = std::size_t(std::atoi(argv[2])) + 1;
  std::string err; auto git = synstore::GitStore::open(argv[1], "", &err);
  std::vector<Entry> es; forEachCapsule(*git, "main", [&](Entry&& e) { es.push_back(std::move(e)); }, &err);
  std::sort(es.begin(), es.end(), [](const Entry& a, const Entry& b) { return a.cap.id < b.cap.id; });
  std::unordered_map<std::uint64_t, std::uint32_t> at; for (std::uint32_t i = 0; i < es.size(); ++i) at[es[i].cap.id] = i;
  struct F { std::uint32_t s, o; std::uint16_t p; }; std::vector<F> fs;
  for (std::uint32_t i = 0; i < es.size(); ++i) for (const auto& [p, o, pol] : es[i].out) if (pol == 0 && at.count(o) && at[o] != i) fs.push_back({i, at[o], p});
  const std::size_t N = es.size();
  std::vector<double> fr(N * D), pt(N * D), nx(N * D);
  for (std::size_t i = 0; i < N; ++i) { const auto v = sphere::placeOf(es[i].cap.id, D); std::copy(v.begin(), v.end(), &fr[i * D]); }
  pt = fr;
  std::vector<std::vector<std::uint32_t>> outs(N), ins(N); for (std::uint32_t k = 0; k < fs.size(); ++k) outs[fs[k].s].push_back(k), ins[fs[k].o].push_back(k);
  std::map<std::uint16_t, Mat> R;
  std::vector<double> tmp(D);
  // senses (after the single-versor settle): each fact's sense, each sense its rotation; before, every fact its verb's
  std::vector<Mat> senseQ;
  std::vector<std::int32_t> sk(fs.size(), -1);
  const auto Rk = [&](std::uint32_t k) -> const Mat& { return sk[k] >= 0 ? senseQ[std::size_t(sk[k])] : R[fs[k].p]; };
  int round = 1; double changed = 1;
  for (; round <= 300; ++round) {
    std::map<std::uint16_t, Mat> A;
    for (const F& f : fs) { auto& M = A[f.p]; if (M.empty()) M.assign(D * D, 0); addRot(M, &pt[f.s * D], &pt[f.o * D]); }
    changed = 0;
    for (auto& [p, M] : A) { Mat Q = nearest(M); auto it = R.find(p); if (it != R.end()) { double d = 0; for (std::size_t k = 0; k < Q.size(); ++k) d = std::max(d, std::fabs(Q[k] - it->second[k])); changed = std::max(changed, d); } else changed = 1; R[p] = std::move(Q); }
    if (round % 25 == 1 || changed < 1e-6) std::fprintf(stderr, "n=%zu round %d: the verbs changed by %.3g\n", D - 1, round, changed);
    if (changed < 1e-6) break;
    for (int pass = 0; pass < 50; ++pass) {
      double moved = 0;
      for (std::size_t i = 0; i < N; ++i) {
        double* m = &nx[i * D]; std::copy(&fr[i * D], &fr[i * D] + D, m);
        for (std::uint32_t k : outs[i]) { applyT(Rk(k), &pt[fs[k].o * D], tmp.data()); for (std::size_t j = 0; j < D; ++j) m[j] += tmp[j]; }
        for (std::uint32_t k : ins[i]) { apply(Rk(k), &pt[fs[k].s * D], tmp.data()); for (std::size_t j = 0; j < D; ++j) m[j] += tmp[j]; }
        unitv(m); moved = std::max(moved, ang(m, &pt[i * D]));
      }
      pt.swap(nx);
      if (moved < 1e-4) break;
    }
  }
  // ---- senses: a fact its verb's rotation carries outside its bound (half the angle from its object to the nearest
  // other object of its verb) starts a sense of its own or joins the first that carries it within; each sense then the
  // rotation nearest the sum of its facts' rotations; placement again; until no fact changes sense
  std::map<std::uint16_t, std::vector<std::uint32_t>> factsOfVerb;
  for (std::uint32_t k = 0; k < fs.size(); ++k) factsOfVerb[fs[k].p].push_back(k);
  int splits = 0;
  const char* noSplit = std::getenv("NO_SPLIT");
  for (; !noSplit && splits < 30; ++splits) {
    std::vector<double> bound(fs.size(), 0.005);
    for (auto& [p, ks] : factsOfVerb) {
      std::vector<std::uint32_t> ob; for (std::uint32_t k : ks) ob.push_back(fs[k].o);
      std::sort(ob.begin(), ob.end()); ob.erase(std::unique(ob.begin(), ob.end()), ob.end());
      const std::size_t step = std::max<std::size_t>(1, ob.size() / 2000);
      std::unordered_map<std::uint32_t, double> near;
      for (std::uint32_t o : ob) { double b = 3.2; for (std::size_t j = 0; j < ob.size(); j += step) if (ob[j] != o) b = std::min(b, ang(&pt[o * D], &pt[ob[j] * D])); near[o] = b; }
      for (std::uint32_t k : ks) bound[k] = std::max(0.005, near[fs[k].o] / 2);
    }
    std::vector<Mat> nextQ; std::vector<std::int32_t> nk(fs.size(), -1); std::size_t moved = 0;
    for (auto& [p, ks] : factsOfVerb) {
      std::vector<std::size_t> mine;   // this verb's senses (indices into nextQ), each with its representative rotation
      std::vector<Mat> rep;
      std::vector<Mat> sum;
      for (std::uint32_t k : ks) {
        const F& f = fs[k];
        int at = -1;
        // stays where its sense (as last built) still carries it within its bound
        apply(Rk(k), &pt[f.s * D], tmp.data());
        const bool fits = ang(tmp.data(), &pt[f.o * D]) <= bound[k];
        if (fits && sk[k] < 0) at = 0;   // the verb's own rotation: sense 0
        for (std::size_t j = 0; at < 0 && j < rep.size() && j < 512; ++j) { apply(rep[j], &pt[f.s * D], tmp.data()); if (ang(tmp.data(), &pt[f.o * D]) <= bound[k]) at = int(j); }
        if (fits && sk[k] >= 0 && at < 0) at = -2;
        if (at == 0 && rep.empty()) { rep.push_back(R[p]); sum.push_back(Mat(D * D, 0)); }
        if (at < 0) { Mat r(D * D, 0); addRot(r, &pt[f.s * D], &pt[f.o * D]); for (std::size_t i = 0; i < D; ++i) r[i * D + i] -= 1; rep.push_back(r); sum.push_back(Mat(D * D, 0)); at = int(rep.size() - 1); }
        addRot(sum[std::size_t(at)], &pt[f.s * D], &pt[f.o * D]);
        nk[k] = at;
      }
      const std::size_t base = nextQ.size();
      for (std::size_t j = 0; j < sum.size(); ++j) nextQ.push_back(nearest(sum[j]));
      for (std::uint32_t k : ks) { nk[k] += int(base); moved += (nk[k] != sk[k]); }
      (void)mine;
    }
    senseQ = std::move(nextQ), sk = std::move(nk);
    std::fprintf(stderr, "n=%zu split %d: %zu senses of %zu verbs, %zu facts changed sense\n", D - 1, splits + 1, senseQ.size(), factsOfVerb.size(), moved);
    if (moved == 0) break;
    for (int pass = 0; pass < 50; ++pass) {
      double mv = 0;
      for (std::size_t i = 0; i < N; ++i) {
        double* m = &nx[i * D]; std::copy(&fr[i * D], &fr[i * D] + D, m);
        for (std::uint32_t k : outs[i]) { applyT(Rk(k), &pt[fs[k].o * D], tmp.data()); for (std::size_t j = 0; j < D; ++j) m[j] += tmp[j]; }
        for (std::uint32_t k : ins[i]) { apply(Rk(k), &pt[fs[k].s * D], tmp.data()); for (std::size_t j = 0; j < D; ++j) m[j] += tmp[j]; }
        unitv(m); mv = std::max(mv, ang(m, &pt[i * D]));
      }
      pt.swap(nx);
      if (mv < 1e-4) break;
    }
  }
  // caps: each object's the sphere its facts' carried points lie in
  std::vector<double> rho(N, 0.005);
  for (std::uint32_t k = 0; k < fs.size(); ++k) { const F& f = fs[k]; apply(Rk(k), &pt[f.s * D], tmp.data()); rho[f.o] = std::max(rho[f.o], ang(tmp.data(), &pt[f.o * D]) * (1 + 1e-9)); }
  // spread: the nearest other point of 400 concepts
  double nn = 0; int nns = 0;
  for (std::size_t i = 0; i < N && nns < 400; i += N / 400) { double b = 10; for (std::size_t j = 0; j < N; ++j) if (j != i) b = std::min(b, ang(&pt[i * D], &pt[j * D])); nn += b, ++nns; }
  double medRho = 0; { std::vector<double> r; for (const F& f : fs) r.push_back(rho[f.o]); std::nth_element(r.begin(), r.begin() + long(r.size() / 2), r.end()); medRho = r[r.size() / 2]; }
  // selectivity: 2000 (subject, verb) uses, every object of the verb tested
  std::map<std::uint16_t, std::vector<std::uint32_t>> objs; for (const F& f : fs) objs[f.p].push_back(f.o);
  for (auto& [p, v] : objs) { std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); }
  std::set<std::tuple<std::uint32_t, std::uint16_t, std::uint32_t>> said; for (const F& f : fs) said.insert({f.s, f.p, f.o});
  std::vector<std::pair<std::uint32_t, std::uint16_t>> uses; { std::set<std::pair<std::uint32_t, std::uint16_t>> u; for (const F& f : fs) u.insert({f.s, f.p}); uses.assign(u.begin(), u.end()); }
  std::size_t tested = 0, truth = 0, reachedTrue = 0, reachedFalse = 0;
  for (std::size_t k = 0; k < uses.size() && tested < 2000; k += uses.size() / 2000, ++tested) {
    const auto [s, p] = uses[k];
    // every sense of the verb (or its one rotation)
    std::set<std::int32_t> its; for (std::uint32_t q : factsOfVerb[p]) its.insert(sk[q]);
    std::vector<std::vector<double>> carriedTo;
    for (std::int32_t j : its) { std::vector<double> e(D); apply(j >= 0 ? senseQ[std::size_t(j)] : R[p], &pt[s * D], e.data()); carriedTo.push_back(e); }
    for (std::uint32_t o : objs[p]) {
      const bool st = said.count({s, p, o}); truth += st;
      bool in = false; for (const auto& e : carriedTo) in = in || (o != s && ang(e.data(), &pt[o * D]) <= rho[o]);
      if (in) (st ? reachedTrue : reachedFalse)++;
    }
  }
  std::printf("n=%zu senses %zu (%.2f facts each), split rounds %d\n", D - 1, senseQ.size(), senseQ.empty() ? 0.0 : double(fs.size()) / double(senseQ.size()), splits);
  std::printf("n=%zu: %s after %d rounds (verbs changed by %.3g); nearest other point %.4f rad on average, median cap %.4f rad;"
              " of %zu sampled uses: %zu of %zu stated objects reached, %zu reached that no text said (%.2f per true)\n",
              D - 1, changed < 1e-6 ? "converged" : "NOT converged", round, changed, nn / nns, medRho, tested, reachedTrue, truth, reachedFalse,
              double(reachedFalse) / std::max<std::size_t>(1, reachedTrue));
}
