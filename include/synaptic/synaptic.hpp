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
// engine's search spreads the concepts a level reaches over a few actors, all at once. A read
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

#include "synaptic/actors.hpp"
#include "synaptic/backend.hpp"
#include "synaptic/code.hpp"
#include "synaptic/syntax.hpp"

namespace synaptic {

namespace net = compute::network;
namespace prog = compute::program;

inline constexpr std::size_t kSteps = 20000000;   // the facts a write's learning takes at most (each both ways)
// The step a new fact is learned from, beside the memory it joins: kStep / e^2 (on 2,000 facts, kStep itself unlearns
// most of the memory, kStep / e^4 learns nothing new; kStep / e^2 learns every new fact and keeps the rest).
inline constexpr float kFreshReach = -2.0f;

using capsule::Turns;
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
  // The memory as a capsule -- the unit of knowledge, meaning only (capsule/capsule.hpp) -- learned and in its canonical
  // order; and a memory taken from one (false, the memory as it was, when the capsule's space is not this machine's).
  capsule::Capsule memory() {
    learnNow();
    canonical();
    capsule::Capsule c;
    c.concepts = concept_, c.operators = part_, c.facts = facts_, c.network = net_;
    c.aliases.assign(conceptAlias_.begin(), conceptAlias_.end()), c.operatorAliases.assign(partAlias_.begin(), partAlias_.end());
    std::sort(c.aliases.begin(), c.aliases.end()), std::sort(c.operatorAliases.begin(), c.operatorAliases.end());
    c.said.resize(concept_.size());
    for (std::size_t i = 0; i < concept_.size(); ++i)
      if (const auto s = said_.find(concept_[i]); s != said_.end() && s->second != concept_[i]) c.said[i] = s->second;
    for (const auto& [n, chain] : defs_) c.definitions.emplace(n, chain);
    for (const auto& [n, part] : compiled_) c.compiled.emplace(n, part);
    return c;
  }
  // ---- the memory within a bound (the owner's: a store keeps at most a thousandth of the text it read)
  // A memory learns in a space the bound can hold: it grows a qubit only while its concepts and operators, at a byte a
  // coordinate, would still fit in `bytes` (0: no bound).
  void bound(std::size_t bytes) { bound_ = bytes; }
  // What the last bounded() kept: its bytes, its bits, and of the sampled reads (known), how many the whole memory and
  // the capsule answer.
  struct Fit {
    std::size_t bytes = 0;
    int bits = 32;
    std::size_t reads = 0, whole = 0, kept = 0;
    std::size_t held = 0, heldWhole = 0, heldKept = 0;   // ... of those, the reads of what the store already answered
  };
  const Fit& fit() const { return fit_; }
  // The memory as a capsule of at most `bytes`, compressed as far as the source allows (boundedOf).
  capsule::Capsule bounded(std::size_t bytes) {
    capsule::Capsule c = memory();
    std::vector<Fact> facts;
    facts.swap(c.facts);
    const std::vector<std::uint8_t> whole = known(c);
    capsule::Capsule out = boundedOf(std::move(c), std::move(facts), whole, bytes);
    capsule::Capsule back;
    const std::string b = capsule::encode(out);
    const std::vector<std::uint8_t> kept = capsule::decode(b, back) ? known(back) : std::vector<std::uint8_t>{};
    fit_.bytes = b.size(), fit_.bits = out.bits, fit_.reads = whole.size();
    fit_.whole = std::size_t(std::count(whole.begin(), whole.end(), std::uint8_t(1)));
    fit_.kept = std::size_t(std::count(kept.begin(), kept.end(), std::uint8_t(1)));
    fit_.held = std::min(heldReads_, whole.size());
    fit_.heldWhole = std::size_t(std::count(whole.begin(), whole.begin() + std::ptrdiff_t(fit_.held), std::uint8_t(1)));
    fit_.heldKept = kept.size() < fit_.held ? 0 : std::size_t(std::count(kept.begin(), kept.begin() + std::ptrdiff_t(fit_.held), std::uint8_t(1)));
    return out;
  }

