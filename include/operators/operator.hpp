// operators/common/operator.hpp -- knowledge as programs, one an operator, in the way the golden programs are made:
// one common interface, and each program its own small definition run by it.
//
//   Space            the frame every program computes in: each concept's point (a frame: it means nothing by where it
//                    lies) and its cap (the sphere its facts' mapped points lie in), and the names that lead a question
//                    in and an answer out. A concept said with modifiers ("dead organisms") is a concept of its own.
//   OperatorProgram  one operator -- a verb, its polarity ("not"), its role ("@in") -- as one versor (its reflections),
//                    determined by all the facts that say it at once. It holds no fact, no source, no count.
//   carry, carriedInto, test, chain
//                    what a program does: apply its versor to a point and test every concept's cap (X . S >= 0), or
//                    carry one cap back through the versor undone and test every point against it (one cap carried,
//                    not every point); a chain is the versor composed with itself.
//
// The factory (operators/factory.cpp) makes the programs at ingestion, from a capsule; ask (operators/ask.cpp) runs
// them on a question.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <functional>
#include <optional>

#include "parallel.hpp"
#include <map>
#include <memory>
#include <stdexcept>
#include <set>
#include <string>
#include <vector>

#include "conformal_cga.hpp"
#include "concept.hpp"

namespace operators {

using compute::conformal::Vec;
using compute::conformal::Versor;
namespace cga = compute::conformal;

// An operator's name, as the store writes its turns: the verb, then "!" where denied, then "@role".
struct Name {
  std::string verb, role;
  bool denied = false;
  std::string key() const { return verb + (denied ? " !" : "") + (role.empty() ? "" : " @" + role); }
  std::string said() const { return (denied ? "not " : "") + verb + (role.empty() ? "" : " " + role); }
};

// One operator: its versor, and the caps its facts carry into -- each object's cap under this operator, the sphere
// the operator's mapped points of it lie in (the role and the polarity are part of the operator: so is where it
// carries). No subject, no fact, no count is kept: which concepts it carries into, and how widely.
struct OperatorProgram {
  Name name;
  std::size_t D = 0;                                  // its frame's dimensions: twice its span, a power of two
  Versor versor;
  std::vector<std::pair<std::uint32_t, Vec>> points;  // (concept, its point in this operator's frame), by concept: the
                                                      // concepts its facts name, and no others
  std::vector<std::pair<std::uint32_t, Vec>> caps;    // (concept, its cap under this operator), by concept
  // The versor as the rotation it is (its reflections all lie in the span of its facts' points): that span's basis Q
  // (m rows of D) and the rotation R there (m x m, column-major), the identity elsewhere. Acting through them is the
  // versor's own action, exactly (tests: 0 of 300 answers differ); the reflections themselves are written out only where
  // a program is saved (turn.hpp, versorOf).
  std::size_t m = 0;
  std::vector<double> Q, R;
  // A concept's program held as its span's geometry (concept.hpp): where set, carry, carriedInto and test are its own.
  std::shared_ptr<const ConceptTurn> turned;
  // and the programs that carry into it: the concepts whose own program under this operator carries them into its cap
  std::vector<std::shared_ptr<const ConceptTurn>> into;
  // The program's mapping of X (a point or a cap: its first D coordinates turned, its e part kept); `back`: undone.
  Vec act(const Vec& X, bool back = false) const {
    if (m == 0) return versor.by.empty() ? X : cga::image(back ? cga::undone(versor) : versor, X);
    std::vector<double> c(m, 0.0), y(m, 0.0);
    for (std::size_t j = 0; j < m; ++j) {
      const double* q = &Q[j * D];
      double d = 0;
      for (std::size_t i = 0; i < D; ++i) d += q[i] * X[i];
      c[j] = d;
    }
    for (std::size_t r = 0; r < m; ++r) {
      double v = 0;
      for (std::size_t k = 0; k < m; ++k) v += (back ? R[r * m + k] : R[k * m + r]) * c[k];
      y[r] = v - c[r];
    }
    Vec out = X;
    for (std::size_t j = 0; j < m; ++j)
      if (y[j] != 0) {
        const double* q = &Q[j * D];
        for (std::size_t i = 0; i < D; ++i) out[i] += y[j] * q[i];
      }
    return out;
  }
  const Vec* pointOf(std::uint32_t c) const {
    const auto it = std::lower_bound(points.begin(), points.end(), c, [](const auto& x, std::uint32_t k) { return x.first < k; });
    return it != points.end() && it->first == c ? &it->second : nullptr;
  }
  const Vec* capOf(std::uint32_t c) const {
    const auto it = std::lower_bound(caps.begin(), caps.end(), c, [](const auto& x, std::uint32_t k) { return x.first < k; });
    return it != caps.end() && it->first == c ? &it->second : nullptr;
  }
};

struct Concept {
  std::string name;   // its modifiers and its concept's name ("dead organisms"): the way in
  std::string base;   // the concept's name without modifiers ("organisms"): the way in where the phrase is not held
  std::string said;   // how it is said: the way out
};

class Space {
 public:
  std::size_t D = 0;
  std::vector<Concept> concepts;
  std::vector<Vec> points, caps;
  std::vector<std::pair<std::string, std::string>> aliases;   // a name, and the concept name it is read as

