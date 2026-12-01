// qecga/nsphere.hpp -- knowledge as conformal mappings of S^n (the owner, 2026-12-01): concepts are points of S^15 (null
// vectors of R^{16,1}, compute/qecga/sphere.hpp), each with its cap; a fact "s v o" is carried by its verb's sense for o
// -- the rotor from the conformal blend of that sense's subjects to o, then the dilation about o just strong enough to
// carry every one of them into o's cap (conformal mappings, not rotations only: one mapping carries many points into
// one cap; how strongly it contracts is geometry, never a count). Answering is applying those versors: "s v ?" is each
// sense of v applied to s, answered by the objects whose cap holds where it lands; "? v o" by the concepts the sense of
// (v, o) carries into o's cap; "s v o?" is that cap test. Points are found by the owner's gradient seek (2026-11-30): a
// subject turned by a rotor toward the blend of its frame point and its fellow subjects, by a part of the way it
// learns, until no point moves farther than the narrowest cap -- the concept agents doing it the kind tree's families
// (`family`); a session places what was read since the settle the same way, the settled points held (placeUnsettled).
// Adaptive S^n: a sense whose basin holds a concept no fact of it says (a stranger) is tested in S^31, S^63, ... for
// as long as each doubling takes strangers away (OP_LIFT), and parted where one still does (OP_SPLIT); a concept's
// frame point (its key's place, in any dimension) is where it starts, never what it means.
//
// Why S^15 and not S^2: a rotation carries one point to one place, so on S^2 a verb's senses either collapse their
// subjects onto one point or, as dilations, carry thousands of unrelated concepts into a cap; on S^15 a dilated sense
// carries a few (measured on the golden store, 2026-12-01: median 8 concepts beside its own subjects).
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "qecga/agents.hpp"
#include "qecga/sphere.hpp"

namespace qecga::nsphere {
namespace sp = qecga::sphere;

constexpr std::size_t kDims = 16;            // the base dimension by default: S^15, a direction of R^16 (any n >= 3 works)
constexpr const char* kPointsPath = "q/n";   // the points that moved from their frame points (the rest are frames)
constexpr const char* kAdaptedPath = "q/a";  // the senses' adaptation (the dimension each was tested in, its parts)
constexpr double kRho = 0.005;               // a cap's radius: the floor a capsule's cap starts at

// A null vector of weight 1 (the conformal point of a direction), and the cap test's depth: >= 0 inside.
inline sp::Vec normed(sp::Vec X) {
  const double w = X.back();
  if (std::fabs(w) > 1e-300)
    for (double& v : X) v /= w;
  return X;
}
inline double depth(const sp::Vec& X, const sp::Vec& S) { return sp::inner(normed(X), S); }
inline sp::Vec plus(sp::Vec a, const sp::Vec& b) {
  for (std::size_t i = 0; i < a.size(); ++i) a[i] += b[i];
  return a;
}
// the conformal distance of two points (weight 1): <X, Y> = cos(theta) - 1
inline double apart(const sp::Vec& X, const sp::Vec& Y) { return std::acos(std::clamp(sp::inner(X, Y) + 1, -1.0, 1.0)); }

struct Fact {
  std::uint32_t s, o;
  std::uint32_t verb;   // a verb and its polarity: predicate * 2 + denied ("not v" an operator of its own)
};
inline std::uint32_t verbKey(std::uint16_t p, bool denied) { return std::uint32_t(p) * 2 + (denied ? 1 : 0); }

class Geometry {
 public:
  explicit Geometry(std::size_t dims = kDims) : base(std::max<std::size_t>(3, dims)) {}
  std::size_t base;             // the dimension the points live in: S^(base-1), as settled (or as the store says)
  std::vector<std::uint64_t> ids;
  std::unordered_map<std::uint64_t, std::uint32_t> at;
  std::vector<sp::Vec> X;       // each concept's point (weight 1)
  std::vector<Fact> facts;
  // each concept's family (its kind tree's root, live::familiesOf): the concept agent that owns it in a settle --
  // grouped by meaning, never by a hash of its key; a concept no family is given for is owned with the others so
  std::unordered_map<std::uint64_t, std::uint32_t> family;

  // Every concept and fact, as each is read (a concept's key, then its facts: predicate, object, polarity).
  void add(std::uint64_t id) {
    if (at.count(id)) return;
    at[id] = std::uint32_t(ids.size()), ids.push_back(id);
    X.push_back(sp::point(sp::placeOf(id, base)));
    placed.push_back(0);
  }
  std::vector<char> placed;     // each point: placed by the store's settle (q/n)
  void fact(std::uint64_t s, std::uint16_t p, std::uint64_t o, bool denied) {
    add(s), add(o);
    if (s != o) facts.push_back({at[s], at[o], verbKey(p, denied)});
  }
  // The senses: each (verb, object) and its subjects; each verb's objects.
  void index() {
    subjects_.clear(), objects_.clear(), versors_.clear(), basins_.clear(), adapted_.clear(), lifted_.clear(), liftedRows_.clear(), panels_.clear();
    bySubject_.assign(X.size(), {}), byObject_.assign(X.size(), {});
    for (std::uint32_t k = 0; k < facts.size(); ++k)
      subjects_[{facts[k].verb, facts[k].o}].push_back(facts[k].s), bySubject_[facts[k].s].push_back(k), byObject_[facts[k].o].push_back(k);
    for (auto& [k, ss] : subjects_) {
      std::sort(ss.begin(), ss.end()), ss.erase(std::unique(ss.begin(), ss.end()), ss.end());
      objects_[k.first].push_back(k.second);
    }
  }
  const std::vector<std::uint32_t>& factsOf(std::uint32_t s) const { static const std::vector<std::uint32_t> none; return s < bySubject_.size() ? bySubject_[s] : none; }
  const std::vector<std::uint32_t>& factsInto(std::uint32_t o) const { static const std::vector<std::uint32_t> none; return o < byObject_.size() ? byObject_[o] : none; }
  // a fact states "s verb o" (incidence: the facts of s, read)
  bool states(std::uint32_t s, std::uint32_t verb, std::uint32_t o) const {
    for (std::uint32_t k : factsOf(s))
      if (facts[k].verb == verb && facts[k].o == o) return true;
    return false;
  }
  // the sense of (verb, o) carries concept i into o's cap -- the fused test, then the sense agent's program (lift, split,
  // and the test again in the adapted sense)
  bool holdsAdapted(std::uint32_t verb, std::uint32_t o, std::uint32_t i) {
    if (!subjectsOf(verb, o) || carries(verb, o, i) < 0) return false;
    lift(verb, o), splitDown(verb, o);
    return adaptedDepth(verb, o, i) >= 0;
  }
  const std::vector<std::uint32_t>* objectsOf(std::uint32_t verb) const {
    const auto it = objects_.find(verb);
    return it == objects_.end() ? nullptr : &it->second;
  }
  const std::vector<std::uint32_t>* subjectsOf(std::uint32_t verb, std::uint32_t o) const {
    const auto it = subjects_.find({verb, o});
    return it == subjects_.end() ? nullptr : &it->second;
  }
  sp::Vec cap(std::uint32_t i) const { return sp::rim(sp::direction(X[i]), kRho); }

