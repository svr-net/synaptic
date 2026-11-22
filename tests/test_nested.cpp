// An adaptive nested estimate (svr-net/compute's anmc_cga.hpp) run by qecga's actors (qecga/nested.hpp): its anchors as
// capsules, its proxy as an OP_CAP_BLEND program, its refinement rounds as an OP_ROUND program. Nothing is drawn.
//
//   * the proxy by the actors is compute's (without the anchors' derivatives) to rounding, on 1 thread and on 4 the
//     same bits and the same trace;
//   * the rounds driven between epochs give the estimate compute gives at once, bit for bit, on 1 thread and on 4;
//   * the estimate is right: a short straddle's 99% ES on one asset against exact Black-Scholes values.
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <vector>

#include "qecga/nested.hpp"

namespace am = compute::anmc;
using namespace qecga;

static int failures = 0, checks = 0;
#define CHECK(x)                                                    \
  do {                                                              \
    ++checks;                                                       \
    if (!(x)) ++failures, std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); \
  } while (0)

namespace {

// GBM: S0 = 100, r = 3%, sigma = 25%, a real-world drift of 8% to t = 10 days, risk-neutral to T = 0.5; a short straddle
constexpr double S0 = 100, R = 0.03, SIGMA = 0.25, MU = 0.08, TH = 10.0 / 252.0, T = 0.5;
double call(double s, double k, double tau) {
  const double d1 = (std::log(s / k) + (R + 0.5 * SIGMA * SIGMA) * tau) / (SIGMA * std::sqrt(tau)), d2 = d1 - SIGMA * std::sqrt(tau);
  return s * am::normalCdf(d1) - k * std::exp(-R * tau) * am::normalCdf(d2);
}
double straddle(double s, double tau) { return -(2 * call(s, 100, tau) - s + 100 * std::exp(-R * tau)); }

am::Scenarios outer(std::size_t n) {
  am::Scenarios s;
  s.n = n, s.d = 1, s.state.resize(n), s.payoff.resize(n);
  const am::Torus joint = am::outerTorus(1, 1);
  const double tau = T - TH;
  double u[2];
  for (std::size_t i = 0; i < n; ++i) {
    joint.point(i, u);
    s.state[i] = std::log(S0) + (MU - 0.5 * SIGMA * SIGMA) * TH + SIGMA * std::sqrt(TH) * am::normalQuantile(u[0]);
    s.payoff[i] = -std::exp(-R * tau) * std::fabs(std::exp(s.state[i] + (R - 0.5 * SIGMA * SIGMA) * tau + SIGMA * std::sqrt(tau) * am::normalQuantile(u[1])) - 100);
  }
  return s;
}
am::Inner inner() {
  return [](const double* x, const double* u, std::size_t count, double* pay, double* deriv) {
    const double tau = T - TH, df = std::exp(-R * tau), s0 = std::exp(x[0] + (R - 0.5 * SIGMA * SIGMA) * tau), vol = SIGMA * std::sqrt(tau);
    for (std::size_t k = 0; k < count; ++k) {
      const double st = s0 * std::exp(vol * am::normalQuantile(u[k]));
      pay[k] = -df * std::fabs(st - 100);
      if (deriv) deriv[k] = -df * (st > 100 ? 1.0 : -1.0) * st;
    }
  };
}

constexpr std::uint16_t kAnchors = 0xA4C0, kScenarios = 0xA4C1;

}  // namespace

int main() {
  const std::size_t n = 20000;
  const am::Scenarios s = outer(n);
  am::Options o;
  o.innerDims = 1, o.budget = 600000;
  const am::Statistic es{am::Kind::ES, 0.99, straddle(S0, T)};

  // the proxy: OP_CAP_BLEND over the anchors' capsules
  {
    am::Options flat = o;
    flat.derivatives = false;   // the actors carry values; compute's first-order term is its own
    am::Estimator e(s, inner(), flat);
    e.prepare(es);
    std::vector<double> by[2];
    std::uint64_t digest[2] = {};
    for (int k = 0; k < 2; ++k) {
      Store store;
      nested::loadAnchors(store, e, kAnchors);
      nested::loadScenarios(store, e, kScenarios);
      by[k] = nested::proxyByActors(store, kScenarios, kAnchors, n, k ? 4 : 1);
      digest[k] = store.trace.digest();
    }
    const auto& mu = e.proxyValues();
    double worst = 0, scale = 0;
    for (std::size_t i = 0; i < n; ++i) worst = std::max(worst, std::fabs(by[0][i] - mu[i])), scale = std::max(scale, std::fabs(mu[i]));
    std::printf("proxy by the actors (%zu anchors as capsules, %zu scenarios): largest difference from compute's %.2e of %.2f\n", e.anchors().size(), n,
                worst, scale);
    CHECK(worst <= 1e-9 * scale);
    CHECK(by[0] == by[1] && digest[0] == digest[1]);
  }

  // the rounds: OP_ROUND between epochs, against the estimate at once
  am::Result direct = am::Estimator(s, inner(), o).estimate(es);
  for (unsigned threads : {1u, 4u}) {
    am::Estimator e(s, inner(), o);
    e.prepare(es);
    Store store;
    nested::loadScenarios(store, e, kScenarios);
    nested::roundsByActors(store, e, field::pack(kScenarios, 0, 0), threads);
    const am::Result r = e.finish();
    std::printf("rounds by the actors (%u thread(s)): %zu rounds, estimate %.10f (at once: %.10f), %zu inner points\n", threads, r.rounds, r.estimate,
                direct.estimate, r.points);
    CHECK(r.estimate == direct.estimate && r.rounds == direct.rounds && r.points == direct.points && r.value == direct.value);
  }
  std::vector<double> v(n);
  for (std::size_t i = 0; i < n; ++i) v[i] = straddle(std::exp(s.state[i]), T - TH);
  std::vector<double> l(n);
  for (std::size_t i = 0; i < n; ++i) l[i] = es.base - v[i];
  std::sort(l.begin(), l.end());
  double exact = 0;
  for (std::size_t i = n - 200; i < n; ++i) exact += l[i] / 200;
  std::printf("ES 99%%: %.6f against exact %.6f (%.3f%%)\n", direct.estimate, exact, 100 * std::fabs(direct.estimate - exact) / exact);
  CHECK(std::fabs(direct.estimate - exact) < 0.01 * exact);

  if (failures) std::printf("nested: %d of %d checks failed\n", failures, checks);
  else std::printf("nested: %d checks passed\n", checks);
  return failures ? 1 : 0;
}
