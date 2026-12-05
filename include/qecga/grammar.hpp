// qecga/grammar.hpp -- the English program's own memory, in the multivector elliptic CGA engine: what reads a text's
// sentences and a question's words (english.hpp) without any other machine.
//
//   names       each name the program says (a word, a class, a verb's base, "present") a capsule, its point placed by the
//               name's fold alone; each fact of the program ("kills be verb", "kills form kill", "kills tense present") the
//               rotor carrying the subject's point onto the object's, under its verb as a predicate
//   a class     a capsule whose cap a word of it lands in: a word is of a class where its point, carried by the rotors of
//               its "be" facts, lies in that class's cap (the conformal test P . S >= 0) -- deduction, nothing looked up
//   a rule      compiled by code.hpp into an automaton, then held as a memory of its own: each state a capsule, each step
//               "p L q" a rotor under the label L, each accepting state carried by "be" into the cap of "accept", each state
//               carried by "phrase" into the cap of the phrase it reads a word of
//   a reading   a sentence's words read by carrying the states it is in by each word's labels; of the readings ending in
//               the cap of "accept", the ones lying deepest (each word read by a class or its own word 1, by any word 0),
//               then keeping to their phrases longest, then whose states' points lie nearest in turn (their inner products)
//
//   an action  each rule's alternative's action a memory of its own (qecga/acts.hpp): its parts capsules, their kinds
//              caps, their parts facts -- run on a reading by walking it, quoting the facts a text says or the reads a
//              question asks; a form's action the rules it is said by
#pragma once

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "qecga/acts.hpp"
#include "qecga/names.hpp"
#include "qecga/store.hpp"
#include "synaptic/code.hpp"

namespace qecga {

class Grammar : public synaptic::code::Host {
 public:
  Grammar() : lexicon_(0x6E61), code_(*this), acts_([this](const synaptic::Statement& s) { return ranked(s); }) {}   // the grammar's names: a domain of their own
  Grammar(const Grammar&) = delete;

  // A program run: its facts written into the grammar's memory, its rules compiled (code.hpp) and their actions made
  // into a memory of their own (qecga/acts.hpp).
  void run(std::string_view text) {
    for (const synaptic::Statement& s : synaptic::read(text, code_.bound())) {
      if (s.kind == synaptic::Statement::Code) {
        code_.item(s.code);
      } else if (s.kind == synaptic::Statement::Fact && s.op.terms.size() == 1 && !s.op.terms[0].inner && !s.subject.name.empty() &&
                 !s.object.name.empty()) {
        lexicon_.fact(s.subject.name, s.op.terms[0].verb, s.object.name);
      }
    }
    for (const auto& [rule, before] : code_.rulesMade()) acts_.make(rule.get(), *rule->body, before);
  }
  // What rule `rule` reads `words` as: of each reading the walk gives as deepest, the statements its action quotes or
  // reads (qecga/acts.hpp, the action as the memory's facts) -- each once, whichever readings say it; none from a
  // reading whose action does not hold.
  std::vector<synaptic::Statement> quoted(const std::string& rule, const std::vector<std::string>& words) {
    std::vector<synaptic::Statement> out;
    const auto at = code_.automaton(rule);
    if (!at || words.empty() || words.size() > 256) return out;
    std::set<std::string> said;
    for (const std::vector<std::uint32_t>& path : walk(*at, words)) {
      std::vector<synaptic::Statement> one;
      try {
        one = acts_.statements(*code_.parsed(*at, path, words));
      } catch (const synaptic::SyntaxError&) {
        continue;
      }
      for (synaptic::Statement& st : one)
        if (said.insert(synaptic::source(st)).second) out.push_back(std::move(st));
    }
    return out;
  }
  // A form read (code.hpp's `formed`): each of its readings, the word lists the rules its action names say
  // forwards with the words that reading's captures read (each rule given the captures it names) -- an empty list
  // where a rule says nothing of them. Which words go where, and what is said with them, is the program's alone.
  std::vector<std::vector<std::vector<std::string>>> formed(const std::string& form, const std::vector<std::string>& words) {
    std::string key = form;   // worked out once a form and words: a read of the grammar's memory, which never changes
    for (const std::string& w : words) key.append(1, '\x1f').append(w);
    if (const auto it = formed_.find(key); it != formed_.end()) return it->second;
    bounded(formed_);
    return formed_[key] = formedWorked(form, words);
  }
  std::unordered_map<std::string, std::vector<std::vector<std::vector<std::string>>>> formed_;
  std::vector<std::vector<std::vector<std::string>>> formedWorked(const std::string& form, const std::vector<std::string>& words) {
    std::vector<std::vector<std::vector<std::string>>> out;
    for (const auto& f : code_.formed(form, words)) {
      std::vector<std::vector<std::string>> lists;
      for (const std::string& r : acts_.says(f.rule, f.alt)) {
        const auto a = code_.automaton(r);
        std::map<std::string, std::vector<std::string>> parts;
        for (const std::string& c : code_.captures(r))
          if (const auto it = f.parts.find(c); it != f.parts.end()) parts[c] = it->second;
        const auto said = a ? say(*a, parts) : std::vector<std::vector<std::string>>{};
        lists.push_back(said.empty() ? std::vector<std::string>{} : said.front());
      }
      out.push_back(std::move(lists));
    }
    return out;
  }
  // A form said again (a stage of saying): `words` as the rule its reading's action names says them, with that reading's
  // captures and the parts `given` (a given part over a capture of the same name; each said whole where the rule names
  // it, and any compared by a "same-" type). Nothing where the form does not read
  // them, or its readings say them in more than one way -- the words are then as they were.
  std::optional<std::vector<std::string>> restated(const std::string& form, const std::vector<std::string>& words,
                                                   const std::map<std::string, std::vector<std::string>>& given) {
    std::set<std::vector<std::string>> said;
    for (const auto& f : code_.formed(form, words))
      for (const std::string& r : acts_.says(f.rule, f.alt)) {
        const auto a = code_.automaton(r);
        if (!a) continue;
        std::map<std::string, std::vector<std::string>> parts, compared = given;
        for (const auto& [c, w] : f.parts) compared.emplace(c, w);
        for (const std::string& c : code_.captures(r))
          if (const auto it = compared.find(c); it != compared.end()) parts[c] = it->second;
        for (auto& x : say(*a, parts, &compared)) said.insert(std::move(x));
      }
    if (said.size() != 1) return std::nullopt;
    return *said.begin();
  }
  // The rules a form's action names, for any words it reads (a form that names the stages of a saying).
  std::vector<std::string> stagesOf(const std::string& form, const std::vector<std::string>& words) {
    for (const auto& f : code_.formed(form, words)) return acts_.says(f.rule, f.alt);
    return {};
  }
  // Whether rule `rule` reads `words` in any way (each alternative its own).
  bool reads(const std::string& rule, const std::vector<std::string>& words) {
    const auto a = code_.automaton(rule);
    return a && !words.empty() && words.size() <= 256 && !walk(*a, words, true).empty();
  }
  std::shared_ptr<const synaptic::code::Automaton> automatonOf(const std::string& rule) { return code_.automaton(rule); }
  bool holds(const std::string& name) const { return lexicon_.holds(name); }
  // Whether the program teaches a word anything -- a fact of it, a rotor of the grammar's memory carrying its point (a
  // word of a class, a verb's form): the program's own words, none of them a concept of what is read.
  bool taught(const std::string& word) const { return lexicon_.says(lexicon_.found(word)); }
  std::vector<std::string> taughtWords() const {
    std::vector<std::string> out;
    lexicon_.each([&](const std::string& n, std::uint64_t id) {
      if (lexicon_.says(id)) out.push_back(n);
    });
    return out;
  }

