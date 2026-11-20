// The elliptic CGA meaning-capsule engine (include/qcga), checked law by law and end to end:
//   * geometry: points are null and X.Y = cos d - 1; the cap test agrees with the angle; every reflection is its own
//     inverse; a cap's inversion keeps tan(d'/2) tan(d/2) = tan^2(rho/2); a rotor carries a onto b, keeps every angle,
//     and is undone exactly; exp(-theta/2 B) composes as theta adds; a dilation keeps tan(d'/2) = exp(sigma) tan(d/2),
//     composes as sigma adds, and is undone exactly; a versor carries a cap onto a cap; an oriented plane turned over
//     has inner product -1;
//   * capsules: a key's bit-fields round-trip; n bits address exp(n ln 2) = 2^n keys; placement is deterministic and
//     a domain is a region (same-domain points nearer than others); containment, overlap and similarity; opposed
//     equal capsules cancel, in-phase ones reinforce; tension and orientation;
//   * reasoning through the actors: a three-hop deduction; two ways in phase reinforce, opposed they cancel (traced);
//     what a class induced over its members has, its members have, and nothing outside it; abduction back three hops;
//     inclusion and exclusion spheres; induction leaves out an incoherent member; fusion keeps the store within
//     capacity and cancels an opposed pair; a chain of rotors carried and carried back is where it began;
//   * determinism: the same run serial and on four threads gives the same answers and the same trace, line for line.
#include <cstdio>
#include <string>
#include <vector>

#include "qcga/actors.hpp"

using namespace qcga;

static int fails = 0, checks = 0;
#define CHECK(c)                                                                    \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(c)) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c), ++fails;     \
  } while (0)

