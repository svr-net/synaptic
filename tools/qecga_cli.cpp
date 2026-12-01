// qecga_cli -- the multivector elliptic CGA meaning-capsule engine from a script (a file, or stdin), a command a line.
// Names are only how a script refers to capsules; inside, everything is multivectors and versors.
//
//   capsule NAME DOMAIN ENTITY [rho R] [phase PHI|pi] [agent A]   a capsule at key [DOMAIN | 0 | ENTITY]
//   fact S PRED O [not]                                          s PRED o, a rotor (not: polarity pi)
//   run START... : INSTR...                                      a micro-program run by the agents from the starts:
//       focus PRED | abduce PRED | emit | interfere | induce
//       reflect NAME (the plane normal to NAME's direction) | invert NAME RHO | dilate NAME LAMBDA
//       rotate FROM TOWARD THETA | include NAME | exclude NAME   (constraint spheres: the capsule's cap)
//   deduce START PRED...   /   abduce START PRED...              shorthand: each step focus (abduce), emit, interfere
//   interfere A B                                                the two capsules' amplitudes as far as their caps overlap
//   budget N                                                     fuse the most similar capsules down to N
//   threads N  |  radius R  |  save FILE  |  load FILE  |  trace  |  digest  |  show NAME
//
//   qecga_cli [SCRIPT]
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "qecga/agents.hpp"

using namespace qecga;

namespace {

struct Cli {
  Store store;
  unsigned threads = 1;
  std::map<std::string, std::uint64_t> ids;
  std::size_t shown = 0;

  std::uint64_t idOf(const std::string& n) {
    if (const auto it = ids.find(n); it != ids.end()) return it->second;
    for (const auto& [id, c] : store.capsules())
      if (c.label == n) return ids[n] = id;
    throw std::runtime_error("no capsule named " + n);
  }
  std::string nameOf(std::uint64_t id) const { return store.has(id) && !store.get(id).label.empty() ? store.get(id).label : hex(id); }
  std::uint16_t predOf(const std::string& p) {   // the store's label for it, or a new one
    for (const auto& [k, label] : store.predicates)
      if (label == p) return k;
    const std::uint16_t k = std::uint16_t(store.predicates.size() + 1);
    store.predicates[k] = p;
    return k;
  }
  std::string said(std::string line) const {
    for (const auto& [id, c] : store.capsules())
      if (!c.label.empty())
        for (std::size_t at; (at = line.find(hex(id))) != std::string::npos;) line.replace(at, 16, c.label);
    for (const auto& [p, n] : store.predicates)
      for (std::size_t at; (at = line.find("p" + std::to_string(p) + "-")) != std::string::npos;) line.replace(at, 1 + std::to_string(p).size(), n);
    return line;
  }
  V3 dirOf(const std::string& n) { return Space::where(store.get(idOf(n)).point()); }

  void answers(const std::vector<Answer>& got) {
    if (got.empty()) std::cout << "  (nothing)\n";
    for (const Answer& a : got) {
      std::cout << "  " << nameOf(a.capsule) << "  |a| " << num(magnitude(a.a)) << "  phase " << num(phaseOf(a.a)) << "  via";
      for (std::size_t i = 1; i < a.path.size(); ++i) std::cout << (i > 1 ? "; " : " ") << said(a.path[i]);
      std::cout << "\n";
    }
  }
  void run(const std::vector<std::uint64_t>& starts, const std::vector<std::string>& w, std::size_t from) {
    Program p;
    for (std::size_t i = from; i < w.size(); ++i) {
      const std::string& op = w[i];
      const auto arg = [&]() -> const std::string& {
        if (++i >= w.size()) throw std::runtime_error(op + ": its argument is missing");
        return w[i];
      };
      if (op == "focus") p.code.push_back({OP_CAP_FOCUS, predOf(arg()), 0});
      else if (op == "abduce") p.code.push_back({OP_ABDUCE_STEP, predOf(arg()), 0});
      else if (op == "emit") p.code.push_back({OP_EMIT_AGENT_MSG, 0, 0});
      else if (op == "interfere") p.code.push_back({OP_INTERFERE_LOCAL, 0, 0});
      else if (op == "induce") p.code.push_back({OP_INDUCE_CAP, 0, 0});
      else if (op == "reflect") p.directions.push_back(dirOf(arg())), p.code.push_back({OP_REFLECT, std::uint32_t(p.directions.size() - 1), 0});
      else if (op == "invert") {
        const V3 c = dirOf(arg());
        p.caps.push_back({c, std::stod(arg())}), p.code.push_back({OP_INVERT, std::uint32_t(p.caps.size() - 1), 0});
      } else if (op == "dilate") {
        const V3 c = dirOf(arg());
        p.caps.push_back({c, 0}), p.code.push_back({OP_EXP_DILATE, std::uint32_t(p.caps.size() - 1), std::stod(arg())});
      } else if (op == "rotate") {
        const V3 a = dirOf(arg()), b = dirOf(arg());
        p.planes.push_back({a, b}), p.code.push_back({OP_BIVECTOR_EXP, std::uint32_t(p.planes.size() - 1), std::stod(arg())});
      } else if (op == "include" || op == "exclude") {
        Constraint c;
        (op == "include" ? c.include : c.exclude).push_back(store.get(idOf(arg())).capIpns());
        p.constraints.push_back(c), p.code.push_back({OP_CONSTRAIN, std::uint32_t(p.constraints.size() - 1), 0});
      } else throw std::runtime_error("unknown instruction: " + op);
    }
    answers(Runtime(store, threads).run(p, starts));
  }

