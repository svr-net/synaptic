// synaptic -- English, read: text into the memory's facts, a question into the read it asks. The grammar is
// svr-net/store's (synstore/grammar.hpp: rules and closed word classes, no model); what it reads is written and asked
// as any program's statements are.
//
//   a text      each clause's facts: a verb's subjects with its objects ("Fleming discovered penicillin": fleming
//               discover penicillin), each with what a preposition of the verb opens (penicillin discover@in 1928),
//               what a copula equates (atom be unit); a denial its verb's (antibiotic kill! virus); a modifier its
//               concept's, as it is spelled (plant+green use sunlight). Nothing else of a text is kept: not its
//               words, not its order.
//   a question  the read its gap asks: what a verb's subject does (s v ?), what does it to its object (? v o), where or
//               when (s v@in ?), what something is (x be ?, and ? be x: a copula equates either way), yes or no
//               (s v o?); a concept another clause says something of ("the drug that kills bacteria") that clause's
//               answer, fed on.
#pragma once

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "synaptic/syntax.hpp"
#include "synstore/frame.hpp"
#include "synstore/grammar.hpp"

namespace synaptic::english {

namespace fr = synstore::frame;

inline std::string lower(std::string w) {
  for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return w;
}

// A phrase's heads: its last word -- and, when that word is a name, the names before it ("Alexander Fleming") --
// member by member in a list.
inline std::vector<fr::Term> headsOf(const std::vector<fr::Term>& ws) {
  const auto named = [](const fr::Term& t) { return !t.surface.empty() && std::isupper(static_cast<unsigned char>(t.surface[0])); };
  std::vector<fr::Term> out;
  std::size_t begin = 0;
  for (std::size_t i = 1; i <= ws.size(); ++i) {
    if (i < ws.size() && !(ws[i].mark & fr::kOpens)) continue;
    std::size_t from = i - 1;
    while (named(ws[i - 1]) && from > begin && named(ws[from - 1])) --from;
    for (std::size_t k = from; k < i; ++k) {
      fr::Term t = ws[k];
      t.mark = k == from ? ws[begin].mark : 0;
      out.push_back(std::move(t));
    }
    begin = i;
  }
  return out;
}
// A concept a phrase names: each member of its list, by its heads (lemmas joined; and as they are spelled), the words
// that turn it -- its modifiers ("green" in "green plants"), as spelled, the nearest its head first -- and the phrase
// as it says them all.
struct Named {
  std::string lemma, surface, phrase;
  std::vector<std::string> mods;
};
inline std::vector<Named> membersOf(const std::vector<fr::Term>& words) {
  const std::vector<fr::Term> hs = headsOf(words);
  std::vector<std::string> said;              // each member's words, as the phrase has them
  std::vector<std::vector<std::string>> mods;   // each member's modifiers, the nearest first
  const auto& function = synstore::functionWords();
  for (std::size_t i = 0, begin = 0; i <= words.size(); ++i) {
    if (i < words.size() && (i == begin || !(words[i].mark & fr::kOpens))) continue;
    std::string w;
    for (std::size_t k = begin; k < i; ++k) w += (w.empty() ? "" : " ") + words[k].surface;
    said.push_back(std::move(w));
    mods.emplace_back();
    for (std::size_t k = i - 1; k-- > begin;)   // the words before its last, the nearest first
      if (!function.count(words[k].lemma) && !function.count(lower(words[k].surface))) mods.back().push_back(lower(words[k].surface));
    begin = i;
  }
  std::vector<Named> out;
  std::size_t begin = 0, member = 0;
  for (std::size_t i = 1; i <= hs.size(); ++i) {
    if (i < hs.size() && !(hs[i].mark & fr::kOpens)) continue;
    Named n;
    for (std::size_t k = begin; k < i; ++k)
      n.lemma += (n.lemma.empty() ? "" : " ") + hs[k].lemma, n.surface += (n.surface.empty() ? "" : " ") + hs[k].surface;
    n.phrase = member < said.size() && !said[member].empty() ? said[member] : n.surface;
    if (member < mods.size())
      for (const auto& m : mods[member]) {   // a modifier: a word before its heads, none of them
        bool head = false;
        for (std::size_t k = begin; k < i; ++k) head = head || lower(hs[k].surface) == m;
        if (!head && n.mods.size() < 2) n.mods.push_back(m);
      }
    ++member;
    if (!n.lemma.empty()) out.push_back(std::move(n));
    begin = i;
  }
  return out;
}

inline Concept conceptOf(const Named& n) {
  Concept c;
  c.name = n.lemma, c.mods = n.mods;
  return c;
}
// A verb as the memory's operator: its lemma, its denial, the role a preposition gives it ("discover@in").
inline Operator verbOf(const std::string& lemma, bool denied, const std::string& role = "") {
  Term t;
  t.verb = lemma, t.denied = denied, t.role = role;
  Operator o;
  o.terms.push_back(std::move(t));
  return o;
}

// ---- a text's facts

struct Fact {
  Statement fact;               // a write: s v o
  std::string subject, object;  // how the text spells each concept (its heads, not its modifiers)
};
inline std::vector<Fact> factsOf(const fr::Reading& reading) {
  std::vector<Fact> out;
  const auto put = [&](const Named& s, Operator op, const Named& o) {
    if (s.lemma == o.lemma) return;
    Fact f;
    f.fact.kind = Statement::Fact, f.fact.subject = conceptOf(s), f.fact.op = std::move(op), f.fact.object = conceptOf(o);
    f.subject = s.surface, f.object = o.surface;
    out.push_back(std::move(f));
  };
  for (const auto& c : reading) {
    // an infinitive ("is able to learn", "use sunlight to make sugar") is not what the clause says of its slots
    const bool infinitive = std::any_of(c.slots.begin(), c.slots.end(), [](const auto& s) { return synstore::roleMarker(s.role) == "to"; });
    if (c.hasPred) {
      std::vector<Named> subjects, objects;
      std::vector<std::pair<std::string, Named>> marked;
      for (const auto& s : c.slots) {
        if (s.anchor >= 0 || s.gap || s.words.empty()) continue;
        if (s.role == fr::kSubject) {
          for (auto& m : membersOf(s.words)) subjects.push_back(std::move(m));
        } else if (s.role == fr::kObject) {
          for (auto& m : membersOf(s.words)) objects.push_back(std::move(m));
        } else if (s.role >= fr::kMarker) {
          const std::string marker = synstore::roleMarker(s.role);
          if (!marker.empty() && marker != "of" && marker != "to")
            for (auto& m : membersOf(s.words)) marked.push_back({marker, std::move(m)});
        }
      }
      for (const auto& s : subjects)
        for (const auto& o : objects) put(s, verbOf(c.pred.lemma, c.negated), o);
      for (const auto& [marker, f] : marked)
        for (const auto* side : {&subjects, &objects})
          for (const auto& x : *side) put(x, verbOf(c.pred.lemma, c.negated, marker), f);
    } else if (!infinitive) {   // a copula: the first side is the second ("are likely to fall" defines nothing)
      std::vector<std::vector<Named>> sides;
      for (const auto& s : c.slots)
        if (s.role == fr::kIdentity && s.anchor < 0 && !s.gap && !s.words.empty()) sides.push_back(membersOf(s.words));
      if (sides.size() < 2) continue;
      for (const auto& a : sides[0])
        for (const auto& b : sides[1]) put(a, verbOf("be", false), b);
    }
  }
  return out;
}

// ---- a question's reads

// A read a question asks, and how it is said: the concept asked about, the verb as the question says it.
struct Ask {
  Statement read;       // a query (s v ?, ? v o) or a test (s v o?)
  bool polar = false;   // a test: yes or no
  bool back = false;    // asked of the verb's object (? v o): the answer its subject
  bool wider = false;   // the verb in a role the question did not say: asked only where what it said answers nothing
  std::string known, knownLemma, verb, verbSaid, tested;   // the concept asked about (as said; its name), the verb, the tested
};

// The concept that loads `k`: its name -- or, when another clause of the reading says something of it ("the drug that
// kills bacteria"), that clause's query, its answer fed on.
inline Concept loads(const fr::Question& q, const fr::ClauseOf<fr::Term>* in, const Named& k) {
  for (const auto& cl : q.reading) {
    if (&cl == in || !cl.hasPred) continue;
    const fr::SlotOf<fr::Term>*subject = nullptr, *object = nullptr;
    for (const auto& s : cl.slots) {
      if (s.anchor >= 0 || s.gap || s.words.empty()) continue;
      if (s.role == fr::kSubject) subject = &s;
      else if (s.role == fr::kObject) object = &s;
    }
    for (const auto& [said, from, back] : {std::tuple{subject, object, true}, std::tuple{object, subject, false}}) {
      if (!said || !from) continue;
      const std::vector<Named> ss = membersOf(said->words), fs = membersOf(from->words);
      if (ss.empty() || fs.empty() || ss.back().lemma != k.lemma) continue;
      auto read = std::make_shared<Statement>();
      read->kind = Statement::Query, read->op = verbOf(cl.pred.lemma, cl.negated);
      if (back) read->askSubject = true, read->object = conceptOf(fs.back());
      else read->subject = conceptOf(fs.back());
      Concept c;
      c.query = read;
      return c;
    }
  }
  return conceptOf(k);
}

// The reads a question asks: a test's, the first the memory answers; a query's, the one whose answer lies deepest.
// A question of how two concepts are related ("How is penicillin related to infection?", "How does the moon relate to the
// tides?", "connected", "linked"): the one asked about and the one it is asked against -- a relation the reasoning
// engine answers (s ?? o). None where the question asks no such thing.
inline std::optional<std::pair<Named, Named>> relationOf(const fr::Question& q) {
  for (const auto& cl : q.reading) {
    if (!cl.hasPred || (cl.pred.lemma != "relat" && cl.pred.lemma != "connect" && cl.pred.lemma != "link" && cl.pred.lemma != "associat")) continue;
    const fr::SlotOf<fr::Term>*gap = nullptr, *from = nullptr, *against = nullptr;
    for (const auto& s : cl.slots) {
      if (s.anchor >= 0) continue;
      if (s.gap) gap = &s;
      else if (!s.words.empty() && (s.role == fr::kSubject || s.role == fr::kObject) && !from) from = &s;
      else if (!s.words.empty() && s.role >= fr::kMarker && !against) against = &s;
    }
    if (!gap || !gap->words.empty() || !from || !against) continue;
    const std::vector<Named> f = membersOf(from->words), a = membersOf(against->words);
    if (f.empty() || a.empty()) continue;
    return std::pair{f.back(), a.back()};
  }
  return std::nullopt;
}
inline std::vector<Ask> asksOf(const fr::Question& q) {
  std::vector<Ask> out;
  for (const auto& cl : q.reading) {
    const fr::SlotOf<fr::Term>*gap = nullptr, *subject = nullptr, *object = nullptr, *other = nullptr;
    for (const auto& s : cl.slots) {
      if (s.anchor >= 0) continue;
      if (s.gap) gap = &s;
      else if (!s.words.empty() && s.role == fr::kSubject) subject = &s;
      else if (!s.words.empty() && s.role == fr::kObject) object = &s;
      else if (!s.words.empty() && s.role == fr::kIdentity) other = &s;
    }
    if (!gap) continue;
    // a yes-or-no question: the gap's role filled beside it, the gap empty
    const fr::SlotOf<fr::Term>* tested = !gap->words.empty() || !cl.hasPred ? nullptr
                                         : gap->role == fr::kObject && subject ? object
                                         : gap->role == fr::kSubject && object ? subject
                                                                               : nullptr;
    bool wider = false;
    const auto ask = [&](const fr::SlotOf<fr::Term>* known, const Operator& op, bool back, const std::string& verbSaid) {
      const std::vector<Named> ms = membersOf(known->words);
      if (ms.empty()) return;
      const Named& k = ms.back();
      Ask a;
      a.back = back, a.wider = wider, a.known = k.phrase, a.knownLemma = k.lemma, a.verb = op.terms[0].verb, a.verbSaid = verbSaid;
      a.read.op = op;
      if (tested) {
        const std::vector<Named> ts = membersOf(tested->words);
        if (ts.empty()) return;
        a.polar = true, a.tested = ts.back().phrase, a.read.kind = Statement::Test;
        a.read.subject = back ? conceptOf(ts.back()) : loads(q, &cl, k);
        a.read.object = back ? conceptOf(k) : conceptOf(ts.back());
      } else {
        a.read.kind = Statement::Query;
        if (back) a.read.askSubject = true, a.read.object = loads(q, &cl, k);
        else a.read.subject = loads(q, &cl, k);
      }
      out.push_back(std::move(a));
    };
    if (cl.hasPred) {
      const Operator v = verbOf(cl.pred.lemma, cl.negated);
      const std::string said = (cl.negated ? "not " : "") + cl.pred.surface;
      if (tested) ask(tested == object ? subject : object, v, tested == subject, said);
      else if (gap->role == fr::kSubject && object) ask(object, v, true, said);
      else if (gap->role == fr::kObject && subject) ask(subject, v, false, said);
      else if (object || subject) {   // what a preposition of the verb's opens: each role the gap may stand in, in order
        std::vector<std::string> asked;
        for (fr::Role r : q.roles)
          if (r >= fr::kMarker) {
            const std::string m = synstore::roleMarker(r);
            if (m.empty()) continue;
            asked.push_back(m);
            for (const auto* known : {subject, object})
              if (known) ask(known, verbOf(cl.pred.lemma, cl.negated, m), false, said + " " + m);
          }
        // then the verb in each other role: what the memory holds it opening, where the role asked holds nothing
        wider = true;
        for (fr::Role r = fr::kMarker;; ++r) {
          const std::string m = synstore::roleMarker(r);
          if (m.empty()) break;
          if (std::find(asked.begin(), asked.end(), m) != asked.end()) continue;
          for (const auto* known : {subject, object})
            if (known) ask(known, verbOf(cl.pred.lemma, cl.negated, m), false, said + " " + m);
        }
        wider = false;
      } else if (gap->role == fr::kSubject || gap->role == fr::kObject) {
        // what does it to what a preposition opens ("what returns to the soil as ammonium ions"): the verb in that
        // role, turned back from the concept it opens
        for (const auto& s : cl.slots)
          if (s.anchor < 0 && !s.gap && !s.words.empty() && s.role >= fr::kMarker) {
            const std::string m = synstore::roleMarker(s.role);
            if (!m.empty()) ask(&s, verbOf(cl.pred.lemma, cl.negated, m), true, said + " " + m);
          }
      }
    } else if (gap->role == fr::kIdentity && other) {   // "what is the largest planet": what it is, or what is it
      ask(other, verbOf("be", false), false, "is");
      ask(other, verbOf("be", false), true, "is");
    }
  }
  return out;
}

}  // namespace synaptic::english