  // ---- a sense split by incidence: its parts, each a rotor and dilation carrying its own subjects into the cap and no
  // concept no fact says. A part's basin is the cap about its subjects' blend that its versor carries into the object's
  // cap (the rotor carries the blend to the object, the dilation contracts the cap of its farthest subject into the
  // object's); a subject joins a part only where the joined basin holds no other concept, else it is a part of its own.
  // A sense's basin: the cap about its subjects' blend B whose points it carries into the object's cap. The rotor turns
  // X to the angle theta from the object that X has from B; the dilation takes theta to theta' with
  // tan(theta'/2) = k tan(theta/2). So the cap test of the carried point is read from <X, B> alone -- the fused cap test,
  // the same verdict and depth as applying the versor (tests/test_nsphere.cpp checks it), one inner product.
  struct Basin {
    sp::Vec B;
    double k2 = 1;          // the dilation's contraction, squared (1: a rotor alone)
  };
  Basin basinOf(const std::vector<std::uint32_t>& ss) const {
    sp::Vec b(base + 1, 0);
    for (std::uint32_t s : ss) b = plus(b, X[s]);
    Basin out{sp::point(sp::direction(b)), 1};
    double far = 0;
    for (std::uint32_t s : ss) far = std::max(far, apart(X[s], out.B));
    if (far > kRho * 0.999) {
      const double k = std::tan(kRho * 0.999 / 2) / std::tan(far / 2);
      out.k2 = k * k;
    }
    return out;
  }
  static double fusedDepth(const Basin& b, const sp::Vec& P) {   // P a point of weight 1
    static const double cosRho = std::cos(kRho);
    const double c = std::clamp(sp::inner(P, b.B) + 1, -1.0, 1.0);   // cos theta
    const double t2 = (1 - c) / std::max(1 + c, 1e-300) * b.k2;       // tan^2(theta'/2)
    return (1 - t2) / (1 + t2) - cosRho;                              // cos theta' - cos rho
  }

