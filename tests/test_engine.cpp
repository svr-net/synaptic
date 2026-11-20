// The answer engine's programs (include/operators: what ui's server answers with), checked as properties that hold
// for every fact set drawn (fixed seeds), not for one example each:
//
//   * an operator's program (build.hpp, programOf) recalls every fact it was made from: the subject's point, carried,
//     lies in the object's cap;
//   * its three reads agree: carry(a) holds t exactly where test(a, t), carriedInto(t) holds a exactly where test(a, t)
//     (a concept never itself);
//   * its mapping is a versor: undone it gives every point back; it keeps every inner product; the reflections written
//     for it (turn.hpp, versorOf) act exactly as the rotation they are written from;
//   * a concept's own program (concept.hpp, compileConcept: three dimensions at most) answers exactly as the
//     operator's whole program does at that concept -- carry, carriedInto, test; and what it writes reads back the same;
//   * a cap made about mapped points (capAround) holds every one of them;
//   * composed programs (program.hpp): Then is the second read after the first, both ways; Closure reaches exactly
//     what applying the operator again and again reaches; an operator's chain (operator.hpp) reaches every concept a
//     chain of facts leads to, and nothing else;
//   * the fused path (fast.hpp: the points packed, many carried in one batch) answers exactly as the exact path --
//     carry and carriedInto, every concept -- and what it saves it loads back;
//   * the conformal mapping reasoning carries: a micro program maps each axis it holds to a unit point and keeps axes
//     square to one another (a rotation); a concept's image lies on its objects, each at one positive depth, its
//     inverse image on its subjects; a carried point composes (Then is the second mapping after the first, its inverse
//     the first undone after the second); a whole program's image is its own act;
//   * chained mappings fuse: a Then's fused map carries a start where its two mappings carry it one after the other, a
//     fused chain is its maps applied in turn; a closure's walk, chaining the step with itself, gives each concept its
//     cap tests reach a depth, those of its first step where the step's own mapping carries the start;
//   * a walk composes and decomposes: its steps' product carries the start where the walk stands; every concept it
//     stands on decomposes into a way of hops, each from where the last ended, from the start to that concept;
//   * each object's cap is about its own axis, its radius real: cos rho = 1/sqrt(N) for N objects (c not one of
//     them), c's mapped point on its rim -- every object's cap holds it, by its coordinate there -- and no other
//     concept's mapped point in any (the geometry decides what a program carries into, not a list);
//   * a fact's whole mapping is its turn, then the dilation about its object's cap: for N >= 3 objects the cap drawn in
//     from arccos(1/sqrt(N)) to 45 degrees (half the right angle to the next object's), lambda = tan(pi/8) / tan(rho/2),
//     none for fewer; c's point lands 45 degrees from its object, still in that object's cap (no cap test changes) and
//     in no other object's (the contracted caps apart); a dilation keeps a point's length and fixes its centre;
//   * a walk's step follows the coordinates at least 1/32 of the strongest, and at most kWalkWidth of them;
//   * a walk's step on a device: every micro program it wakes packed once, turned in one dispatch (compute's kernel,
//     here its arithmetic in doubles), the images put back together exactly as each is on the CPU, forward and undone
//     (each program carrying into the concept too); and, built with compute's GPU (SYNAPTIC_QPU) where the process has
//     one (QPU=any: a software one), on it, to a float's rounding;
//   * the space's names: a phrase found as itself, else by its base name; an alias read as its concept.
#include <algorithm>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "operators/build.hpp"
#include "operators/gpu.hpp"
#include "operators/concept.hpp"
#include "operators/fast.hpp"
#include "operators/operator.hpp"
#include "operators/program.hpp"
#include "operators/turn.hpp"

static int fails = 0, checks = 0;
#define CHECK(c)                                                                          \
  do {                                                                                    \
    ++checks;                                                                             \
    if (!(c)) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c), ++fails;           \
  } while (0)

using namespace operators;
using Pairs = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
namespace cga = compute::conformal;

