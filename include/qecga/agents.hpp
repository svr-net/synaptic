// qecga/agents.hpp -- synaptic agents: virtual actors, each of one purpose, running micro-programs under one
// deterministic scheduler (the owner, 2026-11-25: "call them agents ... different purpose agents as virtual actor
// synaptic agents, the grammar agent as well").
//
// An agent is an identity (its kind and index, one 32-bit id), the state it alone owns, a mailbox, and its kind's
// programs. Agents talk only by messages, and every message carries elliptic CGA objects. Everything the engine does is
// an agent's program (the Op list below says each kind's ops):
//
//   grammar agents   the grammar's memory, one a worker: a text into facts (OP_SENTENCES, OP_READ, OP_REFER)
//   question agent   a question into the reads it asks (OP_ASK)
//   store agent      the store's files: read (OP_LOAD), a batch's facts kept (OP_KEEP), written (OP_WRITE), a verdict
//                    kept (OP_VERDICT), an earlier format upgraded (OP_UPGRADE)
//   settle agent     a settle: senses parted (OP_PART), the points on S^n (OP_SPHERE) over the sense and concept agents
//   concept agents   in the knowledge's settle on S^n, one family of the kind tree each (live::familiesOf): its points
//                    placed (OP_PLACE); in a qecga Store (the grammar's memory, the nested estimate, qecga_cli), the
//                    capsules each owns: deduce, abduce, interfere (below)
//   sense agents     one sense of a verb on S^n each: its blend (OP_BLEND), lifted (OP_LIFT), split (OP_SPLIT), its
//                    basin's cap test (OP_BASIN)
//   answer agent     a question answered on S^n (OP_NAMES, OP_SPHERE), its candidates chosen
//                    (OP_ANSWER_STEP), an answer judged by meaning (OP_JUDGE)
//
// What the agents read and do not own -- the store's capsules as loaded, the grammar's lexicon -- they read as it stood
// when the epoch began; what each writes is its own, so an epoch's agents run on several workers with no lock.
//
// A concept agent's id is its index alone (kind 0), so concept agents order as they always have. Each kind's handler
// is registered with the runtime (serve); a message to a kind no handler serves is an error.
//
// Every capsule has an owning concept agent (in the knowledge's settle, its kind tree's family: never a hash of its key).
// A query over a qecga Store is a micro-program over a set of branches (capsule, point, amplitude, path):
//
//   OP_REFLECT n          each branch's point reflected in the plane through the origin normal to direction n
//   OP_INVERT k           ... inverted in the sphere orthogonal to the space through cap k's circle
//   OP_EXP_DILATE k x     ... dilated by exp(x) about cap k's centre
//   OP_BIVECTOR_EXP k x   ... turned by exp(-x/2 B), B plane k
//   OP_CAP_FOCUS p        a deductive step: the facts under p of every capsule whose cap covers the point, each a rotor
//                         sandwiching it, kept where the carried point lies in the carried cap
//   OP_ABDUCE_STEP p      the same back, by the reverse versors
//   OP_INTERFERE_LOCAL    the branches at one capsule added into one (amplitudes summed; a sum of nothing cancels)
//   OP_CONSTRAIN k        branches kept only inside constraint set k's inclusion spheres and outside its exclusion spheres
//   OP_INDUCE_CAP         a parent cap induced over the capsules of every branch at this instruction in this epoch, all
//                         agents' together (gathered between epochs); they go on as one branch, at the parent
//   OP_EMIT_AGENT_MSG     the branches sent, each to its capsule's owner, for the next epoch
//   OP_CAP_BLEND d        each branch's amplitude made the blend of the amplitudes of domain d's capsules whose caps cover
//                         its point, each weighted by its cap's conformal test P . S (positive inside, 0 at the rim: a
//                         partition of unity read off the inner product); where no cap covers it, the amplitude of the
//                         capsule whose test is greatest. Over the anchors of an adaptive nested estimate (qecga/nested.hpp)
//                         it is that estimate's proxy
//   OP_ROUND k            the branches wait here while the program's round k runs, once between each epoch and the next,
//                         and go on once it reports it is done (a round: one step of an adaptive nested estimate,
//                         compute's anmc_cga.hpp, or any work the program brings that changes state between epochs)
//
// and the end of the program collects the branches as answers. The scheduler: each epoch's messages ordered by
// (epoch, receiver_id, sequence_id); each agent runs its own, writing only its own outbox, trace and requests; the outboxes
// merged in receiver order, sequence ids given in that order; requests that change state (OP_INDUCE_CAP, OP_ROUND) carried
// out between epochs, in that order. So an epoch's agents may run on several threads with no lock, and the run -- answers
// and every trace line -- is the same, serial or parallel.
#pragma once