  // The sense of a verb for an object: the rotor from its subjects' conformal blend to the object, then the dilation
  // about the object just strong enough to carry every subject into the object's cap.
  const sp::Map& sense(std::uint32_t verb, std::uint32_t o) {
    const auto key = std::pair{verb, o};
    if (const auto it = versors_.find(key); it != versors_.end()) return it->second;
    return versors_[key] = versorFor(*subjectsOf(verb, o), o);
  }
  sp::Map versorFor(const std::vector<std::uint32_t>& ss, std::uint32_t o) const {
    const sp::Vec c = sp::direction(X[o]);
    sp::Vec b(base + 1, 0);
    for (std::uint32_t s : ss) b = plus(b, X[s]);
    const sp::Versor R = sp::rotorBetween(sp::direction(b), c);
    double far = 0;   // the farthest a subject lies from the object once turned
    for (std::uint32_t s : ss) far = std::max(far, apart(normed(R(X[s])), X[o]));
    double lambda = 0;
    if (far > kRho * 0.999) lambda = contract() * std::log(std::tan(far / 2) / std::tan(kRho * 0.999 / 2));
    return sp::Map::of(sp::compose(sp::dilation(c, lambda), R), base + 1);
  }
  // Whether the sense of (verb, o) carries concept i into o's cap, and how deep (and where: P, where given).
  double carries(std::uint32_t verb, std::uint32_t o, std::uint32_t i, sp::Vec* P = nullptr) {
    if (P) *P = normed(sense(verb, o)(X[i]));   // the carried point itself, where a composition needs it
    return fusedDepth(basin(verb, o), X[i]);
  }
  const Basin& basin(std::uint32_t verb, std::uint32_t o) {
    const auto key = std::pair{verb, o};
    if (const auto it = basins_.find(key); it != basins_.end()) return it->second;
    return basins_[key] = basinOf(*subjectsOf(verb, o));
  }
  // every concept the sense of (verb, o) carries into o's cap, with its depth: one inner product a concept (the fused
  // cap test over the points, in turn -- vectorized by the compiler, and by WebAssembly's SIMD in a browser)
  template <class Each>
  void eachCarried(std::uint32_t verb, std::uint32_t o, Each&& each) {
    // the fused cap test of every point, in chunks on the lanes (each its own depths), then said in the points' order
    std::vector<double> depth(X.size(), -2);
    const Basin& b = basin(verb, o);
    overPoints(X.size(), [&](std::size_t lo, std::size_t hi) {
      for (std::size_t i = lo; i < hi; ++i) depth[i] = fusedDepth(b, X[i]);
    });
    for (std::uint32_t i = 0; i < X.size(); ++i)
      if (depth[i] >= 0) each(i, depth[i]);
  }
  // A fused kernel over every point, in chunks each claimed by a lane (qecga/agents.hpp: no lock, spin-wait and
  // compare-exchange), each chunk writing only its own points' slots.
  template <class F>
  static void overPoints(std::size_t n, F&& f) {
    constexpr std::size_t kChunk = 2048;
    const std::size_t chunks = (n + kChunk - 1) / kChunk;
    Lanes::here().forEach(chunks, [&](std::size_t c) { f(c * kChunk, std::min(n, (c + 1) * kChunk)); });
  }
  // ---- adaptability during reasoning (a sense agent's program: OP_LIFT, OP_SPLIT, OP_BASIN). A sense whose basin
  // holds a stranger -- a concept no fact of it says -- is tested in a higher sphere: each concept's point lifted to
  // S^31 or S^63 as its settled direction and its key's frame direction in the coordinates added, in equal parts (room
  // from the frame, the settle's structure kept). It rises to the lowest sphere whose basin holds no stranger; where
  // even S^63's does, it is parted in two about its two farthest subjects, and each part again, until no part's basin
  // holds one. Adapting only ever takes away what a sense carries: its own subjects stay carried.
  // the strangers in a part's basin (none of its subjects, not its object), in key order
  struct LiftedPart {
    std::vector<std::uint32_t> ss;
    std::vector<float> B;
    double k2 = 1;
  };
  struct Adapted {
    std::size_t dims = 0;              // 0: not adapted yet
    bool clean = false;                // its basins hold no stranger
    std::vector<LiftedPart> parts;
  };
  // a concept's point lifted to dims (base: its settled direction itself)
  void liftRow(std::size_t c, std::size_t dims, float* row) const {
    const sp::Vec d = sp::direction(X[c]);
    if (dims == base) { for (std::size_t a = 0; a < base; ++a) row[a] = float(d[a]); return; }
    const sp::Vec f = sp::placeOf(ids[c], dims);
    double n = 0;
    for (std::size_t a = base; a < dims; ++a) n += f[a] * f[a];
    n = std::sqrt(std::max(n, 1e-300));
    const double h = std::sqrt(0.5);
    for (std::size_t a = 0; a < base; ++a) row[a] = float(h * d[a]);
    for (std::size_t a = base; a < dims; ++a) row[a] = float(h * f[a] / n);
  }
  // every point lifted, one table (a sense adapting tests them all for strangers), each row on a lane
  const float* liftedAll(std::size_t dims) {
    auto& L = lifted_[dims];
    if (L.size() != X.size() * dims) {
      L.assign(X.size() * dims, 0);
      overPoints(X.size(), [&](std::size_t lo, std::size_t hi) {
        for (std::size_t c = lo; c < hi; ++c) liftRow(c, dims, &L[c * dims]);
      });
    }
    return L.data();
  }
  // one point lifted: from the table where it is made, else that point alone (a question reads a few points of an
  // adapted sense; the session does not lift every point for them)
  const float* lifted(std::uint32_t i, std::size_t dims) {
    if (const auto it = lifted_.find(dims); it != lifted_.end() && it->second.size() == X.size() * dims) return &it->second[std::size_t(i) * dims];
    auto& row = liftedRows_[dims][i];
    if (row.size() != dims) row.resize(dims), liftRow(i, dims, row.data());
    return row.data();
  }
  static double dotf(const float* a, const float* b, std::size_t n) {   // vectorized (SIMD natively and in WebAssembly)
    float s = 0;
    for (std::size_t k = 0; k < n; ++k) s += a[k] * b[k];
    return double(s);
  }
  // a point lifted to dims, read where it is held: the row table, else the packed panels (gathered into buf), else made
  // alone (lifted) -- the same floats whichever holds it; the panels' read is the one safe on many lanes at once
  const float* rowOf(std::uint32_t i, std::size_t dims, float* buf) {
    if (const auto it = lifted_.find(dims); it != lifted_.end() && it->second.size() == X.size() * dims) return &it->second[std::size_t(i) * dims];
    if (const auto it = panels_.find(dims); it != panels_.end() && !it->second.empty()) {
      const float* P = it->second.data() + (std::size_t(i) / 8) * dims * 8 + i % 8;
      for (std::size_t k = 0; k < dims; ++k) buf[k] = P[k * 8];
      return buf;
    }
    return lifted(i, dims);
  }
  LiftedPart liftedPart(const std::vector<std::uint32_t>& ss, std::size_t dims) {
    LiftedPart p{ss, std::vector<float>(dims, 0), 1};
    std::vector<float> buf(dims);
    for (std::uint32_t s : ss) { const float* x = rowOf(s, dims, buf.data()); for (std::size_t a = 0; a < dims; ++a) p.B[a] += x[a]; }
    double n = 0; for (float v : p.B) n += double(v) * v;
    n = std::sqrt(std::max(n, 1e-300));
    for (float& v : p.B) v = float(v / n);
    double far = 0;
    for (std::uint32_t s : ss) far = std::max(far, std::acos(std::clamp(dotf(rowOf(s, dims, buf.data()), p.B.data(), dims), -1.0, 1.0)));
    if (far > kRho * 0.999) { const double k = std::tan(kRho * 0.999 / 2) / std::tan(far / 2); p.k2 = k * k; }
    return p;
  }
  static double liftedDepth(const LiftedPart& p, const float* x, std::size_t dims) { return depthAt(dotf(x, p.B.data(), dims), p.k2); }
  // the cap test's depth from the inner product c = <x, B> of a part's basin of contraction k2
  static double depthAt(double dot, double k2) {
    static const double cosRho = std::cos(kRho);
    const double c = std::clamp(dot, -1.0, 1.0);
    const double t2 = (1 - c) / std::max(1 + c, 1e-300) * k2;
    return (1 - t2) / (1 + t2) - cosRho;
  }
  // a stranger in the part's basin: a concept, not the object nor one of its subjects, that it carries into the cap
  bool stranger(const LiftedPart& p, std::uint32_t o, std::size_t dims) {
    std::vector<std::uint32_t> mine = p.ss;
    std::sort(mine.begin(), mine.end());
    const float* L = liftedAll(dims);   // the lifted points made first, then only read
    std::atomic<bool> found{false};
    overPoints(X.size(), [&](std::size_t lo, std::size_t hi) {
      for (std::size_t i = lo; i < hi && !found.load(std::memory_order_relaxed); ++i)
        if (liftedDepth(p, L + i * dims, dims) >= 0 && i != o && !std::binary_search(mine.begin(), mine.end(), std::uint32_t(i)))
          found.store(true, std::memory_order_relaxed);
    });
    return found.load();
  }
  std::vector<std::uint32_t> strangers(const LiftedPart& p, std::uint32_t o, std::size_t dims) {
    std::vector<std::uint32_t> mine = p.ss, out;
    std::sort(mine.begin(), mine.end());
    const float* L = liftedAll(dims);   // the lifted points made first, then only read
    std::vector<std::uint8_t> in(X.size(), 0);
    overPoints(X.size(), [&](std::size_t lo, std::size_t hi) {
      for (std::size_t i = lo; i < hi; ++i)
        in[i] = liftedDepth(p, L + i * dims, dims) >= 0 && i != o && !std::binary_search(mine.begin(), mine.end(), std::uint32_t(i));
    });
    for (std::uint32_t i = 0; i < X.size(); ++i)
      if (in[i]) out.push_back(i);
    return out;
  }
  // OP_LIFT: the sense tested in its base sphere, then each doubling (base, 2 base, 4 base, ...) for as long as the
  // doubling takes strangers away -- its strangers there a strict part of those below; it stays at the lowest whose
  // basin holds none, or where a doubling takes none away (incidence, set inclusion: no count, no fixed top)
  void lift(std::uint32_t verb, std::uint32_t o) {
    Adapted& a = adapted_[{verb, o}];
    if (a.dims) return;
    const auto& ss = *subjectsOf(verb, o);
    std::size_t dims = base;
    LiftedPart p = liftedPart(ss, dims);
    std::vector<std::uint32_t> was = ss.size() > 1 ? strangers(p, o, dims) : std::vector<std::uint32_t>{};
    while (!was.empty()) {
      LiftedPart q = liftedPart(ss, dims * 2);
      std::vector<std::uint32_t> now = strangers(q, o, dims * 2);
      const bool fewer = now.size() < was.size() && std::includes(was.begin(), was.end(), now.begin(), now.end());
      if (!fewer) break;
      dims *= 2, p = std::move(q), was = std::move(now);
    }
    a.dims = dims, a.parts = {std::move(p)}, a.clean = was.empty();
  }
  // OP_SPLIT: a basin still holding a stranger parted in two about its two farthest subjects, each part again
  void splitDown(std::uint32_t verb, std::uint32_t o) {
    Adapted& a = adapted_[{verb, o}];
    if (a.clean || !a.dims) return;
    const std::size_t dims = a.dims;
    std::vector<LiftedPart> done, todo = std::move(a.parts);
    while (!todo.empty()) {
      LiftedPart p = std::move(todo.back());
      todo.pop_back();
      if (p.ss.size() < 2 || !stranger(p, o, dims)) { done.push_back(std::move(p)); continue; }
      // the two farthest apart: the subject farthest from the blend, then the one farthest from it
      std::uint32_t s1 = p.ss[0], s2 = p.ss[0];
      double lo = 2;
      for (std::uint32_t s : p.ss) if (const double c = dotf(lifted(s, dims), p.B.data(), dims); c < lo) lo = c, s1 = s;
      lo = 2;
      for (std::uint32_t s : p.ss) if (const double c = dotf(lifted(s, dims), lifted(s1, dims), dims); c < lo) lo = c, s2 = s;
      std::vector<std::uint32_t> A, Bs;
      for (std::uint32_t s : p.ss)
        (dotf(lifted(s, dims), lifted(s1, dims), dims) >= dotf(lifted(s, dims), lifted(s2, dims), dims) ? A : Bs).push_back(s);
      if (A.empty() || Bs.empty()) { for (std::uint32_t s : p.ss) done.push_back(liftedPart({s}, dims)); continue; }
      todo.push_back(liftedPart(A, dims)), todo.push_back(liftedPart(Bs, dims));
    }
    a.parts = std::move(done), a.clean = true;
  }
  // OP_BASIN in the adapted sense: how deep concept i lies in its deepest part's basin
  double adaptedDepth(std::uint32_t verb, std::uint32_t o, std::uint32_t i) {
    Adapted& a = adapted_[{verb, o}];
    double best = -2;
    for (LiftedPart& p : a.parts) {
      if (p.B.empty()) p = liftedPart(p.ss, a.dims);   // a part read from the store: its blend made on first use
      best = std::max(best, liftedDepth(p, lifted(i, a.dims), a.dims));
    }
    return best;
  }
  const Adapted* adaptedOf(std::uint32_t verb, std::uint32_t o) const {
    const auto it = adapted_.find({verb, o});
    return it == adapted_.end() ? nullptr : &it->second;
  }
  // each sense its agent's index (the sense agents of a session)
  std::uint32_t senseIndex(std::uint32_t verb, std::uint32_t o) {
    const auto [it, made] = senseIx_.try_emplace({verb, o}, std::uint32_t(senseKeys_.size()));
    if (made) senseKeys_.push_back({verb, o});
    return it->second;
  }
  std::pair<std::uint32_t, std::uint32_t> senseOf(std::uint32_t index) const { return senseKeys_.at(index); }
  // the versor's own cap test (what the fused one stands for; tests compare the two)
  double carriesByVersor(std::uint32_t verb, std::uint32_t o, std::uint32_t i) { return depth(sense(verb, o)(X[i]), cap(o)); }
  // the same for a point already carried (a composition's second step)
  double carriesPoint(std::uint32_t verb, std::uint32_t o, const sp::Vec& P) { return fusedDepth(basin(verb, o), P); }