  void command(const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    if (!(in >> cmd) || cmd[0] == '#') return;
    std::vector<std::string> w;
    for (std::string t; in >> t;) w.push_back(t);
    if (cmd == "capsule") {
      if (w.size() < 3) throw std::runtime_error("capsule NAME DOMAIN ENTITY [rho R] [phase PHI] [agent A]");
      double rho = 0.005, phase = 0;
      std::uint32_t agent = 0;
      bool given = false;
      for (std::size_t i = 3; i + 1 < w.size(); i += 2) {
        if (w[i] == "rho") rho = std::stod(w[i + 1]);
        else if (w[i] == "phase") phase = w[i + 1] == "pi" ? kPi : std::stod(w[i + 1]);
        else if (w[i] == "agent") agent = std::uint32_t(std::stoul(w[i + 1])), given = true;
      }
      const std::uint64_t id = field::pack(std::uint16_t(std::stoul(w[1])), 0, std::uint32_t(std::stoul(w[2])));
      store.put(Capsule::make(store.space, id, w[0], rho, phase, 1, given ? agent : std::uint32_t(std::stoul(w[1]))));   // its agent: the domain it is said in, never a hash of its key
      ids[w[0]] = id;
      std::cout << w[0] << " = " << hex(id) << "\n";
    } else if (cmd == "fact") {
      if (w.size() < 3) throw std::runtime_error("fact S PRED O [not]");
      store.fact({idOf(w[0]), predOf(w[1]), idOf(w[2]), w.size() > 3 && w[3] == "not" ? kPi : 0.0, 1});
    } else if (cmd == "run") {
      std::vector<std::uint64_t> starts;
      std::size_t i = 0;
      for (; i < w.size() && w[i] != ":"; ++i) starts.push_back(idOf(w[i]));
      if (starts.empty() || i == w.size()) throw std::runtime_error("run START... : INSTR...");
      std::cout << "run from " << w[0] << (starts.size() > 1 ? " ..." : "") << ":\n";
      run(starts, w, i + 1);
    } else if (cmd == "deduce" || cmd == "abduce") {
      if (w.size() < 2) throw std::runtime_error(cmd + " START PRED...");
      std::vector<std::string> prog = {":"};
      for (std::size_t i = 1; i < w.size(); ++i) prog.insert(prog.end(), {cmd == "deduce" ? "focus" : "abduce", w[i], "emit", "interfere"});
      std::cout << cmd << " from " << w[0] << ":\n";
      run({idOf(w[0])}, prog, 1);
    } else if (cmd == "interfere") {
      const Capsule &a = store.get(idOf(w.at(0))), &b = store.get(idOf(w.at(1)));
      std::cout << "  overlap " << num(overlapFraction(store.space, a, b)) << "  sum " << ampSaid(interference(store.space, a, b)) << "  alignment "
                << num(alignment(a, b)) << (attenuates(store.space, a, b) ? "  attenuated" : "") << "\n";
    } else if (cmd == "show") {
      const Capsule& c = store.get(idOf(w.at(0)));
      std::cout << "  " << c.label << " " << hex(c.id) << " agent " << c.agent << " rho " << num(c.rho) << " weight " << num(c.weight()) << " phase "
                << num(c.phase()) << "\n";
      const char* g[] = {"0 scalar", "1 point", "2 orientation", "3 link", "4 cap (OPNS)", "5 pseudoscalar"};
      for (int k = 0; k <= 5; ++k) {
        std::cout << "    grade " << g[k] << ":";
        for (unsigned b = 0; b < kBlades; ++b)
          if (grade(b) == k && std::fabs(c.state[b]) > 1e-12) std::cout << " " << num(c.state[b]) << "e" << b;
        std::cout << "\n";
      }
    } else if (cmd == "budget") {
      store.budget = std::stoul(w.at(0));
      store.fuse();
      std::cout << "  " << store.capsules().size() << " capsules held\n";
    } else if (cmd == "threads") {
      threads = unsigned(std::stoul(w.at(0)));
    } else if (cmd == "radius") {
      store.space.R = std::stod(w.at(0));
    } else if (cmd == "save") {
      std::ofstream f(w.at(0));
      store.save(f);
      std::cout << "  saved " << store.capsules().size() << " capsules, " << store.facts().size() << " facts\n";
    } else if (cmd == "load") {
      std::ifstream f(w.at(0));
      std::string err;
      if (!f || !store.load(f, &err)) throw std::runtime_error("load: " + (err.empty() ? std::string("cannot read ") + w.at(0) : err));
      ids.clear();
      std::cout << "  loaded " << store.capsules().size() << " capsules, " << store.facts().size() << " facts\n";
    } else if (cmd == "trace") {
      for (; shown < store.trace.lines.size(); ++shown) std::cout << "  | " << said(store.trace.lines[shown]) << "\n";
    } else if (cmd == "digest") {
      std::cout << "  digest " << hex(store.trace.digest()) << " over " << store.trace.lines.size() << " steps\n";
    } else {
      throw std::runtime_error("unknown command: " + cmd);
    }
  }
};

}  // namespace

int main(int argc, char** argv) {
  Cli cli;
  std::ifstream file;
  if (argc > 1) {
    file.open(argv[1]);
    if (!file) return std::cerr << "qecga_cli: cannot read " << argv[1] << "\n", 2;
  }
  std::istream& in = argc > 1 ? static_cast<std::istream&>(file) : std::cin;
  int line = 0, bad = 0;
  for (std::string l; std::getline(in, l);) {
    ++line;
    try {
      cli.command(l);
    } catch (const std::exception& e) {
      std::cerr << "qecga_cli: line " << line << ": " << e.what() << "\n";
      ++bad;
    }
  }
  return bad ? 1 : 0;
}
