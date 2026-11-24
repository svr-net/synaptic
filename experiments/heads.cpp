// experiments/heads.cpp -- synaptic programs that start from a meaning head (the owner, 2026-11-24), beside the
// engine and never part of it. It reads a store the engine ingested and:
//
//   a head       a concept's meaning as a whole multivector: its full capsule state, every grade (amplitude and phase,
//                point, orientation, link to its class, cap) -- the form a program uses
//   a skill      adaptive, per relation: a fact's versor carries its subject's head toward its object's; a fact joins a
//                skill of its relation where the skill, the fact's versor added to its sum, still carries the subject's
//                head into the object's cap; else it opens one
//   a program    each skill emitted as qecga instructions (OP_BIVECTOR_EXP on its versor's plane and angle), run on a
//                head by sandwich -- V M ~V at each step, every grade of the meaning carried together
//   answering    "s v ?": the program run on s's head; the answer the concept whose cap the carried head's point lies
//                in most deeply. "? v o": the inverse program run on o's head; the concepts whose points lie in the
//                carried head's cap, the deepest. Incidence only: no alignment (the owner, 2026-11-16)
//
//   heads STORE QS.tsv OUT.tsv        QS: set<TAB>question<TAB>gold; OUT: question<TAB>gold<TAB>answer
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
// a program: qecga instructions, run on a head by sandwich at every step
MV run(const Program& prog, MV head) {
  for (const Instr& in : prog.code) {
    if (in.op != OP_BIVECTOR_EXP) continue;   // the only instruction a skill emits so far
    head = sandwich(Space::rotor(prog.planes.at(in.a).first, prog.planes.at(in.a).second, in.x), head);
  }
  return head;
}
struct Prog {
  Program fwd, back;
};
// a versor as a program: its plane and angle, OP_BIVECTOR_EXP; the inverse the angle negated
Prog programOf(const MV& sum) {
  const MV U = sum * (1 / std::sqrt(std::fabs(norm2(sum))));
  const MV G = gradePart(U, 2);
  const double g = std::sqrt(std::max(0.0, -scalarProduct(G, G))), theta = 2 * std::atan2(g, U[0]);
  Prog pr;
  if (g < 1e-12) return pr;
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
  const auto agree = [&](V3 to) { return scalarProduct(Space::rotor(a, to, theta), reverse(U)); };
  if (agree(mul3(w, -1)) > agree(w)) w = mul3(w, -1);
  pr.fwd.planes = {{a, w}}, pr.fwd.code = {{OP_BIVECTOR_EXP, 0, theta}};
  pr.back.planes = {{a, w}}, pr.back.code = {{OP_BIVECTOR_EXP, 0, -theta}};
  return pr;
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
  // adaptive skills over heads
  struct Skill {
    MV sum;
  };
  std::map<std::uint16_t, std::vector<Skill>> skills;
  std::size_t facts = 0, joined = 0;
  for (const Entry& e : es)
    for (const auto& [p, o, pol] : e.out) {
      if (pol != 0 || !at.count(o)) continue;   // a denial is its own operator; not compiled here
      const std::size_t si = at[e.cap.id], oi = at[o];
      const MV R = kSpace.rotorBetween(gradePart(head[si], 1), gradePart(head[oi], 1));
      ++facts;
      bool done = false;
      for (Skill& k : skills[p]) {
        const MV S = k.sum + R;
        const double n = std::sqrt(std::fabs(norm2(S)));
        if (n < 1e-9) continue;
        if (depth(gradePart(sandwich(S * (1 / n), head[si]), 1), head[oi]) >= 0) {   // still into the object's cap
          k.sum = S, done = true, ++joined;
          break;
        }
      }
      if (!done) skills[p].push_back({R});
    }
  std::map<std::uint16_t, std::vector<Prog>> progs;
  std::size_t n = 0;
  for (const auto& [p, v] : skills)
    for (const Skill& k : v) progs[p].push_back(programOf(k.sum)), ++n;
  std::fprintf(stderr, "%zu heads, %zu facts, %zu joined a skill they agree with; %zu skill programs\n", es.size(), facts, joined, n);
  // an index of points, only to find candidates quickly; every decision is the cap test
  const double cell = 0.02;
  const auto key = [&](V3 d, int dx, int dy, int dz) {
    const auto q = [&](double x, int o) { return std::uint64_t(std::int64_t(std::floor(x / cell)) + o + (1 << 20)) & 0x1FFFFF; };
    return q(d.x, dx) << 42 | q(d.y, dy) << 21 | q(d.z, dz);
  };
  std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> grid;
  for (std::size_t i = 0; i < es.size(); ++i) grid[key(dirOf(gradePart(head[i], 1)), 0, 0, 0)].push_back(std::uint32_t(i));
  const auto near = [&](V3 d) {
    std::vector<std::uint32_t> out;
    for (int dx = -1; dx <= 1; ++dx)
      for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz)
          if (const auto it = grid.find(key(d, dx, dy, dz)); it != grid.end()) out.insert(out.end(), it->second.begin(), it->second.end());
    return out;
  };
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
    for (const en::Ask& x : en::asksOf(q)) {
      if (x.polar || x.read.op.terms.empty() || x.read.op.terms[0].inner) continue;
      const auto& t = x.read.op.terms[0];
      const std::uint16_t p = kept.pred(t.verb, t.role, false);
      if (!p || !progs.count(p)) continue;
      const auto known = named(x.known, x.knownLemma);
      if (known.empty()) continue;
      double best = 0;
      std::size_t pick = es.size();
      for (const Prog& pr : progs[p])
        for (std::size_t k : known) {
          if (!x.back) {   // s v ?: the program on s's head; the concept whose cap its point lies in most deeply
            const MV H = run(pr.fwd, head[k]);
            for (std::uint32_t i : near(dirOf(gradePart(H, 1))))
              if (i != k) {
                const double d = depth(gradePart(H, 1), head[i]);
                if (d > best) best = d, pick = i;
              }
          } else {   // ? v o: the inverse program on o's head; the concept whose point lies deepest in its carried cap
            const MV H = run(pr.back, head[k]);
            for (std::uint32_t i : near(dirOf(gradePart(H, 1))))
              if (i != k) {
                const double d = depth(gradePart(head[i], 1), H);
                if (d > best) best = d, pick = i;
              }
          }
        }
      if (pick < es.size()) {
        said = es[pick].cap.label;
        break;
      }
    }
    for (char& c : said) if (c == '\t' || c == '\n') c = ' ';
    out << q << '\t' << gold << '\t' << said << '\n';
  }
  return 0;
}
