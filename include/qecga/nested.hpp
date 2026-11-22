// qecga/nested.hpp -- an adaptive nested estimate (svr-net/compute's anmc_cga.hpp) held as capsules and run by the actors.
//
// compute's estimate places every scenario on the elliptic sphere and gives each anchor a cap; its proxy is the
// covering anchors' values weighted by their caps' conformal tests. Here that geometry is a store of capsules, and the
// estimate's steps are micro programs:
//
//   anchors     each anchor a capsule of domain A (entity: its index): its point, its cap (the same IPNS sphere, held as
//               the capsule's grade-4 OPNS), and its value as its amplitude (grade 0; a negative value is phase pi)
//   scenarios   each scenario a capsule of domain S (entity: its index), owned by one of a few actors
//   proxy       [OP_CAP_BLEND A] from every scenario capsule: each branch's amplitude becomes the cap-weighted blend of
//               the anchors covering its point -- compute's proxy without the anchors' derivatives (Options::derivatives
//               = false), the same numbers but for the rounding of a cap held as OPNS and read back
//   rounds      [OP_ROUND 0] from one capsule: the estimate's refinement rounds (Estimator::step) run between epochs,
//               alongside whatever else the program's branches reason about, until the estimate is done
//
// Serial or parallel, the actors give the same answers and the same trace (actors.hpp); so does the estimate.
#pragma once

#include <cmath>
#include <map>
#include <vector>

#include "anmc_cga.hpp"
#include "qecga/actors.hpp"

namespace qecga::nested {

inline Capsule capsuleAt(const Store& s, std::uint64_t id, const V5& P, double rho, double value, std::uint32_t actor) {
  Capsule c = Capsule::make(s.space, id, "", 0.005, 0, 1, actor);
  c.place(s.space, {P.c[0], P.c[1], P.c[2]}, rho);
  c.setAmp(MV::scalar(value));
  return c;
}

// The anchors of a prepared estimate as capsules of domain `domain`: point, cap, value.
inline void loadAnchors(Store& s, const compute::anmc::Estimator& e, std::uint16_t domain, unsigned actors = 8) {
  const auto& P = e.points();
  const auto& caps = e.caps();
  const auto values = e.anchorValues();
  for (std::size_t k = 0; k < e.anchors().size(); ++k) {
    const V5& p = P[e.anchors()[k]];
    const double r = std::sqrt(std::max(0.0, 2 * mdot(p, caps[k])));   // P . S = r^2 / 2 at the cap's own centre
    const double rho = 2 * std::asin(std::min(1.0, r / (2 * s.space.R)));
    s.put(capsuleAt(s, field::pack(domain, 0, std::uint32_t(k)), p, rho, values[k], std::uint32_t(k % actors)));
  }
}
// Every scenario of a prepared estimate as a capsule of domain `domain` (amplitude 1 until a program sets it).
inline void loadScenarios(Store& s, const compute::anmc::Estimator& e, std::uint16_t domain, unsigned actors = 8) {
  const auto& P = e.points();
  for (std::size_t i = 0; i < P.size(); ++i) s.put(capsuleAt(s, field::pack(domain, 0, std::uint32_t(i)), P[i], 1e-6, 1, std::uint32_t(i % actors)));
}

// The proxy as a micro program: OP_CAP_BLEND over the anchors' domain from every scenario capsule. A scenario whose
// blend is exactly 0 interferes away (the runtime keeps no null answer) and reads as 0.
inline std::vector<double> proxyByActors(Store& s, std::uint16_t scenarios, std::uint16_t anchors, std::size_t n, unsigned threads = 1) {
  Program prog;
  prog.code.push_back({OP_CAP_BLEND, anchors, 0});
  std::vector<std::uint64_t> starts;
  for (std::size_t i = 0; i < n; ++i) starts.push_back(field::pack(scenarios, 0, std::uint32_t(i)));
  Runtime rt(s, threads, 4);
  std::vector<double> v(n, 0);
  for (const Answer& a : rt.run(prog, starts)) v[field::entity(a.capsule)] = a.a[0];
  return v;
}

// The estimate's refinement rounds as a micro program: OP_ROUND 0 from capsule `at` until Estimator::step reports it
// is done (prepare() first; finish() after).
inline void roundsByActors(Store& s, compute::anmc::Estimator& e, std::uint64_t at, unsigned threads = 1, std::uint32_t epochs = 1024) {
  Program prog;
  prog.code.push_back({OP_ROUND, 0, 0});
  prog.rounds.push_back([&e] { return e.step(); });
  Runtime rt(s, threads, epochs);
  rt.run(prog, {at});
}

}  // namespace qecga::nested
