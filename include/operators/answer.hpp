// operators/common/answer.hpp -- a question answered by a space's programs (operator-ask, operator-local): its reads
// (synaptic's English program) in turn, the converse, the other roles, then navigation from the concepts it names.
// Names lead in and out; cap tests and composition decide.
#pragma once

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "fast.hpp"
#include "operator.hpp"
#include "synaptic/english.hpp"

namespace operators {

struct Answer {
  std::vector<std::uint32_t> concepts;
  std::string how = "nothing", chain;
  std::string polar;   // "yes" / "no" for a test
  std::string relation;   // how two concepts are related: the way from one to the other, said ("kill bacteria, then ...")
  struct Said {
    std::uint32_t s, o;
    Name op;
  };
  std::vector<Said> facts;   // the facts the answer says (subject, operator, object), its first answer's first
};

inline std::string listed(const Space& s, const std::vector<std::uint32_t>& cs) {
  std::string out;
  for (std::size_t i = 0; i < cs.size(); ++i) out += (i ? (i + 1 == cs.size() ? " and " : ", ") : "") + s.concepts[cs[i]].said;
  return out;
}
inline void add(std::vector<std::uint32_t>& to, std::set<std::uint32_t>& seen, const std::vector<std::uint32_t>& from, const std::vector<std::uint32_t>& not_) {
  for (std::uint32_t c : from)
    if (std::find(not_.begin(), not_.end(), c) == not_.end() && seen.insert(c).second) to.push_back(c);
}


class Answerer {
 public:
  bool explain = false;               // how each question was read, and where answering stopped (to stderr)
  std::size_t fastDisagreements = 0;  // FAST_CHECK: where the fused path and the exact one differ

