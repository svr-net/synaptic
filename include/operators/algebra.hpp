// operators/common/algebra.hpp -- operators as values: fusable, incrementally extendable, inheritable.
//
// An operator is an immutable value (shared, never changed in place): every operation returns a new operator and
// leaves its arguments as they were, so operators are passed, composed and extended as functions are.
//
//   leaf(name)            an operator of no facts: the identity
//   extend(op, s, o)      the operator with one more fact (s's point carried onto o's): its facts' mappings summed
//                         (M = sum o s^T, in the span of their points) and taken to the nearest rotation, kept as that
//                         sum -- adding a fact adds one term and turns the span by one or two new directions, no
//                         rebuild. The operator keeps the sum, not the facts: no fact, source or count.
//   then(a, b)            b after a, unevaluated: a composition
//   inverse(a)            a undone
//   inherit(parent, name) a child: the parent, then a turn of the child's own (identity until extended). Extending a
//                         child fits its own turn to carry the parent's image of each subject onto its object, so the
//                         child is the parent corrected: "v@in" the verb, then where its role takes it.
//   act(op, x)          the operator's mapping of a point
//   fuse(op)              any operator as one turn over the union of its spans: exact (each turn is the identity off
//                         its span), so a chain of compositions evaluates in one pass
//   lineage(op)           the operator, then its parent, ...: where a question finds no cap in a child, it asks the parent
//
// Every turn is a rotation of a subspace -- in the elliptic CGA a versor of reflections (turn.hpp, versorOf). What a turn
// does to the facts' own subjects is fixed by the facts; what it does to the rest of its span where they leave it free
// (the sum M short of full rank) is the nearest rotation's choice, the same in every way of building it from them.
#pragma once

#include <cmath>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "linalg.hpp"

