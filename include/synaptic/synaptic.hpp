// synaptic -- an elliptic CGA programming language: meaning is the memory, reasoning is the program.
//
// The memory is svr-net/compute's adaptive operator network (operators_cga.hpp): concepts are points of the elliptic
// conformal model (codewords), operators are parts -- each verb's rotations, learned from its facts, with the caps its
// facts land in. A statement compiles to a program of compute's machine (program_cga.hpp) or to a fact:
//
//   a fact     s v o        a write: the equation "s, turned by v, lies in o's cap", learned (both ways) when a read
//                           first turns through v
//   a query    s v ?        Load s, Turn by v, Ask: the caps the point lies in, deepest first
//              ? v o        Load o, Turn by v's inverse, Ask
//   a test     s v o?       Load s, Turn by v, Test o -- and by v's denial: yes, no, or unknown
//   a concept  (s v ?)      the query run first, its answer snapped to: fed on as a concept
//   a definition  n := v.w  a new operator, the composition (v turns first): read through the concept between the
//                           two (the cap v lands deepest in); a fact said through it teaches both
//   reasoning  s ?? o       the reasoning engine: the chains of operators that take s to o through the memory's
//                           concepts -- the shortest there are, found breadth first, each verb either way -- those
//                           that take s's whole cap inside o first
//              n := s ?? o  ... and the best chain defined as a new operator: the engine grows its own operators
//   compiling  a definition is compiled into an operator of its own -- a part, learned from the composition of the
//              facts the memory holds (penicillin kill bacteria, bacteria cause infection: penicillin cure infection),
//              again at every learning, as the memory grows. A read goes through the definition's terms first (exact
//              where the memory holds the way); where they find nothing, through its compiled operator -- the one
//              turn that generalizes past the facts it was learned from. The reasoning engine takes it as one step.
//
// The machine's kernels -- run, learn -- are the backend's, given to the interpreter (synaptic/backend.hpp: compute's
// adaptive operator network, its scans on an injectable device -- the CPU's fused kernels, or a GPU's). The memory's
// space is 2^n dimensions, n the fewest qubits whose code holds every concept with room.
//
// The work is orchestrated by virtual actors (synaptic/actors.hpp), in parallel, asynchronously, with no lock: a
// program's writes are taken in order, on the program's own thread; the reads between two writes -- queries, tests,
// reasoning -- each on an actor's turn, all at once, their answers said in the order they stand; and the reasoning
// engine's search spreads the concepts a level reaches over a few actors, all at once. A read
// only reads the memory, and the memory is settled (learned, and given to the backend) before the reads go out.
//
// The language grows itself: a name a write uses for the first time is a new concept or operator, a definition a new
// operator, and every write what it learns. A name a read uses that the memory does not hold is read as the name
// nearest it, when it lies inside that name's cell (Lexicon).
//
// What the memory keeps -- its image -- is names, operators, the facts (each once, as indices) and the definitions:
// meaning only, no text of any source, no count of anything. (A session holds only what its questions reached:
// knowledge.cpp.)
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <limits>
#include <fstream>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "parallel.hpp"
#include "synaptic/actors.hpp"
#include "synaptic/backend.hpp"
#include "synaptic/code.hpp"
#include "synaptic/syntax.hpp"

namespace synaptic {


// Names as points, for the reads: a word the memory does not hold is read as the name nearest it -- by their places
// on the names' torus (compute's identity: two words lie near as they share letters' pairs) -- when it lies within
// half the angle from that name to the name nearest it: inside its cell.
struct Lexicon {
  static constexpr int kDims = compute::identity::kDims;
  std::vector<float> point;
  std::size_t names = 0;
  // each name's nearest other name's inner product with it: worked out the first time a word reads as that name (a
  // fused scan of compute's), published to every thread (NaN: not yet)
  mutable std::vector<float> other_;
  std::unordered_map<std::string, std::uint32_t> at_;   // each name's place in `point`, as last built
  // The names' places: a name it had keeps its place (copied), only a new name's is worked out -- a memory read on a
  // concept at a time builds again often.
  void build(const std::vector<std::string>& of) {
    std::vector<float> was;
    was.swap(point);
    names = of.size(), point.assign(names * kDims, 0.0f);
    other_.assign(names, std::numeric_limits<float>::quiet_NaN());
    std::vector<std::uint32_t> from(names, kNone);
    for (std::size_t i = 0; i < names; ++i)
      if (const auto it = at_.find(of[i]); it != at_.end()) from[i] = it->second;
    compute::lanes(names, [&](std::size_t i) {
      if (from[i] != kNone) std::copy(&was[std::size_t(from[i]) * kDims], &was[std::size_t(from[i]) * kDims] + kDims, &point[i * kDims]);
      else compute::identity::place(of[i], &point[i * kDims]);
    });
    at_.clear(), at_.reserve(names);
    for (std::uint32_t i = 0; i < names; ++i) at_.emplace(of[i], i);
  }
  // The name `word` reads as (its place in `build`'s names), or kNone.
  std::uint32_t find(std::string_view word) const {
    if (!names) return kNone;
    float x[kDims] = {};
    compute::identity::place(word, x);
    std::vector<float> q(names);
    kern::inners(x, point.data(), names, kDims, q.data());
    const std::uint32_t at = std::uint32_t(std::max_element(q.begin(), q.end()) - q.begin());
    const float near = q[at];
    if (near >= 1.0f - kern::slack(kDims)) return at;   // the name itself
    float other = std::atomic_ref<float>(other_[at]).load(std::memory_order_relaxed);
    if (std::isnan(other)) {
      kern::inners(&point[std::size_t(at) * kDims], point.data(), names, kDims, q.data());
      other = -2;
      for (std::uint32_t i = 0; i < names; ++i)
        if (i != at) other = std::max(other, q[i]);
      std::atomic_ref<float>(other_[at]).store(other, std::memory_order_relaxed);
    }
    // within half the angle to it: cos(a / 2) = sqrt((1 + cos a) / 2)
    return other > -2 && near >= std::sqrt((1.0f + other) / 2) ? at : kNone;
  }
};

using capsule::Turns;

// The facts by what they say: a router on the grade of each fact's operator (how many turns it composes),
// and in each grade a skip list of the turns, in their order (part, then whether undone), each with the (subject,
// object) pairs said by it. A node's height is the trailing zeros of its turns' hash (FNV-1a): the same whatever order
// the facts come in, and no random draw. A lookup walks the grade's skip list from its top lane down: O(log n).
class FactIndex {
 public:
  using Pairs = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
  void add(const Turn* t, int n, std::uint32_t s, std::uint32_t o) { grade(n).insert(key(t, n)).push_back({s, o}); }
  const Pairs* find(const Turn* t, int n) const {
    return std::size_t(n) < grades_.size() ? grades_[std::size_t(n)].find(key(t, n)) : nullptr;
  }

 private:
  static constexpr int kLanes = 16;
  using Key = std::vector<std::uint64_t>;   // each turn: its part, shifted, and whether undone
  static Key key(const Turn* t, int n) {
    Key k(std::size_t(std::max(n, 0)));
    for (int i = 0; i < n; ++i) k[std::size_t(i)] = std::uint64_t(t[i].part) << 1 | (t[i].back ? 1u : 0u);
    return k;
  }
  struct Node {
    Key key;
    Pairs pairs;
    std::array<std::int32_t, kLanes> next;
  };
  struct Skip {
    std::vector<Node> nodes = {Node{{}, {}, filled()}};   // node 0: the head, before every key
    static std::array<std::int32_t, kLanes> filled() {
      std::array<std::int32_t, kLanes> a;
      a.fill(-1);
      return a;
    }
    static int heightOf(const Key& k) {
      std::uint64_t h = 1469598103934665603ull;
      for (const std::uint64_t x : k) h = (h ^ x) * 1099511628211ull;
      // the hash's high bits folded into its low ones: a product by an odd number leaves the lowest bits those of the
      // turn itself (a turn not undone is even, the basis odd: every such key had height 1, and the lanes were one list)
      h ^= h >> 32, h *= 0x9e3779b97f4a7c15ull, h ^= h >> 29;
      return 1 + std::min(kLanes - 1, std::countr_zero(h | (std::uint64_t(1) << 63)));
    }
    // the last node before `k` on each lane, from the top lane down
    std::array<std::int32_t, kLanes> before(const Key& k) const {
      std::array<std::int32_t, kLanes> at;
      std::int32_t x = 0;
      for (int lane = kLanes - 1; lane >= 0; --lane) {
        while (nodes[std::size_t(x)].next[std::size_t(lane)] >= 0 && nodes[std::size_t(nodes[std::size_t(x)].next[std::size_t(lane)])].key < k)
          x = nodes[std::size_t(x)].next[std::size_t(lane)];
        at[std::size_t(lane)] = x;
      }
      return at;
    }
    const Pairs* find(const Key& k) const {
      const std::int32_t n = nodes[std::size_t(before(k)[0])].next[0];
      return n >= 0 && nodes[std::size_t(n)].key == k ? &nodes[std::size_t(n)].pairs : nullptr;
    }
    Pairs& insert(Key k) {
      const std::array<std::int32_t, kLanes> at = before(k);
      const std::int32_t n = nodes[std::size_t(at[0])].next[0];
      if (n >= 0 && nodes[std::size_t(n)].key == k) return nodes[std::size_t(n)].pairs;
      const int h = heightOf(k);
      const std::int32_t made = std::int32_t(nodes.size());
      nodes.push_back(Node{std::move(k), {}, filled()});
      for (int lane = 0; lane < h; ++lane) {
        nodes[std::size_t(made)].next[std::size_t(lane)] = nodes[std::size_t(at[std::size_t(lane)])].next[std::size_t(lane)];
        nodes[std::size_t(at[std::size_t(lane)])].next[std::size_t(lane)] = made;
      }
      return nodes[std::size_t(made)].pairs;
    }
  };
  std::vector<Skip> grades_;   // the router: one skip list a grade
  Skip& grade(int n) {
    if (grades_.size() <= std::size_t(n)) grades_.resize(std::size_t(n) + 1);
    return grades_[std::size_t(n)];
  }
};
inline Turns inverse(Turns t) {
  std::reverse(t.begin(), t.end());
  for (Turn& x : t) x.back = !x.back;
  return t;
}
// An operator compiled: its terms' turns, term by term -- a read goes through the concept between two terms (the cap
// the point lies deepest in, snapped to); a write learns the turns all at once.
using capsule::Chain;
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
class Interpreter : private code::Host {
 public:
  explicit Interpreter(std::uint64_t seed = 1, std::shared_ptr<Backend> b = backend(), std::shared_ptr<actors::Runtime> rt = nullptr)
      : backend_(std::move(b)), rt_(rt ? std::move(rt) : std::make_shared<actors::Runtime>()), seed_(seed) {}
  const actors::Runtime& actors() const { return *rt_; }
  const Backend& machine() const { return *backend_; }

