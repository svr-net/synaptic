// experiments/heads.cpp -- skills extracted from source as qecga programs that start from a meaning head (the owner,
// 2026-11-24), beside the engine and never part of it. The LLM way of extracting a skill, each step in qecga:
//
//   examples      facts "s v o": pairs of meaning heads (a concept's whole capsule multivector, settled from its facts)
//   the shared    adaptive, per relation: a fact joins a skill where the skill, its versor added, still carries the
//   transform     subject's head into the object's cap; else it opens one. The versor: the normalized sum of the
//                 facts' rotors (no loss, no fitting)
//   the program   qecga instructions: OP_CONSTRAIN (its domain), OP_BIVECTOR_EXP (its versor's plane and angle),
//                 OP_EXP_DILATE (a contraction toward one object's cap, where every fact leads to that object)
//   when it       its domain cap: the sphere its subjects' heads lie in -- it runs only on a head inside it
//   applies
//   what it       its codomain cap: the sphere its carried points lie in
//   makes
//   the check     every fact it was extracted from must land in its object's cap; a fact that does not is split off
//                 into a skill of its own
//   confidence    never a count: how deep the carried head lands in a cap (the cap test's value)
//   composition   a program whose codomain meets another's domain chains with it (V2 V1), kept where a chain of the
//                 source's facts passes through it
//   retrieval     by incidence only: the skills whose domain cap holds the question's head
//
//   heads STORE QS.tsv OUT.tsv        QS: set<TAB>question<TAB>gold; OUT: question<TAB>gold<TAB>answer
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "qecga/live.hpp"
#include "synstore/git_store.hpp"

using namespace qecga;
using namespace qecga::live;
namespace en = synaptic::english;

