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
  std::map<std::uint16_t, MV> verbV;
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
        verbV[std::uint16_t(std::stoul(f[0]))] = U;
      }
    }
  }
  std::fprintf(stderr, "%zu settled verbs read\n", verbV.size());
  const auto named = [&](const std::string& phrase, const std::string& hd) {
    std::vector<std::size_t> out;
    for (const std::string* w : {&phrase, &hd}) {
      const auto* lines = kept.word(lowered(lastWord(*w)));
      if (!lines) continue;
      for (const WordLine& l : *lines)
        if (lowered(l.phrase) == lowered(*w) && at.count(l.id)) out.push_back(at[l.id]);
      if (!out.empty()) break;
    }
    return out;
  };
  std::ifstream qs(argv[2]);
  std::ofstream out(argv[3]);
  for (std::string line; std::getline(qs, line);) {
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
    bool exact = false;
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
      std::size_t here = es.size();   // what this read finds
      std::map<std::size_t, double> found;   // each concept this read carries a head into, as deep as it lands
      std::map<std::size_t, bool> stated;    // the concepts a fact of the read's head itself carries it into
      const auto offer = [&](std::size_t i, double d) {
        if (given.count(i)) return;
        found[i] = std::max(found[i], d);
        here = i;
      };
      // where a program's result lands: the concept, inside the program's codomain, whose cap holds the carried point
      // deepest (the cap test's value) -- one landing per run of a program
      const auto land = [&](const MV& X, const Cap& codomain, std::size_t from) {
        std::size_t in = es.size();
        for (std::uint32_t i : near(dirOf(X)))
          if (i != from && !given.count(i) && codomain.holds(pointOf(i)) && depth(X, head[i]) > 0 &&
              (in == es.size() || depth(X, head[i]) > depth(X, head[in])))
            in = i;
        if (std::getenv("HEADS_DIAG")) {
          std::fprintf(stderr, "      land from %s:", es[from].cap.label.c_str());
          for (std::uint32_t i : near(dirOf(X)))
            if (depth(X, head[i]) > 0) std::fprintf(stderr, " [%s rho=%.3f d=%.3f cod=%d]", es[i].cap.label.c_str(), es[i].cap.rho, depth(X, head[i]), codomain.holds(pointOf(i)));
          std::fprintf(stderr, "\n");
        }
        if (in < es.size()) offer(in, depth(X, head[in]));
      };
      for (std::size_t k : ofRel[p])   // retrieval by incidence: the skill runs only where its domain holds the head
        for (std::size_t h : known) {
          // a head the skill's own facts name: each such fact is an operator carrying its subject into its object's cap
          // (the skill's check holds it), so the answers are those facts' other concepts, every one -- the cap test
          // passes, fully; the skill's program generalises only to heads its facts do not name
          bool named_ = false;
          for (const auto& [si, oi] : lib[k].facts)
            if ((x.back ? oi : si) == h) {
              // the fact's own operator (the rotor from its subject to its object) carries its subject into its object's
              // cap, by what it is
              const std::size_t other = x.back ? si : oi;
              if (!given.count(other)) offer(other, 1.0), stated[other] = true;
              named_ = true;
            }
          if (std::getenv("HEADS_DIAG"))
            for (const auto& [si, oi] : lib[k].facts)
              if ((x.back ? oi : si) == h) std::fprintf(stderr, "      fact of skill %zu: %s -> %s\n", k, es[si].cap.label.c_str(), es[oi].cap.label.c_str());
          if (named_) continue;
          if (!x.back) {   // s v ?: the program on s's head; the concept in its codomain whose cap holds it deepest
            const Run r = run(lib[k].fwd, head[h]);
            if (!r.ran) continue;
            const MV X = gradePart(r.head, 1);
            land(X, lib[k].codomain, h);
          } else {   // ? v o: the inverse program on o's head; the concept in its domain lying deepest in the carried cap
            const Run r = run(lib[k].back, head[h]);
            if (!r.ran) continue;
            for (std::uint32_t i : near(dirOf(gradePart(r.head, 1))))
              if (i != h && lib[k].domain.holds(pointOf(i))) offer(i, depth(gradePart(head[i], 1), r.head));
          }
        }
      // matching by meaning (how a language model picks a skill, here by incidence): for "s v ?", every skill of any
      // relation whose domain holds s's head and whose program carries it where the asked verb's own versor carries it
      // (into the same cap) -- the skill does what was asked; asked only where the relation's own skills answer nothing,
      // as a model uses the skill written for the task before one that merely fits it
      if (here == es.size() && !x.back && verbV.count(p))
        for (std::size_t h : known) {
          const V3 E = dirOf(gradePart(sandwich(verbV[p], head[h]), 1));   // where the asked verb carries this head
          for (std::size_t k = 0; k < lib.size(); ++k) {
            if (lib[k].p == p || !lib[k].domain.holds(pointOf(h))) continue;
            const Run r = run(lib[k].fwd, head[h]);
            if (!r.ran) continue;
            const MV X = gradePart(r.head, 1);
            const V3 d = dirOf(X);
            bool agrees = false;   // the skill's result and the asked verb's land in one concept's cap
            for (std::uint32_t i : near(d))
              if (i != h && Cap{pointOf(i), es[i].cap.rho}.holds(d) && Cap{pointOf(i), es[i].cap.rho}.holds(E)) agrees = true;
            if (!agrees) continue;
            land(X, lib[k].codomain, h);
          }
        }
      // composition: where no skill of the relation runs on the head, a skill of any relation whose domain holds it,
      // then one of the asked relation whose domain meets its codomain (V2 V1) -- kept where a chain of the source's
      // facts passes through both (an object of the first is a subject of the second)
      if (here == es.size() && !x.back)
        for (std::size_t h : known)
          for (std::size_t k1 = 0; k1 < lib.size(); ++k1) {
            const Run r1 = run(lib[k1].fwd, head[h]);
            if (!r1.ran) continue;
            std::set<std::size_t> mid;
            for (const auto& [si, oi] : lib[k1].facts) mid.insert(oi);
            for (std::size_t k2 : ofRel[p]) {
              if (angle(lib[k1].codomain.c, lib[k2].domain.c) > lib[k1].codomain.rho + lib[k2].domain.rho) continue;   // caps apart
              bool chain = false;
              for (const auto& [si, oi] : lib[k2].facts) chain = chain || mid.count(si);
              if (!chain) continue;
              const Run r2 = run(lib[k2].fwd, r1.head);
              if (!r2.ran) continue;
              const MV X = gradePart(r2.head, 1);
              land(X, lib[k2].codomain, h);
            }
          }
      // the reads meet: where several reads of one question carry heads into one concept, their depths add (the
      // interference of branches meeting at one concept); the answer is the concept the reads together reach deepest
      // what facts state outranks what a program generalises: once any read is answered by its head's own facts, only
      // facts answer
      if (!stated.empty() && !exact) total.clear(), best = 0, pick = es.size(), exact = true;
      for (const auto& [i, d] : found) {
        if (exact && !stated.count(i)) continue;
        if ((total[i] += d) > best) best = total[i], pick = i;
      }
    }
    // checking against the kind the question asks ("what type of reproduction", "what system"): where a candidate's
    // own "be" fact carries it into that kind, only such candidates answer -- the result must fit what was asked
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
      const std::uint16_t be = kept.pred("be", "", false);
      if (!kindWord.empty() && be && !total.empty()) {
        std::set<std::size_t> kinds;
        for (std::size_t i : named(kindWord, kindWord)) kinds.insert(i);
        const auto fits = [&](std::size_t i) {
          for (const auto& [p, o, pol] : es[i].out)
            if (p == be && pol == 0 && at.count(o) && kinds.count(at[o])) return true;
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
    // the answer: every concept the reads together reach as deep as the deepest (two facts' objects, "sperm and eggs")
    if (pick < es.size())
      for (const auto& [i, t] : total)
        if (t >= best * (1 - 1e-12)) said += (said.empty() ? "" : " and ") + es[i].cap.label;
    for (char& c : said) if (c == '\t' || c == '\n') c = ' ';
    out << q << '\t' << gold << '\t' << said << '\n';
  }
  return 0;
}
