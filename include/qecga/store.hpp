// qecga/store.hpp -- capsules, the facts between them, the reasoning over them, its trace, and its state saved and read.
//
// A fact "s p o" (predicate p, polarity 0 or pi, a weight) is the rotor exp(-theta/2 B) about the origin carrying s's
// point onto o's (B the unit bivector of their plane, theta their geodesic angle), and its link P(s) ^ P(o) ^ einf:
//
//   deduction    a point P with amplitude a under p (kAny: every relation, denials aside): the capsule P is at and each
//                class it belongs to, wherever that capsule's cap covers P (the cap test decides), and each fact s p o: P carried by the rotor (R P ~R); it holds where the carried point lies in s's cap
//                carried (R S ~R, the cap's OPNS sandwiched: the conformal test), and o is reached with amplitude
//                a w e^(I polarity) / sqrt(k), k the facts s p has (the fan-out keeps the norm)
//   abduction    the same back: the facts s p o into the capsule P is at, P carried by the reverse (~R P R)
//   induction    induce_parent_cap: over the capsules phase-aligned with the first (cos dphi >= cos tolerance), the cap
//                about their weighted mean direction as wide as the farthest member's cap reaches, its amplitude their
//                sum; each member's link set to the line through it and the parent, the parent one of its classes
//   constraints  candidates kept only inside every inclusion sphere and outside every exclusion sphere
//   fusion       past a budget, the most similar pair (similarity x alignment^2) fused into the cap enclosing both,
//                amplitudes added; an antiphase pair whose sum is nothing cancels, both let go
//
// State: every capsule's multivector exactly (hex floats), its key, radius, agent and label, and every fact; read back,
// the same store bit for bit, and the same answers.
#pragma once

#include <fstream>
#include <map>
#include <unordered_map>
#include <sstream>
#include <vector>

#include "capsule.hpp"

namespace qecga {

struct ReasoningTrace {
  std::vector<std::string> lines;
  bool on = true;
  void add(std::string l) {
    if (on) lines.push_back(std::move(l));
  }
  std::uint64_t digest() const {   // FNV-1a over the lines: the run's fingerprint
    std::uint64_t h = 1469598103934665603ULL;
    for (const auto& l : lines) {
      for (unsigned char c : l) h = (h ^ c) * 1099511628211ULL;
      h = (h ^ '\n') * 1099511628211ULL;
    }
    return h;
  }
};
inline std::string hex(std::uint64_t id) {
  char b[24];
  std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(id));
  return b;
}
inline std::string num(double x) {
  char b[32];
  std::snprintf(b, sizeof b, "%.6f", x);
  return b;
}
inline std::string ampSaid(const MV& a) { return num(magnitude(a)) + "@" + num(phaseOf(a)); }

inline constexpr std::uint16_t kAny = 0;   // a predicate that is every relation (denials aside)

struct Fact {
  std::uint64_t s = 0;
  std::uint16_t p = 0;
  std::uint64_t o = 0;
  double polarity = 0, weight = 1;
};
struct Branch {   // a point a step reached: its capsule, the carried point, its amplitude, how
  std::uint64_t capsule = 0;
  MV P, a;
  std::string how;
};

class Store {
 public:
  Space space;
  std::size_t budget = 1u << 20;
  ReasoningTrace trace;
  std::map<std::uint16_t, std::string> predicates;   // each predicate's label (at the edge only), saved with the state
  std::map<std::uint64_t, std::vector<std::uint64_t>> classes;   // each capsule's classes: whose facts reach it

