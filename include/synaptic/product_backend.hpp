// svr-net/synaptic -- PROTOTYPE: a memory of product states (compute's product_cga.hpp), behind the Backend interface.
//
// Selected by SYNAPTIC_PRODUCT=1 (backend()). A concept is n angles; a fact the per-qubit reflection bisecting its
// subject's and object's angles, kept on its own; a concept's cap the smallest about its point holding its alike group
// (the concepts the same is said of). The machine's instructions run as Cpu's do:
//   Load  -- the concept's angles;
//   Turn  -- an operator (its turns in a row): each of its facts whose subject's cap holds the point reflects it (read
//            back, an object's cap and the reflection the other way: a reflection is its own inverse);
//   Ask   -- the caps holding the points, deepest first (the product-form fused scan, prod_j cos);
//   Snap, Test -- as compute's program run.
// A capsule keeps each point expanded (2^n coordinates, the format unchanged); taken, each point's angles come back
// exactly (a product state's qubits split in closed form).
#pragma once

#include <cmath>
#include <map>
#include <numbers>

#include "product_cga.hpp"
#include "synaptic/backend.hpp"

namespace synaptic {

class Product final : public Backend {
 public:
  std::string name() const override { return "product (concepts as product states; " + std::to_string(m_.n) + " qubits)"; }
  std::shared_ptr<Backend> another() const override { return std::make_shared<Product>(); }
  int qubits() const override { return m_.n; }

  void learn(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
             bool) override {
    (void)parts;
    facts_ = facts, ops_.clear(), opOf_.clear();
    std::vector<compute::product::Fact> said;
    for (const Fact& f : facts) said.push_back({f.s, opId(f), f.o});
    m_ = compute::product::Memory{};
    m_.learn(names, said);
    settle();
  }
  void take(const std::vector<std::string>& names, const std::vector<std::string>& parts, const std::vector<Fact>& facts,
            const Geometry& g) override {
    (void)parts;
    facts_ = facts, ops_.clear(), opOf_.clear();
    for (const Fact& f : facts) opId(f);
    m_ = compute::product::Memory{};
    m_.n = g.qubits, m_.concepts = names.size();
    m_.facts.clear();
    for (const Fact& f : facts) m_.facts.push_back({f.s, opId(f), f.o});
    m_.angle.assign(names.size() * std::size_t(m_.n), 0.0);
    const int D = 1 << m_.n;
    for (std::size_t c = 0; c < names.size(); ++c) split(&g.point[c * std::size_t(D)], &m_.angle[c * std::size_t(m_.n)]);
    settle();
  }
  Geometry geometry() override {
    Geometry g;
    const int D = 1 << m_.n;
    g.qubits = m_.n, g.bits = 32;
    g.point.resize(m_.concepts * std::size_t(D)), g.radius = radius_, g.wide = wide_;
    for (std::size_t c = 0; c < m_.concepts; ++c) expand(m_.at(std::uint32_t(c)), &g.point[c * std::size_t(D)]);
    return g;
  }
  std::vector<std::uint32_t> places() const override {
    std::map<std::vector<long long>, std::uint32_t> at;
    std::vector<std::uint32_t> out(m_.concepts);
    for (std::uint32_t c = 0; c < m_.concepts; ++c) {
      std::vector<long long> k;
      for (int j = 0; j < m_.n; ++j) k.push_back(std::llround(wrap(m_.at(c)[j]) * 1e9));
      out[c] = at.try_emplace(k, std::uint32_t(at.size())).first->second;
    }
    return out;
  }
  std::vector<float> radii() const override { return radius_; }
  float inner(std::uint32_t a, std::uint32_t b) const override { return float(m_.inner(m_.at(a), m_.at(b))); }
  std::vector<std::uint8_t> letGo(bool) const override { return std::vector<std::uint8_t>(facts_.size(), 0); }
  std::vector<std::uint8_t> implied() const override {
    std::vector<std::uint8_t> gone(facts_.size(), 0);
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::size_t>> toSame, fromSame;
    for (std::size_t i = 0; i < facts_.size(); ++i) {
      const std::uint32_t op = opOf_.at(key(facts_[i]));
      toSame[{op, facts_[i].o}].push_back(i), fromSame[{op, facts_[i].s}].push_back(i);
    }
    const auto inside = [&](std::uint32_t a, std::uint32_t t) {
      return a != t && wide_[t] && radius_[t] < radius_[a] && m_.inner(m_.at(a), m_.at(t)) >= radius_[t];
    };
    for (const auto& [k, fs] : toSame)
      for (const std::size_t i : fs)
        for (const std::size_t j : fs)
          if (inside(facts_[i].s, facts_[j].s)) gone[i] = 1;
    for (const auto& [k, fs] : fromSame)
      for (const std::size_t i : fs)
        for (const std::size_t j : fs)
          if (inside(facts_[i].o, facts_[j].o)) gone[i] = 1;
    return gone;
  }