  // ---- the owner's gradient seek: each subject turned by a rotor toward the blend of its frame point and its fellow
  // subjects (of each sense it is a subject of), by a part of the way it learns (halved where it turns back, doubled
  // to the whole way where not), until no point moves farther than the narrowest cap. No budget, no schedule.
  // The settle, by agents (qecga/agents.hpp), a round at a time while a point moves as far as the narrowest cap: each
  // sense agent its blend -- the conformal blend of its subjects (OP_BLEND); then each concept agent the points it owns
  // (a family of the kind tree: `family`) turned toward the blend of its frame point and its senses' blends, by a part
  // it learns (OP_PLACE) -- each writing only its own, from where the points lay when the round began (so how the points
  // are owned changes nothing of where they settle).
  // movable: where given, only those points move (a session placing what was added since the settle, the settled points
  // held where the settle put them); the senses blended are those a movable point is a subject of.
  void settle(std::FILE* say = nullptr, const std::vector<char>* movable = nullptr) {
    index();
    const std::size_t N = X.size();
    const auto moves = [&](std::uint32_t i) { return !movable || (*movable)[i]; };
    std::vector<sp::Vec> frame(N);
    for (std::size_t i = 0; i < N; ++i) frame[i] = sp::point(sp::placeOf(ids[i], base));
    std::vector<double> part(N, 1.0);
    std::vector<sp::Vec> last(N, sp::Vec(base + 1, 0));
    // the senses of several subjects, in their order; each subject's senses, in that order; each agent's points
    std::vector<const std::vector<std::uint32_t>*> sensesHeld;
    std::vector<std::vector<std::uint32_t>> sensesOf(N);
    for (const auto& [k, ss] : subjects_)
      if (ss.size() >= 2 && std::any_of(ss.begin(), ss.end(), moves)) {
        for (std::uint32_t s : ss) sensesOf[s].push_back(std::uint32_t(sensesHeld.size()));
        sensesHeld.push_back(&ss);
      }
    std::map<std::uint32_t, std::uint32_t> agentOf;   // family -> its concept agent, in the families' order
    std::vector<std::vector<std::uint32_t>> owned;
    constexpr std::uint32_t kNoFamily = ~0u;
    for (std::uint32_t i = 0; i < N; ++i) {
      if (!moves(i)) continue;
      const auto f = family.find(ids[i]);
      const std::uint32_t fam = f == family.end() ? kNoFamily : f->second;
      const auto [it, made] = agentOf.try_emplace(fam, std::uint32_t(owned.size()));
      if (made) owned.emplace_back();
      owned[it->second].push_back(i);
    }
    const std::uint32_t kOwners = std::uint32_t(owned.size());
    std::vector<sp::Vec> blend(sensesHeld.size());
    std::vector<double> moved(kOwners, 0);
    Program prog;
    prog.code = {{OP_BLEND, 0, 0}, {OP_PLACE, 0, 0}};
#if defined(__wasi__)
    Agents agents(1);
#else
    Agents agents(std::max(1u, std::thread::hardware_concurrency()));
#endif
    agents.serve(Kind::Sense, [&](const Program& pr, std::uint32_t, std::uint32_t id, std::vector<Note>& in, std::vector<Note>& ) {
      for (const Note& m : in) {
        if (m.pc >= pr.code.size() || pr.code[m.pc].op != OP_BLEND) throw std::runtime_error("sense agent: no such op in a settle");
        sp::Vec b(base + 1, 0);
        for (std::uint32_t s : *sensesHeld[indexOf(id)]) b = plus(b, X[s]);
        blend[indexOf(id)] = sp::point(sp::direction(b));
      }
    });
    agents.serve(Kind::Family, [&](const Program& pr, std::uint32_t, std::uint32_t id, std::vector<Note>& in, std::vector<Note>& ) {
      for (const Note& m : in) {
        if (m.pc >= pr.code.size() || pr.code[m.pc].op != OP_PLACE) throw std::runtime_error("concept agent: no such op in a settle");
        double farthest = 0;
        for (const std::uint32_t i : owned[indexOf(id)]) {
          sp::Vec pull = frame[i];
          for (const std::uint32_t j : sensesOf[i]) pull = plus(pull, blend[j]);
          const sp::Vec t = sp::direction(pull);
          const sp::Vec T = sp::point(t);
          const double whole = apart(T, X[i]);
          if (whole < 1e-12) continue;
          sp::Vec step = T;
          for (std::size_t a = 0; a <= base; ++a) step[a] -= X[i][a];
          if (sp::inner(step, last[i]) < 0) part[i] *= 0.5;
          else part[i] = std::min(1.0, part[i] * 2);
          last[i] = step;
          const double a = whole * part[i];
          X[i] = normed(sp::rotor(sp::direction(X[i]), t, a)(X[i]));
          farthest = std::max(farthest, a);
        }
        moved[indexOf(id)] = farthest;
      }
    });
    for (int round = 1;; ++round) {
      std::vector<Note> each;
      for (std::uint32_t j = 0; j < sensesHeld.size(); ++j) {
        Note m;
        m.receiver = agentId(Kind::Sense, j), m.pc = 0;
        each.push_back(std::move(m));
      }
      agents.deliver(prog, std::move(each));
      std::vector<Note> owners;
      for (std::uint32_t a = 0; a < kOwners; ++a)
        if (!owned[a].empty()) {
          Note m;
          m.receiver = agentId(Kind::Family, a), m.pc = 1;
          owners.push_back(std::move(m));
        }
      moved.assign(kOwners, 0);
      agents.deliver(prog, std::move(owners));
      double farthest = 0;
      for (double x : moved) farthest = std::max(farthest, x);
      if (say) std::fprintf(say, "settle S^%zu: round %d, the farthest point moved %.3g rad\n", base - 1, round, farthest);
      if (farthest < kRho) break;
    }
    versors_.clear(), basins_.clear(), adapted_.clear(), lifted_.clear(), liftedRows_.clear(), panels_.clear();
  }

