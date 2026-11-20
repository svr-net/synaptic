// qcga/actors.hpp -- virtual actors running reasoning micro-programs, in epochs, deterministically.
//
// Every capsule is owned by an actor (Capsule::owner). A query is a micro-program -- a few instructions:
//
//   DEDUCE p     carry the message's point forward by the facts under predicate p (Store::deduce)
//   ABDUCE p     carry it back by them (Store::abduce)
//   INCLUDE k    keep it only inside the program's k-th inclusion sphere
//   EXCLUDE k    keep it only outside the program's k-th exclusion sphere
//   COLLECT      deliver it as an answer
//
// and a message carries (program counter, capsule, point, amplitude, path) to the owner of its capsule. The runtime
// works in epochs: the messages of an epoch are ordered by (actor, capsule, pc, sender, sequence); those meeting at one
// capsule and pc interfere first -- their amplitudes summed in that order, a sum of nothing a cancellation -- then
// each actor runs its own messages, writing only to its own outbox and trace. The outboxes are merged in actor order
// into the next epoch. An actor touches nothing another touches, so an epoch's actors may run on several threads at
// once with no lock, and the run -- its answers and its every trace line -- is the same, serial or parallel.
#pragma once

#include <algorithm>
#include <thread>
#include <tuple>

#include "store.hpp"

namespace qcga {

enum class Op : std::uint8_t { Deduce, Abduce, Include, Exclude, Collect };
struct Instr {
  Op op = Op::Collect;
  std::uint32_t arg = 0;   // a predicate, or a sphere's index
};
struct Program {
  std::vector<Instr> code;
  std::vector<Vec> include, exclude;   // the spheres INCLUDE and EXCLUDE name
};
inline std::string said(const Instr& i) {
  switch (i.op) {
    case Op::Deduce: return "DEDUCE p" + std::to_string(i.arg);
    case Op::Abduce: return "ABDUCE p" + std::to_string(i.arg);
    case Op::Include: return "INCLUDE " + std::to_string(i.arg);
    case Op::Exclude: return "EXCLUDE " + std::to_string(i.arg);
    case Op::Collect: return "COLLECT";
  }
  return "?";
}

struct Message {
  std::uint32_t pc = 0;
  std::uint64_t capsule = 0;
  Vec X{};
  Complex a{1, 0};
  std::vector<std::string> path;
  std::uint32_t sender = 0, seq = 0;
};
struct Answer {
  std::uint64_t capsule = 0;
  Complex a{0, 0};
  std::vector<std::string> path;
};

class Runtime {
 public:
  explicit Runtime(Store& store, unsigned threads = 1, std::uint32_t epochs = 64) : store_(store), threads_(std::max(1u, threads)), epochs_(epochs) {}