  prog::Run run(const prog::Program& program) const override {
    const int n = m_.n;
    prog::Run r;
    std::vector<double> pts;   // the points the program is at (n angles each)
    std::vector<float> how;    // ... and how far each is to be trusted
    float rho = 1;
    bool point = true, whole = true;
    std::vector<float> work;
    for (std::size_t at = 0; at < program.size() && r.ok; ++at) {
      const prog::Instr& in = program[at];
      switch (in.op) {
        case prog::Op::Keep: case prog::Op::Meet: case prog::Op::Union: case prog::Op::SnapAll: case prog::Op::Check: case prog::Op::CheckAny:
          r.ok = false;   // (the canvas: not in product states yet)
          break;
        case prog::Op::Load:
          if (in.at >= m_.concepts) return r.ok = false, r;
          pts.assign(m_.at(in.at), m_.at(in.at) + n), how.assign(1, 1.0f), r.from = in.at, rho = radius_[in.at], point = !wide_[in.at];
          break;
        case prog::Op::Turn: {
          std::string k;
          for (; at < program.size() && program[at].op == prog::Op::Turn; ++at) k += std::to_string(program[at].at) + (program[at].back ? "^ " : " ");
          --at;
          // the operator as said, or read back (every turn undone, in reverse): its facts, from subject or object
          bool back = false;
          auto op = opOf_.find(k);
          if (op == opOf_.end()) {
            std::vector<std::pair<std::uint32_t, bool>> t;
            for (std::size_t i = at + 1 - countTurns(program, at); i <= at; ++i) t.push_back({program[i].at, !program[i].back});
            std::string kb;
            for (auto it = t.rbegin(); it != t.rend(); ++it) kb += std::to_string(it->first) + (it->second ? "^ " : " ");
            op = opOf_.find(kb), back = true;
          }
          std::vector<double> out;
          std::vector<float> howOut;
          if (op != opOf_.end())
            for (std::size_t q = 0; q < pts.size(); q += std::size_t(n))
              for (const std::size_t i : byOp_[op->second]) {
                const auto& f = m_.facts[i];
                const std::uint32_t from = back ? f.o : f.s;
                const double a = m_.inner(&pts[q], m_.at(from));
                if (a < radius_[from]) continue;   // the anchor's cap does not hold the point
                std::vector<double> x(static_cast<std::size_t>(n));
                m_.reflect(f, &pts[q], x.data());
                out.insert(out.end(), x.begin(), x.end());
                howOut.push_back(how[q / std::size_t(n)] * float(depth(a, radius_[from], wide_[from])));
              }
          pts.swap(out), how.swap(howOut);
          break;
        }
        case prog::Op::Ask: {
          std::vector<std::pair<float, std::uint32_t>> in2;
          work.resize(m_.concepts);
          for (std::size_t q = 0; q < pts.size(); q += std::size_t(n)) {
            scan_->inners(&pts[q], work.data());
            for (std::uint32_t c = 0; c < m_.concepts; ++c) {
              if (c == r.from || work[c] < radius_[c] - 1e-4f) continue;   // (the float scan: those near a bound in doubles)
              const double d = depth(m_.inner(&pts[q], m_.at(c)), radius_[c], wide_[c]) * double(how[q / std::size_t(n)]);
              if (d > 0) in2.push_back({float(d), c});
            }
          }
          std::sort(in2.begin(), in2.end(), [](const auto& a, const auto& b) { return a.second < b.second || (a.second == b.second && a.first > b.first); });
          r.ranked.clear();
          for (const auto& x : in2)
            if (r.ranked.empty() || r.ranked.back().second != x.second) r.ranked.push_back(x);
          std::sort(r.ranked.begin(), r.ranked.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
          r.ok = !r.ranked.empty();
          break;
        }
        case prog::Op::Snap:
          r.ok = !r.ranked.empty();
          if (r.ok) {
            const std::uint32_t c = r.ranked.front().second;
            bool held = false;
            for (std::size_t q = 0; q < pts.size(); q += std::size_t(n)) held = held || prog::within(m_.inner(&pts[q], m_.at(c)), rho, point, radius_[c]);
            whole = whole && held;
            r.from = c, rho = radius_[c], point = !wide_[c], pts.assign(m_.at(c), m_.at(c) + n), how.assign(1, 1.0f);
          }
          break;
        case prog::Op::Test: {
          if (in.at >= m_.concepts) return r.ok = false, r;
          double deepest = -1;
          bool held = false;
          for (std::size_t q = 0; q < pts.size(); q += std::size_t(n)) {
            const double a = m_.inner(&pts[q], m_.at(in.at));
            const double d = depth(a, radius_[in.at], wide_[in.at]);
            deepest = std::max(deepest, d > 0 ? d * double(how[q / std::size_t(n)]) : d);
            held = held || prog::within(a, rho, point, radius_[in.at]);
          }
          r.depth = float(deepest), r.whole = whole && held;
          break;
        }
      }
    }
    return r;
  }

 private:
  static double wrap(double t) { return std::fmod(std::fmod(t, compute::product::kTau) + compute::product::kTau, compute::product::kTau); }
  // depth in a cap, as compute's: below its bound, how far below; inside, 1 at its centre (a cap of its point alone: 1)
  double depth(double a, float r, bool wide) const {
    if (a < r) return a - 1.0;
    const double slack = 1e-6;
    return wide && a < 1.0 - slack ? (a - r) / (1.0 - double(r)) : 1.0;
  }
  static std::size_t countTurns(const prog::Program& p, std::size_t last) {
    std::size_t k = 0;
    while (k <= last && p[last - k].op == prog::Op::Turn) ++k;
    return k;
  }
  static std::string key(const Fact& f) {
    std::string k;
    for (int t = 0; t < f.n; ++t) k += std::to_string(f.turn[t].part) + (f.turn[t].back ? "^ " : " ");
    return k;
  }
  std::uint32_t opId(const Fact& f) {
    const std::string k = key(f);
    const auto it = opOf_.try_emplace(k, std::uint32_t(ops_.size()));
    if (it.second) ops_.push_back(k);
    return it.first->second;
  }
  // each concept's cap: the smallest about its point holding its alike group; the facts by operator; the scan
  void settle() {
    const std::size_t C = m_.concepts;
    radius_.assign(C, 1.0f), wide_.assign(C, 0);
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::uint32_t>> to, from;
    for (const auto& f : m_.facts) to[{f.v, f.o}].push_back(f.s), from[{f.v, f.s}].push_back(f.o);
    for (const auto* g : {&to, &from})
      for (const auto& [k, cs] : *g)
        for (const std::uint32_t a : cs)
          for (const std::uint32_t b : cs)
            if (a != b) radius_[a] = std::min(radius_[a], float(m_.inner(m_.at(a), m_.at(b))));
    for (std::size_t c = 0; c < C; ++c) {
      wide_[c] = radius_[c] < 1.0f - 1e-6f;
      if (!wide_[c]) radius_[c] = 1.0f - 1e-6f;   // a cap of its point alone: the float's own bound
    }
    byOp_.assign(ops_.size(), {});
    for (std::size_t i = 0; i < m_.facts.size(); ++i) byOp_[m_.facts[i].v].push_back(i);
    scan_ = std::make_unique<compute::product::Scan>(m_);
  }
  void expand(const double* t, float* x) const {
    const int D = 1 << m_.n;
    for (int k = 0; k < D; ++k) {
      double p = 1;
      for (int j = 0; j < m_.n; ++j) p *= (k >> j & 1) ? std::sin(t[j]) : std::cos(t[j]);
      x[k] = float(p);
    }
  }
  // a product state's angles, qubit by qubit: the leading eigenvector of each qubit's 2 x 2 unfolding (exact for a
  // product state)
  void split(const float* x, double* t) const {
    const int D = 1 << m_.n;
    for (int j = 0; j < m_.n; ++j) {
      double a = 0, b = 0, ab = 0;
      for (int k = 0; k < D; ++k)
        if (!(k >> j & 1)) {
          const double u = x[k], v = x[k | 1 << j];
          a += u * u, b += v * v, ab += u * v;
        }
      t[j] = 0.5 * std::atan2(2 * ab, a - b);
    }
    // the signs: each qubit's angle as the point's own coordinates give it (cos and sin of t_j up to one sign each)
    double p = 1;
    for (int j = 0; j < m_.n; ++j) p *= std::cos(t[j]);
    std::vector<float> y(static_cast<std::size_t>(D));
    expand(t, y.data());
    double dot = 0;
    for (int k = 0; k < D; ++k) dot += double(y[std::size_t(k)]) * x[k];
    if (dot < 0) t[0] += std::numbers::pi;   // (one sign in all: a product state's overall sign sits on any qubit)
    (void)p;
  }
  compute::product::Memory m_;
  std::vector<Fact> facts_;
  std::vector<std::string> ops_;
  std::map<std::string, std::uint32_t> opOf_;
  std::vector<std::vector<std::size_t>> byOp_;
  std::vector<float> radius_;
  std::vector<std::uint8_t> wide_;
  std::unique_ptr<compute::product::Scan> scan_;
};

inline std::shared_ptr<Backend> productBackend() { return std::make_shared<Product>(); }

}  // namespace synaptic
