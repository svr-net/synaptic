// The multivector elliptic CGA meaning-capsule engine (include/qecga), law by law and end to end:
//   * the algebra Cl(4,1): e1..e3, e+ square to +1 and e- to -1, distinct vectors anticommute; e0, einf are null with
//     e0 . einf = -1; I^2 = -1 and I commutes with every blade; the product is associative; the reverse reverses
//     products; dual then undual is the identity; exp of a bivector (B^2 < 0, > 0, = 0) is a unit versor;
//   * the conformal space: P . Q = -|u - v|^2 / 2; a cap's IPNS and its OPNS dual agree, and the cap test agrees with
//     the geodesic angle; a rotor carries a onto b, keeps every angle and is undone by its reverse; theta adds; the
//     orthogonal inversion keeps the sphere and tan(d'/2) tan(d/2) = tan^2(rho/2); the elliptic dilation keeps
//     tan(d'/2) = exp(lambda) tan(d/2), composes as lambda adds and is undone; a rotor carries a cap onto a cap;
//   * the fused kernel: every versor (rotor, reflection, inversion, dilation, forward and undone) compiled into its 5x5
//     matrix carries points and caps exactly as its sandwich does, and the 5-term product is the full scalar product;
//   * capsules: their multivector's grades are what they say (amplitude in grades 0 and 5, the point null in grade 1,
//     a unit bivector in 2, the cap in 4); bit-fields round-trip, n bits address exp(n ln 2) = 2^n; a domain is a
//     region; containment, overlap; antiphase equal capsules cancel, in-phase reinforce; alignment cos(dphi);
//   * reasoning through the agents: three hops by OP_CAP_FOCUS; three back by OP_ABDUCE_STEP; two ways in phase
//     reinforce at OP_INTERFERE_LOCAL and antiphase cancel (traced); what a class induced by OP_INDUCE_CAP has, its
//     members have; OP_CONSTRAIN's spheres; OP_REFLECT, OP_INVERT, OP_EXP_DILATE, OP_BIVECTOR_EXP move a branch's point
//     as their versors say; fusion within a budget, an antiphase pair cancelled;
//   * determinism: serial and four threads, the same answers and trace; state saved and read back: the same store bit
//     for bit, and the same answers and trace.
#include <cstdio>
#include <sstream>

#include "qecga/agents.hpp"

using namespace qecga;

static int fails = 0, checks = 0;
#define CHECK(c)                                                                \
  do {                                                                          \
    ++checks;                                                                   \
    if (!(c)) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c), ++fails; \
  } while (0)

