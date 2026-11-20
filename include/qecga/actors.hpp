// qecga/actors.hpp -- virtual actors running reasoning micro-programs under a deterministic scheduler.
//
// Every capsule has an owning actor. A query is a micro-program over a set of branches (capsule, point, amplitude, path):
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
//                         actors' together (gathered between epochs); they go on as one branch, at the parent
//   OP_EMIT_ACTOR_MSG     the branches sent, each to its capsule's owner, for the next epoch
//
// and the end of the program collects the branches as answers. The scheduler: each epoch's messages ordered by
// (epoch, receiver_id, sequence_id); each actor runs its own, writing only its own outbox, trace and requests; the outboxes
// merged in receiver order, sequence ids given in that order; requests that change the store (OP_INDUCE_CAP) carried out
// between epochs, in that order. So an epoch's actors may run on several threads with no lock, and the run -- answers and
// every trace line -- is the same, serial or parallel.
#pragma once

#include <thread>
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
  OP_EMIT_ACTOR_MSG,
};
inline const char* opName(Op o) {
  static const char* names[] = {"OP_REFLECT", "OP_INVERT", "OP_EXP_DILATE", "OP_BIVECTOR_EXP", "OP_CAP_FOCUS",
                                "OP_ABDUCE_STEP", "OP_INTERFERE_LOCAL", "OP_CONSTRAIN", "OP_INDUCE_CAP", "OP_EMIT_ACTOR_MSG"};
  return names[o];
}
struct Instr {
  Op op = OP_EMIT_ACTOR_MSG;
  std::uint32_t a = 0;   // a predicate, or an index into the program's directions, caps, planes, constraint sets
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
};

struct Message {
  std::uint32_t epoch = 0, receiver = 0, seq = 0, pc = 0;
  Branch b;
  std::vector<std::string> path;
};
struct InduceRequest {   // an actor's branches at an OP_INDUCE_CAP
  std::uint32_t pc = 0;
  std::vector<std::uint64_t> members;
  MV sum;
  std::vector<std::string> path;
};
struct Answer {
  std::uint64_t capsule = 0;
  MV a;
  std::vector<std::string> path;
};

class Runtime {
 public:
  Runtime(Store& s, unsigned threads = 1, std::uint32_t epochs = 64) : s_(s), threads_(std::max(1u, threads)), epochs_(epochs) {}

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
    for (const Answer& a : seeds) queue.push_back({0, s_.get(a.capsule).actor, seq++, 0, {a.capsule, s_.get(a.capsule).point(), a.a, ""}, a.path});
    std::vector<Answer> answers;
    for (std::uint32_t epoch = 0; epoch < epochs_ && !queue.empty(); ++epoch) {
      std::sort(queue.begin(), queue.end(), [](const Message& x, const Message& y) { return std::tie(x.receiver, x.seq) < std::tie(y.receiver, y.seq); });
      std::vector<std::uint32_t> actors;
      for (const Message& m : queue)
        if (actors.empty() || actors.back() != m.receiver) actors.push_back(m.receiver);
      const std::size_t A = actors.size();
      std::vector<std::vector<Message>> out(A);
      std::vector<std::vector<Answer>> got(A);
      std::vector<ReasoningTrace> traces(A);
      std::vector<std::vector<InduceRequest>> induce(A);
      const auto work = [&](std::size_t k) {
        std::vector<Message> mine;
        for (const Message& m : queue)
          if (m.receiver == actors[k]) mine.push_back(m);
        actor(prog, epoch, actors[k], mine, out[k], got[k], traces[k], induce[k]);
      };
      if (threads_ == 1 || A == 1)
        for (std::size_t k = 0; k < A; ++k) work(k);
      else {
        std::vector<std::thread> pool;
        for (unsigned t = 0; t < threads_; ++t)
          pool.emplace_back([&, t] {
            for (std::size_t k = t; k < A; k += threads_) work(k);
          });
        for (auto& th : pool) th.join();
      }
      queue.clear();
      std::uint32_t next = 0;
      for (std::size_t k = 0; k < A; ++k) {
        for (auto& l : traces[k].lines) s_.trace.add(std::move(l));
        for (auto& a : got[k]) answers.push_back(std::move(a));
        for (auto& m : out[k]) m.epoch = epoch + 1, m.seq = next++, queue.push_back(std::move(m));
      }
      // the store changed between epochs: one parent induced over every actor's branches at each OP_INDUCE_CAP, in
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
        queue.push_back({epoch + 1, s_.get(parent).actor, next++, pc + 1, {parent, s_.get(parent).point(), r.sum, ""}, r.path});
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

  void actor(const Program& prog, std::uint32_t epoch, std::uint32_t id, std::vector<Message>& inbox, std::vector<Message>& out,
             std::vector<Answer>& got, ReasoningTrace& t, std::vector<InduceRequest>& induce) const {
    const std::string at = "epoch " + std::to_string(epoch) + " actor " + std::to_string(id) + ": ";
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
            got.push_back({m.b.capsule, m.b.a, m.path});
          }
          break;
        }
        const Instr& in = prog.code[pc];
        t.add(at + opName(in.op) + " " + std::to_string(in.a) + " " + num(in.x) + " over " + std::to_string(set.size()) + " branch(es)");
        std::vector<Message> next;
        const auto moved = [&](const MV& V) {
          for (Message& m : set) m.b.P = s_.space.apply(V, m.b.P);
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
          case OP_INDUCE_CAP: {   // a request carried out between epochs, over every actor's branches here
            InduceRequest r{pc, {}, {}, set.empty() ? std::vector<std::string>{} : set.front().path};
            for (const Message& m : set) r.members.push_back(m.b.capsule), r.sum = r.sum + m.b.a;
            if (!set.empty()) induce.push_back(std::move(r));
            set.clear();
            stop = true;
            break;
          }
          case OP_EMIT_ACTOR_MSG:
            for (Message& m : set) {
              m.pc = pc + 1, m.receiver = s_.get(m.b.capsule).actor;
              t.add(at + "emit " + hex(m.b.capsule) + " to actor " + std::to_string(m.receiver));
              out.push_back(std::move(m));
            }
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

}  // namespace qecga
