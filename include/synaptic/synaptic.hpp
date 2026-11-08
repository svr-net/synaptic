// synaptic -- an elliptic CGA programming language: meaning is the memory, reasoning is the program.
//
// The memory is the network of svr-net/compute (network_cga.hpp): concepts are points of the elliptic conformal model,
// each with its cap -- a hypersphere neuron -- and operators are parts, each kSpheres spheres to reflect in. A
// statement compiles to a program of compute's machine (program_cga.hpp) or to a fact:
//
//   a fact     s v o        a write: the equation "s, turned by v, lies in o's cap", learned (both ways) by the
//                           network's fused kernels before the next read
//   a query    s v ?        Load s, Turn by v, Ask: the caps the point lies in, deepest first
//              ? v o        Load o, Turn by v's inverse, Ask
//   a test     s v o?       Load s, Turn by v, Test o -- and by v's denial: yes, no, or unknown
//   a concept  (s v ?)      the query run first, its answer snapped to: fed on as a concept
//   a definition  n := v.w  a new operator, the composition (v turns first): read through the concept between the
//                           two (the cap v lands deepest in); a fact said through it teaches both
//   sampled    s v ?~       the Monte Carlo simulator: Load s, Sample, Turn by v, Ask -- on draws from s's cap until
//              s v o?~      the shares settle: the share of draws each answer leads, the share that lands inside o
//   reasoning  s ?? o       the reasoning engine: the chains of operators that take s to o through the memory's
//                           concepts -- the shortest there are, found breadth first, each verb either way -- ranked
//                           by the simulator (the share of s's cap that lands inside o)
//              n := s ?? o  ... and the best chain defined as a new operator: the engine grows its own operators
//   compiling  a definition is compiled into an operator of its own -- a part, learned from the composition of the
//              facts the memory holds (penicillin kill bacteria, bacteria cause infection: penicillin cure infection),
//              again at every learning, as the memory grows. A read goes through the definition's terms first (exact
//              where the memory holds the way); where they find nothing, through its compiled operator -- the one
//              turn that generalizes past the facts it was learned from. The reasoning engine takes it as one step.
//
// The machine's kernels -- run, simulate, learn -- are the backend's, given to the interpreter (synaptic/backend.hpp:
// the CPU's fused kernels, the widest the CPU has; or the GPU's, compute's simulated QPU). The memory's space grows as learning needs: 2^n = exp(n ln 2)
// dimensions, n qubits learned -- a qubit more tried once learning stops short of knowing the facts, kept while it
// helps (compute's learnGrowing); the machine compiled for every space, the memory running in its own.
//
// The work is orchestrated by virtual actors (synaptic/actors.hpp), in parallel, asynchronously, with no lock: a
// program's writes are taken in order, on the program's own thread; the reads between two writes -- queries, tests,
// reasoning -- each on an actor's turn, all at once, their answers said in the order they stand; and the reasoning
// engine's search sends each concept it reaches to that concept's own actor, every concept of a level at once. A read
// only reads the memory, and the memory is settled (learned, and given to the backend) before the reads go out.
//
// The language grows itself: a name a write uses for the first time is a new concept or operator, a definition a new
// operator, and every write what it learns. A name a read uses that the memory does not hold is read as the name
// nearest it in the network's space, when it lies inside that name's cell (compute::network::Lexicon).
//
// What the memory keeps -- its image -- is names, caps, operators, the facts (each once, as indices) and the
// definitions: meaning only, no text of any source, no count of anything.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "synaptic/actors.hpp"
#include "synaptic/backend.hpp"
#include "synaptic/syntax.hpp"