  // Runs a program: its writes learned, its reads answered -- a line for each read, in order.
  // The writes in order, on this thread; the reads between two writes on the actors, at once -- said in order.
  // The code layer's items (LANGUAGE.md) are taken in order, as writes are: the reads before one said first.
  std::vector<std::string> run(std::string_view text) {
    const std::vector<Statement> program = read(text, code_.bound());
    checked(program);   // a program too long to write changes nothing
    std::vector<std::string> out;
    std::vector<actors::Future<std::string>> reading;   // the reads under way, in the order they stand
    auto settle = [&] {
      for (auto& r : reading)
        if (std::string said = r.get(); !said.empty()) out.push_back(std::move(said));
      reading.clear();
    };
    const std::size_t readers = this->readers();
    for (std::size_t i = 0; i < program.size(); ++i) {
      const Statement& s = program[i];
      if (s.kind == Statement::Code) {
        settle();   // code waits for the reads before it, as a write does
        if (std::string said = item(s.code, false); !said.empty()) out.push_back(std::move(said));
        continue;
      }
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
  // What rule `r` of the program run reads words as: the statements its actions quote (code.hpp).
  std::vector<Statement> quoted(const std::string& r, const std::vector<std::string>& words) { return code_.quoted(r, words); }
  // ---- skills (the owner's: a skill a generic inference engine in elliptic CGA, the memory its input): an operator --
  // a definition, a fused one, or terms composed -- run on the memory's concepts. Each step turns every concept reached
  // so far by the step's term, and reaches every cap the turned point lands in at its centre (where a fact's rotation
  // sends its subject): a context branches as the facts do. Nothing of a run is kept.
  // A step of a program as elliptic CGA alone (what programs pass among themselves): the cap it starts from, the turns,
  // the cap the turned point lands at the centre of -- no name. Said in English only at the edge (factOf, the decoder).
  struct Reached {
    std::uint32_t from = 0;
    Turns turns;
    std::uint32_t to = 0;
  };
  std::vector<Reached> contextAt(const Operator& skill, std::uint32_t from) {
    std::vector<Reached> out;
    const Chain terms = unfolded(readChain(skill));
    std::vector<std::uint32_t> at = {from};
    std::set<std::pair<std::uint32_t, std::uint32_t>> seen;
    for (const Turns& t : terms) {
      std::vector<std::uint32_t> next;
      for (const std::uint32_t c : at)
        for (const std::uint32_t o : centred(c, t)) {
          if (!seen.insert({c, o}).second) continue;
          out.push_back({c, t, o});
          if (std::find(next.begin(), next.end(), o) == next.end()) next.push_back(o);
        }
      if (next.empty()) return {};   // the skill reaches nothing from here: no context
      at = std::move(next), seen.clear();
    }
    return out;
  }
  std::vector<Statement> context(const Operator& skill, const std::string& from) override {
    std::vector<Statement> out;
    try {
      learnNow(), lexicons();
      for (const Reached& r : contextAt(skill, conceptFound(from))) out.push_back(factOf(r.from, r.turns, r.to));
    } catch (const Unknown&) {
    }
    return out;
  }
  // The concepts a skill reaches something from: of those its first term turns (its facts' subjects, or objects where
  // it is turned back), each whose run reaches through every term.
  std::vector<std::string> domain(const Operator& skill) override {
    std::vector<std::string> out;
    try {
      learnNow(), lexicons();
      const Chain terms = unfolded(readChain(skill));
      if (terms.empty() || terms[0].empty()) return out;
      const Turn first = terms[0][0];
      std::set<std::uint32_t> from;
      for (const Fact& f : facts_)
        if (f.n > 0 && f.turn[0].part == first.part) from.insert(f.turn[0].back == first.back ? f.s : f.o);
      for (const std::uint32_t c : from)
        if (!context(skill, concept_[c]).empty()) out.push_back(concept_[c]);
      std::sort(out.begin(), out.end());
    } catch (const Unknown&) {
    }
    return out;
  }
  // The context at a concept: what each skill reaching something from it goes through, then what each operator of its
  // facts (forwards, and back) reaches from it -- every cap a turned point lands in at its centre. The facts as said,
  // each once, the skills' first.
  std::vector<Reached> aroundAt(std::uint32_t c, std::size_t enough = 0) {   // enough: steps after which no more are looked for (0: all)
    std::vector<Reached> out;
    std::set<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t, std::vector<std::pair<std::uint32_t, bool>>>> had;
    const auto add = [&](Reached r) {
      std::vector<std::pair<std::uint32_t, bool>> k;
      for (const Turn& t : r.turns) k.push_back({t.part, t.back});
      if (had.insert({r.from, r.to, 0, k}).second) out.push_back(std::move(r));
    };
    // the operators to turn the concept by: those of the facts it is an end of (forwards from a subject, back from an
    // object) -- which of them reach anything, and what, the turns decide
    std::set<std::pair<std::vector<std::pair<std::uint32_t, bool>>, bool>> ops;
    for (const Fact& f : facts_) {
      if (f.s != c && f.o != c) continue;
      std::vector<std::pair<std::uint32_t, bool>> k;
      for (int t = 0; t < f.n; ++t) k.push_back({f.turn[t].part, f.turn[t].back});
      // a fact's turns, its subject's modifiers among them ("plants+green use sunlight": +green, then use); none of
      // modifiers alone
      if (std::any_of(k.begin(), k.end(), [&](const auto& t) { return part_[t.first][0] != '+'; })) ops.insert({k, f.o == c});
    }
    std::set<std::uint32_t> first;   // the parts a skill from here may begin with: a fact's first that is no modifier
    for (const auto& [k, back] : ops)
      if (!back)
        for (const auto& t : k)
          if (part_[t.first][0] != '+') {
            first.insert(t.first);
            break;
          }
    std::vector<std::string> from;   // the skills that may begin here, in the order of their names
    for (const std::string& n : sortedKeys(defs_)) {
      const Chain& ch = defs_.at(n);
      if (!ch.empty() && !ch[0].empty() && first.count(ch[0][0].part)) from.push_back(n);
    }
    // Their steps read side by side, on the lanes, before they are followed (a read only reads the memory; the same
    // reads, each once, their answers taken in the same order below): level by level -- the steps a skill's next term
    // takes from where its terms so far arrive, as contextAt follows them -- until no skill asks a step not yet read.
    if (centredOnce_ && !enough) {
      std::vector<Chain> terms;
      for (const std::string& n : from) {
        Operator op;
        op.terms.push_back(Term{n});
        terms.push_back(unfolded(readChain(op)));
      }
      // (and the steps of the concept's own operators, forwards and back, read below: in the first batch)
      std::set<Step> own;
      for (const auto& [k, back] : ops) {
        Turns t;
        for (const auto& [part, b] : k) t.push_back({part, b != back});
        if (back) std::reverse(t.begin(), t.end());
        Step key{c, {}};
        for (const Turn& y : t) key.second.push_back({y.part, y.back});
        if (!centredOnce_->count(key)) own.insert(std::move(key));
      }
      for (bool firstBatch = true;; firstBatch = false) {
        std::set<Step> ask;
        if (firstBatch) ask = std::move(own);
        for (const Chain& ch : terms) {
          std::vector<std::uint32_t> at = {c};
          for (const Turns& t : ch) {
            std::vector<std::uint32_t> next;
            bool read = true;
            for (const std::uint32_t x : at) {
              Step k{x, {}};
              for (const Turn& y : t) k.second.push_back({y.part, y.back});
              const auto it = centredOnce_->find(k);
              if (it == centredOnce_->end()) ask.insert(std::move(k)), read = false;
              else
                for (const std::uint32_t o : it->second)
                  if (std::find(next.begin(), next.end(), o) == next.end()) next.push_back(o);
            }
            if (!read || next.empty()) break;
            at = std::move(next);
          }
        }
        if (ask.empty()) break;
        const std::vector<Step> steps(ask.begin(), ask.end());
        std::vector<std::vector<std::uint32_t>> got(steps.size());
        compute::lanes(steps.size(), [&](std::size_t i) {
          Turns t;
          for (const auto& [part, back] : steps[i].second) t.push_back({part, back});
          got[i] = centredRead(steps[i].first, t);
        });
        for (std::size_t i = 0; i < steps.size(); ++i) centredOnce_->emplace(steps[i], std::move(got[i]));
      }
    }
    for (const std::string& n : from) {
      if (enough && out.size() >= enough) return out;
      Operator op;
      op.terms.push_back(Term{n});
      for (Reached& r : contextAt(op, c)) add(std::move(r));
    }
    for (const auto& [k, back] : ops) {
      Turns t;
      for (const auto& [part, b] : k) t.push_back({part, b != back});
      if (back) std::reverse(t.begin(), t.end());
      if (enough && out.size() >= enough) return out;
      for (const std::uint32_t o : centred(c, t)) add({c, t, o});
    }
    return out;
  }
  std::vector<Statement> around(const std::string& name) {
    std::vector<Statement> out;
    try {
      learnNow(), lexicons();
      for (const Reached& r : aroundAt(conceptFound(name))) out.push_back(factOf(r.from, r.turns, r.to));
    } catch (const Unknown&) {
    }
    return out;
  }
  // The context at the concepts a question names, in elliptic CGA to the end: each concept's steps, by how near the
  // cap each reaches lies to the question's other concepts (how deep its point lies in theirs: the machine's Test),
  // nearest first -- then decoded once: each step a fact, said by the decoder. At most `most`.
  // ---- the canvas (architecture/06: a question answered from all sides at once), as one program of the machine. A
  // question is what it asks and the concepts it names. Each named concept is a side: its read's operator where the
  // question says one (turned forwards from the concept, or back with the inverse where what is asked is the subject),
  // else any of the concept's own operators, either way (Union of each). The sides are met (Meet): what is asked is what
  // every side reaches, each at the shallower of its depths. Then each answer is checked back the other way along the
  // read (Check): from the answer, the inverse operator must land in the concept it was read from. Programs only: the
  // machine's Load, Turn, Ask, Keep, Meet, Union, Check, on compute's fused kernels.
  struct CanvasAnswer {
    std::vector<std::string> answers;   // every concept as deep as the deepest (no order of names chooses)
    float depth = 0;
    prog::Program program;              // what ran
  };
  // A side of any operator: concept c's own facts' operators, each a turn from c (a fact read from its object: undone).
  std::vector<Turns> sidesOf(std::uint32_t c) const {
    std::vector<Turns> steps;
    std::set<std::vector<std::pair<std::uint32_t, bool>>> seen;
    for (const Fact& f : facts_) {
      if ((f.s != c && f.o != c) || f.n == 0) continue;
      if (std::all_of(f.turn, f.turn + f.n, [&](const Turn& t) { return part_[t.part][0] == '+'; })) continue;
      Turns t(f.turn, f.turn + f.n);
      if (f.o == c) t = inverse(std::move(t));
      std::vector<std::pair<std::uint32_t, bool>> k;
      for (const Turn& x : t) k.push_back({x.part, x.back});
      if (seen.insert(k).second) steps.push_back(std::move(t));
    }
    return steps;
  }
  // Which sides belong to the question is the geometry's to say: a side is kept where it meets the read's side on its
  // own (one program each: the read's side, Keep, the side, Meet) -- or, with no read, where it meets some other side.
  // A side that reaches none of what the others reach is about something else in the question, and is let be. The
  // sides kept are then met together, and each answer checked back along the read.
  CanvasAnswer canvasAnswer(const Statement* read, const std::vector<std::string>& named) {
    CanvasAnswer out;
    try {
      learnNow(), lexicons();
      std::vector<std::uint32_t> known;
      std::vector<prog::Program> sides;   // each a program ending in an Ask (or a Union of Asks)
      std::vector<std::uint32_t> sideOf;  // ... the concept each side is from
      std::uint32_t from = kNone;
      Turns readTurns;
      bool askSubject = false;
      prog::Program readSide;
      if (read) {   // the question's own read: its operator, from its known concept
        const Concept& k = read->askSubject ? read->object : read->subject;
        if (k.query) return out;
        from = conceptFound(k.name), askSubject = read->askSubject;
        readTurns = flat(readChain(read->op));
        readSide.push_back({prog::Op::Load, from});
        append(readSide, askSubject ? inverse(readTurns) : readTurns);
        readSide.push_back({prog::Op::Ask});
        known.push_back(from);
      }
      for (const std::string& n : named) {   // each other concept named: any of its operators, either way
        std::uint32_t c = kNone;
        try {
          c = conceptFound(n);
        } catch (const Unknown&) {
        }
        if (c == kNone || std::find(known.begin(), known.end(), c) != known.end()) continue;
        const std::vector<Turns> steps = sidesOf(c);
        if (steps.empty()) continue;
        prog::Program one;
        for (std::size_t j = 0; j < steps.size(); ++j) {
          if (j) one.push_back({prog::Op::Keep});
          one.push_back({prog::Op::Load, c});
          append(one, steps[j]);
          one.push_back({prog::Op::Ask});
          if (j) one.push_back({prog::Op::Union});
        }
        sides.push_back(std::move(one)), sideOf.push_back(c);
        known.push_back(c);
      }
      const auto met = [&](const prog::Program& a, const prog::Program& b) {   // a program: what a and b both reach
        prog::Program p = a;
        p.push_back({prog::Op::Keep});
        p.insert(p.end(), b.begin(), b.end());
        p.push_back({prog::Op::Meet});
        return p;
      };
      const auto meets = [&](const prog::Program& a, const prog::Program& b) {
        const prog::Run r = backend_->run(met(a, b));
        return r.ok && std::any_of(r.ranked.begin(), r.ranked.end(), [&](const auto& x) {
                 return x.first > 0 && std::find(known.begin(), known.end(), x.second) == known.end();
               });
      };
      std::vector<std::uint8_t> keep(sides.size(), 0);
      compute::lanes(sides.size(), [&](std::size_t i) {   // each side, on its own, against the read's (or each other's)
        if (read) keep[i] = meets(readSide, sides[i]);
        else
          for (std::size_t j = 0; j < sides.size() && !keep[i]; ++j)
            if (j != i) keep[i] = meets(sides[i], sides[j]);
      });
      prog::Program& p = out.program;
      std::size_t n = 0;
      if (read) p = readSide, n = 1;
      for (std::size_t i = 0; i < sides.size(); ++i) {
        if (!keep[i]) continue;
        p = n ? met(p, sides[i]) : sides[i];
        ++n;
      }
      if (n < 2) return out;   // one side alone is a read, not a canvas
      if (from != kNone) {     // each answer checked back along the read
        p.push_back({prog::Op::Check, from});
        append(p, askSubject ? readTurns : inverse(readTurns));
      }
      for (std::size_t i = 0; i < sides.size(); ++i)   // ... and to every concept kept, by the answer's own operators
        if (keep[i]) p.push_back({prog::Op::CheckAny, sideOf[i]});
      const prog::Run r = backend_->run(p);
      if (!r.ok) return out;
      for (const auto& [d, c] : r.ranked) {
        if (d != r.ranked.front().first || d <= 0) break;
        if (std::find(known.begin(), known.end(), c) == known.end()) out.answers.push_back(concept_[c]);
      }
      out.depth = out.answers.empty() ? 0 : r.ranked.front().first;
    } catch (const Unknown&) {
    }
    return out;
  }
  std::vector<Statement> contextFor(const std::vector<std::string>& names, std::size_t most) {
    std::vector<Statement> out;
    try {
      if (asAsked_) fuseAt(names);
      learnNow(), lexicons();
      std::map<Step, std::vector<std::uint32_t>> once;   // each step of this context read once (centred)
      struct Once {
        Interpreter& in;
        ~Once() { in.centredOnce_ = nullptr; }
      } scope{*this};
      centredOnce_ = &once;
      std::vector<std::uint32_t> at;
      for (const std::string& n : names) try {
          at.push_back(conceptFound(n));
        } catch (const Unknown&) {
        }
      std::vector<std::pair<float, Reached>> ranked;
      std::size_t order = 0;
      for (const std::uint32_t c : at)
        // (a question of one concept: none of its steps is nearer another, so they are taken as they come, and enough is enough)
        for (Reached& r : aroundAt(c, at.size() == 1 ? most : 0)) {
          const std::uint32_t far = r.from == c ? r.to : r.from;
          float near = std::numeric_limits<float>::lowest();
          for (const std::uint32_t o : at)
            if (o != c) near = std::max(near, o == far ? 2.0f : runs({{prog::Op::Load, far}, {prog::Op::Test, o}}).depth);
          ranked.push_back({near > 0 ? near : -float(++order), std::move(r)});
        }
      std::stable_sort(ranked.begin(), ranked.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
      for (std::size_t i = 0; i < ranked.size() && out.size() < most; ++i) out.push_back(factOf(ranked[i].second.from, ranked[i].second.turns, ranked[i].second.to));
    } catch (const Unknown&) {
    }
    return out;
  }
  // The memory's skills: its definitions, those reasoning fused among them, by name.
  std::vector<std::string> skills() override { return sortedKeys(defs_); }
  // A rule of the program run, compiled (code.hpp's Automaton).
  std::shared_ptr<const code::Automaton> automatonOf(const std::string& r) { return code_.automaton(r); }
  // A query's answers by name, deepest first.
  std::vector<std::string> answersTo(const Statement& s) {   // (a name the memory holds as no concept: none)
    try {
      return ranked(s);
    } catch (const Unknown&) {
      return {};
    }
  }
  // A query's answers with how deep each lies (all of them).
  std::vector<std::pair<float, std::string>> answersDeep(const Statement& s) {
    learnNow(), lexicons();
    std::vector<std::pair<float, std::string>> out;
    try {
      for (const auto& [depth, c] : answered(s, std::numeric_limits<std::size_t>::max())) out.push_back({depth, concept_[c]});
    } catch (const Unknown&) {
    }
    return out;
  }
  // A query's answers where the turned point lands at the centre of the answer's cap, within a float's error (the
  // kernels' own bound, slack(D)): in the answer's core, where its own facts land (a fact's rotation sends its subject
  // there), not a cap it only lies within.
  std::vector<std::string> answersAtCentre(const Statement& s) {
    learnNow(), lexicons();
    std::vector<std::string> out;
    try {
      for (const auto& [depth, c] : answered(s, std::numeric_limits<std::size_t>::max()))
        if (depth >= 1.0f - kern::slack(1 << qubits())) out.push_back(concept_[c]);
    } catch (const Unknown&) {
    }
    return out;
  }
  bool is(const std::string& word, const std::string& cls) override {
    bounded(classed_), bounded(held_word_);
    std::string w = word;
    for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const auto key = w + '\n' + cls;
    if (auto it = classed_.find(key); it != classed_.end()) return it->second;
    bool yes = false;
    // the memory's concept the word reads as: itself, or the name nearest it, inside that name's cell -- found once a word
    auto heldAt = held_word_.find(w);
    if (heldAt == held_word_.end()) {
      std::string found;
      try {
        found = concept_[conceptFound(w)];
      } catch (const Unknown&) {
      }
      heldAt = held_word_.emplace(w, std::move(found)).first;
    }
    const std::string& held = heldAt->second;
    if (cls.empty()) {   // of any class: what the memory answers the word "be"
      if (!held.empty()) {
        Statement q;
        q.kind = Statement::Query, q.subject.name = held;
        q.op.terms.push_back(Term{"be"});
        try {
          yes = partAt_.count("be") && !ranked(q).empty();   // a memory that says nothing "be" has no classes
        } catch (const Unknown&) {
        }
      }
    } else if (!held.empty() && conceptAt_.count(cls)) {
      Statement t;
      t.kind = Statement::Test, t.subject.name = held, t.object.name = cls;
      t.op.terms.push_back(Term{"be"});
      yes = tell(t) == "yes";
    }
    return classed_[key] = yes;
  }
  // A program's reads as the machine's instructions, a line each (its writes and definitions as their turns).
  // Code is run, and what it would read said as the instructions instead.
  std::vector<std::string> compile(std::string_view text) {
    std::vector<std::string> out;
    const std::vector<Statement> program = read(text, code_.bound());
    checked(program);
    for (const Statement& s : program)
      if (std::string said = s.kind == Statement::Code ? item(s.code, true) : compiled(s); !said.empty()) out.push_back(std::move(said));
    return out;
  }

  // The memory as a program: what it holds, written as the language writes it -- each definition, then each fact, a
  // statement a line, in the memory's canonical order. Run on an empty memory, it gives this memory again: a capsule's
  // concepts are a program of the language. (A fact the language has no way to write -- a name with a byte it cannot
  // read -- is a comment line.)
  std::vector<std::string> source() {
    canonical();
    std::vector<std::string> out;
    const auto writable = [](const std::string& n) {
      if (n.empty()) return false;
      for (const char c : n) {
        const auto u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '_' || c == '-' || c == '\'' || c == '.' || u >= 0x80)) return false;
      }
      try {
        const std::vector<Statement> one = read(n + " is " + n);   // read as one name, and no keyword
        return one.size() == 1 && one[0].kind == Statement::Fact && one[0].subject.name == n && one[0].subject.mods.empty();
      } catch (const std::exception&) {
        return false;
      }
    };
    const auto term = [&](const Turns& t, std::size_t& i, Term& x) {   // the term at t[i]: a verb, its denial, its role
      if (i >= t.size()) return false;
      const std::string& v = part_[t[i].part];
      if (v[0] == '!' || v[0] == '@' || v[0] == '+' || t[i].back) return false;
      x = Term{};
      x.verb = v, ++i;
      if (i < t.size() && part_[t[i].part] == "!" && !t[i].back) x.denied = true, ++i;
      if (i < t.size() && part_[t[i].part][0] == '@' && !t[i].back) x.role = part_[t[i].part].substr(1), ++i;
      return true;
    };
    for (const std::string& n : sortedKeys(defs_)) {
      if (fused(n)) continue;   // an operator reasoning grew: it follows from the facts
      Statement s;
      s.kind = Statement::Define, s.name = n;
      bool ok = writable(n);
      for (const Turns& t : defs_.at(n)) {
        std::size_t i = 0;
        Term x;
        const Turns there = !t.empty() && t[0].back ? inverse(t) : t;
        ok = ok && term(there, i, x) && i == there.size() && writable(x.verb);
        x.inverse = !t.empty() && t[0].back;
        s.op.terms.push_back(x);
      }
      out.push_back(ok ? synaptic::source(s) : "# a definition the language cannot write: " + n);
    }
    for (const Fact& f : facts_) {
      const Turns t(f.turn, f.turn + f.n);
      Statement s;
      s.kind = Statement::Fact;
      s.subject.name = concept_[f.s], s.object.name = concept_[f.o];
      std::size_t i = 0, end = t.size();
      while (i < end && part_[t[i].part][0] == '+' && !t[i].back) s.subject.mods.push_back(part_[t[i++].part].substr(1));
      while (end > i && part_[t[end - 1].part][0] == '+' && t[end - 1].back) s.object.mods.push_back(part_[t[--end].part].substr(1));
      bool ok = writable(s.subject.name) && writable(s.object.name);
      for (const auto& m : s.subject.mods) ok = ok && writable(m);
      for (const auto& m : s.object.mods) ok = ok && writable(m);
      const Turns middle(t.begin() + std::ptrdiff_t(i), t.begin() + std::ptrdiff_t(end));
      for (std::size_t k = 0; ok && k < middle.size();) {
        Term x;
        if (!term(middle, k, x) || !writable(x.verb) || (!x.role.empty() && !writable(x.role))) ok = false;
        else s.op.terms.push_back(x);
      }
      ok = ok && !s.op.terms.empty();
      if (ok) out.push_back(synaptic::source(s));
      else {
        std::string said = concept_[f.s];
        for (const Turn& x : t) said += " " + part_[x.part] + (x.back ? "^" : "");
        out.push_back("# a fact the language cannot write: " + said + " " + concept_[f.o]);
      }
    }
    return out;
  }

  // The memory's image: kept to a file, read back from one. Each field written as itself (little-endian; no struct's
  // padding, which holds whatever the memory had there), in the canonical order (canonical()), so the same memory is
  // the same bytes. Kept to a file beside the path first, then put in its place: a crash mid-way leaves the image that
  // was there.
  bool save(const std::string& path) {
    const std::string b = capsule::encode(memory());
    const std::string tmp = path + ".tmp";
    {
      std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
      if (!o.write(b.data(), std::streamsize(b.size())) || !o.flush()) return false;
    }
    std::error_code e;
    std::filesystem::rename(tmp, path, e);
    if (e) std::filesystem::remove(tmp, e);
    return !e;
  }
  // An image read back, whole or not at all (capsule::decode checks every count, index and number): the memory as it
  // was unless the whole image is good.
  bool load(const std::string& path) {
    std::string b;
    {
      std::ifstream in(path, std::ios::binary);
      if (!in) return false;
      b.assign(std::istreambuf_iterator<char>(in), {});
    }
    capsule::Capsule c;
    return capsule::decode(b, c) && take(std::move(c));
  }
  // The memory as a capsule -- the unit of knowledge, geometry of the elliptic conformal model (capsule/capsule.hpp):
  // its names and facts in their canonical order, and its points and caps as the memory learned whole gives them (so
  // what is kept does not depend on the order anything was written in) -- or, for a memory taken from a capsule and
  // not written since, as that capsule kept them.
  capsule::Capsule memory() {
    learnNow();
    capsule::Capsule c = unlearned();
    if (given_.of(concept_.size())) c.geometry = given_;
    else if (!concept_.empty()) backend_->learn(concept_, part_, everything(), true), c.geometry = backend_->geometry();
    return c;
  }
  // The memory's names and facts alone, in their canonical order: what a reader of its words needs (a session's
  // spellings and modifiers). No geometry is worked out for it -- memory() learns one and packs it, as a capsule kept is.
  capsule::Capsule names() { return unlearned(); }
  // ---- the memory as it is kept: grouped by meaning, with no bound of bytes (the owner's: the compression adapts) --
  // the more the memory groups (concepts at one point are one) and the more its compiled operators come to answer,
  // the less a capsule keeps of what was read.
  // What the last kept() kept: its bytes, its concepts and facts -- worked out as it is kept and said, never kept.
  struct Fit {
    std::size_t bytes = 0, concepts = 0, facts = 0;
  };
  const Fit& fit() const { return fit_; }
  // The memory as a capsule: grouped by meaning (grouped), its geometry learned from what is kept.
  capsule::Capsule kept() {
    // A memory taken from a capsule and not written since is that capsule (the owner's: no processing over and over):
    // kept as it was taken, nothing grouped, learned or packed again -- and so the same capsule, byte for byte, however
    // often it is kept. (A skill fused as it was asked is no write: a capsule keeps none.)
    if (asTaken_) {
      fit_ = Fit{};
      fit_.bytes = capsule::encode(taken_).size(), fit_.concepts = taken_.concepts.size(), fit_.facts = taken_.facts.size();
      return taken_;
    }
    learnNow();
    capsule::Capsule out = grouped();
    fit_.bytes = capsule::encode(out).size(), fit_.concepts = out.concepts.size(), fit_.facts = out.facts.size();
    return out;
  }

 private:
  Fit fit_;
  capsule::Capsule taken_;   // the capsule this memory was taken from, as it was ...
  bool asTaken_ = false;     // ... while nothing kept has been written since (a fact, a definition, a spelling)
  // The memory's names and facts as a capsule, in their canonical order: no geometry yet.
  capsule::Capsule unlearned() {
    canonical();
    capsule::Capsule c;
    c.concepts = concept_, c.operators = part_, c.facts = facts_;
    c.aliases.assign(conceptAlias_.begin(), conceptAlias_.end());
    std::sort(c.aliases.begin(), c.aliases.end());
    c.said.resize(concept_.size());
    for (std::size_t i = 0; i < concept_.size(); ++i)
      if (const auto s = said_.find(concept_[i]); s != said_.end() && s->second != concept_[i]) c.said[i] = s->second;
    for (const auto& [n, chain] : defs_) c.definitions.emplace(n, chain);
    for (const auto& [n, part] : compiled_) c.compiled.emplace(n, part);
    return c;
  }
  // Grouped by meaning (the owner's):
  //   * The concepts at one point are one concept: said only alike, they are one place in the space. Each such group is
  //     kept as one of its concepts -- one the store already answers of (held_), else the first by name -- and the
  //     others' names read as it. Two concepts the store already answers of are never made one.
  //   * Their facts are one fact: each fact between the groups once; a fact inside a group says nothing more.
  //   * A concept or operator no kept fact names is let go; the names read as a kept concept are kept.
  // What is kept is then learned as a memory of its own, and its points and caps -- each point in the fewest bits it
  // needs -- are the capsule's geometry.
  capsule::Capsule grouped() {
    const std::size_t C = concept_.size();
    const std::vector<std::uint32_t> place = backend_->places();
    std::vector<std::uint8_t> heldC(C);
    for (const Fact& f : held_) heldC[f.s] = heldC[f.o] = 1;
    // each place kept as one of its concepts; a concept the store answers of keeps to itself
    std::unordered_map<std::uint32_t, std::uint32_t> keptAs;
    std::vector<std::uint32_t> as(C);
    for (std::uint32_t c = 0; c < C; ++c) {
      if (heldC[c]) {
        as[c] = c;
        keptAs.try_emplace(place[c], c);   // (the first of them, for those that are not)
      }
    }
    for (std::uint32_t c = 0; c < C; ++c)
      if (!heldC[c]) as[c] = keptAs.try_emplace(place[c], c).first->second;
    // the facts between the groups, each once
    std::vector<Fact> order;
    std::unordered_set<std::string> had;
    for (const auto* from : {&held_, &facts_})
      for (Fact f : *from) {
        f.s = as[f.s], f.o = as[f.o];
        if (f.s != f.o && had.insert(key(f)).second) order.push_back(f);
      }
    // the names read as a kept concept
    std::vector<std::pair<std::string, std::uint32_t>> reads;
    for (std::uint32_t c = 0; c < C; ++c)
      if (as[c] != c) reads.push_back({concept_[c], as[c]});
    for (const auto& [n, i] : conceptAlias_) reads.push_back({n, as[i]});
    std::sort(reads.begin(), reads.end());
    capsule::Capsule c;
    std::vector<std::uint32_t> cAt(C, kNone), pAt(part_.size(), kNone);
    const auto conceptOf = [&](std::uint32_t i) {
      if (cAt[i] == kNone) {
        cAt[i] = std::uint32_t(c.concepts.size()), c.concepts.push_back(concept_[i]);
        const auto said = said_.find(concept_[i]);
        c.said.push_back(said != said_.end() && said->second != concept_[i] ? said->second : std::string());
      }
      return cAt[i];
    };
    const auto partOf = [&](std::uint32_t j) {
      if (pAt[j] == kNone) pAt[j] = std::uint32_t(c.operators.size()), c.operators.push_back(part_[j]);
      return pAt[j];
    };
    for (Fact f : order) {
      f.s = conceptOf(f.s), f.o = conceptOf(f.o);
      for (int t = 0; t < f.n; ++t) f.turn[t].part = partOf(f.turn[t].part);
      c.facts.push_back(f);
    }
    // a definition through the operators kept; one through any other, let go -- and a skill reasoning fused (v.w)
    // never: it follows from the facts, and is fused again from them when a memory is read on (fuse)
    for (const auto& [n, chain] : defs_) {
      if (fused(n)) continue;
      Chain mapped = chain;
      bool all = true;
      for (Turns& t : mapped)
        for (Turn& x : t) all = all && pAt[x.part] != kNone, x.part = all ? pAt[x.part] : 0;
      if (!all) continue;
      c.definitions.emplace(n, std::move(mapped));
      if (const auto p = compiled_.find(n); p != compiled_.end()) c.compiled.emplace(n, partOf(p->second));
    }
    for (const auto& [n, i] : reads)
      if (cAt[i] != kNone) c.aliases.push_back({n, cAt[i]});
    capsule::canonical(c);
    Interpreter kept(seed_, backend_->another(), rt_);
    if (!kept.take(std::move(c))) return capsule::Capsule{};
    kept.held_.clear();
    return kept.learnedFromBase();
  }
  // The memory as a capsule, learned from its base facts alone -- a fused skill's compiled facts are worked out again
  // from those at every learning, so none may stand in for one -- every concept's point and cap as learned whole.
  capsule::Capsule learnedFromBase() {
    learnNow();
    capsule::Capsule c = unlearned();
    if (concept_.empty() || facts_.empty()) return memory();
    backend_->learn(concept_, part_, facts_, true);
    c.geometry = backend_->geometry();
    learned_ = false;   // the backend holds the base facts alone now: learned again before the next read
    return c;
  }
  // A name's place, as written or read as another's (kNone: none).
  std::uint32_t conceptAt(const std::string& n) const {
    if (auto it = conceptAt_.find(n); it != conceptAt_.end()) return it->second;
    if (auto it = conceptAlias_.find(n); it != conceptAlias_.end()) return it->second;
    return kNone;
  }
  std::uint32_t partAt(const std::string& n) const {
    if (auto it = partAt_.find(n); it != partAt_.end()) return it->second;
    if (auto it = partAlias_.find(n); it != partAlias_.end()) return it->second;
    return kNone;
  }

 public:
  bool take(capsule::Capsule c) {
    if (c.geometry.of(c.concepts.size()) ? false : !c.geometry.point.empty()) return false;   // a geometry of other concepts
    Interpreter next(seed_, backend_, rt_);
    capsule::canonical(c);
    if (c.geometry.of(c.concepts.size())) next.taken_ = c, next.asTaken_ = true;   // (one of no geometry is learned, and kept anew)
    next.concept_ = std::move(c.concepts), next.part_ = std::move(c.operators), next.facts_ = std::move(c.facts);
    next.held_ = next.facts_;
    for (std::uint32_t i = 0; i < next.concept_.size(); ++i) {
      next.conceptAt_.emplace(next.concept_[i], i);
      if (i < c.said.size() && !c.said[i].empty()) next.said_.emplace(next.concept_[i], c.said[i]);
    }
    for (std::uint32_t i = 0; i < next.part_.size(); ++i) next.partAt_.emplace(next.part_[i], i);
    for (auto& [n, i] : c.aliases) next.conceptAlias_.emplace(std::move(n), i);
    for (auto& [n, chain] : c.definitions) next.defs_.emplace(n, std::move(chain));
    for (auto& [n, part] : c.compiled) next.compiled_.emplace(n, part);
    // its geometry as the capsule kept it: read as it is, nothing learned until something is written; a capsule of
    // no geometry is learned
    next.given_ = std::move(c.geometry);
    next.learned_ = next.given_.of(next.concept_.size()), next.settled_ = false;
    next.ordered_ = false, next.canonical();
    *this = std::move(next);
    return true;
  }

  // What the store says of concepts reasoning reached, read into this memory as it reads on (a session reads the
  // store concept by concept): its names, operators, aliases, definitions and facts added, each once, as facts the
  // store holds already (held) -- nothing learned until a read needs it, and then only the verbs they touch.
  void absorb(const capsule::Capsule& c) {
    std::vector<std::uint32_t> cTo(c.concepts.size()), pTo(c.operators.size());
    for (std::size_t i = 0; i < c.concepts.size(); ++i) {
      cTo[i] = conceptMade(c.concepts[i]);
      if (i < c.said.size() && !c.said[i].empty()) said_.emplace(c.concepts[i], c.said[i]);
    }
    for (std::size_t j = 0; j < c.operators.size(); ++j) pTo[j] = partMade(c.operators[j]);
    for (const auto& [name, at] : c.aliases)
      if (!conceptAt_.count(name)) conceptAlias_.emplace(name, cTo[at]);
    for (auto [name, chain] : c.definitions) {
      for (Turns& t : chain)
        for (Turn& x : t) x.part = pTo[x.part];
      defs_.emplace(name, std::move(chain));
    }
    for (const auto& [name, part] : c.compiled) compiled_.emplace(name, pTo[part]);
    for (Fact f : c.facts) {
      f.s = cTo[f.s], f.o = cTo[f.o];
      for (int t = 0; t < f.n; ++t) f.turn[t].part = pTo[f.turn[t].part];
      if (seen_.insert(key(f)).second) facts_.push_back(f), fresh_.push_back(f), held_.push_back(f);
    }
    learned_ = false, settled_ = false, ordered_ = false, lexicons_ = false, asTaken_ = false;
  }
  // The concepts the reads since the last call reached (by name): where reasoning went.
  std::vector<std::string> reached() { return backend_->reached(); }
  // What this memory holds: its facts, and its names (concepts and operators).
  std::size_t factsHeld() const { return facts_.size(); }
  std::size_t namesHeld() const { return concept_.size() + part_.size(); }

  // ---- statements made by another reader of the memory (English: synaptic/english.hpp), run as a program's are
  // A statement run: a write written ("" -- or why not), a read answered, as the program's line for it would say.
  std::string tell(const Statement& s) {
    try {
      return reply(s);
    } catch (const SyntaxError& e) {
      return e.message;
    }
  }
  // A query's answers by name, deepest first (at most three); none where it names what the memory does not hold.
  // Whether an answer reads back: the query asked the other way, from the answer, answers the concept it was asked
  // of, as deep as any. A concept many points land inside answers many reads and reads back to few of them; a fact's answer
  // reads back. (A query through another, or of nothing named, reads back as it is.)
  bool readsBack(const Statement& q, const std::string& answer, const std::vector<std::string>& mods = {}) {
    if (q.kind != Statement::Query || q.subject.query || q.object.query) return true;
    Statement back = q;
    const std::string asked = q.askSubject ? q.object.name : q.subject.name;
    // (the answer with the modifiers it is said with here: a fact said of "ceramic flywheels" is read back from them)
    if (q.askSubject) back.askSubject = false, back.subject = Concept{answer, mods, nullptr}, back.object = q.object;
    else back.askSubject = true, back.object = Concept{answer, mods, nullptr}, back.subject = q.subject;
    // (among the answers as deep as the first: those are each as much the answer, and which of them is listed first
    // is only the order of their names -- no order decides)
    const auto found = answersOf(back);
    for (const auto& [depth, name] : found) {
      if (depth != found.front().first) break;
      if (name == asked) return true;
    }
    return false;
  }
  std::vector<std::pair<float, std::string>> answersOf(const Statement& q) {
    std::vector<std::pair<float, std::string>> out;
    try {
      learnNow(), lexicons();
      for (const auto& [depth, c] : answered(q)) out.push_back({depth, concept_[c]});
    } catch (const Unknown&) {
    }
    return out;
  }
  // How deep a query's answer lies, said with its modifiers: the query's point, the answer's modifiers undone, in the
  // answer's cap (above 0: inside it; -1 where a concept it loads answers nothing) -- the lowest float where the query
  // or the answer names what the memory does not hold.
  float depthOf(const Statement& query, const Concept& answer) {
    try {
      learnNow(), lexicons();
      prog::Program p = readProgram(query);
      p.pop_back();   // its Ask
      append(p, inverse(modTurns(answer, false)));
      p.push_back({prog::Op::Test, conceptFound(answer.name)});
      return runs(p).depth;
    } catch (const Unknown&) {
      return std::numeric_limits<float>::lowest();
    }
  }
  // ---- fused operators (skills): the memory's reasoning a step on, grown into operators of its own. Where a fact goes
  // on from its object (s v o, o w x), the two turns are fused into one operator, "v.w": a definition (v . w), compiled
  // at the next learning into a part learned from what the memory composes, and kept in the capsule as any operator is
  // -- so a write read on from it holds it, learns it on from its own facts, and fuses on from it ("v.w.u", kFusedTerms
  // terms at most).
  static constexpr int kFusedTerms = 4;
  static bool fused(const std::string& name) { return name.find('.') != std::string::npos; }
  // Incremental (the owner's: fusion grows as meaning does, done by the virtual actors): only the facts not yet looked
  // at are, each against the chains it closes -- a fact going on from its object (s v o, o w x: v.w) and one arriving at
  // its subject (u v' s, s v o: v'.v). Each chain is a message to the actor of the concept it joins at (keyed by that
  // concept's place: the region of the space it lies in); the actor fuses it where the memory itself goes the chain's
  // way -- each step's turned point lands at the centre of the next concept's cap -- and the fused skills join the
  // memory's definitions in the order of their names, whatever order the actors' answers came in. Returns how many.
  std::size_t fuse() { return fuse(nullptr); }
  // As asked (the owner's: fusion grows as meaning does -- here, as the memory is asked): the skills of the chains
  // through the facts of the concepts named alone, each of two terms (no skill fused on: which skills there are then
  // depends on what the facts of those concepts say, never on what was asked before). A memory that fuses so fuses
  // nothing until it is asked (fusingAsAsked): contextFor and related fuse at the concepts they are asked of.
  std::size_t fuseAt(const std::vector<std::string>& names) {
    learnNow(), lexicons();
    std::unordered_set<std::uint32_t> at;
    for (const std::string& n : names) try {
        at.insert(conceptFound(n));
      } catch (const Unknown&) {
      }
    return at.empty() ? 0 : fuse(&at);
  }
  // The memory fuses as it is asked. Nothing is learned again for it (the owner's: no processing over and over): a
  // memory taken from a capsule answers from the geometry the capsule keeps -- the one a keep of it writes back, and
  // the one Store::witness reads an answer by -- and a skill fused as asked adds no fact, so no point moves for it.
  void fusingAsAsked() { asAsked_ = true; }

 private:
  bool asAsked_ = false;
  std::size_t fuse(const std::unordered_set<std::uint32_t>* at) {
    learnNow(), lexicons();   // the geometry the actors' turns confirm a chain by
    const std::vector<Fact>& all = facts_;   // the facts said: a skill is reused through its terms, never composed
    // the skills fused so far by their last term (a skill fuses on: v.w and a fact of u after it, v.w.u), and the verbs
    // each concept is arrived at by (a skill's term before the last arrives at the fact it goes on from)
    std::unordered_map<std::uint32_t, std::vector<std::string>> endingIn;
    if (!at)   // (as asked: no skill is fused on)
      for (const auto& [n, c] : defs_)
        if (fused(n) && !c.empty() && c.back().size() == 1 && !c.back()[0].back) endingIn[c.back()[0].part].push_back(n);
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>> arrivedBy;
    if (!at)
      for (const Fact& f : all)
        if (f.n == 1 && !f.turn[0].back) arrivedBy[f.o].insert(f.turn[0].part);
    std::unordered_multimap<std::uint32_t, std::uint32_t> bySubject, byObject;
    for (std::uint32_t i = 0; i < all.size(); ++i) bySubject.emplace(all[i].s, i), byObject.emplace(all[i].o, i);
    const auto plain = [&](const Fact& f) {
      const char c = part_[f.turn[0].part][0];
      return f.n == 1 && !f.turn[0].back && c != '!' && c != '@' && c != '+';
    };
    const std::vector<std::uint32_t> place = backend_->places();
    std::map<std::uint32_t, std::vector<std::pair<std::uint32_t, std::uint32_t>>> work;   // a region: its chains (i then j)
    for (std::uint32_t i = 0; i < all.size(); ++i) {
      if (at && !at->count(all[i].s) && !at->count(all[i].o)) continue;   // as asked: the facts of the concepts named
      // looked at before? As asked: by its names -- a skill fused is a new operator, and the canonical order then moves
      // every operator's number, so a key of numbers names another fact after it. All at once: by key(), as before
      // (test_kept's fusing on by a second fuse() rests on those keys going stale: see svr-net/synaptic#33)
      if (!plain(all[i])) continue;
      if (at ? !consideredAt_.insert(concept_[all[i].s] + '\t' + part_[all[i].turn[0].part] + '\t' + concept_[all[i].o]).second
             : !considered_.insert(key(all[i])).second)
        continue;
      const Fact& f = all[i];
      // (a chain whose skill, and every skill it fuses on into, is held already: not asked again)
      const auto wanted = [&](const Fact& x, const Fact& y) {
        const std::string n = part_[x.turn[0].part] + "." + part_[y.turn[0].part];
        if (!defs_.count(n) && !partAt_.count(n)) return true;
        const auto e = endingIn.find(x.turn[0].part);
        if (e != endingIn.end())
          for (const std::string& k : e->second)
            if (const std::string m = k + "." + part_[y.turn[0].part]; !defs_.count(m) && !partAt_.count(m)) return true;
        return false;
      };
      for (auto [lo, hi] = bySubject.equal_range(f.o); lo != hi; ++lo)
        if (plain(all[lo->second]) && wanted(f, all[lo->second])) work[place[f.o]].push_back({i, lo->second});
      for (auto [lo, hi] = byObject.equal_range(f.s); lo != hi; ++lo)
        if (plain(all[lo->second]) && wanted(all[lo->second], f)) work[place[f.s]].push_back({lo->second, i});
    }
    std::vector<actors::Future<std::vector<std::pair<std::string, Chain>>>> answers;
    for (auto& [region, chains] : work)
      answers.push_back(rt_->ask<Fusing>(region, [this, &all, &plain, &endingIn, &arrivedBy, chains = std::move(chains)](Fusing&) {
        std::vector<std::pair<std::string, Chain>> out;
        std::set<std::string> done;                       // a skill a chain has confirmed: one confirms it
        std::unordered_map<std::uint32_t, bool> landed;   // a fact's step, read once: its turned point at its object's centre
        const auto lands = [&](std::uint32_t k) {
          if (const auto it = landed.find(k); it != landed.end()) return it->second;
          const Fact& f = all[k];
          const auto at = centred(f.s, Turns{f.turn[0]});
          return landed[k] = std::find(at.begin(), at.end(), f.o) != at.end();
        };
        for (const auto& [i, j] : chains) {
          const Fact &f = all[i], &g = all[j];
          if (!plain(f) || !plain(g) || g.o == f.s || g.o == f.o) continue;
          // the skill of the two, and each skill ending in f's verb fused on by g's -- where its term before the last
          // arrives at f's subject
          std::vector<std::pair<std::string, Chain>> could = {{part_[f.turn[0].part] + "." + part_[g.turn[0].part], Chain{{f.turn[0]}, {g.turn[0]}}}};
          if (const auto e = endingIn.find(f.turn[0].part); e != endingIn.end())
            for (const std::string& k : e->second) {
              const Chain& c = defs_.at(k);
              if (c.size() < 2 || c[c.size() - 2].size() != 1) continue;
              const auto a = arrivedBy.find(f.s);
              if (a == arrivedBy.end() || !a->second.count(c[c.size() - 2][0].part)) continue;
              Chain on = c;
              on.push_back({g.turn[0]});
              could.push_back({k + "." + part_[g.turn[0].part], std::move(on)});
            }
          for (auto& [n, c] : could) {
            if (std::count(n.begin(), n.end(), '.') >= kFusedTerms || done.count(n) || defs_.count(n) || partAt_.count(n)) continue;
            if (lands(i) && lands(j)) done.insert(n), out.push_back({std::move(n), std::move(c)});
          }
        }
        return out;
      }));
    std::map<std::string, Chain> made;
    for (auto& a : answers)
      for (auto& [n, c] : a.get())
        if (!defs_.count(n) && !partAt_.count(n)) made.emplace(std::move(n), std::move(c));
    for (auto& [n, c] : made) defs_.emplace(n, std::move(c)), partMade(n);   // a skill an operator of its own: reused
    if (!made.empty() && !at) learned_ = false;   // (as asked: a skill is reused through its terms and adds no fact)
    return made.size();
  }

 public:
  // How one concept is related to another, as the reasoning engine finds it (reason): its deepest chain from the
  // statement's subject to its object, each step its operator as said and the concept it reaches; how deep the chain
  // lands and whether it takes the subject's whole cap inside the object's. No step where either concept is unknown or
  // no chain links them.
  struct Related {
    std::vector<std::pair<std::string, std::string>> steps;   // (the step's operator, the concept it reaches)
    float depth = 0;
    bool whole = false;
  };
  Related related(const Statement& s) {
    Related out;
    std::vector<Found> found;
    try {
      if (asAsked_) fuseAt({s.subject.name, s.object.name});
      found = reason(s);
    } catch (const Unknown&) {
      return out;
    }
    if (found.empty()) return out;
    // the chain's terms, a fused operator unfolded into its own (so each step says the concept it goes through)
    Chain terms;
    const std::function<void(const Turns&)> unfold = [&](const Turns& t) {
      const auto d = t.size() == 1 && !t[0].back && fused(part_[t[0].part]) ? defs_.find(part_[t[0].part]) : defs_.end();
      if (d == defs_.end()) return terms.push_back(t);
      for (const Turns& u : d->second) unfold(u);
    };
    for (const Turns& t : found.front().chain) unfold(t);
    std::uint32_t at = conceptFound(s.subject.name);
    const std::uint32_t to = conceptFound(s.object.name);
    for (std::size_t k = 0; k < terms.size(); ++k) {
      prog::Program p{{prog::Op::Load, at}};
      for (const Turn& t : terms[k]) p.push_back({prog::Op::Turn, t.part, t.back});
      p.push_back({prog::Op::Ask});
      const prog::Run r = runs(p);
      at = k + 1 == terms.size() ? to : r.ok && !r.ranked.empty() ? r.ranked.front().second : to;
      out.steps.push_back({said(terms[k]), saidAs(concept_[at])});
    }
    const Found& best = found.front();
    out.depth = best.depth, out.whole = best.whole;
    return out;
  }
  // Whether a query's answer holds across the whole of the asked concept: its whole cap, turned as the query turns it,
  // lies inside the answer's cap (a turn keeps a cap a cap: its centre turned, its angle kept).
  bool settled(const Statement& query, const std::string& answer) {
    try {
      learnNow(), lexicons();
      prog::Program p = readProgram(query);
      if (p.empty() || p.back().op != prog::Op::Ask) return false;
      p.back() = {prog::Op::Test, conceptFound(answer)};
      const prog::Run r = runs(p);
      return r.ok && r.depth > 0 && r.whole;
    } catch (const Unknown&) {
      return false;
    }
  }
  // How a concept is said, where not as its name ("Alexander Fleming"): the least spelling of those given, so the
  // order they came in leaves no trace.
  void sayAs(const std::string& name, const std::string& spelling) {
    if (spelling.empty()) return;
    // a spelling begun in lower case first (a sentence's first word is capitalised wherever it stands), then the least
    const auto before = [](const std::string& a, const std::string& b) {
      const bool la = !std::isupper(static_cast<unsigned char>(a[0])), lb = !std::isupper(static_cast<unsigned char>(b[0]));
      return la != lb ? la : a < b;
    };
    auto [at, fresh] = said_.emplace(name, spelling);
    if (fresh && spelling != name) asTaken_ = false;   // (a name said as itself is kept as no spelling: nothing to keep anew)
    if (!fresh && before(spelling, at->second)) at->second = spelling, asTaken_ = false;
  }
  // A fact the memory no longer holds (a verdict rejected it): taken out of what it learns from, if it was there.
  void retract(const Statement& s) {
    if (s.kind != Statement::Fact || s.subject.query || s.object.query) return;
    try {
      Fact f;
      Turns t = modTurns(s.subject, false);
      const Turns v = flat(readChain(s.op));
      t.insert(t.end(), v.begin(), v.end());
      const Turns om = inverse(modTurns(s.object, false));
      t.insert(t.end(), om.begin(), om.end());
      if (t.empty() || t.size() > std::size_t(kTurns)) return;
      f.s = conceptFound(s.subject.name), f.o = conceptFound(s.object.name), f.n = std::uint8_t(t.size());
      std::copy(t.begin(), t.end(), f.turn);
      const std::string k = key(f);
      if (!seen_.erase(k)) return;
      const auto gone = [&](const Fact& x) { return key(x) == k; };
      std::erase_if(facts_, gone), std::erase_if(fresh_, gone), std::erase_if(held_, gone);
      ordered_ = false, asTaken_ = false;
    } catch (const Unknown&) {
    }
  }
  // A fact as a capsule names it: its subject, its object, and its turns' operators by name (each undone or not) -- as
  // tell() and retract() compile it. False where it is no fact, or names what the memory does not hold.
  bool factNamed(const Statement& s, std::string& subject, std::string& object, std::vector<std::pair<std::string, bool>>& turns,
                 bool make = false) {   // make: operators it does not hold yet (a denial's) named as a write would make them
    if (s.kind != Statement::Fact || s.subject.query || s.object.query) return false;
    try {
      Turns t = modTurns(s.subject, make);
      const Turns v = flat(make ? chain(s.op, [&](const std::string& n) { return partMade(n); }) : readChain(s.op));
      t.insert(t.end(), v.begin(), v.end());
      const Turns om = inverse(modTurns(s.object, make));
      t.insert(t.end(), om.begin(), om.end());
      if (t.empty() || t.size() > std::size_t(kTurns)) return false;
      subject = concept_[conceptFound(s.subject.name)], object = concept_[conceptFound(s.object.name)];
      turns.clear();
      for (const Turn& x : t) turns.push_back({part_[x.part], x.back});
      return true;
    } catch (const Unknown&) {
      return false;
    }
  }
  std::string saidAs(const std::string& name) const {
    const auto s = said_.find(name);
    return s == said_.end() ? name : s->second;
  }
  // Whether a name is the memory's own -- a concept's, or an operator's -- as written; and the name a word reads as
  // (the nearest, inside its cell), "" for none.
  bool holds(const std::string& name) const { return conceptAt_.count(name) || partAt_.count(name); }
  bool verb(const std::string& name) const { return partAt_.count(name) > 0 || partAlias_.count(name) > 0; }
  std::string nearest(const std::string& word) const {
    try {
      return concept_[conceptFound(word)];
    } catch (const Unknown&) {
      return {};
    }
  }

  std::size_t concepts() const { return concept_.size(); }
  int qubits() { return learnNow(), backend_->qubits(); }   // the memory's space: 2^qubits dimensions, grown as the facts need
  bool compiled(const std::string& definition) const { return compiled_.count(definition) > 0; }
  std::size_t operators() const { return part_.size(); }
  std::size_t facts() const { return facts_.size(); }

 private:
  struct Unknown {
    std::string name;
  };
  // the actors the work runs on: a read of a program, a concept a level of the reasoning engine reaches -- each keyed
  // by its place, spread over readers() of them
  struct Reading {
    explicit Reading(std::uint64_t) {}
  };
  struct Expanding {
    explicit Expanding(std::uint64_t) {}
  };
  struct Fusing {   // a region of the space: the chains through its concepts, fused
    explicit Fusing(std::uint64_t) {}
  };
  std::unordered_set<std::string> considered_;   // the facts fusion has looked at (their keys): it reads on from the rest
  std::unordered_set<std::string> consideredAt_;   // those looked at as asked (fuseAt), by their names
  std::shared_ptr<Backend> backend_;
  std::shared_ptr<actors::Runtime> rt_;
  Geometry given_;   // a memory taken from a capsule and not written since: its geometry as the capsule kept it
  std::vector<std::string> concept_, part_;
  std::unordered_map<std::string, std::uint32_t> conceptAt_, partAt_;
  // the names read as another's: a concept's within a bound, read as the kept cap its point lay in; an operator's, as
  // the kept one acting most like it
  std::unordered_map<std::string, std::uint32_t> conceptAlias_, partAlias_;
  std::unordered_map<std::string, std::string> said_;        // how a concept is said, where not as its name
  std::unordered_map<std::string, Chain> defs_;              // the definitions, as written or found
  std::unordered_map<std::string, std::uint32_t> compiled_;  // ... those compiled: the part each is learned as
  std::vector<Fact> facts_;                // the facts written, each once
  std::vector<Fact> compiledFacts_;        // the definitions' compiled facts: worked out as facts come, never kept
  std::map<std::string, Chain> composedAs_;   // each definition compiled: the chain it was composed as
  bool compileWhole_ = true;               // the next compiling composes every definition whole
  std::vector<Fact> fresh_;                // the facts written since the last learning (learned until known)
  std::vector<Fact> held_;                 // the facts the capsule read on held: what the store answers already, kept first
  // what the memory denies: each verb denied of a subject (a turn of the verb, then the denial's) -- the tests a denial
  // is tried on
  std::unordered_set<std::uint64_t> denied_;
  static std::uint64_t deniedKey(std::uint32_t verb, std::uint32_t subject) { return std::uint64_t(verb) << 32 | subject; }
  std::unordered_set<std::string> seen_;   // each fact once
  bool learned_ = true;
  bool settled_ = false;   // the backend given the memory as it is
  bool ordered_ = true;    // names, facts and the memory's rows in their canonical order (no trace of the writing's)
  std::uint64_t seed_;
  // names as points, for the reads: a word the memory does not hold read as the name nearest it, inside its cell
  mutable Lexicon concepts_, verbs_;
  mutable std::vector<std::string> verbNames_;
  mutable bool lexicons_ = false;

  // The actors a program's reads, and a level of the reasoning engine, are spread over: twice the threads there are.
  // They hold nothing, so a few serve any memory (an actor a concept would be one more for every concept ever reached,
  // each kept for good -- #16).
  std::size_t readers() const { return 2 * (rt_->workers() + 1); }
  // Each fact of a program within kTurns turns, before anything of it runs: its modifiers', its operator's (a
  // definition's as it stands then -- made before in the program, or held), its object's (#17: once found mid-run, the
  // writes before it already made). A definition reasoning will grow is as long as it turns out; it is checked as
  // it is written.
  void checked(const std::vector<Statement>& program) const {
    std::unordered_map<std::string, int> local;   // definitions of the program, by its turns (-1: not known before it runs)
    std::function<int(const Operator&)> turns = [&](const Operator& op) {
      int n = 0;
      for (const Term& t : op.terms) {
        int k;
        if (t.inner) k = turns(*t.inner);
        else if (auto l = local.find(t.verb); l != local.end() && !t.denied && t.role.empty()) k = l->second;
        else if (auto d = defs_.find(t.verb); d != defs_.end() && !t.denied && t.role.empty()) k = int(flat(d->second).size());
        else k = 1 + int(t.denied) + int(!t.role.empty());
        if (k < 0) return -1;
        n += k;
      }
      return n;
    };
    for (const Statement& s : program) {
      if (s.kind == Statement::Define) local[s.name] = s.reasoned ? -1 : turns(s.op);
      if (s.kind != Statement::Fact) continue;
      const int n = turns(s.op);
      if (n >= 0 && n + int(s.subject.mods.size() + s.object.mods.size()) > kTurns)
        throw SyntaxError(s.line, "a fact composes " + std::to_string(kTurns) + " turns at most");
    }
  }
  std::string answer(const Statement& s) {
    try {
      return statement(s);
    } catch (const Unknown& u) {
      return "unknown: " + u.name;
    }
  }
  // A statement as the machine's instructions: a read as a run reads it (definitions compiled), a write as its turns.
  std::string compiled(const Statement& s) {
    try {
      switch (s.kind) {
        case Statement::Define: return define(s);
        case Statement::Reason: return "reason " + concept_[conceptFound(s.subject.name)] + " ?? " + concept_[conceptFound(s.object.name)];
        case Statement::Fact: return "write " + said(write(s));
        case Statement::Learn: return "learn";
        case Statement::Space: return "space";
        case Statement::Code: return {};
        default: learnNow(); return said(readProgram(s));
      }
    } catch (const Unknown& u) {
      return "unknown: " + u.name;
    }
  }

  // ---- the code layer's host: it runs the semantic layer's statements on this memory
  code::Evaluator code_{*this};
  std::string item(const code::Ptr& n, bool compiling) {
    try {
      return code_.item(n, compiling);
    } catch (const Unknown& u) {
      return "unknown: " + u.name;
    }
  }
  std::string reply(const Statement& s) override {
    if (s.kind == Statement::Query || s.kind == Statement::Test || s.kind == Statement::Reason) learnNow(), lexicons();
    return answer(s);
  }
  std::vector<std::string> ranked(const Statement& s) override {
    learnNow(), lexicons();
    std::vector<std::string> out;
    for (const auto& [depth, c] : answered(s)) out.push_back(concept_[c]);
    return out;
  }
  std::string program(const Statement& s) override { return compiled(s); }
  std::unordered_map<std::string, bool> classed_;   // what `is` found: a test's answer, of the memory as it stands
  // A chain with its fused operators unfolded into their own terms: each step says the concept it goes through.
  Chain unfolded(const Chain& c) const {
    Chain out;
    const std::function<void(const Turns&)> unfold = [&](const Turns& t) {
      const auto d = t.size() == 1 && !t[0].back ? defs_.find(part_[t[0].part]) : defs_.end();
      if (d == defs_.end()) return out.push_back(t);
      for (const Turns& u : d->second) unfold(u);
    };
    for (const Turns& t : c) unfold(t);
    return out;
  }
  // The concepts concept c turned by t lands at the centre of the caps of (a fact's rotation, not a cap it lies in).
  // (Within one question's context the memory does not change, and its skills share their steps -- kill.spread and
  // kill.cause both turn the concept by kill -- so a step read there is read once: centredOnce_, set by contextFor.)
  using Step = std::pair<std::uint32_t, std::vector<std::pair<std::uint32_t, bool>>>;
  std::map<Step, std::vector<std::uint32_t>>* centredOnce_ = nullptr;
  std::vector<std::uint32_t> centred(std::uint32_t c, const Turns& t) {
    if (!centredOnce_) return centredRead(c, t);
    Step k{c, {}};
    for (const Turn& x : t) k.second.push_back({x.part, x.back});
    const auto it = centredOnce_->find(k);
    if (it != centredOnce_->end()) return it->second;
    return centredOnce_->emplace(std::move(k), centredRead(c, t)).first->second;
  }
  std::vector<std::uint32_t> centredRead(std::uint32_t c, const Turns& t) {
    prog::Program p{{prog::Op::Load, c}};
    for (const Turn& x : t) p.push_back({prog::Op::Turn, x.part, x.back});
    p.push_back({prog::Op::Ask});
    const prog::Run r = runs(p);
    std::vector<std::uint32_t> out;
    if (!r.ok) return out;
    for (const auto& [depth, o] : r.ranked)
      if (depth >= 1.0f - kern::slack(1 << backend_->qubits()) && o != c) out.push_back(o);
    return out;
  }
  // The fact a step says: c, the step's verb (its role, its denial), o -- o first where the step is turned back.
  Statement factOf(std::uint32_t c, const Turns& t, std::uint32_t o) const {
    Statement f;
    f.kind = Statement::Fact;
    bool back = !t.empty();
    for (const Turn& x : t) {
      const std::string& n = part_[x.part];
      back = back && x.back;
      if (n == "!" && !f.op.terms.empty()) f.op.terms.back().denied = true;
      else if (n[0] == '@' && !f.op.terms.empty()) f.op.terms.back().role = n.substr(1);
      else if (n[0] != '+' && n[0] != '@') f.op.terms.push_back(Term{n});
    }
    f.subject.name = concept_[back ? o : c], f.object.name = concept_[back ? c : o];
    return f;
  }
  // ---- a rule read as elliptic CGA (code.hpp's Automaton): its steps the facts of a memory of their own; a sentence's
  // words read by turning the states it is in by each word's classes (each an operator of that memory), the caps the
  // points land in the states it is in next -- of the readings that end in the cap of "accept", the one lying deepest.
  struct Walker {
    std::unique_ptr<Interpreter> m;                                            // the automaton's memory
    std::vector<std::string> classes;                                          // the classes its steps read
    std::unordered_map<std::string, std::vector<std::pair<std::uint32_t, float>>> step;   // what a turn found ("p\tL": states, how deep)
    std::unordered_map<std::uint32_t, bool> ends;                              // what a test of "accept" found
    std::unordered_map<std::uint64_t, float> near;                             // how deep a state lies in the last one's phrase
    std::vector<std::string> phrase;                                           // each state's phrase, by name ("" : none)
    std::unordered_map<std::uint64_t, float> close;                            // two states' points' inner product
    std::unordered_map<std::string, std::map<std::string, float>> deep;        // a word's depth in each label's cap
    std::vector<std::string> labels;                                           // the classes its steps read, all
    std::unordered_set<std::string> reads;                                     // ... as a set: a label no step reads finds nothing
    std::uint64_t print = 0;                                                   // the automaton's (code.hpp)
  };
  std::map<const code::Automaton*, Walker> walkers_;
  // What the reader works out once a word (a word's classes, the concept it reads as, its depths in each class, the
  // steps from each state): only reads of the grammar's memory, which reading text never changes -- so a cache that
  // reaches its bound is let go and worked out again as needed, and what is read is the same. Words are without end in
  // real text; the caches are not.
  static constexpr std::size_t kMemo = std::size_t(1) << 16;
  template <class Map>
  static void bounded(Map& m) {
    if (m.size() >= kMemo) m.clear();
  }
  static void bounded(Walker& wk) { bounded(wk.step), bounded(wk.deep); }
  std::unordered_map<std::string, std::string> held_word_;   // a word: the concept is() reads it as
  static std::string stateName(std::uint32_t q) { return "q" + std::to_string(q); }
  // The states the memory turns state p into by a word of class L (a query of the machine's: Load p; Turn L; Ask).
  // What every thread's walk of an automaton (the same steps, the same memory, learned alike) finds a step to be: worked
  // out once by whichever thread asks first, published lock-free, read by all (compute's Lazy).
  static compute::Lazy<std::string, std::vector<std::pair<std::uint32_t, float>>>& steps() {
    static compute::Lazy<std::string, std::vector<std::pair<std::uint32_t, float>>> table(1 << 16);
    return table;
  }
  // A step worked out (a read of the automaton's memory) and published to every thread; thread-safe.
  // Each state with how deep the turned point lies in its cap (at the centre: within slack(D) of 1).
  const std::vector<std::pair<std::uint32_t, float>>& stepAnswer(const Walker& wk, std::uint32_t p, const std::string& L) {
    const std::string shared = std::to_string(wk.print) + '\t' + std::to_string(p) + '\t' + L;
    if (const auto* v = steps().find(shared)) return *v;
    std::vector<std::pair<std::uint32_t, float>> out;
    if (wk.m->verb(L)) {
      Statement q;
      q.kind = Statement::Query, q.subject.name = stateName(p);
      q.op.terms.push_back(Term{L});
      for (const auto& [d, n] : wk.m->answersDeep(q))
        if (d >= 1.0f - kern::slack(1 << wk.m->qubits()) && n.size() > 1 && n[0] == 'q') out.push_back({std::uint32_t(std::stoul(n.substr(1))), d});
    }
    std::sort(out.begin(), out.end());
    return steps().get(shared, [&] { return out; });
  }
  const std::vector<std::pair<std::uint32_t, float>>& stepped(Walker& wk, std::uint32_t p, const std::string& L) {
    static const std::vector<std::pair<std::uint32_t, float>> none;
    if (!wk.reads.count(L)) return none;   // a word no step of the automaton reads: nothing to look up, nothing kept
    const std::string k = std::to_string(p) + '\t' + L;
    if (const auto it = wk.step.find(k); it != wk.step.end()) return it->second;
    return wk.step[k] = stepAnswer(wk, p, L);
  }
  // How near a state lies to the one before it: how deep its point, turned by "phrase", lies in the cap of that
  // state's phrase (a read of the automaton's memory) -- inside it where the two read words of one phrase, in no cap of
  // it where a new phrase begins. So of readings as deep, the one that reads its words in the fewest, longest phrases
  // is the nearest: "a double stranded molecule held together" is one noun phrase and what is said of it, not a
  // clause ended at "double" and another begun. (Two states' own points, codewords their names pick, lie as near as
  // any two: their inner product chose between such readings by nothing.)
  float nearness(Walker& wk, std::uint32_t p, std::uint32_t q) {
    const std::uint64_t k = std::uint64_t(p) << 32 | q;
    if (const auto it = wk.near.find(k); it != wk.near.end()) return it->second;
    float d = 0.0f;
    if (p < wk.phrase.size() && q < wk.phrase.size() && !wk.phrase[p].empty() && wk.m->verb("phrase")) {
      Statement of;
      of.kind = Statement::Query, of.subject.name = stateName(q);
      of.op.terms.push_back(Term{"phrase"});
      for (const auto& [depth, name] : wk.m->answersDeep(of))
        if (name == wk.phrase[p]) d = std::max(d, depth);
    }
    return wk.near[k] = d;
  }
  // Two states' own points' inner product in the automaton's memory: what chooses between readings as deep and of
  // phrases as long (which star of `a* b*` takes a run of words), so that one reading is read, not every one.
  float closeness(Walker& wk, std::uint32_t p, std::uint32_t q) {
    const std::uint64_t k = std::uint64_t(p) << 32 | q;
    if (const auto it = wk.close.find(k); it != wk.close.end()) return it->second;
    wk.m->learnNow();
    const auto &cp = wk.m->conceptAt_.find(stateName(p)), &cq = wk.m->conceptAt_.find(stateName(q));
    const float d = cp == wk.m->conceptAt_.end() || cq == wk.m->conceptAt_.end() ? 0.0f : wk.m->backend_->inner(cp->second, cq->second);
    return wk.close[k] = d;
  }
  bool ending(Walker& wk, std::uint32_t q) {
    if (const auto it = wk.ends.find(q); it != wk.ends.end()) return it->second;
    Statement t;   // what the state "be": where its fact lands, the cap of "accept"
    t.kind = Statement::Query, t.subject.name = stateName(q);
    t.op.terms.push_back(Term{"be"});
    const std::vector<std::string> is = wk.m->answersAtCentre(t);
    return wk.ends[q] = std::find(is.begin(), is.end(), "accept") != is.end();
  }
 public:
  // The automaton's memory: its steps the facts of a memory of their own, learned as it is first walked.
  Walker& walker(const code::Automaton& a) {
    Walker& wk = walkers_[&a];
    if (!wk.m) {
      std::string prog;
      std::set<std::string> cls;
      for (const auto& [p, L, q] : a.steps) {
        prog += stateName(p) + " " + L + " " + stateName(q) + "\n";
        if (L != "any" && L != "word" && L != "number" && L != "concept" && L != "operator" && L.rfind("w-", 0) != 0) cls.insert(L);
      }
      for (std::size_t q = 0; q < a.accept.size(); ++q)
        if (a.accept[q]) prog += stateName(std::uint32_t(q)) + " be accept\n";
      // each state is of its phrase: the alternative it reads a word of, within the rules that one is read within (a
      // noun phrase of a clause's subject, say) -- a concept of the automaton's memory, its cap what its states land in
      std::map<std::string, std::string> phraseAt;
      wk.phrase.assign(a.states.size(), std::string());
      for (std::size_t q = 1; q < a.states.size(); ++q) {
        const auto& stack = a.states[q].stack;
        if (stack.empty()) continue;
        std::string k;
        for (std::size_t d = 0; d + 1 < stack.size(); ++d)
          k += std::to_string(stack[d].rule) + ',' + std::to_string(stack[d].alt) + ',' + std::to_string(stack[d].elem) + ';';
        k += std::to_string(stack.back().rule) + ',' + std::to_string(stack.back().alt);
        const std::string name = phraseAt.try_emplace(k, "f" + std::to_string(phraseAt.size())).first->second;
        wk.phrase[q] = name;
        prog += stateName(std::uint32_t(q)) + " phrase " + name + "\n";
      }
      wk.m = std::make_unique<Interpreter>(seed_, backend_->another(), std::make_shared<actors::Runtime>(0));
      wk.m->run(prog);
      wk.classes.assign(cls.begin(), cls.end());
      std::set<std::string> all;
      for (const auto& [p, L, q] : a.steps) all.insert(L);
      wk.labels.assign(all.begin(), all.end()), wk.reads.insert(all.begin(), all.end());
      wk.print = a.print;
    }
    return wk;
  }
  // A word's classes as an automaton reads them: those of this memory it is of, else "word"; any word "any"; itself.
  std::vector<std::string> labelsOf(const Walker& wk, const std::string& word) {
    std::string w = word;
    for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::vector<std::string> out = {"any", code::literalOf(w)};
    for (const std::string& c : wk.classes)
      if (c != "word" && is(w, c)) out.push_back(c);
    // a number ("1928", "2.5") is of the class "number": never a verb, nor a word of no class
    const bool number = !w.empty() && std::all_of(w.begin(), w.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) || ch == '.' || ch == ','; }) &&
                        std::isdigit(static_cast<unsigned char>(w[0]));
    if (number) out.push_back("number");
    else if (!is(w, "")) out.push_back("word");
    if (!named(word, false).empty()) out.push_back("concept");   // a word this memory names (code.hpp)
    if (!named(word, true).empty()) out.push_back("operator");
    return out;
  }
  // How deep a word lies in the cap of each label it is read by (an inner product of the grammar memory's): a class,
  // where its point turned by "be" lands in that class's cap; its own word and the open labels (a word of no class, a
  // number, a name, an operator), at its own point -- 1; "any", no cap of the word's at all -- 0.
  const std::map<std::string, float>& depthsOf(Walker& wk, const std::string& word) {
    if (const auto it = wk.deep.find(word); it != wk.deep.end()) return it->second;   // the grammar's: read once a word
    std::map<std::string, float>& out = wk.deep[word];
    std::string w = word;
    for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::map<std::string, float> cls;
    try {
      Statement q;
      q.kind = Statement::Query, q.subject.name = concept_[conceptFound(w)];
      q.op.terms.push_back(Term{"be"});
      if (partAt_.count("be"))
        for (const auto& [d, c] : answersDeep(q)) cls[c] = d;
    } catch (const Unknown&) {
    }
    for (const std::string& L : labelsOf(wk, word))
      out[L] = L == "any" ? 0.0f : cls.count(L) ? cls[L] : 1.0f;
    return out;
  }
  // A rule run forwards (the owner's: an answer said by the grammar, in elliptic CGA): from the start, each state the
  // memory turns the last into -- by any class its steps read -- that says a word: a word of the rule's own, or the next
  // word of the capture it is an element of (`parts`: each top-level capture's words, as they are to be said; the
  // state must read the word as it would in a sentence). Of the sayings that say every part's words whole and end in
  // the cap of "accept", those lying deepest: the mean, over the words said, of each word's inner product with the cap
  // it is said by and of each turned state's with the cap it lands in; of sayings as deep, the one whose states lie
  // nearest each other in turn. Sayings alike in both are all given, each once (no order chooses); none where the rule
  // cannot say them.
  std::vector<std::vector<std::string>> say(const code::Automaton& a, const std::map<std::string, std::vector<std::string>>& parts) {
    Walker& wk = walker(a);
    bounded(wk);
    std::map<std::string, std::size_t> at;
    for (const auto& [n, w] : parts) at[n] = 0;
    std::vector<std::string> out;
    double fit = 0, near = 0, best = 0, nearest = 0;
    std::set<std::vector<std::string>> deepest;
    const std::function<void(std::uint32_t, int)> on = [&](std::uint32_t p, int depth) {
      bool whole = true;
      for (const auto& [n, i] : at) whole = whole && i == parts.at(n).size();
      if (whole && ending(wk, p) && !out.empty()) {
        const double mean = fit / double(out.size()), meanNear = near / double(out.size());
        if (deepest.empty() || mean > best || (mean == best && meanNear > nearest)) deepest = {out}, best = mean, nearest = meanNear;
        else if (mean == best && meanNear == nearest) deepest.insert(out);
      }
      if (depth > 64) return;
      std::map<std::uint32_t, float> next;   // each state turned into, as deep as it lands at most
      for (const std::string& L : wk.labels)
        for (const auto& [q, d] : stepped(wk, p, L))
          if (const auto it = next.find(q); it == next.end() || d > it->second) next[q] = d;
      for (const auto& [q, dq] : next) {
        const code::Automaton::State& st = a.states[q];
        const auto& f = st.stack.back();
        const code::Element& e = a.rules[f.rule]->body->alts[f.alt][f.elem];
        const double dn = closeness(wk, p, q);
        if (!e.word.empty()) {   // the rule's own word, at its own point
          out.push_back(e.word), fit += dq + 1.0, near += dn;
          on(q, depth + 1);
          out.pop_back(), fit -= dq + 1.0, near -= dn;
          continue;
        }
        const auto& top = st.stack.front();
        const std::string& part = a.rules[top.rule]->body->alts[top.alt][top.elem].capture;
        const auto it = at.find(part);
        if (it == at.end() || it->second >= parts.at(part).size()) continue;
        const std::string& w = parts.at(part)[it->second];
        const std::map<std::string, float> ds = depthsOf(wk, w);
        const auto dw = ds.find(st.label);
        if (dw == ds.end()) continue;
        ++it->second, out.push_back(w), fit += dq + dw->second, near += dn;
        on(q, depth + 1);
        --it->second, out.pop_back(), fit -= dq + dw->second, near -= dn;
      }
    };
    on(0, 0);
    return {deepest.begin(), deepest.end()};
  }
  // The present form of a verb: of the forms the memory answers `? form verb` with, the one it says "tense present"
  // of; the verb itself where there is none.
  std::string present(const std::string& verb) {
    Statement q;
    q.kind = Statement::Query, q.askSubject = true, q.object.name = verb;
    q.op.terms.push_back(Term{"form"});
    for (const std::string& f : answersAtCentre(q)) {
      Statement t;
      t.kind = Statement::Query, t.subject.name = f;
      t.op.terms.push_back(Term{"tense"});
      const auto is = answersAtCentre(t);
      if (std::find(is.begin(), is.end(), "present") != is.end()) return f;
    }
    return verb;
  }
  std::vector<std::vector<std::uint32_t>> walk(const code::Automaton& a, const std::vector<std::string>& words) override {
    Walker& wk = walker(a);
    bounded(wk);   // (before a walk: none of its entries is held while it runs)
    const std::size_t n = words.size();
    std::vector<std::map<std::string, float>> deep(n);
    for (std::size_t i = 0; i < n; ++i) deep[i] = depthsOf(wk, words[i]);
    // forward, every state each word may be read at, and the ways there lying deepest: the sum, over the reading's
    // words, of the inner products of each word's point with the cap it is read by and of each turned state with the
    // cap it lands in -- one inner product in the space of the whole reading (each word's its own summand); of ways as
    // deep, the one whose states keep to their phrases longest (nearness: the fewest, longest phrases); of those, the
    // one whose states' points lie nearest each other in turn (the sum of each state's inner product with the next).
    // Ways alike in all three are all kept: no order chooses between them.
    struct Way {
      double fit = 0, near = 0, close = 0;   // how deep the reading lies; how its states keep to their phrases; how near their points lie
      std::set<std::uint32_t> from;
      bool over(const Way& o) const { return fit > o.fit || (fit == o.fit && (near > o.near || (near == o.near && close > o.close))); }
      bool like(const Way& o) const { return fit == o.fit && near == o.near && close == o.close; }
    };
    std::vector<std::map<std::uint32_t, Way>> at(n + 1);
    at[0][0] = {};
    for (std::size_t i = 0; i < n; ++i) {
      for (const auto& [p, wp] : at[i])
        for (const auto& [L, dw] : deep[i])
          for (const auto& [q, dq] : stepped(wk, p, L)) {
            const Way way{wp.fit + dw + dq, wp.near + nearness(wk, p, q), wp.close + closeness(wk, p, q), {p}};
            const auto it = at[i + 1].find(q);
            if (it == at[i + 1].end() || way.over(it->second)) at[i + 1][q] = way;
            else if (way.like(it->second)) it->second.from.insert(p);
          }
      if (at[i + 1].empty()) return {};
    }
    std::set<std::uint32_t> ends;   // the states ending the deepest readings in the cap of "accept"
    Way best;
    for (const auto& [q, w] : at[n])
      if (ending(wk, q)) {
        if (ends.empty() || w.over(best)) ends = {q}, best = w;
        else if (w.like(best)) ends.insert(q);
      }
    std::vector<std::vector<std::uint32_t>> out;   // every reading that deep, back from its end
    std::vector<std::uint32_t> path(n);
    const std::function<void(std::size_t, std::uint32_t)> back = [&](std::size_t i, std::uint32_t q) {
      path[i - 1] = q;
      if (i == 1) return out.push_back(path);
      for (const std::uint32_t p : at[i].at(q).from) back(i - 1, p);
    };
    for (const std::uint32_t q : ends) back(n, q);
    return out;
  }
 private:
  std::string named(const std::string& word, bool op) override {
    try {
      return op ? part_[partFound(word)] : concept_[conceptFound(word)];
    } catch (const Unknown&) {
      return {};
    }
  }
  template <class Map>
  static std::vector<std::string> sortedKeys(const Map& m) {   // a map's names in one order, whatever its history
    std::vector<std::string> out;
    for (const auto& [n, v] : m) out.push_back(n);
    std::sort(out.begin(), out.end());
    return out;
  }
  static std::string key(const Fact& f) {   // its fields, not its bytes (a struct's padding is no part of it)
    std::string k = std::to_string(f.s) + ' ' + std::to_string(f.o);
    for (int t = 0; t < f.n; ++t) k += ' ' + std::to_string(f.turn[t].part) + (f.turn[t].back ? "^" : "");
    return k;
  }