  Answerer(const Space& s, Programs& programs) : s(s), programs_(programs), check_(std::getenv("FAST_CHECK") != nullptr) {
    for (std::uint32_t i = 0; i < s.concepts.size(); ++i) {
      std::string l;
      for (char c : s.concepts[i].name) l += char(std::tolower(static_cast<unsigned char>(c)));
      byLower_[l].push_back(i);
    }
  }
  // How two concepts are related: the shortest way from one to the other through the programs' facts (each step what a
  // program carries a concept into: incidence), every step confirmed by its cap test, said back -- "kill bacteria, then
  // spread disease" -- with its source, each fact in the text's words ("Penicillin kill bacteria; bacteria spread disease").
  bool related(const synaptic::Statement& rel, Answer& out) {
    const auto from = s.named(synaptic::english::phrase(rel.subject), rel.subject.name);
    const auto to = s.named(synaptic::english::phrase(rel.object), rel.object.name);
    if (from.empty() || to.empty()) return false;
    const std::set<std::uint32_t> target(to.begin(), to.end());
    struct Step {
      std::uint32_t at;
      std::int64_t parent;
      const OperatorProgram* by;
    };
    std::vector<Step> steps;
    std::map<std::uint32_t, std::size_t> reached;
    std::vector<std::size_t> front;
    for (std::uint32_t f : from) reached[f] = steps.size(), front.push_back(steps.size()), steps.push_back({f, -1, nullptr});
    std::int64_t hit = -1;
    while (!front.empty() && hit < 0) {   // until the target is reached or no new concept is: no bound
      std::vector<std::size_t> next;
      for (std::size_t i : front) {
        for (const OperatorProgram* p : programs_.around(steps[i].at))
          for (std::uint32_t c : carry(*p, s, steps[i].at)) {
            if (reached.count(c)) continue;
            reached[c] = steps.size(), next.push_back(steps.size()), steps.push_back({c, std::int64_t(i), p});
            if (target.count(c) && hit < 0) hit = std::int64_t(steps.size() - 1);
          }
      }
      front = std::move(next);
    }
    if (hit < 0) return false;
    std::vector<std::size_t> way;
    for (std::int64_t i = hit; steps[std::size_t(i)].parent >= 0; i = steps[std::size_t(i)].parent) way.push_back(std::size_t(i));
    std::reverse(way.begin(), way.end());
    std::string phrase, source, at = s.concepts[from.front()].said;
    for (std::size_t i : way) {
      const Step& st = steps[i];
      const std::string verb = st.by->name.said(), there = s.concepts[st.at].said;
      if (!test(*st.by, s, steps[std::size_t(st.parent)].at, st.at)) return false;   // each step a cap test
      phrase += (phrase.empty() ? "" : ", then ") + verb + " " + there;
      source += (source.empty() ? "" : "; ") + at + " " + verb + " " + there;
      at = there;
    }
    out.concepts = {steps[std::size_t(hit)].at};
    out.how = "related", out.chain = source, out.relation = phrase;
    return true;
  }
  std::string said(const Answer& a) const {
    if (!a.relation.empty()) return a.relation; return a.polar.empty() ? listed(s, a.concepts) : a.polar; }

// One read of the question, under one operator: the answer the program gives, or none.
  // What a clause asks ("the animal that chased the mouse": ? chase mouse): its answers, by its operator's cap tests.
  std::vector<std::uint32_t> clauseAnswers(const synaptic::Statement& inner) {
    if (inner.op.terms.empty() || inner.op.terms[0].inner) return {};
    const bool back = inner.askSubject;
    const synaptic::Concept& k = back ? inner.object : inner.subject;
    const auto& t = inner.op.terms[0];
    const Name n{t.verb, t.role, t.denied};
    std::vector<std::uint32_t> out;
    std::set<std::uint32_t> seen;
    for (const std::uint32_t i : s.named(synaptic::english::phrase(k), k.name))
      if (const OperatorProgram* p = programs_.find(n, i)) add(out, seen, back ? carriedInto(*p, s, i) : carry(*p, s, i), {i});
    return out;
  }
  // Every clause a question's reads feed on, answered: what the session adds the facts of before it answers.
  std::vector<std::uint32_t> clausesAnswered(const std::string& q) {
    std::vector<std::uint32_t> out;
    for (const auto& x : synaptic::english::asksOf(q)) {
      const synaptic::Concept& k = x.back ? x.read.object : x.read.subject;
      if (k.query)
        for (std::uint32_t c : clauseAnswers(*k.query)) out.push_back(c);
    }
    return out;
  }