namespace {
const Space kSpace{};
V3 dirOf(const MV& point) {
  const V5 u = unitWeight(v5(point));
  return unit3({u.c[0], u.c[1], u.c[2]});
}
double angle(V3 a, V3 b) { return std::acos(std::max(-1.0, std::min(1.0, dot3(a, b)))); }
// how deep a point lies in a head's cap: the cap test X . S, against its value at the cap's centre (1 there, 0 at the rim)
double depth(const MV& point, const MV& head) {
  const MV S = undual(gradePart(head, 4));
  const double w = -scalarProduct(S, einf());
  if (std::fabs(w) < 1e-300) return -1;
  const MV Sn = S * (1 / w);
  const double r2 = scalarProduct(Sn, Sn);
  if (r2 <= 0) return -1;
  const V5 P = unitWeight(v5(point));
  return mdot(P, v5(Sn)) / (0.5 * r2);
}
// a cap: centre and radius, and its IPNS sphere
struct Cap {
  V3 c{1, 0, 0};
  double rho = 0;
  MV ipns() const { return kSpace.capIpns(c, rho); }
  bool holds(V3 d) const { return angle(c, d) <= rho * (1 + 1e-9) + 1e-12; }
};
Cap capOver(const std::vector<V3>& ds, double floor) {   // the smallest cap (about their mean) holding directions
  Cap k;
  V3 m{0, 0, 0};
  for (const V3& d : ds) m = add3(m, d);
  k.c = dot3(m, m) > 1e-24 ? unit3(m) : ds.at(0), k.rho = floor;
  for (const V3& d : ds) k.rho = std::max(k.rho, angle(k.c, d) * (1 + 1e-9) + 1e-12);
  return k;
}
// a skill's program, run on a head by sandwich at every step; empty where its domain does not hold the head
struct Run {
  bool ran = false;
  MV head;
};
Run run(const Program& prog, MV head) {
  for (const Instr& in : prog.code) {
    if (in.op == OP_CONSTRAIN) {   // the domain: the head's point inside every include sphere
      const V5 P = unitWeight(v5(gradePart(head, 1)));
      for (const MV& S : prog.constraints.at(in.a).include)
        if (mdot(P, unitWeight(v5(S))) < -1e-12) return {};
    } else if (in.op == OP_BIVECTOR_EXP) {
      head = sandwich(Space::rotor(prog.planes.at(in.a).first, prog.planes.at(in.a).second, in.x), head);
    } else if (in.op == OP_EXP_DILATE) {
      head = sandwich(kSpace.dilation(prog.caps.at(in.a).first, in.x), head);
    }
  }
  return {true, head};
}
// a versor's plane and angle, for OP_BIVECTOR_EXP (none for the identity)
bool planeOf(const MV& U, std::pair<V3, V3>* plane, double* theta) {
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
}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) return std::fprintf(stderr, "usage: heads STORE QS.tsv OUT.tsv\n"), 2;
  std::string err;
  auto git = synstore::GitStore::open(argv[1], "", &err);
  if (!git) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
  Kept kept(git.get(), "main");
  std::vector<Entry> es;
  git->readAll("main", kCapsDir, [&](const std::string&, std::string_view b) {
    Entry e;
    if (parseBlob(std::string(b), e)) es.push_back(std::move(e));
  }, &err);
  std::map<std::uint16_t, MV> fileVerbs;
  {
    std::string b;
    if (git->readBlob("main", kVerbsPath, &b, &err)) {
      std::istringstream in(b);
      for (std::string l; std::getline(in, l);) {
        const auto f = fieldsOf(l);
        if (f.size() < 2) continue;
        MV U;
        std::istringstream cs(f[1]);
        for (double& c : U.c) {
          std::string v;
          cs >> v;
          c = std::strtod(v.c_str(), nullptr);
        }
        fileVerbs[std::uint16_t(std::stoul(f[0]))] = U;
      }
    }
  }
  std::fprintf(stderr, "%zu settled verbs read\n", fileVerbs.size());
  // a concept's senses, where the dense store parts it (dense mode): its base capsule's key -> its senses' keys
  std::unordered_map<std::uint64_t, std::vector<std::uint64_t>> senseOf;
  // the answering, on any set of heads with its verbs' versors: the whole store as settled, or the region of the dense
  // store one question opens, settled on its own
  const auto solve = [&](std::vector<Entry>& es, std::map<std::uint16_t, MV>& verbV, const std::vector<std::string>& lines, std::ostream& out) {
  std::unordered_map<std::uint64_t, std::size_t> at;
  std::vector<MV> head(es.size());
  for (std::size_t i = 0; i < es.size(); ++i) at[es[i].cap.id] = i, head[i] = es[i].cap.state;
  // ---- adaptive skills over heads (the shared transformation)
  struct Skill {
    std::uint16_t p;
    MV sum;
    std::vector<std::pair<std::size_t, std::size_t>> facts;   // subject, object
    Cap domain, codomain;
    Program fwd, back;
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
        if (capOf(oi).holds(dirOf(gradePart(sandwich(S * (1 / n), head[si]), 1)))) {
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
    Program pr;
    pr.constraints = {{{k.domain.ipns()}, {}}};
    pr.code.push_back({OP_CONSTRAIN, 0, 0});
    std::pair<V3, V3> plane;
    double theta;
    if (planeOf(U, &plane, &theta)) pr.planes = {plane}, pr.code.push_back({OP_BIVECTOR_EXP, 0, theta});
    // every fact to one object: contract toward its cap, so many subjects land in it (a conformal mapping, not a count)
    bool one = true;
    for (const auto& [si, oi] : k.facts) one = one && oi == k.facts[0].second;
    if (one && k.facts.size() > 1) {
      const std::size_t o = k.facts[0].second;
      double far = 0;
      for (const auto& [si, oi] : k.facts) {
        const Run r = run(pr, head[si]);
        if (r.ran) far = std::max(far, angle(pointOf(o), dirOf(gradePart(r.head, 1))));
      }
      if (far > es[o].cap.rho) {
        pr.caps = {{pointOf(o), es[o].cap.rho}};
        pr.code.push_back({OP_EXP_DILATE, 0, std::log(std::tan(es[o].cap.rho / 2) / std::tan(far / 2))});
      }
    }
    std::vector<V3> carried;
    for (const auto& [si, oi] : k.facts) {
      const Run r = run(pr, head[si]);
      if (r.ran) carried.push_back(dirOf(gradePart(r.head, 1)));
    }
    // its codomain: the cap holding what it carries to and the caps of the objects it carries into (their points, their
    // radius its floor) -- as its domain holds its subjects' caps
    double floorO = 0;
    for (const auto& [si, oi] : k.facts) carried.push_back(pointOf(oi)), floorO = std::max(floorO, es[oi].cap.rho);
    k.codomain = carried.empty() ? Cap{} : capOver(carried, floorO);
    k.fwd = pr;
    // its inverse: the steps undone in reverse order, its domain then the codomain
    Program bk;
    bk.constraints = {{{k.codomain.ipns()}, {}}};
    bk.code.push_back({OP_CONSTRAIN, 0, 0});
    bk.planes = pr.planes, bk.caps = pr.caps;
    for (auto it = pr.code.rbegin(); it != pr.code.rend(); ++it)
      if (it->op != OP_CONSTRAIN) bk.code.push_back({it->op, it->a, -it->x});
    k.back = bk;
  };
  for (std::size_t k = 0; k < lib.size(); ++k) build(lib[k]);
  // the check: a fact its skill does not carry into its object's cap is split off into a skill of its own
  for (std::size_t k = 0, n = lib.size(); k < n; ++k) {
    std::vector<std::pair<std::size_t, std::size_t>> keep, off;
    for (const auto& f : lib[k].facts) {
      const Run r = run(lib[k].fwd, head[f.first]);
      (r.ran && capOf(f.second).holds(dirOf(gradePart(r.head, 1))) ? keep : off).push_back(f);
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
  std::fprintf(stderr, "%zu heads, %zu facts: %zu skills (%zu from more than one fact), %zu facts split off by the check\n", es.size(), facts, lib.size(), many, split);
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
    }
    return out;
  };
  for (const std::string& line : lines) {
    std::stringstream ss(line);
    std::string set, q, gold;
    std::getline(ss, set, '\t'), std::getline(ss, q, '\t'), std::getline(ss, gold, '\t');
    std::string said;
    const auto asks = en::asksOf(q);
    // checking (step 6): the concepts the question itself names are what it says, not what it asks -- a result that is
    // one of them answers nothing
    std::set<std::size_t> given;
    for (const en::Ask& x : asks)
      for (std::size_t i : named(x.known, x.knownLemma)) given.insert(i);
    {   // and every concept the question says, wherever it stands in it ("Ice cores, varves and what else ...?")
      const auto ws = en::sentencesOf(q);
      std::string said_ = " ";
      for (const auto& w : ws)
        for (const auto& x : w) said_ += en::singular(lowered(x)) + " ";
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
      std::fprintf(stderr, "Q %s | gold %s\n", q.c_str(), gold.c_str());
      std::string gl = lowered(gold);
      for (const Entry& e : es)
        for (const auto& [p, o, pol] : e.out)
          if (at.count(o) && (lowered(es[at[o]].cap.label).find(gl) != std::string::npos || lowered(e.cap.label).find(gl) != std::string::npos))
            std::fprintf(stderr, "   fact: %s  %s  %s\n", e.cap.label.c_str(), kept.verbSaid(p, 0).c_str(), es[at[o]].cap.label.c_str());
    }
    // every read of the question is tried, and the answer is the one carried deepest into a cap (the cap test's value,
    // never a count or an order); a read that only widens the verb's role is tried where no other read answers
    double best = 0;
    std::size_t pick = es.size();
    std::map<std::size_t, double> total;
    std::vector<std::map<std::size_t, double>> reached;   // what each read reached
    std::vector<std::map<std::size_t, std::size_t>> reachedFrom;
    std::map<std::size_t, std::set<std::size_t>> via;   // for each concept reached: the concepts it was reached from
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
              const Run r = run(x.back ? lib[k].back : lib[k].fwd, head[h]);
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
      const auto fit = [&](std::size_t h, std::size_t other, bool back) {
        if (!verbV.count(p)) return 0.5;
        const MV E = gradePart(sandwich(back ? reverse(verbV[p]) : verbV[p], head[h]), 1);
        return 0.5 + 0.5 * std::max(0.0, std::min(1.0, depth(E, head[other])));
      };
      const auto stated = [&](std::size_t k, std::size_t h, bool back, double d) {   // skill k's facts naming h
        bool any = false;
        for (const auto& [si, oi] : lib[k].facts)
          if ((back ? oi : si) == h) {
            const std::size_t other = back ? si : oi;
            offer(other, d * fit(h, other, back)), any = true;
            if (!given.count(other)) via[other].insert(h);
            // a fact of h itself, under one relation, whose object's cap holds where the asked verb carries h (the cap test
            // passes: fit above 1/2) -- the facts the relation itself bears out, which together are one answer
            if (d == 1.0 && !given.count(other) && fit(h, other, back) > 0.5) from_[other] = h * 65536 + lib[k].p;
            if (std::getenv("HEADS_FIT")) std::fprintf(stderr, "fit %s -%s-> %s = %.3f (cap %.3f)\n", es[h].cap.label.c_str(), kept.verbSaid(p, 0).c_str(), es[other].cap.label.c_str(), fit(h, other, back), es[other].cap.rho);
          }
        return any;
      };
      // the asked relation's own facts on the read's concept
      for (std::size_t k : ofRel[p])
        for (std::size_t h : known) stated(k, h, x.back, 1.0);
      // matching by meaning: where the asked relation says nothing of the concept, the facts of any other relation
      // whose skill carries the concept where the asked verb's own versor carries it (into one concept's cap) -- the
      // skill does what was asked; for "? v o" the inverses (a versor's reverse undoes it)
      if (found.empty() && verbV.count(p))
        for (std::size_t h : known) {
          const MV& U = verbV[p];
          const V3 E = dirOf(gradePart(sandwich(x.back ? reverse(U) : U, head[h]), 1));
          for (std::size_t k = 0; k < lib.size(); ++k) {
            if (lib[k].p == p) continue;
            bool names = false;
            for (const auto& [si, oi] : lib[k].facts) names = names || (x.back ? oi : si) == h;
            if (!names) continue;
            const Run r = run(x.back ? lib[k].back : lib[k].fwd, head[h]);
            if (!r.ran) continue;
            const V3 d = dirOf(gradePart(r.head, 1));
            bool agrees = false;
            for (std::uint32_t i : near(d))
              if (i != h && Cap{pointOf(i), es[i].cap.rho}.holds(d) && Cap{pointOf(i), es[i].cap.rho}.holds(E)) agrees = true;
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
      reached.push_back(found), reachedFrom.push_back(from_);
    }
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
    // the gap settled against the whole question -- a diffusion model's parallel refinement, done as the owner's settled
    // placement: the question's answer is a point (the mask), every read of the question a position whose distribution
    // is what its facts reach, and every concept the question names that no read starts from a position too, its
    // neighbours (what its own facts relate it to) -- so every part of the question constrains the answer at once, both
    // ways. The gap starts at the blend of all of them; each pass, every position commits the concept whose cap holds
    // the gap deepest (the cap test), and the gap moves to the blend of those commitments and of where it is; the
    // passes stop when the commitments repeat (the gap no longer moves). The answer: the concept reached whose cap holds
    // the settled gap deepest.
    // (measured 2026-11-24: blending points reads meaning from where points lie -- a frame, by the owner's rule -- and
    // lost answers on both stores; kept only as an experiment, HEADS_GAP)
    if (pick < es.size() && !total.empty() && std::getenv("HEADS_GAP")) {
      std::vector<std::vector<std::size_t>> pos;
      for (const auto& r : reached) {
        std::vector<std::size_t> c;
        for (const auto& [i, d] : r)
          if (total.count(i)) c.push_back(i);
        if (!c.empty()) pos.push_back(std::move(c));
      }
      std::set<std::size_t> starts;
      for (const auto& [i, hs] : via) starts.insert(hs.begin(), hs.end());
      std::unordered_map<std::uint64_t, std::size_t> atq;
      for (std::size_t i = 0; i < es.size(); ++i) atq[es[i].cap.id] = i;
      for (std::size_t a : given) {
        if (a >= es.size() || starts.count(a)) continue;
        std::vector<std::size_t> nb;
        for (const auto& [p, o, pol] : es[a].out)
          if (atq.count(o) && !given.count(atq[o])) nb.push_back(atq[o]);
        for (std::size_t i = 0; i < es.size(); ++i)
          for (const auto& [p, o, pol] : es[i].out)
            if (o == es[a].cap.id && !given.count(i)) nb.push_back(i);
        if (!nb.empty()) pos.push_back(std::move(nb));
      }
      V3 g{0, 0, 0};
      for (const auto& c : pos)
        for (std::size_t i : c) g = add3(g, pointOf(i));
      if (dot3(g, g) > 1e-24) {
        g = unit3(g);
        std::set<std::vector<std::size_t>> seen;
        for (;;) {
          std::vector<std::size_t> sel;
          const MV G = kSpace.point(g);
          for (const auto& c : pos) {
            std::size_t b = c[0];
            for (std::size_t i : c)
              if (depth(G, head[i]) > depth(G, head[b])) b = i;
            sel.push_back(b);
          }
          if (!seen.insert(sel).second) break;   // the commitments repeat: the gap is settled
          V3 m = g;
          for (std::size_t i : sel) m = add3(m, pointOf(i));
          if (dot3(m, m) < 1e-24) break;
          g = unit3(m);
        }
        const MV G = kSpace.point(g);
        std::size_t b = es.size();
        for (const auto& [i, t] : total)
          if (b == es.size() || depth(G, head[i]) > depth(G, head[b])) b = i;
        if (std::getenv("HEADS_DIAG")) std::fprintf(stderr, "   gap settled: %zu positions, answer %s\n", pos.size(), es[b].cap.label.c_str());
        pick = b, best = total[b];
      }
    }
    // the answer: the concept the reads reach deepest, and with it every concept the facts of the same concept reach
    // in the read that reached it deepest (one concept's facts naming several: "sperm and eggs") -- concepts that
    // separate reads, or separate concepts, reach are not one answer
    if (pick < es.size()) {
      std::size_t r0 = reached.size();
      for (std::size_t r = 0; r < reached.size(); ++r)
        if (reached[r].count(pick) && (r0 == reached.size() || reached[r].at(pick) > reached[r0].at(pick))) r0 = r;
      said = es[pick].cap.label;
      // a part of the answer meets everything the answer does: every read that reaches the answer reaches it too
      const auto meetsAll = [&](std::size_t i) {
        for (const auto& r : reached)
          if (r.count(pick) && !r.count(i)) return false;
        return true;
      };
      if (const auto f = reachedFrom[r0].find(pick); f != reachedFrom[r0].end())
        for (const auto& [i, h] : reachedFrom[r0])
          if (i != pick && h == f->second && total.count(i) && meetsAll(i)) said += " and " + es[i].cap.label;
    }
    for (char& c : said) if (c == '\t' || c == '\n') c = ' ';
    out << q << '\t' << gold << '\t' << said << '\n';
  }
  };

  std::vector<std::string> lines;
  {
    std::ifstream qs(argv[2]);
    for (std::string l; std::getline(qs, l);) lines.push_back(l);
  }
  std::ofstream out(argv[3]);
  const bool dense = argc > 4 && std::string(argv[4]) == "dense";
  if (!dense) {
    solve(es, fileVerbs, lines, out);
    return 0;
  }
  // the dense store translated into capsule space, dynamically: for each question, the region its concepts open --
  // the concepts it names and every concept within two facts of them, either way -- settled on its own (the owner's
  // settled placement, on the region), its skills built there, the question answered there
  std::unordered_map<std::uint64_t, std::size_t> idx;
  for (std::size_t i = 0; i < es.size(); ++i) idx[es[i].cap.id] = i;
  std::vector<std::vector<std::size_t>> ins(es.size());
  for (std::size_t i = 0; i < es.size(); ++i)
    for (const auto& [p, o, pol] : es[i].out)
      if (idx.count(o)) ins[idx[o]].push_back(i);
  // a concept's senses, by incidence: its neighbours (what its facts relate it to, either way; its kinds aside) are
  // grouped where a fact relates two of them without passing through it; each group of more than one is a sense, a
  // capsule of its own holding those facts; a neighbour alone says nothing of which sense, and stays with the base
  {
    const std::uint16_t kindOp = kept.pred("kind", "", false);
    std::vector<std::set<std::size_t>> adj(es.size());
    for (std::size_t i = 0; i < es.size(); ++i)
      for (const auto& [p, o, pol] : es[i].out)
        if (idx.count(o) && p != kindOp && idx[o] != i) adj[i].insert(idx[o]), adj[idx[o]].insert(i);
    const std::size_t base = es.size();
    std::size_t parted = 0;
    for (std::size_t c = 0; c < base; ++c) {
      if (adj[c].size() < 4) continue;
      std::map<std::size_t, int> comp;
      int n = 0;
      for (std::size_t s0 : adj[c])
        if (!comp.count(s0)) {
          std::vector<std::size_t> st{s0};
          comp[s0] = n;
          while (!st.empty()) {
            const std::size_t k = st.back();
            st.pop_back();
            for (std::size_t j : adj[k])
              if (j != c && adj[c].count(j) && !comp.count(j)) comp[j] = n, st.push_back(j);
          }
          ++n;
        }
      std::map<int, std::vector<std::size_t>> groups;
      for (const auto& [i, k] : comp) groups[k].push_back(i);
      std::vector<std::vector<std::size_t>> senses;
      for (auto& [k, v] : groups)
        if (v.size() > 1) senses.push_back(v);
      if (senses.size() < 2) continue;   // one sense: the concept is whole
      ++parted;
      for (std::size_t k = 0; k < senses.size(); ++k) {
        Entry e;
        e.cap = es[c].cap, e.phrase = es[c].phrase, e.head = es[c].head;
        std::uint64_t id = es[c].cap.id ^ (0x9E3779B97F4A7C15ull * (k + 1));
        while (idx.count(id)) ++id;
        e.cap.id = id;
        const std::set<std::uint64_t> members = [&] {
          std::set<std::uint64_t> m;
          for (std::size_t i : senses[k]) m.insert(es[i].cap.id);
          return m;
        }();
        for (auto it = es[c].out.begin(); it != es[c].out.end();)
          if (members.count(std::get<1>(*it))) e.out.insert(*it), it = es[c].out.erase(it);
          else ++it;
        for (std::size_t i : senses[k]) {   // facts into the concept from this sense's neighbours: into the sense
          std::vector<std::tuple<std::uint16_t, std::uint64_t, double>> moved;
          for (const auto& f : es[i].out)
            if (std::get<1>(f) == es[c].cap.id) moved.push_back(f);
          for (const auto& f : moved) es[i].out.erase(f), es[i].out.insert({std::get<0>(f), id, std::get<2>(f)});
        }
        idx[id] = es.size(), senseOf[es[c].cap.id].push_back(id);
        es.push_back(std::move(e));
      }
    }
    ins.assign(es.size(), {});
    for (std::size_t i = 0; i < es.size(); ++i)
      for (const auto& [p, o, pol] : es[i].out)
        if (idx.count(o)) ins[idx[o]].push_back(i);
    std::fprintf(stderr, "senses: %zu concepts parted, %zu capsules\n", parted, es.size());
  }
  const std::size_t hops = argc > 5 ? std::stoul(argv[5]) : 2;
  for (const std::string& line : lines) {
    std::stringstream ss(line);
    std::string set, q;
    std::getline(ss, set, '\t'), std::getline(ss, q, '\t');
    std::string said_ = " ";
    for (const auto& w : en::sentencesOf(q))
      for (const auto& x : w) said_ += en::singular(lowered(x)) + " ";
    const auto says = [&](const std::string& label) {   // a concept the question names, wherever it stands in it
      std::string f;
      for (const auto& w : en::sentencesOf(label))
        for (const auto& x : w) f += (f.empty() ? "" : " ") + en::singular(lowered(x));
      return !f.empty() && !en::Grammar::functionWords().count(f) && said_.find(" " + f + " ") != std::string::npos;
    };
    std::set<std::size_t> region;
    std::vector<std::size_t> front;
    const auto start = [&](std::size_t i) { if (region.insert(i).second) front.push_back(i); };
    for (const en::Ask& x : en::asksOf(q))
      for (const std::string* w : {&x.known, &x.knownLemma})
        if (const auto* ls = kept.word(lowered(lastWord(*w))))
          for (const WordLine& l : *ls)
            if (lowered(l.phrase) == lowered(*w) && idx.count(l.id)) {
              start(idx[l.id]);
              // its senses: those whose facts relate it to a concept the question names (incidence with the question);
              // every sense where the question names none of theirs
              const auto it = senseOf.find(l.id);
              if (it == senseOf.end()) continue;
              std::vector<std::size_t> met;
              for (std::uint64_t sid : it->second) {
                bool m = false;
                for (const auto& [p, o, pol] : es[idx[sid]].out) m = m || (idx.count(o) && says(es[idx[o]].cap.label));
                for (std::size_t j : ins[idx[sid]]) m = m || says(es[j].cap.label);
                if (m) met.push_back(idx[sid]);
              }
              if (met.empty())
                for (std::uint64_t sid : it->second) met.push_back(idx[sid]);
              for (std::size_t j : met) start(j);
            }
    for (std::size_t h = 0; h < hops; ++h) {
      std::vector<std::size_t> next;
      for (std::size_t i : front) {
        for (const auto& [p, o, pol] : es[i].out)
          if (idx.count(o) && region.insert(idx[o]).second) next.push_back(idx[o]);
        for (std::size_t j : ins[i])
          if (region.insert(j).second) next.push_back(j);
      }
      front = std::move(next);
    }
    std::vector<Entry> local;
    std::unordered_set<std::uint64_t> in;
    for (std::size_t i : region) in.insert(es[i].cap.id);
    for (std::size_t i : region) {
      Entry e = es[i];
      std::erase_if(e.out, [&](const auto& f) { return !in.count(std::get<1>(f)); });
      local.push_back(std::move(e));
    }
    std::map<std::uint16_t, MV> localVerbs;
    settleIn(local, &localVerbs);
    std::fprintf(stderr, "region: %zu heads for %s\n", local.size(), q.substr(0, 60).c_str());
    solve(local, localVerbs, {line}, out);
  }
  return 0;
}