#include <array>
#include <stdexcept>
#include <string>
#include <functional>
#include <set>
#include <atomic>
#include <exception>
#if !defined(__wasi__)
#include <thread>
#endif
#include <tuple>

#include "store.hpp"

namespace qecga {

enum Op : std::uint8_t {
  OP_REFLECT,
  OP_INVERT,
  OP_EXP_DILATE,
  OP_BIVECTOR_EXP,
  OP_CAP_FOCUS,
  OP_ABDUCE_STEP,
  OP_INTERFERE_LOCAL,
  OP_CONSTRAIN,
  OP_INDUCE_CAP,
  OP_EMIT_AGENT_MSG,
  OP_CAP_BLEND,
  OP_ROUND,
  OP_ANSWER_STEP,  // an answer agent's: step a of choosing among its candidates (each a branch at its capsule)
  OP_SENTENCES,    // the grammar agent's: a text into its sentences
  OP_READ,         // ... a sentence's states carried by its words' rotors through a rule's automaton, read where the
                   // last lands in the cap of "accept" -- the deepest reading's facts, as operators
  OP_REFER,        // ... a text's facts written, a pronoun standing for what the text was last about
  OP_ASK,          // the question agent's: a question into the reads it asks
  OP_PLACE,        // a concept agent's, in a settle on S^n: each point it owns moved by the conformal map its facts say
  OP_BLEND,        // a sense agent's, in a settle on S^n: the conformal blend of its subjects
  OP_PART,         // the settle agent's: each concept's senses parted by incidence (live::partSenses)
  OP_SPHERE,       // ... the points settled on S^n by the sense and concept agents, the senses adapted;
                   // the answer agent's: a question answered on S^n
  OP_NAMES,        // the answer agent's, on a question: the words it names that the store holds nothing of
  OP_JUDGE,        // ... an answer judged by meaning against a gold one
  OP_LOAD,         // the store agent's: the store's capsules read
  OP_KEEP,         // ... a batch's facts kept, each once, in the texts' order
  OP_WRITE,        // ... what the agents made written to the store
  OP_VERDICT,      // ... a verdict on an answer kept: its fact, or its denial
  OP_UPGRADE,      // ... a store of an earlier format written as capsules
  OP_BASIN,        // a sense agent's: the fused cap test -- the branch's concept in the sense's basin, and how deep
  OP_LIFT,         // ... the sense's basin tested in S^15, S^31, S^63 in turn: the lowest that holds no stranger
  OP_SPLIT,        // ... a basin still holding a stranger parted in two about its farthest subjects, each part again
};
inline const char* opName(Op o) {
  static const char* names[] = {"OP_REFLECT", "OP_INVERT", "OP_EXP_DILATE", "OP_BIVECTOR_EXP", "OP_CAP_FOCUS", "OP_ABDUCE_STEP",
                                "OP_INTERFERE_LOCAL", "OP_CONSTRAIN", "OP_INDUCE_CAP", "OP_EMIT_AGENT_MSG", "OP_CAP_BLEND", "OP_ROUND",
                                "OP_ANSWER_STEP", "OP_SENTENCES", "OP_READ", "OP_REFER", "OP_ASK",
                                "OP_PLACE", "OP_BLEND", "OP_PART", "OP_SPHERE", "OP_NAMES", "OP_JUDGE", "OP_LOAD", "OP_KEEP", "OP_WRITE", "OP_VERDICT", "OP_UPGRADE", "OP_BASIN", "OP_LIFT", "OP_SPLIT"};
  return names[o];
}
struct Instr {
  Op op = OP_EMIT_AGENT_MSG;
  std::uint32_t a = 0;   // a predicate, a domain, or an index into the program's directions, caps, planes, constraint sets, rounds
  double x = 0;          // an angle, or a dilation's lambda
};
struct Constraint {
  std::vector<MV> include, exclude;   // IPNS spheres
};
struct Program {
  std::vector<Instr> code;
  std::vector<V3> directions;
  std::vector<std::pair<V3, double>> caps;   // centre, geodesic radius
  std::vector<std::pair<V3, V3>> planes;     // from, toward
  std::vector<Constraint> constraints;
  std::vector<std::function<bool()>> rounds;   // OP_ROUND's: each run once between epochs; true while it goes on
};

// ---- agent identity: the kind in the id's top byte, the index in the rest
enum class Kind : std::uint8_t { Concept = 0, Family = 1, Answer = 2, Grammar = 3, Question = 4, Settle = 5, Sense = 6, Store = 7 };
inline const char* kindName(Kind k) {
  static const char* names[] = {"concept", "family", "answer", "grammar", "question", "settle", "sense", "store"};
  return names[std::size_t(k)];
}
inline std::uint32_t agentId(Kind k, std::uint32_t index) { return (std::uint32_t(k) << 24) | (index & 0xFFFFFFu); }
inline Kind kindOf(std::uint32_t id) { return Kind(id >> 24); }
inline std::uint32_t indexOf(std::uint32_t id) { return id & 0xFFFFFFu; }

struct Message {
  std::uint32_t epoch = 0, receiver = 0, seq = 0, pc = 0;
  Branch b;
  std::vector<std::string> path;
};
struct InduceRequest {   // an agent's branches at an OP_INDUCE_CAP
  std::uint32_t pc = 0;
  std::vector<std::uint64_t> members;
  MV sum;
  std::vector<std::string> path;
};
struct Answer {
  std::uint64_t capsule = 0;
  MV a;
  std::vector<std::string> path;
  MV P;   // where the program carried the branch's point
};

// ---- the lanes: the process's workers, made once, running a parallel loop with no lock. A loop's items are claimed one
// at a time by compare-exchange; each worker spin-waits on the loop's generation (then sleeps on it, an atomic wait --
// no mutex), and the caller, working too, spin-waits until the last worker is through (an atomic count). One loop at a
// time: a loop asked for while one runs (claimed by compare-exchange), or from inside one, runs on its caller alone.
// Each item writes only its own: whatever the lanes, the result is the same. Under WebAssembly, one lane: the loop in turn.
class Lanes {
 public:
  static Lanes& here() {
#if defined(__wasi__)
    static Lanes l(1);
#else
    static Lanes l(std::max(1u, std::thread::hardware_concurrency()));
#endif
    return l;
  }
  unsigned size() const { return n_; }
  void forEach(std::size_t count, const std::function<void(std::size_t)>& f) {
    bool idle = false;
    if (count < 2 || n_ < 2 || inside() || !busy_.compare_exchange_strong(idle, true, std::memory_order_acquire)) {
      for (std::size_t i = 0; i < count; ++i) f(i);
      return;
    }
#if !defined(__wasi__)
    if (threads_.empty()) {   // each worker starts from the generation before this loop's: it never misses the first
      const std::uint64_t before = gen_.load(std::memory_order_acquire);
      for (unsigned t = 1; t < n_; ++t) threads_.emplace_back([this, before] { loop(before); });
    }
#endif
    f_ = &f, count_ = count, error_ = nullptr;
    failed_.store(false, std::memory_order_relaxed), next_.store(0, std::memory_order_relaxed);
    left_.store(n_ - 1, std::memory_order_relaxed);
    gen_.fetch_add(1, std::memory_order_release);
    gen_.notify_all();
    work();
    for (unsigned spin = 0; left_.load(std::memory_order_acquire) != 0; ++spin) relax(spin);
    f_ = nullptr;
    std::exception_ptr e = error_;
    busy_.store(false, std::memory_order_release);
    if (e) std::rethrow_exception(e);
  }
  ~Lanes() {
#if !defined(__wasi__)
    stop_.store(true, std::memory_order_release);
    gen_.fetch_add(1, std::memory_order_release);
    gen_.notify_all();
    for (auto& t : threads_) t.join();
#endif
  }