  // ---- the points kept (q/n, "qn2"): the base dimension, then each point that moved from its frame point -- its key and
  // its direction (float32). A store of any dimension reads; "qn1" (S^15, written before dimensions were said) too.
  std::string blob() const {
    std::string b = "qn2";
    const auto put = [&](const void* p, std::size_t n) { b.append(static_cast<const char*>(p), n); };
    const std::uint32_t d = std::uint32_t(base);
    put(&d, 4);
    std::vector<std::uint32_t> moved;
    for (std::uint32_t i = 0; i < X.size(); ++i)
      if (apart(X[i], sp::point(sp::placeOf(ids[i], base))) > 1e-7) moved.push_back(i);
    const std::uint32_t n = std::uint32_t(moved.size());
    put(&n, 4);
    for (std::uint32_t i : moved) {
      put(&ids[i], 8);
      const sp::Vec dir = sp::direction(X[i]);
      for (std::size_t a = 0; a < base; ++a) {
        const float f = float(dir[a]);
        put(&f, 4);
      }
    }
    return b;
  }
  // The dimension a points file says (0: not a points file), read before the geometry is made.
  static std::size_t dimsOf(std::string_view b) {
    if (b.size() < 11 || (b.substr(0, 3) != "qn1" && b.substr(0, 3) != "qn2")) return 0;
    std::uint32_t d = 0;
    std::memcpy(&d, b.data() + 3, 4);
    return d;
  }
  bool read(std::string_view b) {
    const std::size_t d = dimsOf(b);
    if (!d || d != base) return false;
    std::uint32_t n = 0;
    std::memcpy(&n, b.data() + 7, 4);
    if (b.size() < 11 + std::size_t(n) * (8 + 4 * d)) return false;
    const char* p = b.data() + 11;
    for (std::uint32_t k = 0; k < n; ++k) {
      std::uint64_t id;
      std::memcpy(&id, p, 8), p += 8;
      sp::Vec dir(d);
      for (std::size_t a = 0; a < d; ++a) {
        float f;
        std::memcpy(&f, p, 4), p += 4, dir[a] = f;
      }
      if (const auto it = at.find(id); it != at.end()) X[it->second] = sp::point(dir), placed[it->second] = 1;
    }
    versors_.clear(), basins_.clear(), adapted_.clear(), lifted_.clear(), liftedRows_.clear(), panels_.clear();
    return true;
  }
  // The points the store's settle did not place (added since, or never moved from their frame points) placed by the
  // same gradient seek, the settled points held: each turned toward the blend of its frame point and its fellow
  // subjects' blends until none moves -- a concept read since the settle is answered from where its facts put it.
  void placeUnsettled(std::FILE* say = nullptr) {
    std::vector<char> movable(X.size(), 0);
    bool any = false;
    for (std::size_t i = 0; i < X.size(); ++i) movable[i] = !placed[i], any = any || movable[i];
    if (any) settle(say, &movable);
  }

