// experiments/programs.cpp -- the strict "synaptic programs" experiment (the owner's spec, option B, 2026-11-24).
// Built beside the engine, never part of it. Text enters only as bytes; nothing is listed, split, named or counted.
//
//   a byte       a fixed versor: byte k turns the planes e23, e31, e12 by (k + 1) frac(sqrt p) of a turn, p = 2, 3, 5
//   a path       the point P0 carried by the composition of the last W bytes' versors (their product, as 5x5 maps)
//   a cap        where a path point lands: it joins the held cap that covers it, or opens one as wide as the nearest
//                held cap allows (never wider than RHO); an actor holds each cap
//   a program    a step from one cap to the next: the byte's versor and the cap it carries into, held once, its
//                strength the depth of the carried point in that cap (a cap test value, never a count)
//   answering    the question's path; from the cap its last byte lands in, a wave carried along the held programs,
//                branches meeting at one cap adding their strengths; the strongest branch, until its strength falls
//                below FLOOR or it would revisit a cap, is the answer, said back from its steps' bytes
//   judging      (the spec) the answer and the gold each composed after the question: the same meaning where both
//                paths end in the same held cap
//
//   programs W RHO FLOOR RECORDS.tsv QS.tsv OUT.jsonl
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "qecga/conformal.hpp"