  // What the memory's facts carry a name onto under a verb (each where the carried point lies in the answer's cap).
  std::vector<std::string> answers(const std::string& s, const std::string& v) const {
    std::vector<std::string> out;
    if (const std::uint64_t id = lexicon_.found(s))
      for (std::uint64_t c : lexicon_.deduced(id, v)) out.push_back(lexicon_.name(c));
    return out;
  }
  std::vector<std::string> answersBack(const std::string& o, const std::string& v) const {
    std::vector<std::string> out;
    if (const std::uint64_t id = lexicon_.found(o))
      for (std::uint64_t c : lexicon_.abduced(id, v)) out.push_back(lexicon_.name(c));
    return out;
  }

  // Whether a word is of a class: its point, carried by "be", lies in the class's cap. Of no class named (""): whether
  // "be" carries it anywhere at all.
  bool is(const std::string& word, const std::string& cls) override {
    const std::vector<std::string>& of = classesOf(lower(word));
    return cls.empty() ? !of.empty() : std::find(of.begin(), of.end(), cls) != of.end();
  }

  // The present form of a verb: of the forms "form" carries back onto it, the one "tense" carries into the cap of
  // "present"; the verb itself where there is none.
  std::string present(const std::string& verb) const {
    for (const std::string& f : answersBack(verb, "form")) {
      const auto t = answers(f, "tense");
      if (std::find(t.begin(), t.end(), "present") != t.end()) return f;
    }
    return verb;
  }
  // The form a word is a form of ("kills" -> "kill"): where "form" carries it; else what its ending's "stem" leaves --
  // the one stem it says, or of several ("-ed": "named" -> "nam", "name"), the one that is a base; the word elsewhere.
  std::string base(const std::string& word) {
    const std::string w = lower(word);
    if (const auto b = answers(w, "form"); !b.empty()) return b.front();
    const std::vector<std::string> st = stems(w, false);
    if (st.size() == 1) return st.front();
    for (const std::string& c : st)
      if (is(c, "base")) return c;
    return w;
  }
  // A noun's singular: what "singular" carries it to; itself where it is "invariant"; else the stem its ending says,
  // of the endings a plural may have ("plural": "-ies" -> "-y"; "-ss", "-us" stand for themselves); itself elsewhere.
  std::string singular(const std::string& word) {
    const std::string w = lower(word);
    if (is(w, "invariant")) return w;
    if (const auto b = answers(w, "singular"); !b.empty()) return b.front();
    const std::vector<std::string> st = stems(w, true);
    return st.size() == 1 ? st.front() : w;
  }

