// qecga/nsphere.hpp -- knowledge as conformal mappings of S^n (the owner, 2026-12-01): concepts are points of S^15 (null
// vectors of R^{16,1}, compute/qecga/sphere.hpp), each with its cap; a fact "s v o" is carried by its verb's sense for o
// -- the rotor from the conformal blend of that sense's subjects to o, then the dilation about o just strong enough to
// carry every one of them into o's cap (conformal mappings, not rotations only: one mapping carries many points into
// one cap; how strongly it contracts is geometry, never a count). Answering is applying those versors: "s v ?" is each
// sense of v applied to s, answered by the objects whose cap holds where it lands; "? v o" by the concepts the sense of
// (v, o) carries into o's cap; "s v o?" is that cap test. Points are found by the owner's gradient seek (2026-11-30): a
// subject turned by a rotor toward the blend of its frame point and its fellow subjects, by a part of the way it
// learns, until no point moves farther than the narrowest cap.
//
// Why S^15 and not S^2: a rotation carries one point to one place, so on S^2 a verb's senses either collapse their
// subjects onto one point or, as dilations, carry thousands of unrelated concepts into a cap; on S^15 a dilated sense
// carries a few (measured on the golden store, 2026-12-01: median 8 concepts beside its own subjects).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "qecga/sphere.hpp"

namespace qecga::nsphere {
namespace sp = qecga::sphere;

constexpr std::size_t kDims = 16;            // S^15: a direction of R^16
constexpr const char* kPointsPath = "q/n";   // the points that moved from their frame points (the rest are frames)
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
  std::vector<std::uint64_t> ids;
  std::unordered_map<std::uint64_t, std::uint32_t> at;
  std::vector<sp::Vec> X;       // each concept's point (weight 1)
  std::vector<Fact> facts;