namespace operators::algebra {

using Coords = std::vector<double>;
using Matrix = std::vector<Coords>;   // rows

// A rotation of a subspace: Q its orthonormal basis (m rows of D), R the rotation there (m x m); the identity elsewhere.
struct Turn {
  std::size_t D = 0;
  Matrix Q, R;
};

// The nearest rotation to M (its polar factor): linalg.hpp.
inline Matrix nearestRotation(const Matrix& M) { return linalg::nearestRotation(M); }

inline Coords coordsIn(const Matrix& Q, const Coords& x) {
  Coords c(Q.size(), 0.0);
  for (std::size_t j = 0; j < Q.size(); ++j)
    for (std::size_t i = 0; i < x.size(); ++i) c[j] += Q[j][i] * x[i];
  return c;
}
// x turned: x + Q^T (R c - c), c = Q x.
inline Coords applyTurn(const Turn& t, const Coords& x) {
  const Coords c = coordsIn(t.Q, x);
  Coords y = x;
  for (std::size_t r = 0; r < t.Q.size(); ++r) {
    double d = -c[r];
    for (std::size_t k = 0; k < t.Q.size(); ++k) d += t.R[r][k] * c[k];
    if (d != 0)
      for (std::size_t i = 0; i < y.size(); ++i) y[i] += d * t.Q[r][i];
  }
  return y;
}
inline Turn inverseTurn(Turn t) {
  for (std::size_t r = 0; r < t.R.size(); ++r)
    for (std::size_t c = r + 1; c < t.R.size(); ++c) std::swap(t.R[r][c], t.R[c][r]);
  return t;
}
// Grows the orthonormal basis Q by x's direction off its span (none where x lies in it); returns x's coordinates.
inline Coords grow(Matrix& Q, const Coords& x) {
  Coords v = x;
  for (int pass = 0; pass < 2; ++pass)
    for (const Coords& q : Q) {
      double d = 0;
      for (std::size_t i = 0; i < v.size(); ++i) d += v[i] * q[i];
      for (std::size_t i = 0; i < v.size(); ++i) v[i] -= d * q[i];
    }
  double n = 0;
  for (double a : v) n += a * a;
  if (n > 1e-20 * [&] { double s = 0; for (double a : x) s += a * a; return s; }() && Q.size() < x.size()) {
    n = std::sqrt(n);
    for (double& a : v) a /= n;
    Q.push_back(std::move(v));
  }
  return coordsIn(Q, x);
}
// A turn written over a larger basis P (P's span holding t's): the same rotation, the identity on P's other directions.
inline Matrix rotationOver(const Matrix& P, const Turn& t) {
  const std::size_t m = P.size(), k = t.Q.size();
  Matrix A(m, Coords(k, 0.0));   // A = P Q_t^T: t's basis in P's coordinates
  for (std::size_t r = 0; r < m; ++r)
    for (std::size_t c = 0; c < k; ++c)
      for (std::size_t i = 0; i < t.D; ++i) A[r][c] += P[r][i] * t.Q[c][i];
  Matrix out(m, Coords(m, 0.0));   // I + A (R - I) A^T
  for (std::size_t r = 0; r < m; ++r) out[r][r] = 1;
  for (std::size_t a = 0; a < k; ++a)
    for (std::size_t b = 0; b < k; ++b) {
      const double w = t.R[a][b] - (a == b ? 1.0 : 0.0);
      if (w == 0) continue;
      for (std::size_t r = 0; r < m; ++r)
        for (std::size_t c = 0; c < m; ++c) out[r][c] += A[r][a] * w * A[c][b];
    }
  return out;
}
// b after a, as one turn over the union of their spans.
inline Turn fuseTurns(const Turn& a, const Turn& b) {
  Turn t;
  t.D = std::max(a.D, b.D);
  for (const Coords& q : a.Q) grow(t.Q, q);
  for (const Coords& q : b.Q) grow(t.Q, q);
  const Matrix A = rotationOver(t.Q, a), B = rotationOver(t.Q, b);
  const std::size_t m = t.Q.size();
  t.R.assign(m, Coords(m, 0.0));
  for (std::size_t r = 0; r < m; ++r)
    for (std::size_t k = 0; k < m; ++k)
      if (B[r][k] != 0)
        for (std::size_t c = 0; c < m; ++c) t.R[r][c] += B[r][k] * A[k][c];
  return t;
}

// ---- operators as values

struct Node;
using Op = std::shared_ptr<const Node>;

// What a fitted turn keeps: its span, the sum of its facts' mappings there (M = sum o s^T), and the turn it gives.
struct Fit {
  Matrix Q, M;
  Turn turn;
};

struct Node {
  enum Kind { Leaf, Compose, Inverse, Child } kind = Leaf;
  std::string name;
  Fit fit;          // Leaf: the operator's own; Child: its own correction
  Op a, b;          // Compose: b after a; Inverse: a; Child: a is the parent
};

inline Op leaf(std::string name, std::size_t D) {
  auto n = std::make_shared<Node>();
  n->name = std::move(name), n->fit.turn.D = D;
  return n;
}
inline Op then(Op a, Op b) {
  auto n = std::make_shared<Node>();
  n->kind = Node::Compose, n->name = a->name + " ; " + b->name, n->a = std::move(a), n->b = std::move(b);
  return n;
}
inline Op inverse(Op a) {
  auto n = std::make_shared<Node>();
  n->kind = Node::Inverse, n->name = a->name + "^", n->a = std::move(a);
  return n;
}
inline Op inherit(Op parent, std::string name) {
  auto n = std::make_shared<Node>();
  n->kind = Node::Child, n->name = std::move(name), n->fit.turn.D = parent->fit.turn.D, n->a = std::move(parent);
  return n;
}

inline Turn fuse(const Op& op) {
  switch (op->kind) {
    case Node::Leaf: return op->fit.turn;
    case Node::Compose: return fuseTurns(fuse(op->a), fuse(op->b));
    case Node::Inverse: return inverseTurn(fuse(op->a));
    case Node::Child: return fuseTurns(fuse(op->a), op->fit.turn);
  }
  return {};
}
// The operator's mapping of a point, evaluated as it is composed (an undone operator through its fused turn undone).
inline Coords act(const Op& op, const Coords& x) {
  switch (op->kind) {
    case Node::Leaf: return applyTurn(op->fit.turn, x);
    case Node::Compose: return act(op->b, act(op->a, x));
    case Node::Inverse: return applyTurn(fuse(op), x);
    case Node::Child: return applyTurn(op->fit.turn, act(op->a, x));
  }
  return x;
}

// One more fact: s's point carried onto o's. A leaf adds the term o s^T to its sum; a child adds the term for the
// parent's image of s, so its own turn carries what the parent makes of s onto o. Returns a new operator.
inline Op extend(const Op& op, const Coords& s, const Coords& o) {
  if (op->kind != Node::Leaf && op->kind != Node::Child) throw std::logic_error("extend: a leaf or a child, not " + op->name);
  auto n = std::make_shared<Node>(*op);
  const Coords from = op->kind == Node::Child ? act(op->a, s) : s;
  Fit& f = n->fit;
  grow(f.Q, from), grow(f.Q, o);
  const std::size_t m = f.Q.size();
  for (Coords& row : f.M) row.resize(m, 0.0);   // the new directions: no term in them yet
  f.M.resize(m, Coords(m, 0.0));
  const Coords s2 = coordsIn(f.Q, from), o2 = coordsIn(f.Q, o);
  for (std::size_t r = 0; r < m; ++r)
    for (std::size_t c = 0; c < m; ++c) f.M[r][c] += o2[r] * s2[c];
  f.turn.Q = f.Q, f.turn.R = nearestRotation(f.M);
  return n;
}

// The operator, then its parent, its parent's parent, ...: the order a question asks them in.
inline std::vector<Op> lineage(Op op) {
  std::vector<Op> out;
  for (; op; op = op->kind == Node::Child ? op->a : nullptr) out.push_back(op);
  return out;
}

}  // namespace operators::algebra
