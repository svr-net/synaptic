// operators/program.hpp -- programs as one interface, and programs made of programs.
//
// Every program answers the same three things: what it carries a concept into (its point mapped, the caps it lands in),
// what it carries into a concept's cap, and whether it carries one concept into another's cap (X . S >= 0). The
// stored programs (each concept's, under each operator) are the leaves; every other program is built by injecting
// programs into it:
//
//   Operator(n)        an operator over every concept: the stored program of the concept it is asked at, injected
//   Then(a, b)         b after a: the composed mapping (V2 V1) -- what b carries what a carried into
//   Closure(a)         a composed with itself, step on step, until a step carries into nothing not reached before
//   Around(both)       every operator a concept takes part in: what it carries the concept into (and, both, what it
//                      carries into it) -- the concept's relations, by incidence
//
// and a question is a program of reads (Query): Read (one read under one program), FirstOf (the first that answers),
// Navigate (what the named concepts' relations meet in). The answerer builds the question's program and runs it.
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "operator.hpp"

namespace operators::program {

using Concepts = std::vector<std::uint32_t>;

class Program {
 public:
  virtual ~Program() = default;
  virtual Concepts carry(std::uint32_t start) const = 0;
  virtual Concepts carriedInto(std::uint32_t target) const = 0;
  virtual bool test(std::uint32_t a, std::uint32_t b) const = 0;
  virtual bool holds(std::uint32_t c) const = 0;   // whether the concept is in it at all
  // The point `from` carried by the program's conformal mapping (back: by its inverse), a unit point over the concept
  // axes: what reasoning is driven by. Its coordinate on an answer's axis is how deep the composed mapping carries the
  // start there. A program that maps no point gives none.
  virtual Point carried(const Point& from, bool back = false) const {
    (void)from, (void)back;
    return {};
  }
  // The program's mapping on the axes `on`, fused into one map (back: its inverse); none where it maps no point.
  virtual Fused fused(const std::vector<std::uint32_t>& on, bool back = false) const {
    (void)on, (void)back;
    return {};
  }
};
using P = std::shared_ptr<const Program>;
// The stored program of a concept under an operator (none where the concept takes no part in it).
using Resolver = std::function<const OperatorProgram*(const Name&, std::uint32_t)>;
// The operators a concept takes part in.
using Taking = std::function<std::vector<Name>(std::uint32_t)>;
// The reasoning walk: told where it stands after each step (the carried point, or a closure's front) -- the actors (the
// concepts' micro programs) there active, those it has left let go.
using Walk = std::function<void(const Point&)>;
// A coordinate under this share of the strongest is not followed: its actor is not woken for it. Nor past the strongest
// kWalkWidth: a step's memory bounded wherever a walk crosses many hubs (the 160 golden questions' widest step: 1,006).
inline constexpr double kFollowed = 1.0 / 32;
inline constexpr std::size_t kWalkWidth = 4096;
inline std::vector<std::uint32_t> followed(const Point& P) {
  double top = 0;
  for (const auto& [x, w] : P) top = std::max(top, std::fabs(w));
  std::vector<std::pair<double, std::uint32_t>> kept;
  for (const auto& [x, w] : P)
    if (w != 0 && std::fabs(w) >= kFollowed * top) kept.push_back({-std::fabs(w), x});
  if (kept.size() > kWalkWidth) std::partial_sort(kept.begin(), kept.begin() + kWalkWidth, kept.end()), kept.resize(kWalkWidth);
  std::vector<std::uint32_t> out;
  for (const auto& [w, x] : kept) out.push_back(x);
  std::sort(out.begin(), out.end());
  return out;
}

inline Concepts merged(Concepts a, const Concepts& b) {
  a.insert(a.end(), b.begin(), b.end());
  std::sort(a.begin(), a.end());
  a.erase(std::unique(a.begin(), a.end()), a.end());
  return a;
}

// An operator over every concept: each concept's own stored program, injected as it is asked at.
class Operator : public Program {
 public:
  Operator(Name n, Resolver r, const Space& s, Walk w = {}) : n_(std::move(n)), r_(std::move(r)), s_(s), w_(std::move(w)) {}
  Concepts carry(std::uint32_t x) const override {
    const OperatorProgram* p = r_(n_, x);
    return p ? operators::carry(*p, s_, x) : Concepts{};
  }
  Concepts carriedInto(std::uint32_t t) const override {
    const OperatorProgram* p = r_(n_, t);
    return p ? operators::carriedInto(*p, s_, t) : Concepts{};
  }
  bool test(std::uint32_t a, std::uint32_t b) const override {
    if (const OperatorProgram* p = r_(n_, a); p && operators::test(*p, s_, a, b)) return true;
    const OperatorProgram* q = r_(n_, b);
    return q && operators::test(*q, s_, a, b);
  }
  bool holds(std::uint32_t c) const override { return r_(n_, c) != nullptr; }
  // each coordinate's concept mapped by its own micro program, weighted by the coordinate (the mapping is linear); a
  // coordinate too weak to follow wakes no actor; the walk then stands where the point was carried
  Point carried(const Point& from, bool back = false) const override {
    Point out = unitOf(fused(followed(from), back)(from));
    if (w_) w_(out);
    return out;
  }
  // the micro programs of every concept `on` turned at once (imagesOf: one dispatch on a device)
  Fused fused(const std::vector<std::uint32_t>& on, bool back = false) const override {
    std::vector<std::pair<const OperatorProgram*, std::uint32_t>> at;
    for (const std::uint32_t x : on)
      if (const OperatorProgram* p = r_(n_, x)) at.push_back({p, x});
    std::vector<Point> img = imagesOf(at, back);
    Fused f;
    for (std::size_t i = 0; i < at.size(); ++i)
      if (!img[i].empty()) f.image[at[i].second] = std::move(img[i]);
    return f;
  }
  const Name& name() const { return n_; }
  // the one program it is, where the programs are an operator's whole (not a concept's): else none
  const OperatorProgram* whole(bool perConcept, std::uint32_t at) const { return perConcept ? nullptr : r_(n_, at); }