 private:
  explicit Lanes(unsigned n) : n_(n) {}
  unsigned n_;
#if !defined(__wasi__)
  std::vector<std::thread> threads_;
#endif
  std::atomic<std::uint64_t> gen_{0};
  std::atomic<std::size_t> next_{0};
  std::atomic<unsigned> left_{0};
  std::atomic<bool> busy_{false}, stop_{false}, failed_{false};
  const std::function<void(std::size_t)>* f_ = nullptr;
  std::size_t count_ = 0;
  std::exception_ptr error_;
  static bool& inside() {
    thread_local bool in = false;
    return in;
  }
  static void relax(unsigned spin) {
#if !defined(__wasi__)
    if (spin > 64) std::this_thread::yield();
#else
    (void)spin;
#endif
  }
  std::size_t claim() {   // the next item, by compare-exchange (a lane that loses the race tries again)
    std::size_t i = next_.load(std::memory_order_relaxed);
    while (i < count_ && !next_.compare_exchange_weak(i, i + 1, std::memory_order_acq_rel, std::memory_order_relaxed)) {}
    return i;
  }
  void work() {
    inside() = true;
    for (std::size_t i = claim(); i < count_; i = claim()) {
      try {
        (*f_)(i);
      } catch (...) {
        bool first = false;
        if (failed_.compare_exchange_strong(first, true)) error_ = std::current_exception();
      }
    }
    inside() = false;
  }
#if !defined(__wasi__)
  void loop(std::uint64_t seen) {
    for (;;) {
      for (unsigned spin = 0; gen_.load(std::memory_order_acquire) == seen; ++spin)
        if (spin < 4096) relax(spin);
        else gen_.wait(seen, std::memory_order_acquire);   // idle long: asleep on the generation, no lock
      seen = gen_.load(std::memory_order_acquire);
      if (stop_.load(std::memory_order_acquire)) return;
      work();
      left_.fetch_sub(1, std::memory_order_acq_rel);
    }
  }
#endif
};


class Runtime {
 public:
  Runtime(Store& s, unsigned threads = 1, std::uint32_t epochs = 64) : s_(s), threads_(std::max(1u, threads)), epochs_(epochs) {
    serve(Kind::Concept, [this](const Program& prog, std::uint32_t epoch, std::uint32_t id, std::vector<Message>& inbox, std::vector<Message>& out,
                                std::vector<Answer>& got, ReasoningTrace& t, std::vector<InduceRequest>& induce, std::vector<std::uint32_t>& rounds) {
      conceptEpoch(prog, epoch, id, inbox, out, got, t, induce, rounds);
    });
  }
  // An agent kind's handler: one epoch of one agent of that kind, on its inbox, writing only its own outbox, answers,
  // trace and requests (so agents of any kinds run side by side on several threads with no lock).
  using Handler = std::function<void(const Program&, std::uint32_t epoch, std::uint32_t id, std::vector<Message>& inbox,
                                     std::vector<Message>& out, std::vector<Answer>& got, ReasoningTrace& t,
                                     std::vector<InduceRequest>& induce, std::vector<std::uint32_t>& rounds)>;
  void serve(Kind k, Handler h) { handlers_[std::size_t(k)] = std::move(h); }

