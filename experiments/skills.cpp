// experiments/skills.cpp -- compiled programmatic skills extracted from source (the owner, 2026-11-24), beside the
// engine and never part of it. It reads a store the engine ingested (its concepts and their facts) and:
//
//   a skill      each relation (a verb in a role) compiled to one versor: the normalized sum of the rotors its facts
//                say (each carrying its subject's point toward its object's), as a 5x5 map -- no fitting, no loss
//   a cap        each concept's cap the sphere the skills' carried points lie in: the smallest cap holding every point
//                carried into it, so every fact the source said holds by construction (a concept nothing is said into
//                keeps a point-sized cap)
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
std::map<std::uint16_t, VersorMap> skill;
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
  git->readAll("main", kCapsDir, [&](const std::string&, std::string_view b) {
    Entry e;
    if (parseBlob(std::string(b), e)) es.push_back(std::move(e));
  }, &err);
  for (const Entry& e : es) at[e.cap.id] = cs.size(), cs.push_back({e.cap.id, e.phrase, e.cap.label, e.cap.p5});
  // a skill per relation: the normalized sum of the rotors its facts say
  std::map<std::uint16_t, MV> sum;
  std::size_t facts = 0;
  for (const Entry& e : es)
    for (const auto& [p, o, pol] : e.out) {
      if (pol != 0 || !at.count(o)) continue;   // a denial is its own operator; not compiled here
      const MV P = mv(cs[at[e.cap.id]].p), Q = mv(cs[at[o]].p);
      sum[p] = sum[p] + kSpace.rotorBetween(P, Q), ++facts;
    }
  for (auto& [p, S] : sum) {
    const double n = std::sqrt(std::fabs(norm2(S)));
    if (n > 1e-9) skill[p] = VersorMap::of(S * (1 / n));
  }
  // each concept's cap: the smallest holding every point the skills carry into it
  std::vector<std::vector<V3>> into(cs.size());
  for (const Entry& e : es)
    for (const auto& [p, o, pol] : e.out)
      if (pol == 0 && at.count(o) && skill.count(p)) into[at[o]].push_back(dirOf(skill[p](cs[at[e.cap.id]].p)));
  double widest = 0;
  for (std::size_t i = 0; i < cs.size(); ++i) {
    Concept& k = cs[i];
    if (into[i].empty()) k.c = dirOf(k.p);
    else {
      V3 m{0, 0, 0};
      for (const V3& d : into[i]) m = add3(m, d);
      k.c = unit3(m);
      for (const V3& d : into[i]) k.rho = std::max(k.rho, angle(k.c, d) * (1 + 1e-9) + 1e-9);
    }
    k.s = v5(kSpace.capIpns(k.c, k.rho)), widest = std::max(widest, k.rho);
  }
  std::fprintf(stderr, "%zu concepts, %zu facts, %zu skills; widest cap %.3f rad\n", cs.size(), facts, skill.size(), widest);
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
      if (!p || !skill.count(p)) continue;
      const auto known = named(x.known, x.knownLemma);
      if (known.empty()) continue;
      double narrowest = kPi;
      std::size_t pick = cs.size();
      if (!x.back) {   // s v ?: the narrowest cap holding s run through the skill
        for (std::size_t s : known) {
          const V5 X = skill[p](cs[s].p);
          for (std::size_t i = 0; i < cs.size(); ++i)
            if (i != s && depth(X, cs[i]) >= 0 && cs[i].rho < narrowest) narrowest = cs[i].rho, pick = i;
        }
      } else {   // ? v o: of the concepts the skill carries into o's cap, the one whose own cap is narrowest
        for (std::size_t o : known)
          for (std::size_t i = 0; i < cs.size(); ++i)
            if (i != o && depth(skill[p](cs[i].p), cs[o]) >= 0 && cs[i].rho < narrowest) narrowest = cs[i].rho, pick = i;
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