  // The program run from each start capsule (amplitude 1 each, normalized over the starts); the answers, strongest
  // first (ties: smallest id). The run's every step is in store.trace.
  std::vector<Answer> run(const Program& prog, const std::vector<std::uint64_t>& starts) {
    std::vector<Message> inbox;
    std::uint32_t seq = 0;
    for (std::uint64_t s : starts)
      inbox.push_back({0, s, store_.get(s).X, Complex(1.0 / std::sqrt(double(starts.size())), 0), {hex(s)}, 0, seq++});
    std::vector<Answer> answers;
    for (std::uint32_t epoch = 0; epoch < epochs_ && !inbox.empty(); ++epoch) {
      // order, then interfere
      std::sort(inbox.begin(), inbox.end(), [&](const Message& x, const Message& y) {
        return std::make_tuple(owner(x), x.capsule, x.pc, x.sender, x.seq) < std::make_tuple(owner(y), y.capsule, y.pc, y.sender, y.seq);
      });
      std::vector<Message> merged;
      for (std::size_t i = 0; i < inbox.size();) {
        std::size_t j = i;
        Complex sum{0, 0};
        std::size_t strongest = i;
        double scale = 0;
        for (; j < inbox.size() && inbox[j].capsule == inbox[i].capsule && inbox[j].pc == inbox[i].pc; ++j) {
          sum += inbox[j].a, scale += std::abs(inbox[j].a);
          if (std::abs(inbox[j].a) > std::abs(inbox[strongest].a) + 1e-15) strongest = j;
        }
        if (j - i > 1)
          store_.trace.add("epoch " + std::to_string(epoch) + ": " + std::to_string(j - i) + " arrive at " + hex(inbox[i].capsule) + " (pc " +
                           std::to_string(inbox[i].pc) + "), interfering: " + amp(sum));
        if (std::abs(sum) <= 1e-9 * scale) {
          store_.trace.add("epoch " + std::to_string(epoch) + ": " + hex(inbox[i].capsule) + " cancelled by interference");
        } else {
          Message m = inbox[strongest];
          m.a = sum;
          merged.push_back(std::move(m));
        }
        i = j;
      }
      // each actor its own messages
      std::vector<std::uint32_t> actors;
      for (const Message& m : merged)
        if (actors.empty() || actors.back() != owner(m)) actors.push_back(owner(m));
      std::vector<std::vector<Message>> out(actors.size());
      std::vector<std::vector<Answer>> got(actors.size());
      std::vector<Trace> traces(actors.size());
      const auto work = [&](std::size_t k) {
        std::uint32_t local = 0;
        for (const Message& m : merged)
          if (owner(m) == actors[k]) step(prog, epoch, actors[k], m, out[k], got[k], traces[k], local);
      };
      if (threads_ == 1 || actors.size() == 1) {
        for (std::size_t k = 0; k < actors.size(); ++k) work(k);
      } else {
        std::vector<std::thread> pool;
        for (unsigned t = 0; t < threads_; ++t)
          pool.emplace_back([&, t] {
            for (std::size_t k = t; k < actors.size(); k += threads_) work(k);
          });
        for (auto& th : pool) th.join();
      }
      inbox.clear();
      for (std::size_t k = 0; k < actors.size(); ++k) {
        for (auto& l : traces[k].lines) store_.trace.add(std::move(l));
        for (auto& m : out[k]) inbox.push_back(std::move(m));
        for (auto& a : got[k]) answers.push_back(std::move(a));
      }
    }
    // answers meeting at one capsule interfere too
    std::sort(answers.begin(), answers.end(), [](const Answer& x, const Answer& y) { return x.capsule < y.capsule; });
    std::vector<Answer> final;
    for (std::size_t i = 0; i < answers.size();) {
      Answer a = answers[i];
      double scale = std::abs(a.a);
      std::size_t j = i + 1;
      for (; j < answers.size() && answers[j].capsule == a.capsule; ++j) a.a += answers[j].a, scale += std::abs(answers[j].a);
      if (std::abs(a.a) > 1e-9 * scale) final.push_back(std::move(a));
      i = j;
    }
    std::stable_sort(final.begin(), final.end(), [](const Answer& x, const Answer& y) { return std::abs(x.a) > std::abs(y.a) + 1e-12; });
    return final;
  }

 private:
  Store& store_;
  unsigned threads_;
  std::uint32_t epochs_;

  std::uint32_t owner(const Message& m) const { return store_.get(m.capsule).owner; }

  void step(const Program& prog, std::uint32_t epoch, std::uint32_t actor, const Message& m, std::vector<Message>& out, std::vector<Answer>& got,
            Trace& t, std::uint32_t& local) const {
    const std::string at = "epoch " + std::to_string(epoch) + " actor " + std::to_string(actor) + ": ";
    if (m.pc >= prog.code.size() || prog.code[m.pc].op == Op::Collect) {
      t.add(at + "COLLECT " + hex(m.capsule) + " " + amp(m.a));
      got.push_back({m.capsule, m.a, m.path});
      return;
    }
    const Instr& in = prog.code[m.pc];
    t.add(at + said(in) + " at " + hex(m.capsule) + " " + amp(m.a));
    const auto forward = [&](std::uint64_t capsule, const Vec& X, Complex a, const std::string& how) {
      Message n{m.pc + 1, capsule, X, a, m.path, actor, local++};
      if (!how.empty()) n.path.push_back(how);
      out.push_back(std::move(n));
    };
    switch (in.op) {
      case Op::Deduce:
        for (const Reached& r : store_.deduce(m.capsule, m.X, m.a, std::uint16_t(in.arg), t)) forward(r.id, r.X, r.a, r.how);
        break;
      case Op::Abduce:
        for (const Reached& r : store_.abduce(m.capsule, m.X, m.a, std::uint16_t(in.arg), t)) forward(r.id, r.X, r.a, r.how);
        break;
      case Op::Include:
      case Op::Exclude: {
        const auto& spheres = in.op == Op::Include ? prog.include : prog.exclude;
        const bool inS = in.arg < spheres.size() && dot(store_.get(m.capsule).X, spheres[in.arg]) >= -kEps;
        const bool keep = in.op == Op::Include ? inS : !inS;
        t.add(at + (keep ? "kept " : "filtered ") + hex(m.capsule));
        if (keep) forward(m.capsule, m.X, m.a, "");
        break;
      }
      case Op::Collect: break;
    }
  }
};

}  // namespace qcga