  // ---- a rule's automaton as a memory of its own
  // A way a sentence's words may be read to a state: how deep and near it lies, and the states before it.
  struct Way {
    double fit = 0, near = 0, close = 0;
    int turns = 0;   // the words read through a "be" rotor (a class), not at their own point
    std::vector<std::uint32_t> from;   // the states before it, ascending
    bool over(const Way& o) const {
      if (fit != o.fit) return fit > o.fit;
      if (turns != o.turns) return turns < o.turns;
      if (near != o.near) return near > o.near;
      return close > o.close;
    }
    bool like(const Way& o) const { return fit == o.fit && turns == o.turns && near == o.near && close == o.close; }
  };
  struct Held {
    std::uint32_t q = 0;
    Way way;
  };
  // A state's capsule, its steps' rotors, its "be accept" and its phrase are made the first time a sentence reaches it.
  struct Walker {
    Names m{0x5354};                                                           // the automaton's states and steps
    std::vector<std::uint64_t> state;                                          // each state's capsule (0: not made)
    std::vector<std::uint8_t> stepsMade;                                       // whether its steps' rotors are made
    std::unordered_map<std::uint64_t, std::uint32_t> stateOf;
    std::vector<std::string> phrase;                                           // each state's phrase ("": none)
    std::vector<std::string> name;                                             // each state's name
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> step;      // (state, label): the states it carries onto
    std::unordered_map<std::uint32_t, bool> ends;
    std::unordered_map<std::uint64_t, double> near, close;
    std::unordered_map<std::string, std::map<std::string, double>> deep;
    // labels as numbers: each label's name and whether it is read through a turn; each state's labels, once each; a
    // word's labels and depths -- what the walk compares, numbers, never names
    std::unordered_map<std::string, std::uint32_t> labelId;
    std::vector<std::string> label;
    std::vector<std::uint8_t> turns;
    std::vector<std::vector<std::uint32_t>> labelsAt;
    std::unordered_map<std::string, std::vector<std::pair<std::uint32_t, double>>> deepIds;
    // a walk's ways, kept between walks so their storage is used again: each word's states (the first `held[i]` of
    // `ways[i]`), and where a state is among the ways of the word being read (`slot`, valid where `stamp` is that word's)
    std::vector<std::vector<Held>> ways;
    std::vector<std::size_t> held;
    std::vector<std::uint64_t> stamp;
    std::vector<std::uint32_t> slot;
    std::uint64_t gen = 0;
    std::vector<std::int64_t> negOf;   // "un-" a label: that label's number (-1: none)
    std::function<int(const std::string&)> turnedOf;   // whether a label reads a word through a turn (the grammar's)
    std::uint32_t idOf(const std::string& L) {
      if (const auto it = labelId.find(L); it != labelId.end()) return it->second;
      const std::int64_t neg = L.rfind("un-", 0) == 0 ? std::int64_t(idOf(L.substr(3))) : -1;
      label.push_back(L), turns.push_back(std::uint8_t(turnedOf(L))), negOf.push_back(neg);
      return labelId[L] = std::uint32_t(label.size() - 1);
    }
    // How deep a word (its labels and depths) lies under label L: -1 where L does not read it. "un-" a label reads a
    // word that label does not -- its point outside that cap (X . S < 0) -- where it is, 0.
    double depthAt(const std::vector<std::pair<std::uint32_t, double>>& deep, std::uint32_t L) const {
      const auto of = [&](std::uint32_t l) {
        const auto d = std::find_if(deep.begin(), deep.end(), [&](const auto& x) { return x.first == l; });
        return d == deep.end() ? -1.0 : d->second;
      };
      if (negOf[L] < 0) return of(L);
      return of(std::uint32_t(negOf[L])) < 0 ? 0.0 : -1.0;
    }
  };