 private:
  Name n_;
  Resolver r_;
  const Space& s_;
  Walk w_;
};

// A walk composed of mappings and kept as its factors, so that it decomposes. Each step superposes the mappings of the
// operators the walk's concepts take part in (a part an operator's, on the axes the point follows); the start is carried
// by their product. Decomposed, the way the walk carried the start onto a concept: back from the last step, at each the
// concept and operator that carried the most of the point onto it (either sign) (none where its own axis carried it on).
struct Composed {
  struct Part {
    Name op;
    Fused map;
  };
  struct Hop {
    std::uint32_t from, to;
    Name op;
  };
  std::vector<std::vector<Part>> steps;
  std::vector<Point> points;   // the start, then the start carried by each step (unit)

  explicit Composed(Point start) { points.push_back(unitOf(std::move(start))); }
  const Point& at() const { return points.back(); }
  void then(std::vector<Part> step) {
    Point P;
    for (const Part& p : step)
      for (const auto& [axis, w] : p.map(at())) P[axis] += w;
    points.push_back(unitOf(std::move(P)));
    steps.push_back(std::move(step));
  }
  // the walk fused: the product of its steps (each the sum of its parts)
  Fused fused() const {
    Fused F;
    for (const auto& [x, w] : points.front()) F.image[x] = {{x, 1.0}};
    for (const auto& step : steps) {
      Fused sum;
      for (const Part& p : step)
        for (const auto& [x, img] : p.map.image)
          for (const auto& [axis, w] : img) sum.image[x][axis] += w;
      F = F.then(sum);
    }
    return F;
  }
  std::vector<Hop> decompose(std::uint32_t y) const {
    std::vector<Hop> way;
    for (std::size_t k = steps.size(); k-- > 0;) {
      const Point& P = points[k];
      double best = 0;
      std::optional<Hop> h;
      for (const Part& p : steps[k])
        for (const auto& [x, img] : p.map.image)
          if (const auto it = img.find(y); it != img.end())
            if (const auto px = P.find(x); px != P.end() && std::fabs(px->second * it->second) > best)
              best = std::fabs(px->second * it->second), h = x == y ? std::nullopt : std::optional<Hop>(Hop{x, y, p.op});
      if (h) way.push_back(*h), y = h->from;
    }
    std::reverse(way.begin(), way.end());
    return way;
  }
};

// b after a: what b carries what a carried into (the mappings composed).
class Then : public Program {
 public:
  Then(P a, P b) : a_(std::move(a)), b_(std::move(b)) {}
  // the composed mapping V_b V_a; undone, V_a^-1 V_b^-1
  Point carried(const Point& from, bool back = false) const override {
    return back ? a_->carried(b_->carried(from, true), true) : b_->carried(a_->carried(from));
  }
  // the two mappings fused into one: b's on the axes it follows where a carries `on`, after a's (undone: a's inverse
  // after b's)
  Fused fused(const std::vector<std::uint32_t>& on, bool back = false) const override {
    Point all;
    for (const std::uint32_t x : on) all[x] = 1;
    const P& first = back ? b_ : a_;
    const P& second = back ? a_ : b_;
    const Fused F = first->fused(on, back);
    return F.then(second->fused(followed(F(all)), back));
  }
  Concepts carry(std::uint32_t x) const override {
    Concepts out;
    for (std::uint32_t y : a_->carry(x)) out = merged(std::move(out), b_->carry(y));
    return out;
  }
  Concepts carriedInto(std::uint32_t t) const override {
    Concepts out;
    for (std::uint32_t y : b_->carriedInto(t)) out = merged(std::move(out), a_->carriedInto(y));
    return out;
  }
  bool test(std::uint32_t a, std::uint32_t b) const override {
    const Concepts c = carry(a);
    return std::binary_search(c.begin(), c.end(), b);
  }
  bool holds(std::uint32_t c) const override { return a_->holds(c); }