namespace synaptic {

namespace net = compute::network;
namespace prog = compute::program;

inline constexpr std::size_t kSteps = 20000000;   // the facts a write's learning takes at most (each both ways)
// The step a new fact is learned from, beside the memory it joins: kStep / e^2 (on 2,000 facts, kStep itself unlearns
// most of the memory, kStep / e^4 learns nothing new; kStep / e^2 learns every new fact and keeps the rest).
inline constexpr float kFreshReach = -2.0f;

using Turns = std::vector<Turn>;
inline Turns inverse(Turns t) {
  std::reverse(t.begin(), t.end());
  for (Turn& x : t) x.back = !x.back;
  return t;
}
// An operator compiled: its terms' turns, term by term -- a read goes through the concept between two terms (the cap
// the point lies deepest in, snapped to); a write learns the turns all at once.
using Chain = std::vector<Turns>;
inline Chain inverse(Chain c) {
  std::reverse(c.begin(), c.end());
  for (Turns& t : c) t = inverse(std::move(t));
  return c;
}
inline Turns flat(const Chain& c) {
  Turns out;
  for (const Turns& t : c) out.insert(out.end(), t.begin(), t.end());
  return out;
}
class Interpreter {
 public:
  explicit Interpreter(std::uint64_t seed = 1, std::shared_ptr<Backend> b = backend(), std::shared_ptr<actors::Runtime> rt = nullptr)
      : backend_(std::move(b)), rt_(rt ? std::move(rt) : std::make_shared<actors::Runtime>()), rng_(seed), seed_(seed) {}
  const actors::Runtime& actors() const { return *rt_; }
  const Backend& machine() const { return *backend_; }

  // Runs a program: its writes learned, its reads answered -- a line for each read, in order.
  // The writes in order, on this thread; the reads between two writes on the actors, at once -- said in order.
  std::vector<std::string> run(std::string_view text) {
    const std::vector<Statement> program = read(text);
    std::vector<std::string> out;
    std::vector<actors::Future<std::string>> reading;   // the reads under way, in the order they stand
    auto settle = [&] {
      for (auto& r : reading)
        if (std::string said = r.get(); !said.empty()) out.push_back(std::move(said));
      reading.clear();
    };
    const std::size_t readers = 2 * (rt_->workers() + 1);
    for (std::size_t i = 0; i < program.size(); ++i) {
      const Statement& s = program[i];
      if (s.kind == Statement::Query || s.kind == Statement::Test || s.kind == Statement::Reason) {
        learnNow(), lexicons();   // the memory settled before the reads go out: they only read it
        reading.push_back(rt_->ask<Reading>(i % readers, [this, &s](Reading&) { return answer(s); }));
      } else {
        settle();   // a write waits for the reads before it
        if (std::string said = answer(s); !said.empty()) out.push_back(std::move(said));
      }
    }
    settle();
    return out;
  }
  // A program's reads as the machine's instructions, a line each (its writes and definitions as their turns).
  std::vector<std::string> compile(std::string_view text) {
    std::vector<std::string> out;
    for (const Statement& s : read(text)) {
      try {
        switch (s.kind) {
          case Statement::Define: out.push_back(define(s)); break;
          case Statement::Reason: out.push_back("reason " + concept_[conceptFound(s.subject.name)] + " ?? " + concept_[conceptFound(s.object.name)]); break;
          case Statement::Fact: out.push_back("write " + said(write(s))); break;
          case Statement::Learn: out.push_back("learn"); break;
          case Statement::Space: out.push_back("space"); break;
          default: learnNow(), out.push_back(said(readProgram(s)));   // as a run reads it: definitions compiled
        }
      } catch (const Unknown& u) {
        out.push_back("unknown: " + u.name);
      }
    }
    return out;
  }