  std::vector<std::vector<std::uint32_t>> walk(const synaptic::code::Automaton& a, const std::vector<std::string>& words, bool each = false) override {
    // a form's walk (each): how deep a way lies decides alone, and each alternative is its own
    const auto over = [each](const Way& x, const Way& y) { return each ? x.fit > y.fit : x.over(y); };
    const auto like = [each](const Way& x, const Way& y) { return each ? x.fit == y.fit : x.like(y); };
    Walker& wk = walker(a);
    bounded(wk.deep), bounded(wk.deepIds);
    const std::size_t n = words.size();
    std::vector<const std::vector<std::pair<std::uint32_t, double>>*> deep(n);   // each word's labels, by number
    for (std::size_t i = 0; i < n; ++i) deep[i] = &depthIds(wk, words[i]);
    if (wk.ways.size() < n + 1) wk.ways.resize(n + 1), wk.held.resize(n + 1);
    std::fill(wk.held.begin(), wk.held.begin() + std::ptrdiff_t(n + 1), std::size_t(0));
    // the way to state q among word i's: made (true) where it is new
    const auto wayTo = [&](std::size_t i, std::uint32_t q) -> std::pair<Way*, bool> {
      if (q >= wk.stamp.size()) wk.stamp.resize(std::max<std::size_t>(q + 1, wk.stamp.size() * 2), 0), wk.slot.resize(wk.stamp.size(), 0);
      std::vector<Held>& w = wk.ways[i];
      std::size_t& h = wk.held[i];
      if (wk.stamp[q] == wk.gen) return {&w[wk.slot[q]].way, false};
      if (h == w.size()) w.emplace_back();
      wk.stamp[q] = wk.gen, wk.slot[q] = std::uint32_t(h);
      w[h].q = q;
      return {&w[h++].way, true};
    };
    ++wk.gen;
    {
      Way& start = *wayTo(0, 0).first;   // the states each word may be read at, and how
      start.fit = start.near = start.close = 0, start.turns = 0, start.from.clear();
    }
    for (std::size_t i = 0; i < n; ++i) {
      ++wk.gen;   // word i+1's states
      for (std::size_t j = 0; j < wk.held[i]; ++j) {
        const std::uint32_t p = wk.ways[i][j].q;
        stepsOf(wk, a, p);
        for (const std::uint32_t L : wk.labelsAt[p]) {   // the labels p has steps under that the word is read by
          const double d = wk.depthAt(*deep[i], L);
          if (d < 0) continue;
          for (const std::uint32_t q : stepped(wk, p, L)) {
            const Way& wp = wk.ways[i][j].way;
            const Fit f = Fit{wp.fit, wp.near, wp.close}.then(d, nearness(wk, p, q), closeness(wk, p, q));
            const Way way{f.fit, f.near, f.close, wp.turns + wk.turns[L], {}};   // its states before it: given where it is kept
            const auto [held, made] = wayTo(i + 1, q);
            if (made || over(way, *held)) {
              held->fit = way.fit, held->near = way.near, held->close = way.close, held->turns = way.turns;
              held->from.assign(1, p);
            } else if (like(way, *held)) {
              auto& fr = held->from;
              if (const auto k = std::lower_bound(fr.begin(), fr.end(), p); k == fr.end() || *k != p) fr.insert(k, p);
            }
          }
        }
      }
      if (wk.held[i + 1] == 0) return {};
    }
    std::set<std::uint32_t> ends;
    std::map<std::size_t, std::pair<std::set<std::uint32_t>, Way>> byAlt;   // a form's: each alternative's deepest
    for (std::size_t j = 0; j < wk.held[n]; ++j) {
      const std::uint32_t q = wk.ways[n][j].q;
      const Way& w = wk.ways[n][j].way;
      if (!ending(wk, a, q)) continue;
      auto& [at, best] = byAlt[each ? a.state(q).stack.front().alt : 0];
      if (at.empty() || over(w, best)) at = {q}, best = w;
      else if (like(w, best)) at.insert(q);
    }
    for (const auto& [alt, e] : byAlt) ends.insert(e.first.begin(), e.first.end());
    // each word's ways by state, for the paths back
    const auto fromOf = [&](std::size_t i, std::uint32_t q) -> const std::vector<std::uint32_t>& {
      for (std::size_t j = 0; j < wk.held[i]; ++j)
        if (wk.ways[i][j].q == q) return wk.ways[i][j].way.from;
      throw std::runtime_error("grammar walk: no way to a state on the path back");
    };
    std::vector<std::vector<std::uint32_t>> out;
    std::vector<std::uint32_t> path(n);
    const std::function<void(std::size_t, std::uint32_t)> back = [&](std::size_t i, std::uint32_t q) {
      path[i - 1] = q;
      if (i == 1) return out.push_back(path);
      for (const std::uint32_t p : fromOf(i, q)) back(i - 1, p);
    };
    for (const std::uint32_t q : ends) back(n, q);
    return out;
  }

