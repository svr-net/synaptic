// qecga/answer.hpp -- answering by the facts' operators (the owner, 2026-11-24): skills extracted from a set of heads
// as qecga programs, the question's reads answered by the facts that carry its concepts into their objects' caps
// (alone, chosen by meaning across relations, or two composed), checked against the question's own concepts, its
// kind, and every part of it (refinement over operators), several concepts said together only where every read
// agrees. Used by the engine (live.hpp, on the region of the store a question opens) and by experiments/heads.cpp.
#pragma once
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "qecga/agents.hpp"
#include "qecga/kernels.hpp"
#include "synaptic/english.hpp"

namespace qecga::live::answering {
namespace en = synaptic::english;

inline const Space kSpace{};
inline V3 dirOf(const MV& point) {
  const V5 u = unitWeight(v5(point));
  return unit3({u.c[0], u.c[1], u.c[2]});
}
inline double angle(V3 a, V3 b) { return std::acos(std::max(-1.0, std::min(1.0, dot3(a, b)))); }
// a cap: centre and radius, and its IPNS sphere
struct Cap {
  V3 c{1, 0, 0};
  double rho = 0;
  V5 sphere() const { return unitWeight(CapSphere::of(c, rho).s); }   // its IPNS sphere, made by the fused kernel
  bool holds(V3 d) const { return angle(c, d) <= rho * (1 + 1e-9) + 1e-12; }
};
inline Cap capOver(const std::vector<V3>& ds, double floor) {   // the smallest cap (about their mean) holding directions
  Cap k;
  V3 m{0, 0, 0};
  for (const V3& d : ds) m = add3(m, d);
  k.c = dot3(m, m) > 1e-24 ? unit3(m) : ds.at(0), k.rho = floor;
  for (const V3& d : ds) k.rho = std::max(k.rho, angle(k.c, d) * (1 + 1e-9) + 1e-12);
  return k;
}
// a skill's program compiled once by the fused kernels (compute/qecga/kernels.hpp): its domain's sphere, and its steps
// (a rotation, then a dilation toward a cap) composed into one 5x5 map -- each head then tested in five multiply-adds
// and carried in one pass
struct Fused {
  V5 include;
  VersorMap map = identityMap();
};
struct Run {
  bool ran = false;
  V3 dir{1, 0, 0};
};
inline Run run(const Fused& f, V3 d) {   // the domain: the head's point inside its sphere, then carried
  if (mdot(pointV5(d), f.include) < -1e-12) return {};
  return {true, carry(f.map, d)};
}
// a versor's plane and angle, for OP_BIVECTOR_EXP (none for the identity)
inline bool planeOf(const MV& U, std::pair<V3, V3>* plane, double* theta) {
  const MV G = gradePart(U, 2);
  const double g = std::sqrt(std::max(0.0, -scalarProduct(G, G)));
  *theta = 2 * std::atan2(g, U[0]);
  if (g < 1e-12) return false;
  const MV Bh = G * (1 / g);
  V3 a{0, 0, 0};
  for (const V3 t : {V3{1, 0, 0}, V3{0, 1, 0}, V3{0, 0, 1}}) {
    const MV v = lcont(vec(t), Bh);
    const V3 d{v[E1], v[E2], v[E3]};
    if (dot3(d, d) > dot3(a, a)) a = d;
  }
  a = unit3(a);
  const MV wv = lcont(vec(a), Bh);
  V3 w = unit3({wv[E1], wv[E2], wv[E3]});
  const auto agree = [&](V3 to) { return scalarProduct(Space::rotor(a, to, *theta), reverse(U)); };
  if (agree(mul3(w, -1)) > agree(w)) w = mul3(w, -1);
  *plane = {a, w};
  return true;
}

// One question answered on a set of heads (es: their capsules, settled; verbV: their verbs' versors; senseOf: a
// concept's senses, where they are held apart from it). The answer said, or "" where nothing answers.
// What an answer said: its words, its concepts (the answer first), and the facts that carried the question's
// concept into them (subject, relation, object).
struct Said {
  std::string text;
  std::vector<std::uint64_t> ids;
  std::vector<std::tuple<std::uint64_t, std::uint16_t, std::uint64_t>> facts;
};
template <class KeptT>
inline Said solveSaid(std::vector<Entry>& es, VerbSenses& verbV, KeptT& kept, const std::string& q,
                      const std::unordered_map<std::uint64_t, std::vector<std::uint64_t>>& senseOf) {
  Said told;
  std::unordered_map<std::uint64_t, std::size_t> at;
  std::vector<MV> head(es.size());
  for (std::size_t i = 0; i < es.size(); ++i) at[es[i].cap.id] = i, head[i] = es[i].cap.state;
  // ---- adaptive skills over heads (the shared transformation)
  struct Skill {
    std::uint16_t p;
    MV sum;
    std::vector<std::pair<std::size_t, std::size_t>> facts;   // subject, object
    Cap domain, codomain;
    Fused fwd, back;
  };
  std::vector<Skill> lib;
  std::map<std::uint16_t, std::vector<std::size_t>> ofRel;
  std::size_t facts = 0;
  const auto pointOf = [&](std::size_t i) { return dirOf(gradePart(head[i], 1)); };
  const auto capOf = [&](std::size_t i) { return Cap{pointOf(i), es[i].cap.rho}; };
  for (const Entry& e : es)
    for (const auto& [p, o, pol] : e.out) {
      if (pol != 0 || !at.count(o)) continue;   // a denial is its own operator; not compiled here
      const std::size_t si = at[e.cap.id], oi = at[o];
      const MV R = kSpace.rotorBetween(gradePart(head[si], 1), gradePart(head[oi], 1));
      ++facts;
      bool done = false;
      for (std::size_t k : ofRel[p]) {
        const MV S = lib[k].sum + R;
        const double n = std::sqrt(std::fabs(norm2(S)));
        if (n < 1e-9) continue;
        V3 to;   // the fused rotation (compute/qecga/kernels.hpp), else the general sandwich
        if (!rotateDir(S, pointOf(si), &to)) to = dirOf(gradePart(sandwich(S * (1 / n), head[si]), 1));
        if (capOf(oi).holds(to)) {
          lib[k].sum = S, lib[k].facts.push_back({si, oi}), done = true;
          break;
        }
      }
      if (!done) ofRel[p].push_back(lib.size()), lib.push_back({p, R, {{si, oi}}, {}, {}, {}, {}});
    }
  // ---- the program, its domain, its codomain, the check
  std::size_t split = 0;
  const auto build = [&](Skill& k) {
    const MV U = k.sum * (1 / std::sqrt(std::fabs(norm2(k.sum))));
    std::vector<V3> subj;
    for (const auto& [si, oi] : k.facts) subj.push_back(pointOf(si));
    double floorRho = 0;
    for (const auto& [si, oi] : k.facts) floorRho = std::max(floorRho, es[si].cap.rho);
    k.domain = capOver(subj, floorRho);
    Fused pr;
    pr.include = k.domain.sphere();
    std::pair<V3, V3> plane;
    double theta = 0;
    const bool turns = planeOf(U, &plane, &theta);
    MV dil;
    bool dilates = false;
    if (turns) pr.map = VersorMap::of(Space::rotor(plane.first, plane.second, theta));
    // every fact to one object: contract toward its cap, so many subjects land in it (a conformal mapping, not a count)
    bool one = true;
    for (const auto& [si, oi] : k.facts) one = one && oi == k.facts[0].second;
    if (one && k.facts.size() > 1) {
      const std::size_t o = k.facts[0].second;
      double far = 0;
      for (const auto& [si, oi] : k.facts) {
        const Run r = run(pr, pointOf(si));
        if (r.ran) far = std::max(far, angle(pointOf(o), r.dir));
      }
      if (far > es[o].cap.rho) {
        const double x = std::log(std::tan(es[o].cap.rho / 2) / std::tan(far / 2));
        dil = kSpace.dilation(pointOf(o), -x), dilates = true;   // the inverse's, below
        pr.map = compose(VersorMap::of(kSpace.dilation(pointOf(o), x)), pr.map);
      }
    }
    std::vector<V3> carried;
    for (const auto& [si, oi] : k.facts) {
      const Run r = run(pr, pointOf(si));
      if (r.ran) carried.push_back(r.dir);
    }
    // its codomain: the cap holding what it carries to and the caps of the objects it carries into (their points, their
    // radius its floor) -- as its domain holds its subjects' caps
    double floorO = 0;
    for (const auto& [si, oi] : k.facts) carried.push_back(pointOf(oi)), floorO = std::max(floorO, es[oi].cap.rho);
    k.codomain = carried.empty() ? Cap{} : capOver(carried, floorO);
    k.fwd = pr;
    // its inverse: the steps undone in reverse order (the dilation's, then the rotation's), its domain the codomain
    Fused bk;
    bk.include = k.codomain.sphere();
    if (dilates) bk.map = VersorMap::of(dil);
    if (turns) bk.map = compose(VersorMap::of(Space::rotor(plane.first, plane.second, -theta)), bk.map);
    k.back = bk;
  };
  for (std::size_t k = 0; k < lib.size(); ++k) build(lib[k]);
  // the check: a fact its skill does not carry into its object's cap is split off into a skill of its own
  for (std::size_t k = 0, n = lib.size(); k < n; ++k) {
    std::vector<std::pair<std::size_t, std::size_t>> keep, off;
    for (const auto& f : lib[k].facts) {
      const Run r = run(lib[k].fwd, pointOf(f.first));
      (r.ran && capOf(f.second).holds(r.dir) ? keep : off).push_back(f);
    }
    if (off.empty()) continue;
    if (keep.empty()) keep.push_back(off.front()), off.erase(off.begin());   // none carried: each fact its own skill
    lib[k].facts = keep, lib[k].sum = MV{};
    for (const auto& [si, oi] : keep) lib[k].sum = lib[k].sum + kSpace.rotorBetween(gradePart(head[si], 1), gradePart(head[oi], 1));
    build(lib[k]);
    for (const auto& [si, oi] : off) {
      ofRel[lib[k].p].push_back(lib.size());
      lib.push_back({lib[k].p, kSpace.rotorBetween(gradePart(head[si], 1), gradePart(head[oi], 1)), {{si, oi}}, {}, {}, {}, {}});
      build(lib.back()), ++split;
    }
  }
  std::size_t many = 0;
  for (const Skill& k : lib) many += k.facts.size() > 1;
  if (std::getenv("HEADS_DIAG")) std::fprintf(stderr, "%zu heads, %zu facts: %zu skills (%zu from more than one fact), %zu facts split off by the check\n", es.size(), facts, lib.size(), many, split);
  // an index of caps, only to find candidates quickly; every decision is the cap test. Caps are banded by radius, each
  // band a grid whose cell is as wide as its widest cap: a cap holding a point has its centre within one cell of it on
  // every axis (a chord is never longer than its arc), so the neighbouring cells of each band hold every candidate
  struct Band {
    double cell;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> grid;
  };
  std::vector<Band> bands;
  const auto key = [](V3 d, double cell, int dx, int dy, int dz) {
    const auto q = [&](double x, int o) { return std::uint64_t(std::int64_t(std::floor(x / cell)) + o + (1 << 20)) & 0x1FFFFF; };
    return q(d.x, dx) << 42 | q(d.y, dy) << 21 | q(d.z, dz);
  };
  for (std::size_t i = 0; i < es.size(); ++i) {
    double cell = 0.02;
    std::size_t b = 0;
    while (cell < es[i].cap.rho && cell < 4) cell *= 2, ++b;
    while (bands.size() <= b) bands.push_back({0.02 * std::pow(2.0, double(bands.size())), {}});
    bands[b].grid[key(dirOf(gradePart(head[i], 1)), bands[b].cell, 0, 0, 0)].push_back(std::uint32_t(i));
  }
  const auto near = [&](V3 d) {
    std::vector<std::uint32_t> out;
    for (const Band& bd : bands)
      for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
          for (int dz = -1; dz <= 1; ++dz)
            if (const auto it = bd.grid.find(key(d, bd.cell, dx, dy, dz)); it != bd.grid.end())
              out.insert(out.end(), it->second.begin(), it->second.end());
    return out;
  };
  // the settled verbs' versors (synaptic settle writes them at q/v): what each relation does to any head
  const auto named = [&](const std::string& phrase, const std::string& hd) {
    std::vector<std::size_t> out;
    for (const std::string* w : {&phrase, &hd}) {
      const auto* lines = kept.word(lowered(lastWord(*w)));
      if (!lines) continue;
      for (const WordLine& l : *lines)
        if (lowered(l.phrase) == lowered(*w) && at.count(l.id)) {
          out.push_back(at[l.id]);
          if (const auto it = senseOf.find(l.id); it != senseOf.end())
            for (std::uint64_t sid : it->second)
              if (at.count(sid)) out.push_back(at[sid]);
        }
      if (!out.empty()) break;
      // a phrase the store does not hold ("newer idea", "Norman religion") is not its head ("idea", "religion"): the
      // head is another concept, and its facts say nothing of what was asked
      if (lowered(phrase) != lowered(hd)) break;
    }
    return out;
  };
  {
    std::string said;

    // the question's reads, and each passive read's active form too ("what was affected by the refurbishment": the
    // refurbishment affected what) -- a passive's agent is the active subject
    const auto asks = [&] {
      auto v = en::asksOf(q);
      const std::size_t n = v.size();
      for (std::size_t i = 0; i < n; ++i) {
        const en::Ask& x = v[i];
        if (x.wider || x.polar || x.read.op.terms.empty() || x.read.op.terms[0].inner || x.read.op.terms[0].role != "by") continue;
        en::Ask y = x;
        y.back = !x.back, y.read.op.terms[0].role.clear();
        v.push_back(std::move(y));
      }
      return v;
    }();
    // checking (step 6): the concepts the question itself names are what it says, not what it asks -- a result that is
    // one of them answers nothing
    std::set<std::size_t> given;
    for (const en::Ask& x : asks)
      for (std::size_t i : named(x.known, x.knownLemma)) given.insert(i);
    {   // and every concept the question says, wherever it stands in it ("Ice cores, varves and what else ...?")
      const auto ws = en::sentencesOf(q);
      std::string said_ = " ";
      // only its content words name concepts: "does" is no "doe", "what" no concept
      for (const auto& w : ws)
        for (const auto& x : w) {
          const auto c = en::reading::classOf(x);
          const bool content = c == en::reading::Cls::Word || c == en::reading::Cls::Number || c == en::reading::Cls::Verb;
          said_ += (content ? en::singular(lowered(x)) : std::string("|")) + " ";
        }
      if (std::getenv("HEADS_DIAG")) std::fprintf(stderr, "   says:%s\n", said_.c_str());
      const auto folded = [](const std::string& label) {
        std::string o;
        for (const auto& w : en::sentencesOf(label))
          for (const auto& x : w) o += (o.empty() ? "" : " ") + en::singular(lowered(x));
        return o;
      };
      for (std::size_t i = 0; i < es.size(); ++i)
        if (!es[i].cap.label.empty() && said_.find(" " + folded(es[i].cap.label) + " ") != std::string::npos) given.insert(i);
    }
    const bool diag = std::getenv("HEADS_DIAG");
    if (diag) {
      std::fprintf(stderr, "Q %s\n", q.c_str());
    }
    // every read of the question is tried, and the answer is the one carried deepest into a cap (the cap test's value,
    // never a count or an order); a read that only widens the verb's role is tried where no other read answers
    double best = 0;
    std::size_t pick = es.size();
    std::map<std::size_t, double> total;
    std::vector<std::map<std::size_t, double>> reached;   // what each read reached
    std::vector<std::map<std::size_t, std::size_t>> reachedFrom;
    std::vector<bool> backOf;   // each read: asked of its verb's object
    std::map<std::size_t, std::set<std::size_t>> via;
    std::map<std::pair<std::uint16_t, bool>, std::vector<VersorMap>> verbMaps;   // each verb's senses compiled once
    std::unordered_map<std::size_t, std::pair<bool, CapSphere>> spheres;              // each cap's sphere once
    std::map<std::tuple<std::size_t, std::uint16_t, bool>, std::vector<V3>> carried;   // the answer agent's: each concept as each verb's senses carry it
    Store none;   // the agents of an answer hold no capsules of their own: the region's are read here
    Runtime agents(none);
    std::set<std::size_t> properties;   // what a "be" read reached that is a property, not a thing
    std::set<std::size_t> backed;   // what a fact of the asked relation itself bears out (its cap test passes)
    std::map<std::size_t, std::size_t> parts_;   // how many parts of the question reach each candidate
    std::size_t questionParts_ = 0;                // how many parts of the question reach anything at all   // for each concept reached: the concepts it was reached from
    for (int pass = 0; pass < 2 && pick == es.size(); ++pass)
    for (const en::Ask& x : asks) {
      if (x.wider != (pass == 1)) continue;
      if (diag) {
        const auto& t0 = x.read.op.terms.empty() ? synaptic::Term{} : x.read.op.terms[0];
        const std::uint16_t p0 = x.read.op.terms.empty() ? 0 : kept.pred(t0.verb, t0.role, false);
        std::fprintf(stderr, "   ask %s verb=%s@%s back=%d polar=%d known='%s'/'%s' pred=%u skills=%zu named=%zu\n", x.back ? "?vo" : "sv?",
                     t0.verb.c_str(), t0.role.c_str(), x.back, x.polar, x.known.c_str(), x.knownLemma.c_str(), p0,
                     ofRel.count(p0) ? ofRel[p0].size() : 0, named(x.known, x.knownLemma).size());
        for (std::size_t h : named(x.known, x.knownLemma))
          if (ofRel.count(p0))
            for (std::size_t k : ofRel[p0]) {
              const Run r = run(x.back ? lib[k].back : lib[k].fwd, pointOf(h));
              std::fprintf(stderr, "      skill %zu (%zu facts, first %s->%s) holds=%d ran=%d\n", k, lib[k].facts.size(),
                           es[lib[k].facts[0].first].cap.label.c_str(), es[lib[k].facts[0].second].cap.label.c_str(),
                           (x.back ? lib[k].codomain : lib[k].domain).holds(pointOf(h)), r.ran);
            }
      }
      if (x.polar || x.read.op.terms.empty() || x.read.op.terms[0].inner) continue;
      const auto& t = x.read.op.terms[0];
      const std::uint16_t p = kept.pred(t.verb, t.role, false);
      if (!p || !ofRel.count(p)) continue;
      const auto known = named(x.known, x.knownLemma);
      if (known.empty()) continue;
      // answering is applying operators: a fact "s v o" is the operator (the rotor from s to o) that carries s into o's
      // cap, so what a read reaches is what the facts' operators, alone or composed, carry its concept into -- never a
      // concept that merely lies near where a generalised program lands. Skills and the settled verbs' versors decide
      // which facts apply (by what their operators do, matching by meaning); the cap test decides that they hold.
      std::map<std::size_t, double> found;   // each concept this read reaches, as deep as it lands (1: a fact holds)
      std::map<std::size_t, std::size_t> from_;   // for a concept one fact reaches: the concept that fact is of
      const auto offer = [&](std::size_t i, double d) {
        if (!given.count(i)) found[i] = std::max(found[i], d);
      };
      // how deep a fact lands: where the asked verb's settled versor carries the read's concept, tested in the fact's
      // other concept's cap -- a fact holds (its own operator carries exactly), and how well it fits what the asked
      // relation does is that cap test, from 1/2 (it holds) to 1 (the relation carries the concept to its centre)
      // the asked verb's senses, each compiled once into its 5x5 map (the fused kernel), forward or back
      const auto sensesOf = [&](std::uint16_t rel, bool back) -> const std::vector<VersorMap>& {
        auto& M = verbMaps[{rel, back}];
        if (M.empty())
          for (const MV& U : verbV[rel]) M.push_back(VersorMap::of(back ? reverse(U) : U));
        return M;
      };
      // ---- the verb agents and the answer agent (qecga/agents.hpp): a concept carried by the asked verb is a program
      // run on them -- the verb agent carries the concept's point by each of its senses (OP_VERB_CARRY, the fused 5x5
      // maps) and sends each carried point to the answer agent, which keeps them (its own state) for the cap tests
      const auto carriedBy = [&](std::size_t h, std::uint16_t rel, bool back) -> const std::vector<V3>& {
        const auto key = std::tuple{h, rel, back};
        if (const auto it = carried.find(key); it != carried.end()) return it->second;
        auto& mine = carried[key];
        if (!verbV.count(rel) || verbV[rel].empty()) return mine;
        agents.serve(Kind::Verb, [&](const Program& prog, std::uint32_t, std::uint32_t id, std::vector<Message>& in, std::vector<Message>& out,
                                     std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
          for (const Message& m : in) {
            const Instr& at = prog.code.at(m.pc);
            if (at.op != OP_VERB_CARRY) throw std::runtime_error("verb agent: no such op");
            for (const VersorMap& M : sensesOf(std::uint16_t(indexOf(id)), at.x != 0)) {
              Message n = m;
              n.b.P = mv(M(v5(m.b.P))), n.pc = m.pc + 1, n.receiver = agentId(Kind::Answer, 0);
              out.push_back(std::move(n));
            }
          }
        });
        agents.serve(Kind::Answer, [&](const Program&, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>&,
                                       std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
          for (const Message& m : in) mine.push_back(dirOfV5(v5(m.b.P)));   // what a sense carried the concept to
        });
        Program prog;
        prog.code = {{OP_VERB_CARRY, rel, back ? 1.0 : 0.0}};
        Message first;
        first.receiver = agentId(Kind::Verb, rel), first.b.capsule = h, first.b.P = mv(pointV5(pointOf(h)));
        agents.deliver(prog, {first});
        return mine;
      };
      const auto fit = [&](std::size_t h, std::size_t other, bool back) {
        if (!verbV.count(p) || verbV[p].empty()) return 0.5;
        // the deepest any sense of the verb carries the concept into the other's cap (its sphere made once)
        auto& C = spheres[other];
        if (!C.first) C = {true, CapSphere::of(pointOf(other), es[other].cap.rho)};
        double d = -1;
        for (const V3& E : carriedBy(h, p, back)) d = std::max(d, C.second.depth(E));
        return 0.5 + 0.5 * std::max(0.0, std::min(1.0, d));
      };
      const auto denied = [&](std::size_t si, std::uint16_t rel, std::size_t oi) {   // "s not v o" said too
        for (const auto& [pp, o, pol] : es[si].out)
          if (pp == rel && pol != 0 && o == es[oi].cap.id) return true;
        return false;
      };
      // a property, not a thing: a concept that takes part in no relation but "be", either way ("DNA is independent",
      // "DNA is similar across species") -- read off the store's own facts of it, by incidence alone; "what is X" asks
      // for a thing X is ("DNA is a molecule that carries genetic information"): where a read reaches things, its
      // properties are not the answer (below)
      const std::uint16_t beOp = kept.pred("be", "", false);
      std::set<std::uint16_t> beFamily;   // "be" in any role ("be@across")
      for (const auto& [pp, vr] : kept.preds())
        if (vr.first == "be" || vr.first == "kind") beFamily.insert(pp);
      const auto property = [&](std::size_t i) {   // every fact of it, either way, a "be": it takes part in no relation
        const Entry* full = kept.find(es[i].cap.id);
        if (!full) return false;
        for (const auto& [pp, o, pol] : full->out)
          if (!beFamily.count(pp)) return false;
        for (std::uint64_t sub : full->in)   // each fact into it, read from its subject
          if (const Entry* se = kept.find(sub))
            for (const auto& [pp, o, pol] : se->out)
              if (o == es[i].cap.id && !beFamily.count(pp)) return false;
        return true;
      };
      // a concept not yet settled (added after the store was settled: a chat upload, a new ingest) still lies where its
      // key placed it; the settled geometry cannot test its facts' fit, so a fact of it is backed by its own operator,
      // which carries its subject into its object's cap exactly
      const auto unsettled = [&](std::size_t i) { return angle(pointOf(i), placeOf(es[i].cap.id)) < 1e-6; };   // acos resolves no finer than ~1.5e-8
      const auto stated = [&](std::size_t k, std::size_t h, bool back, double d) {   // skill k's facts naming h
        bool any = false;
        for (const auto& [si, oi] : lib[k].facts)
          if ((back ? oi : si) == h && !denied(si, lib[k].p, oi)) {
            const std::size_t other = back ? si : oi;
            if (lib[k].p == beOp && !back && property(oi)) properties.insert(oi);
            offer(other, d * fit(h, other, back)), any = true;
            if (!given.count(other)) via[other].insert(h);
            // a fact of h itself, under one relation, whose object's cap holds where the asked verb carries h (the cap test
            // passes: fit above 1/2) -- the facts the relation itself bears out, which together are one answer
            if (d == 1.0 && !given.count(other) && (fit(h, other, back) > 0.5 || unsettled(h) || unsettled(other)))
              from_[other] = h * 65536 + lib[k].p;
            if (d == 1.0 && !given.count(other) && lib[k].p == p && (fit(h, other, back) > 0.5 || unsettled(h) || unsettled(other)))
              backed.insert(other);
            if (std::getenv("HEADS_FIT")) std::fprintf(stderr, "fit %s -%s-> %s = %.3f (cap %.3f) unsettled %d %d (%.3g)\n", es[h].cap.label.c_str(), kept.verbSaid(p, 0).c_str(), es[other].cap.label.c_str(), fit(h, other, back), es[other].cap.rho, unsettled(h), unsettled(other), angle(pointOf(h), placeOf(es[h].cap.id)));
          }
        return any;
      };
      // the asked relation's own facts on the read's concept
      for (std::size_t k : ofRel[p])
        for (std::size_t h : known) stated(k, h, x.back, 1.0);
      // matching by meaning: where the asked relation says nothing of the concept, the facts of any other relation
      // whose skill carries the concept where the asked verb's own versor carries it (into one concept's cap) -- the
      // skill does what was asked; for "? v o" the inverses (a versor's reverse undoes it)
      if (found.empty() && verbV.count(p) && !verbV[p].empty())
        for (std::size_t h : known) {
          const std::vector<V3>& Es = carriedBy(h, p, x.back);   // where each sense of the asked verb carries the concept
          for (std::size_t k = 0; k < lib.size(); ++k) {
            if (lib[k].p == p) continue;
            bool names = false;
            for (const auto& [si, oi] : lib[k].facts) names = names || (x.back ? oi : si) == h;
            if (!names) continue;
            const Run r = run(x.back ? lib[k].back : lib[k].fwd, pointOf(h));
            if (!r.ran) continue;
            const V3 d = r.dir;
            bool agrees = false;
            for (std::uint32_t i : near(d))
              if (i != h && Cap{pointOf(i), es[i].cap.rho}.holds(d))
                for (const V3& E : Es) agrees = agrees || Cap{pointOf(i), es[i].cap.rho}.holds(E);
            if (agrees) stated(k, h, x.back, 1.0);
          }
        }
      // composition: where nothing above reaches, two facts chained (V2 V1) -- the first of any relation from the
      // concept, the second of the asked relation from where the first carried it; each fact's operator carries
      // exactly, so the chain does -- half as deep as one fact, an answer only where no single fact gives one
      if (found.empty())
        for (std::size_t h : known)
          for (const Skill& k1 : lib)
            for (const auto& [s1, o1] : k1.facts) {
              if ((x.back ? o1 : s1) != h) continue;
              const std::size_t mid = x.back ? s1 : o1;
              if (given.count(mid)) continue;
              for (std::size_t k2 : ofRel[p]) stated(k2, mid, x.back, 0.5);
            }
      // the reads meet: where several reads of one question reach one concept, their depths add (the interference of
      // branches meeting at one concept); the answer is the concept the reads together reach deepest
      for (const auto& [i, d] : found)
        if ((total[i] += d) > best) best = total[i], pick = i;
      reached.push_back(found), reachedFrom.push_back(from_), backOf.push_back(x.back);
    }
    // ---- the answer agent's program (qecga/agents.hpp): its candidates are its branches, one at each candidate's
    // capsule, the reads' depth its amplitude; four steps choose among them in turn -- the kind the question asks,
    // refinement by the question's parts, a thing before a property, abstaining where nothing backs the answer
    const auto kindStep = [&] {
      // checking against the kind the question asks ("what type of reproduction", "what system"): where a candidate's
      // own "kind" or "be" fact carries it into that kind, only such candidates answer -- the result must fit what was asked
      {
        std::string kindWord;
        for (const auto& w : en::sentencesOf(q))
          for (std::size_t k = 0; k + 1 < w.size() && kindWord.empty(); ++k) {
            const std::string l = lowered(w[k]);
            if (l != "what" && l != "which") continue;
            std::size_t j = k + 1;
            std::string last;
            const auto open = [&](std::size_t at) {
              return at < w.size() && !en::Grammar::functionWords().count(lowered(w[at])) && !en::Grammar::here().is(lowered(w[at]), "verb");
            };
            while (open(j)) last = lowered(w[j]), ++j;
            if ((last == "type" || last == "kind" || last == "sort" || last == "form") && j < w.size() && lowered(w[j]) == "of")
              for (last.clear(), ++j; j < w.size() && open(j);) last = lowered(w[j]), ++j;
            kindWord = last.empty() ? "" : en::singular(last);
          }
        const std::uint16_t kindOp = kept.pred("kind", "", false), be = kept.pred("be", "", false);
        if (!kindWord.empty() && (kindOp || be) && !total.empty()) {
          std::set<std::size_t> kinds;
          for (std::size_t i : named(kindWord, kindWord)) kinds.insert(i);
          const auto fits = [&](std::size_t i) {
            for (const auto& [p, o, pol] : es[i].out)
              if ((p == kindOp || p == be) && pol == 0 && at.count(o) && kinds.count(at[o])) return true;
            return false;
          };
          bool any = false;
          for (const auto& [i, t] : total) any = any || fits(i);
          if (any) {
            best = 0, pick = es.size();
            for (auto it = total.begin(); it != total.end();)
              if (!fits(it->first)) it = total.erase(it);
              else {
                if (it->second > best) best = it->second, pick = it->first;
                ++it;
              }
          }
        }
      }
    };
    const auto refineStep = [&] {
      // refinement over operators (a diffusion model's parallel refinement, translated without reading meaning from where
      // points lie): every part of the question is a constraint -- each read, by the concepts its facts reach; each
      // concept the question names that no read starts from, by the concepts its own facts carry it into, alone or two
      // composed. A candidate's support is the set of parts that reach it. One candidate outranks another only where its
      // support holds all of the other's and more (inclusion: no count, no weight); among candidates none outranks, the
      // reads' depth decides. Every part of the question meets the answer at once, as an LLM's attention does.
      if (pick < es.size() && !total.empty()) {
        std::unordered_map<std::uint64_t, std::size_t> atq;
        for (std::size_t i = 0; i < es.size(); ++i) atq[es[i].cap.id] = i;
        std::vector<std::set<std::size_t>> parts;   // what each part of the question reaches
        for (const auto& r : reached) {
          std::set<std::size_t> c;
          for (const auto& [i, d] : r) c.insert(i);
          if (!c.empty()) parts.push_back(std::move(c));
        }
        std::set<std::size_t> starts;
        for (const auto& [i, hs] : via) starts.insert(hs.begin(), hs.end());
        std::vector<std::vector<std::size_t>> nb(es.size());   // facts either way
        for (std::size_t i = 0; i < es.size(); ++i)
          for (const auto& [p, o, pol] : es[i].out)
            if (atq.count(o) && atq[o] != i) nb[i].push_back(atq[o]), nb[atq[o]].push_back(i);
        std::set<std::string> asked;   // the verbs the question asks by: its verb is its operator, not a concept it names
        for (const en::Ask& x : asks) asked.insert(lowered(x.verb));
        for (std::size_t a : given) {
          if (a >= es.size() || starts.count(a) || asked.count(lowered(es[a].cap.label))) continue;
          std::set<std::size_t> c;
          for (std::size_t m : nb[a]) {   // one fact, then two composed
            if (!given.count(m)) c.insert(m);
            for (std::size_t x : nb[m])
              if (x != a && !given.count(x)) c.insert(x);
          }
          if (!c.empty()) parts.push_back(std::move(c));
        }
        std::map<std::size_t, std::set<std::size_t>> support;
        for (const auto& [i, t] : total)
          for (std::size_t k = 0; k < parts.size(); ++k)
            if (parts[k].count(i)) support[i].insert(k);
        for (const auto& [i, sp] : support) parts_[i] = sp.size();
        questionParts_ = parts.size();
        const auto outranks = [&](std::size_t a, std::size_t b) {   // a's support strictly holds b's
          const auto &A = support[a], &B = support[b];
          return A.size() > B.size() && std::includes(A.begin(), A.end(), B.begin(), B.end());
        };
        std::vector<std::size_t> top;
        for (const auto& [i, t] : total) {
          bool beaten = false;
          for (const auto& [j, u] : total) beaten = beaten || (j != i && outranks(j, i));
          if (!beaten) top.push_back(i);
        }
        // the reads' answer stands unless something outranks it: only a candidate more of the question reaches (its
        // support holding the answer's and more) replaces it -- and among those, the reads' depth decides
        std::size_t b = pick;
        for (std::size_t i : top)
          if (outranks(i, pick) && (b == pick || total[i] > total[b])) b = i;
        if (std::getenv("HEADS_DIAG")) std::fprintf(stderr, "   refined: %zu parts, %zu undominated, answer %s\n", parts.size(), top.size(), es[b].cap.label.c_str());
        pick = b, best = total[b];
      }
    };
    const auto thingStep = [&] {
      // the answer: the concept the reads reach deepest, and with it every concept the facts of the same concept reach
      // in the read that reached it deepest (one concept's facts naming several: "sperm and eggs") -- concepts that
      // separate reads, or separate concepts, reach are not one answer
      // what something is is a thing before a property: where the reads reach a thing, the properties they reach are
      // not the answer (they still answer where nothing but properties is reached)
      if (pick < es.size() && !properties.empty()) {
        bool thing = false;
        for (const auto& [i, t] : total) thing = thing || !properties.count(i);
        if (thing) {
          best = 0, pick = es.size();
          for (auto it = total.begin(); it != total.end();)
            if (properties.count(it->first)) it = total.erase(it);
            else {
              if (it->second > best) best = it->second, pick = it->first;
              ++it;
            }
        }
      }
    };
    const auto abstainStep = [&] {
      // abstaining, as a model declines where its evidence is thin: the answer is said only where the operators back
      // it -- a fact of the asked relation itself whose object's cap holds where the asked verb carries the question's
      // concept, or two or more parts of the question reaching it; else nothing is said
      {
        const char* ab = std::getenv("QECGA_ABSTAIN");
        const std::string rule = ab ? ab : "composed";
        const bool own = backed.count(pick), many = parts_.count(pick) && parts_[pick] >= 2;
        // composed (the default): a question that composes two or more operators -- two or more of its parts reach
        // something ("What in Fresno is the second most prominent racial group?": what is in Fresno, what is second) --
        // is answered only by a concept two or more of them carry into, and by its own fact: the answer must lie in the
        // caps of the composition, not of one operator alone ("incidence be second" says nothing of Fresno). A question
        // of one operator is answered by its own fact.
        const bool composed = own && (questionParts_ < 2 || many);
        const bool keep = rule == "none" || (rule == "own" && own) || (rule == "parts" && many) || (rule == "both" && own && many) ||
                          (rule == "either" && (own || many)) || (rule == "composed" && composed);
        if (pick < es.size() && !keep) pick = es.size();
      }
    };
    {
      Program choose;
      for (std::uint32_t k = 0; k < 4; ++k) choose.code.push_back({OP_ANSWER_STEP, k, 0});
      const std::function<void()> steps[] = {kindStep, refineStep, thingStep, abstainStep};
      agents.serve(Kind::Answer, [&](const Program& prog, std::uint32_t, std::uint32_t, std::vector<Message>& in, std::vector<Message>& out,
                                     std::vector<Answer>&, ReasoningTrace&, std::vector<InduceRequest>&, std::vector<std::uint32_t>&) {
        if (in.empty()) return;
        const std::uint32_t pc = in.front().pc;
        total.clear();   // the candidates as the branches carry them
        for (const Message& m : in) total[std::size_t(m.b.capsule)] = m.b.a[0];
        if (pc >= prog.code.size()) return;
        if (prog.code[pc].op != OP_ANSWER_STEP) throw std::runtime_error("answer agent: no such op");
        steps[prog.code[pc].a]();
        for (const auto& [i, t] : total) {   // what is left goes on to the next step
          Message n;
          n.receiver = agentId(Kind::Answer, 0), n.pc = pc + 1, n.b.capsule = i, n.b.a = MV::scalar(t);
          out.push_back(std::move(n));
        }
      });
      std::vector<Message> first;
      for (const auto& [i, t] : total) {
        Message m;
        m.receiver = agentId(Kind::Answer, 0), m.b.capsule = i, m.b.a = MV::scalar(t);
        first.push_back(std::move(m));
      }
      if (!first.empty()) agents.deliver(choose, std::move(first));
    }
    if (pick < es.size()) {
      std::size_t r0 = reached.size();
      for (std::size_t r = 0; r < reached.size(); ++r)
        if (reached[r].count(pick) && (r0 == reached.size() || reached[r].at(pick) > reached[r0].at(pick))) r0 = r;
      said = es[pick].cap.label;
      const auto fact = [&](std::size_t i) {   // the fact of the read that reached i, said the way it holds
        if (const auto f = reachedFrom[r0].find(i); f != reachedFrom[r0].end()) {
          const std::size_t h = f->second / 65536;
          const std::uint16_t rel = std::uint16_t(f->second % 65536);
          told.facts.push_back(backOf[r0] ? std::tuple{es[i].cap.id, rel, es[h].cap.id} : std::tuple{es[h].cap.id, rel, es[i].cap.id});
        }
      };
      told.ids.push_back(es[pick].cap.id), fact(pick);
      // a part of the answer meets everything the answer does: every read that reaches the answer reaches it too
      const auto meetsAll = [&](std::size_t i) {
        for (const auto& r : reached)
          if (r.count(pick) && !r.count(i)) return false;
        return true;
      };
      if (const auto f = reachedFrom[r0].find(pick); f != reachedFrom[r0].end())
        for (const auto& [i, h] : reachedFrom[r0])
          if (i != pick && h == f->second && total.count(i) && meetsAll(i))
            said += " and " + es[i].cap.label, told.ids.push_back(es[i].cap.id), fact(i);
    }

    told.text = said;
    return told;
  }
}
template <class KeptT>
inline std::string solveOne(std::vector<Entry>& es, VerbSenses& verbV, KeptT& kept, const std::string& q,
                            const std::unordered_map<std::uint64_t, std::vector<std::uint64_t>>& senseOf) {
  return solveSaid(es, verbV, kept, q, senseOf).text;
}

// The region of a store a question opens: every concept it names (any run of up to four of its words a concept is
// called by), and each concept one fact away from them, either way -- read lazily, capsule by capsule, so a store of
// any size answers; each capsule copied with only its facts inside the region.
template <class KeptT>
inline std::vector<Entry> regionOf(KeptT& kept, const std::string& q, std::size_t hops = 1) {
  std::vector<std::string> ws;
  for (const auto& w : en::sentencesOf(q))
    for (const auto& x : w) ws.push_back(en::singular(lowered(x)));
  std::set<std::uint64_t> in;
  std::vector<std::uint64_t> front;
  const auto start = [&](std::uint64_t id) { if (in.insert(id).second) front.push_back(id); };
  for (std::size_t i = 0; i < ws.size(); ++i)
    for (std::size_t n = 1; n <= 4 && i + n <= ws.size(); ++n) {
      std::string ph;
      for (std::size_t k = 0; k < n; ++k) ph += (k ? " " : "") + ws[i + k];
      if (en::Grammar::functionWords().count(ph)) continue;
      if (const auto* ls = kept.word(ws[i + n - 1]))
        for (const auto& l : *ls)
          if (lowered(l.phrase) == ph && kept.find(l.id)) start(l.id);
    }
  for (const en::Ask& x : en::asksOf(q))
    for (const std::string* w : {&x.known, &x.knownLemma})
      if (const auto* ls = kept.word(lowered(lastWord(*w))))
        for (const auto& l : *ls)
          if (lowered(l.phrase) == lowered(*w) && kept.find(l.id)) start(l.id);
  for (std::size_t h = 0; h < hops; ++h) {
    std::vector<std::uint64_t> next;
    for (std::uint64_t id : front) {
      const Entry* e = kept.find(id);
      if (!e) continue;
      for (const auto& [p, o, pol] : e->out)
        if (in.insert(o).second) next.push_back(o);
      for (std::uint64_t s : e->in)
        if (in.insert(s).second) next.push_back(s);
    }
    front = std::move(next);
  }
  std::vector<Entry> out;
  for (std::uint64_t id : in)
    if (const Entry* e = kept.find(id)) {
      Entry c = *e;
      std::erase_if(c.out, [&](const auto& f) { return !in.count(std::get<1>(f)); });
      std::erase_if(c.in, [&](std::uint64_t sub) { return !in.count(sub); });
      out.push_back(std::move(c));
    }
  return out;
}

// A question answered by the facts' operators: the region it opens, settled on its own (the owner's settled placement,
// on the region), its skills built there, the question answered there. "" where nothing answers.
template <class KeptT>
inline Said answerFacts(KeptT& kept, const std::string& q) {
  std::vector<Entry> region = regionOf(kept, q, 1);
  if (region.empty()) return {};
  // prefill and decode apart (disaggregation): where the store was settled as a whole, its points and verbs are used
  // as they are -- the region is only read, never settled again; a store never settled settles the region itself
  if (const auto* v = kept.settledVerbs()) {
    VerbSenses verbs = *v;
    return solveSaid(region, verbs, kept, q, {});
  }
  // a store never settled: every concept in it is unsettled, so each fact is backed by its own operator; the region's
  // verbs are derived once from its facts and no point is moved -- no settling per question, which on a large store
  // stalls the answer
  VerbSenses verbs;
  settleIn(region, &verbs, nullptr, false);
  return solveSaid(region, verbs, kept, q, {});
}

}  // namespace qecga::live::answering