 private:
  P a_, b_;
};

// a composed with itself until a step carries into nothing not reached before: each concept reached, with the steps
// that first reached it. Ended by what the caps hold, not by a bound. Where the programs are an operator's whole, its
// own chain (operator.hpp: each step contracted into the cap it reached).
class Closure : public Program {
 public:
  Closure(P step, const Space& s, std::function<const OperatorProgram*(std::uint32_t)> whole = {}, Walk w = {})
      : step_(std::move(step)), s_(s), whole_(std::move(whole)), w_(std::move(w)) {}
  // The walk of the step chained with itself: each step's mapping fused onto the walk's (M <- V M, on the axes the
  // carried point follows), the start carried by the fused map; each concept the cap tests reach with the point's
  // coordinate on it at the step that first reached it (its depth). The walk is told where it stands at each step.
  std::map<std::uint32_t, double> walk(std::uint32_t start, const std::vector<std::pair<std::uint32_t, std::size_t>>& reached) const {
    std::size_t last = 0;
    for (const auto& [c, n] : reached) last = std::max(last, n);
    std::map<std::uint32_t, double> depth;
    Fused M;
    M.image[start] = {{start, 1.0}};
    for (std::size_t k = 1; k <= last; ++k) {
      const Point P0 = unitOf(M({{start, 1.0}}));
      const Fused V = step_->fused(followed(P0));
      Fused next;
      for (const auto& [x, img] : M.image) {   // only the followed axes carried on
        Point kept;
        for (const auto& [axis, w] : img)
          if (V.image.count(axis)) kept[axis] = w;
        if (!kept.empty()) next.image[x] = std::move(kept);
      }
      M = next.then(V);
      const Point P = unitOf(M({{start, 1.0}}));
      if (w_) w_(P);
      for (const auto& [c, n] : reached)
        if (n == k)
          if (const auto it = P.find(c); it != P.end()) depth[c] = it->second;
    }
    return depth;
  }
  std::vector<std::pair<std::uint32_t, std::size_t>> reach(std::uint32_t start) const {
    if (whole_) {
      const OperatorProgram* p = whole_(start);
      return p ? chain(*p, s_, start) : std::vector<std::pair<std::uint32_t, std::size_t>>{};
    }
    std::vector<std::pair<std::uint32_t, std::size_t>> out;
    std::set<std::uint32_t> seen = {start};
    Concepts front = {start};
    for (std::size_t steps = 1; !front.empty(); ++steps) {
      Concepts next;
      for (std::uint32_t x : front)
        for (std::uint32_t c : step_->carry(x))
          if (seen.insert(c).second) out.push_back({c, steps}), next.push_back(c);
      front = std::move(next);
    }
    return out;
  }
  // the shortest way from `from` to any of `to`: each concept on it, from the first step (empty: none)
  Concepts way(const Concepts& from, const std::set<std::uint32_t>& to) const {
    std::map<std::uint32_t, std::uint32_t> parent;
    Concepts front = from;
    for (std::uint32_t f : from) parent[f] = f;
    while (!front.empty()) {
      if (w_) {
        Point at;
        for (std::uint32_t x : front) at[x] = 1;
        w_(unitOf(std::move(at)));
      }
      Concepts next;
      for (std::uint32_t x : front)
        for (std::uint32_t c : step_->carry(x)) {
          if (parent.count(c)) continue;
          parent[c] = x, next.push_back(c);
          if (to.count(c)) {
            Concepts w;
            for (std::uint32_t y = c; parent.at(y) != y; y = parent.at(y)) w.push_back(y);
            w.push_back([&] { std::uint32_t y = c; while (parent.at(y) != y) y = parent.at(y); return y; }());
            std::reverse(w.begin(), w.end());
            return w;
          }
        }
      front = std::move(next);
    }
    return {};
  }
  Concepts carry(std::uint32_t x) const override {
    Concepts out;
    for (const auto& [c, n] : reach(x)) out.push_back(c);
    std::sort(out.begin(), out.end());
    return out;
  }
  Concepts carriedInto(std::uint32_t t) const override {   // what reaches t: the step's carrying-into, closed
    Concepts out;
    std::set<std::uint32_t> seen = {t};
    Concepts front = {t};
    while (!front.empty()) {
      Concepts next;
      for (std::uint32_t x : front)
        for (std::uint32_t c : step_->carriedInto(x))
          if (seen.insert(c).second) out.push_back(c), next.push_back(c);
      front = std::move(next);
    }
    std::sort(out.begin(), out.end());
    return out;
  }
  bool test(std::uint32_t a, std::uint32_t b) const override {
    const Concepts c = carry(a);
    return std::binary_search(c.begin(), c.end(), b);
  }
  bool holds(std::uint32_t c) const override { return step_->holds(c); }

