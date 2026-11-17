// operators/common/build.hpp -- facts to programs, in memory: the space (a frame point and a cap for each concept) and
// one program an operator, the points and versors settled together (turn.hpp), each program's caps those its facts
// carry into. The factory writes what it builds; operator-local builds, for each question, the programs of the facts
// that touch the concepts it names.
#pragma once

#include <cmath>
#include <map>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "operator.hpp"
#include "parallel.hpp"
#include "turn.hpp"

namespace operators {

namespace conformal = compute::conformal;

// What programs are built from: the concepts, and each operator's facts (subject, object), each once.
struct Facts {
  std::vector<Concept> concepts;
  std::vector<std::pair<std::string, std::string>> aliases;
  std::map<std::string, std::pair<Name, std::vector<std::pair<std::uint32_t, std::uint32_t>>>> ops;
};

struct Built {
  Space space;
  std::vector<std::string> keys;            // each program's operator, in order
  std::vector<OperatorProgram> programs;
  std::vector<Turn> turns;
  std::size_t rounds = 0;
  double error = 0;                         // the facts' mean carry angle, settled
};

// One operator in a frame of its own: a point for each concept its facts name (drawn at random: a frame, it means
// nothing), twice its span in dimensions (a power of two; `dims` where given), so its one rotation can carry every fact;
// its versor from the facts (turn.hpp), its caps those its facts carry into. `seed` draws its frame.
inline OperatorProgram programOf(const Name& name, const std::vector<std::pair<std::uint32_t, std::uint32_t>>& fs, std::size_t dims, std::uint64_t seed,
                                 Turn* turn = nullptr, double* carried = nullptr, const std::uint32_t* centre = nullptr) {
  (void)dims, (void)seed;
  // the frame: an axis for each concept the facts name (a frame: it means nothing), a dimension each (padded for the
  // fused kernels' rows); the turn where the facts move anything (linalg.hpp, rotationOnAxes)
  std::map<std::uint32_t, std::uint32_t> local;
  std::vector<std::uint32_t> ids;
  for (const auto& [a, b] : fs)
    for (const std::uint32_t c : {a, b})
      if (local.emplace(c, std::uint32_t(ids.size())).second) ids.push_back(c);
  const std::size_t n = ids.size(), D = (n + 15) / 16 * 16;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> lf;
  for (const auto& [a, b] : fs) lf.push_back({local.at(a), local.at(b)});
  const linalg::SpanRotation sr = centre ? linalg::rotationOfConcept(lf, local.at(*centre), D) : linalg::rotationOnAxes(lf, D);
  OperatorProgram p;
  p.name = name, p.D = D, p.m = sr.basis.size();
  p.Q.assign(p.m * D, 0.0), p.R.assign(p.m * p.m, 0.0);
  for (std::size_t j = 0; j < p.m; ++j)
    for (std::size_t i = 0; i < D; ++i) p.Q[j * D + i] = sr.basis[j][i];
  for (std::size_t r = 0; r < p.m; ++r)
    for (std::size_t c = 0; c < p.m; ++c) p.R[c * p.m + r] = sr.R[r][c];   // column-major
  const auto axis = [&](std::uint32_t j) {
    std::vector<double> x(D, 0.0);
    x[j] = 1;
    return conformal::point(x);
  };
  for (std::size_t j = 0; j < n; ++j) p.points.push_back({ids[j], axis(std::uint32_t(j))});
  std::sort(p.points.begin(), p.points.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
  std::map<std::uint32_t, std::vector<Vec>> into;
  double sum = 0;
  for (std::size_t f = 0; f < fs.size(); ++f) {
    const Vec y = p.act(axis(lf[f].first));
    sum += conformal::angle(y, axis(lf[f].second));
    into[fs[f].second].push_back(y);
  }
  for (auto& [c, ys] : into) p.caps.push_back({c, capAround(ys, D)});
  if (turn) {   // the same turn, in turn.hpp's form (the factory writes reflections from it)
    turn->D = D, turn->m = p.m, turn->Q = p.Q, turn->R = p.R;
  }
  if (carried) *carried = sum;
  return p;
}

// Every operator in a frame of its own (programOf). Operators share concepts, never frames: what relates them is which
// concepts each carries into which caps. log: say what was built (to stderr).
inline Built build(const Facts& facts, std::size_t dims, bool /*solve: one frame an operator, nothing to settle*/, bool log) {
  Built built;
  Space& s = built.space;
  s.concepts = facts.concepts, s.aliases = facts.aliases, s.D = 0;
  for (const auto& [key, op] : facts.ops) built.keys.push_back(key);
  const std::size_t n = built.keys.size();
  built.programs.resize(n), built.turns.resize(n);
  std::vector<double> carried(n, 0.0);
  compute::lanes(n, [&](std::size_t i) {
    const auto& [name, fs] = facts.ops.at(built.keys[i]);
    built.programs[i] = programOf(name, fs, dims, 1 + i, &built.turns[i], &carried[i]);
  });
  double sum = 0, facts_ = 0;
  for (std::size_t i = 0; i < n; ++i) sum += carried[i], facts_ += double(facts.ops.at(built.keys[i]).second.size());
  built.error = sum / std::max(1.0, facts_);
  if (log) std::fprintf(stderr, "operator-factory: %zu operators, each in a frame of its own; facts carried within %.4f rad on average\n", n, built.error);
  s.index();
  return built;
}

// Programs built as they are asked for, from the facts given: the reads ask for the operators they name, one at a time,
// and only navigation asks for every one -- so a question that its own verb answers builds that verb's program alone.
inline Programs lazily(const Facts& facts) {
  auto keys = std::make_shared<std::map<std::string, std::uint64_t>>();
  std::uint64_t i = 0;
  for (const auto& [key, op] : facts.ops) keys->emplace(key, 1 + i++);
  return Programs(
      [&facts, keys](const std::string& key) -> std::optional<OperatorProgram> {
        const auto it = keys->find(key);
        if (it == keys->end()) return std::nullopt;
        const auto& [name, fs] = facts.ops.at(key);
        return programOf(name, fs, 0, it->second);
      },
      [&facts] {
        std::vector<std::string> ks;
        for (const auto& [key, op] : facts.ops) ks.push_back(key);
        return ks;
      }());
}

// One concept's program under one operator (an actor of the session): the facts of that operator naming `c`, in a frame
// of their own concepts, turned by the closed-form rotation of their rank-two mapping (linalg.hpp, rotationOfConcept).
inline OperatorProgram conceptProgramOf(const Name& name, const std::vector<std::pair<std::uint32_t, std::uint32_t>>& fs, std::uint32_t c) {
  return programOf(name, fs, 0, 0, nullptr, nullptr, &c);
}
}  // namespace operators