 private:
  Fit fit_;
  std::size_t bound_ = 0;
  // `c` (its facts apart, `facts`) within `bytes`: its points and spheres in the fewest bits a coordinate (2, 3, 4, 6,
  // 8, or as floats) that still read every one of the sampled reads the whole memory reads (`whole`); its facts kept
  // while there is room -- all, those it denies (what is said not so), none; where even that does not fit, the most
  // bits that do; then grouped by meaning (grouped).
  capsule::Capsule boundedOf(capsule::Capsule c, std::vector<Fact> facts, const std::vector<std::uint8_t>& whole, std::size_t bytes) {
    int fewest = 32;   // with no fact to tell by, as it is
    for (const int bits : {2, 3, 4, 6, 8}) {
      if (whole.empty()) break;
      c.bits = bits;
      capsule::Capsule back;
      if (capsule::decode(capsule::encode(c), back) && keeps(known(back), whole)) {
        fewest = bits;
        break;
      }
    }
    const auto no = partAt_.find("!");
    std::vector<Fact> denials;
    for (const Fact& f : facts)
      if (no != partAt_.end() && std::any_of(f.turn, f.turn + f.n, [&](const Turn& t) { return t.part == no->second; })) denials.push_back(f);
    for (std::vector<Fact>* kept : {&facts, &denials}) {
      c.bits = fewest, c.facts = *kept;
      if (capsule::encode(c).size() <= bytes) return c;
    }
    c.facts.clear();
    for (const int bits : {32, 8, 6, 4, 3, 2})
      if (bits <= fewest && (c.bits = bits, capsule::encode(c).size() <= bytes)) return c;
    return grouped(bytes);
  }
  // Grouped by meaning, within `bytes`: first the concepts and operators of what the store already answers (held_), then
  // the caps the network holds largest (its neurons that hold the most), each also read by the concepts whose points lie
  // inside it nearest its centre; the operators that turn the sphere furthest -- the roles ("!", "@in") always -- each
  // also read by the operators acting most like it on the kept concepts. How it
  // is kept is found by trying, for the source at hand: the bits a coordinate (2, 3, 4), the share of the room the
  // operators get (an eighth to four fifths), of each room what goes to the caps (operators) and what to the names that
  // read them (all, three quarters, a half), and the operators' spheres -- each its own, or letters of an alphabet of
  // 16, 64 or 256 (compute's alphabetOf: M spheres compose M^4 operators, so each costs its four letters) -- one at a
  // time, each moved to the way that answers most of the sampled reads (known), until none moves. No fact is kept:
  // what they said is in the network.
  capsule::Capsule grouped(std::size_t bytes) {
    const std::size_t C = concept_.size(), P = part_.size(), D = net_.dims(), S = net::kSpheres;
    double namesC = 0, namesP = 0;   // a name's bytes, about: its letters and their lengths
    for (const auto& n : concept_) namesC += double(n.size() + 2);
    for (const auto& n : part_) namesP += double(n.size() + 2);
    const double nameC = C ? namesC / double(C) : 0, nameP = P ? namesP / double(P) : 0;
    // what the store already answers first (held_: its concepts, its operators), then the rest as the network holds it
    std::vector<std::uint8_t> heldC(C), heldP(P);
    for (const Fact& f : held_) {
      heldC[f.s] = heldC[f.o] = 1;
      for (int t = 0; t < f.n; ++t) heldP[f.turn[t].part] = 1;
    }
    std::vector<std::uint32_t> roles, mine, grown, rest;   // grown: the fused operators, reasoning's
    for (std::uint32_t j : net::furthestFirst(net_))
      (part_[j][0] == '!' || part_[j][0] == '@' ? roles : heldP[j] ? mine : fused(part_[j]) ? grown : rest).push_back(j);
    std::vector<std::uint32_t> partOrder = roles;
    for (const auto* v : {&mine, &grown, &rest}) partOrder.insert(partOrder.end(), v->begin(), v->end());
    std::vector<std::uint32_t> largest, others;
    for (std::uint32_t i : net::largestFirst(net_)) (heldC[i] ? largest : others).push_back(i);
    largest.insert(largest.end(), others.begin(), others.end());
    struct Tried {
      capsule::Capsule c;
      double known = -1;
    };
    std::map<std::tuple<int, int, int, int>, Tried> tried;
    const int bitsOf[] = {2, 3, 4};
    const double shareOf[] = {1.0 / 8, 1.0 / 4, 1.0 / 2, 2.0 / 3, 4.0 / 5}, geometryOf[] = {1.0, 0.75, 0.5};
    const std::size_t lettersOf[] = {0, 16, 64, 256};
    const auto attempt = [&](int b, int sh, int g, int l) -> const Tried& {
      auto [at, fresh] = tried.try_emplace({b, sh, g, l});
      if (!fresh) return at->second;
      const int bits = bitsOf[b];
      const std::size_t letters = lettersOf[l];
      const double row = double(net::packedBytes(D, bits) + 1), capBytes = row;
      const double partBytes = letters ? double(S * (letters < 128 ? 1 : 2)) : double(S) * row, alphabet = double(letters) * row;
      capsule::Capsule empty;
      empty.network.qubits = net_.qubits, empty.bits = bits;
      for (const auto& [n, chain] : defs_) empty.definitions.emplace(n, chain);
      const double room = double(bytes) - double(capsule::encode(empty).size()) - 64;
      double pRoom = std::min(double(P) * (partBytes + nameP) + alphabet, room * shareOf[sh]), cRoom = room - pRoom;
      for (int tries = 0; tries < 8 && room > 0; ++tries) {
        const std::size_t K = std::clamp<std::size_t>(std::size_t(cRoom * geometryOf[g] / (capBytes + nameC)), 1, std::max<std::size_t>(C, 1));
        const std::size_t G = std::clamp<std::size_t>(std::size_t(std::max(0.0, pRoom - alphabet) * geometryOf[g] / (partBytes + nameP)),
                                                      std::min(roles.size(), P), P);
        capsule::Capsule c = groupedOf(largest, K, partOrder, G, cRoom - double(K) * (capBytes + nameC),
                                       pRoom - alphabet - double(G) * (partBytes + nameP), bits, letters);
        const std::string b = capsule::encode(c);
        if (b.size() > bytes) {
          const double shrink = double(bytes) / double(b.size()) * 0.97;
          cRoom *= shrink, pRoom *= shrink;
          continue;
        }
        capsule::Capsule back;
        if (!capsule::decode(b, back)) break;
        const std::vector<std::uint8_t> got = known(back);   // what the store already answered first, then the rest
        const auto held = std::min(heldReads_, got.size());
        at->second.known = double(std::count(got.begin(), got.begin() + std::ptrdiff_t(held), std::uint8_t(1))) * double(got.size() + 1) +
                           double(std::count(got.begin(), got.end(), std::uint8_t(1)));
        at->second.c = std::move(c);
        break;
      }
      return at->second;
    };
    int b = 1, sh = 2, g = 0, l = 0;   // from 3 bits, half to the operators, all of each room to its caps, spheres their own
    for (bool moved = true; moved;) {
      moved = false;
      for (int x = 0; x < 4; ++x)
        if (attempt(b, sh, g, x).known > attempt(b, sh, g, l).known) l = x, moved = true;
      for (int x = 0; x < 3; ++x)
        if (attempt(x, sh, g, l).known > attempt(b, sh, g, l).known) b = x, moved = true;
      for (int x = 0; x < 5; ++x)
        if (attempt(b, x, g, l).known > attempt(b, sh, g, l).known) sh = x, moved = true;
      for (int x = 0; x < 3; ++x)
        if (attempt(b, sh, x, l).known > attempt(b, sh, g, l).known) g = x, moved = true;
    }
    return attempt(b, sh, g, l).c;
  }
  // The capsule of the K caps first in `largest` and the G operators first in `partOrder`, each read too by those
  // nearest it while the names' rooms (bytes) hold.
  capsule::Capsule groupedOf(const std::vector<std::uint32_t>& largest, std::size_t K, const std::vector<std::uint32_t>& partOrder,
                             std::size_t G, double cNames, double pNames, int bits, std::size_t letters) {
    const std::vector<std::uint32_t> keptC(largest.begin(), largest.begin() + std::ptrdiff_t(std::min(K, largest.size())));
    const std::vector<std::uint32_t> keptP(partOrder.begin(), partOrder.begin() + std::ptrdiff_t(std::min(G, partOrder.size())));
    capsule::Capsule c;
    c.bits = bits, c.network = net::keptOf(net_, keptC, keptP);
    if (letters) {   // each kept operator's spheres its letters of an alphabet: kept once, each operator four of them
      const net::Alphabet a = net::alphabetOf(net_, keptP, letters);
      const std::size_t D = net_.dims();
      for (std::size_t k = 0; k < a.of.size(); ++k) {
        std::copy(&a.centre[a.of[k] * D], &a.centre[a.of[k] * D] + D, &c.network.mirror[k * D]);
        c.network.mirrorR[k] = a.radius[a.of[k]];
      }
    }
    std::vector<std::uint32_t> cAt(concept_.size(), net::kNone), pAt(part_.size(), net::kNone);   // each old place's new one
    for (std::uint32_t k = 0; k < keptC.size(); ++k) {
      cAt[keptC[k]] = k, c.concepts.push_back(concept_[keptC[k]]);
      const auto said = said_.find(concept_[keptC[k]]);
      c.said.push_back(said != said_.end() && said->second != concept_[keptC[k]] ? said->second : std::string());
    }
    for (std::uint32_t g = 0; g < keptP.size(); ++g) pAt[keptP[g]] = g, c.operators.push_back(part_[keptP[g]]);
    // the concepts kept as where they lie: each not kept, by the one of its facts -- a kept concept at its other end,
    // its operators kept, two turns at most -- whose turned point lies nearest its own; the nearest first, while the
    // names' room holds (each its name, its base, its turns)
    {
      const std::size_t D = net_.dims(), S = net::kSpheres;
      std::vector<std::pair<float, std::uint32_t>> nearest(facts_.size(), {-2.0f, 0});   // each fact's: how near, of which concept
      net::inSpace(net_.qubits, [&](auto l) {
        constexpr int L = decltype(l)::value;
        compute::lanes(facts_.size(), [&](std::size_t i) {
          const Fact& f = facts_[i];
          if (f.n > 2) return;
          const bool forward = cAt[f.s] != net::kNone && cAt[f.o] == net::kNone, backward = cAt[f.o] != net::kNone && cAt[f.s] == net::kNone;
          if (!forward && !backward) return;
          for (int t = 0; t < f.n; ++t)
            if (pAt[f.turn[t].part] == net::kNone) return;
          const std::uint32_t from = forward ? f.s : f.o, to = forward ? f.o : f.s;
          std::vector<float> x(&net_.point[std::size_t(from) * D], &net_.point[std::size_t(from) * D] + D), y(D);
          for (int t = 0; t < f.n; ++t) {
            const Turn& u = f.turn[forward ? t : f.n - 1 - t];
            const bool back = u.back != !forward;
            const float* sp[net::kSpheres];
            float rr[net::kSpheres];
            for (std::size_t k = 0; k < S; ++k) {
              const std::size_t j = std::size_t(u.part) * S + (back ? S - 1 - k : k);
              sp[k] = &net_.mirror[j * D], rr[k] = net_.mirrorR[j];
            }
            net::through<L>(sp, rr, int(S), x.data(), y.data());
            x.swap(y);
          }
          nearest[i] = {net::dot<L>(x.data(), &net_.point[std::size_t(to) * D]), to};
        });
      });
      std::unordered_map<std::uint32_t, std::size_t> best;   // a concept's nearest fact
      for (std::size_t i = 0; i < facts_.size(); ++i)
        if (nearest[i].first > -2.0f) {
          const auto [at, fresh] = best.emplace(nearest[i].second, i);
          if (!fresh && nearest[i].first > nearest[at->second].first) at->second = i;
        }
      std::vector<std::pair<float, std::size_t>> order;
      for (const auto& [o, i] : best) order.push_back({nearest[i].first, i});
      std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
      for (const auto& [near, i] : order) {
        const Fact& f = facts_[i];
        const bool forward = cAt[f.o] == net::kNone;
        const std::uint32_t to = forward ? f.o : f.s;
        const double bytes = double(concept_[to].size() + 8);
        if (cNames < bytes || cAt[to] != net::kNone) continue;
        cNames -= bytes;
        capsule::Derived d;
        d.concept_ = std::uint32_t(c.concepts.size()), d.base = cAt[forward ? f.s : f.o];
        for (int t = 0; t < f.n; ++t) {
          const Turn& u = f.turn[forward ? t : f.n - 1 - t];
          d.turns.push_back({pAt[u.part], forward ? u.back : !u.back});
        }
        cAt[to] = d.concept_;
        c.concepts.push_back(concept_[to]);
        const auto said = said_.find(concept_[to]);
        c.said.push_back(said != said_.end() && said->second != concept_[to] ? said->second : std::string());
        c.network.point.insert(c.network.point.end(), &net_.point[std::size_t(to) * D], &net_.point[std::size_t(to) * D] + D);
        c.network.radius.push_back(net_.radius[to]), c.network.sign.push_back(net_.sign[to]);
        c.derived.push_back(std::move(d));
      }
    }
    // the names read as a kept one: the aliases the memory holds, then those the network groups, nearest first
    std::unordered_map<std::uint32_t, std::vector<std::string>> aliasesOfC, aliasesOfP;
    for (const auto& [n, i] : conceptAlias_) aliasesOfC[i].push_back(n);
    for (const auto& [n, j] : partAlias_) aliasesOfP[j].push_back(n);
    const auto alias = [](capsule::Aliases& out, double& room, const std::string& n, std::uint32_t to) {
      const double b = double(n.size() + 4);
      if (room < b) return false;
      room -= b, out.push_back({n, to});
      return true;
    };
    for (auto& [i, names] : aliasesOfC)
      if (cAt[i] != net::kNone)
        for (const auto& n : names) alias(c.aliases, cNames, n, cAt[i]);
    for (const auto& [i, k] : net::insideKept(net_, keptC)) {
      if (cAt[i] != net::kNone) continue;   // kept as where it lies
      if (!alias(c.aliases, cNames, concept_[i], k)) break;
      cAt[i] = k;
      for (const auto& n : aliasesOfC[i]) alias(c.aliases, cNames, n, k);
    }
    for (auto& [j, names] : aliasesOfP)
      if (pAt[j] != net::kNone)
        for (const auto& n : names) alias(c.operatorAliases, pNames, n, pAt[j]);
    if (!keptC.empty())
      for (const auto& [j, g] : net::alikeParts(net_, partOrder, keptP.size(), keptC)) {
        if (!alias(c.operatorAliases, pNames, part_[j], g)) break;
        pAt[j] = g;
        for (const auto& n : aliasesOfP[j]) alias(c.operatorAliases, pNames, n, g);
      }
    // a definition through the operators kept or read as kept; one through any other, let go
    for (const auto& [n, chain] : defs_) {
      Chain mapped = chain;
      bool all = true;
      for (Turns& t : mapped)
        for (Turn& x : t) all = all && pAt[x.part] != net::kNone, x.part = all ? pAt[x.part] : 0;
      if (all) c.definitions.emplace(n, std::move(mapped));
    }
    for (const auto& [n, part] : compiled_)
      if (pAt[part] != net::kNone && c.definitions.count(n)) c.compiled.emplace(n, pAt[part]);
    capsule::canonical(c);
    return c;
  }
  // What of the memory's learning a capsule answers, read for read as a question reads it: of a sample of its facts
  // (kCheck, drawn evenly), each one way and back, whether its answer comes first (1) or not (0); and of one whose
  // answer has modifiers, whether it comes first read without them (a question does not know them) and whether its
  // modifiers' turn undone takes the point deeper into its cap (how the answer is said) -- the names read as the
  // capsule reads them.
  // The reads a capsule is judged by, as reasoning asks them: what the store already answers (held_: the facts the capsule
  // read on held, the first kCheck / 2), kCheck of the facts drawn evenly, and of those drawn, each one's reasoning a
  // step on where a fact goes on from its object (s v o, o w x: s v w ? -- x), kCheck / 4 at most. So what the store
  // knew stays answered, and the room left goes to what answers most, reasoning included.
  std::vector<Fact> asked() const {
    std::vector<Fact> out(held_.begin(), held_.begin() + std::ptrdiff_t(std::min(held_.size(), net::kCheck / 2)));
    std::unordered_map<std::uint32_t, std::uint32_t> from;   // a concept: a fact said of it
    for (std::uint32_t i = 0; i < facts_.size(); ++i) from.emplace(facts_[i].s, i);
    const std::size_t every = std::max<std::size_t>(1, facts_.size() / net::kCheck);
    std::vector<Fact> on;
    for (std::size_t i = 0; i < facts_.size(); i += every) {
      const Fact& f = facts_[i];
      out.push_back(f);
      const auto next = from.find(f.o);
      if (next == from.end() || on.size() >= net::kCheck / 4) continue;
      const Fact& g = facts_[next->second];
      if (g.o == f.s || g.o == f.o || f.n + g.n > capsule::kTurns) continue;
      Fact chain = f;
      chain.o = g.o;
      for (int t = 0; t < g.n; ++t) chain.turn[chain.n++] = g.turn[t];
      if (f.n == 1 && g.n == 1)   // read as one turn where the two are fused
        if (const auto c = compiled_.find(part_[f.turn[0].part] + "." + part_[g.turn[0].part]); c != compiled_.end())
          chain.n = 1, chain.turn[0] = {c->second, false};
      on.push_back(chain);
    }
    out.insert(out.end(), on.begin(), on.end());
    return out;
  }
  std::vector<std::uint8_t> known(const capsule::Capsule& c) {
    std::vector<std::uint8_t> out;
    Interpreter m(seed_, backend_, rt_);
    if (facts_.empty() || !m.take(c)) return out;
    m.settled_ = false, m.learnNow();
    const auto inM = [&](std::uint32_t i) { return m.conceptAt(concept_[i]); };
    const auto run = [&](std::uint32_t from, const std::vector<Turn>& turns, std::uint32_t to, bool test) {
      prog::Program p{{prog::Op::Load, from}};
      for (const Turn& x : turns) p.push_back({prog::Op::Turn, x.part, x.back});
      p.push_back(test ? prog::Instr{prog::Op::Test, to} : prog::Instr{prog::Op::Ask});
      return m.runs(p);
    };
    const std::vector<Fact> ask = asked();
    const std::size_t heldFacts = std::min(held_.size(), net::kCheck / 2);   // asked() puts them first
    heldReads_ = 0;
    for (std::size_t k = 0; k < ask.size(); ++k) {
      if (k == heldFacts) heldReads_ = out.size();
      const Fact& f = ask[k];
      for (const bool back : {false, true}) {
        const std::uint32_t from = inM(back ? f.o : f.s), to = inM(back ? f.s : f.o);
        std::vector<Turn> turns;   // as the capsule names its operators
        bool all = from != net::kNone && to != net::kNone;
        std::size_t mods = 0;      // the answer's modifiers: the turns undone at the end of the way read
        for (int t = 0; t < f.n && all; ++t) {
          const Turn& x = f.turn[back ? f.n - 1 - t : t];
          const std::uint32_t part = m.partAt(part_[x.part]);
          all = part != net::kNone;
          turns.push_back({part, x.back != back});
          mods = part_[x.part][0] == '+' && turns.back().back ? mods + 1 : 0;
        }
        if (mods == turns.size()) mods = 0;
        out.push_back(0);
        if (!all) {
          if (mods) out.push_back(0), out.push_back(0);
          continue;
        }
        const prog::Run r = run(from, turns, to, false);
        out.back() = r.ok && !r.ranked.empty() && r.ranked.front().second == to;
        if (!mods) continue;
        const std::vector<Turn> bare(turns.begin(), turns.end() - std::ptrdiff_t(mods));
        const prog::Run b = run(from, bare, to, false);
        out.push_back(b.ok && !b.ranked.empty() && b.ranked.front().second == to);
        out.push_back(run(from, turns, to, true).depth > run(from, bare, to, true).depth);
      }
    }
    if (heldFacts >= ask.size()) heldReads_ = out.size();
    return out;
  }
  // Whether `got` answers every one `whole` does.
  static bool keeps(const std::vector<std::uint8_t>& got, const std::vector<std::uint8_t>& whole) {
    if (got.size() != whole.size()) return false;
    for (std::size_t i = 0; i < whole.size(); ++i)
      if (whole[i] && !got[i]) return false;
    return true;
  }
  // A name's place, as written or read as another's (kNone: none).
  std::uint32_t conceptAt(const std::string& n) const {
    if (auto it = conceptAt_.find(n); it != conceptAt_.end()) return it->second;
    if (auto it = conceptAlias_.find(n); it != conceptAlias_.end()) return it->second;
    return net::kNone;
  }
  std::uint32_t partAt(const std::string& n) const {
    if (auto it = partAt_.find(n); it != partAt_.end()) return it->second;
    if (auto it = partAlias_.find(n); it != partAlias_.end()) return it->second;
    return net::kNone;
  }