  // A rule run forwards: from the start, each state a step carries the last onto that says a word -- the rule's own, or
  // the next word of the capture it is an element of (`parts`), said as its label says (`spoken`); a word of the rule's
  // own that is the element of a capture given is that capture's next word, where it is that word ("same-" a part
  // compares with `compared`, where given, else with `parts`). Of the sayings that
  // say every part whole and end in the cap of "accept", those lying deepest (the mean over the words said), then whose
  // states lie nearest in turn; sayings alike in both all given, each once.
  std::vector<std::vector<std::string>> say(const synaptic::code::Automaton& a, const std::map<std::string, std::vector<std::string>>& parts,
                                            const std::map<std::string, std::vector<std::string>>* compared = nullptr) {
    Walker& wk = walker(a);
    bounded(wk.deep);
    std::map<std::string, std::size_t> at;
    std::size_t given = 0;
    for (const auto& [n, w] : parts) at[n] = 0, given += w.size();
    const int bound = int(given) + 64;   // the words given, and as many of the rule's own as a saying may add
    std::vector<std::string> out;
    Fit run;
    double best = 0, nearest = 0;
    std::set<std::vector<std::string>> deepest;
    // each state's ways of saying each word of a part, worked out once a saying (the same state and word, by another way)
    std::unordered_map<std::uint64_t, std::vector<Spoken>> ways;
    std::vector<std::uint32_t> next;
    bool silent = false;   // a saying that hears every part and says nothing: given only where no other is
    const std::function<void(std::uint32_t, int)> on = [&](std::uint32_t p, int depth) {
      bool whole = true;
      for (const auto& [n, i] : at) whole = whole && i == parts.at(n).size();
      if (whole && out.empty() && given > 0 && ending(wk, a, p)) silent = true;
      if (whole && ending(wk, a, p) && !out.empty()) {
        const double mean = run.meanFit(out.size()), meanNear = run.meanNear(out.size());
        if (deepest.empty() || mean > best || (mean == best && meanNear > nearest)) deepest = {out}, best = mean, nearest = meanNear;
        else if (mean == best && meanNear == nearest) deepest.insert(out);
      }
      if (depth > bound) return;
      const std::size_t from = next.size();
      stepsOf(wk, a, p);
      for (const std::uint32_t L : wk.labelsAt[p])
        for (const std::uint32_t q : stepped(wk, p, L)) next.push_back(q);
      std::sort(next.begin() + std::ptrdiff_t(from), next.end());
      next.erase(std::unique(next.begin() + std::ptrdiff_t(from), next.end()), next.end());
      const std::size_t to = next.size();
      for (std::size_t k = from; k < to; ++k) {
        const std::uint32_t q = next[k];
        const synaptic::code::Automaton::State& st = a.state(q);
        const auto& f = st.stack.back();
        const synaptic::code::Element& e = a.rule(f.rule)->body->alts[f.alt][f.elem];
        const double dn = closeness(wk, p, q);
        const auto& top = st.stack.front();
        const std::string& part = a.rule(top.rule)->body->alts[top.alt][top.elem].capture;
        const auto it = part.empty() ? at.end() : at.find(part);
        if (!e.word.empty()) {
          if (it != at.end()) {   // a capture's word, where it is the rule's own
            if (it->second >= parts.at(part).size() || lower(parts.at(part)[it->second]) != lower(e.word)) continue;
            ++it->second;
          }
          out.push_back(e.word), run.add(Fit::word(), dn);
          on(q, depth + 1);
          out.pop_back(), run.undo(Fit::word(), dn);
          if (it != at.end()) --it->second;
          continue;
        }
        if (it == at.end() || it->second >= parts.at(part).size()) continue;
        const std::uint64_t key = (std::uint64_t(q) << 32) | (std::uint64_t(std::distance(at.begin(), it)) << 24) | std::uint64_t(it->second);
        auto w = ways.find(key);
        if (w == ways.end()) w = ways.emplace(key, spoken(wk, st.label, parts.at(part)[it->second], compared ? *compared : parts)).first;
        for (const Spoken& sp : w->second) {
          ++it->second;
          if (sp.said) {
            out.push_back(sp.word), run.add(Fit::part(sp.depth), dn);
            on(q, depth + 1);
            out.pop_back(), run.undo(Fit::part(sp.depth), dn);
          } else {
            on(q, depth + 1);
          }
          --it->second;
        }
      }
      next.resize(from);
    };
    on(0, 0);
    if (deepest.empty() && silent) return {std::vector<std::string>{}};
    return {deepest.begin(), deepest.end()};
  }
  // How a capture's word is said under its label, each way the label says it: the word said (none where it is heard and
  // not said) and how deep it lies. The label is the program's --
  //   a class          the word, where "be" carries it into that class's cap, at its depth there (its own word "w-...")
  //   a relation       what the program's facts under that predicate carry the word to ("be with-many are"), 1
  //   "lower"          the word in lower case; "capitalized" with a capital first
  //   "present"        the verb's present form, where the grammar teaches one other than the word, 1; "unpresent" the
  //                    base of a verb said in its present ("shares": "share"), 1
  //   "one" / "many"   the word, where it names one / many: its singular (the grammar's) itself or another, or the
  //                    plural's ending it ends in "agrees-as" many ("-ics"), 1
  //   "common"         the word, where its first letter is not a capital, 1
  //   "same-" a part   the word, where it is the same name as that part's last word (their singulars one), 1
  //   "un-" a label    the word, where that label says it no way, 0
  //   "unsaid"         heard and not said; "unsaid-" a label: heard and not said where that label says it
  struct Spoken {
    std::string word;
    bool said = true;
    double depth = 0;
  };
  // Each way is worked out once a word and label (a read of the grammar's memory, which saying never changes), but a
  // "same-" label's, which compares with the parts given.
  std::unordered_map<std::string, std::vector<Spoken>> spoken_;
  std::vector<Spoken> spoken(Walker& wk, const std::string& L, const std::string& w, const std::map<std::string, std::vector<std::string>>& parts) {
    if (L.find("same-") != std::string::npos) return sayings(wk, L, w, parts);
    std::string key;
    key.reserve(L.size() + w.size() + 1);
    key.append(L).push_back('\x1f');
    key.append(w);
    if (const auto it = spoken_.find(key); it != spoken_.end()) return it->second;
    bounded(spoken_);
    std::vector<Spoken> out = sayings(wk, L, w, parts);
    spoken_.emplace(std::move(key), out);
    return out;
  }
  std::vector<Spoken> sayings(Walker& wk, const std::string& L, const std::string& w, const std::map<std::string, std::vector<std::string>>& parts) {
    const std::string lw = lower(w);
    if (L.rfind("un-", 0) == 0) return spoken(wk, L.substr(3), w, parts).empty() ? std::vector<Spoken>{{w, true, 0}} : std::vector<Spoken>{};
    if (L == "unsaid") return {{std::string(), false, 0}};
    if (L.rfind("unsaid-", 0) == 0) return spoken(wk, L.substr(7), w, parts).empty() ? std::vector<Spoken>{} : std::vector<Spoken>{{std::string(), false, 0}};
    if (L == "lower") return {{lw, true, 0}};
    if (L == "capitalized") {   // the word with a capital first, as a sentence begins
      std::string c = w;
      if (!c.empty()) c[0] = char(std::toupper(static_cast<unsigned char>(c[0])));
      return {{c, true, 0}};
    }
    if (L == "present") {
      const std::string pr = present(lw);
      return pr == lw ? std::vector<Spoken>{} : std::vector<Spoken>{{pr, true, 1}};
    }
    if (L == "unpresent") {
      const std::string b = base(w);
      return b == lw || present(b) != lw ? std::vector<Spoken>{} : std::vector<Spoken>{{b, true, 1}};
    }
    if (L == "one" || L == "many") {
      const auto agrees = answers(endingOf(lw, true), "agrees-as");
      const bool many = singular(w) != lw || std::find(agrees.begin(), agrees.end(), "many") != agrees.end();
      return many == (L == "many") ? std::vector<Spoken>{{w, true, 1}} : std::vector<Spoken>{};
    }
    if (L == "common") return !w.empty() && std::islower(static_cast<unsigned char>(w[0])) ? std::vector<Spoken>{{w, true, 1}} : std::vector<Spoken>{};
    if (L.rfind("same-", 0) == 0) {
      const auto pt = parts.find(L.substr(5));
      return pt != parts.end() && !pt->second.empty() && singular(w) == singular(pt->second.back()) ? std::vector<Spoken>{{w, true, 1}}
                                                                                                     : std::vector<Spoken>{};
    }
    const std::map<std::string, double>& ds = depthsOf(wk, w);
    if (const auto d = ds.find(L); d != ds.end()) return {{w, true, d->second}};
    std::vector<Spoken> out;
    for (const std::string& x : answers(lw, L)) out.push_back({x, true, 1});
    return out;
  }