  // The memory's image: kept to a file, read back from one.
  bool save(const std::string& path) {
    learnNow();
    std::ofstream o(path, std::ios::binary);
    auto u64 = [&](std::uint64_t v) { o.write(reinterpret_cast<const char*>(&v), 8); };
    auto str = [&](const std::string& s) { u64(s.size()), o.write(s.data(), std::streamsize(s.size())); };
    auto raw = [&](const auto* p, std::size_t n) { o.write(reinterpret_cast<const char*>(p), std::streamsize(n * sizeof *p)); };
    o.write(kMagic, 5), u64(std::uint64_t(net_.qubits));
    u64(concept_.size()), u64(part_.size()), u64(defs_.size()), u64(facts_.size()), u64(compiled_.size());
    for (const auto& n : concept_) str(n);
    for (const auto& n : part_) str(n);
    for (const auto& [n, c] : defs_) {
      str(n), u64(c.size());
      for (const Turns& t : c) u64(t.size()), raw(t.data(), t.size());
    }
    raw(facts_.data(), facts_.size());
    for (const auto& [n, p] : compiled_) str(n), u64(p);
    raw(net_.point.data(), net_.point.size()), raw(net_.radius.data(), net_.radius.size());
    raw(net_.mirror.data(), net_.mirror.size()), raw(net_.mirrorR.data(), net_.mirrorR.size());
    for (float v : {net_.sharp, net_.sharpPushed, net_.reach, net_.reachPushed, net_.reachWay}) raw(&v, 1);
    return bool(o);
  }
  bool load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    char magic[5] = {};
    if (!in.read(magic, 5) || std::string_view(magic, 5) != std::string_view(kMagic, 5)) return false;
    auto u64 = [&]() { std::uint64_t v = 0; in.read(reinterpret_cast<char*>(&v), 8); return v; };
    auto str = [&]() { std::string s(u64(), ' '); in.read(s.data(), std::streamsize(s.size())); return s; };
    auto raw = [&](auto* p, std::size_t n) { in.read(reinterpret_cast<char*>(p), std::streamsize(n * sizeof *p)); };
    const std::uint64_t Q = u64();
    if (Q < std::uint64_t(net::kQubits) || Q > std::uint64_t(net::kMaxQubits)) return false;   // no space this machine has
    const std::uint64_t C = u64(), P = u64(), D = u64(), F = u64(), K = u64();
    *this = Interpreter(seed_, backend_, rt_);
    for (std::uint64_t i = 0; i < C; ++i) conceptAt_.emplace(concept_.emplace_back(str()), std::uint32_t(i));
    for (std::uint64_t i = 0; i < P; ++i) partAt_.emplace(part_.emplace_back(str()), std::uint32_t(i));
    for (std::uint64_t i = 0; i < D; ++i) {
      std::string n = str();
      Chain c(u64());
      for (Turns& t : c) t.resize(u64()), raw(t.data(), t.size());
      defs_.emplace(std::move(n), std::move(c));
    }
    facts_.resize(F), raw(facts_.data(), F);
    for (std::uint64_t i = 0; i < K; ++i) {
      std::string n = str();
      compiled_.emplace(std::move(n), std::uint32_t(u64()));
    }
    net_.qubits = int(Q);
    const std::size_t dims = net_.dims();
    net_.point.resize(C * dims), net_.radius.resize(C), net_.mirror.resize(P * net::kSpheres * dims), net_.mirrorR.resize(P * net::kSpheres);
    raw(net_.point.data(), net_.point.size()), raw(net_.radius.data(), C);
    raw(net_.mirror.data(), net_.mirror.size()), raw(net_.mirrorR.data(), net_.mirrorR.size());
    for (float* v : {&net_.sharp, &net_.sharpPushed, &net_.reach, &net_.reachPushed, &net_.reachWay}) raw(v, 1);
    net::signsFromPoints(net_);
    for (const Fact& f : facts_) seen_.insert(key(f));
    return bool(in);
  }

  std::size_t concepts() const { return concept_.size(); }
  int qubits() const { return net_.qubits; }   // the memory's space: 2^qubits dimensions, grown as learning needs
  bool compiled(const std::string& definition) const { return compiled_.count(definition) > 0; }
  std::size_t operators() const { return part_.size(); }
  std::size_t facts() const { return facts_.size(); }

 private:
  static constexpr char kMagic[6] = "SYNI2";
  struct Unknown {
    std::string name;
  };
  // the actors the work runs on: a read of a program (keyed by its place, spread over the cores), a concept the
  // reasoning engine reaches (keyed by the concept)
  struct Reading {
    explicit Reading(std::uint64_t) {}
  };
  struct Expanding {
    explicit Expanding(std::uint64_t) {}
  };
  std::shared_ptr<Backend> backend_;
  std::shared_ptr<actors::Runtime> rt_;
  net::State net_;
  std::vector<std::string> concept_, part_;
  std::unordered_map<std::string, std::uint32_t> conceptAt_, partAt_;
  std::unordered_map<std::string, Chain> defs_;              // the definitions, as written or found
  std::unordered_map<std::string, std::uint32_t> compiled_;  // ... those compiled: the part each is learned as
  std::vector<Fact> facts_;
  std::vector<Fact> fresh_;                // the facts written since the last learning (learned until known)
  std::unordered_set<std::string> seen_;   // each fact once
  bool learned_ = true;
  bool settled_ = false;   // the backend given the memory as it is
  std::mt19937_64 rng_;
  std::uint64_t seed_;
  // names as points, for the reads: a word the memory does not hold read as the name nearest it, inside its cell
  mutable net::Lexicon concepts_, verbs_;
  mutable std::vector<std::string> verbNames_;
  mutable bool lexicons_ = false;