namespace {

bool near(const MV& a, const MV& b, double tol = 1e-9) {
  for (int i = 0; i < kBlades; ++i)
    if (std::fabs(a.c[std::size_t(i)] - b.c[std::size_t(i)]) > tol) return false;
  return true;
}
double tanHalf(double x) { return std::tan(x / 2); }

void algebra() {
  const unsigned basis[5] = {E1, E2, E3, EP, EM};
  for (int i = 0; i < 5; ++i) {
    const MV ei = MV::blade(basis[i]);
    CHECK(near(ei * ei, MV::scalar(kMetric[std::size_t(i)])));
    for (int j = i + 1; j < 5; ++j) {
      const MV ej = MV::blade(basis[j]);
      CHECK(near(ei * ej, -(ej * ei)));
    }
  }
  CHECK(near(e0() * e0(), MV()) && near(einf() * einf(), MV()) && std::fabs(scalarProduct(e0(), einf()) + 1) < 1e-15);
  const MV& I = pseudoscalar();
  CHECK(near(I * I, MV::scalar(-1)));
  for (unsigned b = 0; b < kBlades; ++b) CHECK(near(I * MV::blade(b), MV::blade(b) * I));
  // associativity and the reverse of a product, over mixed multivectors
  MV x, y, z;
  for (unsigned b = 0; b < kBlades; ++b) x.c[b] = std::sin(1.0 + b), y.c[b] = std::cos(2.0 * b), z.c[b] = 0.1 * double(b % 5) - 0.2;
  CHECK(near((x * y) * z, x * (y * z), 1e-9));
  CHECK(near(reverse(x * y), reverse(y) * reverse(x), 1e-9));
  CHECK(near(undual(dual(x)), x, 1e-12));
  // exp of bivectors: a unit versor each way
  for (const MV& B : {outer(MV::blade(E1), MV::blade(E2)) * 0.7, outer(MV::blade(E1), MV::blade(EM)) * 0.4, outer(MV::blade(E1), einf()) * 0.3}) {
    const MV R = expBivector(B);
    CHECK(std::fabs(norm2(R) - 1) < 1e-12 || std::fabs(norm2(R)) < 1e-12 + 0 * norm2(R));
    CHECK(near(R * inverse(R), MV::scalar(1), 1e-12));
  }
}

void conformal() {
  Space sp;
  sp.R = 2.0;
  const V3 a = directionOf(1), b = directionOf(2), c = directionOf(3);
  const MV A = sp.point(a), B = sp.point(b), C = sp.point(c);
  CHECK(std::fabs(scalarProduct(A, A)) < 1e-12);
  const V3 ua = mul3(a, sp.R), ub = mul3(b, sp.R);
  const V3 d = add3(ua, mul3(ub, -1));
  CHECK(std::fabs(scalarProduct(A, B) + 0.5 * dot3(d, d)) < 1e-12);
  CHECK(std::fabs(sp.kappa() - 0.25) < 1e-15);
  // a cap: IPNS and OPNS agree; the test agrees with the angle
  const double ang = sp.angle(A, B);
  CHECK(Space::covers(B, sp.capIpns(a, ang + 1e-6)) && !Space::covers(B, sp.capIpns(a, ang - 1e-6)));
  const auto [cc, rr] = sp.capOf(sp.capOpns(a, 0.4));
  CHECK(std::fabs(dot3(cc, a) - 1) < 1e-12 && std::fabs(rr - 0.4) < 1e-9);
  // a rotor: a onto b, angles kept, undone by its reverse; theta adds
  const MV R = sp.rotorBetween(A, B);
  CHECK(sp.angle(sp.apply(R, A), B) < 1e-9);
  CHECK(std::fabs(sp.angle(sp.apply(R, A), sp.apply(R, C)) - sp.angle(A, C)) < 1e-9);
  CHECK(sp.angle(sp.apply(R, sp.apply(R, C), true), C) < 1e-9);
  CHECK(sp.angle(sp.apply(Space::rotor(a, c, 0.3), sp.apply(Space::rotor(a, c, 0.5), B)), sp.apply(Space::rotor(a, c, 0.8), B)) < 1e-9);
  // the orthogonal inversion: the sphere kept, the inversion law
  {
    const double rho = 0.6;
    const MV X = sandwich(sp.inversion(a, rho), B);
    const MV Xn = X * (1 / -scalarProduct(X, einf()));
    const V3 u = Space::where(Xn);
    CHECK(std::fabs(std::sqrt(dot3(u, u)) - sp.R) < 1e-9);   // on the sphere still
    const MV B2 = sp.apply(sp.inversion(a, rho), B);
    CHECK(std::fabs(tanHalf(sp.angle(A, B2)) * tanHalf(sp.angle(A, B)) - tanHalf(rho) * tanHalf(rho)) < 1e-9);
  }
  // the elliptic dilation: its law, lambda adds, undone
  for (double lambda : {-0.7, 0.5}) {
    const MV D = sp.dilation(a, lambda);
    const MV B2 = sp.apply(D, B);
    CHECK(std::fabs(tanHalf(sp.angle(A, B2)) - std::exp(lambda) * tanHalf(sp.angle(A, B))) < 1e-9);
    CHECK(sp.angle(sp.apply(D, B2, true), B) < 1e-9);
  }
  CHECK(sp.angle(sp.apply(sp.dilation(a, 0.4), sp.apply(sp.dilation(a, -0.9), B)), sp.apply(sp.dilation(a, -0.5), B)) < 1e-9);
  // a rotor carries a cap onto a cap
  {
    const MV Rac = sp.rotorBetween(A, C);
    const auto [c2, r2] = sp.capOf(sandwich(Rac, sp.capOpns(a, 0.3)));
    CHECK(std::fabs(dot3(c2, c) - 1) < 1e-9 && std::fabs(r2 - 0.3) < 1e-9);
  }
}

void fusedKernel() {
  Space sp;
  sp.R = 1.5;
  const V3 a = directionOf(11), b = directionOf(12);
  std::vector<MV> versors = {Space::rotor(a, b, 0.9), Space::reflection(b), sp.inversion(a, 0.4), sp.dilation(b, -0.6), sp.dilation(a, 0.8)};
  double worst = 0;
  for (const MV& V : versors)
    for (bool back : {false, true}) {
      const MV W = back ? inverse(V) : V;
      const VersorMap M = VersorMap::of(W);
      for (std::uint64_t k = 20; k < 30; ++k) {
        const MV P = sp.point(directionOf(k)), S = sp.capIpns(directionOf(k + 100), 0.3);
        for (const MV& x : {P, S}) {
          const MV full = gradePart(sandwich(W, x), 1);
          const V5 fused = M(v5(x));
          for (int i = 0; i < 5; ++i) worst = std::max(worst, std::fabs(fused.c[i] - v5(full).c[i]));
        }
        CHECK(std::fabs(mdot(v5(P), v5(S)) - scalarProduct(P, S)) < 1e-12);
      }
    }
  CHECK(worst < 1e-9);
  std::printf("  fused kernel: %zu versors, both ways, within %.1e of the sandwich\n", versors.size(), worst);
}

void capsules() {
  Space sp;
  const std::uint64_t id = field::pack(7, 3, 99);
  CHECK(field::domain(id) == 7 && field::predicate(id) == 3 && field::entity(id) == 99);
  for (int n = 1; n <= 64; ++n) CHECK(std::fabs(field::capacity(n) / std::ldexp(1.0, n) - 1) < 1e-13);
  const Capsule k = Capsule::make(sp, id, "k", 0.2, 0.7, 1.5, 3);
  CHECK(std::fabs(k.weight() - 1.5) < 1e-12 && std::fabs(k.phase() - 0.7) < 1e-12);
  CHECK(std::fabs(scalarProduct(k.point(), k.point())) < 1e-12);
  CHECK(std::fabs(norm2(k.orientation()) - 1) < 1e-12);   // a unit bivector: B ~B = 1
  CHECK(std::fabs(sp.capOf(k.capOpns()).second - 0.2) < 1e-9 && covers(k, k.point()));
  CHECK(near(gradePart(k.state, 3), MV()));
  // a domain is a region
  double same = 0, other = 0;
  for (std::uint32_t e = 0; e < 200; ++e) {
    same += dot3(placeOf(field::pack(1, 0, e)), placeOf(field::pack(1, 0, e + 999)));
    other += dot3(placeOf(field::pack(1, 0, e)), placeOf(field::pack(2, 0, e + 999)));
  }
  CHECK(same / 200 > 0.8 && other / 200 < same / 200 - 0.3);
  // containment, overlap, interference, alignment
  const Capsule big = Capsule::make(sp, field::pack(1, 0, 1), "big", 0.6), small = Capsule::make(sp, field::pack(1, 0, 1), "small", 0.1);
  CHECK(contains(sp, big, small) && !contains(sp, small, big) && overlaps(sp, big, small));
  const Capsule up = Capsule::make(sp, field::pack(1, 0, 5), "up", 0.2), down = Capsule::make(sp, field::pack(1, 0, 5), "down", 0.2, kPi);
  CHECK(magnitude(interference(sp, up, down)) < 1e-12 && attenuates(sp, up, down));
  CHECK(std::fabs(magnitude(interference(sp, up, up)) - 2) < 1e-12);
  CHECK(std::fabs(alignment(up, down) + 1) < 1e-12 && std::fabs(tension(up, down) - 1) < 1e-12);
  const Capsule q = Capsule::make(sp, field::pack(1, 0, 5), "q", 0.2, kPi / 3);
  CHECK(std::fabs(alignment(up, q) - 0.5) < 1e-12);
}

struct World {
  Store s;
  std::uint64_t add(std::uint16_t dom, std::uint32_t e, double rho = 0.005, double phase = 0) {
    const std::uint64_t k = field::pack(dom, 0, e);
    s.put(Capsule::make(s.space, k, "c" + std::to_string(dom) + "_" + std::to_string(e), rho, phase, 1, e % 4));
    return k;
  }
  void fact(std::uint64_t a, std::uint16_t p, std::uint64_t b, bool denied = false) { s.fact({a, p, b, denied ? kPi : 0.0, 1}); }
};
enum : std::uint16_t { kKill = 1, kCause, kDamage, kHave, kR, kS };
Program steps(std::vector<std::uint16_t> preds, bool back = false) {
  Program p;
  for (auto q : preds) p.code.push_back({back ? OP_ABDUCE_STEP : OP_CAP_FOCUS, q, 0}), p.code.push_back({OP_EMIT_AGENT_MSG, 0, 0}),
      p.code.push_back({OP_INTERFERE_LOCAL, 0, 0});
  return p;
}

void reasoning() {
  {
    World w;
    const auto velorin = w.add(10, 1), tarsk = w.add(11, 2), fever = w.add(12, 3), liver = w.add(13, 4);
    w.fact(velorin, kKill, tarsk), w.fact(tarsk, kCause, fever), w.fact(fever, kDamage, liver);
    Runtime rt(w.s);
    const auto ans = rt.run(steps({kKill, kCause, kDamage}), {velorin});
    CHECK(ans.size() == 1 && ans[0].capsule == liver && std::fabs(magnitude(ans[0].a) - 1) < 1e-9 && ans[0].path.size() == 4);
    const auto back = rt.run(steps({kDamage, kCause, kKill}, true), {liver});
    CHECK(back.size() == 1 && back[0].capsule == velorin);
  }
  for (bool opposed : {false, true}) {
    World w;
    const auto a = w.add(20, 1), b = w.add(21, 2), c = w.add(22, 3), d = w.add(23, 4);
    w.fact(a, kR, b), w.fact(a, kR, c), w.fact(b, kS, d), w.fact(c, kS, d, opposed);
    const auto ans = Runtime(w.s).run(steps({kR, kS}), {a});
    if (!opposed) CHECK(ans.size() == 1 && ans[0].capsule == d && std::fabs(magnitude(ans[0].a) - std::sqrt(2.0)) < 1e-9);
    else {
      CHECK(ans.empty());
      bool traced = false;
      for (const auto& l : w.s.trace.lines) traced = traced || l.find("cancelled by interference") != std::string::npos;
      CHECK(traced);
    }
  }
  // OP_INDUCE_CAP: robin and sparrow reached, a class induced over them; what the class has, they have
  {
    World w;
    const auto bird0 = w.add(29, 9), robin = w.add(30, 1), sparrow = w.add(30, 2), feathers = w.add(40, 3), stone = w.add(50, 4);
    w.fact(bird0, kR, robin), w.fact(bird0, kR, sparrow);
    Program p = steps({kR});
    p.code.push_back({OP_INDUCE_CAP, 0, 0});
    const auto got = Runtime(w.s).run(p, {bird0});
    CHECK(got.size() == 1 && field::predicate(got[0].capsule) == field::kClass);
    if (got.size() != 1) return;
    const std::uint64_t cls = got[0].capsule;
    CHECK(contains(w.s.space, w.s.get(cls), w.s.get(robin)) && contains(w.s.space, w.s.get(cls), w.s.get(sparrow)));
    CHECK(gradePart(w.s.get(robin).state, 3).c != MV().c);   // its link to the class
    w.fact(cls, kHave, feathers);
    const auto has = Runtime(w.s).run(steps({kHave}), {robin});
    CHECK(has.size() == 1 && has[0].capsule == feathers);
    CHECK(Runtime(w.s).run(steps({kHave}), {stone}).empty());
  }
  // OP_CONSTRAIN
  {
    World w;
    const auto a = w.add(60, 1), b = w.add(61, 2), c = w.add(62, 3);
    w.fact(a, kR, b), w.fact(a, kR, c);
    Program p = steps({kR});
    p.constraints.push_back({{}, {w.s.get(c).capIpns()}});
    p.code.push_back({OP_CONSTRAIN, 0, 0});
    const auto ans = Runtime(w.s).run(p, {a});
    CHECK(ans.size() == 1 && ans[0].capsule == b);
  }
  // the moving instructions: each branch's point moved as its versor says (checked by where OP_CAP_FOCUS then finds it)
  {
    World w;
    const auto a = w.add(70, 1, 0.02), b = w.add(71, 2, 0.02), c = w.add(72, 3, 0.02);
    w.fact(b, kR, c);
    const V3 ua = Space::where(w.s.get(a).point()), ub = Space::where(w.s.get(b).point());
    Program p;
    p.planes.push_back({ua, ub});
    p.code = {{OP_BIVECTOR_EXP, 0, w.s.space.angle(w.s.get(a).point(), w.s.get(b).point())}, {OP_CAP_FOCUS, kR, 0}};
    const auto ans = Runtime(w.s).run(p, {a});   // a turned onto b: b's facts apply there
    CHECK(ans.size() == 1 && ans[0].capsule == c);
    Program q;   // reflected in the plane bisecting a and b: onto b as well
    q.directions.push_back(add3(ua, mul3(ub, -1)));
    q.code = {{OP_REFLECT, 0, 0}, {OP_CAP_FOCUS, kR, 0}};
    CHECK(Runtime(w.s).run(q, {a}).size() == 1);
    Program r;   // inverted and inverted back, dilated and undilated: where it began (a has no facts: nothing found)
    r.caps.push_back({ub, 0.5});
    r.code = {{OP_INVERT, 0, 0}, {OP_INVERT, 0, 0}, {OP_EXP_DILATE, 0, 0.6}, {OP_EXP_DILATE, 0, -0.6}, {OP_CAP_FOCUS, kR, 0}};
    CHECK(Runtime(w.s).run(r, {a}).empty());
    w.fact(a, kR, c);
    CHECK(Runtime(w.s).run(r, {a}).size() == 1);
  }
  // fusion within a budget; an antiphase pair cancels
  {
    World w;
    for (std::uint32_t e = 1; e <= 6; ++e) w.add(80, e);
    w.s.budget = 3;
    w.s.fuse();
    CHECK(w.s.capsules().size() == 3);
    World v;
    const auto x = v.add(90, 1);
    Capsule anti = v.s.get(x);
    anti.id = field::pack(90, 1, 1), anti.setAmp(amplitude(1, kPi));
    v.s.put(anti);
    v.s.budget = 1;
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
  build(b);
  const Program p = steps({kR, kR, kR});
  const auto serial = Runtime(a.s, 1).run(p, {ids[0], ids[1]});
  const auto parallel = Runtime(b.s, 4).run(p, {ids[0], ids[1]});
  bool same = !serial.empty() && serial.size() == parallel.size();
  for (std::size_t i = 0; same && i < serial.size(); ++i) same = serial[i].capsule == parallel[i].capsule && serial[i].a == parallel[i].a;
  CHECK(same && a.s.trace.lines == b.s.trace.lines);
  // state saved and read back: the same store, the same run
  std::stringstream saved;
  World fresh;
  build(fresh);
  fresh.s.predicates = {{kR, "r"}, {kS, "s"}};
  fresh.s.save(saved);
  Store loaded;
  std::string err;
  CHECK(loaded.load(saved, &err));
  bool identical = loaded.capsules().size() == fresh.s.capsules().size() && loaded.facts().size() == fresh.s.facts().size();
  for (const auto& [id, cap] : fresh.s.capsules())
    identical = identical && loaded.has(id) && loaded.get(id).state == cap.state && loaded.get(id).label == cap.label &&
                loaded.get(id).rho == cap.rho && loaded.get(id).agent == cap.agent;
  CHECK(identical && loaded.predicates == fresh.s.predicates);
  const auto again = Runtime(loaded, 2).run(p, {ids[0], ids[1]});
  bool sameAgain = again.size() == serial.size();
  for (std::size_t i = 0; sameAgain && i < again.size(); ++i) sameAgain = again[i].capsule == serial[i].capsule && again[i].a == serial[i].a;
  CHECK(sameAgain && loaded.trace.digest() == a.s.trace.digest());
  std::stringstream bad("not a state\n");
  CHECK(!Store().load(bad, &err) && !err.empty());
  std::printf("  determinism: %zu answers, %zu trace lines, digest %s (serial, 4 threads, after save/load)\n", serial.size(), a.s.trace.lines.size(),
              hex(a.s.trace.digest()).c_str());
}

}  // namespace

// A capsule's cap sphere, made by the fused kernel from its point and radius, is the one its multivector's cap says
// (undual of its grade 4), at unit weight -- on spheres of two radii, made and placed again.
void capSphere() {
  double worst = 0;
  for (const double R : {1.0, 1.5}) {
    Space sp;
    sp.R = R;
    for (std::uint64_t k = 1; k <= 300; ++k) {
      Capsule c = Capsule::make(sp, k * 2654435761ULL, "c", 0.004 + 0.002 * double(k % 300), 0, 1, std::uint32_t(k % 16));
      for (int round = 0; round < 2; ++round) {
        const V5 slow = unitWeight(v5(c.capIpns()));
        for (int i = 0; i < 5; ++i) worst = std::max(worst, std::fabs(c.s5.c[i] - slow.c[i]));
        c.place(sp, directionOf(k * 7 + 1), 0.01 + 0.001 * double(k % 500));
      }
    }
  }
  CHECK(worst < 1e-9);
}

// Agent ids: a kind and an index in one id, a concept agent's id its index alone (so concept agents order as before);
// an agent kind's handler served by the runtime in place of the concept agents' own.
void agentIds() {
  CHECK(agentId(Kind::Concept, 7) == 7 && kindOf(7) == Kind::Concept && indexOf(7) == 7);
  const std::uint32_t v = agentId(Kind::Answer, 513);
  CHECK(kindOf(v) == Kind::Answer && indexOf(v) == 513 && v > agentId(Kind::Concept, 0xFFFFFF));
  CHECK(std::string(kindName(Kind::Grammar)) == "grammar");
  Store st;
  st.put(Capsule::make(st.space, 42, "a"));
  Runtime rt(st);
  std::size_t served = 0;
  rt.serve(Kind::Concept, [&](const Program&, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>&,
                              std::vector<Answer>& got, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
    served += in.size();
    for (const Message& m : in) got.push_back({m.b.capsule, m.b.a, m.path, m.b.P});
  });
  Program prog;
  prog.code = {{OP_INTERFERE_LOCAL, 0, 0}};
  const auto out = rt.run(prog, {42});
  CHECK(served == 1 && out.size() == 1 && out[0].capsule == 42);
}

int main() {
  agentIds();
  capSphere();
  algebra();
  conformal();
  fusedKernel();
  capsules();
  reasoning();
  determinism();
  if (fails) std::printf("qecga: %d of %d checks failed\n", fails, checks);
  else std::printf("qecga: %d checks passed\n", checks);
  return fails ? 1 : 0;
}