  std::optional<Answer> answer(const synaptic::english::Ask& x, const Name& n, const char* pass) {
    std::vector<std::uint32_t> starts = s.named(x.known, x.knownLemma);
    if (const synaptic::Concept& k = x.back ? x.read.object : x.read.subject; starts.empty() && k.query) starts = clauseAnswers(*k.query);
    // the program of each start (in a session of concept programs, the start's own under n; else n's)
    std::vector<const OperatorProgram*> ps;
    const OperatorProgram* p = nullptr;
    for (std::uint32_t i : starts) {
      ps.push_back(programs_.find(n, i));
      if (!p) p = ps.back();
    }
    if (explain)
      std::fprintf(stderr, "  %-6s %s [%s] %s %s  -- concept %s, program %s\n", pass, x.polar ? "test " : x.back ? "? v o" : "s v ?", n.key().c_str(),
                   x.known.c_str(), x.polar ? x.tested.c_str() : "", starts.empty() ? "NOT HELD" : "held", p ? "held" : "NOT HELD");
    if (starts.empty()) return std::nullopt;
    Answer a;
    if (x.polar) {
      const std::vector<std::uint32_t> tested = s.named(x.tested, x.read.object.name);
      if (tested.empty()) return std::nullopt;
      for (std::size_t j = 0; j < tested.size() && !p; ++j) p = programs_.find(n, tested[j]);   // the operator held there
      if (!p) return std::nullopt;
      a.polar = "no", a.how = "cap test";
      for (std::size_t si = 0; si < starts.size(); ++si)
        for (std::uint32_t j : tested)
          if (const std::uint32_t i = starts[si]; ps[si] && test(*ps[si], s, i, j)) a.polar = "yes", a.chain = s.concepts[i].said + " -" + n.said() + "-> " + s.concepts[j].said, a.facts.push_back({i, j, n});
    if (a.facts.empty()) a.facts.push_back({starts[0], tested[0], n});
      if (a.chain.empty()) a.chain = s.concepts[starts[0]].said + " -" + n.said() + "-> " + s.concepts[tested[0]].said + " (not carried)";
      return a;
    }
    if (!p) return std::nullopt;
    std::set<std::uint32_t> seen;
    for (std::size_t si = 0; si < starts.size(); ++si) {
      const std::uint32_t i = starts[si];
      if (!ps[si]) continue;
      const std::size_t before = a.concepts.size();
      add(a.concepts, seen, x.back ? carriedInto(*ps[si], s, i) : carry(*ps[si], s, i), starts);
      for (std::size_t k = before; k < a.concepts.size(); ++k)
        a.facts.push_back(x.back ? Answer::Said{a.concepts[k], i, n} : Answer::Said{i, a.concepts[k], n});
    }
    if (!a.concepts.empty()) {
      a.how = "cap test";
      a.chain = x.back ? listed(s, a.concepts) + " -" + n.said() + "-> " + listed(s, starts) : listed(s, starts) + " -" + n.said() + "-> " + listed(s, a.concepts);
      return a;
    }
    if (x.back) return std::nullopt;
    for (std::size_t si = 0; si < starts.size(); ++si)
      for (const auto& [c, steps] : chainOf(n, ps[si], starts[si]))
        if (std::find(starts.begin(), starts.end(), c) == starts.end() && seen.insert(c).second) {
          a.concepts.push_back(c);
          a.chain += (a.chain.empty() ? "" : "; ") + s.concepts[starts[si]].said + " -(" + n.said() + ")^" + std::to_string(steps) + "-> " + s.concepts[c].said;
        }
    if (a.concepts.empty()) return std::nullopt;
    a.how = "chain";
    return a;
  }
  