  // ---- the senses' adaptation kept (q/a, "qa1"): each adapted sense -- its verb, its object's key, the dimension it
  // was tested in, its parts (each its subjects' keys). The settle adapts every sense of several subjects; a session
  // starts from what it found, and adapts only the senses changed since (an upload's).
  // Every sense of several subjects adapted by its sense agent (qecga/agents.hpp): OP_LIFT, then OP_SPLIT -- on one
  // thread, the lifted points shared as each agent finds them.
  void adaptAll(std::FILE* say = nullptr) {
    // Every sense of several subjects a sense agent with its own state (its part, its candidate, its strangers, its
    // parts to test and those done), stepping in rounds. Each round every agent still adapting asks one cap test of
    // its basin -- every stranger in it (OP_LIFT) or whether there is one (OP_SPLIT) -- and one fused kernel answers
    // them all in a single blocked sweep over the lifted points (strangersOf); each agent then decides, as lift() and
    // splitDown() do, in the same order. What each agent writes is its own; the lifted tables a round reads are made
    // before it. The result is what lift() then splitDown() give each sense alone.
    enum Phase : std::uint8_t { kBase, kTry, kSplit, kDone };
    struct Agent {
      std::uint32_t v = 0, o = 0;
      const std::vector<std::uint32_t>* ss = nullptr;
      Phase phase = kBase;
      std::size_t dims = 0;
      LiftedPart p, q, cur;
      std::vector<std::uint32_t> was;
      std::vector<LiftedPart> todo, done;
      Query ask;
    };
    std::vector<Agent> ag;
    for (const auto& [k, ss] : subjects_)
      if (ss.size() >= 2) {
        Agent a;
        a.v = k.first, a.o = k.second, a.ss = &ss, a.dims = base;
        ag.push_back(std::move(a));
      }
    const auto finish = [](Agent& a, std::vector<LiftedPart> parts) { a.done = std::move(parts), a.phase = kDone; };
    std::vector<std::uint32_t> active(ag.size());   // the agents still adapting
    for (std::uint32_t k = 0; k < ag.size(); ++k) active[k] = k;
    for (bool more = true; more;) {
      // the dimensions this round reads, their lifted points packed first
      std::set<std::size_t> need;
      for (std::uint32_t k : active) {
        Agent& a = ag[k];
        if (a.phase == kBase || a.phase == kSplit) need.insert(a.dims);
        if (a.phase == kTry) need.insert(a.dims * 2);
      }
      for (std::size_t d : need) panelsOf(d);
      // each agent's question this round (its own state only)
      Lanes::here().forEach(active.size(), [&](std::size_t n) {
        Agent& a = ag[active[n]];
        a.ask = {};
        switch (a.phase) {
          case kBase: a.p = liftedPart(*a.ss, a.dims), a.ask = {&a.p, a.o, a.dims, false}; break;
          case kTry: a.q = liftedPart(*a.ss, a.dims * 2), a.ask = {&a.q, a.o, a.dims * 2, false}; break;
          case kSplit:
            while (!a.todo.empty() && a.todo.back().ss.size() < 2) a.done.push_back(std::move(a.todo.back())), a.todo.pop_back();
            if (a.todo.empty()) { a.phase = kDone; break; }
            a.cur = std::move(a.todo.back()), a.todo.pop_back(), a.ask = {&a.cur, a.o, a.dims, true};
            break;
          case kDone: break;
        }
      });
      std::vector<Query*> asked;
      for (std::uint32_t k : active)
        if (ag[k].ask.part) asked.push_back(&ag[k].ask);
      more = !asked.empty();
      if (!more) break;
      strangersOf(asked);
      // each agent decides on its answer
      Lanes::here().forEach(active.size(), [&](std::size_t n) {
        Agent& a = ag[active[n]];
        if (!a.ask.part) return;
        switch (a.phase) {
          case kBase:
            a.was = std::move(a.ask.found);
            if (a.was.empty()) finish(a, {std::move(a.p)});
            else a.phase = kTry;
            break;
          case kTry: {
            std::vector<std::uint32_t> now = std::move(a.ask.found);
            const bool fewer = now.size() < a.was.size() && std::includes(a.was.begin(), a.was.end(), now.begin(), now.end());
            if (!fewer) { a.todo.push_back(std::move(a.p)), a.phase = kSplit; break; }   // a stranger stays: parted
            a.dims *= 2, a.p = std::move(a.q), a.was = std::move(now);
            if (a.was.empty()) finish(a, {std::move(a.p)});
            break;
          }
          case kSplit: {
            if (!a.ask.hit) { a.done.push_back(std::move(a.cur)); break; }
            const LiftedPart& p = a.cur;
            const std::size_t dims = a.dims;
            std::vector<float> bs(dims), b1(dims), b2(dims);
            std::uint32_t s1 = p.ss[0], s2 = p.ss[0];
            double lo = 2;
            for (std::uint32_t s : p.ss) if (const double c = dotf(rowOf(s, dims, bs.data()), p.B.data(), dims); c < lo) lo = c, s1 = s;
            const std::vector<float> r1(rowOf(s1, dims, b1.data()), rowOf(s1, dims, b1.data()) + dims);
            lo = 2;
            for (std::uint32_t s : p.ss) if (const double c = dotf(rowOf(s, dims, bs.data()), r1.data(), dims); c < lo) lo = c, s2 = s;
            const std::vector<float> r2(rowOf(s2, dims, b2.data()), rowOf(s2, dims, b2.data()) + dims);
            std::vector<std::uint32_t> A, Bs;
            for (std::uint32_t s : p.ss) {
              const float* x = rowOf(s, dims, bs.data());
              (dotf(x, r1.data(), dims) >= dotf(x, r2.data(), dims) ? A : Bs).push_back(s);
            }
            if (A.empty() || Bs.empty()) { for (std::uint32_t s : p.ss) a.done.push_back(liftedPart({s}, dims)); break; }
            a.todo.push_back(liftedPart(A, dims)), a.todo.push_back(liftedPart(Bs, dims));
            break;
          }
          case kDone: break;
        }
      });
      std::erase_if(active, [&](std::uint32_t k) { return ag[k].phase == kDone; });
    }
    std::size_t higher = 0, split = 0;
    for (Agent& a : ag) {
      Adapted& d = adapted_[{a.v, a.o}];
      d.dims = a.dims, d.clean = true, d.parts = std::move(a.done);
      higher += d.dims > base, split += d.parts.size() > 1;
    }
    if (say) std::fprintf(say, "adapt: %zu senses of several subjects; %zu tested in a higher sphere, %zu split\n", ag.size(), higher, split);
  }
  // One cap test a sense agent asks of its basin: every stranger in it (`found`), or only whether there is one (`any`:
  // `hit`, the sweep stopping at the first).
  struct Query {
    const LiftedPart* part = nullptr;
    std::uint32_t o = 0;
    std::size_t dims = 0;
    bool any = false;
    std::vector<std::uint32_t> found;
    bool hit = false;
  };
  // The fused kernel answering many sense agents' cap tests at once -- a matrix product of the lifted points (N x d)
  // with the basins' centres (d x Q), thresholded, tiled as a GEMM is: each lane takes a few basins; the points are
  // swept in blocks sized to stay in cache, each block packed once into panels of 8 points laid out dimension by
  // dimension; each panel met by 4 basins at a time in 32 accumulators (8 points x 4 basins), the 8 points' products
  // side by side in vector registers. Every pair's inner product is summed over its dimensions in order, as dotf sums
  // it: the same floats. Then the cap test: below its threshold by more than any rounding, outside; else tested exactly
  // (liftedDepth). Each query's strangers come out in the points' order (as strangers() and stranger() give them).
  // the lifted points packed once per dimension for the kernel: panels of 8 points, dimension by dimension (the last
  // panel's missing points zero), made beside the lifted table and only read after
  const float* panelsOf(std::size_t dims) {
    auto& P = panels_[dims];
    const std::size_t N = X.size(), panels = (N + 7) / 8;
    if (P.size() != panels * dims * 8) {
      P.assign(panels * dims * 8, 0.0f);
      overPoints(panels, [&](std::size_t lo, std::size_t hi) {
        std::vector<float> row(dims);
        for (std::size_t pn = lo; pn < hi; ++pn)
          for (std::size_t j = 0; j < 8 && pn * 8 + j < N; ++j) {
            liftRow(pn * 8 + j, dims, row.data());
            for (std::size_t k = 0; k < dims; ++k) P[(pn * dims + k) * 8 + j] = row[k];
          }
      });
    }
    return P.data();
  }
  // The micro-kernel: one panel of 8 points against 4 basins, 32 inner products in 4 eight-lane vectors (GCC and Clang
  // vectors: AVX2 or SSE natively, chosen as the program starts; SIMD128 in WebAssembly) -- per dimension one load, 4
  // broadcasts, 4 multiplies and 4 adds; each lane's sum taken over the dimensions in order, as dotf takes it (no fused
  // multiply-add: the same products and sums on every target).
  typedef float v4 __attribute__((vector_size(16)));
  typedef std::int32_t i4 __attribute__((vector_size(16)));
  // whether any of the 32 sums reaches its basin's threshold (lo: each basin's, rounded down to a float)
  static bool reaches(const float (*acc)[8], const float* lo) {
    i4 any = {};
    for (int t = 0; t < 4; ++t) {
      v4 x, y;
      std::memcpy(&x, acc[t], 16), std::memcpy(&y, acc[t] + 4, 16);
      const v4 w = v4{} + lo[t];
      any |= (x >= w) | (y >= w);
    }
    std::uint64_t u[2];
    std::memcpy(u, &any, 16);
    return (u[0] | u[1]) != 0;
  }
  typedef float v8 __attribute__((vector_size(32)));
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
  __attribute__((target_clones("avx2", "default")))   // AVX2 where the CPU has it (no FMA: the same products and sums)
#endif
  static void tile(const float* a, const float* const* B, std::size_t dims, float (*acc)[8]) {
    v8 s0 = {}, s1 = {}, s2 = {}, s3 = {};
    for (std::size_t k = 0; k < dims; ++k, a += 8) {
      v8 x;
      std::memcpy(&x, a, 32);
      s0 += x * (v8{} + B[0][k]), s1 += x * (v8{} + B[1][k]), s2 += x * (v8{} + B[2][k]), s3 += x * (v8{} + B[3][k]);
    }
    std::memcpy(acc[0], &s0, 32), std::memcpy(acc[1], &s1, 32), std::memcpy(acc[2], &s2, 32), std::memcpy(acc[3], &s3, 32);
  }

