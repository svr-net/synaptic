// qecga/nsphere.hpp: knowledge as conformal mappings of S^15 -- each fact carried by its verb's sense into its object's
// cap (a rotor, and a dilation where a sense has several subjects); the gradient seek stops on its own; the points kept
// are read back as they were written.
#include "check.hpp"   // compute: what a test compares by
#include "qecga/nsphere.hpp"

#include <cmath>
#include <cstdio>

static int fails = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond), ++fails; \
  } while (0)

int main() {
  namespace ns = qecga::nsphere;
  ns::Geometry g;
  // "a, b, c eat moss" (one sense, three subjects: a rotor and a dilation); "d eat fish" (one subject: a rotor);
  // "a be animal"; "d not eat moss" (a denial, an operator of its own)
  const std::uint64_t a = 0x1111, b = 0x2222, c = 0x3333, d = 0x4444, moss = 0x5555, fish = 0x6666, animal = 0x7777;
  const std::uint16_t eat = 7, be = 9;
  for (std::uint64_t s : {a, b, c}) g.fact(s, eat, moss, false);
  g.fact(d, eat, fish, false);
  g.fact(a, be, animal, false);
  g.fact(d, eat, moss, true);
  g.settle();
  const auto i = [&](std::uint64_t id) { return g.at.at(id); };
  const std::uint32_t eats = ns::verbKey(eat, false), eatsNot = ns::verbKey(eat, true);
  for (std::uint64_t s : {a, b, c}) CHECK(g.carries(eats, i(moss), i(s)) >= 0);   // every subject into the cap
  CHECK(g.carries(eats, i(fish), i(d)) >= 0);
  CHECK(g.carries(ns::verbKey(be, false), i(animal), i(a)) >= 0);
  CHECK(g.carries(eatsNot, i(moss), i(d)) >= 0);
  CHECK(g.carries(eats, i(fish), i(a)) < 0);    // a rotor carries its own subject, not another concept
  // the fused cap test (from <X, B> alone) gives the versor's verdict and depth, for every concept and sense
  {
    ns::Geometry r;
    for (std::uint64_t k = 1; k <= 400; ++k) r.fact(0x10000 + k, eat, 0x90000 + k % 7, k % 3 == 0);
    r.settle();
    int checked = 0, agree = 0;
    double worst = 0;
    for (std::uint32_t v : {ns::verbKey(eat, false), ns::verbKey(eat, true)})
      for (std::uint64_t ob = 0; ob < 7; ++ob)
        if (r.at.count(0x90000 + ob) && r.subjectsOf(v, r.at.at(0x90000 + ob)))
          for (std::uint32_t i = 0; i < r.X.size(); ++i) {
            const double f = r.carries(v, r.at.at(0x90000 + ob), i), w = r.carriesByVersor(v, r.at.at(0x90000 + ob), i);
            ++checked, agree += (f >= 0) == (w >= 0), worst = std::max(worst, compute::gap(f, w));
          }
    std::printf("fused cap test: %d of %d verdicts as the versor's, depth differs by at most %.2g\n", agree, checked, worst);
    CHECK(checked > 1000 && agree == checked && worst < 1e-9);
  }
  // the points kept: those that moved, read back into a geometry of the same facts
  ns::Geometry h;
  for (std::uint64_t s : {a, b, c}) h.fact(s, eat, moss, false);
  h.fact(d, eat, fish, false), h.fact(a, be, animal, false), h.fact(d, eat, moss, true);
  h.index();
  CHECK(h.read(g.blob()));
  for (std::uint64_t s : {a, b, c}) CHECK(h.carries(eats, h.at.at(moss), h.at.at(s)) >= 0);
  // any base dimension: settled, its facts carried, its points and its senses' adaptation read back as written
  for (std::size_t dims : {std::size_t(8), std::size_t(16), std::size_t(40)}) {
    const auto facts = [&](ns::Geometry& x) {
      for (std::uint64_t k = 1; k <= 300; ++k) x.fact(0x20000 + k, eat, 0xA0000 + k % 5, false);
      for (std::uint64_t k = 1; k <= 60; ++k) x.fact(0x30000 + k, be, 0xB0000 + k % 3, false);
    };
    ns::Geometry w(dims);
    facts(w);
    w.settle();
    w.adaptAll();
    int carried = 0, all = 0;
    for (std::uint64_t k = 1; k <= 300; ++k) {
      const std::uint32_t s = w.at.at(0x20000 + k), o = w.at.at(0xA0000 + k % 5);
      ++all, carried += w.carries(eats, o, s) >= 0 && w.adaptedDepth(eats, o, s) >= 0;
    }
    CHECK(carried == all);   // every fact carried, in the fused test and the adapted sense
    CHECK(ns::Geometry::dimsOf(w.blob()) == dims);
    ns::Geometry r(ns::Geometry::dimsOf(w.blob()));
    facts(r);
    r.index();
    CHECK(r.read(w.blob()) && r.readAdapted(w.adaptedBlob()));
    int same = 0, tested = 0;
    for (std::uint32_t i = 0; i < r.X.size(); ++i)
      for (std::uint64_t ob = 0; ob < 5; ++ob) {
        const std::uint32_t o = r.at.at(0xA0000 + ob);
        const double a = r.adaptedDepth(eats, o, i), b2 = w.adaptedDepth(eats, w.at.at(0xA0000 + ob), w.at.at(r.ids[i]));
        ++tested, same += (a >= 0) == (b2 >= 0);
        if (const auto* ad = r.adaptedOf(eats, o)) CHECK(ad->dims >= dims);
      }
    std::printf("S^%zu: %d of %d facts carried; adaptation read back: %d of %d verdicts as written\n", dims - 1, carried, all, same, tested);
    CHECK(same == tested);
  }
  // a points file of the earlier format ("qn1", S^15) still reads
  {
    ns::Geometry w(16);
    w.fact(0x1, eat, 0x2, false), w.fact(0x3, eat, 0x2, false);
    w.settle();
    std::string b = w.blob();
    b[2] = '1';
    ns::Geometry r(ns::Geometry::dimsOf(b));
    r.fact(0x1, eat, 0x2, false), r.fact(0x3, eat, 0x2, false);
    r.index();
    CHECK(r.base == 16 && r.read(b));
  }
  if (fails) std::printf("nsphere: %d checks failed\n", fails);
  else std::printf("nsphere: all checks passed\n");
  return fails ? 1 : 0;
}