  // ---- names: made by writes, found by reads
  std::uint32_t conceptMade(const std::string& n) {
    if (auto it = conceptAt_.find(n); it != conceptAt_.end()) return it->second;
    if (auto it = conceptAlias_.find(n); it != conceptAlias_.end()) return it->second;
    conceptAt_.emplace(n, std::uint32_t(concept_.size())), concept_.push_back(n), lexicons_ = false, settled_ = false, ordered_ = false;
    return std::uint32_t(concept_.size() - 1);
  }
  std::uint32_t partMade(const std::string& n) {
    if (auto it = partAt_.find(n); it != partAt_.end()) return it->second;
    if (auto it = partAlias_.find(n); it != partAlias_.end()) return it->second;
    const std::uint32_t at = std::uint32_t(part_.size());   // an operator is its facts' rotations: a name, no spheres
    partAt_.emplace(n, at), part_.push_back(n), lexicons_ = false, settled_ = false, ordered_ = false;
    return at;
  }
  // The canonical order (the owner's rule: no store holds a source's clauses in order): names sorted, the memory's
  // rows and every index remapped to them, the facts sorted by subject, turns and object -- each concept's facts
  // together. What the memory holds, learns and keeps then depends on what was written, not on the order it came in.
  void canonical() {
    if (ordered_) return;
    auto order = [](const std::vector<std::string>& names) {   // old place of each new place, and new of each old
      std::vector<std::uint32_t> from(names.size()), to(names.size());
      for (std::uint32_t i = 0; i < from.size(); ++i) from[i] = i;
      std::sort(from.begin(), from.end(), [&](std::uint32_t a, std::uint32_t b) { return names[a] < names[b]; });
      for (std::uint32_t i = 0; i < from.size(); ++i) to[from[i]] = i;
      return std::make_pair(from, to);
    };
    const auto [cFrom, cTo] = order(concept_);
    const auto [pFrom, pTo] = order(part_);
    auto rows = [](auto& v, std::size_t width, const std::vector<std::uint32_t>& from) {
      auto out = v;
      for (std::size_t i = 0; i < from.size(); ++i) std::copy(&v[from[i] * width], &v[from[i] * width] + width, &out[i * width]);
      v.swap(out);
    };
    if (given_.of(concept_.size())) {   // a geometry taken: every row moved with its name
      const std::size_t D = given_.dims();
      rows(given_.point, D, cFrom), rows(given_.radius, 1, cFrom), rows(given_.wide, 1, cFrom);
    }
    auto names = [](std::vector<std::string>& v, std::unordered_map<std::string, std::uint32_t>& at, const std::vector<std::uint32_t>& from) {
      std::vector<std::string> out(v.size());
      for (std::size_t i = 0; i < from.size(); ++i) out[i] = std::move(v[from[i]]);
      v.swap(out), at.clear();
      for (std::uint32_t i = 0; i < v.size(); ++i) at.emplace(v[i], i);
    };
    names(concept_, conceptAt_, cFrom), names(part_, partAt_, pFrom);
    for (auto& [n, i] : conceptAlias_) i = cTo[i];
    for (auto& [n, j] : partAlias_) j = pTo[j];
    auto fact = [&](Fact& f) {
      f.s = cTo[f.s], f.o = cTo[f.o];
      for (int t = 0; t < f.n; ++t) f.turn[t].part = pTo[f.turn[t].part];
    };
    auto before = [](const Fact& a, const Fact& b) {
      if (a.s != b.s) return a.s < b.s;
      for (int t = 0; t < std::min(a.n, b.n); ++t) {
        if (a.turn[t].part != b.turn[t].part) return a.turn[t].part < b.turn[t].part;
        if (a.turn[t].back != b.turn[t].back) return b.turn[t].back;
      }
      if (a.n != b.n) return a.n < b.n;
      return a.o < b.o;
    };
    for (auto* v : {&facts_, &compiledFacts_, &fresh_, &held_}) {
      for (Fact& f : *v) fact(f);
      std::sort(v->begin(), v->end(), before);
    }
    for (auto& [n, c] : defs_)
      for (Turns& t : c)
        for (Turn& x : t) x.part = pTo[x.part];
    for (auto& [n, p] : compiled_) p = pTo[p];
    seen_.clear();
    for (const Fact& f : facts_) seen_.insert(key(f));
    denied_.clear();
    if (const auto no = partAt_.find("!"); no != partAt_.end())
      for (const Fact& f : facts_)
        for (int t = 0; t + 1 < f.n; ++t)
          if (f.turn[t + 1].part == no->second && !f.turn[t].back && !f.turn[t + 1].back)
            denied_.insert(deniedKey(f.turn[t].part, f.s));
    ordered_ = true, lexicons_ = false, settled_ = false;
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
    if (auto it = conceptAlias_.find(n); it != conceptAlias_.end()) return it->second;
    lexicons();
    const std::uint32_t i = concept_.empty() ? kNone : concepts_.find(n);
    if (i == kNone) throw Unknown{n};
    return i;
  }
  std::uint32_t partFound(const std::string& n) const {
    if (auto it = partAt_.find(n); it != partAt_.end()) return it->second;
    if (auto it = partAlias_.find(n); it != partAlias_.end()) return it->second;
    if (n[0] != '!' && n[0] != '@') {   // a role is its name; a verb or a modifier, the name nearest it
      lexicons();
      const std::uint32_t i = verbNames_.empty() ? kNone : verbs_.find(n);
      if (i != kNone) return partAt_.at(verbNames_[i]);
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
  // A definition: the operator as written -- or the best chain reasoning finds between two concepts. Says what it is,
  // or why there is none: a name the memory holds as a verb of its own is not taken over (#13: "kill := cause . cause"
  // hid every fact of kill), nor is a definition through itself (it compiles to nothing).
  std::string define(const Statement& s) {
    if (partAt_.count(s.name) && !compiled_.count(s.name) && !defs_.count(s.name))
      return "cannot define " + s.name + ": it is a verb of the memory's own";
    if (!s.reasoned && mentions(s.op, s.name)) return "cannot define " + s.name + " through itself";
    Chain c;
    if (s.reasoned) {
      const auto found = reason(s);
      if (found.empty()) return s.name + ": no chain from " + s.subject.name + " to " + s.object.name;
      c = found.front().chain;
    } else {
      c = chain(s.op, [&](const std::string& n) { return partMade(n); });
    }
    defs_[s.name] = std::move(c);
    learned_ = false, settled_ = false, asTaken_ = false;   // compiled at the next learning
    return s.name + " := " + said(defs_.at(s.name));
  }
  static bool mentions(const Operator& op, const std::string& name) {
    for (const Term& t : op.terms)
      if (t.inner ? mentions(*t.inner, name) : t.verb == name) return true;
    return false;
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
    if (seen_.insert(key(f)).second) facts_.push_back(f), fresh_.push_back(f), learned_ = false, ordered_ = false, asTaken_ = false;
    return f;
  }
  // The program that loads a concept: its cap and modifiers' turns -- or its query run, snapped to its answer.
  prog::Program loads(const Concept& c, bool compiled = false) {
    prog::Program p;
    if (c.query) {
      p = readProgram(*c.query, compiled);
      p.push_back({prog::Op::Snap});
      return p;
    }
    p.push_back({prog::Op::Load, conceptFound(c.name)});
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
      prog::Program p = loads(s.object, compiled);
      append(p, inverse(readChain(s.op, compiled)));
      p.push_back({prog::Op::Ask});
      return p;
    }
    prog::Program p = loads(s.subject, compiled);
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
    return backend_->run(reused(p));
  }
  // A turn by a skill reasoning fused, reused (never composed into facts): its terms in turn, each through the cap the
  // point lies deepest in (Ask, Snap: as a read goes through a definition) -- its versors composed as the read goes.
  // Undone, its terms undone in reverse. A skill's term a skill itself: reused in its turn.
  prog::Program reused(const prog::Program& p) const {
    bool any = false;
    for (const prog::Instr& in : p)
      if (in.op == prog::Op::Turn && in.at < part_.size() && fused(part_[in.at]) && defs_.count(part_[in.at]) && !compiled_.count(part_[in.at])) any = true;
    if (!any) return p;
    prog::Program out;
    for (const prog::Instr& in : p) {
      const bool skill = in.op == prog::Op::Turn && in.at < part_.size() && fused(part_[in.at]) && defs_.count(part_[in.at]) && !compiled_.count(part_[in.at]);
      if (!skill) {
        out.push_back(in);
        continue;
      }
      Chain c = defs_.at(part_[in.at]);
      if (in.back) {
        std::reverse(c.begin(), c.end());
        for (Turns& t : c) t = inverse(t);
      }
      append(out, c);
    }
    return reused(out);
  }
  // The memory settled before reads: the facts written since learned into it (only what they touch moves: the
  // backend's learn), or -- taken from a capsule and not written since -- its geometry given as it was kept.
  void learnNow() {
    canonical();
    if (!learned_) {
      compileDefinitions();
      canonical();   // a compiled definition: a new part, new facts
      given_ = Geometry{};
      backend_->learn(concept_, part_, everything(), false);
      learned_ = settled_ = true, backend_->reader = this;
    } else if (!settled_ || backend_->reader != this) {
      if (given_.of(concept_.size())) {
        compileDefinitions();   // (a definition's facts follow from the facts kept)
        canonical();
        backend_->take(concept_, part_, everything(), given_);
      } else {
        backend_->learn(concept_, part_, everything(), false);
      }
      settled_ = true, backend_->reader = this;
    }
    fresh_.clear();
  }
  // What learning learns: the facts written and the definitions' compiled facts.
  std::vector<Fact> everything() const {
    std::vector<Fact> all = facts_;
    all.insert(all.end(), compiledFacts_.begin(), compiledFacts_.end());
    return all;
  }
  // Each definition compiled into an operator of its own: the facts its terms compose (the subject of the first's,
  // through each term's object, to the last's), each a fact of the definition's own part, learned with the rest. Never
  // kept: an image keeps the facts written, and these follow from them. A definition no facts compose into is read
  // through its terms alone.
  //
  // Incremental (the owner's: as meaning grows): what was composed is kept between calls, with the chain each
  // definition was composed as. A definition composed before and unchanged composes only the paths through a fact new
  // since (fresh_: written or composed since the last learning) -- that fact's pairs extended right through the later
  // terms and left through the earlier ones, so what is composed is what a whole composition would give. A definition
  // new or said again (#13: it composes as it now says) is composed whole, its old facts let go; a memory taken whole
  // (compileWhole_) is composed whole.
  static bool sameChain(const Chain& a, const Chain& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
      if (!std::equal(a[i].begin(), a[i].end(), b[i].begin(), b[i].end(), [](const Turn& x, const Turn& y) { return x.part == y.part && x.back == y.back; }))
        return false;
    return true;
  }
  void compileDefinitions() {
    using Pairs = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
    std::unordered_set<std::string> had;
    for (const Fact& f : compiledFacts_) had.insert(key(f));
    // what stays: every definition composed before as it is now said -- unless the memory is to be composed whole
    std::unordered_set<std::string> kept;
    if (!compileWhole_)
      for (const auto& [n, c] : defs_)
        if (const auto it = composedAs_.find(n); it != composedAs_.end() && sameChain(it->second, c) && compiled_.count(n)) kept.insert(n);
    {
      std::unordered_set<std::uint32_t> keptParts;
      for (const std::string& n : kept) keptParts.insert(compiled_.at(n));
      std::vector<Fact> stay;
      for (const Fact& f : compiledFacts_)
        if (f.n == 1 && keptParts.count(f.turn[0].part)) stay.push_back(f);
      compiledFacts_ = std::move(stay);
    }
    std::unordered_set<std::string> made, now(kept.begin(), kept.end());   // now: the definitions composed as they stand
    for (const Fact& f : compiledFacts_) made.insert(key(f));
    // the facts by what they say (FactIndex: a router on the versor's grade, a skip list in each) -- all of them, and
    // those new since the last learning; a compiled fact joins both as it is made
    FactIndex said, fresh;
    for (const Fact& f : facts_) said.add(f.turn, f.n, f.s, f.o);
    for (const Fact& f : compiledFacts_) said.add(f.turn, f.n, f.s, f.o);
    for (const Fact& f : fresh_) fresh.add(f.turn, f.n, f.s, f.o);
    const auto termKey = [](const Turns& t) {
      std::string k;
      for (const Turn& x : t) k += std::to_string(x.part) + (x.back ? "^ " : " ");
      return k;
    };
    const auto look = [&](const FactIndex& ix, const Turns& t) {   // a term's pairs, either way it is said
      Pairs out;
      const Turns back = inverse(t);
      if (const auto* p = ix.find(t.data(), int(t.size()))) out = *p;
      const bool same = std::equal(t.begin(), t.end(), back.begin(), back.end(), [](const Turn& x, const Turn& y) { return x.part == y.part && x.back == y.back; });
      if (!same)
        if (const auto* p = ix.find(back.data(), int(back.size())))
          for (const auto& [a, b] : *p) out.push_back({b, a});
      return out;
    };
    // in passes, each in one order, run to run, until a pass composes nothing more: a definition through another
    // (eat . hold.fill) composes once that other's facts are there, whatever order their names come in
    for (int pass = 0; pass <= kFusedTerms; ++pass) {
      bool more = false;
      // a pass's term lookups, once each for every definition that has the term
      std::unordered_map<std::string, Pairs> allOf, freshOf;
      std::unordered_map<std::string, std::unordered_multimap<std::uint32_t, std::uint32_t>> bySubject, byObject;
      const auto all = [&](const Turns& t) -> const Pairs& {
        auto [it, f] = allOf.try_emplace(termKey(t));
        if (f) it->second = look(said, t);
        return it->second;
      };
      const auto onward = [&](const Turns& t) -> const std::unordered_multimap<std::uint32_t, std::uint32_t>& {
        auto [it, f] = bySubject.try_emplace(termKey(t));
        if (f)
          for (const auto& [a, b] : all(t)) it->second.emplace(a, b);
        return it->second;
      };
      const auto backward = [&](const Turns& t) -> const std::unordered_multimap<std::uint32_t, std::uint32_t>& {
        auto [it, f] = byObject.try_emplace(termKey(t));
        if (f)
          for (const auto& [a, b] : all(t)) it->second.emplace(b, a);
        return it->second;
      };
      // pairs (first, at) composed through the terms from `from` on to the last
      const auto right = [&](const Chain& c, Pairs through, std::size_t from) {
        for (std::size_t k = from; k < c.size() && !through.empty(); ++k) {
          const auto& step = onward(c[k]);
          Pairs next;
          for (const auto& [x, z] : through) {
            const auto [lo, hi] = step.equal_range(z);
            for (auto it = lo; it != hi; ++it) next.push_back({x, it->second});
          }
          std::sort(next.begin(), next.end()), next.erase(std::unique(next.begin(), next.end()), next.end());
          through = std::move(next);
        }
        return through;
      };
      for (const std::string& n : sortedKeys(defs_)) {
        if (fused(n)) continue;   // a skill reasoning fused is reused through its terms (reused): never composed
        const Chain& c = defs_.at(n);
        const bool before = now.count(n) > 0;   // composed before: only the paths through a new fact
        Pairs through;
        if (!before) {
          through = right(c, all(c.front()), 1);
        } else {
          for (std::size_t i = 0; i < c.size(); ++i) {
            auto [it, f] = freshOf.try_emplace(termKey(c[i]));
            if (f) it->second = look(fresh, c[i]);
            if (it->second.empty()) continue;
            Pairs part = right(c, it->second, i + 1);   // (x at term i, the last's object)
            for (std::size_t k = i; k-- > 0 && !part.empty();) {   // back through the earlier terms
              const auto& step = backward(c[k]);
              Pairs next;
              for (const auto& [x, z] : part) {
                const auto [lo, hi] = step.equal_range(x);
                for (auto it2 = lo; it2 != hi; ++it2) next.push_back({it2->second, z});
              }
              std::sort(next.begin(), next.end()), next.erase(std::unique(next.begin(), next.end()), next.end());
              part = std::move(next);
            }
            through.insert(through.end(), part.begin(), part.end());
          }
        }
        through.erase(std::remove_if(through.begin(), through.end(), [](const auto& p) { return p.first == p.second; }), through.end());
        if (through.empty()) continue;   // composing nothing (new) yet: perhaps in a later pass
        const std::uint32_t part = compiled_.count(n) ? compiled_.at(n) : partMade(n);
        compiled_[n] = part;
        if (!before) now.insert(n), composedAs_[n] = c;
        for (const auto& [x, y] : through) {
          Fact f;
          f.s = x, f.o = y, f.n = 1, f.turn[0] = {part, false};
          if (!made.insert(key(f)).second) continue;
          more = true;
          compiledFacts_.push_back(f), said.add(f.turn, f.n, f.s, f.o), fresh.add(f.turn, f.n, f.s, f.o), ordered_ = false;
          if (!had.count(key(f))) fresh_.push_back(f);   // composed for the first time: learned until known
        }
      }
      if (!more) break;
    }
    compileWhole_ = false;
    for (auto it = composedAs_.begin(); it != composedAs_.end();)   // (a definition gone: what it was composed as too)
      it = defs_.count(it->first) ? std::next(it) : composedAs_.erase(it);
    // composing nothing now: read through its terms alone -- but a fused operator read on from a capsule keeps what it
    // learned, its facts let go with the capsule
    for (const std::string& n : sortedKeys(defs_))
      if (!now.count(n)) compiled_.erase(n);
  }

  // A query run, its answers without the concept it asks about: a composition goes through the concepts between its
  // terms, and the machine's Ask leaves out only the last of them -- so "lion cure ?" once answered lion (#15).
  prog::Run answers(const Statement& s, const prog::Program& p) {
    prog::Run r = runs(p);
    // the concept the program loads -- through a query fed on, its own: a query never answers what it asked about (#15),
    // however it was written ((penicillin kill ?) cause ? and penicillin (kill . cause) ? are one program)
    const Concept* asked = &(s.askSubject ? s.object : s.subject);
    while (asked->query) asked = asked->query->askSubject ? &asked->query->object : &asked->query->subject;
    if (!r.ok) return r;
    const std::uint32_t self = conceptFound(asked->name);
    r.ranked.erase(std::remove_if(r.ranked.begin(), r.ranked.end(), [&](const auto& a) { return a.second == self; }), r.ranked.end());
    r.ok = !r.ranked.empty() && r.ranked.front().first > 0;
    return r;
  }
  // ---- the reasoning engine: the chains of operators from one concept to another, through the memory's concepts --
  // level by level, each verb either way; a step to every cap the turned point lies in (a verb of many objects is
  // followed to each, #14: the caps are what the facts say, so each is an answer); the
  // deepest chains there are (the product of their steps' depths), as long as kTurns at most -- a level searched
  // while a path on it lies deeper than the deepest chain found (a step's depth is at most 1, so a longer chain is never
  // deeper than its path so far) -- those at least half as deep as the deepest kept, the shortest first, then by depth
  // and those that take s's whole cap inside o's first.
  static constexpr std::size_t kChains = 8;   // the deepest chains measured
  struct Found {
    Chain chain;
    float depth = 1;    // how deep each step lands, the product: the chain's own confidence from s's centre
    bool whole = false;   // the chain takes s's whole cap inside o's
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
    float best = 0;   // the deepest chain found so far
    struct Step {
      std::uint32_t to = kNone;
      float depth = 0;
      std::size_t op = 0;
    };
    for (int level = 0; level < kTurns && !frontier.empty(); ++level) {
      // each concept of the level on its own actor, all at once: each verb, either way, from it
      std::vector<actors::Future<std::vector<Step>>> expanded;
      for (const Path& at : frontier)
        expanded.push_back(rt_->ask<Expanding>(expanded.size() % readers(), [this, &ops, from = at.at](Expanding&) {
          std::vector<Step> steps;   // each verb, either way: a step to every cap the turned point lies in
          for (std::size_t k = 0; k < ops.size(); ++k) {
            const prog::Run r = runs({{prog::Op::Load, from}, {prog::Op::Turn, ops[k].part, ops[k].back}, {prog::Op::Ask}});
            if (!r.ok) continue;
            for (const auto& [depth, c] : r.ranked) steps.push_back({c, depth, k});
          }
          return steps;
        }));
      std::unordered_map<std::uint32_t, Path> next;   // each concept this level reaches: by its deepest step
      for (std::size_t f = 0; f < frontier.size(); ++f) {
        const Path& at = frontier[f];
        const std::vector<Step> steps = expanded[f].get();
        for (std::size_t k = 0; k < steps.size(); ++k) {
          const std::uint32_t c = steps[k].to;
          Path step{c, at.chain, at.depth * steps[k].depth};
          step.chain.push_back({ops[steps[k].op]});
          if (c == to) best = std::max(best, step.depth), chains.push_back(std::move(step));   // arrived
          else if (!reached.count(c)) {
            auto it = next.find(c);
            if (it == next.end()) next.emplace(c, std::move(step));
            else if (step.depth > it->second.depth) it->second = std::move(step);
          }
        }
      }
      // the beam: of the concepts the level reached, the deepest -- as many as the operators a concept is tried by --
      // and only those deeper than the deepest chain found; only those kept are reached (one cut may be reached again,
      // by a deeper way)
      frontier.clear();
      for (auto& [c, p] : next)
        if (p.depth > best) frontier.push_back(std::move(p));
      std::sort(frontier.begin(), frontier.end(), [](const Path& a, const Path& b) { return a.depth > b.depth || (a.depth == b.depth && a.at < b.at); });
      if (frontier.size() > ops.size()) frontier.resize(ops.size());
      for (const Path& p : frontier) reached.insert(p.at);
      std::sort(frontier.begin(), frontier.end(), [](const Path& a, const Path& b) { return a.at < b.at; });   // in one order, run to run
    }
    std::stable_sort(chains.begin(), chains.end(), [](const Path& a, const Path& b) { return a.depth > b.depth; });
    if (chains.size() > kChains) chains.resize(kChains);
    std::vector<Found> found;
    for (Path& c : chains) {
      prog::Program p = loads(s.subject);
      append(p, c.chain);
      append(p, inverse(modTurns(s.object, false)));
      p.push_back({prog::Op::Test, to});
      const prog::Run r = runs(p);
      found.push_back({std::move(c.chain), c.depth, r.ok && r.depth > 0 && r.whole});
    }
    // of the chains at least half as deep as the deepest, the shortest first (a definition's compiled operator, one step,
    // before the way it composes); then those that take s's whole cap inside o, then by their steps' depths
    found.erase(std::remove_if(found.begin(), found.end(), [&](const Found& f) { return f.depth < 0.5f * best; }), found.end());
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
      if (a.chain.size() != b.chain.size()) return a.chain.size() < b.chain.size();
      return a.whole != b.whole ? a.whole : a.depth > b.depth;
    });
    return found;
  }
  bool deniedHere(const Statement& s) const {
    return !s.subject.query && denied_.count(deniedKey(partFound(s.op.terms[0].verb), conceptFound(s.subject.name)));
  }
  static std::string share(float v) {
    char d[16];
    std::snprintf(d, sizeof d, "%.2f", double(v));
    return d;
  }
  // A query's answers, deepest first -- at most three, each above 0 -- by depth.
  std::vector<std::pair<float, std::uint32_t>> answered(const Statement& s, std::size_t most = 3) {
    std::vector<std::pair<float, std::uint32_t>> out;
    prog::Run r = answers(s, readProgram(s));
    if (!r.ok && !compiled_.empty()) r = answers(s, readProgram(s, true));   // where the terms find nothing: compiled
    if (!r.ok) return out;
    // what the memory denies is not an answer: a query of one verb leaves out a concept it holds the verb's denial of
    // ("dog chase! cat": what the dog chases is not the cat)
    const Concept& asked = s.askSubject ? s.object : s.subject;
    const bool one = s.op.terms.size() == 1 && !s.op.terms[0].inner && !s.op.terms[0].denied && s.op.terms[0].role.empty() &&
                     !asked.query && asked.mods.empty() && partAt_.count("!") && partAt_.count(s.op.terms[0].verb);
    const auto denied = [&](std::uint32_t a) {
      if (!one) return false;
      Fact f;
      const std::uint32_t x = conceptFound(asked.name);
      f.s = s.askSubject ? a : x, f.o = s.askSubject ? x : a, f.n = 2;
      f.turn[0] = {partAt_.at(s.op.terms[0].verb), false}, f.turn[1] = {partAt_.at("!"), false};
      return seen_.count(key(f)) > 0;
    };
    for (std::size_t i = 0; i < r.ranked.size() && out.size() < most && r.ranked[i].first > 0; ++i)
      if (!denied(r.ranked[i].second)) out.push_back(r.ranked[i]);
    return out;
  }
  std::string statement(const Statement& s) {
    switch (s.kind) {
      case Statement::Code: return {};
      case Statement::Define: {
        const std::string said = define(s);
        return s.reasoned || said.rfind("cannot ", 0) == 0 ? said : std::string();   // what reasoning grew is said, and a refusal
      }
      case Statement::Reason: {
        const auto found = reason(s);
        if (found.empty()) return "no chain";
        std::string out;
        for (std::size_t i = 0; i < found.size() && i < 3; ++i)
          out += (i ? "; " : "") + said(found[i].chain) + " (depth " + share(found[i].depth) + (found[i].whole ? ", whole)" : ", in part)");
        return out;
      }
      case Statement::Fact: write(s); return {};
      case Statement::Learn: learnNow(); return {};
      case Statement::Space: return std::to_string(qubits()) + " qubits, " + std::to_string(1 << qubits()) + " dimensions";
      case Statement::Query: {
        const auto found = answered(s);
        if (found.empty()) return "nothing on that";
        std::string out;
        for (std::size_t i = 0; i < found.size(); ++i) {
          char d[16];
          std::snprintf(d, sizeof d, " (%.2f)", double(found[i].first));
          out += (i ? ", " : "") + concept_[found[i].second] + d;
        }
        return out;
      }
      case Statement::Test: {
        float depth[2] = {-1, -1};
        const prog::Run yes = runs(readProgram(s));
        if (yes.ok) depth[0] = yes.depth;
        if (depth[0] <= 0 && !compiled_.empty())   // where the terms find nothing: compiled
          if (const prog::Run c = runs(readProgram(s, true)); c.ok) depth[0] = std::max(depth[0], c.depth);
        // the denial: a test of one verb, said not so -- only where the memory denies that verb of the test's subject.
        // One part is every verb's denial: a point it turns where nothing was denied lands anywhere, and its depth says
        // nothing (#10). (Not of its object either: "bird eat! stone" does not say that a lion does not eat stone.)
        if (s.op.terms.size() == 1 && !s.op.terms[0].inner && !s.op.terms[0].denied && !defs_.count(s.op.terms[0].verb) &&
            partAt_.count("!") && deniedHere(s)) {
          Statement no = s;
          no.op.terms[0].denied = true;
          const prog::Run r = runs(readProgram(no));
          if (r.ok) depth[1] = r.depth;
        }
        if (depth[1] > 0 && depth[1] > depth[0]) return "no";   // inside the denial's cap, and deeper than the verb's
        return depth[0] > 0 ? "yes" : "unknown";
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
        case prog::Op::Keep: out += "Keep"; break;
        case prog::Op::Meet: out += "Meet"; break;
        case prog::Op::Union: out += "Union"; break;
        case prog::Op::SnapAll: out += "SnapAll"; break;
        case prog::Op::Check: out += "Check " + concept_[i.at]; break;
        case prog::Op::CheckAny: out += "CheckAny " + concept_[i.at]; break;
      }
    }
    return out;
  }
};

}  // namespace synaptic
