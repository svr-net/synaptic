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
#include "qecga/kernels_n.hpp"   // every number of S^n: svr-net/compute's fused kernels (all maths lives there)

namespace qecga::nsphere {
namespace sp = qecga::sphere;

constexpr std::size_t kDims = 16;            // the base dimension by default: S^15, a direction of R^16 (any n >= 3 works)
constexpr const char* kPointsPath = "q/n";   // the points that moved from their frame points (the rest are frames)
constexpr const char* kAdaptedPath = "q/a";  // the senses' adaptation (the dimension each was tested in, its parts)
constexpr double kRho = 0.005;               // a cap's radius: the floor a capsule's cap starts at

// The cap's radius, with what its tests read of it (compute's kernels take it).
inline const sp::Radius& radius() {
  static const sp::Radius r = sp::Radius::of(kRho);
  return r;
}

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
    subjects_.clear(), objects_.clear(), versors_.clear(), basins_.clear(), adapted_.clear(), liftedRows_.clear(), panels_.clear();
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

  // ---- a sense's basin: the cap about its subjects' blend whose points its versor carries into the object's cap. The
  // rotor turns a point to the angle from the object it had from the blend, and the dilation takes that angle in a fixed
  // way, so the carried point's cap test is read from one inner product with the blend -- the fused cap test (compute's
  // kernels_n.hpp: basinOf, fusedDepth), the same verdict and depth as applying the versor (tests/test_nsphere.cpp).
  using Basin = sp::Basin;
  Basin basinOf(const std::vector<std::uint32_t>& ss) const { return sp::basinOf(X, ss, base + 1, radius()); }
  static double fusedDepth(const Basin& b, const sp::Vec& P) { return sp::fusedDepth(b, P, radius()); }   // P a point of weight 1

