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
#include "program.hpp"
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
  std::vector<double> depth;  // each concept's depth: the carried point's coordinate on its axis (empty: none carried)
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
  // How two concepts are related: the shortest way from one to the other by the programs (Closure of Around: each
  // step what some operator carries a concept into, incidence), every step confirmed by its operator's cap test, said
  // back -- "kill bacteria, then spread disease" -- with its source ("Penicillin kill bacteria; bacteria spread disease").
  bool related(const synaptic::Statement& rel, Answer& out) {
    const auto from = s.named(synaptic::english::phrase(rel.subject), rel.subject.name);
    const auto to = s.named(synaptic::english::phrase(rel.object), rel.object.name);
    if (from.empty() || to.empty()) return false;
    const auto forward = std::make_shared<const program::Around>(resolver(), taking(), s, false);
    const program::Closure ways(forward, s, {}, walk());
    const program::Concepts way = ways.way(from, std::set<std::uint32_t>(to.begin(), to.end()));
    if (way.size() < 2) return false;
    std::string phrase, source, at = s.concepts[way[0]].said;
    for (std::size_t i = 1; i < way.size(); ++i) {
      const auto op = forward->by(way[i - 1], way[i]);   // the operator of this step, its cap test held
      if (!op) return false;
      const std::string verb = op->said(), there = s.concepts[way[i]].said;
      phrase += (phrase.empty() ? "" : ", then ") + verb + " " + there;
      source += (source.empty() ? "" : "; ") + at + " " + verb + " " + there;
      at = there;
    }
    out.concepts = {way.back()};
    out.how = "related", out.chain = source, out.relation = phrase;
    return true;
  }
  std::string said(const Answer& a) const {
    if (!a.relation.empty()) return a.relation; return a.polar.empty() ? listed(s, a.concepts) : a.polar; }

  // What a clause asks ("the animal that chased the mouse": ? chase mouse): its answers, by its operator's cap tests.
  std::vector<std::uint32_t> clauseAnswers(const synaptic::Statement& inner) {
    if (inner.op.terms.empty() || inner.op.terms[0].inner) return {};
    const bool back = inner.askSubject;
    const synaptic::Concept& k = back ? inner.object : inner.subject;
    const auto& t = inner.op.terms[0];
    const program::Operator op(Name{t.verb, t.role, t.denied}, resolver(), s);
    std::vector<std::uint32_t> out;
    std::set<std::uint32_t> seen;
    for (const std::uint32_t i : s.named(synaptic::english::phrase(k), k.name))
      if (op.holds(i)) add(out, seen, back ? op.carriedInto(i) : op.carry(i), {i});
    return out;
  }
  // A clause's point: the concept it names carried by its operator's mapping (back where it asks the subject) -- what a
  // question asked through it chains its own mapping onto.
  Point clausePoint(const synaptic::Statement& inner) {
    if (inner.op.terms.empty() || inner.op.terms[0].inner) return {};
    const synaptic::Concept& k = inner.askSubject ? inner.object : inner.subject;
    const auto& t = inner.op.terms[0];
    const program::Operator op(Name{t.verb, t.role, t.denied}, resolver(), s, walk());
    Point from;
    for (const std::uint32_t i : s.named(synaptic::english::phrase(k), k.name))
      if (op.holds(i)) from[i] = 1;
    return from.empty() ? Point{} : op.carried(unitOf(std::move(from)), inner.askSubject);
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

  // One read of the question under one operator's program: the answer it gives, or none.
  std::optional<Answer> answer(const synaptic::english::Ask& x, const Name& n, const char* pass) {
    std::vector<std::uint32_t> starts = s.named(x.known, x.knownLemma);
    const synaptic::Concept& known = x.back ? x.read.object : x.read.subject;
    const bool chained = starts.empty() && known.query;   // asked through a clause: its mapping, then this one
    if (chained) starts = clauseAnswers(*known.query);
    const auto op = std::make_shared<const program::Operator>(n, resolver(), s, walk());
    bool held = false;
    for (std::uint32_t i : starts) held = held || op->holds(i);
    if (explain)
      std::fprintf(stderr, "  %-6s %s [%s] %s %s  -- concept %s, program %s\n", pass, x.polar ? "test " : x.back ? "? v o" : "s v ?", n.key().c_str(),
                   x.known.c_str(), x.polar ? x.tested.c_str() : "", starts.empty() ? "NOT HELD" : "held", held ? "held" : "NOT HELD");
    if (starts.empty()) return std::nullopt;
    Answer a;
    if (x.polar) {
      const std::vector<std::uint32_t> tested = s.named(x.tested, x.read.object.name);
      if (tested.empty()) return std::nullopt;
      for (std::size_t j = 0; j < tested.size() && !held; ++j) held = op->holds(tested[j]);   // the operator held there
      if (!held) return std::nullopt;
      a.polar = "no", a.how = "cap test";
      for (std::uint32_t i : starts)
        for (std::uint32_t j : tested)
          if (op->holds(i) && op->test(i, j)) a.polar = "yes", a.chain = s.concepts[i].said + " -" + n.said() + "-> " + s.concepts[j].said, a.facts.push_back({i, j, n});
      if (a.facts.empty()) a.facts.push_back({starts[0], tested[0], n});
      if (a.chain.empty()) a.chain = s.concepts[starts[0]].said + " -" + n.said() + "-> " + s.concepts[tested[0]].said + " (not carried)";
      return a;
    }
    if (!held) return std::nullopt;
    std::set<std::uint32_t> seen;
    for (std::uint32_t i : starts) {
      if (!op->holds(i)) continue;
      const std::size_t before = a.concepts.size();
      add(a.concepts, seen, x.back ? op->carriedInto(i) : op->carry(i), starts);
      for (std::size_t k = before; k < a.concepts.size(); ++k)
        a.facts.push_back(x.back ? Answer::Said{a.concepts[k], i, n} : Answer::Said{i, a.concepts[k], n});
    }
    if (!a.concepts.empty()) {
      // the start's point carried by the operator's conformal mapping -- chained onto the clause's, where the question
      // is asked through one: the answers the cap tests found, deepest first
      Point from;
      const Point clause = chained ? clausePoint(*known.query) : Point{};
      for (std::uint32_t i : starts)
        if (op->holds(i)) from[i] = chained && clause.count(i) ? clause.at(i) : 1.0;
      const Point to = op->carried(unitOf(std::move(from)), x.back);
      byDepth(a, to);
      a.how = "cap test";
      a.chain = x.back ? listed(s, a.concepts) + " -" + n.said() + "-> " + listed(s, starts) : listed(s, starts) + " -" + n.said() + "-> " + listed(s, a.concepts);
      return a;
    }
    if (x.back) return std::nullopt;
    // the operator chained with itself (Closure): what its steps reach, each as deep as the walk's fused mappings
    // carry the start onto it
    Point to;
    for (std::uint32_t i : starts) {
      if (!op->holds(i)) continue;
      const program::Closure closure(op, s, programs_.perConcept() ? std::function<const OperatorProgram*(std::uint32_t)>{}
                                                                  : [this, n](std::uint32_t c) { return programs_.find(n, c); }, walk());
      const auto reached = closure.reach(i);
      for (const auto& [c, steps] : reached)
        if (std::find(starts.begin(), starts.end(), c) == starts.end() && seen.insert(c).second) {
          a.concepts.push_back(c);
          a.chain += (a.chain.empty() ? "" : "; ") + s.concepts[i].said + " -(" + n.said() + ")^" + std::to_string(steps) + "-> " + s.concepts[c].said;
        }
      for (const auto& [c, d] : closure.walk(i, reached)) to[c] = std::max(to.count(c) ? to[c] : 0.0, d);
    }
    if (a.concepts.empty()) return std::nullopt;
    byDepth(a, to);
    a.how = "chain";
    return a;
  }

  // A read its operator does not hold at the concept it names, answered by composing mappings: the start carried by
  // every mapping its concepts take part in (parts: no denial; asked what it is, only what it is), step by step, until the point lies on concepts the asked operator holds
  // (or adds no concept: the walk ends where the geometry does), then by the asked operator's own. Each answer the
  // cap tests give where the walk's end point lands is decomposed into the way the walk carried the start onto it, every hop of it confirmed by
  // its operator's cap test, and said back; each as deep as its way carries the start (alongWay: fact by fact, each
  // fact's turn and its dilation).
  std::optional<Answer> composed(const synaptic::english::Ask& x, const Name& n) {
    const std::vector<std::uint32_t> starts = s.named(x.known, x.knownLemma);
    if (starts.empty()) return std::nullopt;
    const program::Operator op(n, resolver(), s, walk());
    for (std::uint32_t i : starts)
      if (op.holds(i)) return std::nullopt;   // held: the reads answer it, or nothing does
    Point start;
    for (std::uint32_t i : starts) start[i] = 1;
    program::Composed w(start);
    std::set<std::uint32_t> seen(starts.begin(), starts.end());
    std::vector<std::uint32_t> held;
    for (std::size_t k = 0; k < kComposedSteps; ++k) {
      const std::vector<std::uint32_t> on = program::followed(w.at());
      for (std::uint32_t c : on)
        if (!std::count(starts.begin(), starts.end(), c) && op.holds(c)) held.push_back(c);
      if (!held.empty()) break;
      w.then(parts(on, x.back, n.verb == "be" && n.role.empty()));
      programs_.walked(w.at());
      std::size_t grew = 0;
      for (std::uint32_t c : program::followed(w.at())) grew += seen.insert(c).second;
      if (!grew) break;
    }
    if (held.empty()) return std::nullopt;
    w.then({{n, op.fused(held, x.back)}});
    programs_.walked(w.at());
    Answer a;
    Point to;
    const std::vector<std::uint32_t> landed = program::followed(w.at());   // where the walk's end point lies
    std::map<std::uint32_t, std::vector<program::Composed::Hop>> ways;
    std::set<std::uint32_t> got;
    for (std::uint32_t h : held)
      for (std::uint32_t c : x.back ? op.carriedInto(h) : op.carry(h)) {
        if (std::count(starts.begin(), starts.end(), c) || got.count(c) || !std::binary_search(landed.begin(), landed.end(), c)) continue;
        const auto way = w.decompose(c);
        bool sound = !way.empty() && std::count(starts.begin(), starts.end(), way.front().from) && way.back().to == c;
        for (const auto& hop : way)
          sound = sound && program::Operator(hop.op, resolver(), s).test(x.back ? hop.to : hop.from, x.back ? hop.from : hop.to);
        if (!sound) continue;
        got.insert(c), a.concepts.push_back(c), ways[c] = way;
        to[c] = alongWay(way, x.back);
      }
    if (a.concepts.empty()) return std::nullopt;
    byDepth(a, to);
    for (std::uint32_t c : a.concepts) {   // each answer's way, deepest first, its facts in the walk's order
      const auto& way = ways.at(c);
      std::string said = s.concepts[way.front().from].said;
      for (const auto& hop : way) {
        said += " -" + hop.op.said() + "-> " + s.concepts[hop.to].said;
        a.facts.push_back(x.back ? Answer::Said{hop.to, hop.from, hop.op} : Answer::Said{hop.from, hop.to, hop.op});
      }
      a.chain += (a.chain.empty() ? "" : "; ") + said;
    }
    a.how = "composed";
    return a;
  }
  // The start carried along a way, fact by fact: each hop the whole mapping of its fact -- its micro program's turn,
  // then (forward) the dilation about the cap it lands in (ConceptTurn::lambdaToward; undone, it lands on a subject,
  // where no fact made a cap) -- and its coordinate on the way's end at the last: how deep the way carries the start.
  double alongWay(const std::vector<program::Composed::Hop>& way, bool back) {
    if (way.empty()) return 0;
    Point P = {{way.front().from, 1.0}};
    for (const auto& hop : way) {
      const OperatorProgram* p = programs_.find(hop.op, hop.from);
      if (!p) return 0;
      Point next;
      for (const auto& [x, w] : P) {
        const Point img = imageOf(*p, x, back);
        if (img.empty()) next[x] += w;   // a concept the program does not hold: where it was
        for (const auto& [axis, v] : img) next[axis] += w * v;
      }
      P = back || !p->turned ? std::move(next) : dilatedAbout(std::move(next), hop.to, p->turned->lambdaToward(hop.to));
    }
    const auto it = P.find(way.back().to);
    return it == P.end() ? 0 : it->second;
  }
  // One step of a composed walk: each operator the concepts `on` take part in, its mapping on them -- a part each. A
  // denial carries nothing on (what is not done leads nowhere); what something is composes only through what it is.
  // Every micro program the step wakes is turned at once (imagesOf: one dispatch on a device).
  std::vector<program::Composed::Part> parts(const std::vector<std::uint32_t>& on, bool back, bool onlyBe) {
    std::vector<std::pair<const OperatorProgram*, std::uint32_t>> at;
    std::vector<Name> ops;
    for (std::uint32_t c : on)
      for (const Name& m : programs_.taking(c)) {
        if (m.denied || (onlyBe && !(m.verb == "be" && m.role.empty()))) continue;
        if (const OperatorProgram* p = programs_.find(m, c)) at.push_back({p, c}), ops.push_back(m);
      }
    std::vector<Point> img = imagesOf(at, back);
    std::map<std::string, program::Composed::Part> by;
    for (std::size_t i = 0; i < at.size(); ++i) {
      if (img[i].empty()) continue;
      auto& p = by[ops[i].key()];
      p.op = ops[i];
      p.map.image[at[i].second] = std::move(img[i]);
    }
    std::vector<program::Composed::Part> out;
    for (auto& [k, p] : by) out.push_back(std::move(p));
    return out;
  }
  // a guard, as jacobi's: a composed walk ends where its point adds no concept, or held; never past this many steps
  static constexpr std::size_t kComposedSteps = 6;

  // An answer's concepts ordered by how deep the carried point lies on each one's axis (deepest first; ties as they
  // stand), each fact with its concept, and each concept's depth kept.
  static void byDepth(Answer& a, const Point& to) {
    const auto at = [&](std::uint32_t c) {
      const auto it = to.find(c);
      return it == to.end() ? 0.0 : it->second;
    };
    std::stable_sort(a.concepts.begin(), a.concepts.end(), [&](std::uint32_t x, std::uint32_t y) { return at(x) > at(y); });
    std::stable_sort(a.facts.begin(), a.facts.end(), [&](const Answer::Said& x, const Answer::Said& y) {
      const auto pos = [&](const Answer::Said& f) {
        return std::size_t(std::find(a.concepts.begin(), a.concepts.end(), f.o) != a.concepts.end()
                               ? std::find(a.concepts.begin(), a.concepts.end(), f.o) - a.concepts.begin()
                               : std::find(a.concepts.begin(), a.concepts.end(), f.s) - a.concepts.begin());
      };
      return pos(x) < pos(y);
    });
    a.depth.clear();
    for (std::uint32_t c : a.concepts) a.depth.push_back(at(c));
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
        std::vector<std::uint32_t> got;
        if (s.lowered) got = s.lowered(phrase);
        else if (const auto it = byLower_.find(phrase); it != byLower_.end()) got = it->second;
        if (!got.empty()) {
          for (std::uint32_t c : got)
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
    if (programs_.perConcept()) {   // each named concept's relations (Around: every operator it takes part in, both ways)
      const program::Around relations(resolver(), taking(), s, true);
      Point at;   // the walk stands on the named concepts, then on what their relations meet at
      for (std::uint32_t c : named) at[c] = 1;
      programs_.walked(unitOf(std::move(at)));
      std::vector<std::set<std::uint32_t>> R(named.size());
      for (std::size_t j = 0; j < named.size(); ++j)
        for (std::uint32_t c : relations.carry(named[j])) R[j].insert(c);
      Answer a = meetOf(named, std::move(R));
      Point met;
      for (std::uint32_t c : a.concepts) met[c] = 1;
      programs_.walked(unitOf(std::move(met)));
      return a;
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
    // the question as a program of reads, the first that answers: the reads as said; then the verb in each role the
    // question did not say (synaptic's wider reads); the converse (a passive's agent is the active subject: "? v o" as
    // "o v@by ?", "s v ?" as "? v@by s", and a passive's question asked of the active); the verb with no role; for a
    // verb said with none, the verb in each role; then navigation from the concepts it names.
    using R = program::Read<Answer>;
    std::vector<program::Q<Answer>> reads;
    const std::vector<synaptic::english::Ask> asks = synaptic::english::asksOf(q);
    const auto nameOf = [](const synaptic::english::Ask& x) {
      const auto& t = x.read.op.terms[0];
      return Name{t.verb, t.role, t.denied};
    };
    const auto read = [&](const synaptic::english::Ask& x, const Name& n, const char* pass) {
      reads.push_back(std::make_shared<R>([this, x, n, pass] { return answer(x, n, pass); }));
    };
    for (const auto& x : asks)
      if (!x.wider) read(x, nameOf(x), "said");
    for (const auto& x : asks)
      if (x.wider) read(x, nameOf(x), "wider");
    for (const auto& x : asks)
      if (!x.wider && !x.polar) {
        Name n = nameOf(x);
        if (n.role.empty()) n.role = "by";
        else if (n.role == "by") n.role.clear();
        else continue;
        synaptic::english::Ask y = x;
        y.back = !x.back;
        read(y, n, "converse");
      }
    for (const auto& x : asks)
      if (!x.wider && !nameOf(x).role.empty()) {
        Name n = nameOf(x);
        n.role.clear();
        read(x, n, "noRole");
      }
    for (const auto& x : asks)
      if (!x.wider && !x.polar && nameOf(x).role.empty())
        for (const std::string& r : synaptic::english::Grammar::prepositions()) {
          Name n = nameOf(x);
          n.role = r;
          read(x, n, "role");
        }
    for (const auto& x : asks)   // what no read answers directly: the mappings composed to where it is asked
      if (!x.wider && !x.polar) reads.push_back(std::make_shared<R>([this, x, nameOf] { return composed(x, nameOf(x)); }));
    reads.push_back(std::make_shared<R>([this, q]() -> std::optional<Answer> {
      Answer n = navigateNamed(q);
      if (n.concepts.empty()) return std::nullopt;
      return n;
    }));
    return program::FirstOf<Answer>(std::move(reads)).run().value_or(Answer{});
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
  program::Resolver resolver() { return [this](const Name& n, std::uint32_t c) { return programs_.find(n, c); }; }
  program::Walk walk() { return [this](const Point& P) { programs_.walked(P); }; }
  program::Taking taking() { return [this](std::uint32_t c) { return programs_.taking(c); }; }
  const Space& s;
  Programs& programs_;
  std::map<const OperatorProgram*, fast::Packed> packed_;
  bool check_ = false;
  std::map<std::string, std::vector<std::uint32_t>> byLower_;
};

}  // namespace operators