 public:
  bool take(capsule::Capsule c) {
    if (c.network.qubits < net::kQubits || c.network.qubits > net::kMaxQubits) return false;
    Interpreter next(seed_, backend_, rt_);
    capsule::canonical(c);
    next.concept_ = std::move(c.concepts), next.part_ = std::move(c.operators), next.facts_ = std::move(c.facts);
    next.held_ = next.facts_;
    for (std::uint32_t i = 0; i < next.concept_.size(); ++i) {
      next.conceptAt_.emplace(next.concept_[i], i);
      if (i < c.said.size() && !c.said[i].empty()) next.said_.emplace(next.concept_[i], c.said[i]);
    }
    for (std::uint32_t i = 0; i < next.part_.size(); ++i) next.partAt_.emplace(next.part_[i], i);
    for (auto& [n, i] : c.aliases) next.conceptAlias_.emplace(std::move(n), i);
    for (auto& [n, j] : c.operatorAliases) next.partAlias_.emplace(std::move(n), j);
    for (auto& [n, chain] : c.definitions) next.defs_.emplace(n, std::move(chain));
    for (auto& [n, part] : c.compiled) next.compiled_.emplace(n, part);
    next.net_ = std::move(c.network);
    net::signsFromPoints(next.net_);
    next.ordered_ = false, next.canonical();
    *this = std::move(next);
    return true;
  }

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
  // Whether an answer reads back: the query asked the other way, from the answer, answers first the concept it was
  // asked of. A concept many points land inside answers many reads and reads back to few of them; a fact's answer
  // reads back. (A query through another, or of nothing named, reads back as it is.)
  bool readsBack(const Statement& q, const std::string& answer) {
    if (q.kind != Statement::Query || q.subject.query || q.object.query) return true;
    Statement back = q;
    const std::string asked = q.askSubject ? q.object.name : q.subject.name;
    if (q.askSubject) back.askSubject = false, back.subject = Concept{answer, {}, nullptr}, back.object = q.object;
    else back.askSubject = true, back.object = Concept{answer, {}, nullptr}, back.subject = q.subject;
    const auto found = answersOf(back);
    return !found.empty() && found.front().second == asked;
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
  // Whether a query's answer holds across the whole of the asked concept: run on draws from its cap -- every point its
  // neuron fires on (compute's simulator) -- the answer is the one the draws answer first most, and it led the next by
  // more than two standard errors before kDraft draws.
  // ---- fused operators: the memory's reasoning a step on, grown into operators of its own. Where a fact goes on from
  // its object (s v o, o w x), the two turns are fused into one operator, "v.w": a definition (v . w), compiled at the
  // next learning into a part learned from what the memory composes, and kept in the capsule as any operator is -- so a
  // write read on from it holds it, learns it on from its own facts, and fuses on from it ("v.w.u", kFusedTerms terms at
  // most). Of the facts drawn evenly as a capsule is judged (asked), each one's step on, kCheck / 4 at most a write;
  // what the bound keeps of them is the fit's to choose. Returns how many it fused.
  static constexpr int kFusedTerms = 4;
  static bool fused(const std::string& name) { return name.find('.') != std::string::npos; }
  std::size_t fuse() {
    compileDefinitions(), canonical();
    const std::vector<Fact> all = everything();   // a fused operator's compiled facts too (composed now): it fuses on
    std::unordered_map<std::uint32_t, std::uint32_t> from;   // a concept: a fact said of it
    for (std::uint32_t i = 0; i < all.size(); ++i) from.emplace(all[i].s, i);
    const auto plain = [&](const Turn& t) { const char c = part_[t.part][0]; return !t.back && c != '!' && c != '@' && c != '+'; };
    const std::size_t every = std::max<std::size_t>(1, all.size() / net::kCheck);
    std::size_t made = 0;
    for (std::size_t i = 0; i < all.size() && made < net::kCheck / 4; i += every) {
      const Fact& f = all[i];
      const auto next = from.find(f.o);
      if (f.n != 1 || next == from.end()) continue;
      const Fact& g = all[next->second];
      if (g.n != 1 || g.o == f.s || g.o == f.o || !plain(f.turn[0]) || !plain(g.turn[0])) continue;
      const std::string n = part_[f.turn[0].part] + "." + part_[g.turn[0].part];
      if (std::count(n.begin(), n.end(), '.') >= kFusedTerms || defs_.count(n) || partAt_.count(n)) continue;
      defs_.emplace(n, Chain{{f.turn[0]}, {g.turn[0]}});
      ++made, learned_ = false;
    }
    return made;
  }
  // How one concept is related to another, as the reasoning engine finds it (reason): its deepest chain from the
  // statement's subject to its object, each step its operator as said and the concept it reaches; how deep the chain
  // lands and the share of the subject's cap the simulator finds lands inside the object. No step where either concept
  // is unknown or no chain links them.
  struct Related {
    std::vector<std::pair<std::string, std::string>> steps;   // (the step's operator, the concept it reaches)
    float depth = 0, inside = 0;
  };
  Related related(const Statement& s) {
    Related out;
    std::vector<Found> found;
    try {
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
    out.depth = best.depth, out.inside = best.inside;
    return out;
  }
  bool settled(const Statement& query, const std::string& answer) {
    try {
      learnNow(), lexicons();
      Statement q = query;
      q.sampled = true;
      const prog::Estimate e = simulates(readProgram(q));
      return !e.share.empty() && e.share.front().second == conceptFound(answer) && e.draws < std::size_t(net::kDraft);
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
    if (!fresh && before(spelling, at->second)) at->second = spelling;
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
      ordered_ = false;
    } catch (const Unknown&) {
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
  int qubits() const { return net_.qubits; }   // the memory's space: 2^qubits dimensions, grown as learning needs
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
  std::shared_ptr<Backend> backend_;
  std::shared_ptr<actors::Runtime> rt_;
  net::State net_;
  std::vector<std::string> concept_, part_;
  std::unordered_map<std::string, std::uint32_t> conceptAt_, partAt_;
  // the names read as another's: a concept's within a bound, read as the kept cap its point lay in; an operator's, as
  // the kept one acting most like it
  std::unordered_map<std::string, std::uint32_t> conceptAlias_, partAlias_;
  std::unordered_map<std::string, std::string> said_;        // how a concept is said, where not as its name
  std::unordered_map<std::string, Chain> defs_;              // the definitions, as written or found
  std::unordered_map<std::string, std::uint32_t> compiled_;  // ... those compiled: the part each is learned as
  std::vector<Fact> facts_;                // the facts written, each once
  std::vector<Fact> compiledFacts_;        // the definitions' compiled facts: worked out again at every learning, never kept
  std::vector<Fact> fresh_;                // the facts written since the last learning (learned until known)
  std::vector<Fact> held_;                 // the facts the capsule read on held: what the store answers already, kept first
  std::size_t heldReads_ = 0;              // of known()'s reads, how many are held_'s (they come first)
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
  mutable net::Lexicon concepts_, verbs_;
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
    std::mt19937_64 rng = drawn(n, 'c');
    net::addConcept(net_, rng);
    conceptAt_.emplace(n, std::uint32_t(concept_.size())), concept_.push_back(n), lexicons_ = false, settled_ = false, ordered_ = false;
    return std::uint32_t(concept_.size() - 1);
  }
  std::uint32_t partMade(const std::string& n) {
    if (auto it = partAt_.find(n); it != partAt_.end()) return it->second;
    if (auto it = partAlias_.find(n); it != partAlias_.end()) return it->second;
    std::mt19937_64 rng = drawn(n, 'p');
    const std::uint32_t at = n[0] == '!' || n[0] == '@' ? net::addRole(net_, n, rng) : net::addPart(net_, rng);
    partAt_.emplace(n, at), part_.push_back(n), lexicons_ = false, settled_ = false, ordered_ = false;
    return at;
  }
  // A new name's first point, drawn from its name (and the interpreter's seed): the same whenever it is first written,
  // whatever came before it.
  std::mt19937_64 drawn(const std::string& n, char kind) const {
    std::uint64_t h = 1469598103934665603ull ^ std::uint64_t(kind);   // FNV-1a: the same on every machine
    for (unsigned char c : n) h = (h ^ c) * 1099511628211ull;
    return std::mt19937_64(seed_ * 0x9e3779b97f4a7c15ull ^ h);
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
    const std::size_t D = net_.dims(), S = net::kSpheres;
    rows(net_.point, D, cFrom), rows(net_.radius, 1, cFrom), rows(net_.sign, 1, cFrom);
    rows(net_.mirror, S * D, pFrom), rows(net_.mirrorR, S, pFrom);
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
    const std::uint32_t i = concept_.empty() ? net::kNone : concepts_.find(n);
    if (i == net::kNone) throw Unknown{n};
    return i;
  }
  std::uint32_t partFound(const std::string& n) const {
    if (auto it = partAt_.find(n); it != partAt_.end()) return it->second;
    if (auto it = partAlias_.find(n); it != partAlias_.end()) return it->second;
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
    if (const auto was = defs_.find(s.name); was != defs_.end() && said(was->second) != said(c)) {
      // said again, otherwise: its compiled operator learned anew, from no turn (what it learned of the old composition
      // forgotten, not only no longer taught)
      if (const auto p = compiled_.find(s.name); p != compiled_.end()) {
        net::State fresh;
        fresh.qubits = net_.qubits;
        std::mt19937_64 rng = drawn(s.name + " := " + said(c), 'p');
        net::addPart(fresh, rng);
        const std::size_t D = net_.dims(), S = net::kSpheres;
        std::copy(fresh.mirror.begin(), fresh.mirror.end(), &net_.mirror[std::size_t(p->second) * S * D]);
        std::copy(fresh.mirrorR.begin(), fresh.mirrorR.end(), &net_.mirrorR[std::size_t(p->second) * S]);
      }
    }
    defs_[s.name] = std::move(c);
    learned_ = false, settled_ = false;   // compiled at the next learning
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
    if (seen_.insert(key(f)).second) facts_.push_back(f), fresh_.push_back(f), learned_ = false, ordered_ = false;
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
    canonical();
    if (!learned_ && !facts_.empty()) {
      compileDefinitions();
      canonical();   // a compiled definition: a new part, new facts
      // The memory never learned, or more of it new than learning's check sample (a write of a capsule read on, whose
      // facts it does not keep): the whole learned from a step's first length, its sample mostly the new facts -- and
      // after it, what the store already answered (held_, the first kCheck / 2: few among so many, and so seldom in the
      // sample) learned until each is known again. A few new facts in a learned memory are learned after the whole,
      // until each is known.
      const bool whole = net_.reachPushed == 0 || fresh_.size() > net::kCheck;
      if (whole) net_.reach = net::State{}.reach, net_.reachPushed = 0, net_.reachWay = net::State{}.reachWay;
      int most = net::kMaxQubits;   // within a bound, a space it can hold
      if (bound_)
        while (most > net_.qubits && (concept_.size() + part_.size() * net::kSpheres) * (std::size_t(1) << most) > bound_) --most;
      backend_->learn(net_, everything(), kSteps, seed_, most);
      if (!whole) learnUntilKnown(fresh_);
      else learnUntilAnswered(std::vector<Fact>(held_.begin(), held_.begin() + std::ptrdiff_t(std::min(held_.size(), net::kCheck / 2))));
      learned_ = true, settled_ = false;
    }
    fresh_.clear();
    if (!settled_) backend_->settled(net_), settled_ = true;
  }
  // Facts the whole memory's learning cannot be relied on for, learned until they are known: the facts written since
  // the last learning, or what the store already answered among many new. The whole learning checks itself on a sample
  // of kCheck facts (in a memory larger than that, a fact among these is seldom in it), and its step's length, learned
  // and kept with the memory, has shrunk as far as the memory's first learning took it (exp(reach), down from kStep),
  // so a pass hardly moves anything. So each the memory does not know yet is learned here: kCheck / 2 of them at a
  // time, beside as many of the rest (drawn evenly, so what is known stays known) -- a set small enough that learning
  // checks every fact of it -- from a step of its own (kFreshReach), in the space as it is; the memory's own step then
  // as it was.
  // ... and what the store already answered, after a write of many new facts: learned until known, then until the read
  // itself answers each first, both ways (kAnswered rounds at most) -- learning's known is a likelihood against the
  // kHard caps nearest in signs, where a read asks every cap, and a fact through words thousands of others share is
  // known by the one and still lost to the other.
  static constexpr int kAnswered = 4;
  // A fact's answer said with modifiers is asked without them (a question does not know them), so its bare form -- the
  // fact, the answer's modifiers left off ("plant hormones are chemical signals": plant hormones are signals, as a
  // modifier only narrows) -- is learned beside it where the bare read misses; learned, never kept.
  void learnUntilAnswered(const std::vector<Fact>& these) {
    learnUntilKnown(these);
    for (int round = 0; round < kAnswered && !these.empty(); ++round) {
      backend_->settled(net_);
      std::vector<Fact> wrong;
      for (const Fact& f : these)
        for (const bool back : {false, true})
          if (const Fact b = bare(f, back); !first(f, back) || !first(b, back)) {
            wrong.push_back(f);
            if (b.n != f.n) wrong.push_back(b);
            break;
          }
      if (wrong.empty()) return;
      learnUntilKnown(wrong, true);
    }
  }
  // The fact read one way or back with its answer's modifiers left off: the turns undone at the end of the way read
  // that are modifiers ('+', turned back on the way) -- as known() reads it; the fact as it is where none are.
  Fact bare(const Fact& f, bool back) const {
    int keep = f.n;
    while (keep > 1) {
      const Turn& x = f.turn[back ? f.n - keep : keep - 1];
      if (part_[x.part][0] != '+' || x.back == back) break;
      --keep;
    }
    Fact b = f;
    b.n = std::uint8_t(keep);
    if (back) std::copy(f.turn + (f.n - keep), f.turn + f.n, b.turn);
    return b;
  }
  // Whether the read of a fact (one way or back) answers its other end first, as the memory now is.
  bool first(const Fact& f, bool back) {
    prog::Program p{{prog::Op::Load, back ? f.o : f.s}};
    for (int t = 0; t < f.n; ++t) {
      const Turn& x = f.turn[back ? f.n - 1 - t : t];
      p.push_back({prog::Op::Turn, x.part, x.back != back});
    }
    p.push_back({prog::Op::Ask});
    const prog::Run r = backend_->run(net_, p);
    return r.ok && !r.ranked.empty() && r.ranked.front().second == (back ? f.s : f.o);
  }
  void learnUntilKnown(const std::vector<Fact>& these, bool all = false) {
    std::vector<std::uint8_t> knownBoth(these.size());   // each, both ways, as learning tells it known (all: none)
    compute::lanes(these.size(), [&](std::size_t i) {
      std::uint32_t m[net::kMirrors];
      const Fact& f = these[i];
      const double there = net::loss(net_, f.s, m, spheresOf(f, false, m), f.o), back = net::loss(net_, f.o, m, spheresOf(f, true, m), f.s);
      knownBoth[i] = !all && there > -std::log(2.0) && back > -std::log(2.0);
    });
    std::vector<Fact> unknown;
    for (std::size_t i = 0; i < these.size(); ++i)
      if (!knownBoth[i]) unknown.push_back(these[i]);
    const std::size_t half = net::kCheck / 2;
    for (std::size_t from = 0; from < unknown.size(); from += half) {
      std::vector<Fact> mix(unknown.begin() + std::ptrdiff_t(from), unknown.begin() + std::ptrdiff_t(std::min(unknown.size(), from + half)));
      const std::vector<Fact> all = everything();
      const std::size_t rest = std::min(all.size(), net::kCheck - mix.size());
      for (std::size_t k = 0; k < rest; ++k) mix.push_back(all[k * all.size() / rest]);
      const net::State was = net_;
      net_.reach = net::State{}.reach + kFreshReach, net_.reachPushed = 0, net_.reachWay = net::State{}.reachWay;
      const std::vector<std::uint8_t> reversed = reversesIn(mix, all);   // as the whole memory says, not the mix
      backend_->learn(net_, mix, kSteps, seed_ + from + 1, net_.qubits, &reversed);
      net_.reach = was.reach, net_.reachPushed = was.reachPushed, net_.reachWay = was.reachWay;
    }
  }
  // Which of `facts` have their reverse said in `memory` (o, the same turns, s): those learn no step away (compute's
  // stepAway). A learning of a part of the memory is told so of the whole.
  static std::vector<std::uint8_t> reversesIn(const std::vector<Fact>& facts, const std::vector<Fact>& memory) {
    std::unordered_set<std::string> said;
    for (const Fact& f : memory) said.insert(key(f));
    std::vector<std::uint8_t> out(facts.size());
    for (std::size_t i = 0; i < facts.size(); ++i) {
      Fact r = facts[i];
      std::swap(r.s, r.o);
      out[i] = said.count(key(r)) > 0;
    }
    return out;
  }
  // What learning learns: the facts written and the definitions' compiled facts.
  std::vector<Fact> everything() const {
    std::vector<Fact> all = facts_;
    all.insert(all.end(), compiledFacts_.begin(), compiledFacts_.end());
    return all;
  }
  // Each definition compiled into an operator of its own: the facts its terms compose (the subject of the first's,
  // through each term's object, to the last's), each a fact of the definition's own part, learned with the rest. Worked
  // out again from the facts written at every learning, so a definition said again composes as it now says (#13), and
  // never kept: an image keeps the facts written, and these follow from them. A definition no facts compose into is
  // read through its terms alone.
  void compileDefinitions() {
    std::unordered_set<std::string> had;
    for (const Fact& f : compiledFacts_) had.insert(key(f));
    compiledFacts_.clear();
    std::unordered_set<std::string> made;
    for (const std::string& n : sortedKeys(defs_)) {   // in one order, run to run
      const Chain& c = defs_.at(n);
      auto pairs = [&](const Turns& t) {   // the facts a term says: (subject, object), either way it is said
        std::vector<std::pair<std::uint32_t, std::uint32_t>> out;
        const Turns back = inverse(t);
        auto look = [&](const Fact& f) {
          const Turns ft(f.turn, f.turn + f.n);
          auto same = [&](const Turns& a) {
            return a.size() == ft.size() && std::equal(a.begin(), a.end(), ft.begin(), [](const Turn& x, const Turn& y) { return x.part == y.part && x.back == y.back; });
          };
          if (same(t)) out.push_back({f.s, f.o});
          else if (same(back)) out.push_back({f.o, f.s});
        };
        for (const Fact& f : facts_) look(f);
        for (const Fact& f : compiledFacts_) look(f);   // a step that is itself a compiled operator (a chain reasoning grew)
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
      if (through.empty()) {   // composing nothing now: read through its terms alone -- but a fused operator read on
        if (!fused(n)) compiled_.erase(n);   // from a capsule keeps what it learned, its facts let go with the capsule
        continue;
      }
      const std::uint32_t part = compiled_.count(n) ? compiled_.at(n) : partMade(n);
      compiled_[n] = part;
      for (const auto& [x, y] : through) {
        Fact f;
        f.s = x, f.o = y, f.n = 1, f.turn[0] = {part, false};
        if (!made.insert(key(f)).second) continue;
        compiledFacts_.push_back(f), ordered_ = false;
        if (!had.count(key(f))) fresh_.push_back(f);   // composed for the first time: learned until known
      }
    }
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
  // level by level, each verb either way; a step to each of the caps the turned point lies in deepest (kBranch at most,
  // each at least half as deep as the deepest: a verb of many objects is followed to more than one, #14) -- and the
  // last step to o only where o is the deepest, the step's answer; the
  // deepest chains there are (the product of their steps' depths), as long as kTurns at most -- a level searched
  // while a path on it lies deeper than the deepest chain found (a step's depth is at most 1, so a longer chain is never
  // deeper than its path so far) -- those at least half as deep as the deepest kept, the shortest first, then by depth
  // and by the share of s's cap the simulator finds lands inside o.
  static constexpr int kBranch = 3;
  static constexpr std::size_t kSimulated = 8;   // the deepest chains the simulator measures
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
    float best = 0;   // the deepest chain found so far
    struct Step {
      std::uint32_t to = net::kNone;
      float depth = 0;
    };
    for (int level = 0; level < kTurns && !frontier.empty(); ++level) {
      // each concept of the level on its own actor, all at once: each verb, either way, from it
      std::vector<actors::Future<std::vector<Step>>> expanded;
      for (const Path& at : frontier)
        expanded.push_back(rt_->ask<Expanding>(expanded.size() % readers(), [this, &ops, from = at.at](Expanding&) {
          std::vector<Step> steps(ops.size() * kBranch);
          for (std::size_t k = 0; k < ops.size(); ++k) {
            const prog::Run r = runs({{prog::Op::Load, from}, {prog::Op::Turn, ops[k].part, ops[k].back}, {prog::Op::Ask}});
            if (!r.ok) continue;
            for (int b = 0; b < kBranch && std::size_t(b) < r.ranked.size(); ++b)
              if (r.ranked[b].first > 0 && r.ranked[b].first >= 0.5f * r.ranked.front().first) steps[k * kBranch + b] = {r.ranked[b].second, r.ranked[b].first};
          }
          return steps;
        }));
      std::unordered_map<std::uint32_t, Path> next;   // each concept this level reaches: by its deepest step
      for (std::size_t f = 0; f < frontier.size(); ++f) {
        const Path& at = frontier[f];
        const std::vector<Step> steps = expanded[f].get();
        for (std::size_t k = 0; k < steps.size(); ++k) {
          if (steps[k].to == net::kNone) continue;
          const std::uint32_t c = steps[k].to;
          Path step{c, at.chain, at.depth * steps[k].depth};
          step.chain.push_back({ops[k / kBranch]});
          if (c == to) {   // arrived: only where o is the answer, the cap the step lands deepest in
            if (k % kBranch == 0) best = std::max(best, step.depth), chains.push_back(std::move(step));
          }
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
    if (chains.size() > kSimulated) chains.resize(kSimulated);
    std::vector<Found> found;
    for (Path& c : chains) {
      prog::Program p = loads(s.subject, true);
      append(p, c.chain);
      append(p, inverse(modTurns(s.object, false)));
      p.push_back({prog::Op::Test, to});
      const prog::Estimate e = simulates(p);
      found.push_back({std::move(c.chain), c.depth, e.inside, e.draws});
    }
    // of the chains at least half as deep as the deepest, the shortest first (a definition's compiled operator, one step,
    // before the way it composes); then by its steps' depths and the share of s's cap it takes inside o
    found.erase(std::remove_if(found.begin(), found.end(), [&](const Found& f) { return f.depth < 0.5f * best; }), found.end());
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
      if (a.chain.size() != b.chain.size()) return a.chain.size() < b.chain.size();
      return a.depth * a.inside > b.depth * b.inside || (a.depth * a.inside == b.depth * b.inside && a.depth > b.depth);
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
  // A query's answers, deepest first -- at most three, each above 0 -- by depth; the simulator's by share (`draws`: its
  // draws).
  std::vector<std::pair<float, std::uint32_t>> answered(const Statement& s, std::size_t* draws = nullptr) {
    std::vector<std::pair<float, std::uint32_t>> out;
    if (s.sampled) {
      const prog::Estimate e = simulates(readProgram(s));
      if (draws) *draws = e.draws;
      out.assign(e.share.begin(), e.share.begin() + std::ptrdiff_t(std::min<std::size_t>(e.share.size(), 3)));
      return out;
    }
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
    for (std::size_t i = 0; i < r.ranked.size() && out.size() < 3 && r.ranked[i].first > 0; ++i)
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
          out += (i ? "; " : "") + said(found[i].chain) + " (depth " + share(found[i].depth) + ", " + share(found[i].inside) + " inside, " +
                 std::to_string(found[i].draws) + " draws)";
        return out;
      }
      case Statement::Fact: write(s); return {};
      case Statement::Learn: learnNow(); return {};
      case Statement::Space: learnNow(); return std::to_string(net_.qubits) + " qubits, " + std::to_string(net_.dims()) + " dimensions";
      case Statement::Query: {
        std::size_t draws = 0;
        const auto found = answered(s, &draws);
        if (found.empty()) return "nothing on that";
        std::string out;
        for (std::size_t i = 0; i < found.size(); ++i) {
          char d[16];
          std::snprintf(d, sizeof d, " (%.2f)", double(found[i].first));
          out += (i ? ", " : "") + concept_[found[i].second] + (s.sampled ? " " + share(found[i].first) : std::string(d));
        }
        return s.sampled ? out + " (" + std::to_string(draws) + " draws)" : out;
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
        case prog::Op::Sample: out += "Sample"; break;
      }
    }
    return out;
  }
};

}  // namespace synaptic