namespace {

Pairs drawFacts(std::mt19937_64& rng, std::uint32_t concepts, std::size_t n, bool hub) {
  n = std::min<std::size_t>(n, hub ? 3 * (concepts - 1) - 3 : concepts * (concepts - 1) / 2);   // no more than there can be
  std::set<std::pair<std::uint32_t, std::uint32_t>> fs;
  while (fs.size() < n) {
    const std::uint32_t s = std::uint32_t(rng() % concepts), o = hub ? std::uint32_t(rng() % 3) : std::uint32_t(rng() % concepts);
    if (s != o) fs.insert({s, o});
  }
  return Pairs(fs.begin(), fs.end());
}
std::set<std::uint32_t> setOf(const std::vector<std::uint32_t>& v) { return std::set<std::uint32_t>(v.begin(), v.end()); }

void programsRecallAndAgree() {
  std::mt19937_64 rng(21);
  Space space;
  for (int round = 0; round < 12; ++round) {
    const std::uint32_t C = 8 + std::uint32_t(rng() % 40);
    const Pairs fs = drawFacts(rng, C, 5 + rng() % 40, round % 3 == 0);
    Turn turn;
    const OperatorProgram p = programOf(Name{"v", "", false}, fs, 0, 0, &turn);
    // every fact recalled
    bool recalled = true;
    for (const auto& [s, o] : fs) recalled = recalled && test(p, space, s, o);
    CHECK(recalled);
    // the three reads agree, everywhere in the program's frame
    bool agree = true;
    for (const auto& [a, xa] : p.points) {
      std::set<std::uint32_t> want;
      for (const auto& [t, S] : p.caps)
        if (t != a && test(p, space, a, t)) want.insert(t);
      agree = agree && setOf(carry(p, space, a)) == want;
    }
    for (const auto& [t, S] : p.caps) {
      std::set<std::uint32_t> want;
      for (const auto& [a, xa] : p.points)
        if (a != t && test(p, space, a, t)) want.insert(a);
      agree = agree && setOf(carriedInto(p, space, t)) == want;
    }
    CHECK(agree);
    // a versor: undone gives every point back, keeps inner products; the written reflections act as the rotation
    double back = 0, kept = 0, written = 0;
    const Versor V = versorOf(turn);
    for (std::size_t i = 0; i < p.points.size(); ++i) {
      const Vec& x = p.points[i].second;
      const Vec y = p.act(x), z = p.act(y, true);
      for (std::size_t k = 0; k < x.size(); ++k) back = std::max(back, std::fabs(z[k] - x[k]));
      const Vec& x2 = p.points[(i + 1) % p.points.size()].second;
      kept = std::max(kept, std::fabs(cga::inner(p.act(x), p.act(x2)) - cga::inner(x, x2)));
      const Vec w = cga::image(V, x);
      for (std::size_t k = 0; k < x.size(); ++k) written = std::max(written, std::fabs(w[k] - y[k]));
    }
    CHECK(back < 1e-9);
    CHECK(kept < 1e-9);
    CHECK(written < 1e-9);
    // a cap made about mapped points holds every one
    std::vector<Vec> ys;
    for (const auto& [a, x] : p.points) ys.push_back(p.act(x));
    const Vec cap = capAround(ys, p.D);
    bool holds = true;
    for (const Vec& y : ys) holds = holds && cga::inside(y, cap);
    CHECK(holds);
  }
}

// A concept's own program, three dimensions at most, against the operator's whole program at that concept.
void conceptProgramsAreTheWhole() {
  std::mt19937_64 rng(22);
  Space space;
  for (int round = 0; round < 10; ++round) {
    const std::uint32_t C = 6 + std::uint32_t(rng() % 25);
    const Pairs fs = drawFacts(rng, C, 4 + rng() % 30, round % 2 == 1);
    std::set<std::uint32_t> named;
    for (const auto& [s, o] : fs) named.insert(s), named.insert(o);
    for (const std::uint32_t c : named) {
      Pairs mine;   // the facts naming c
      for (const auto& f : fs)
        if (f.first == c || f.second == c) mine.push_back(f);
      const ConceptTurn t = compileConcept(mine, c);
      const OperatorProgram whole = programOf(Name{"v", "", false}, mine, 0, 0, nullptr, nullptr, &c);
      CHECK(setOf(t.carry(c)) == setOf(carry(whole, space, c)));
      // what is carried into c's cap, by the facts naming c
      std::set<std::uint32_t> into;
      for (const auto& [a, x] : whole.points)
        if (a != c && test(whole, space, a, c)) into.insert(a);
      std::set<std::uint32_t> mineInto;
      for (const auto& [a, x] : whole.points)
        if (a != c && t.test(a, c)) mineInto.insert(a);
      CHECK(mineInto == into);
      // as the store compiles it when it is read (no numbers are stored: from c's objects alone), it carries c alike
      Pairs own;
      for (const auto& f : mine)
        if (f.first == c) own.push_back(f);
      if (!own.empty()) CHECK(setOf(compileConcept(own, c).carry(c)) == setOf(t.carry(c)));
    }
  }
}

// Composition: Then, Closure, and an operator's chain against stepwise application.
void compositions() {
  std::mt19937_64 rng(23);
  Space space;
  for (int round = 0; round < 8; ++round) {
    const std::uint32_t C = 10 + std::uint32_t(rng() % 20);
    const Pairs fv = drawFacts(rng, C, 8 + rng() % 20, false), fw = drawFacts(rng, C, 8 + rng() % 20, false);
    const OperatorProgram pv = programOf(Name{"v", "", false}, fv, 0, 0), pw = programOf(Name{"w", "", false}, fw, 0, 0);
    const program::Resolver res = [&](const Name& n, std::uint32_t c) -> const OperatorProgram* {
      const OperatorProgram& p = n.verb == "v" ? pv : pw;
      return p.pointOf(c) || p.capOf(c) ? &p : nullptr;
    };
    const auto V = std::make_shared<const program::Operator>(Name{"v", "", false}, res, space);
    const auto W = std::make_shared<const program::Operator>(Name{"w", "", false}, res, space);
    const program::Then VW(V, W);
    for (std::uint32_t x = 0; x < C; ++x) {
      std::set<std::uint32_t> want;   // w after v: every concept w carries what v carried x into
      for (const std::uint32_t y : V->carry(x))
        for (const std::uint32_t z : W->carry(y)) want.insert(z);
      CHECK(setOf(VW.carry(x)) == want);
      std::set<std::uint32_t> back;   // and back: what v carries into what w carries into x
      for (const std::uint32_t y : W->carriedInto(x))
        for (const std::uint32_t z : V->carriedInto(y)) back.insert(z);
      CHECK(setOf(VW.carriedInto(x)) == back);
    }
    // the closure: what applying v again and again reaches, from each concept
    const program::Closure closure(V, space);
    for (std::uint32_t x = 0; x < C; ++x) {
      std::set<std::uint32_t> seen = {x}, front = {x}, want;
      while (!front.empty()) {
        std::set<std::uint32_t> next;
        for (const std::uint32_t y : front)
          for (const std::uint32_t z : V->carry(y))
            if (seen.insert(z).second) next.insert(z), want.insert(z);
        front = std::move(next);
      }
      std::set<std::uint32_t> got;
      for (const auto& [c, steps] : closure.reach(x)) got.insert(c);
      CHECK(got == want);
    }
  }
  // an operator's chain: a line of facts a -> b -> c -> d reaches each in turn, and nothing off the line
  {
    const Pairs line = {{0, 1}, {1, 2}, {2, 3}, {5, 6}};
    const OperatorProgram p = programOf(Name{"v", "", false}, line, 0, 0);
    Space s;
    const auto reached = chain(p, s, 0);
    std::map<std::uint32_t, std::size_t> steps(reached.begin(), reached.end());
    CHECK(steps.size() == 3 && steps[1] == 1 && steps[2] == 2 && steps[3] == 3);
    CHECK(!steps.count(5) && !steps.count(6));
    CHECK(chain(p, s, 99).empty());   // a concept the program does not name: nothing
  }
}

// The fused path against the exact one: the same concepts, every start and every target.
void fastIsExact() {
  std::mt19937_64 rng(24);
  Space space;
  for (int round = 0; round < 10; ++round) {
    const std::uint32_t C = 8 + std::uint32_t(rng() % 40);
    const Pairs fs = drawFacts(rng, C, 5 + rng() % 40, round % 3 == 0);
    const OperatorProgram p = programOf(Name{"v", "", false}, fs, 0, 0);
    fast::Packed f = fast::pack(p, p.D);
    std::vector<std::uint32_t> starts;
    for (std::uint32_t c = 0; c < C; ++c) starts.push_back(c);
    const auto many = fast::carryMany(p, f, starts);
    bool same = many.size() == starts.size();
    for (std::size_t i = 0; same && i < starts.size(); ++i) same = setOf(many[i]) == setOf(carry(p, space, starts[i]));
    CHECK(same);
    bool sameInto = true;
    for (const auto& [t, S] : p.caps) sameInto = sameInto && setOf(fast::carriedIntoFast(p, f, t)) == setOf(carriedInto(p, space, t));
    CHECK(sameInto);
    const std::string path = "test_engine_" + std::to_string(round) + ".fast";
    fast::save(f, path);
    fast::Packed g;
    CHECK(fast::load(g, path));
    std::remove(path.c_str());
    const auto again = fast::carryMany(p, g, starts);
    bool reloaded = again.size() == many.size();
    for (std::size_t i = 0; reloaded && i < many.size(); ++i) reloaded = setOf(again[i]) == setOf(many[i]);
    CHECK(reloaded);
  }
  fast::Packed none;
  CHECK(!fast::load(none, "no-such-file.fast"));
}

double dot(const Point& a, const Point& b) {
  double t = 0;
  for (const auto& [k, v] : a)
    if (const auto it = b.find(k); it != b.end()) t += v * it->second;
  return t;
}
void carriedPoints() {
  std::mt19937_64 rng(25);
  Space space;
  for (int round = 0; round < 10; ++round) {
    const std::uint32_t C = 6 + std::uint32_t(rng() % 25);
    const Pairs fs = drawFacts(rng, C, 4 + rng() % 30, round % 2 == 1);
    std::set<std::uint32_t> named;
    for (const auto& [a, b] : fs) named.insert(a), named.insert(b);
    for (const std::uint32_t c : named) {
      Pairs mine;
      for (const auto& f : fs)
        if (f.first == c || f.second == c) mine.push_back(f);
      const ConceptTurn t = compileConcept(mine, c);
      // a rotation: every image unit, images of two axes square to one another (as the axes are)
      std::vector<Point> img;
      std::vector<std::uint32_t> held = {c};
      held.insert(held.end(), t.objects.begin(), t.objects.end());
      held.insert(held.end(), t.subjects.begin(), t.subjects.end());
      std::sort(held.begin(), held.end()), held.erase(std::unique(held.begin(), held.end()), held.end());
      for (const std::uint32_t x : held) {
        Point P;
        for (const auto& [axis, w] : t.image(x)) P[axis] = w;
        img.push_back(P);
      }
      bool rotation = true;
      for (std::size_t i = 0; i < img.size(); ++i)
        for (std::size_t j = 0; j < img.size(); ++j) rotation = rotation && std::fabs(dot(img[i], img[j]) - (i == j ? 1.0 : 0.0)) < 1e-9;
      CHECK(rotation);
      // the concept's image on its objects, one positive depth each; its inverse image on its subjects
      Point fwd, bwd;
      for (const auto& [axis, w] : t.image(c)) fwd[axis] = w;
      for (const auto& [axis, w] : t.image(c, true)) bwd[axis] = w;
      bool onObjects = true;
      for (const std::uint32_t o : t.objects)
        if (o != c) onObjects = onObjects && fwd[o] > 0 && std::fabs(fwd[o] - fwd[t.objects.front() == c && t.objects.size() > 1 ? t.objects[1] : t.objects.front()]) < 1e-12;
      CHECK(onObjects);
      bool onSubjects = true;
      for (const std::uint32_t x : t.subjects)
        if (!t.isObject(x)) onSubjects = onSubjects && bwd[x] > 0;
      CHECK(onSubjects);
    }
    // composition: Then carries a point as one mapping after the other, and back as each undone in reverse
    const OperatorProgram pv = programOf(Name{"v", "", false}, fs, 0, 0), pw = programOf(Name{"w", "", false}, drawFacts(rng, C, 4 + rng() % 30, false), 0, 0);
    const program::Resolver res = [&](const Name& n, std::uint32_t x) -> const OperatorProgram* {
      const OperatorProgram& p = n.verb == "v" ? pv : pw;
      return p.pointOf(x) ? &p : nullptr;
    };
    const auto V = std::make_shared<const program::Operator>(Name{"v", "", false}, res, space);
    const auto W = std::make_shared<const program::Operator>(Name{"w", "", false}, res, space);
    const program::Then VW(V, W);
    const Point start = {{fs.front().first, 1.0}};
    const Point two = VW.carried(start), each = W->carried(V->carried(start));
    double diff = 0;
    for (const auto& [k, v] : two) diff = std::max(diff, std::fabs(v - (each.count(k) ? each.at(k) : 0.0)));
    for (const auto& [k, v] : each) diff = std::max(diff, std::fabs(v - (two.count(k) ? two.at(k) : 0.0)));
    CHECK(diff < 1e-12);
    {
      const std::vector<std::uint32_t> on = {fs.front().first};
      const Point f = unitOf(VW.fused(on)(start));
      double d = 0;
      for (const auto& [k, v] : f) d = std::max(d, std::fabs(v - (two.count(k) ? two.at(k) : 0.0)));
      for (const auto& [k, v] : two) d = std::max(d, std::fabs(v - (f.count(k) ? f.at(k) : 0.0)));
      CHECK(d < 1e-12);
      const Fused A = V->fused(on), B = W->fused(A.reach());
      const Point chained = A.then(B)(start), inTurn = B(A(start));
      double e = 0;
      for (const auto& [k, v] : chained) e = std::max(e, std::fabs(v - (inTurn.count(k) ? inTurn.at(k) : 0.0)));
      CHECK(e < 1e-12 && chained.size() == inTurn.size());
      const program::Closure closure(V, space);
      const auto reached = closure.reach(fs.front().first);
      const auto depth = closure.walk(fs.front().first, reached);
      const Point one = V->carried(start);
      bool first = true, within = true;
      for (const auto& [c, n] : reached) {
        if (n == 1) first = first && depth.count(c) && std::fabs(depth.at(c) - (one.count(c) ? one.at(c) : 0.0)) < 1e-12;
        within = within && (!depth.count(c) || std::fabs(depth.at(c)) <= 1 + 1e-12);
      }
      CHECK(first && within);
      for (const auto& [c, d2] : depth) CHECK(std::find_if(reached.begin(), reached.end(), [&](const auto& r) { return r.first == c; }) != reached.end());
    }
    {
      program::Composed w(start);
      w.then({{Name{"v", "", false}, V->fused(program::followed(w.at()))}});
      w.then({{Name{"w", "", false}, W->fused(program::followed(w.at()))}});
      const Point f = unitOf(w.fused()(w.points.front()));
      double d = 0;
      for (const auto& [k, v] : w.at()) d = std::max(d, std::fabs(v - (f.count(k) ? f.at(k) : 0.0)));
      for (const auto& [k, v] : f) d = std::max(d, std::fabs(v - (w.at().count(k) ? w.at().at(k) : 0.0)));
      CHECK(d < 1e-12);
      bool ways = true;
      for (const auto& [c, v] : w.at()) {
        const auto way = w.decompose(c);
        if (way.empty()) {
          ways = ways && c == fs.front().first;   // only the start is where it was
          continue;
        }
        ways = ways && way.front().from == fs.front().first && way.back().to == c && way.size() <= 2;
        for (std::size_t h = 1; h < way.size(); ++h) ways = ways && way[h].from == way[h - 1].to;
      }
      CHECK(ways);
    }
    const Point backTwo = VW.carried(start, true), backEach = V->carried(W->carried(start, true), true);
    CHECK(std::fabs(dot(backTwo, backEach) - (backTwo.empty() ? 0.0 : 1.0)) < 1e-9);
    // a whole program's image of a concept is its act on the concept's point, on the concepts' axes
    const std::uint32_t x = pv.points.front().first;
    const Point im = imageOf(pv, x);
    const Vec Y = pv.act(*pv.pointOf(x));
    double n = 0;
    for (std::size_t j = 0; j + 1 < Y.size(); ++j) n += Y[j] * Y[j];
    CHECK(std::fabs(dot(im, im) - n) < 1e-9);
  }
}

// The kernel's arithmetic (compute/webgpu/kernels.hpp, kTurns), in doubles: what a device gives back.
bool kernelInDoubles(const std::vector<float>& rec, const std::vector<std::uint32_t>& items, std::vector<float>& du) {
  du.assign(items.size() * 2, 0.0f);
  for (std::size_t t = 0; t * 2 < items.size(); ++t) {
    const float* x = &rec[items[2 * t] * compute::qpu::kernels::kTurnFloats];
    const std::uint32_t code = items[2 * t + 1];
    const std::size_t k = std::size_t(x[0]), v = std::size_t(x[1]);
    const double ind[3] = {double(code & 1), double((code >> 1) & 1), double((code >> 2) & 1)};
    double p[3] = {}, cv[3] = {}, rv[3] = {}, dy[3] = {}, d[3] = {};
    for (std::size_t i = 0; i < k; ++i) p[i] = x[2 + 3 * i] * ind[0] + x[3 + 3 * i] * ind[1] + x[4 + 3 * i] * ind[2];
    for (std::size_t j = 0; j < v; ++j)
      for (std::size_t i = 0; i < k; ++i) cv[j] += x[11 + 3 * j + i] * p[i];
    for (std::size_t i = 0; i < v; ++i)
      for (std::size_t j = 0; j < v; ++j) rv[i] += ((code & 8) ? x[20 + 3 * j + i] : x[20 + 3 * i + j]) * cv[j];
    for (std::size_t j = 0; j < v; ++j)
      for (std::size_t i = 0; i < k; ++i) dy[i] += (rv[j] - cv[j]) * x[11 + 3 * j + i];
    for (std::size_t i = 0; i < k; ++i)
      for (int a = 0; a < 3; ++a) d[a] += dy[i] * x[2 + 3 * i + a];
    for (int a = 0; a < 3; ++a) du[4 * t + a] = float(d[a]);
  }
  return true;
}
// A walk's step follows at most kWalkWidth coordinates, the strongest, and every one at least 1/32 of the strongest.
void walkWidth() {
  Point P;
  for (std::uint32_t i = 0; i < 10000; ++i) P[i] = 1.0 + (i % 997) * 1e-3;   // 10,000 coordinates, all above the floor
  P[20000] = 1e-3;                                                           // and one under it
  const auto on = program::followed(P);
  bool strongest = on.size() == program::kWalkWidth && std::is_sorted(on.begin(), on.end());
  double least = 1e9;
  for (std::uint32_t x : on) least = std::min(least, P.at(x));
  for (const auto& [x, w] : P)
    if (!std::binary_search(on.begin(), on.end(), x)) strongest = strongest && w <= least;
  CHECK(strongest);
  Point Q = {{1, 1.0}, {2, 0.5}, {3, 0.01}};
  CHECK(program::followed(Q) == std::vector<std::uint32_t>({1, 2}));
}

void dilations() {
  for (std::uint32_t N = 1; N <= 9; ++N) {
    Pairs fs;
    for (std::uint32_t i = 1; i <= N; ++i) fs.push_back({0, i});
    const ConceptTurn t = compileConcept(fs, 0);
    const double rho = std::acos(1 / std::sqrt(double(N)));
    for (std::uint32_t o = 1; o <= N; ++o) {
      const double lambda = t.lambdaToward(o);
      if (N < 3) {
        CHECK(lambda == 1.0);
        continue;
      }
      CHECK(std::fabs(lambda - std::tan(M_PI / 8) / std::tan(rho / 2)) < 1e-12);
      Point img;
      for (const auto& [a, w] : t.image(0)) img[a] = w;
      const Point d = dilatedAbout(img, o, lambda);
      double n = 0;
      for (const auto& [a, w] : d) n += w * w;
      CHECK(std::fabs(n - 1) < 1e-12 && std::fabs(d.at(o) - std::cos(M_PI / 4)) < 1e-12 && d.at(o) >= t.cosO);
      bool apart = true;
      for (std::uint32_t x = 1; x <= N; ++x)
        if (x != o) apart = apart && d.at(x) < t.cosO;
      CHECK(apart);
    }
  }
  const Point e = dilatedAbout({{7, 2.0}}, 7, 0.3);   // its centre fixed
  CHECK(e.size() == 1 && std::fabs(e.at(7) - 2.0) < 1e-15);
}

void objectCaps() {
  std::mt19937_64 rng(37);
  for (int round = 0; round < 30; ++round) {
    const std::uint32_t C = 6 + std::uint32_t(rng() % 25);
    const Pairs fs = drawFacts(rng, C, 4 + rng() % 30, round % 2 == 1);
    std::set<std::uint32_t> named;
    for (const auto& [a, b] : fs) named.insert(a), named.insert(b);
    for (const std::uint32_t c : named) {
      Pairs own;
      for (const auto& f : fs)
        if (f.first == c) own.push_back(f);
      if (own.empty()) continue;
      const ConceptTurn t = compileConcept(own, c);
      if (!t.capO) continue;
      if (!t.isObject(c)) CHECK(std::fabs(t.cosO - 1 / std::sqrt(double(t.objects.size()))) < 1e-12);
      bool rim = true, none = true;
      for (const std::uint32_t o : t.objects) {
        if (o == c) continue;
        rim = rim && t.test(c, o);
        for (const auto& [a, w] : t.image(c))
          if (a == o) rim = rim && std::fabs(w - t.cosO) < 1e-12;   // on the rim: its coordinate is the cap's cos rho
        for (const std::uint32_t x : named)
          if (x != c && x != o) none = none && !t.test(x, o);
      }
      CHECK(rim && none);
    }
  }
}

void walkOnDevice() {
  std::mt19937_64 rng(31);
  std::vector<OperatorProgram> programs;   // a concept's micro program, and those carrying into it
  std::vector<std::pair<const OperatorProgram*, std::uint32_t>> at;
  for (int round = 0; round < 40; ++round) {
    const std::uint32_t C = 6 + std::uint32_t(rng() % 25);
    const Pairs fs = drawFacts(rng, C, 4 + rng() % 30, round % 2 == 1);
    std::set<std::uint32_t> named;
    for (const auto& [a, b] : fs) named.insert(a), named.insert(b);
    for (const std::uint32_t c : named) {
      Pairs mine, own;
      for (const auto& f : fs) {
        if (f.first == c || f.second == c) mine.push_back(f);
        if (f.first == c) own.push_back(f);
      }
      OperatorProgram p;
      p.turned = std::make_shared<ConceptTurn>(compileConcept(own.empty() ? mine : own, c));
      for (const auto& [s, o] : fs)
        if (o == c && s != c) {
          Pairs theirs;
          for (const auto& f : fs)
            if (f.first == s) theirs.push_back(f);
          p.into.push_back(std::make_shared<ConceptTurn>(compileConcept(theirs, s)));
        }
      programs.push_back(std::move(p));
    }
  }
  for (std::size_t i = 0; i < programs.size(); ++i) {
    const ConceptTurn& t = *programs[i].turned;
    at.push_back({&programs[i], t.c});
    for (std::uint32_t o : t.objects) at.push_back({&programs[i], o});
    for (std::uint32_t s : t.subjects) at.push_back({&programs[i], s});
  }
  const auto worst = [&](bool back) {
    std::vector<Point> want;
    for (const auto& [p, x] : at) want.push_back(imageOf(*p, x, back));
    const std::vector<Point> got = imagesOf(at, back);
    double w = 0;
    for (std::size_t i = 0; i < at.size(); ++i) {
      for (const auto& [k, v] : want[i]) w = std::max(w, std::fabs(v - (got[i].count(k) ? got[i].at(k) : 0.0)));
      for (const auto& [k, v] : got[i]) w = std::max(w, std::fabs(v - (want[i].count(k) ? want[i].at(k) : 0.0)));
    }
    return w;
  };
  turner() = kernelInDoubles;   // the records and the items as a device reads them, its answers put back together
  CHECK(worst(false) < 1e-6 && worst(true) < 1e-6);
  turner() = nullptr;
  if (const std::string gpu = useGpu(); !gpu.empty()) {
    const double f = worst(false), b = worst(true);
    std::printf("  a walk's step on %s: %zu turns in one dispatch, within %.1e of the CPU forward, %.1e undone\n", gpu.c_str(), at.size(), f, b);
    CHECK(f < 1e-5 && b < 1e-5);
    turner() = nullptr;
  }
}

void names() {
  Space s;
  s.concepts = {{"dead organisms", "organisms", "dead organisms"}, {"organisms", "organisms", "Organisms"}, {"plants", "plants", "plants"}};
  s.aliases = {{"flora", "plants"}};
  s.index();
  CHECK(s.named("dead organisms", "organisms") == std::vector<std::uint32_t>({0}));
  CHECK(s.named("living organisms", "organisms") == std::vector<std::uint32_t>({0, 1}));   // by its base name
  CHECK(s.named("flora", "flora") == std::vector<std::uint32_t>({2}));                     // an alias
  CHECK(s.named("rocks", "rocks").empty());
}

}  // namespace

int main() {
  programsRecallAndAgree();
  conceptProgramsAreTheWhole();
  compositions();
  fastIsExact();
  carriedPoints();
  objectCaps();
  dilations();
  walkWidth();
  walkOnDevice();
  names();
  if (fails) std::printf("engine: %d of %d checks failed\n", fails, checks);
  else std::printf("engine: %d checks passed\n", checks);
  return fails ? 1 : 0;
}
