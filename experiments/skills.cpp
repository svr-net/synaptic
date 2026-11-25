// experiments/skills.cpp -- compiled programmatic skills extracted from source (the owner, 2026-11-24), beside the
// engine and never part of it. It reads a store the engine ingested (its concepts and their facts) and:
//
//   placement    each relation a frame versor; a concept's point the blend of its objects' points carried back by the
//                inverse versors of its relations, so concepts said alike land alike (how a language model comes to
//                generalize, here one geometric construction: no fitting, no loss)
//   a skill      adaptive: a fact joins a skill of its relation where the skill, the fact's rotor added to its sum,
//                still carries the fact's subject into its object's own cap (as wide as the nearest concept allows);
//                else it opens one. A skill is the normalized sum of its facts' rotors, compiled to a 5x5 map
//   a cap        each concept's cap the sphere the skills' carried points lie in: the smallest cap holding every point
//                carried into it, so every fact the source said holds by construction (a concept nothing is said into
//                keeps a point-sized cap)
//   a program    each skill emitted as a qecga program the agents run: OP_BIVECTOR_EXP on its versor's plane and angle
//                (its inverse: the same plane, the angle negated)
//   answering    "s v ?": s's point run through v's skill; "? v o": every concept run through v's skill, kept where it
//                lands in o's cap. The answer: the narrowest cap holding the carried point (the most specific concept it
//                meets); none, nothing
//
//   skills STORE QS.tsv OUT.tsv        QS: set<TAB>question<TAB>gold; OUT: question<TAB>gold<TAB>answer
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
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
struct Concept {
  std::uint64_t id;
  std::string phrase, said;
  V5 p;            // its point: a frame
  V3 c{1, 0, 0};   // its cap: centre and width
  double rho = 1e-6;
  V5 s;
};
std::vector<Concept> cs;
std::unordered_map<std::uint64_t, std::size_t> at;
const Space kSpace{};
V3 dirOf(const V5& x) {
  const V5 u = unitWeight(x);
  return unit3({u.c[0], u.c[1], u.c[2]});
}
double angle(V3 a, V3 b) { return std::acos(std::max(-1.0, std::min(1.0, dot3(a, b)))); }
// how deep a point lies in a concept's cap: 1 at its centre, 0 at its rim, < 0 outside
double depth(const V5& X, const Concept& k) {
  const double r = 2 * kSpace.R * std::sin(k.rho / 2);
  return mdot(unitWeight(X), k.s) / (0.5 * r * r);
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) return std::fprintf(stderr, "usage: skills STORE QS.tsv OUT.tsv\n"), 2;
  std::string err;
  auto git = synstore::GitStore::open(argv[1], "", &err);
  if (!git) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
  Kept kept(git.get(), "main");
  std::vector<Entry> es;
  forEachCapsule(*git, "main", [&](Entry&& e) { es.push_back(std::move(e)); }, &err);
  std::sort(es.begin(), es.end(), [](const Entry& a, const Entry& b) { return a.cap.id < b.cap.id; });
  for (const Entry& e : es) at[e.cap.id] = cs.size(), cs.push_back({e.cap.id, e.phrase, e.cap.label, e.cap.p5});
  // ---- placement by what is said of a concept (what makes a language model generalize, built from qecga only): each
  // relation a frame versor; a concept's point the blend of its objects' points carried back by the inverse versors of
  // its relations -- concepts said alike land alike. One construction, no fitting. A concept nothing is said of keeps
  // its frame point.
  std::map<std::uint16_t, MV> frame;
  std::map<std::uint16_t, VersorMap> frameInv;
  const auto frameV = [&](std::uint16_t p) -> const MV& {
    auto it = frame.find(p);
    if (it != frame.end()) return it->second;
    const V3 a = directionOf(0xF00D0000ULL + p), b = directionOf(0xBEEF0000ULL + p);
    return frame.emplace(p, Space::rotor(a, b, 2 * kPi * (0.5 + 0.5 * std::fabs(dot3(a, b))))).first->second;   // a frame only
  };
  const auto frameOf = [&](std::uint16_t p) -> const VersorMap& {
    auto it = frameInv.find(p);
    if (it != frameInv.end()) return it->second;
    return frameInv.emplace(p, VersorMap::of(inverse(frameV(p)))).first->second;
  };
  // settled placement (the owner, 2026-11-24, an exception to the rule on method): every concept's point moves, pass
  // after pass, to the blend of where its facts put it -- its objects carried back by its relations' inverse versors,
  // its subjects carried forward by theirs -- and its own frame point, which keeps the space from collapsing onto one
  // point. The passes stop when no point moves: a fixed point of the geometry, with no loss, gradient or learning rate.
  std::map<std::uint16_t, VersorMap> frameFwd;
  const auto forward = [&](std::uint16_t p) -> const VersorMap& {
    auto it = frameFwd.find(p);
    if (it != frameFwd.end()) return it->second;
    return frameFwd.emplace(p, VersorMap::of(frameV(p))).first->second;
  };
  std::vector<std::vector<std::pair<std::uint16_t, std::uint32_t>>> outs(cs.size()), ins(cs.size());
  for (const Entry& e : es)
    for (const auto& [p, o, pol] : e.out)
      if (pol == 0 && at.count(o)) outs[at[e.cap.id]].push_back({p, std::uint32_t(at[o])}), ins[at[o]].push_back({p, std::uint32_t(at[e.cap.id])});
  std::vector<V3> pt(cs.size());
  for (std::size_t i = 0; i < cs.size(); ++i) pt[i] = dirOf(cs[i].p);
  const auto P5 = [&](V3 d) { return v5(kSpace.point(d)); };
  // each pass in place (a point sees its neighbours' new points); where a point is now counts as one more place its
  // facts put it, so a point whose facts cancel stays where it is rather than flipping across the sphere
  // the settled points cached (a scratch file, SKILLS_SETTLED): the passes are long, and their fixed point is the same
  const char* cache = std::getenv("SKILLS_SETTLED");
  bool loaded = false;
  if (cache)
    if (std::FILE* f = std::fopen(cache, "rb")) {
      std::uint64_t n = 0;
      if (std::fread(&n, sizeof n, 1, f) == 1 && n == cs.size() && std::fread(pt.data(), sizeof(V3), n, f) == n) loaded = true;
      std::fclose(f);
      if (loaded) std::fprintf(stderr, "settled points read from %s\n", cache);
    }
  for (int pass = 1; !loaded; ++pass) {
    double moved = 0;
    for (std::size_t i = 0; i < cs.size(); ++i) {
      if (outs[i].empty() && ins[i].empty()) continue;
      V3 m = add3(dirOf(cs[i].p), pt[i]);   // its frame, and where it is
      for (const auto& [p, o] : outs[i]) m = add3(m, dirOf(frameOf(p)(P5(pt[o]))));
      for (const auto& [p, sub] : ins[i]) m = add3(m, dirOf(forward(p)(P5(pt[sub]))));
      if (dot3(m, m) < 1e-24) continue;
      const V3 n = unit3(m);
      moved = std::max(moved, angle(n, pt[i]));
      pt[i] = n;
    }
    std::fprintf(stderr, "settling: pass %d, the farthest point moved %.3g rad\n", pass, moved);
    if (moved < 1e-9) break;
  }
  if (cache && !loaded)
    if (std::FILE* f = std::fopen(cache, "wb")) {
      const std::uint64_t n = cs.size();
      std::fwrite(&n, sizeof n, 1, f), std::fwrite(pt.data(), sizeof(V3), n, f), std::fclose(f);
    }
  if (std::getenv("SKILLS_SETTLE_ONLY")) return 0;
  std::vector<V5> placed(cs.size());
  for (std::size_t i = 0; i < cs.size(); ++i) placed[i] = P5(pt[i]), cs[i].p = placed[i];
  // an object's own cap for agreement: as wide as the nearest other concept's point allows
  std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> grid;
  const double cell = 0.02;
  const auto key = [&](V3 d, int dx, int dy, int dz) {
    const auto q = [&](double x, int o) { return std::uint64_t(std::int64_t(std::floor(x / cell)) + o + (1 << 20)) & 0x1FFFFF; };
    return q(d.x, dx) << 42 | q(d.y, dy) << 21 | q(d.z, dz);
  };
  for (std::size_t i = 0; i < cs.size(); ++i) grid[key(dirOf(cs[i].p), 0, 0, 0)].push_back(std::uint32_t(i));
  std::vector<double> own(cs.size(), cell);
  for (std::size_t i = 0; i < cs.size(); ++i) {
    const V3 d = dirOf(cs[i].p);
    for (int dx = -1; dx <= 1; ++dx)
      for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz)
          if (const auto it = grid.find(key(d, dx, dy, dz)); it != grid.end())
            for (std::uint32_t j : it->second)
              if (j != i) own[i] = std::min(own[i], angle(d, dirOf(cs[j].p)) / 2);
  }
  // ---- adaptive skills: a fact joins a skill of its relation where that skill, the fact added, still carries the
  // fact's subject into its object's own cap; else it opens a skill of its own. A skill holds as far as its facts agree.
  struct Skill {
    MV sum;
    VersorMap map;
  };
  std::map<std::uint16_t, std::vector<Skill>> skills;
  std::size_t facts = 0, joined = 0;
  for (const Entry& e : es)
    for (const auto& [p, o, pol] : e.out) {
      if (pol != 0 || !at.count(o)) continue;   // a denial is its own operator; not compiled here
      const std::size_t si = at[e.cap.id], oi = at[o];
      // the fact's rotor: its relation's frame versor, then the correction that lands it on the object exactly
      const MV P = mv(placed[si]), Q = mv(cs[oi].p), V = frameV(p);
      const MV R = kSpace.rotorBetween(kSpace.apply(V, P), Q) * V;
      ++facts;
      bool done = false;
      for (Skill& k : skills[p]) {
        const MV S = k.sum + R;
        const double n = std::sqrt(std::fabs(norm2(S)));
        if (n < 1e-9) continue;
        const MV U = S * (1 / n);
        if (angle(dirOf(v5(kSpace.apply(U, P))), dirOf(cs[oi].p)) <= own[oi]) {
          k.sum = S, k.map = VersorMap::of(U), done = true, ++joined;
          break;
        }
      }
      if (!done) skills[p].push_back({R, VersorMap::of(R)});
    }
  std::size_t nskills = 0;
  for (const auto& [p, v] : skills) nskills += v.size();
  // ---- each skill as a qecga program the agents run: its versor split into its plane and angle, OP_BIVECTOR_EXP
  // (the plane from a toward w, turned by theta); its inverse, the same plane turned by -theta
  struct Prog {
    Program fwd, back;
  };
  const auto programOf = [&](const MV& sum) {
    const MV U = sum * (1 / std::sqrt(std::fabs(norm2(sum))));
    const MV G = gradePart(U, 2);
    const double g = std::sqrt(std::max(0.0, -scalarProduct(G, G))), theta = 2 * std::atan2(g, U[0]);
    Prog pr;
    if (g < 1e-12) return pr;   // the identity: a program of no steps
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
    // the sign of the plane: the one whose rotor is U
    const auto agree = [&](V3 to) { return scalarProduct(Space::rotor(a, to, theta), reverse(U)); };
    if (agree(mul3(w, -1)) > agree(w)) w = mul3(w, -1);
    pr.fwd.planes = {{a, w}}, pr.fwd.code = {{OP_BIVECTOR_EXP, 0, theta}};
    pr.back.planes = {{a, w}}, pr.back.code = {{OP_BIVECTOR_EXP, 0, -theta}};
    return pr;
  };
  std::map<std::uint16_t, std::vector<Prog>> progs;
  for (const auto& [p, v] : skills)
    for (const Skill& k : v) progs[p].push_back(programOf(k.sum));
  // the agents: a concept's capsule at its settled point; a temporary agent at a cap's centre for "? v o"
  Store work;
  const auto agentAt = [&](std::uint64_t id, V3 u, double rho) {
    Capsule c = Capsule::make(kSpace, id, "", rho);
    const V3 v = directionOf(mix(id ^ 0xB1B1B1B1ULL));
    const MV B = outer(vec(u), vec(unit3(add3(v, mul3(u, -dot3(v, u))))));
    c.state = amplitude(1, 0) + kSpace.point(u) + B + kSpace.capOpns(u, rho);
    c.refresh();
    work.put(c);
    return id;
  };
  Runtime rt(work, 1);
  const std::uint64_t kProbe = 0xFFFFFFFFFFFF0000ULL;   // the id of the temporary agent at a cap's centre
  {   // the check: a skill run as a program carries a point where its compiled versor does
    double worst = 0;
    std::size_t checked = 0;
    for (const auto& [p, v] : skills) {
      for (std::size_t j = 0; j < v.size() && checked < 200; ++j, ++checked) {
        const std::size_t i = checked * 7919 % cs.size();
        const auto got = rt.run(progs[p][j].fwd, {agentAt(cs[i].id, dirOf(placed[i]), cs[i].rho)});
        if (!got.empty()) worst = std::max(worst, angle(dirOf(v5(got[0].P)), dirOf(v[j].map(placed[i]))));
      }
      if (checked >= 200) break;
    }
    std::fprintf(stderr, "skills as programs: %zu checked, the farthest a program and its versor differ: %.3g rad\n", checked, worst);
  }
  // each concept's cap: the smallest holding every point the skills carry into it
  std::vector<std::vector<V3>> into(cs.size());
  for (const Entry& e : es)
    for (const auto& [p, o, pol] : e.out) {
      if (pol != 0 || !at.count(o) || !skills.count(p)) continue;
      // the point the fact's own skill carries its subject to: the skill that carries it nearest its object
      double bestA = kPi;
      V3 bestD{1, 0, 0};
      for (const Skill& k : skills[p]) {
        const V3 d = dirOf(k.map(placed[at[e.cap.id]]));
        const double a = angle(d, dirOf(cs[at[o]].p));
        if (a < bestA) bestA = a, bestD = d;
      }
      into[at[o]].push_back(bestD);
    }
  double widest = 0;
  for (std::size_t i = 0; i < cs.size(); ++i) {
    Concept& k = cs[i];
    if (into[i].empty()) k.c = dirOf(k.p), k.rho = own[i];
    else {
      V3 m{0, 0, 0};
      for (const V3& d : into[i]) m = add3(m, d);
      k.c = unit3(m), k.rho = 1e-9;
      for (const V3& d : into[i]) k.rho = std::max(k.rho, angle(k.c, d) * (1 + 1e-9) + 1e-9);
    }
    k.s = v5(kSpace.capIpns(k.c, k.rho)), widest = std::max(widest, k.rho);
  }
  std::fprintf(stderr, "%zu facts, %zu joined a skill they agree with; %zu skills\n", facts, joined, nskills);
  std::fprintf(stderr, "%zu concepts; widest cap %.3f rad\n", cs.size(), widest);
  // indexes, only to find candidates quickly (every decision is the cap test): caps filed at the finest level of
  // cells at least as wide as they are; placed points in one grid
  constexpr int kLevels = 16;
  const auto cellSize = [](int l) { return 2.0 / double(1u << l); };
  std::vector<std::unordered_map<std::uint64_t, std::vector<std::uint32_t>>> capCells(kLevels);
  const auto qkey = [](V3 d, double k, int dx, int dy, int dz) {
    const auto q = [&](double x, int o) { return std::uint64_t(std::int64_t(std::floor(x / k)) + o + (1 << 20)) & 0x1FFFFF; };
    return q(d.x, dx) << 42 | q(d.y, dy) << 21 | q(d.z, dz);
  };
  for (std::size_t i = 0; i < cs.size(); ++i) {
    int l = 0;
    while (l + 1 < kLevels && cellSize(l + 1) >= cs[i].rho) ++l;
    capCells[l][qkey(cs[i].c, cellSize(l), 0, 0, 0)].push_back(std::uint32_t(i));
  }
  // the concepts whose cap holds a point
  const auto capsHolding = [&](const V5& X) {
    std::vector<std::uint32_t> out;
    const V3 d = dirOf(X);
    for (int l = 0; l < kLevels; ++l)
      for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
          for (int dz = -1; dz <= 1; ++dz)
            if (const auto it = capCells[l].find(qkey(d, cellSize(l), dx, dy, dz)); it != capCells[l].end())
              for (std::uint32_t i : it->second)
                if (depth(X, cs[i]) >= 0) out.push_back(i);
    return out;
  };
  const double pcell = 0.02;
  std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> pointCells;
  for (std::size_t i = 0; i < cs.size(); ++i) pointCells[qkey(dirOf(placed[i]), pcell, 0, 0, 0)].push_back(std::uint32_t(i));
  // the concepts whose placed point lies within an angle of a direction
  const auto pointsNear = [&](V3 d, double within) {
    std::vector<std::uint32_t> out;
    const int r = int(std::ceil(within / pcell)) + 1;
    for (int dx = -r; dx <= r; ++dx)
      for (int dy = -r; dy <= r; ++dy)
        for (int dz = -r; dz <= r; ++dz)
          if (const auto it = pointCells.find(qkey(d, pcell, dx, dy, dz)); it != pointCells.end())
            for (std::uint32_t i : it->second)
              if (angle(d, dirOf(placed[i])) <= within) out.push_back(i);
    return out;
  };
  const auto named = [&](const std::string& phrase, const std::string& head) {
    std::vector<std::size_t> out;
    for (const std::string* w : {&phrase, &head}) {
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
    for (const en::Ask& x : en::asksOf(q)) {
      if (x.polar || x.read.op.terms.empty() || x.read.op.terms[0].inner) continue;
      const auto& t = x.read.op.terms[0];
      const std::uint16_t p = kept.pred(t.verb, t.role, false);
      if (!p || !skills.count(p)) continue;
      const auto known = named(x.known, x.knownLemma);
      if (known.empty()) continue;
      double narrowest = kPi;
      std::size_t pick = cs.size();
      for (const Prog& pr : progs[p]) {
        if (!x.back) {   // s v ?: the skill's program run from s; the narrowest cap holding where it carried s
          std::vector<std::uint64_t> seeds;
          for (std::size_t s : known) seeds.push_back(agentAt(cs[s].id, dirOf(placed[s]), cs[s].rho));
          for (const Answer& a : rt.run(pr.fwd, seeds))
            for (std::uint32_t i : capsHolding(v5(a.P)))
              if (cs[i].id != a.capsule && cs[i].rho < narrowest) narrowest = cs[i].rho, pick = i;
        } else {   // ? v o: the inverse program run from o's cap; the concepts placed near where it lands, kept where
                   // the skill's program carries them into o's cap
          for (std::size_t o : known) {
            const auto back = rt.run(pr.back, {agentAt(kProbe, cs[o].c, cs[o].rho)});
            if (back.empty()) continue;
            std::vector<std::uint64_t> seeds;
            for (std::uint32_t i : pointsNear(dirOf(v5(back[0].P)), cs[o].rho))
              if (i != o) seeds.push_back(agentAt(cs[i].id, dirOf(placed[i]), cs[i].rho));
            if (seeds.empty()) continue;
            for (const Answer& a : rt.run(pr.fwd, seeds))
              if (depth(v5(a.P), cs[o]) >= 0 && cs[at[a.capsule]].rho < narrowest) narrowest = cs[at[a.capsule]].rho, pick = at[a.capsule];
          }
        }
      }
      if (pick < cs.size()) {
        said = cs[pick].said;
        break;
      }
    }
    for (char& c : said) if (c == '\t' || c == '\n') c = ' ';
    out << q << '\t' << gold << '\t' << said << '\n';
  }
  return 0;
}