  // Index the names (after the concepts are set or loaded).
  void index() {
    byName_.clear(), byBase_.clear();
    for (std::uint32_t i = 0; i < concepts.size(); ++i) byName_[concepts[i].name] = i, byBase_[concepts[i].base].push_back(i);
    for (const auto& [a, to] : aliases) {
      if (const auto it = byName_.find(to); it != byName_.end()) byName_.emplace(a, it->second);
      if (const auto it = byBase_.find(to); it != byBase_.end()) byBase_.emplace(a, it->second);
    }
  }
  // Where a space's concepts are found as they are asked for (a store read lazily), not indexed up front: the
  // concepts a phrase names (its base name for the rest), and those whose name, lowercased, is a phrase.
  std::function<std::vector<std::uint32_t>(const std::string& phrase, const std::string& base)> resolve;
  std::function<std::vector<std::uint32_t>(const std::string& lowered)> lowered;
  // The concepts a question's words name: the phrase itself where the space holds it, else every concept said of
  // its base name, with whatever modifiers.
  std::vector<std::uint32_t> named(const std::string& phrase, const std::string& base) const {
    if (resolve) return resolve(phrase, base);
    if (const auto it = byName_.find(phrase); it != byName_.end()) return {it->second};
    if (const auto it = byBase_.find(base); it != byBase_.end()) return it->second;
    return {};
  }