  std::string answer(const Statement& s) {
    try {
      return statement(s);
    } catch (const Unknown& u) {
      return "unknown: " + u.name;
    }
  }
  static std::string key(const Fact& f) {   // its fields, not its bytes (a struct's padding is no part of it)
    std::string k = std::to_string(f.s) + ' ' + std::to_string(f.o);
    for (int t = 0; t < f.n; ++t) k += ' ' + std::to_string(f.turn[t].part) + (f.turn[t].back ? "^" : "");
    return k;
  }

  // ---- names: made by writes, found by reads
  std::uint32_t conceptMade(const std::string& n) {
    if (auto it = conceptAt_.find(n); it != conceptAt_.end()) return it->second;
    net::addConcept(net_, rng_);
    conceptAt_.emplace(n, std::uint32_t(concept_.size())), concept_.push_back(n), lexicons_ = false, settled_ = false;
    return std::uint32_t(concept_.size() - 1);
  }
  std::uint32_t partMade(const std::string& n) {
    if (auto it = partAt_.find(n); it != partAt_.end()) return it->second;
    const std::uint32_t at = n[0] == '!' || n[0] == '@' ? net::addRole(net_, n, rng_) : net::addPart(net_, rng_);
    partAt_.emplace(n, at), part_.push_back(n), lexicons_ = false, settled_ = false;
    return at;
  }
  void lexicons() const {
    if (lexicons_) return;
    verbNames_.clear();
    for (const auto& n : part_)
      if (n[0] != '!' && n[0] != '@') verbNames_.push_back(n);
    concepts_.build(concept_), verbs_.build(verbNames_), lexicons_ = true;
  }
  std::uint32_t conceptFound(const std::string& n) const {
    if (auto it = conceptAt_.find(n); it != conceptAt_.end()) return it->second;
    lexicons();
    const std::uint32_t i = concept_.empty() ? net::kNone : concepts_.find(n);
    if (i == net::kNone) throw Unknown{n};
    return i;
  }
  std::uint32_t partFound(const std::string& n) const {
    if (auto it = partAt_.find(n); it != partAt_.end()) return it->second;
    if (n[0] != '!' && n[0] != '@') {   // a role is its name; a verb or a modifier, the name nearest it
      lexicons();
      const std::uint32_t i = verbNames_.empty() ? net::kNone : verbs_.find(n);
      if (i != net::kNone) return partAt_.at(verbNames_[i]);
    }
    throw Unknown{n};
  }

