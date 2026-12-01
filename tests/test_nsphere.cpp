// qecga/nsphere.hpp: knowledge as conformal mappings of S^15 -- each fact carried by its verb's sense into its object's
// cap (a rotor, and a dilation where a sense has several subjects); the gradient seek stops on its own; the points kept
// are read back as they were written.
#include "qecga/nsphere.hpp"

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
  // the points kept: those that moved, read back into a geometry of the same facts
  ns::Geometry h;
  for (std::uint64_t s : {a, b, c}) h.fact(s, eat, moss, false);
  h.fact(d, eat, fish, false), h.fact(a, be, animal, false), h.fact(d, eat, moss, true);
  h.index();
  CHECK(h.read(g.blob()));
  for (std::uint64_t s : {a, b, c}) CHECK(h.carries(eats, h.at.at(moss), h.at.at(s)) >= 0);
  if (fails) std::printf("nsphere: %d checks failed\n", fails);
  else std::printf("nsphere: all checks passed\n");
  return fails ? 1 : 0;
}