  void strangersOf(const std::vector<Query*>& qs) {
    constexpr std::size_t kPerLane = 16, kTile = 4, kWide = 8;
    std::map<std::size_t, std::vector<Query*>> byDims;
    for (Query* q : qs) byDims[q->dims].push_back(q);
    static const double T = std::tan(kRho / 2) * std::tan(kRho / 2);
    for (auto& [dims, group] : byDims) {
      const float* packed = panelsOf(dims);   // made before the sweep, then only read
      const std::size_t N = X.size(), chunks = (group.size() + kPerLane - 1) / kPerLane;
      const std::size_t block = std::max<std::size_t>(kWide, (std::size_t(1) << 15) / dims / kWide * kWide);   // ~128 KiB a block
      Lanes::here().forEach(chunks, [&](std::size_t c) {
        const std::size_t from = c * kPerLane, to = std::min(group.size(), from + kPerLane);
        std::vector<std::vector<std::uint32_t>> mine(to - from);
        std::vector<double> least(to - from);
        for (std::size_t k = from; k < to; ++k) {
          mine[k - from] = group[k]->part->ss;
          std::sort(mine[k - from].begin(), mine[k - from].end());
          const double r = T / group[k]->part->k2;
          least[k - from] = (1 - r) / (1 + r) - 1e-6;
        }
        for (std::size_t b = 0; b < N; b += block) {
          const std::size_t e = std::min(N, b + block), panels = (e - b + kWide - 1) / kWide;
          bool open = false;   // any query of this lane still asking
          for (std::size_t k = from; k < to; ++k) open = open || !(group[k]->any && group[k]->hit);
          if (!open) break;
          for (std::size_t q0 = from; q0 < to; q0 += kTile) {
            const std::size_t qn = std::min(kTile, to - q0);
            const float* Bq[kTile];
            float lo[kTile];
            for (std::size_t t = 0; t < kTile; ++t) {
              const std::size_t at = q0 + std::min(t, qn - 1);
              Bq[t] = group[at]->part->B.data();
              lo[t] = std::nextafter(float(least[at - from]), -1e30f);   // never above the exact threshold
            }
            for (std::size_t pn = 0; pn < panels; ++pn) {
              float acc[kTile][kWide];
              tile(packed + (b / kWide + pn) * dims * kWide, Bq, dims, acc);
              if (!reaches(acc, lo)) continue;   // no pair of the tile near its cap: all outside
              for (std::size_t t = 0; t < qn; ++t) {
                Query& q = *group[q0 + t];
                if (q.any && q.hit) continue;
                const auto& m = mine[q0 + t - from];
                for (std::size_t j = 0; j < kWide; ++j) {
                  const std::size_t x = b + pn * kWide + j;
                  if (x >= e || double(acc[t][j]) < least[q0 + t - from]) continue;
                  if (depthAt(double(acc[t][j]), q.part->k2) >= 0 && x != q.o && !std::binary_search(m.begin(), m.end(), std::uint32_t(x))) {
                    if (q.any) { q.hit = true; break; }
                    q.found.push_back(std::uint32_t(x));
                  }
                }
              }
            }
          }
        }
      });
    }
  }