  // The sense of a verb for an object: the rotor from its subjects' conformal blend to the object, then the dilation
  // about the object just strong enough to carry every subject into the object's cap (compute's senseMap).
  const sp::Map& sense(std::uint32_t verb, std::uint32_t o) {
    const auto key = std::pair{verb, o};
    if (const auto it = versors_.find(key); it != versors_.end()) return it->second;
    return versors_[key] = sp::senseMap(X, *subjectsOf(verb, o), o, base, radius());
  }
  // Whether the sense of (verb, o) carries concept i into o's cap, and how deep (and where: P, where given).
  double carries(std::uint32_t verb, std::uint32_t o, std::uint32_t i, sp::Vec* P = nullptr) {
    if (P) *P = sp::carried(sense(verb, o), X[i]);   // the carried point itself, where a composition needs it
    return fusedDepth(basin(verb, o), X[i]);
  }
  const Basin& basin(std::uint32_t verb, std::uint32_t o) {
    const auto key = std::pair{verb, o};
    if (const auto it = basins_.find(key); it != basins_.end()) return it->second;
    return basins_[key] = basinOf(*subjectsOf(verb, o));
  }
  // every concept the sense of (verb, o) carries into o's cap, with its depth: compute's fused cap test over the
  // points, in chunks on the lanes (each its own depths), then said in the points' order
  template <class Each>
  void eachCarried(std::uint32_t verb, std::uint32_t o, Each&& each) {
    std::vector<double> depth(X.size(), -2);
    const Basin& b = basin(verb, o);
    overPoints(X.size(), [&](std::size_t lo, std::size_t hi) { sp::depthsOf(b, X, lo, hi, depth.data(), radius()); });
    for (std::uint32_t i = 0; i < X.size(); ++i)
      if (depth[i] >= 0) each(i, depth[i]);
  }
  // A kernel over every point, in chunks each claimed by a lane (qecga/agents.hpp: no lock, spin-wait and
  // compare-exchange), each chunk writing only its own points' slots.
  template <class F>
  static void overPoints(std::size_t n, F&& f) {
    constexpr std::size_t kChunk = 2048;
    const std::size_t chunks = (n + kChunk - 1) / kChunk;
    Lanes::here().forEach(chunks, [&](std::size_t c) { f(c * kChunk, std::min(n, (c + 1) * kChunk)); });
  }
  // the lanes, as compute's parallel kernels take them: par(n, f) runs f(0) .. f(n - 1)
  static constexpr auto par = [](std::size_t n, auto&& f) { Lanes::here().forEach(n, f); };
  // ---- adaptability during reasoning (a sense agent's program: OP_LIFT, OP_SPLIT, OP_BASIN). A sense whose basin
  // holds a stranger -- a concept no fact of it says -- is tested in a higher sphere: each concept's point lifted to
  // S^31 or S^63 (compute's liftRow: its settled direction and its key's frame direction in the coordinates added, in
  // equal parts). It rises to the lowest sphere whose basin holds no stranger; where even that one's does, it is parted
  // in two about its two farthest subjects, and each part again, until no part's basin holds one. Adapting only ever
  // takes away what a sense carries: its own subjects stay carried.
  using LiftedPart = sp::LiftedPart;
  using Query = sp::StrangerQuery;
  struct Adapted {
    std::size_t dims = 0;              // 0: not adapted yet
    bool clean = false;                // its basins hold no stranger
    std::vector<LiftedPart> parts;
  };
  // a concept's point lifted to dims (base: its settled direction itself)
  void liftRow(std::size_t c, std::size_t dims, float* row) const { sp::liftRow(X[c], ids[c], base, dims, row); }
  // one point lifted: from the packed panels where they are made, else that point alone (a question reads a few points
  // of an adapted sense; the session does not lift every point for them) -- the same floats whichever holds it; the
  // panels' read is the one safe on many lanes at once
  const float* rowOf(std::uint32_t i, std::size_t dims, float* buf) {
    if (const auto it = panels_.find(dims); it != panels_.end() && !it->second.empty()) return sp::panelRow(it->second.data(), i, dims, buf);
    auto& row = liftedRows_[dims][i];
    if (row.size() != dims) row.resize(dims), liftRow(i, dims, row.data());
    return row.data();
  }
  LiftedPart liftedPart(const std::vector<std::uint32_t>& ss, std::size_t dims) {
    return sp::liftedPart([&](std::uint32_t s, float* buf) { return rowOf(s, dims, buf); }, ss, dims, radius());
  }
  // every stranger in a part's basin (one query of compute's sweep), or whether there is one
  std::vector<std::uint32_t> strangers(const LiftedPart& p, std::uint32_t o, std::size_t dims) {
    Query q{&p, o, dims, false};
    strangersOf({&q});
    return std::move(q.found);
  }
  bool stranger(const LiftedPart& p, std::uint32_t o, std::size_t dims) {
    Query q{&p, o, dims, true};
    strangersOf({&q});
    return q.hit;
  }
  // OP_LIFT: the sense tested in its base sphere, then each doubling (base, 2 base, 4 base, ...) for as long as the
  // doubling takes strangers away -- its strangers there a strict part of those below; it stays at the lowest whose
  // basin holds none, or where a doubling takes none away (incidence, set inclusion: no count, no fixed top)
  void lift(std::uint32_t verb, std::uint32_t o) {
    Adapted& a = adapted_[{verb, o}];
    if (a.dims) return;
    const auto& ss = *subjectsOf(verb, o);
    std::size_t dims = base;
    panelsOf(dims);
    LiftedPart p = liftedPart(ss, dims);
    std::vector<std::uint32_t> was = ss.size() > 1 ? strangers(p, o, dims) : std::vector<std::uint32_t>{};
    while (!was.empty()) {
      panelsOf(dims * 2);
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
    std::vector<std::uint32_t> A, Bs;
    while (!todo.empty()) {
      LiftedPart p = std::move(todo.back());
      todo.pop_back();
      if (p.ss.size() < 2 || !stranger(p, o, dims)) { done.push_back(std::move(p)); continue; }
      if (!split(p, dims, A, Bs)) { for (std::uint32_t s : p.ss) done.push_back(liftedPart({s}, dims)); continue; }
      todo.push_back(liftedPart(A, dims)), todo.push_back(liftedPart(Bs, dims));
    }
    a.parts = std::move(done), a.clean = true;
  }
  bool split(const LiftedPart& p, std::size_t dims, std::vector<std::uint32_t>& A, std::vector<std::uint32_t>& Bs) {
    return sp::partTwo([&](std::uint32_t s, float* buf) { return rowOf(s, dims, buf); }, p, dims, A, Bs);
  }
  // OP_BASIN in the adapted sense: how deep concept i lies in its deepest part's basin
  double adaptedDepth(std::uint32_t verb, std::uint32_t o, std::uint32_t i) {
    Adapted& a = adapted_[{verb, o}];
    double best = -2;
    std::vector<float> buf(a.dims);
    for (LiftedPart& p : a.parts) {
      if (p.B.empty()) p = liftedPart(p.ss, a.dims);   // a part read from the store: its blend made on first use
      best = std::max(best, sp::liftedDepth(p, rowOf(i, a.dims, buf.data()), a.dims, radius()));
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
  double carriesByVersor(std::uint32_t verb, std::uint32_t o, std::uint32_t i) { return sp::depth(sense(verb, o)(X[i]), cap(o)); }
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
        blend[indexOf(id)] = sp::blendOf(X, *sensesHeld[indexOf(id)], base + 1);
      }
    });
    agents.serve(Kind::Family, [&](const Program& pr, std::uint32_t, std::uint32_t id, std::vector<Note>& in, std::vector<Note>& ) {
      for (const Note& m : in) {
        if (m.pc >= pr.code.size() || pr.code[m.pc].op != OP_PLACE) throw std::runtime_error("concept agent: no such op in a settle");
        double farthest = 0;
        for (const std::uint32_t i : owned[indexOf(id)]) farthest = std::max(farthest, sp::seekStep(X[i], frame[i], blend, sensesOf[i], part[i], last[i]));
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
    versors_.clear(), basins_.clear(), adapted_.clear(), liftedRows_.clear(), panels_.clear();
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
      if (sp::movedFrom(X[i], ids[i], base)) moved.push_back(i);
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
    versors_.clear(), basins_.clear(), adapted_.clear(), liftedRows_.clear(), panels_.clear();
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
            const std::size_t dims = a.dims;
            std::vector<std::uint32_t> A, Bs;
            if (!split(a.cur, dims, A, Bs)) { for (std::uint32_t s : a.cur.ss) a.done.push_back(liftedPart({s}, dims)); break; }
            a.todo.push_back(liftedPart(A, dims)), a.todo.push_back(liftedPart(Bs, dims));
            break;
          }
          case kDone: break;
        }
      });
      std::erase_if(active, [&](std::uint32_t k) { return ag[k].phase == kDone; });
    }
    std::size_t higher = 0, parted = 0;
    for (Agent& a : ag) {
      Adapted& d = adapted_[{a.v, a.o}];
      d.dims = a.dims, d.clean = true, d.parts = std::move(a.done);
      higher += d.dims > base, parted += d.parts.size() > 1;
    }
    if (say) std::fprintf(say, "adapt: %zu senses of several subjects; %zu tested in a higher sphere, %zu split\n", ag.size(), higher, parted);
  }
  // the lifted points packed once per dimension for compute's sweep (panels of 8, dimension by dimension), each panel
  // packed on a lane; made before a sweep, then only read
  const float* panelsOf(std::size_t dims) {
    auto& P = panels_[dims];
    const std::size_t N = X.size(), panels = (N + sp::kPanel - 1) / sp::kPanel;
    if (P.size() != panels * dims * sp::kPanel) {
      P.assign(panels * dims * sp::kPanel, 0.0f);
      overPoints(panels, [&](std::size_t lo, std::size_t hi) {
        sp::packPanels(N, dims, [&](std::size_t c, float* row) { liftRow(c, dims, row); }, P.data(), lo, hi);
      });
    }
    return P.data();
  }
  // Many sense agents' cap tests answered at once: compute's GEMM-tiled SIMD sweep over the lifted points (strangersOf),
  // its panels made first.
  void strangersOf(const std::vector<Query*>& qs) {
    for (const Query* q : qs) panelsOf(q->dims);
    sp::strangersOf(qs, X.size(), [&](std::size_t dims) { return panels_.at(dims).data(); }, radius(), par);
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
  std::map<std::size_t, std::vector<float>> panels_;   // the lifted points packed for strangersOf, by dimension
  std::map<std::size_t, std::unordered_map<std::uint32_t, std::vector<float>>> liftedRows_;   // single points lifted, no table made
};

}  // namespace qecga::nsphere