using namespace qecga;
namespace {
using M5 = VersorMap;
M5 mul(const M5& a, const M5& b) {
  M5 c;
  for (int i = 0; i < 5; ++i)
    for (int j = 0; j < 5; ++j) {
      double s = 0;
      for (int k = 0; k < 5; ++k) s += a.m[i][k] * b.m[k][j];
      c.m[i][j] = s;
    }
  return c;
}
M5 identity() {
  M5 m;
  for (int i = 0; i < 5; ++i) m.m[i][i] = 1;
  return m;
}
const Space kSpace{};
M5 byteMap[256], byteInv[256];
void bytes() {
  const double alpha[3] = {std::sqrt(2.0) - 1, std::sqrt(3.0) - 1, std::sqrt(5.0) - 2};
  const V3 ax[3][2] = {{{0, 1, 0}, {0, 0, 1}}, {{0, 0, 1}, {1, 0, 0}}, {{1, 0, 0}, {0, 1, 0}}};
  for (int k = 0; k < 256; ++k) {
    MV V = MV::scalar(1);
    for (int j = 0; j < 3; ++j) {
      const double turns = std::fmod((k + 1) * alpha[j], 1.0);
      V = Space::rotor(ax[j][0], ax[j][1], 2 * kPi * turns) * V;
    }
    byteMap[k] = M5::of(V), byteInv[k] = M5::of(inverse(V));
  }
}
struct Cap {
  V3 c;
  double rho;
  V5 s;   // its IPNS sphere
};
std::vector<Cap> caps;
// a cell index over directions, only to find the caps near a point quickly; every decision is the cap test
std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> cells;
double kCell = 0.02;
std::uint64_t cellOf(V3 d, int dx = 0, int dy = 0, int dz = 0) {
  const auto q = [&](double x, int o) { return std::uint64_t(std::int64_t(std::floor(x / kCell)) + o + (1 << 20)) & 0x1FFFFF; };
  return q(d.x, dx) << 42 | q(d.y, dy) << 21 | q(d.z, dz);
}
V3 dirOf(const V5& x) {
  const V5 p = unitWeight(x);
  return unit3({p.c[0], p.c[1], p.c[2]});
}
double RHO = 0.02;
// the held cap covering a point (the deepest), or -1; and the distance to the nearest centre
int covering(const V5& X, double* nearest, double* depth) {
  const V3 d = dirOf(X);
  int best = -1;
  double bestDepth = -1e300;
  *nearest = 1e300;
  for (int dx = -1; dx <= 1; ++dx)
    for (int dy = -1; dy <= 1; ++dy)
      for (int dz = -1; dz <= 1; ++dz) {
        const auto it = cells.find(cellOf(d, dx, dy, dz));
        if (it == cells.end()) continue;
        for (std::uint32_t i : it->second) {
          const double a = std::acos(std::max(-1.0, std::min(1.0, dot3(d, caps[i].c))));
          *nearest = std::min(*nearest, a);
          const double test = mdot(unitWeight(X), caps[i].s);   // X . S >= 0: inside
          if (test >= -1e-12 && test > bestDepth) best = int(i), bestDepth = test;
        }
      }
  if (best >= 0) {   // depth: the test value against the test value at the centre, in (0, 1]
    const double r = 2 * kSpace.R * std::sin(caps[best].rho / 2);
    *depth = bestDepth / (0.5 * r * r);
  }
  return best;
}
int capAt(const V5& X, bool open, double* depth) {
  double nearest, d = 0;
  int c = covering(X, &nearest, &d);
  if (c >= 0 || !open) return *depth = d, c;
  const V3 dir = dirOf(X);
  const double rho = std::min(RHO, nearest / 2);   // as wide as the nearest held cap allows
  if (rho <= 1e-9) return *depth = 0, -1;
  caps.push_back({dir, rho, v5(kSpace.capIpns(dir, rho))});
  cells[cellOf(dir)].push_back(std::uint32_t(caps.size() - 1));
  *depth = 1;
  return int(caps.size() - 1);
}
struct Step {
  std::uint8_t byte;
  std::uint32_t to;
  bool operator<(const Step& o) const { return byte != o.byte ? byte < o.byte : to < o.to; }
};
std::vector<std::map<Step, double>> programs;   // per cap: its steps, each held once with its strength
int W = 8;
const V5 P0 = v5(kSpace.point({0.6, 0.48, 0.64}));
// the caps a text's path lands in, one per byte (-1 where none is held and none may open)
std::vector<int> path(const std::string& t, bool open, std::vector<double>* depths = nullptr) {
  std::vector<M5> run(t.size() + 1), inv(t.size() + 1);
  run[0] = inv[0] = identity();
  std::vector<int> out;
  for (std::size_t i = 0; i < t.size(); ++i) {
    const std::uint8_t b = std::uint8_t(t[i]);
    run[i + 1] = mul(byteMap[b], run[i]), inv[i + 1] = mul(inv[i], byteInv[b]);
    const std::size_t from = i + 1 >= std::size_t(W) ? i + 1 - W : 0;
    const M5 window = mul(run[i + 1], inv[from]);   // the last W bytes' versors composed
    double d = 0;
    out.push_back(capAt(window(P0), open, &d));
    if (depths) depths->push_back(d);
  }
  return out;
}
void read(const std::string& t) {
  std::vector<double> depth;
  const auto p = path(t, true, &depth);
  if (programs.size() < caps.size()) programs.resize(caps.size());
  for (std::size_t i = 1; i < p.size(); ++i) {
    if (p[i - 1] < 0 || p[i] < 0) continue;
    double& s = programs[p[i - 1]][{std::uint8_t(t[i]), std::uint32_t(p[i])}];
    s = std::max(s, depth[i]);   // held once; its strength the deepest landing, never a count of landings
  }
}
std::string answer(const std::string& q, double floor) {
  const auto p = path(q, false);
  if (p.empty() || p.back() < 0) return "";
  std::map<std::uint32_t, std::pair<double, std::string>> wave = {{std::uint32_t(p.back()), {1.0, ""}}};
  std::set<std::uint32_t> seen = {std::uint32_t(p.back())};
  std::string best;
  for (;;) {
    std::map<std::uint32_t, std::pair<double, std::string>> next;
    for (const auto& [cap, st] : wave)
      if (cap < programs.size())
        for (const auto& [step, s] : programs[cap]) {
          if (seen.count(step.to)) continue;
          auto& n = next[step.to];
          const double a = st.first * s;
          if (a > n.first) n.second = st.second + char(step.byte);   // the strongest branch's spelling
          n.first += a;                                              // branches meeting here add
        }
    if (next.empty()) break;
    double top = 0;
    for (const auto& [cap, st] : next) top = std::max(top, st.first);
    if (top < floor) break;
    wave.clear();
    for (auto& [cap, st] : next)
      if (st.first >= top / 32) wave[cap] = st, seen.insert(cap);
    for (const auto& [cap, st] : wave)
      if (st.first == top) best = st.second;
  }
  return best;
}
int endCap(const std::string& q, const std::string& a) {
  const auto p = path(q + a, false);
  return p.empty() ? -1 : p.back();
}
std::string esc(const std::string& s) {
  std::string o;
  for (unsigned char c : s)
    if (c == '"' || c == '\\') o += '\\', o += char(c);
    else if (c < 0x20) o += ' ';
    else o += char(c);
  return o;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 7) {
    std::fprintf(stderr, "usage: programs W RHO FLOOR RECORDS.tsv QS.tsv OUT.jsonl\n");
    return 2;
  }
  W = std::atoi(argv[1]), RHO = std::atof(argv[2]), kCell = RHO;
  const double floor = std::atof(argv[3]);
  bytes();
  std::ifstream rec(argv[4]);
  std::size_t n = 0, bytesRead = 0;
  for (std::string line; std::getline(rec, line);) {
    const auto tab = line.find('\t');
    const std::string t = tab == std::string::npos ? line : line.substr(tab + 1);
    read(t), ++n, bytesRead += t.size();
  }
  std::size_t steps = 0;
  for (const auto& p : programs) steps += p.size();
  std::fprintf(stderr, "read %zu records, %zu bytes: %zu caps, %zu programs\n", n, bytesRead, caps.size(), steps);
  std::ifstream qs(argv[5]);
  std::ofstream out(argv[6]);
  for (std::string line; std::getline(qs, line);) {
    std::stringstream ss(line);
    std::string set, q, gold;
    std::getline(ss, set, '\t'), std::getline(ss, q, '\t'), std::getline(ss, gold, '\t');
    const std::string a = answer(q, floor);
    const char* meaning = a.empty() ? "silent" : "wrong";
    const int ca = a.empty() ? -1 : endCap(q, a), cg = endCap(q, gold);
    if (!a.empty() && ca >= 0 && ca == cg) meaning = "right";
    out << "{\"set\":\"" << esc(set) << "\",\"q\":\"" << esc(q) << "\",\"gold\":\"" << esc(gold) << "\",\"answer\":\"" << esc(a)
        << "\",\"meaning\":\"" << meaning << "\"}\n";
  }
  return 0;
}