  // A query's answers, where a rule's action takes them as a list: what the grammar's facts under its verb carry its
  // concept onto (or back from).
  std::vector<std::string> ranked(const synaptic::Statement& s) {
    if (s.op.terms.size() != 1 || s.op.terms[0].inner) return {};
    const std::string& v = s.op.terms[0].verb;
    return s.askSubject ? answersBack(s.object.name, v) : answers(s.subject.name, v);
  }
  std::string named(const std::string& word, bool op) override {
    if (op) return lexicon_.predicateFound(word) ? word : std::string();
    return lexicon_.holds(word) ? word : std::string();
  }

 private:
  Names lexicon_;
  synaptic::code::Rules code_;
  Acts acts_;   // the rules' actions, as a memory of their own
  std::unordered_map<std::string, std::vector<std::string>> classes_;   // a word: the classes "be" carries it into
  std::map<const synaptic::code::Automaton*, Walker> walkers_;

  // What is worked out once a word is only a read of the grammar's memory, which reading never changes: a cache that
  // reaches its bound is let go and worked out again as needed.
  static constexpr std::size_t kMemo = std::size_t(1) << 16;
  template <class Map>
  static void bounded(Map& m) {
    if (m.size() >= kMemo) m.clear();
  }
  static std::string lower(std::string w) {
    for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return w;
  }
  const std::vector<std::string>& classesOf(const std::string& w) {
    if (const auto it = classes_.find(w); it != classes_.end()) return it->second;
    bounded(classes_);
    std::vector<std::string> of = answers(w, "be");
    if (of.empty())   // a word the program teaches nothing of: the class its ending marks (the program's "_mark"
                      // "stem-at-least" letters before it at least)
      if (const std::string e = endingOf(w, false); !e.empty() && w.size() >= e.size() + lettersOf("_mark", "stem-at-least")) of = answers(e, "mark");
    return classes_[w] = std::move(of);
  }
  // ---- a word's ending: of the endings the program teaches ("x be ending"; of a plural's, "x be plural") that the
  // word ends in, the one that ends in each of the others (the nearest the word's own spelling), where the word is
  // longer than the program's "_ending" "word-longer-than" letters and leaves a stem of its "stem-at-least"
  std::vector<std::string> endings_, plurals_;   // the endings the program teaches
  std::size_t longer_ = 0, stemLeast_ = 0;
  std::size_t lettersOf(const std::string& of, const std::string& v) const {   // a length the program states, as digits
    const auto n = answers(of, v);
    return n.empty() ? 0 : std::size_t(std::stoul(n.front()));
  }
  static bool endsIn(const std::string& w, const std::string& e) { return w.size() >= e.size() && w.compare(w.size() - e.size(), e.size(), e) == 0; }
  std::string endingOf(const std::string& w, bool plural) {
    if (endings_.empty()) {
      endings_ = answersBack("ending", "be"), plurals_ = answersBack("plural", "be");
      longer_ = lettersOf("_ending", "word-longer-than"), stemLeast_ = lettersOf("_ending", "stem-at-least");
    }
    if (w.size() <= longer_ || w.find(' ') != std::string::npos) return {};
    std::vector<std::string> in;
    for (const std::string& e : plural ? plurals_ : endings_)
      if (w.size() >= e.size() + stemLeast_ && endsIn(w, e)) in.push_back(e);
    for (const std::string& e : in) {
      bool nearest = true;
      for (const std::string& o : in) nearest = nearest && endsIn(e, o);
      if (nearest) return e;
    }
    return {};
  }
  // What a word's ending leaves: the word without it, then each "stem" the ending says ("none": nothing).
  std::vector<std::string> stems(const std::string& w, bool plural) {
    std::vector<std::string> out;
    const std::string e = endingOf(w, plural);
    if (e.empty()) return out;
    for (const std::string& st : answers(e, "stem")) out.push_back(w.substr(0, w.size() - e.size()) + (st == "none" ? "" : st));
    return out;
  }

