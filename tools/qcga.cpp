// qcga -- the elliptic CGA meaning-capsule engine from the command line: a script of commands (a file, or stdin),
// each line one command. Names are only how a script refers to capsules; inside, everything is keys, points, caps
// and versors.
//
//   capsule NAME DOMAIN ENTITY [rho R] [phase PHI] [owner A]   a capsule at key [DOMAIN | 0 | ENTITY]
//   fact S PRED O [not]                                        s PRED o as a rotor (not: polarity pi)
//   induce NAME MEMBER...                                      a parent cap over the phase-coherent members
//   deduce START PRED... [include NAME] [exclude NAME]         a micro-program run by the actors
//   abduce OBSERVED PRED...                                    the same, back
//   interfere A B                                              the two capsules' amplitudes, as far as they overlap
//   capacity N                                                 fuse the most similar capsules down to N
//   threads N                                                  the actors' threads (the run is the same for any N)
//   trace                                                      the steps since the last `trace`, each line
//   digest                                                     the whole run's fingerprint
//
//   qcga [SCRIPT]
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "qcga/actors.hpp"

using namespace qcga;

namespace {

struct Cli {
  Store store;
  unsigned threads = 1;
  std::map<std::string, std::uint64_t> ids;
  std::map<std::uint64_t, std::string> names;
  std::map<std::string, std::uint16_t> preds;
  std::size_t shown = 0;

  std::uint64_t idOf(const std::string& n) {
    const auto it = ids.find(n);
    if (it == ids.end()) throw std::runtime_error("no capsule named " + n);
    return it->second;
  }
  std::string nameOf(std::uint64_t id) const {
    const auto it = names.find(id);
    return it == names.end() ? hex(id) : it->second;
  }
  std::uint16_t predOf(const std::string& p) {
    return preds.emplace(p, std::uint16_t(preds.size() + 1)).first->second;
  }
  std::string said(std::string line) const {   // keys in a trace line said by name
    for (const auto& [id, n] : names)
      for (std::size_t at; (at = line.find(hex(id))) != std::string::npos;) line.replace(at, 16, n);
    for (const auto& [n, p] : preds)
      for (std::size_t at; (at = line.find("p" + std::to_string(p) + "-")) != std::string::npos;) line.replace(at, 1 + std::to_string(p).size(), n);
    return line;
  }

  void answers(const std::vector<Answer>& got) {
    if (got.empty()) std::cout << "  (nothing)\n";
    for (const Answer& a : got) {
      std::cout << "  " << nameOf(a.capsule) << "  |a| " << num(std::abs(a.a)) << "  phase " << num(std::arg(a.a)) << "  via";
      for (std::size_t i = 1; i < a.path.size(); ++i) std::cout << (i > 1 ? "; " : " ") << said(a.path[i]);
      std::cout << "\n";
    }
  }

  void command(const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    if (!(in >> cmd) || cmd[0] == '#') return;
    std::vector<std::string> w;
    for (std::string t; in >> t;) w.push_back(t);
    if (cmd == "capsule") {
      if (w.size() < 3) throw std::runtime_error("capsule NAME DOMAIN ENTITY [rho R] [phase PHI] [owner A]");
      double rho = 0.05, phase = 0;
      std::uint32_t owner = 0;
      for (std::size_t i = 3; i + 1 < w.size(); i += 2) {
        if (w[i] == "rho") rho = std::stod(w[i + 1]);
        else if (w[i] == "phase") phase = w[i + 1] == "pi" ? kPi : std::stod(w[i + 1]);
        else if (w[i] == "owner") owner = std::uint32_t(std::stoul(w[i + 1]));
      }
      const std::uint64_t id = field::pack(std::uint16_t(std::stoul(w[1])), 0, std::uint32_t(std::stoul(w[2])));
      store.put(Capsule::at(id, rho, phase, 1, owner ? owner : std::uint32_t(id % 7)));
      ids[w[0]] = id, names[id] = w[0];
      std::cout << w[0] << " = " << hex(id) << "\n";
    } else if (cmd == "fact") {
      if (w.size() < 3) throw std::runtime_error("fact S PRED O [not]");
      store.fact({idOf(w[0]), predOf(w[1]), idOf(w[2]), w.size() > 3 && w[3] == "not" ? kPi : 0.0, 1});
    } else if (cmd == "induce") {
      std::vector<std::uint64_t> members;
      for (std::size_t i = 1; i < w.size(); ++i) members.push_back(idOf(w[i]));
      const std::uint64_t id = store.induce(members);
      if (!id) throw std::runtime_error("induce: fewer than two members cohere");
      ids[w[0]] = id, names[id] = w[0];
      std::cout << w[0] << " = " << hex(id) << "  radius " << num(store.get(id).rho) << "\n";
    } else if (cmd == "deduce" || cmd == "abduce") {
      if (w.size() < 2) throw std::runtime_error(cmd + " START PRED...");
      Program p;
      for (std::size_t i = 1; i < w.size(); ++i) {
        if ((w[i] == "include" || w[i] == "exclude") && i + 1 < w.size()) {
          auto& spheres = w[i] == "include" ? p.include : p.exclude;
          p.code.push_back({w[i] == "include" ? Op::Include : Op::Exclude, std::uint32_t(spheres.size())});
          spheres.push_back(store.get(idOf(w[++i])).S());
        } else p.code.push_back({cmd == "deduce" ? Op::Deduce : Op::Abduce, predOf(w[i])});
      }
      p.code.push_back({Op::Collect, 0});
      std::cout << cmd << " from " << w[0] << ":\n";
      answers(Runtime(store, threads).run(p, {idOf(w[0])}));
    } else if (cmd == "interfere") {
      const Capsule &a = store.get(idOf(w.at(0))), &b = store.get(idOf(w.at(1)));
      std::cout << "  overlap " << num(overlapFraction(a, b)) << "  sum " << amp(interference(a, b)) << "  tension " << num(tension(a, b))
                << (attenuates(a, b) ? "  attenuated" : "") << "\n";
    } else if (cmd == "capacity") {
      store.capacity = std::stoul(w.at(0));
      store.fuse();
      std::cout << "  " << store.capsules().size() << " capsules held\n";
    } else if (cmd == "threads") {
      threads = unsigned(std::stoul(w.at(0)));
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
    if (!file) return std::cerr << "qcga: cannot read " << argv[1] << "\n", 2;
  }
  std::istream& in = argc > 1 ? static_cast<std::istream&>(file) : std::cin;
  int line = 0, bad = 0;
  for (std::string l; std::getline(in, l);) {
    ++line;
    try {
      cli.command(l);
    } catch (const std::exception& e) {
      std::cerr << "qcga: line " << line << ": " << e.what() << "\n";
      ++bad;
    }
  }
  return bad ? 1 : 0;
}