namespace {

double tanHalf(double x) { return std::tan(x / 2); }

void geometry() {
  const Vec a = point(directionOf(1)), b = point(directionOf(2)), c = point(directionOf(3));
  CHECK(std::fabs(dot(a, a)) < 1e-12);
  CHECK(std::fabs(dot(a, b) - (std::cos(angle(a, b)) - 1)) < 1e-12);
  // the cap test agrees with the angle
  const double d = angle(a, b);
  CHECK(inside(b, cap(a, d + 1e-6)) && !inside(b, cap(a, d - 1e-6)));
  // reflections: their own inverses, a great sphere's and a cap's
  for (const Vec& V : {unitDir(directionOf(9)), cap(directionOf(10), 0.7)}) {
    const Vec back = normalized(reflect(reflect(b, V), V));
    CHECK(angle(back, b) < 1e-9);
  }
  // a cap's inversion: tan(d'/2) tan(d/2) = tan^2(rho/2) about its centre
  {
    const double rho = 0.6;
    const Vec S = cap(a, rho);
    const Vec b2 = inversion(S).carry(b);
    CHECK(std::fabs(tanHalf(angle(a, b2)) * tanHalf(angle(a, b)) - tanHalf(rho) * tanHalf(rho)) < 1e-9);
  }
  // a rotor: a onto b, every angle kept, undone exactly; theta adds
  {
    const Versor R = rotorBetween(a, b);
    CHECK(angle(R.carry(a), b) < 1e-9);
    CHECK(std::fabs(angle(R.carry(a), R.carry(c)) - angle(a, c)) < 1e-9);
    CHECK(angle(R.carry(R.carry(c), true), c) < 1e-9);
    const Bivector B = plane(a, c);
    const Vec twice = rotor(B, 0.3).carry(rotor(B, 0.5).carry(b));
    CHECK(angle(twice, rotor(B, 0.8).carry(b)) < 1e-9);
  }
  // a dilation: tan(d'/2) = exp(sigma) tan(d/2); sigma adds; undone exactly
  {
    const double sigma = -0.7;
    const Vec centre = unitDir(a);
    const Vec b2 = dilation(centre, sigma).carry(b);
    CHECK(std::fabs(tanHalf(angle(a, b2)) - std::exp(sigma) * tanHalf(angle(a, b))) < 1e-9);
    const Vec two = dilation(centre, 0.4).carry(dilation(centre, -0.9).carry(b));
    CHECK(angle(two, dilation(centre, -0.5).carry(b)) < 1e-9);
    CHECK(angle(dilation(centre, sigma).carry(b2, true), b) < 1e-9);
  }
  // a versor carries a cap onto a cap: a rotor keeps its radius, and what was in it is in it
  {
    const Vec S = cap(a, 0.4);
    const Versor R = rotorBetween(a, c);
    const Vec S2 = R.carryCap(S);
    CHECK(std::fabs(capRadius(S2) - 0.4) < 1e-9 && angle(point(capCentre(S2)), c) < 1e-9);
    const Vec in = rotor(plane(a, b), 0.3).carry(a);   // 0.3 from a: in S
    CHECK(inside(in, S) && inside(R.carry(in), S2));
  }
  // an oriented plane turned over
  {
    const Bivector B = plane(a, b), flipped{B.v, B.u};
    CHECK(std::fabs(inner(B, B) - 1) < 1e-12 && std::fabs(inner(B, flipped) + 1) < 1e-12);
  }
}

void capsules() {
  const std::uint64_t id = field::pack(7, 3, 123456);
  CHECK(field::domain(id) == 7 && field::predicate(id) == 3 && field::entity(id) == 123456);
  for (int n = 1; n <= 64; ++n) CHECK(std::fabs(field::capacity(n) / std::ldexp(1.0, n) - 1) < 1e-13);   // exp(n ln 2) = 2^n
  CHECK(angle(placeOf(id), placeOf(id)) == 0.0);
  // a domain is a region: same-domain pairs nearer than pairs of different domains, on average over many
  double same = 0, other = 0;
  for (std::uint32_t e = 0; e < 200; ++e) {
    same += dirDot(placeOf(field::pack(1, 0, e)), placeOf(field::pack(1, 0, e + 1000)));
    other += dirDot(placeOf(field::pack(1, 0, e)), placeOf(field::pack(2, 0, e + 1000)));
  }
  CHECK(same / 200 > 0.5 && other / 200 < 0.2);
  // containment, overlap, similarity
  Capsule big = Capsule::at(field::pack(1, 0, 1), 0.9), small = Capsule::at(field::pack(1, 0, 1), 0.1);
  CHECK(contains(big, small) && !contains(small, big) && overlaps(big, small));
  CHECK(std::fabs(similarity(big, small) - 1) < 1e-12);
  // interference: opposed equal capsules cancel, in phase they reinforce
  Capsule up = Capsule::at(field::pack(1, 0, 5), 0.2), down = Capsule::at(field::pack(1, 0, 5), 0.2, kPi);
  CHECK(std::abs(interference(up, down)) < 1e-12 && attenuates(up, down));
  CHECK(std::fabs(std::abs(interference(up, up)) - 2) < 1e-12 && !attenuates(up, up));
  CHECK(std::fabs(tension(up, down) - 1) < 1e-12 && std::fabs(tension(up, up)) < 1e-12);
  CHECK(std::fabs(orientation(up, up) - 1) < 1e-12);
}

// A store of named capsules, each owned by one of four actors.
struct World {
  Store s;
  std::uint64_t id(std::uint16_t dom, std::uint32_t e) { return field::pack(dom, 0, e); }
  std::uint64_t add(std::uint16_t dom, std::uint32_t e, double rho = 0.05, double phase = 0) {
    const std::uint64_t k = id(dom, e);
    s.put(Capsule::at(k, rho, phase, 1, e % 4));
    return k;
  }
  void fact(std::uint64_t a, std::uint16_t p, std::uint64_t b, bool denied = false) { s.fact({a, p, b, denied ? kPi : 0.0, 1}); }
};
enum : std::uint16_t { kKill = 1, kCause, kDamage, kHave, kR, kS };
Program prog(std::vector<Instr> code) { return Program{std::move(code), {}, {}}; }

void reasoning() {
  // a three-hop deduction, and abduction back
  {
    World w;
    const auto velorin = w.add(10, 1), tarsk = w.add(11, 2), fever = w.add(12, 3), liver = w.add(13, 4);
    w.fact(velorin, kKill, tarsk), w.fact(tarsk, kCause, fever), w.fact(fever, kDamage, liver);
    Runtime rt(w.s);
    const auto ans = rt.run(prog({{Op::Deduce, kKill}, {Op::Deduce, kCause}, {Op::Deduce, kDamage}, {Op::Collect, 0}}), {velorin});
    CHECK(ans.size() == 1 && ans[0].capsule == liver && std::fabs(std::abs(ans[0].a) - 1) < 1e-9 && ans[0].path.size() == 4);
    const auto back = rt.run(prog({{Op::Abduce, kDamage}, {Op::Abduce, kCause}, {Op::Abduce, kKill}, {Op::Collect, 0}}), {liver});
    CHECK(back.size() == 1 && back[0].capsule == velorin);
    // the chain of rotors carried and carried back: where it began
    Vec X = w.s.get(velorin).X;
    for (const Fact& f : w.s.facts()) X = w.s.rotorOf(f).carry(X);
    CHECK(angle(X, w.s.get(liver).X) < 1e-9);
    for (auto it = w.s.facts().rbegin(); it != w.s.facts().rend(); ++it) X = w.s.rotorOf(*it).carry(X, true);
    CHECK(angle(X, w.s.get(velorin).X) < 1e-9);
  }
  // two ways to one capsule: in phase they reinforce, opposed they cancel
  for (bool opposed : {false, true}) {
    World w;
    const auto a = w.add(20, 1), b = w.add(21, 2), c = w.add(22, 3), d = w.add(23, 4);
    w.fact(a, kR, b), w.fact(a, kR, c), w.fact(b, kS, d), w.fact(c, kS, d, opposed);
    Runtime rt(w.s);
    const auto ans = rt.run(prog({{Op::Deduce, kR}, {Op::Deduce, kS}, {Op::Collect, 0}}), {a});
    if (!opposed) CHECK(ans.size() == 1 && ans[0].capsule == d && std::fabs(std::abs(ans[0].a) - std::sqrt(2.0)) < 1e-9);
    else {
      CHECK(ans.empty());
      bool traced = false;
      for (const auto& l : w.s.trace.lines) traced = traced || l.find("cancelled by interference") != std::string::npos;
      CHECK(traced);
    }
  }
  // what a class has, its members have: robin and sparrow (one domain) induce a class; the class has feathers
  {
    World w;
    const auto robin = w.add(30, 1), sparrow = w.add(30, 2), feathers = w.add(40, 3), stone = w.add(50, 4);
    const auto bird = w.s.induce({robin, sparrow});
    CHECK(bird != 0 && field::predicate(bird) == field::kClass);
    CHECK(contains(w.s.get(bird), w.s.get(robin)) && contains(w.s.get(bird), w.s.get(sparrow)) && !covers(w.s.get(bird), w.s.get(stone).X));
    w.fact(bird, kHave, feathers);
    Runtime rt(w.s);
    const auto ans = rt.run(prog({{Op::Deduce, kHave}, {Op::Collect, 0}}), {robin});
    CHECK(ans.size() == 1 && ans[0].capsule == feathers);
    CHECK(rt.run(prog({{Op::Deduce, kHave}, {Op::Collect, 0}}), {stone}).empty());
  }
  // inclusion and exclusion spheres
  {
    World w;
    const auto a = w.add(60, 1), b = w.add(61, 2), c = w.add(62, 3);
    w.fact(a, kR, b), w.fact(a, kR, c);
    Runtime rt(w.s);
    Program p = prog({{Op::Deduce, kR}, {Op::Exclude, 0}, {Op::Collect, 0}});
    p.exclude = {w.s.get(c).S()};
    const auto ans = rt.run(p, {a});
    CHECK(ans.size() == 1 && ans[0].capsule == b);
    Program q = prog({{Op::Deduce, kR}, {Op::Include, 0}, {Op::Collect, 0}});
    q.include = {w.s.get(c).S()};
    const auto only = rt.run(q, {a});
    CHECK(only.size() == 1 && only[0].capsule == c);
  }
  // induction leaves out a member whose phase does not cohere
  {
    World w;
    const auto x = w.add(70, 1), y = w.add(70, 2), z = w.add(70, 3, 0.05, kPi);
    const auto parent = w.s.induce({x, y, z});
    CHECK(parent != 0 && covers(w.s.get(parent), w.s.get(x).X) && std::fabs(std::abs(w.s.get(parent).w) - 2) < 1e-12);
  }
  // fusion: within capacity; an opposed pair cancels
  {
    World w;
    for (std::uint32_t e = 1; e <= 5; ++e) w.add(80, e);
    w.s.capacity = 3;
    w.s.fuse();
    CHECK(w.s.capsules().size() == 3);
    World v;
    v.s.put(Capsule::at(field::pack(90, 0, 1), 0.05, 0, 1, 0));
    Capsule anti = Capsule::at(field::pack(90, 0, 1), 0.05, kPi, 1, 0);
    anti.id = field::pack(90, 1, 1);   // a second capsule at the same point, opposed
    anti.X = v.s.get(field::pack(90, 0, 1)).X;
    v.s.put(anti);
    v.s.capacity = 1;
    v.s.fuse();
    CHECK(v.s.capsules().empty());
  }
}

void determinism() {
  const auto build = [](World& w) {
    std::vector<std::uint64_t> ids;
    for (std::uint32_t e = 0; e < 40; ++e) ids.push_back(w.add(std::uint16_t(100 + e % 5), e));
    for (std::uint32_t e = 0; e < 40; ++e)
      for (std::uint32_t k = 1; k <= 3; ++k) w.fact(ids[e], kR, ids[(e * 7 + k * 11) % 40], (e + k) % 5 == 0);
    return ids;
  };
  World a, b, c;
  const auto ids = build(a);
  build(b), build(c);
  const Program p = prog({{Op::Deduce, kR}, {Op::Deduce, kR}, {Op::Deduce, kR}, {Op::Collect, 0}});
  const auto serial = Runtime(a.s, 1).run(p, {ids[0], ids[1]});
  const auto parallel = Runtime(b.s, 4).run(p, {ids[0], ids[1]});
  const auto again = Runtime(c.s, 1).run(p, {ids[0], ids[1]});
  bool same = serial.size() == parallel.size() && !serial.empty();
  for (std::size_t i = 0; same && i < serial.size(); ++i) same = serial[i].capsule == parallel[i].capsule && serial[i].a == parallel[i].a;
  CHECK(same);
  CHECK(a.s.trace.lines == b.s.trace.lines && a.s.trace.digest() == b.s.trace.digest() && a.s.trace.digest() == c.s.trace.digest());
  std::printf("  determinism: %zu answers, %zu trace lines, digest %s (serial, 4 threads, again)\n", serial.size(), a.s.trace.lines.size(),
              hex(a.s.trace.digest()).c_str());
}

}  // namespace

int main() {
  geometry();
  capsules();
  reasoning();
  determinism();
  if (fails) std::printf("qcga: %d of %d checks failed\n", fails, checks);
  else std::printf("qcga: %d checks passed\n", checks);
  return fails ? 1 : 0;
}
