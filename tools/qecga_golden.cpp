// qecga-golden -- a golden set's passages and questions answered by the multivector elliptic CGA meaning-capsule engine.
// Words are read only at its edge, by synaptic's English program: each passage's facts become capsules (a concept's
// key: its head word folded into the domain field, its whole phrase into the entity field) and rotors (a verb and its
// role, one predicate; a denial its polarity, pi); each question's read becomes a micro-program -- OP_CAP_FOCUS (what a
// subject does) or OP_ABDUCE_STEP (what does it to an object), the verb in the role the question gave, then in none -- run
// by the agents from the concept it names. Its answers, strongest first, said back by label: one line a question.
//
//   qecga-golden CORPUS QUESTIONS        (one passage a line; one question a line)
#include <fstream>
#include <iostream>
#include <map>
#include <set>

#include "qecga/agents.hpp"
#include "synaptic/english.hpp"

using namespace qecga;
namespace en = synaptic::english;

namespace {

std::uint32_t fold32(const std::string& s) {
  std::uint64_t h = 1469598103934665603ULL;
  for (unsigned char c : s) h = (h ^ c) * 1099511628211ULL;
  return std::uint32_t(mix(h));
}

struct Bridge {
  Store store;
  std::map<std::string, std::uint64_t> byPhrase;          // a concept's phrase -> its capsule
  std::map<std::string, std::vector<std::uint64_t>> byHead;
  std::set<std::uint64_t> taken;
  std::map<std::string, std::uint16_t> preds;              // verb@role -> predicate

  std::uint16_t pred(const std::string& verb, const std::string& role) {
    return preds.emplace(verb + "@" + role, std::uint16_t(preds.size() + 1)).first->second;
  }
  std::uint64_t capsule(const std::string& phrase, const std::string& head, const std::string& spelled) {
    if (const auto it = byPhrase.find(phrase); it != byPhrase.end()) return it->second;
    std::uint64_t id = field::pack(std::uint16_t(fold32(head)), 0, fold32(phrase));
    while (taken.count(id)) id = field::pack(field::domain(id), 0, field::entity(id) + 1);   // a fold shared: the next key
    store.put(Capsule::make(store.space, id, spelled));   // one agent: never a hash of its key
    byPhrase[phrase] = id, byHead[head].push_back(id), taken.insert(id);
    return id;
  }
  void read(const std::string& passage) {
    for (const auto& f : en::factsOf(passage)) {
      const auto& st = f.fact;
      if (st.op.terms.size() != 1 || st.op.terms[0].inner || st.op.terms[0].verb.empty() || st.subject.query || st.object.query) continue;
      const auto& t = st.op.terms[0];
      const std::uint64_t s = capsule(en::phrase(st.subject), st.subject.name, f.subject);
      const std::uint64_t o = capsule(en::phrase(st.object), st.object.name, f.object);
      if (s != o) store.fact({s, pred(t.verb, t.role), o, t.denied ? kPi : 0.0, 1});
    }
  }
  std::vector<std::uint64_t> named(const std::string& phrase, const std::string& head) const {
    if (const auto it = byPhrase.find(phrase); it != byPhrase.end()) return {it->second};
    if (const auto it = byHead.find(head); it != byHead.end()) return it->second;
    return {};
  }
  std::string answer(const std::string& q) {
    store.trace.on = false;
    std::vector<en::Ask> asks = en::asksOf(q);
    std::stable_partition(asks.begin(), asks.end(), [](const en::Ask& x) { return !x.wider; });
    for (const en::Ask& x : asks) {
      const auto starts = named(x.known, x.knownLemma);
      if (starts.empty() || x.read.op.terms.empty()) continue;
      const auto& t = x.read.op.terms[0];
      for (const std::string& role : {t.role, std::string()}) {
        const auto p = preds.find(t.verb + "@" + role);
        if (p == preds.end()) continue;
        Program prog;
        prog.code = {{x.back ? OP_ABDUCE_STEP : OP_CAP_FOCUS, p->second, 0}, {OP_INTERFERE_LOCAL, 0, 0}};
        const auto got = Runtime(store, 1).run(prog, starts);
        const double want = t.denied ? kPi : 0.0;   // a denial's answers are those reached denied
        if (x.polar) {
          const auto tested = named(x.tested, x.read.object.name);
          for (const Answer& a : got)
            if (std::find(tested.begin(), tested.end(), a.capsule) != tested.end()) return std::cos(phaseOf(a.a) - want) > 0 ? "yes" : "no";
          continue;
        }
        std::vector<std::string> out;
        for (const Answer& a : got)
          if (std::cos(phaseOf(a.a) - want) > 0 && out.size() < 4) out.push_back(store.get(a.capsule).label);
        if (out.empty()) continue;
        std::string s;
        for (std::size_t i = 0; i < out.size(); ++i) s += (i ? (i + 1 == out.size() ? " and " : ", ") : "") + out[i];
        return s;
      }
    }
    return "";
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::cerr << "qecga-golden CORPUS QUESTIONS\n", 2;
  Bridge b;
  std::ifstream corpus(argv[1]), questions(argv[2]);
  if (!corpus || !questions) return std::cerr << "qecga-golden: cannot read the corpus or the questions\n", 2;
  for (std::string l; std::getline(corpus, l);) b.read(l);
  std::cerr << "qecga-golden: " << b.store.capsules().size() << " capsules, " << b.store.facts().size() << " facts, " << b.preds.size()
            << " predicates\n";
  for (std::string q; std::getline(questions, q);) std::cout << b.answer(q) << "\n";
  return 0;
}