  // ---- compiling: operators into turns, statements into facts and programs
  // An operator's terms -- a definition's through its own terms, or (`compiled`) as its compiled operator's one turn.
  template <class Part>
  Chain chain(const Operator& op, Part part, bool compiled = false) const {
    Chain out;
    for (const Term& t : op.terms) {
      Chain x;
      if (t.inner) x = chain(*t.inner, part, compiled);
      else if (auto d = defs_.find(t.verb); d != defs_.end() && !t.denied && t.role.empty()) {
        const auto c = compiled ? compiled_.find(t.verb) : compiled_.end();
        x = c == compiled_.end() ? d->second : Chain{{{c->second}}};
      }
      else {   // a verb: its lemma's part, the denial's, its role's -- one term
        Turns v = {{part(t.verb)}};
        if (t.denied) v.push_back({part("!")});
        if (!t.role.empty()) v.push_back({part("@" + t.role)});
        x.push_back(std::move(v));
      }
      if (t.inverse) x = inverse(std::move(x));
      out.insert(out.end(), x.begin(), x.end());
    }
    return out;
  }
  Chain readChain(const Operator& op, bool compiled = false) const {
    return chain(op, [&](const std::string& n) { return partFound(n); }, compiled);
  }
  Turns modTurns(const Concept& c, bool make) {
    Turns out;
    for (const auto& m : c.mods) out.push_back({make ? partMade("+" + m) : partFound("+" + m)});
    return out;
  }
  // A definition: the operator as written -- or the best chain reasoning finds between two concepts. Says what it is.
  std::string define(const Statement& s) {
    if (s.reasoned) {
      const auto found = reason(s);
      if (found.empty()) return s.name + ": no chain from " + s.subject.name + " to " + s.object.name;
      defs_[s.name] = found.front().chain;
    } else {
      defs_[s.name] = chain(s.op, [&](const std::string& n) { return partMade(n); });
    }
    learned_ = false;   // compiled at the next learning
    return s.name + " := " + said(defs_.at(s.name));
  }
  // A fact: the subject's modifiers, the operator, the object's modifiers undone.
  Fact write(const Statement& s) {
    Turns t = modTurns(s.subject, true);
    const Turns v = flat(chain(s.op, [&](const std::string& n) { return partMade(n); }));
    t.insert(t.end(), v.begin(), v.end());
    const Turns om = inverse(modTurns(s.object, true));
    t.insert(t.end(), om.begin(), om.end());
    if (t.size() > std::size_t(kTurns)) throw SyntaxError(s.line, "a fact composes " + std::to_string(kTurns) + " turns at most");
    Fact f;
    f.s = conceptMade(s.subject.name), f.o = conceptMade(s.object.name), f.n = std::uint8_t(t.size());
    std::copy(t.begin(), t.end(), f.turn);
    if (seen_.insert(key(f)).second) facts_.push_back(f), fresh_.push_back(f), learned_ = false;
    return f;
  }
  // The program that loads a concept: its cap and modifiers' turns -- or its query run, snapped to its answer; a draw
  // from the cap (Sample) when `sampled`.
  prog::Program loads(const Concept& c, bool sampled = false, bool compiled = false) {
    prog::Program p;
    if (c.query) {
      p = readProgram(*c.query, compiled);
      p.push_back({prog::Op::Snap});
      if (sampled) p.push_back({prog::Op::Sample});
      return p;
    }
    p.push_back({prog::Op::Load, conceptFound(c.name)});
    if (sampled) p.push_back({prog::Op::Sample});
    for (const Turn& t : modTurns(c, false)) p.push_back({prog::Op::Turn, t.part, t.back});
    return p;
  }
  static void append(prog::Program& p, const Turns& t) {
    for (const Turn& x : t) p.push_back({prog::Op::Turn, x.part, x.back});
  }
  static void append(prog::Program& p, const Chain& c) {   // through the concept between two terms
    for (std::size_t i = 0; i < c.size(); ++i) {
      if (i) p.push_back({prog::Op::Ask}), p.push_back({prog::Op::Snap});
      append(p, c[i]);
    }
  }
  // A query or a test's program (a test's by the operator as written) -- definitions through their terms, or
  // (`compiled`) as their compiled operators.
  prog::Program readProgram(const Statement& s, bool compiled = false) {
    if (s.kind == Statement::Query && s.askSubject) {   // ? v o: the object, its modifiers, the operator undone
      prog::Program p = loads(s.object, s.sampled, compiled);
      append(p, inverse(readChain(s.op, compiled)));
      p.push_back({prog::Op::Ask});
      return p;
    }
    prog::Program p = loads(s.subject, s.sampled, compiled);
    append(p, readChain(s.op, compiled));
    if (s.kind == Statement::Query) {
      p.push_back({prog::Op::Ask});
      return p;
    }
    append(p, inverse(modTurns(s.object, false)));
    p.push_back({prog::Op::Test, conceptFound(s.object.name)});
    return p;
  }