 private:
  std::map<std::string, std::uint32_t> byName_;
  std::map<std::string, std::vector<std::uint32_t>> byBase_;
};

// ---- what a program does: carry a point, and test the caps the program carries into (X . S >= 0)

// The concepts into whose caps (under this operator) it carries `start`'s point (none: a concept its facts never name
// is not in its frame).
inline std::vector<std::uint32_t> carry(const OperatorProgram& p, const Space&, std::uint32_t start) {
  if (p.turned) return p.turned->carry(start);
  const Vec* x = p.pointOf(start);
  if (!x) return {};
  const Vec y = p.act(*x);
  std::vector<std::uint32_t> out;
  for (const auto& [c, S] : p.caps)
    if (c != start && cga::inside(y, S)) out.push_back(c);
  return out;
}
// The concepts it carries into `target`'s cap: that cap carried back through the versor undone holds exactly the points
// the versor carries into it, so one cap is carried, not every point. The programs' reflections are all in great
// spheres (no e part), which keep every cap's inside its inside, so the cap's image is taken as it is (deciding the side
// by the centre's image, conformal_cga.hpp's carriedCap, misjudges a cap of radius 0 and turns it inside out).
inline std::vector<std::uint32_t> carriedInto(const OperatorProgram& p, const Space&, std::uint32_t target) {
  if (p.turned) {   // its own carried into its own cap (c -v-> c), and every program carrying into it
    std::vector<std::uint32_t> out;
    for (const auto& t : p.into)
      if (t->c != target && t->test(t->c, target)) out.push_back(t->c);
    std::sort(out.begin(), out.end());
    return out;
  }
  const Vec* S = p.capOf(target);
  if (!S) return {};
  const Vec back = p.act(*S, true);
  std::vector<std::uint32_t> out;
  for (const auto& [c, x] : p.points)
    if (c != target && cga::inside(x, back)) out.push_back(c);
  return out;
}
// Whether it carries `a`'s point into `b`'s cap.
inline bool test(const OperatorProgram& p, const Space&, std::uint32_t a, std::uint32_t b) {
  if (p.turned) {
    if (a == p.turned->c) return p.turned->test(a, b);
    for (const auto& t : p.into)
      if (t->c == a) return t->test(a, b);
    return false;
  }
  const Vec* S = p.capOf(b);
  const Vec* x = p.pointOf(a);
  return S && x && cga::inside(p.act(*x), *S);
}

// A point over the concept axes: each concept's coordinate (its axis is the concept: a frame, meaning nothing by itself).
using Point = std::map<std::uint32_t, double>;
// x's axis mapped by program p (back: by its inverse), as a point over the concept axes. A concept's own micro program
// (p.turned) maps it in its span; undone, so does each program carrying into it (p.into: its subjects', whose inverse
// carries x back onto them) -- each moving x by its own share. A program over the whole operator maps it in its own
// frame, whose axes are the concepts its facts name. Empty where p does not name x.
inline Point imageOf(const OperatorProgram& p, std::uint32_t x, bool back = false) {
  Point out;
  if (p.turned) {
    const auto moved = [&](const ConceptTurn& t) {   // the image less x itself (its own coordinate there or not)
      const auto img = t.image(x, back);
      if (img.empty()) return;
      out[x] -= 1;
      for (const auto& [axis, w] : img) out[axis] += w;
    };
    moved(*p.turned);
    if (back)
      for (const auto& t : p.into) moved(*t);
    if (out.empty()) return out;
    out[x] += 1;
    for (auto it = out.begin(); it != out.end();) it = it->second == 0 ? out.erase(it) : std::next(it);
    return out;
  }
  const Vec* X = p.pointOf(x);
  if (!X) return out;
  const Vec Y = p.act(*X, back);
  for (const auto& [named, A] : p.points)   // each concept's axis in the frame: where its point's coordinate is 1
    for (std::size_t j = 0; j + 1 < A.size(); ++j)
      if (A[j] == 1.0 && Y[j] != 0) {
        out[named] = Y[j];
        break;
      }
  return out;
}
// ---- many micro programs turned at once: a walk's step on a device (a GPU's fused kernel, compute/qpu.hpp)
//
// The device: every program's record (kTurnFloats each: its span's basis, the rotation's span
// and the rotation), every item (its record, its code: bit 0 the concept is c, 1 an object, 2 a subject, 3 undone),
// turned in one dispatch into what each turn moves its concept by, in u = (e_c, a, b): 4 floats an item. False where it
// could not (each is then turned on the CPU). None set: the CPU's.
// A record's floats, as compute's kernel reads them (compute/webgpu/kernels.hpp, kTurnFloats: checked equal in gpu.hpp,
// where the GPU is built in -- the engine on the CPU needs nothing of compute's GPU)
inline constexpr std::size_t kTurnFloats = 40;
using Turner = std::function<bool(const std::vector<float>& records, const std::vector<std::uint32_t>& items, std::vector<float>& du)>;
inline Turner& turner() {
  static Turner t;
  return t;
}
inline void recordOf(const ConceptTurn& t, float* r) {   // the kernel's layout (compute/webgpu/kernels.hpp, kTurns)
  r[0] = float(t.k), r[1] = float(t.v);
  for (std::size_t i = 0; i < 3; ++i)
    for (std::size_t j = 0; j < 3; ++j) r[2 + 3 * i + j] = float(t.G[i][j]), r[11 + 3 * i + j] = float(t.B[i][j]), r[20 + 3 * i + j] = float(t.R[i][j]);
}
// The images of many (program, concept) at once, as imageOf gives each: on the device where one is set -- every micro
// program each image turns by (its own; undone, those carrying into it too) one item of one dispatch -- else each on
// the CPU. A float's rounding (below 1e-6) is no coordinate.
inline std::vector<Point> imagesOf(const std::vector<std::pair<const OperatorProgram*, std::uint32_t>>& at, bool back) {
  std::vector<Point> out(at.size());
  const Turner& device = turner();
  if (device) {
    constexpr std::size_t F = kTurnFloats;
    std::vector<float> records;
    std::vector<std::uint32_t> items;
    std::map<const ConceptTurn*, std::uint32_t> placed;
    std::vector<std::pair<std::size_t, const ConceptTurn*>> of;   // each item: its image, its program
    for (std::size_t i = 0; i < at.size(); ++i) {
      const auto& [p, x] = at[i];
      if (!p->turned) continue;   // a whole operator's program: on the CPU, below
      const auto item = [&](const ConceptTurn& t) {
        if (!t.holds(x)) return;
        auto [it, fresh] = placed.emplace(&t, std::uint32_t(placed.size()));
        if (fresh) records.resize(records.size() + F), recordOf(t, &records[records.size() - F]);
        const std::uint32_t code = (x == t.c ? 1u : 0u) | (t.isObject(x) ? 2u : 0u) | (x != t.c && t.isSubject(x) ? 4u : 0u) | (back ? 8u : 0u);
        items.push_back(it->second), items.push_back(code), of.push_back({i, &t});
      };
      item(*p->turned);
      if (back)
        for (const auto& t : p->into) item(*t);
    }
    std::vector<float> du;
    if (!of.empty() && device(records, items, du)) {
      std::vector<bool> moved(at.size(), false);
      for (std::size_t j = 0; j < of.size(); ++j) {
        const auto& [i, t] = of[j];
        Point& P = out[i];
        const float* d = &du[4 * j];
        P[t->c] += d[0];
        for (std::uint32_t o : t->objects) P[o] += d[1];
        for (std::uint32_t s : t->subjects) P[s] += d[2];
        moved[i] = true;
      }
      for (std::size_t i = 0; i < at.size(); ++i) {
        if (!at[i].first->turned) {
          out[i] = imageOf(*at[i].first, at[i].second, back);
          continue;
        }
        if (!moved[i]) continue;
        out[i][at[i].second] += 1;
        for (auto it = out[i].begin(); it != out[i].end();) it = std::fabs(it->second) < 1e-6 ? out[i].erase(it) : std::next(it);
      }
      return out;
    }
  }
  for (std::size_t i = 0; i < at.size(); ++i) out[i] = imageOf(*at[i].first, at[i].second, back);
  return out;
}

// The dilation about the axis e_o on the sphere (conformal_cga.hpp, dilation): the point's angle from e_o, theta, to
// theta' with tan(theta'/2) = lambda tan(theta/2), its part off e_o keeping its direction (and the point its length).
inline Point dilatedAbout(Point P, std::uint32_t o, double lambda) {
  if (lambda == 1.0) return P;
  double n = 0;
  for (const auto& [x, w] : P) n += w * w;
  n = std::sqrt(n);
  if (n == 0) return P;
  const double c = std::max(-1.0, std::min(1.0, (P.count(o) ? P.at(o) : 0.0) / n));
  const double theta = std::acos(c), s = std::sin(theta);
  if (s < 1e-12) return P;   // on the axis, or opposite it: a dilation's fixed points
  const double t = 2 * std::atan(lambda * std::tan(theta / 2));
  for (auto& [x, w] : P) w = x == o ? n * std::cos(t) : w * std::sin(t) / s;
  if (!P.count(o)) P[o] = n * std::cos(t);
  return P;
}

// A carried point said as a point of the sphere: its coordinates made a unit vector (nothing where it is nothing).
inline Point unitOf(Point P) {
  double n = 0;
  for (const auto& [axis, w] : P) n += w * w;
  if (n > 0)
    for (auto& [axis, w] : P) w /= std::sqrt(n);
  return P;
}

// Mappings fused into one: each axis's image, a sparse linear map over the concept axes. A walk's mappings are fused
// as they are chained (b after a: each axis's image under a carried by b), so the whole walk is one map, and the start
// carried by it lands where the walk ends.
struct Fused {
  std::map<std::uint32_t, Point> image;   // an axis -> its image (an axis absent: mapped to nothing)
  Point operator()(const Point& P) const {
    Point out;
    for (const auto& [x, w] : P)
      if (const auto it = image.find(x); it != image.end())
        for (const auto& [axis, v] : it->second) out[axis] += w * v;
    return out;
  }
  Fused then(const Fused& b) const {   // b after this
    Fused f;
    for (const auto& [x, img] : image)
      if (Point y = b(img); !y.empty()) f.image[x] = std::move(y);
    return f;
  }
  std::vector<std::uint32_t> reach() const {   // the axes the images lie on
    std::set<std::uint32_t> on;
    for (const auto& [x, img] : image)
      for (const auto& [axis, w] : img) on.insert(axis);
    return {on.begin(), on.end()};
  }
};

// ---- dilations: a fact's whole mapping (the owner's rule: conformal mappings, rotations and dilations about a point,
// so that one mapping may carry many points into one cap; how strongly it contracts is geometry, never a count)
//
// A fact "s v o" is the verb's rotation, then the dilation about o's cap centre that draws the cap in: from its radius
// rho to rho*, half the angle to the nearest other cap the operator carries into (rho* = min(rho, d / 2)), so the
// operator's contracted caps lie apart. tan(rho*/2) = lambda tan(rho/2) (conformal_cga.hpp, dilation). A dilation about
// a cap's centre maps that cap onto the smaller cap about the same centre, so no cap test changes: what it changes is
// where a carried point is for the next mapping of a chain.
struct Contraction {
  Vec centre;            // the cap's centre, as a point
  double rho = 0, rhoStar = 0, lambda = 1;
};
inline std::vector<Contraction> contractions(const OperatorProgram& p) {
  std::vector<Contraction> out;
  std::vector<Vec> centres;
  std::vector<double> rhos;
  for (const auto& [c, S] : p.caps) {
    const std::size_t D = S.size() - 1;
    double l = 0;
    for (std::size_t i = 0; i < D; ++i) l += S[i] * S[i];
    l = std::sqrt(l);
    std::vector<double> x(D);
    for (std::size_t i = 0; i < D; ++i) x[i] = S[i] / l;
    centres.push_back(cga::point(x));
    rhos.push_back(std::acos(std::max(-1.0, std::min(1.0, S[D] / l))));
  }
  for (std::size_t i = 0; i < centres.size(); ++i) {
    double d = M_PI;
    for (std::size_t j = 0; j < centres.size(); ++j)
      if (j != i) d = std::min(d, cga::angle(centres[i], centres[j]));
    Contraction k;
    // a cap of no width, or one whose centre another cap shares (one subject carried to two objects lands both caps on
    // one point), cannot be drawn in: it keeps lambda 1 (lambda 0 would be no conformal mapping, every point onto one)
    k.centre = centres[i], k.rho = rhos[i], k.rhoStar = std::min(rhos[i], d / 2);
    const double edge = 1e-6;   // radians: below this a radius is a cap's point, as angle() resolves it
    k.lambda = rhos[i] > edge && k.rhoStar > edge ? std::tan(k.rhoStar / 2) / std::tan(rhos[i] / 2) : 1.0;
    if (k.lambda == 1.0) k.rhoStar = rhos[i];
    out.push_back(std::move(k));
  }
  return out;
}
// The fact's whole mapping of x into the program's cap i: the rotation, then cap i's dilation.
inline Vec factImage(const OperatorProgram& p, const std::vector<Contraction>& k, std::size_t i, const Vec& x) {
  const Vec y = p.act(x);
  return k[i].lambda < 1 ? cga::image(cga::dilation(k[i].centre, k[i].lambda), y) : y;
}

// The facts' mappings composed with themselves, step by step from `start`: each step carries every point reached into
// every cap it lies in, and goes on from there, contracted into that cap -- until a step reaches no cap not reached
// before. Every concept reached, with the steps that reached it first. Ended by what the caps hold, not by a bound.
inline std::vector<std::pair<std::uint32_t, std::size_t>> chain(const OperatorProgram& p, const Space&, std::uint32_t start) {
  std::vector<std::pair<std::uint32_t, std::size_t>> out;
  std::set<std::uint32_t> seen = {start};
  const auto k = contractions(p);
  const Vec* x = p.pointOf(start);
  if (!x) return out;
  std::vector<Vec> front = {*x};
  for (std::size_t step = 1; !front.empty(); ++step) {
    std::vector<Vec> next;
    for (const Vec& at : front) {
      const Vec y = p.act(at);
      for (std::size_t i = 0; i < p.caps.size(); ++i) {
        const auto c = p.caps[i].first;
        if (seen.count(c) || !cga::inside(y, p.caps[i].second)) continue;
        seen.insert(c), out.push_back({c, step});
        next.push_back(k[i].lambda < 1 ? cga::image(cga::dilation(k[i].centre, k[i].lambda), y) : y);
      }
    }
    front = std::move(next);
  }
  return out;
}

// The cap a set of mapped points lies in: about their mean direction, as wide as the farthest.
inline Vec capAround(const std::vector<Vec>& ys, std::size_t D) {
  std::vector<double> m(D, 0.0);
  for (const Vec& y : ys) {
    const Vec u = cga::said(y);
    for (std::size_t k = 0; k < D; ++k) m[k] += u[k];
  }
  double l = 0;
  for (double a : m) l += a * a;
  for (double& a : m) a /= std::sqrt(l);
  double rho = 0;
  for (const Vec& y : ys) rho = std::max(rho, cga::angle(y, cga::point(m)));
  return cga::cap(m, rho);
}

// ---- files: the space, and each program its own file

namespace io {
inline void u64(std::ofstream& f, std::uint64_t x) { f.write(reinterpret_cast<const char*>(&x), 8); }
inline std::uint64_t u64(std::ifstream& f) {
  std::uint64_t x = 0;
  f.read(reinterpret_cast<char*>(&x), 8);
  return x;
}
inline void str(std::ofstream& f, const std::string& s) { u64(f, s.size()), f.write(s.data(), std::streamsize(s.size())); }
inline std::string str(std::ifstream& f) {
  std::string s(u64(f), '\0');
  f.read(s.data(), std::streamsize(s.size()));
  return s;
}
inline void vec(std::ofstream& f, const Vec& v) { u64(f, v.size()), f.write(reinterpret_cast<const char*>(v.data()), std::streamsize(8 * v.size())); }
inline Vec vec(std::ifstream& f) {
  Vec v(u64(f));
  f.read(reinterpret_cast<char*>(v.data()), std::streamsize(8 * v.size()));
  return v;
}
inline std::ifstream in(const std::string& path, const char* magic) {
  std::ifstream f(path, std::ios::binary);
  if (!f || str(f) != magic) throw std::runtime_error(path + ": not a " + magic + " file");
  return f;
}
}  // namespace io

inline void save(const Space& s, const std::string& path) {
  std::ofstream f(path, std::ios::binary);
  io::str(f, "space-2");
  io::u64(f, s.D), io::u64(f, s.concepts.size());
  for (std::size_t i = 0; i < s.concepts.size(); ++i) {
    const Concept& c = s.concepts[i];
    io::str(f, c.name), io::str(f, c.base), io::str(f, c.said), io::vec(f, i < s.points.size() ? s.points[i] : Vec{}),
        io::vec(f, i < s.caps.size() ? s.caps[i] : Vec{});
  }
  io::u64(f, s.aliases.size());
  for (const auto& [a, to] : s.aliases) io::str(f, a), io::str(f, to);
}
inline Space loadSpace(const std::string& path) {
  std::ifstream f = io::in(path, "space-2");
  Space s;
  s.D = io::u64(f);
  const std::size_t C = io::u64(f);
  for (std::size_t i = 0; i < C; ++i) {
    Concept c;
    c.name = io::str(f), c.base = io::str(f), c.said = io::str(f);
    s.concepts.push_back(std::move(c)), s.points.push_back(io::vec(f)), s.caps.push_back(io::vec(f));
  }
  const std::size_t A = io::u64(f);
  for (std::size_t i = 0; i < A; ++i) {
    std::string a = io::str(f);
    s.aliases.push_back({a, io::str(f)});
  }
  s.index();
  return s;
}
inline void save(const OperatorProgram& p, const std::string& path) {
  std::ofstream f(path, std::ios::binary);
  io::str(f, "operator-3");
  io::str(f, p.name.verb), io::str(f, p.name.role), io::u64(f, p.name.denied), io::u64(f, p.D);
  io::u64(f, p.points.size());
  for (const auto& [c, x] : p.points) io::u64(f, c), io::vec(f, x);
  io::u64(f, p.versor.by.size());
  for (const Vec& n : p.versor.by) io::vec(f, n);
  io::u64(f, p.caps.size());
  for (const auto& [c, S] : p.caps) io::u64(f, c), io::vec(f, S);
}
inline OperatorProgram loadProgram(const std::string& path) {
  std::ifstream f = io::in(path, "operator-3");
  OperatorProgram p;
  p.name.verb = io::str(f), p.name.role = io::str(f), p.name.denied = io::u64(f) != 0, p.D = io::u64(f);
  for (std::size_t i = 0, n = io::u64(f); i < n; ++i) {
    const auto c = std::uint32_t(io::u64(f));
    p.points.push_back({c, io::vec(f)});
  }
  const std::size_t k = io::u64(f);
  for (std::size_t i = 0; i < k; ++i) p.versor.by.push_back(io::vec(f));
  const std::size_t n = io::u64(f);
  for (std::size_t i = 0; i < n; ++i) {
    const auto c = std::uint32_t(io::u64(f));
    p.caps.push_back({c, io::vec(f)});
  }
  return p;
}

// The programs a factory made, loaded as they are asked for: OUT/programs.txt, a line each ("key\tfile").
class Programs {
 public:
  using Maker = std::function<std::optional<OperatorProgram>(const std::string& key)>;
  // Programs made as they are first asked for (build.hpp, lazily): `make` builds one, `keys` are those it can build.
  Programs(Maker make, std::vector<std::string> keys) : make_(std::move(make)), keys_(std::move(keys)) {}
  // Programs held in memory (built.hpp's), by their operators' keys.
  Programs(const std::vector<std::string>& keys, std::vector<OperatorProgram> programs) {
    for (std::size_t i = 0; i < keys.size(); ++i) loaded_.emplace(keys[i], std::move(programs[i]));
  }
  // Programs one a concept and operator (the session's actors): `make(key, c)` activates the program of the facts of
  // operator `key` naming concept c (none where none does); `touching(c)` names the operators whose facts name c.
  using ConceptMaker = std::function<const OperatorProgram*(const std::string& key, std::uint32_t c)>;
  using Touching = std::function<std::vector<std::string>(std::uint32_t c)>;
  // `walked(P)`: the reasoning walk now stands where P lies -- the actors there active, the others let go.
  using Walked = std::function<void(const Point&)>;
  Programs(ConceptMaker make, Touching touching, Walked walked = {})
      : conceptMake_(std::move(make)), touching_(std::move(touching)), walked_(std::move(walked)) {}
  void walked(const Point& P) {
    if (walked_) walked_(P);
  }
  bool perConcept() const { return bool(conceptMake_); }
  // The program carrying from or into `c` under `n`: in a session of concept programs, c's own; else n's.
  const OperatorProgram* find(const Name& n, std::uint32_t c) {
    if (conceptMake_) return conceptMake_(n.key(), c);
    return find(n);
  }
  // Every program carrying from or into `c`: c's own under each operator naming it; else every program.
  std::vector<const OperatorProgram*> around(std::uint32_t c) {
    if (!conceptMake_) return all();
    std::vector<const OperatorProgram*> out;
    for (const std::string& k : touching_(c))
      if (const OperatorProgram* p = conceptMake_(k, c)) out.push_back(p);
    return out;
  }
  // The operators a concept takes part in (every program's, where they are an operator's whole).
  std::vector<Name> taking(std::uint32_t c) {
    std::vector<Name> out;
    for (const OperatorProgram* p : around(c)) out.push_back(p->name);
    return out;
  }
  explicit Programs(const std::string& out) {
    std::ifstream f(out + "/programs.txt");
    for (std::string line; std::getline(f, line);)
      if (const auto t = line.find('\t'); t != std::string::npos) files_[line.substr(0, t)] = out + "/" + line.substr(t + 1);
  }
  const OperatorProgram* find(const Name& n) {
    if (conceptMake_) return nullptr;   // concept programs are found by a concept
    const std::string k = n.key();
    if (const auto it = loaded_.find(k); it != loaded_.end()) return &it->second;
    if (make_) {
      if (auto p = make_(k)) return &loaded_.emplace(k, std::move(*p)).first->second;
      return nullptr;
    }
    if (files_.empty()) return nullptr;
    const auto f = files_.find(k);
    if (f == files_.end()) return nullptr;
    return &loaded_.emplace(k, loadProgram(f->second)).first->second;
  }
  std::size_t size() const { return files_.size(); }
  // The file a program was loaded from (its packed form lies beside it, the extension .fast).
  std::string fileOf(const OperatorProgram* p) const {
    for (const auto& [k, prog] : loaded_)
      if (&prog == p) {
        const auto f = files_.find(k);
        return f == files_.end() ? std::string() : f->second;   // in memory: no file
      }
    return {};
  }
  // Every program, loaded once.
  std::vector<const OperatorProgram*> all() {
    std::vector<const OperatorProgram*> out;
    if (make_) {   // every one it can build, built once (on every core: they are independent)
      std::vector<std::string> missing;
      for (const auto& k : keys_)
        if (!loaded_.count(k)) missing.push_back(k);
      std::vector<std::optional<OperatorProgram>> made(missing.size());
      compute::lanes(missing.size(), [&](std::size_t i) { made[i] = make_(missing[i]); });
      for (std::size_t i = 0; i < missing.size(); ++i)
        if (made[i]) loaded_.emplace(missing[i], std::move(*made[i]));
      for (const auto& [k, p] : loaded_) out.push_back(&p);
      return out;
    }
    if (files_.empty()) {
      for (const auto& [k, p] : loaded_) out.push_back(&p);
      return out;
    }
    for (const auto& [k, f] : files_) {
      if (!loaded_.count(k)) loaded_.emplace(k, loadProgram(f));
      out.push_back(&loaded_.at(k));
    }
    return out;
  }

 private:
  std::map<std::string, std::string> files_;
  std::map<std::string, OperatorProgram> loaded_;
  Maker make_;
  std::vector<std::string> keys_;
  ConceptMaker conceptMake_;
  Touching touching_;
  Walked walked_;
};

}  // namespace operators
