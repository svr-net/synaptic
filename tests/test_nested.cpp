// An adaptive nested estimate (svr-net/compute's anmc_cga.hpp) run by qecga's agents (qecga/nested.hpp): its anchors as
// capsules, its proxy as an OP_CAP_BLEND program, its refinement rounds as an OP_ROUND program. Nothing is drawn.
//
//   * the proxy by the agents is compute's (without the anchors' derivatives) to rounding, on 1 thread and on 4 the
//     same bits and the same trace;
//   * the rounds driven between epochs give the estimate compute gives at once, bit for bit, on 1 thread and on 4;
//   * the estimate is right: a short straddle's 99% ES on one asset against exact Black-Scholes values.
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <vector>

#include "anmc_gbm.hpp"   // compute: the reference book
#include "check.hpp"       // compute: what a test compares by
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

// the book: compute's reference (anmc_gbm.hpp) -- one asset under GBM, a short straddle, its exact values
namespace gbm = am::gbm;

constexpr std::uint16_t kAnchors = 0xA4C0, kScenarios = 0xA4C1;

}  // namespace

int main() {
  const std::size_t n = 20000;
  const am::Scenarios s = gbm::outer(n);
  am::Options o;
  o.innerDims = 1, o.budget = 600000;
  const am::Statistic es{am::Kind::ES, 0.99, gbm::straddle(gbm::S0, gbm::T)};

  // the proxy: OP_CAP_BLEND over the anchors' capsules
  {
    am::Options flat = o;
    flat.derivatives = false;   // the agents carry values; compute's first-order term is its own
    am::Estimator e(s, gbm::inner(), flat);
    e.prepare(es);
    std::vector<double> by[2];
    std::uint64_t digest[2] = {};
    for (int k = 0; k < 2; ++k) {
      Store store;
      nested::loadAnchors(store, e, kAnchors);
      nested::loadScenarios(store, e, kScenarios);
      by[k] = nested::proxyByAgents(store, kScenarios, kAnchors, n, k ? 4 : 1);
      digest[k] = store.trace.digest();
    }
    const auto& mu = e.proxyValues();
    double worst = 0, scale = 0;
    for (std::size_t i = 0; i < n; ++i) worst = std::max(worst, compute::gap(by[0][i], mu[i])), scale = std::max(scale, compute::gap(mu[i], 0));
    std::printf("proxy by the agents (%zu anchors as capsules, %zu scenarios): largest difference from compute's %.2e of %.2f\n", e.anchors().size(), n,
                worst, scale);
    CHECK(worst <= 1e-9 * scale);
    CHECK(by[0] == by[1] && digest[0] == digest[1]);
  }

  // the rounds: OP_ROUND between epochs, against the estimate at once
  am::Result direct = am::Estimator(s, gbm::inner(), o).estimate(es);
  for (unsigned threads : {1u, 4u}) {
    am::Estimator e(s, gbm::inner(), o);
    e.prepare(es);
    Store store;
    nested::loadScenarios(store, e, kScenarios);
    nested::roundsByAgents(store, e, field::pack(kScenarios, 0, 0), threads);
    const am::Result r = e.finish();
    std::printf("rounds by the agents (%u thread(s)): %zu rounds, estimate %.10f (at once: %.10f), %zu inner points\n", threads, r.rounds, r.estimate,
                direct.estimate, r.points);
    CHECK(r.estimate == direct.estimate && r.rounds == direct.rounds && r.points == direct.points && r.value == direct.value);
  }
  const double exact = gbm::exactTailMean(s, es.base, n / 100);
  std::printf("ES 99%%: %.6f against exact %.6f (%.3f%%)\n", direct.estimate, exact, 100 * compute::gap(direct.estimate, exact) / exact);
  CHECK(compute::within(direct.estimate, exact, 0.01 * exact));

  if (failures) std::printf("nested: %d of %d checks failed\n", failures, checks);
  else std::printf("nested: %d checks passed\n", checks);
  return failures ? 1 : 0;
}