  // ---- running
  prog::Run runs(const prog::Program& p) {
    learnNow();
    return backend_->run(net_, p);
  }
  prog::Estimate simulates(const prog::Program& p) {
    learnNow();
    return backend_->simulate(net_, p, seed_);
  }
  // The memory settled before reads: the facts written since learned, and the backend given the memory as it is.
  void learnNow() {
    if (!learned_ && !facts_.empty()) {
      compileDefinitions();
      const bool first = net_.reachPushed == 0;   // the memory never learned: its whole learning starts from a step's first length
      backend_->learn(net_, facts_, kSteps, seed_);
      if (!first) learnFresh();
      learned_ = true, settled_ = false;
    }
    fresh_.clear();
    if (!settled_) backend_->settled(net_), settled_ = true;
  }
  // The facts written since the last learning, learned until they are known. The whole memory's learning cannot be
  // relied on for them: it checks itself on a sample of kCheck facts (in a memory larger than that, a fact just
  // written is seldom in it), and its step's length, learned and kept with the memory, has shrunk as far as the
  // memory's first learning took it (exp(reach), down from kStep), so a pass hardly moves anything. So each new fact
  // the memory does not know yet is learned here: kCheck / 2 of them at a time, beside as many of the rest (drawn
  // evenly, so what is known stays known) -- a set small enough that learning checks every fact of it -- from a
  // step of its own (kFreshReach), in the space as it is; the memory's own step then as it was.
  void learnFresh() {
    std::vector<std::uint8_t> knownBoth(fresh_.size());   // each new fact, both ways, as learning tells it known
    compute::lanes(fresh_.size(), [&](std::size_t i) {
      std::uint32_t m[net::kMirrors];
      const Fact& f = fresh_[i];
      const double there = net::loss(net_, f.s, m, spheresOf(f, false, m), f.o), back = net::loss(net_, f.o, m, spheresOf(f, true, m), f.s);
      knownBoth[i] = there > -std::log(2.0) && back > -std::log(2.0);
    });
    std::vector<Fact> unknown;
    for (std::size_t i = 0; i < fresh_.size(); ++i)
      if (!knownBoth[i]) unknown.push_back(fresh_[i]);
    const std::size_t half = net::kCheck / 2;
    for (std::size_t from = 0; from < unknown.size(); from += half) {
      std::vector<Fact> mix(unknown.begin() + std::ptrdiff_t(from), unknown.begin() + std::ptrdiff_t(std::min(unknown.size(), from + half)));
      const std::size_t rest = std::min(facts_.size(), net::kCheck - mix.size());
      for (std::size_t k = 0; k < rest; ++k) mix.push_back(facts_[k * facts_.size() / rest]);
      const net::State was = net_;
      net_.reach = net::State{}.reach + kFreshReach, net_.reachPushed = 0, net_.reachWay = net::State{}.reachWay;
      backend_->learn(net_, mix, kSteps, seed_ + from + 1, net_.qubits);
      net_.reach = was.reach, net_.reachPushed = was.reachPushed, net_.reachWay = was.reachWay;
    }
  }
  // Each definition compiled into an operator of its own: the facts its terms compose (the subject of the first's,
  // through each term's object, to the last's), each a fact of the definition's own part -- written once, learned with
  // the rest. A definition no facts compose into stays read through its terms.
  void compileDefinitions() {
    std::vector<std::string> names;
    for (const auto& [n, c] : defs_) names.push_back(n);
    std::sort(names.begin(), names.end());   // in one order, run to run
    for (const std::string& n : names) {
      const Chain& c = defs_.at(n);
      auto pairs = [&](const Turns& t) {   // the facts a term says: (subject, object), either way it is said
        std::vector<std::pair<std::uint32_t, std::uint32_t>> out;
        const Turns back = inverse(t);
        for (const Fact& f : facts_) {
          const Turns ft(f.turn, f.turn + f.n);
          auto same = [&](const Turns& a) {
            return a.size() == ft.size() && std::equal(a.begin(), a.end(), ft.begin(), [](const Turn& x, const Turn& y) { return x.part == y.part && x.back == y.back; });
          };
          if (same(t)) out.push_back({f.s, f.o});
          else if (same(back)) out.push_back({f.o, f.s});
        }
        return out;
      };
      std::vector<std::pair<std::uint32_t, std::uint32_t>> through = pairs(c.front());
      for (std::size_t k = 1; k < c.size() && !through.empty(); ++k) {
        std::unordered_multimap<std::uint32_t, std::uint32_t> step;
        for (const auto& [a, b] : pairs(c[k])) step.emplace(a, b);
        std::vector<std::pair<std::uint32_t, std::uint32_t>> next;
        for (const auto& [x, z] : through) {
          const auto [lo, hi] = step.equal_range(z);
          for (auto it = lo; it != hi; ++it) next.push_back({x, it->second});
        }
        std::sort(next.begin(), next.end()), next.erase(std::unique(next.begin(), next.end()), next.end());
        through = std::move(next);
      }
      through.erase(std::remove_if(through.begin(), through.end(), [](const auto& p) { return p.first == p.second; }), through.end());
      if (through.empty()) continue;
      const std::uint32_t part = compiled_.count(n) ? compiled_.at(n) : partMade(n);
      compiled_[n] = part;
      for (const auto& [x, y] : through) {
        Fact f;
        f.s = x, f.o = y, f.n = 1, f.turn[0] = {part, false};
        if (seen_.insert(key(f)).second) facts_.push_back(f), fresh_.push_back(f);
      }
    }
  }