  Capsule& put(const Capsule& c) { return caps_[c.id] = c; }
  bool has(std::uint64_t id) const { return caps_.count(id) != 0; }
  const Capsule& get(std::uint64_t id) const { return caps_.at(id); }
  Capsule& get(std::uint64_t id) { return caps_.at(id); }
  const std::map<std::uint64_t, Capsule>& capsules() const { return caps_; }
  const std::vector<Fact>& facts() const { return facts_; }
  void fact(const Fact& f) {
    out_[f.s].push_back(facts_.size()), in_[f.o].push_back(facts_.size());
    facts_.push_back(f);
    if (keepTurns) turns_.push_back(compile(f));
  }
  // whether each fact's compiled rotor is kept (else compiled where it is used: the same matrices) -- off for a memory
  // whose steps are each deduced once and their results kept (the English program's)
  bool keepTurns = true;
  // A fact's rotor compiled for the fused kernel: its 5x5 matrix each way (forward, and undone), and its angle.
  struct Turn {
    VersorMap fwd, back;
    double theta = 0;
    bool ok = false;
  };
  Turn compile(const Fact& f) const {
    Turn t;
    if (!caps_.count(f.s) || !caps_.count(f.o)) return t;
    const MV &P = get(f.s).point(), &Q = get(f.o).point();   // rotorOf(f)'s map, built straight from its plane and angle
    t.theta = space.angle(P, Q), t.fwd = VersorMap::rotation(Space::where(P), Space::where(Q), t.theta), t.back = t.fwd.inverse(), t.ok = true;
    return t;
  }
  Turn turnOf(std::size_t i) const { return i < turns_.size() && turns_[i].ok ? turns_[i] : compile(facts_[i]); }
  // A capsule's facts, by subject and by object: indices into facts() (indexed, so a step costs what it touches).
  const std::vector<std::size_t>& factsOf(std::uint64_t s) const { return at(out_, s); }
  const std::vector<std::size_t>& factsInto(std::uint64_t o) const { return at(in_, o); }

  MV rotorOf(const Fact& f) const { return space.rotorBetween(get(f.s).point(), get(f.o).point()); }
  MV linkOf(const Fact& f) const { return outer(outer(get(f.s).point(), get(f.o).point()), einf()); }
  static bool under(const Fact& f, std::uint16_t p) { return p == kAny ? f.polarity == 0 : f.p == p; }
  std::size_t fanOut(std::uint64_t s, std::uint16_t p) const {
    std::size_t k = 0;
    for (std::size_t i : factsOf(s)) k += under(facts_[i], p);
    return k;
  }
  // The capsules whose facts may reach point P of a branch at c: while P lies in c's cap, c and its classes (each still
  // tested by its cap); once an instruction has moved P off it, the capsules whose caps cover P where it is now.
  std::vector<std::uint64_t> reaching(std::uint64_t c, const MV& P) const {
    std::vector<std::uint64_t> out;
    if (caps_.count(c) && covers(get(c), P)) {
      out.push_back(c);
      if (const auto it = classes.find(c); it != classes.end())
        for (std::uint64_t k : it->second)
          if (caps_.count(k)) out.push_back(k);
      return out;
    }
    for (const auto& [id, cap] : caps_)
      if (covers(cap, P)) out.push_back(id);
    return out;
  }