  // Every concept and fact, as each is read (a concept's key, then its facts: predicate, object, polarity).
  void add(std::uint64_t id) {
    if (at.count(id)) return;
    at[id] = std::uint32_t(ids.size()), ids.push_back(id);
    X.push_back(sp::point(sp::placeOf(id, kDims)));
  }
  void fact(std::uint64_t s, std::uint16_t p, std::uint64_t o, bool denied) {
    add(s), add(o);
    if (s != o) facts.push_back({at[s], at[o], verbKey(p, denied)});
  }
  // The senses: each (verb, object) and its subjects; each verb's objects.
  void index() {
    subjects_.clear(), objects_.clear(), versors_.clear(), parts_.clear(), basins_.clear();
    for (const Fact& f : facts) subjects_[{f.verb, f.o}].push_back(f.s);
    for (auto& [k, ss] : subjects_) {
      std::sort(ss.begin(), ss.end()), ss.erase(std::unique(ss.begin(), ss.end()), ss.end());
      objects_[k.first].push_back(k.second);
    }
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
    sp::Vec b(kDims + 1, 0);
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
  struct Part {
    std::vector<std::uint32_t> subjects;
    sp::Map V;
    Basin basin;
  };
  const std::vector<Part>& partsOf(std::uint32_t verb, std::uint32_t o) {
    const auto key = std::pair{verb, o};
    if (const auto it = parts_.find(key); it != parts_.end()) return it->second;
    const auto& ss = *subjectsOf(verb, o);
    struct Grow { std::vector<std::uint32_t> ss; sp::Vec sum; };
    std::vector<Grow> grown;
    const auto basinHolds = [&](const std::vector<std::uint32_t>& members, const sp::Vec& sum) {   // another concept inside?
      const sp::Vec B = sp::point(sp::direction(sum));
      double far = 0;
      for (std::uint32_t m : members) far = std::max(far, apart(X[m], B));
      const double cosFar = std::cos(far);
      for (std::uint32_t i = 0; i < X.size(); ++i)
        if (sp::inner(X[i], B) + 1 >= cosFar - 1e-12 && i != o && std::find(members.begin(), members.end(), i) == members.end()) return true;
      return false;
    };
    for (std::uint32_t s : ss) {
      // the parts nearest s first (the computation's order; whether s joins is the basin's test alone)
      std::vector<std::pair<double, std::size_t>> near;
      for (std::size_t j = 0; j < grown.size(); ++j) near.push_back({-sp::inner(X[s], sp::point(sp::direction(grown[j].sum))), j});
      std::sort(near.begin(), near.end());
      bool joined = false;
      for (std::size_t t = 0; t < near.size() && t < 3 && !joined; ++t) {
        Grow& g = grown[near[t].second];
        std::vector<std::uint32_t> m = g.ss;
        m.push_back(s);
        const sp::Vec sum = plus(g.sum, X[s]);
        if (!basinHolds(m, sum)) g.ss = std::move(m), g.sum = sum, joined = true;
      }
      if (!joined) grown.push_back({{s}, X[s]});
    }
    std::vector<Part> out;
    for (const Grow& g : grown) out.push_back({g.ss, versorFor(g.ss, o), basinOf(g.ss)});
    return parts_[key] = std::move(out);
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
    sp::Vec b(kDims + 1, 0);
    for (std::uint32_t s : ss) b = plus(b, X[s]);
    const sp::Versor R = sp::rotorBetween(sp::direction(b), c);
    double far = 0;   // the farthest a subject lies from the object once turned
    for (std::uint32_t s : ss) far = std::max(far, apart(normed(R(X[s])), X[o]));
    double lambda = 0;
    if (far > kRho * 0.999) lambda = contract() * std::log(std::tan(far / 2) / std::tan(kRho * 0.999 / 2));
    return sp::Map::of(sp::compose(sp::dilation(c, lambda), R), kDims + 1);
  }
  // Whether the sense of (verb, o) carries concept i into o's cap, and how deep (and where: P, where given). Split
  // (QECGA_SPLIT, an experiment): the sense is its parts, each carrying only its own subjects; the deepest part's.
  double carries(std::uint32_t verb, std::uint32_t o, std::uint32_t i, sp::Vec* P = nullptr) {
    if (!split()) {
      if (P) *P = normed(sense(verb, o)(X[i]));   // the carried point itself, where a composition needs it
      return fusedDepth(basin(verb, o), X[i]);
    }
    double best = -2;
    for (const Part& part : partsOf(verb, o)) {
      const double d = fusedDepth(part.basin, X[i]);
      if (d > best) best = d, P ? (void)(*P = normed(part.V(X[i]))) : (void)0;
    }
    return best;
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
    if (!split()) {
      const Basin& b = basin(verb, o);
      for (std::uint32_t i = 0; i < X.size(); ++i)
        if (const double d = fusedDepth(b, X[i]); d >= 0) each(i, d);
      return;
    }
    const auto& parts = partsOf(verb, o);
    for (std::uint32_t i = 0; i < X.size(); ++i) {
      double best = -2;
      for (const Part& part : parts) best = std::max(best, fusedDepth(part.basin, X[i]));
      if (best >= 0) each(i, best);
    }
  }
  // the versor's own cap test (what the fused one stands for; tests compare the two)
  double carriesByVersor(std::uint32_t verb, std::uint32_t o, std::uint32_t i) {
    if (!split()) return depth(sense(verb, o)(X[i]), cap(o));
    double best = -2;
    for (const Part& part : partsOf(verb, o)) best = std::max(best, depth(part.V(X[i]), cap(o)));
    return best;
  }
  // the same for a point already carried (a composition's second step)
  double carriesPoint(std::uint32_t verb, std::uint32_t o, const sp::Vec& P) {
    if (!split()) return fusedDepth(basin(verb, o), P);
    double best = -2;
    for (const Part& part : partsOf(verb, o)) best = std::max(best, fusedDepth(part.basin, P));
    return best;
  }
  static bool split() { static const bool on = std::getenv("QECGA_SPLIT") != nullptr; return on; }

  // ---- the owner's gradient seek: each subject turned by a rotor toward the blend of its frame point and its fellow
  // subjects (of each sense it is a subject of), by a part of the way it learns (halved where it turns back, doubled
  // to the whole way where not), until no point moves farther than the narrowest cap. No budget, no schedule.
  void settle(std::FILE* say = nullptr) {
    index();
    const std::size_t N = X.size();
    std::vector<sp::Vec> frame(N);
    for (std::size_t i = 0; i < N; ++i) frame[i] = sp::point(sp::placeOf(ids[i], kDims));
    std::vector<double> part(N, 1.0);
    std::vector<sp::Vec> last(N, sp::Vec(kDims + 1, 0));
    for (int round = 1;; ++round) {
      std::vector<sp::Vec> pull = frame;
      for (const auto& [k, ss] : subjects_) {
        if (ss.size() < 2) continue;
        sp::Vec b(kDims + 1, 0);
        for (std::uint32_t s : ss) b = plus(b, X[s]);
        const sp::Vec B = sp::point(sp::direction(b));
        for (std::uint32_t s : ss) pull[s] = plus(pull[s], B);
      }
      double farthest = 0;
      for (std::size_t i = 0; i < N; ++i) {
        const sp::Vec t = sp::direction(pull[i]);
        const sp::Vec T = sp::point(t);
        const double whole = apart(T, X[i]);
        if (whole < 1e-12) continue;
        sp::Vec step = T;
        for (std::size_t a = 0; a <= kDims; ++a) step[a] -= X[i][a];
        if (sp::inner(step, last[i]) < 0) part[i] *= 0.5;
        else part[i] = std::min(1.0, part[i] * 2);
        last[i] = step;
        const double a = whole * part[i];
        X[i] = normed(sp::rotor(sp::direction(X[i]), t, a)(X[i]));
        farthest = std::max(farthest, a);
      }
      if (say) std::fprintf(say, "settle S^%zu: round %d, the farthest point moved %.3g rad\n", kDims - 1, round, farthest);
      if (farthest < kRho) break;
    }
    versors_.clear(), parts_.clear(), basins_.clear();
  }

  // ---- the points kept: those that moved from their frame points, each as its key and its direction (float32)
  std::string blob() const {
    std::string b = "qn1";
    const auto put = [&](const void* p, std::size_t n) { b.append(static_cast<const char*>(p), n); };
    const std::uint32_t dims = kDims;
    put(&dims, 4);
    std::vector<std::uint32_t> moved;
    for (std::uint32_t i = 0; i < X.size(); ++i)
      if (apart(X[i], sp::point(sp::placeOf(ids[i], kDims))) > 1e-7) moved.push_back(i);
    const std::uint32_t n = std::uint32_t(moved.size());
    put(&n, 4);
    for (std::uint32_t i : moved) {
      put(&ids[i], 8);
      const sp::Vec d = sp::direction(X[i]);
      for (std::size_t a = 0; a < kDims; ++a) {
        const float f = float(d[a]);
        put(&f, 4);
      }
    }
    return b;
  }
  bool read(std::string_view b) {
    if (b.size() < 11 || b.substr(0, 3) != "qn1") return false;
    std::uint32_t dims = 0, n = 0;
    std::memcpy(&dims, b.data() + 3, 4), std::memcpy(&n, b.data() + 7, 4);
    if (dims != kDims || b.size() < 11 + std::size_t(n) * (8 + 4 * kDims)) return false;
    const char* p = b.data() + 11;
    for (std::uint32_t k = 0; k < n; ++k) {
      std::uint64_t id;
      std::memcpy(&id, p, 8), p += 8;
      sp::Vec d(kDims);
      for (std::size_t a = 0; a < kDims; ++a) {
        float f;
        std::memcpy(&f, p, 4), p += 4, d[a] = f;
      }
      if (const auto it = at.find(id); it != at.end()) X[it->second] = sp::point(d);
    }
    versors_.clear(), parts_.clear(), basins_.clear();
    return true;
  }

 private:
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::uint32_t>> subjects_;
  std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> objects_;
  struct PairHash {
    std::size_t operator()(const std::pair<std::uint32_t, std::uint32_t>& k) const { return (std::size_t(k.first) << 32) ^ k.second; }
  };
  std::unordered_map<std::pair<std::uint32_t, std::uint32_t>, sp::Map, PairHash> versors_;
  std::unordered_map<std::pair<std::uint32_t, std::uint32_t>, std::vector<Part>, PairHash> parts_;
  std::unordered_map<std::pair<std::uint32_t, std::uint32_t>, Basin, PairHash> basins_;
  // which sign of a dilation's lambda contracts toward its centre (sphere.hpp's convention, found once)
  static double contract() {
    static const double sign = [] {
      sp::Vec c(kDims, 0), q(kDims, 0);
      c[0] = 1, q[0] = std::cos(0.5), q[1] = std::sin(0.5);
      const sp::Vec Y = normed(sp::dilation(c, 1.0)(sp::point(q)));
      return sp::inner(Y, sp::point(c)) > sp::inner(sp::point(q), sp::point(c)) ? 1.0 : -1.0;
    }();
    return sign;
  }
};

}  // namespace qecga::nsphere