  // The concepts a question names: its longest runs of words (up to four) that are a concept's name, not only function
  // words -- the way in, by name, and nothing more.
  std::vector<std::uint32_t> namedIn(const std::string& q) const {
    std::vector<std::string> w;
    std::string cur;
    for (char c : q) {
      if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '\'' || (c & 0x80)) cur += char(std::tolower(static_cast<unsigned char>(c)));
      else if (!cur.empty()) w.push_back(cur), cur.clear();
    }
    if (!cur.empty()) w.push_back(cur);
    const auto& fw = synaptic::english::Grammar::functionWords();
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < w.size();) {
      std::size_t took = 0;
      for (std::size_t n = std::min<std::size_t>(4, w.size() - i); n >= 1 && !took; --n) {
        std::string phrase;
        bool content = false;
        for (std::size_t k = 0; k < n; ++k) phrase += (k ? " " : "") + w[i + k], content = content || !fw.count(w[i + k]);
        if (!content) continue;
        if (const auto it = byLower_.find(phrase); it != byLower_.end()) {
          for (std::uint32_t c : it->second)
            if (std::find(out.begin(), out.end(), c) == out.end()) out.push_back(c);
          took = n;
        }
      }
      i += took ? took : 1;
    }
    return out;
  }
  
  // Navigation from the concepts a question names, where its reads answer nothing: what every program carries each of
  // them into (its point carried, every cap the program carries into tested) and what every program carries into it
  // (its cap carried back, every point tested). The answer is what is reached from every named concept that reaches
  // anything: decided by incidence alone -- no ranking, no count.
  Answer navigate(const std::vector<std::uint32_t>& named) {
    if (programs_.perConcept()) {   // each named concept's own programs: what they carry it into, and into it
      std::vector<std::set<std::uint32_t>> R(named.size());
      for (std::size_t j = 0; j < named.size(); ++j)
        for (const OperatorProgram* p : programs_.around(named[j])) {
          for (std::uint32_t c : carry(*p, s, named[j])) R[j].insert(c);
          for (std::uint32_t c : carriedInto(*p, s, named[j])) R[j].insert(c);
        }
      return meetOf(named, std::move(R));
    }
    Answer a;
    const auto t0 = std::chrono::steady_clock::now();
    const auto all = programs_.all();
    if (std::getenv("OPERATORS_EXPLAIN"))
      std::fprintf(stderr, "  navigation: %zu programs built in %.0f ms\n", all.size(),
                   std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    // the fused path (fast.hpp): the space's points packed once, each program packed when first used, all the named
    // concepts carried through it in one batch
    auto& packed = packed_;
    const bool check = check_;
    std::vector<std::set<std::uint32_t>> R(named.size());
    for (const OperatorProgram* p : all) {
      auto it = packed.find(p);
      if (it == packed.end()) {   // packed by the factory, beside the program; else packed here from its reflections
        fast::Packed f;
        std::string file = programs_.fileOf(p);
        if (file.size() > 3) file.replace(file.size() - 3, 3, ".fast");
        if (!fast::load(f, file) || f.D != p->D) f = fast::pack(*p, p->D);
        it = packed.emplace(p, std::move(f)).first;
      }
      const auto hits = fast::carryMany(*p, it->second, named);
      for (std::size_t j = 0; j < named.size(); ++j) {
        for (std::uint32_t c : hits[j]) R[j].insert(c);
        if (p->capOf(named[j]))
          for (std::uint32_t c : fast::carriedIntoFast(*p, it->second, named[j])) R[j].insert(c);
        if (check) {
          std::set<std::uint32_t> exact, quick(hits[j].begin(), hits[j].end());
          for (std::uint32_t c : carry(*p, s, named[j])) exact.insert(c);
          if (exact != quick) ++fastDisagreements;
          if (p->capOf(named[j])) {
            const auto e2 = carriedInto(*p, s, named[j]);
            const auto q2 = fast::carriedIntoFast(*p, it->second, named[j]);
            if (std::set<std::uint32_t>(e2.begin(), e2.end()) != std::set<std::uint32_t>(q2.begin(), q2.end())) ++fastDisagreements;
          }
        }
      }
    }
    return meetOf(named, std::move(R));
  }
  // What every named concept that reaches anything reaches (else what any two of them do): incidence alone.
  Answer meetOf(const std::vector<std::uint32_t>& named, std::vector<std::set<std::uint32_t>> R) {
    Answer a;
    std::vector<std::set<std::uint32_t>> reach;
    std::vector<std::uint32_t> from;
    for (std::size_t j = 0; j < named.size(); ++j) {
      std::set<std::uint32_t> r = std::move(R[j]);
      for (std::uint32_t m : named) r.erase(m);
      if (!r.empty()) reach.push_back(std::move(r)), from.push_back(named[j]);
    }
    if (reach.size() < 2) return a;   // one named concept alone says nothing of which of its neighbours is asked
    std::set<std::uint32_t> meet = reach[0];
    for (std::size_t i = 1; i < reach.size(); ++i) {
      std::set<std::uint32_t> both;
      for (std::uint32_t c : meet)
        if (reach[i].count(c)) both.insert(c);
      meet = std::move(both);
    }
    if (meet.empty())   // a named concept that reaches nothing the others do: what any two of them both reach
      for (std::size_t i = 0; i < reach.size(); ++i)
        for (std::size_t j = i + 1; j < reach.size(); ++j)
          for (std::uint32_t c : reach[i])
            if (reach[j].count(c)) meet.insert(c);
    if (meet.empty()) return a;
    a.concepts.assign(meet.begin(), meet.end());
    a.how = "navigation";
    for (std::uint32_t n : from) a.chain += (a.chain.empty() ? "" : "; ") + s.concepts[n].said;
    a.chain += " -> " + listed(s, a.concepts);
    return a;
  }
  
  // A question answered by the operators its reads name, in turn, the first that answers: the reads as said; then the
  // verb in each role the question did not say (synaptic's wider reads, meant for where what was said answers
  // nothing); then the verb with no role; then, for a verb said with none, the verb in each role.
  Answer ask(const std::string& q) {
    if (explain) std::fprintf(stderr, "Q: %s\n", q.c_str());
    if (std::getenv("NAV_FIRST")) {
      Answer n = navigateNamed(q);
      if (!n.concepts.empty()) return n;
    }
    const std::vector<synaptic::english::Ask> asks = synaptic::english::asksOf(q);
    const auto nameOf = [](const synaptic::english::Ask& x) {
      const auto& t = x.read.op.terms[0];
      return Name{t.verb, t.role, t.denied};
    };
    for (const auto& x : asks)
      if (!x.wider)
        if (auto a = answer(x, nameOf(x), "said")) return *a;
    for (const auto& x : asks)
      if (x.wider)
        if (auto a = answer(x, nameOf(x), "wider")) return *a;
    // The converse (a passive's agent is the active subject: "X was coached by Y" is "Y coached X"): a question of the
    // active verb asked of the passive's mapping undone -- "? v o" as "o v@by ?", "s v ?" as "? v@by s" -- and a
    // question of the passive ("s v@by ?") asked of the active ("? v s"). The same facts, read the other way round.
    for (const auto& x : asks)
      if (!x.wider && !x.polar) {
        Name n = nameOf(x);
        if (n.role.empty()) n.role = "by";
        else if (n.role == "by") n.role.clear();
        else continue;
        synaptic::english::Ask y = x;
        y.back = !x.back;
        if (auto a = answer(y, n, "converse")) return *a;
      }
    for (const auto& x : asks)
      if (!x.wider && !nameOf(x).role.empty()) {
        Name n = nameOf(x);
        n.role.clear();
        if (auto a = answer(x, n, "noRole")) return *a;
      }
    for (const auto& x : asks)
      if (!x.wider && !x.polar && nameOf(x).role.empty())
        for (const std::string& r : synaptic::english::Grammar::prepositions()) {
          Name n = nameOf(x);
          n.role = r;
          if (auto a = answer(x, n, "role")) return *a;
        }
    return navigateNamed(q);
  }
  Answer navigateNamed(const std::string& q) {
    const auto named = namedIn(q);
    if (explain) {
      std::fprintf(stderr, "  named:");
      for (std::uint32_t c : named) std::fprintf(stderr, " [%s]", s.concepts[c].said.c_str());
      std::fprintf(stderr, "\n");
    }
    return navigate(named);
  }

 private:
  // The operator composed with itself from `start`: in one program (its mappings, contracted into each cap reached), or,
  // in a session of concept programs, from each concept reached by its own program in turn -- until nothing new is.
  std::vector<std::pair<std::uint32_t, std::size_t>> chainOf(const Name& n, const OperatorProgram* p, std::uint32_t start) {
    if (!programs_.perConcept()) return p ? chain(*p, s, start) : std::vector<std::pair<std::uint32_t, std::size_t>>{};
    std::vector<std::pair<std::uint32_t, std::size_t>> out;
    std::set<std::uint32_t> seen = {start};
    std::vector<std::uint32_t> front = {start};
    for (std::size_t step = 1; !front.empty(); ++step) {
      std::vector<std::uint32_t> next;
      for (std::uint32_t x : front)
        if (const OperatorProgram* q = programs_.find(n, x))
          for (std::uint32_t c : carry(*q, s, x))
            if (seen.insert(c).second) out.push_back({c, step}), next.push_back(c);
      front = std::move(next);
    }
    return out;
  }
  const Space& s;
  Programs& programs_;
  std::map<const OperatorProgram*, fast::Packed> packed_;
  bool check_ = false;
  std::map<std::string, std::vector<std::uint32_t>> byLower_;
};

}  // namespace operators