 private:
  // A state's name: the elements of the rules it is read within (each rule by its name, its alternative and element)
  // and its turn -- what the state is, whatever sentence first reached it, so its capsule's point (and every reading's
  // tie-break by it) is the same in any order of reading. Its phrase's name: the same, the last element left out.
  static std::string frameName(const synaptic::code::Automaton& a, const synaptic::code::Automaton::Frame& f) {
    return a.rule(f.rule)->source + "/" + std::to_string(f.alt) + "/" + std::to_string(f.elem);
  }
  static std::string stateName(const synaptic::code::Automaton& a, std::uint32_t q) {
    if (q == 0) return "q";
    const auto& st = a.state(q);
    std::string n = "q";
    for (const auto& f : st.stack) n += ";" + frameName(a, f);
    return n + "#" + std::to_string(st.turn);
  }

  Walker& walker(const synaptic::code::Automaton& a) {
    Walker& wk = walkers_[&a];
    if (!wk.turnedOf) wk.turnedOf = [this](const std::string& L) { return turned(L); };
    if (wk.state.empty()) made(wk, a, 0);
    return wk;
  }
  // State q's capsule, and the fact that it is of its phrase: the alternative it reads a word of, within the rules that
  // one is read within.
  std::uint64_t made(Walker& wk, const synaptic::code::Automaton& a, std::uint32_t q) {
    if (q >= wk.state.size())
      wk.state.resize(q + 1, 0), wk.stepsMade.resize(q + 1, 0), wk.phrase.resize(q + 1), wk.labelsAt.resize(q + 1), wk.name.resize(q + 1);
    if (wk.state[q]) return wk.state[q];
    wk.name[q] = stateName(a, q);
    const std::uint64_t id = wk.m.made(wk.name[q]);
    wk.state[q] = id, wk.stateOf[id] = q;
    const auto& stack = a.state(q).stack;
    if (q > 0 && !stack.empty()) {
      std::string f = "f";
      for (std::size_t d = 0; d + 1 < stack.size(); ++d) f += ";" + frameName(a, stack[d]);
      f += ";" + a.rule(stack.back().rule)->source + "/" + std::to_string(stack.back().alt);
      wk.phrase[q] = f;
      wk.m.fact(wk.name[q], "phrase", f);
    }
    return id;
  }
  // State p's steps as rotors ("p L q"), and "p be accept" where a sentence may end there.
  void stepsOf(Walker& wk, const synaptic::code::Automaton& a, std::uint32_t p) {
    made(wk, a, p);
    if (wk.stepsMade[p]) return;
    const synaptic::code::Automaton::From& f = a.from(p);
    std::vector<std::uint32_t> ls;
    for (const auto& [L, q] : f.steps) {
      made(wk, a, q), wk.m.fact(wk.name[p], L, wk.name[q]);
      const std::uint32_t id = wk.idOf(L);
      if (std::find(ls.begin(), ls.end(), id) == ls.end()) ls.push_back(id);
    }
    if (f.accept) wk.m.fact(wk.name[p], "be", "accept");
    wk.labelsAt[p] = std::move(ls), wk.stepsMade[p] = 1;
  }
  // The states a word of label L carries state p onto (p's steps made): the caps its point, turned by the steps'
  // rotors, lands in.
  const std::vector<std::uint32_t>& stepped(Walker& wk, std::uint32_t p, std::uint32_t L) {
    const std::uint64_t k = std::uint64_t(p) << 32 | L;
    if (const auto it = wk.step.find(k); it != wk.step.end()) return it->second;
    std::vector<std::uint32_t> out;
    for (std::uint64_t c : wk.m.deduced(wk.state[p], wk.label[L]))
      if (const auto it = wk.stateOf.find(c); it != wk.stateOf.end()) out.push_back(it->second);
    std::sort(out.begin(), out.end());
    return wk.step[k] = std::move(out);
  }
  // Whether state q keeps to the phrase of the state p before it: "phrase" carries q into the cap of p's phrase.
  double nearness(Walker& wk, std::uint32_t p, std::uint32_t q) {
    const std::uint64_t k = std::uint64_t(p) << 32 | q;
    if (const auto it = wk.near.find(k); it != wk.near.end()) return it->second;
    double d = 0;
    if (p < wk.phrase.size() && q < wk.phrase.size() && !wk.phrase[p].empty())
      if (const std::uint64_t f = wk.m.found(wk.phrase[p])) {
        const auto in = wk.m.deduced(wk.state[q], "phrase");
        d = std::find(in.begin(), in.end(), f) != in.end() ? 1.0 : 0.0;
      }
    return wk.near[k] = d;
  }
  // Two states' points' inner product (the cosine of their geodesic angle): what chooses between readings alike in all else.
  double closeness(Walker& wk, std::uint32_t p, std::uint32_t q) {
    const std::uint64_t k = std::uint64_t(p) << 32 | q;
    if (const auto it = wk.close.find(k); it != wk.close.end()) return it->second;
    const Store& s = wk.m.store;
    const double d = qecga::closeness(s.space, s.get(wk.state[p]).point(), s.get(wk.state[q]).point());
    return wk.close[k] = d;
  }
  bool ending(Walker& wk, const synaptic::code::Automaton& a, std::uint32_t q) {
    if (const auto it = wk.ends.find(q); it != wk.ends.end()) return it->second;
    stepsOf(wk, a, q);
    const std::uint64_t acc = wk.m.found("accept");
    const auto in = acc ? wk.m.deduced(wk.state[q], "be") : std::vector<std::uint64_t>{};
    return wk.ends[q] = std::find(in.begin(), in.end(), acc) != in.end();
  }
  // A word's labels as an automaton reads them: any word "any"; its own word; each class "be" carries it into; a
  // number "number", else a word of no class "word" (and "plain" where no capital begins it); a word a capital begins
  // "capital"; a name of the grammar's memory "concept", a predicate "operator".
  std::unordered_map<std::string, std::vector<std::string>> labels_;   // a word as written: its labels, worked out once
  const std::vector<std::string>& labelsOf(const std::string& word) {
    if (const auto it = labels_.find(word); it != labels_.end()) return it->second;
    bounded(labels_);
    return labels_[word] = labelsWorked(word);
  }
  std::vector<std::string> labelsWorked(const std::string& word) {
    const std::string w = lower(word);
    std::vector<std::string> out = {"any", synaptic::code::literalOf(w)};
    for (const std::string& c : classesOf(w))
      if (c != "word") out.push_back(c);
    const bool number = !w.empty() && std::all_of(w.begin(), w.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) || ch == '.' || ch == ','; }) &&
                        std::isdigit(static_cast<unsigned char>(w[0]));
    if (number) out.push_back("number");
    else if (!is(w, "")) {
      out.push_back("word");
      // a word as written in lower case, no name's capital, and no plural: "plain" (a quality said of a subject: "DNA
      // is elusive", never "the capital is Warsaw" nor "enzymes are proteins")
      if (!word.empty() && std::islower(static_cast<unsigned char>(word[0])) && singular(w) == w) out.push_back("plain");
    }
    // a word a capital begins, as written: "capital"
    if (!word.empty() && std::isupper(static_cast<unsigned char>(word[0]))) out.push_back("capital");
    if (!named(word, false).empty()) out.push_back("concept");
    if (!named(word, true).empty()) out.push_back("operator");
    return out;
  }
  // Whether label L reads a word through a turn: a class of the grammar's -- some word "be" carries into its cap (its
  // own word, an open label and "any" read a word where it is).
  int turned(const std::string& L) const {
    const std::uint64_t id = lexicon_.found(L);
    return id && !lexicon_.abduced(id, "be").empty() ? 1 : 0;
  }
  // How deep a word lies in each label's cap: a class "be" carries it into, its own word, the open labels -- at the
  // centre, 1; "any", no cap of the word's -- 0.
  const std::map<std::string, double>& depthsOf(Walker& wk, const std::string& word) {
    if (const auto it = wk.deep.find(word); it != wk.deep.end()) return it->second;
    std::map<std::string, double>& out = wk.deep[word];
    for (const std::string& L : labelsOf(word)) out[L] = L == "any" ? 0.0 : 1.0;
    return out;
  }
  const std::vector<std::pair<std::uint32_t, double>>& depthIds(Walker& wk, const std::string& word) {
    if (const auto it = wk.deepIds.find(word); it != wk.deepIds.end()) return it->second;
    std::vector<std::pair<std::uint32_t, double>> out;
    for (const auto& [L, d] : depthsOf(wk, word)) out.push_back({wk.idOf(L), d});
    return wk.deepIds[word] = std::move(out);
  }
};

}  // namespace qecga