  // One step forward (read only: it writes to `t`).
  std::vector<Branch> deduce(const Branch& b, std::uint16_t p, ReasoningTrace& t) const {
    std::vector<Branch> out;
    const V5 P = v5(b.P);
    for (const std::uint64_t sid : reaching(b.capsule, b.P)) {
      const Capsule& s = get(sid);
      if (!covers(s, P)) continue;
      const std::size_t k = fanOut(sid, p);
      if (!k) continue;
      for (std::size_t i : factsOf(sid)) {
        const Fact& f = facts_[i];
        if (!under(f, p) || !caps_.count(f.o)) continue;
        const Turn T = turnOf(i);   // R P ~R and R S ~R, each 25 multiply-adds (the fused kernel)
        const V5 P2 = unitWeight(T.fwd(P)), S2 = unitWeight(T.fwd(s.s5));
        const double test = mdot(P2, S2);
        const bool holds = test >= -kEps;
        const MV a2 = b.a * amplitude(f.weight / std::sqrt(double(k)), f.polarity);
        if (t.on)
          t.add("deduce " + hex(b.capsule) + (sid == b.capsule ? "" : " in " + hex(sid)) + " -p" + std::to_string(p) + "-> " + hex(f.o) +
                ": R P ~R, theta " + num(T.theta) + "; P'.S' " + num(test) + (holds ? " holds" : " fails") + "; amplitude " + ampSaid(a2));
        if (holds)
          out.push_back({f.o, mv(P2), a2, hex(b.capsule) + (sid == b.capsule ? "" : " in " + hex(sid)) + " -p" + std::to_string(f.p) + (f.polarity != 0 ? "!" : "") + "-> " + hex(f.o)});
      }
    }
    return out;
  }
  // Where a capsule's own point lands under predicate p (back: by the facts into it, undone): deduce and abduce fused,
  // keeping only the capsules landed in -- each fact's map applied to the point and to its subject's cap, the cap test
  // on what it carries, and the carried point in the capsule's cap; no branch, amplitude or trace made.
  std::vector<std::uint64_t> landed(std::uint64_t from, std::uint16_t p, bool back) const {
    std::vector<std::uint64_t> out;
    if (!has(from)) return out;
    const Capsule& c = get(from);
    const V5 P = v5(c.point());
    const auto in = [&](std::uint64_t id, const V5& at) {
      if (covers(get(id), at) && std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
    };
    if (!back) {
      for (const std::uint64_t sid : reaching(from, c.point())) {
        const Capsule& s = get(sid);
        if (!covers(s, P)) continue;
        for (const std::size_t i : factsOf(sid)) {
          const Fact& f = facts_[i];
          if (!under(f, p) || !caps_.count(f.o)) continue;
          const Turn T = turnOf(i);
          const V5 P2 = unitWeight(T.fwd(P));
          if (mdot(P2, unitWeight(T.fwd(s.s5))) >= -kEps) in(f.o, P2);
        }
      }
    } else {
      for (const std::size_t i : factsInto(from)) {
        const Fact& f = facts_[i];
        if (!under(f, p) || !caps_.count(f.s)) continue;
        const Turn T = turnOf(i);
        const V5 P2 = unitWeight(T.back(P));
        if (mdot(P2, unitWeight(T.back(c.s5))) >= -kEps) in(f.s, P2);
      }
    }
    return out;
  }
  // One step back: the reverse versor.
  std::vector<Branch> abduce(const Branch& b, std::uint16_t p, ReasoningTrace& t) const {
    std::vector<Branch> out;
    const V5 P = v5(b.P);
    for (std::size_t i : factsInto(b.capsule)) {
      const Fact& f = facts_[i];
      if (!under(f, p) || !caps_.count(f.s)) continue;
      const Capsule& o = get(f.o);
      const Turn T = turnOf(i);   // ~R P R and ~R S R by the inverse matrix
      const V5 P2 = unitWeight(T.back(P)), S2 = unitWeight(T.back(o.s5));
      const double test = mdot(P2, S2);
      const bool holds = test >= -kEps;
      const MV a2 = b.a * amplitude(f.weight / std::sqrt(double(fanOut(f.s, p))), f.polarity);
      if (t.on)
        t.add("abduce " + hex(b.capsule) + " <-p" + std::to_string(p) + "- " + hex(f.s) + ": ~R P R; P''.S'' " + num(test) + (holds ? " holds" : " fails") +
              "; amplitude " + ampSaid(a2));
      if (holds) out.push_back({f.s, mv(P2), a2, hex(f.s) + " -p" + std::to_string(f.p) + (f.polarity != 0 ? "!" : "") + "-> " + hex(b.capsule)});
    }
    return out;
  }

  // The parent cap over the members phase-aligned with the first; 0 where fewer than two align.
  std::uint64_t induce_parent_cap(std::vector<std::uint64_t> members, double tolerance = kPi / 4, std::uint32_t agent = 0) {
    std::sort(members.begin(), members.end());
    members.erase(std::unique(members.begin(), members.end()), members.end());
    std::vector<const Capsule*> in;
    for (std::uint64_t m : members) {
      const Capsule& c = get(m);
      if (in.empty() || alignment(c, *in.front()) >= std::cos(tolerance) - kEps) in.push_back(&c);
      else trace.add("induce: " + hex(m) + " left out (phase " + num(c.phase()) + ")");
    }
    if (in.size() < 2) return 0;
    V3 mean{};
    MV a;
    std::uint64_t fold = 0xC1A55ULL;
    for (const Capsule* c : in) mean = add3(mean, mul3(unit3(Space::where(c->point())), c->weight())), a = a + c->amp(), fold = mix(fold ^ c->id);
    const std::uint64_t id = field::pack(field::domain(in.front()->id), field::kClass, std::uint32_t(fold));
    Capsule parent = Capsule::make(space, id, "", 0.005, 0, 1, agent ? agent : in.front()->agent);
    double rho = 0;
    const MV centre = space.point(mean);
    for (const Capsule* c : in) rho = std::max(rho, space.angle(centre, c->point()) + c->rho);
    parent.place(space, mean, std::min(rho + 1e-6, kPi - 1e-6));
    parent.setAmp(a);
    std::string label;
    for (const Capsule* c : in) label += (label.empty() ? "{" : ",") + c->label;
    parent.label = label + "}";
    put(parent);
    for (const Capsule* c : in) {
      get(c->id).setLink(outer(outer(c->point(), parent.point()), einf()));
      auto& k = classes[c->id];
      if (std::find(k.begin(), k.end(), id) == k.end()) k.push_back(id);
    }
    trace.add("induce " + hex(id) + " over " + std::to_string(in.size()) + ": radius " + num(parent.rho) + ", amplitude " + ampSaid(a));
    return id;
  }

  bool admitted(std::uint64_t id, const std::vector<MV>& include, const std::vector<MV>& exclude) const {
    const MV P = get(id).point();
    for (const MV& S : include)
      if (!Space::covers(P, S)) return false;
    for (const MV& S : exclude)
      if (Space::covers(P, S)) return false;
    return true;
  }

  void fuse() {
    while (caps_.size() > budget && caps_.size() >= 2) {
      double best = -1;
      std::uint64_t a = 0, b = 0;
      for (auto i = caps_.begin(); i != caps_.end(); ++i)
        for (auto j = std::next(i); j != caps_.end(); ++j) {
          const double al = alignment(i->second, j->second), coh = (1 + al) / 2;
          const double score = similarity(space, i->second, j->second) * coh * coh;
          if (score > best + 1e-15) best = score, a = i->first, b = j->first;
        }
      const Capsule A = get(a), Bc = get(b);
      const MV sum = A.amp() + Bc.amp();
      caps_.erase(b);
      if (magnitude(sum) < 1e-9 * (A.weight() + Bc.weight())) {
        caps_.erase(a);
        facts_.erase(std::remove_if(facts_.begin(), facts_.end(), [&](const Fact& f) { return f.s == a || f.o == a || f.s == b || f.o == b; }), facts_.end());
        reindex();
        trace.add("fuse " + hex(a) + " + " + hex(b) + ": antiphase, cancelled");
        continue;
      }
      Capsule F = A;
      const V3 mean = add3(mul3(unit3(Space::where(A.point())), A.weight()), mul3(unit3(Space::where(Bc.point())), Bc.weight()));
      const MV c = space.point(mean);
      F.place(space, mean, std::min(std::max(space.angle(c, A.point()) + A.rho, space.angle(c, Bc.point()) + Bc.rho), kPi - 1e-6));
      F.setAmp(sum);
      F.label = A.label + "+" + Bc.label;
      caps_[a] = F;
      for (Fact& f : facts_) {
        if (f.s == b) f.s = a;
        if (f.o == b) f.o = a;
      }
      facts_.erase(std::remove_if(facts_.begin(), facts_.end(), [](const Fact& f) { return f.s == f.o; }), facts_.end());
      reindex();
      trace.add("fuse " + hex(a) + " + " + hex(b) + " (score " + num(best) + "): radius " + num(F.rho) + ", amplitude " + ampSaid(sum));
    }
  }

  // ---- state
  void save(std::ostream& out) const {
    out << "qecga-state 1\n";
    char b[40];
    std::snprintf(b, sizeof b, "%a", space.R);
    out << "space " << b << " " << budget << "\n";
    for (const auto& [id, c] : caps_) {
      std::snprintf(b, sizeof b, "%a", c.rho);
      out << "capsule " << hex(id) << " " << c.agent << " " << b << " " << hexOf(c.state) << " " << c.label << "\n";
    }
    for (const auto& [p, label] : predicates) out << "predicate " << p << " " << label << "\n";
    for (const auto& [m, ks] : classes)
      for (std::uint64_t k : ks) out << "class " << hex(m) << " " << hex(k) << "\n";
    for (const Fact& f : facts_) {
      char x[40], y[40];
      std::snprintf(x, sizeof x, "%a", f.polarity), std::snprintf(y, sizeof y, "%a", f.weight);
      out << "fact " << hex(f.s) << " " << f.p << " " << hex(f.o) << " " << x << " " << y << "\n";
    }
  }
  bool load(std::istream& in, std::string* err = nullptr) {
    std::string line;
    const auto fail = [&](const std::string& why) {
      if (err) *err = why;
      return false;
    };
    if (!std::getline(in, line) || line != "qecga-state 1") return fail("not a qecga state");
    caps_.clear(), facts_.clear(), out_.clear(), in_.clear(), turns_.clear(), predicates.clear(), classes.clear();
    while (std::getline(in, line)) {
      std::istringstream ls(line);
      std::string kind;
      ls >> kind;
      if (kind == "space") {
        std::string r;
        ls >> r >> budget;
        space.R = std::strtod(r.c_str(), nullptr);
      } else if (kind == "capsule") {
        std::string id, rho;
        Capsule c;
        ls >> id >> c.agent >> rho;
        c.id = std::stoull(id, nullptr, 16), c.rho = std::strtod(rho.c_str(), nullptr);
        for (double& x : c.state.c) {
          std::string v;
          ls >> v;
          x = std::strtod(v.c_str(), nullptr);
        }
        std::getline(ls >> std::ws, c.label);
        c.refresh();
        caps_[c.id] = c;
      } else if (kind == "class") {
        std::string m, k;
        ls >> m >> k;
        classes[std::stoull(m, nullptr, 16)].push_back(std::stoull(k, nullptr, 16));
      } else if (kind == "predicate") {
        std::uint16_t p = 0;
        ls >> p;
        std::getline(ls >> std::ws, predicates[p]);
      } else if (kind == "fact") {
        std::string s, o, pol, w;
        Fact f;
        ls >> s >> f.p >> o >> pol >> w;
        f.s = std::stoull(s, nullptr, 16), f.o = std::stoull(o, nullptr, 16);
        f.polarity = std::strtod(pol.c_str(), nullptr), f.weight = std::strtod(w.c_str(), nullptr);
        fact(f);
      } else if (!kind.empty()) {
        return fail("unknown line: " + kind);
      }
    }
    return true;
  }

 private:
  std::map<std::uint64_t, Capsule> caps_;
  std::vector<Fact> facts_;
  std::unordered_map<std::uint64_t, std::vector<std::size_t>> out_, in_;
  static const std::vector<std::size_t>& at(const std::unordered_map<std::uint64_t, std::vector<std::size_t>>& m, std::uint64_t k) {
    static const std::vector<std::size_t> none;
    const auto it = m.find(k);
    return it == m.end() ? none : it->second;
  }
  void reindex() {
    out_.clear(), in_.clear(), turns_.clear();
    for (std::size_t i = 0; i < facts_.size(); ++i) {
      out_[facts_[i].s].push_back(i), in_[facts_[i].o].push_back(i);
      if (keepTurns) turns_.push_back(compile(facts_[i]));
    }
  }
  std::vector<Turn> turns_;
};

}  // namespace qecga