  // The program from each start, amplitude 1/sqrt(n) each.
  std::vector<Answer> run(const Program& prog, const std::vector<std::uint64_t>& starts) {
    std::vector<Answer> seeds;
    const double w0 = 1 / std::sqrt(double(starts.size()));
    for (std::uint64_t id : starts) seeds.push_back({id, amplitude(w0, 0), {hex(id)}});
    return resume(prog, seeds);
  }
  // The program from seeds carried on from an earlier run: each its capsule, amplitude and path.
  std::vector<Answer> resume(const Program& prog, const std::vector<Answer>& seeds) {
    std::vector<Message> queue;
    std::uint32_t seq = 0;
    for (const Answer& a : seeds) queue.push_back({0, s_.get(a.capsule).agent, seq++, 0, {a.capsule, s_.get(a.capsule).point(), a.a, ""}, a.path});
    return deliver(prog, std::move(queue));
  }
  // The program from messages addressed to agents of any kind (each its receiver, its instruction): a run that starts
  // at a verb agent or an answer agent, not at a capsule's owner. The sequence ids are given here, in order.
  std::vector<Answer> deliver(const Program& prog, std::vector<Message> queue) {
    for (std::uint32_t k = 0; k < queue.size(); ++k) queue[k].epoch = 0, queue[k].seq = k;
    std::vector<Answer> answers;
    done_.clear();
    for (std::uint32_t epoch = 0; epoch < epochs_ && !queue.empty(); ++epoch) {
      std::sort(queue.begin(), queue.end(), [](const Message& x, const Message& y) { return std::tie(x.receiver, x.seq) < std::tie(y.receiver, y.seq); });
      std::vector<std::uint32_t> agents;
      std::vector<std::size_t> from;   // each agent's messages: a run of the sorted queue, from[k] to from[k + 1]
      for (std::size_t i = 0; i < queue.size(); ++i)
        if (agents.empty() || agents.back() != queue[i].receiver) agents.push_back(queue[i].receiver), from.push_back(i);
      from.push_back(queue.size());
      const std::size_t A = agents.size();
      std::vector<std::vector<Message>> out(A);
      std::vector<std::vector<Answer>> got(A);
      std::vector<ReasoningTrace> traces(A);
      std::vector<std::vector<InduceRequest>> induce(A);
      std::vector<std::vector<std::uint32_t>> rounds(A);
      const auto work = [&](std::size_t k) {
        std::vector<Message> mine(queue.begin() + std::ptrdiff_t(from[k]), queue.begin() + std::ptrdiff_t(from[k + 1]));
        const Handler& h = handlers_[std::size_t(kindOf(agents[k]))];
        if (!h) throw std::runtime_error(std::string("agents: no handler serves the ") + kindName(kindOf(agents[k])) + " agents");
        h(prog, epoch, agents[k], mine, out[k], got[k], traces[k], induce[k], rounds[k]);
      };
      if (threads_ == 1 || A == 1)
        for (std::size_t k = 0; k < A; ++k) work(k);
      else
        Lanes::here().forEach(A, work);   // each agent claimed by a lane, no lock (one lane under WebAssembly)
      queue.clear();
      std::uint32_t next = 0;
      for (std::size_t k = 0; k < A; ++k) {
        for (auto& l : traces[k].lines) s_.trace.add(std::move(l));
        for (auto& a : got[k]) answers.push_back(std::move(a));
        for (auto& m : out[k]) m.epoch = epoch + 1, m.seq = next++, queue.push_back(std::move(m));
      }
      // the store changed between epochs: one parent induced over every agent's branches at each OP_INDUCE_CAP, in
      // receiver order; it goes on as one branch (none where fewer than two capsules align)
      std::map<std::uint32_t, InduceRequest> byPc;
      for (std::size_t k = 0; k < A; ++k)
        for (auto& r : induce[k]) {
          auto [it, fresh] = byPc.try_emplace(r.pc, r);
          if (!fresh) it->second.members.insert(it->second.members.end(), r.members.begin(), r.members.end()), it->second.sum = it->second.sum + r.sum;
        }
      for (auto& [pc, r] : byPc) {
        const std::uint64_t parent = s_.induce_parent_cap(r.members);
        if (!parent) continue;
        r.path.push_back("induced " + hex(parent));
        queue.push_back({epoch + 1, s_.get(parent).agent, next++, pc + 1, {parent, s_.get(parent).point(), r.sum, ""}, r.path});
      }
      // each round asked for this epoch, once, in index order; one that reports it is done lets its branches go on
      std::set<std::uint32_t> asked;
      for (const auto& r : rounds) asked.insert(r.begin(), r.end());
      for (std::uint32_t k : asked) {
        const bool more = prog.rounds.at(k)();
        s_.trace.add("epoch " + std::to_string(epoch) + ": round " + std::to_string(k) + (more ? " goes on" : " done"));
        if (!more) done_.insert(k);
      }
    }
    // answers at one capsule interfere
    std::sort(answers.begin(), answers.end(), [](const Answer& x, const Answer& y) { return x.capsule < y.capsule; });
    std::vector<Answer> final;
    for (std::size_t i = 0; i < answers.size();) {
      Answer a = answers[i];
      double scale = magnitude(a.a);
      std::size_t j = i + 1;
      for (; j < answers.size() && answers[j].capsule == a.capsule; ++j) a.a = a.a + answers[j].a, scale += magnitude(answers[j].a);
      if (magnitude(a.a) > 1e-9 * scale) final.push_back(std::move(a));
      i = j;
    }
    std::stable_sort(final.begin(), final.end(), [](const Answer& x, const Answer& y) { return magnitude(x.a) > magnitude(y.a) + 1e-12; });
    return final;
  }