  // ---- the reasoning engine: the chains of operators from one concept to another, through the memory's concepts --
  // breadth first, each concept reached once, each verb either way, a step to the cap the turned point lies deepest in;
  // the shortest chains there are (as long as kTurns at most), ranked by the share of s's cap the simulator finds
  // lands inside o.
  struct Found {
    Chain chain;
    float depth = 1;    // how deep each step lands, the product: the chain's own confidence from s's centre
    float inside = 0;   // the share of s's cap the simulator finds lands inside o
    std::size_t draws = 0;
  };
  std::vector<Found> reason(const Statement& s) {
    learnNow();
    const std::uint32_t from = conceptFound(s.subject.name), to = conceptFound(s.object.name);
    Turns ops;
    for (std::uint32_t p = 0; p < part_.size(); ++p)
      if (part_[p][0] != '!' && part_[p][0] != '@' && part_[p][0] != '+') ops.push_back({p, false}), ops.push_back({p, true});
    struct Path {
      std::uint32_t at;
      Chain chain;
      float depth = 1;
    };
    std::vector<Path> frontier = {{from, {}}};
    std::unordered_set<std::uint32_t> reached = {from};
    std::vector<Path> chains;
    struct Step {
      std::uint32_t to = net::kNone;   // the cap the turned point lies deepest in (none: inside none)
      float depth = 0;
    };
    for (int depth = 0; depth < kTurns && chains.empty() && !frontier.empty(); ++depth) {
      // each concept of the level on its own actor, all at once: each verb, either way, from it
      std::vector<actors::Future<std::vector<Step>>> expanded;
      for (const Path& at : frontier)
        expanded.push_back(rt_->ask<Expanding>(at.at, [this, &ops, from = at.at](Expanding&) {
          std::vector<Step> steps(ops.size());
          for (std::size_t k = 0; k < ops.size(); ++k) {
            const prog::Run r = runs({{prog::Op::Load, from}, {prog::Op::Turn, ops[k].part, ops[k].back}, {prog::Op::Ask}});
            if (r.ok) steps[k] = {r.ranked.front().second, r.ranked.front().first};
          }
          return steps;
        }));
      std::unordered_map<std::uint32_t, Path> next;   // each concept this level reaches first: by its deepest step
      for (std::size_t f = 0; f < frontier.size(); ++f) {
        const Path& at = frontier[f];
        const std::vector<Step> steps = expanded[f].get();
        for (std::size_t k = 0; k < ops.size(); ++k) {
          const Turn& op = ops[k];
          if (steps[k].to == net::kNone) continue;
          const std::uint32_t c = steps[k].to;
          Path step{c, at.chain, at.depth * steps[k].depth};
          step.chain.push_back({op});
          if (c == to) chains.push_back(std::move(step));
          else if (!reached.count(c)) {
            auto it = next.find(c);
            if (it == next.end()) next.emplace(c, std::move(step));
            else if (step.depth > it->second.depth) it->second = std::move(step);
          }
        }
      }
      // the beam: of the concepts the level reached, the deepest -- as many as the operators a concept is tried by
      frontier.clear();
      for (auto& [c, p] : next) reached.insert(c), frontier.push_back(std::move(p));
      std::sort(frontier.begin(), frontier.end(), [](const Path& a, const Path& b) { return a.depth > b.depth || (a.depth == b.depth && a.at < b.at); });
      if (frontier.size() > ops.size()) frontier.resize(ops.size());
      std::sort(frontier.begin(), frontier.end(), [](const Path& a, const Path& b) { return a.at < b.at; });   // in one order, run to run
    }
    std::vector<Found> found;
    for (Path& c : chains) {
      prog::Program p = loads(s.subject, true);
      append(p, c.chain);
      append(p, inverse(modTurns(s.object, false)));
      p.push_back({prog::Op::Test, to});
      const prog::Estimate e = simulates(p);
      found.push_back({std::move(c.chain), c.depth, e.inside, e.draws});
    }
    // the deepest chain first: its steps' depths, then the share of s's cap it takes inside o
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
      return a.depth * a.inside > b.depth * b.inside || (a.depth * a.inside == b.depth * b.inside && a.depth > b.depth);
    });
    return found;
  }
  static std::string share(float v) {
    char d[16];
    std::snprintf(d, sizeof d, "%.2f", double(v));
    return d;
  }
  std::string statement(const Statement& s) {
    switch (s.kind) {
      case Statement::Define: {
        const std::string said = define(s);
        return s.reasoned ? said : std::string();   // what reasoning grew is said
      }
      case Statement::Reason: {
        const auto found = reason(s);
        if (found.empty()) return "no chain";
        std::string out;
        for (std::size_t i = 0; i < found.size() && i < 3; ++i)
          out += (i ? "; " : "") + said(found[i].chain) + " (depth " + share(found[i].depth) + ", " + share(found[i].inside) + " inside, " +
                 std::to_string(found[i].draws) + " draws)";
        return out;
      }
      case Statement::Fact: write(s); return {};
      case Statement::Learn: learnNow(); return {};
      case Statement::Space: learnNow(); return std::to_string(net_.qubits) + " qubits, " + std::to_string(net_.dims()) + " dimensions";
      case Statement::Query: {
        if (s.sampled) {
          const prog::Estimate e = simulates(readProgram(s));
          if (e.share.empty()) return "nothing on that";
          std::string out;
          for (std::size_t i = 0; i < e.share.size() && i < 3; ++i) out += (i ? ", " : "") + concept_[e.share[i].second] + " " + share(e.share[i].first);
          return out + " (" + std::to_string(e.draws) + " draws)";
        }
        prog::Run r = runs(readProgram(s));
        if (!r.ok && !compiled_.empty()) r = runs(readProgram(s, true));   // where the terms find nothing: compiled
        if (!r.ok) return "nothing on that";
        std::string out;
        for (std::size_t i = 0; i < r.ranked.size() && i < 3 && r.ranked[i].first > 0; ++i) {
          char d[16];
          std::snprintf(d, sizeof d, " (%.2f)", double(r.ranked[i].first));
          out += (i ? ", " : "") + concept_[r.ranked[i].second] + d;
        }
        return out;
      }
      case Statement::Test: {
        if (s.sampled) {
          const prog::Estimate e = simulates(readProgram(s));
          return share(e.inside) + " inside (" + std::to_string(e.draws) + " draws)";
        }
        float depth[2] = {-1, -1};
        const prog::Run yes = runs(readProgram(s));
        if (yes.ok) depth[0] = yes.depth;
        if (depth[0] <= 0 && !compiled_.empty())   // where the terms find nothing: compiled
          if (const prog::Run c = runs(readProgram(s, true)); c.ok) depth[0] = std::max(depth[0], c.depth);
        // the denial: a test of one verb, said not so
        if (s.op.terms.size() == 1 && !s.op.terms[0].inner && !s.op.terms[0].denied && !defs_.count(s.op.terms[0].verb) &&
            partAt_.count("!")) {
          Statement no = s;
          no.op.terms[0].denied = true;
          const prog::Run r = runs(readProgram(no));
          if (r.ok) depth[1] = r.depth;
        }
        if (depth[0] <= 0 && depth[1] <= 0) return "unknown";
        return depth[0] >= depth[1] ? "yes" : "no";
      }
    }
    return {};
  }
  // ---- what a program says: its instructions by name
  std::string said(const Turns& t) const {
    std::string out;
    for (const Turn& x : t) out += (out.empty() ? "" : " ") + part_[x.part] + (x.back ? "^" : "");
    return out;
  }
  std::string said(const Chain& c) const {
    std::string out;
    for (const Turns& t : c) out += (out.empty() ? "" : " . ") + said(t);
    return out;
  }
  std::string said(const Fact& f) const { return concept_[f.s] + " [" + said(Turns(f.turn, f.turn + f.n)) + "] " + concept_[f.o]; }
  std::string said(const prog::Program& p) const {
    std::string out;
    for (const prog::Instr& i : p) {
      if (!out.empty()) out += "; ";
      switch (i.op) {
        case prog::Op::Load: out += "Load " + concept_[i.at]; break;
        case prog::Op::Turn: out += "Turn " + part_[i.at] + (i.back ? "^" : ""); break;
        case prog::Op::Ask: out += "Ask"; break;
        case prog::Op::Snap: out += "Snap"; break;
        case prog::Op::Test: out += "Test " + concept_[i.at]; break;
        case prog::Op::Sample: out += "Sample"; break;
      }
    }
    return out;
  }
};

}  // namespace synaptic