  std::string adaptedBlob() const {
    std::string b = "qa1";
    const auto put = [&](const void* p, std::size_t n) { b.append(static_cast<const char*>(p), n); };
    std::vector<std::pair<std::uint32_t, std::uint32_t>> keys;
    for (const auto& [k, a] : adapted_)
      if (a.dims) keys.push_back(k);
    std::sort(keys.begin(), keys.end());
    const std::uint32_t n = std::uint32_t(keys.size());
    put(&n, 4);
    for (const auto& k : keys) {
      const Adapted& a = adapted_.at(k);
      const std::uint32_t d = std::uint32_t(a.dims), np = std::uint32_t(a.parts.size());
      put(&k.first, 4), put(&ids[k.second], 8), put(&d, 4), put(&np, 4);
      for (const LiftedPart& part : a.parts) {
        const std::uint32_t ns = std::uint32_t(part.ss.size());
        put(&ns, 4);
        for (std::uint32_t s : part.ss) put(&ids[s], 8);
      }
    }
    return b;
  }
  bool readAdapted(std::string_view b) {
    if (b.size() < 7 || b.substr(0, 3) != "qa1") return false;
    const char* p = b.data() + 3;
    const char* end = b.data() + b.size();
    const auto get = [&](void* to, std::size_t n) {
      if (p + n > end) return false;
      std::memcpy(to, p, n), p += n;
      return true;
    };
    std::uint32_t n = 0;
    if (!get(&n, 4)) return false;
    for (std::uint32_t k = 0; k < n; ++k) {
      std::uint32_t verb, d, np;
      std::uint64_t oid;
      if (!get(&verb, 4) || !get(&oid, 8) || !get(&d, 4) || !get(&np, 4)) return false;
      Adapted a;
      a.dims = d, a.clean = true;
      bool known = at.count(oid) != 0;
      std::vector<std::vector<std::uint32_t>> partsRead;
      for (std::uint32_t q = 0; q < np; ++q) {
        std::uint32_t ns;
        if (!get(&ns, 4)) return false;
        std::vector<std::uint32_t> ss;
        for (std::uint32_t t = 0; t < ns; ++t) {
          std::uint64_t sid;
          if (!get(&sid, 8)) return false;
          if (const auto it = at.find(sid); it != at.end()) ss.push_back(it->second);
          else known = false;
        }
        partsRead.push_back(std::move(ss));
      }
      // kept only where its sense is as it was (the same subjects): a sense an upload changed adapts again
      if (!known || !subjectsOf(verb, at.at(oid))) continue;
      std::vector<std::uint32_t> all;
      for (const auto& ss : partsRead) all.insert(all.end(), ss.begin(), ss.end());
      std::sort(all.begin(), all.end());
      if (all != *subjectsOf(verb, at.at(oid))) continue;
      for (auto& ss : partsRead) a.parts.push_back({std::move(ss), {}, 1});   // each part's blend made on first use
      adapted_[{verb, at.at(oid)}] = std::move(a);
    }
    return true;
  }

 private:
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::uint32_t>> subjects_;
  std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> objects_;
  std::vector<std::vector<std::uint32_t>> bySubject_, byObject_;   // each concept's facts, by subject and by object
  struct PairHash {
    std::size_t operator()(const std::pair<std::uint32_t, std::uint32_t>& k) const {   // 64-bit mixed, then folded (size_t is 32-bit in WebAssembly)
      std::uint64_t x = (std::uint64_t(k.first) << 32 | k.second) * 0x9E3779B97F4A7C15ull;
      return std::size_t(x ^ (x >> 32));
    }
  };
  std::unordered_map<std::pair<std::uint32_t, std::uint32_t>, sp::Map, PairHash> versors_;
  std::unordered_map<std::pair<std::uint32_t, std::uint32_t>, Basin, PairHash> basins_;
  std::unordered_map<std::pair<std::uint32_t, std::uint32_t>, Adapted, PairHash> adapted_;
  std::unordered_map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t, PairHash> senseIx_;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> senseKeys_;
  std::map<std::size_t, std::vector<float>> lifted_;
  std::map<std::size_t, std::vector<float>> panels_;   // the lifted points packed for strangersOf, by dimension
  std::map<std::size_t, std::unordered_map<std::uint32_t, std::vector<float>>> liftedRows_;   // single points lifted, no table made
  // which sign of a dilation's lambda contracts toward its centre (sphere.hpp's convention, found once)
  static double contract() {
    static const double sign = [] {
      sp::Vec c(3, 0), q(3, 0);
      c[0] = 1, q[0] = std::cos(0.5), q[1] = std::sin(0.5);
      const sp::Vec Y = normed(sp::dilation(c, 1.0)(sp::point(q)));
      return sp::inner(Y, sp::point(c)) > sp::inner(sp::point(q), sp::point(c)) ? 1.0 : -1.0;
    }();
    return sign;
  }
};

}  // namespace qecga::nsphere