 private:
  P step_;
  const Space& s_;
  std::function<const OperatorProgram*(std::uint32_t)> whole_;
  Walk w_;
};

// Every operator a concept takes part in, injected: what they carry it into, and (both) what they carry into it.
class Around : public Program {
 public:
  Around(Resolver r, Taking taking, const Space& s, bool both) : r_(std::move(r)), taking_(std::move(taking)), s_(s), both_(both) {}
  Concepts carry(std::uint32_t x) const override {
    Concepts out;
    for (const Name& n : taking_(x)) {
      const Operator op(n, r_, s_);
      out = merged(std::move(out), op.carry(x));
      if (both_) out = merged(std::move(out), op.carriedInto(x));
    }
    return out;
  }
  Concepts carriedInto(std::uint32_t t) const override {
    Concepts out;
    for (const Name& n : taking_(t)) {
      const Operator op(n, r_, s_);
      out = merged(std::move(out), op.carriedInto(t));
      if (both_) out = merged(std::move(out), op.carry(t));
    }
    return out;
  }
  bool test(std::uint32_t a, std::uint32_t b) const override {
    for (const Name& n : taking_(a))
      if (Operator(n, r_, s_).test(a, b)) return true;
    return false;
  }
  bool holds(std::uint32_t c) const override { return !taking_(c).empty(); }
  // the operator under which a carries into b (for saying a way back)
  std::optional<Name> by(std::uint32_t a, std::uint32_t b) const {
    for (const Name& n : taking_(a)) {
      const Operator op(n, r_, s_);
      const Concepts c = op.carry(a);
      if (std::find(c.begin(), c.end(), b) != c.end() && op.test(a, b)) return n;
    }
    return std::nullopt;
  }

 private:
  Resolver r_;
  Taking taking_;
  const Space& s_;
  bool both_;
};

// ---- a question as a program of reads

template <class A>
class Query {
 public:
  virtual ~Query() = default;
  virtual std::optional<A> run() const = 0;
};
template <class A>
using Q = std::shared_ptr<const Query<A>>;

// A query from a function (a read under a program; navigation).
template <class A>
class Read : public Query<A> {
 public:
  explicit Read(std::function<std::optional<A>()> f) : f_(std::move(f)) {}
  std::optional<A> run() const override { return f_(); }

 private:
  std::function<std::optional<A>()> f_;
};
// The first of its queries that answers.
template <class A>
class FirstOf : public Query<A> {
 public:
  explicit FirstOf(std::vector<Q<A>> qs) : qs_(std::move(qs)) {}
  std::optional<A> run() const override {
    for (const auto& q : qs_)
      if (auto a = q->run()) return a;
    return std::nullopt;
  }

 private:
  std::vector<Q<A>> qs_;
};

}  // namespace operators::program