 private:
  Store& s_;
  unsigned threads_;
  std::uint32_t epochs_;
  std::set<std::uint32_t> done_;   // the rounds done in this run (written between epochs only)
  std::array<Handler, 8> handlers_;   // each agent kind's handler (the concept agents' served here)

  // A concept agent's epoch: the micro-program's instructions on its branches.
  void conceptEpoch(const Program& prog, std::uint32_t epoch, std::uint32_t id, std::vector<Message>& inbox, std::vector<Message>& out,
             std::vector<Answer>& got, ReasoningTrace& t, std::vector<InduceRequest>& induce, std::vector<std::uint32_t>& rounds) const {
    const std::string at = "epoch " + std::to_string(epoch) + " agent " + std::to_string(id) + ": ";
    std::stable_sort(inbox.begin(), inbox.end(), [](const Message& x, const Message& y) { return x.pc < y.pc; });
    for (std::size_t i = 0; i < inbox.size();) {
      std::size_t j = i;
      while (j < inbox.size() && inbox[j].pc == inbox[i].pc) ++j;
      std::vector<Message> set(inbox.begin() + std::ptrdiff_t(i), inbox.begin() + std::ptrdiff_t(j));
      std::uint32_t pc = inbox[i].pc;
      i = j;
      for (bool stop = false; !stop;) {
        if (pc >= prog.code.size()) {
          for (const Message& m : set) {
            t.add(at + "collect " + hex(m.b.capsule) + " " + ampSaid(m.b.a));
            got.push_back({m.b.capsule, m.b.a, m.path, m.b.P});
          }
          break;
        }
        const Instr& in = prog.code[pc];
        t.add(at + opName(in.op) + " " + std::to_string(in.a) + " " + num(in.x) + " over " + std::to_string(set.size()) + " branch(es)");
        std::vector<Message> next;
        const auto moved = [&](const MV& V) {   // the versor compiled once into its 5x5 map, each branch's point carried
          const VersorMap M = VersorMap::of(V);   // by it (the fused kernel, compute/qecga/kernels.hpp)
          for (Message& m : set) m.b.P = carryPoint(M, m.b.P);
        };
        switch (in.op) {
          case OP_REFLECT: moved(Space::reflection(prog.directions.at(in.a))); break;
          case OP_INVERT: moved(s_.space.inversion(prog.caps.at(in.a).first, prog.caps.at(in.a).second)); break;
          case OP_EXP_DILATE: moved(s_.space.dilation(prog.caps.at(in.a).first, in.x)); break;
          case OP_BIVECTOR_EXP: moved(Space::rotor(prog.planes.at(in.a).first, prog.planes.at(in.a).second, in.x)); break;
          case OP_CAP_FOCUS:
          case OP_ABDUCE_STEP:
            for (const Message& m : set)
              for (Branch& b : in.op == OP_CAP_FOCUS ? s_.deduce(m.b, std::uint16_t(in.a), t) : s_.abduce(m.b, std::uint16_t(in.a), t)) {
                Message n = m;
                n.path.push_back(b.how), n.b = std::move(b);
                next.push_back(std::move(n));
              }
            set = std::move(next);
            break;
          case OP_INTERFERE_LOCAL: {
            std::stable_sort(set.begin(), set.end(), [](const Message& x, const Message& y) { return x.b.capsule < y.b.capsule; });
            for (std::size_t k = 0; k < set.size();) {
              std::size_t e = k;
              MV sum;
              double scale = 0;
              std::size_t strongest = k;
              for (; e < set.size() && set[e].b.capsule == set[k].b.capsule; ++e) {
                sum = sum + set[e].b.a, scale += magnitude(set[e].b.a);
                if (magnitude(set[e].b.a) > magnitude(set[strongest].b.a) + 1e-15) strongest = e;
              }
              if (e - k > 1) t.add(at + std::to_string(e - k) + " branches interfere at " + hex(set[k].b.capsule) + ": " + ampSaid(sum));
              if (magnitude(sum) <= 1e-9 * scale) t.add(at + hex(set[k].b.capsule) + " cancelled by interference");
              else {
                Message m = set[strongest];
                m.b.a = sum;
                next.push_back(std::move(m));
              }
              k = e;
            }
            set = std::move(next);
            break;
          }
          case OP_CONSTRAIN: {
            const Constraint& c = prog.constraints.at(in.a);
            for (Message& m : set) {
              const bool ok = s_.admitted(m.b.capsule, c.include, c.exclude);
              t.add(at + (ok ? "admitted " : "filtered ") + hex(m.b.capsule));
              if (ok) next.push_back(std::move(m));
            }
            set = std::move(next);
            break;
          }
          case OP_INDUCE_CAP: {   // a request carried out between epochs, over every agent's branches here
            InduceRequest r{pc, {}, {}, set.empty() ? std::vector<std::string>{} : set.front().path};
            for (const Message& m : set) r.members.push_back(m.b.capsule), r.sum = r.sum + m.b.a;
            if (!set.empty()) induce.push_back(std::move(r));
            set.clear();
            stop = true;
            break;
          }
          case OP_EMIT_AGENT_MSG:
            for (Message& m : set) {
              m.pc = pc + 1, m.receiver = s_.get(m.b.capsule).agent;
              t.add(at + "emit " + hex(m.b.capsule) + " to agent " + std::to_string(m.receiver));
              out.push_back(std::move(m));
            }
            set.clear();
            stop = true;
            break;
          case OP_CAP_BLEND: {
            const auto& all = s_.capsules();
            const std::uint64_t from = field::pack(std::uint16_t(in.a), 0, 0);
            for (Message& m : set) {
              const V5 P = v5(m.b.P);
              double wsum = 0, best = -1e300;
              MV sum;
              const Capsule* nearest = nullptr;
              std::size_t covering = 0;
              for (auto it = all.lower_bound(from); it != all.end() && field::domain(it->first) == in.a; ++it) {
                const double test = mdot(P, it->second.s5);   // the conformal cap test
                if (test > best) best = test, nearest = &it->second;
                if (test > 0) wsum += test, sum = sum + it->second.amp() * test, ++covering;
              }
              if (wsum > 0) {
                for (double& c : sum.c) c /= wsum;
                m.b.a = sum;
              } else if (nearest) {
                m.b.a = nearest->amp();
              }
              if (t.on) t.add(at + "blend at " + hex(m.b.capsule) + " over " + std::to_string(covering) + " cap(s): " + ampSaid(m.b.a));
            }
            break;
          }
          case OP_ROUND:
            if (done_.count(in.a)) break;   // the round is done: on to the next instruction
            for (Message& m : set) {
              m.pc = pc, m.receiver = s_.get(m.b.capsule).agent;   // waits here for the round, next epoch
              out.push_back(std::move(m));
            }
            rounds.push_back(in.a);
            set.clear();
            stop = true;
            break;
        }
        if (set.empty()) break;
        ++pc;
      }
    }
  }
};

// ---- the engine's agents: the same agents and epochs, messages that carry only what they need
// A note between the engine's agents (the grammar, question, store, settle, concept, sense and answer agents): whom it
// is for, where it is in its program, its place in the epoch, and the one thing it is about -- a text, a concept, a
// sense (24 bytes; the qecga core's Message carries a Cl(4,1) branch the engine's agents never use).
struct Note {
  std::uint32_t epoch = 0, receiver = 0, seq = 0, pc = 0;
  std::uint64_t of = 0;
};
// Agents exchanging notes in deterministic epochs, as Runtime runs them: each epoch's notes sorted by (receiver,
// sequence); each agent takes its own run of them and its kind's handler emits the next epoch's; the agents of an epoch
// on the lanes (no lock), their notes gathered in receiver order -- the same outcome serially or on every core. It
// holds nothing while it delivers, so an agent may ask other agents of the same system within its turn.
class Agents {
 public:
  using Handler = std::function<void(const Program& prog, std::uint32_t epoch, std::uint32_t id, std::vector<Note>& in, std::vector<Note>& out)>;
  explicit Agents(unsigned threads = 1) : threads_(std::max(1u, threads)) {}
  void serve(Kind k, Handler h) { handlers_[std::size_t(k)] = std::move(h); }
  void deliver(const Program& prog, std::vector<Note> queue) const {
    for (std::uint32_t k = 0; k < queue.size(); ++k) queue[k].epoch = 0, queue[k].seq = k;
    for (std::uint32_t epoch = 0; !queue.empty(); ++epoch) {
      std::sort(queue.begin(), queue.end(), [](const Note& x, const Note& y) { return std::tie(x.receiver, x.seq) < std::tie(y.receiver, y.seq); });
      std::vector<std::uint32_t> agents;
      std::vector<std::size_t> from;   // each agent's notes: a run of the sorted queue
      for (std::size_t i = 0; i < queue.size(); ++i)
        if (agents.empty() || agents.back() != queue[i].receiver) agents.push_back(queue[i].receiver), from.push_back(i);
      from.push_back(queue.size());
      const std::size_t A = agents.size();
      std::vector<std::vector<Note>> out(A);
      const auto work = [&](std::size_t k) {
        std::vector<Note> mine(queue.begin() + std::ptrdiff_t(from[k]), queue.begin() + std::ptrdiff_t(from[k + 1]));
        const Handler& h = handlers_[std::size_t(kindOf(agents[k]))];
        if (!h) throw std::runtime_error(std::string("agents: no handler serves the ") + kindName(kindOf(agents[k])) + " agents");
        h(prog, epoch, agents[k], mine, out[k]);
      };
      if (threads_ == 1 || A == 1)
        for (std::size_t k = 0; k < A; ++k) work(k);
      else
        Lanes::here().forEach(A, work);
      queue.clear();
      std::uint32_t next = 0;
      for (auto& o : out)
        for (Note& n : o) n.epoch = epoch + 1, n.seq = next++, queue.push_back(n);
    }
  }
  // one note to one agent, its program run to its end
  void ask(const Program& prog, Kind k, std::uint32_t index = 0, std::uint64_t of = 0) const {
    Note n;
    n.receiver = agentId(k, index), n.of = of;
    deliver(prog, {n});
  }

 private:
  unsigned threads_;
  std::array<Handler, 9> handlers_;
};

}  // namespace qecga
