// synaptic -- English, read: text into the memory's facts, a question into the read it asks. What reads it is a program
// of the language (english_syn.hpp): its facts teach the closed classes of English words into a memory of its own --
// the grammar's memory, where a class is a cap and a word is of it when its concept, turned by "be", lies inside -- and
// its rules, as in ANTLR, read a sentence's words; their actions quote the facts it says, or the read a question asks.
// No rule of C++ reads English; no word is stemmed, no form is guessed.
//
//   a text      each sentence's facts: what a verb's subject does to its object, what its prepositions open (s v@in x),
//               what a copula equates (s be o), a denial its verb's (s v! o); a noun phrase a concept turned by its
//               modifiers (plants+green). Nothing else of a text is kept: not its words, not its order.
//   a question  the read its gap asks: what a subject does (s v ?), what does it to an object (? v o), where or how
//               (s v@p ?), what something is (x be ?, ? be x), yes or no (s v o?); how two concepts are related (a ?? b).
#pragma once

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "qecga/grammar.hpp"
#include "synaptic/english_syn.hpp"
#include "synaptic/english_verbs.hpp"
#include "synaptic/syntax.hpp"

namespace synaptic::english {

inline std::string lower(std::string w) {
  for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return w;
}

// A verb as the memory's operator: its lemma, its denial, the role a preposition gives it ("discover@in").
inline Operator verbOf(const std::string& lemma, bool denied, const std::string& role = "") {
  Term t;
  t.verb = lemma, t.denied = denied, t.role = role;
  Operator o;
  o.terms.push_back(std::move(t));
  return o;
}

// The grammar: the English program run on a memory of its own -- the multivector elliptic CGA engine's (qecga/grammar.hpp):
// each word a capsule, each class a cap, each fact a rotor, each rule's automaton a memory of states and steps. One a
// thread, made as that thread first reads.
class Grammar {
 public:
  Grammar() { g_.run(kEnglish), g_.run(kEnglishVerbs); }
  static Grammar& here() {
    thread_local Grammar g;
    return g;
  }
  // What rule `rule` reads `words` as (code.hpp's quoted).
  std::vector<Statement> read(const std::string& rule, const std::vector<std::string>& words) { return g_.quoted(rule, words); }
  bool is(const std::string& word, const std::string& cls) { return g_.is(word, cls); }
  // Rule `rule` said forwards with `parts`; the present form of a verb.
  std::vector<std::vector<std::string>> say(const std::string& rule, const std::map<std::string, std::vector<std::string>>& parts) {
    const auto a = g_.automatonOf(rule);
    return a ? g_.say(*a, parts) : std::vector<std::vector<std::string>>{};
  }
  std::string present(const std::string& verb) { return g_.present(verb); }
  // The form a verb's word is a form of ("kills" -> "kill"): where the grammar's "form" carries it, the word itself
  // where it carries it nowhere.
  std::string base(const std::string& word) { return g_.base(word); }
  // The words the program teaches a class of (its function words): none is a concept of what is read.
  static const std::set<std::string>& functionWords() {
    static const std::set<std::string> words = [] {
      std::set<std::string> out;
      for (const Statement& s : synaptic::read(kEnglish, std::set<std::string>{}))
        if (s.kind == Statement::Fact) out.insert(s.subject.name);   // a word of any class
      return out;
    }();
    return words;
  }
  // The prepositions the program teaches: the roles a verb may open.
  static const std::vector<std::string>& prepositions() {
    static const std::vector<std::string> words = [] {
      std::vector<std::string> out;
      for (const Statement& s : synaptic::read(kEnglish, std::set<std::string>{}))
        if (s.kind == Statement::Fact && s.object.name == "preposition") out.push_back(s.subject.name);
      return out;
    }();
    return words;
  }

 private:
  qecga::Grammar g_;
};

// A name spelled with a capital, its modifiers so spelled before it, is one name ("Alexander Fleming"), as spelled.
inline void proper(Concept& c) {
  const auto capital = [](const std::string& w) { return !w.empty() && std::isupper(static_cast<unsigned char>(w[0])); };
  if (capital(c.name))
    while (!c.mods.empty() && capital(c.mods.front())) c.name = c.mods.front() + " " + c.name, c.mods.erase(c.mods.begin());
}
// A statement's names in lower case and its verb in the form it is a form of: what the memory is written and asked in.
inline void written(Statement& s) {
  Grammar& g = Grammar::here();
  const auto lowered = [](Concept& c) {
    proper(c);
    c.name = lower(std::move(c.name));
    for (auto& m : c.mods) m = lower(std::move(m));
    if (c.query) {   // a clause's answer fed on: its statement written so too
      auto q = std::make_shared<Statement>(*c.query);
      written(*q);
      c.query = std::move(q);
    }
  };
  lowered(s.subject), lowered(s.object);
  for (Term& t : s.op.terms) {
    if (!t.inner && !t.verb.empty()) t.verb = g.base(lower(t.verb));
    t.role = lower(t.role);   // a role as its preposition, whatever case the sentence gave it ("In what ...": "in")
  }
}

// A text's sentences, each its words as they are spelled: a sentence ends at '.', '!', '?', ';' or ':' before a space or the
// end (a '.' between two digits is a number's), or at a line's end. '?' and '!' say nothing more.
inline std::vector<std::vector<std::string>> sentencesOf(std::string_view text) {
  std::vector<std::vector<std::string>> out;
  std::size_t from = 0;
  const auto flush = [&](std::size_t to) {
    if (to > from) {
      std::vector<std::string> w = code::Evaluator::wordsOf(text.substr(from, to - from));
      // a question's or an exclamation's mark ends it, nothing more: neither is a word of a concept's name
      w.erase(std::remove_if(w.begin(), w.end(), [](const std::string& x) { return x == "?" || x == "!"; }), w.end());
      while (!w.empty() && w.front() == ",") w.erase(w.begin());   // a comma ends a phrase: none before the first or after the last
      while (!w.empty() && w.back() == ",") w.pop_back();
      if (!w.empty()) out.push_back(std::move(w));
    }
    from = to;
  };
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    const bool last = i + 1 == text.size() || std::isspace(static_cast<unsigned char>(text[i + 1]));
    if (c == '\n' || ((c == '.' || c == '!' || c == '?' || c == ';' || c == ':') && last)) flush(i + 1);
  }
  flush(text.size());
  return out;
}

// A sentence read twice: its words as they run, the commas let go (a rule that reads across one), and with its commas
// (a rule that reads them: a list, an apposition, a phrase before the subject); each statement once.
inline std::vector<Statement> readBoth(Grammar& g, const std::string& rule, const std::vector<std::string>& words) {
  std::vector<std::string> plain;
  for (const std::string& w : words)
    if (w != ",") plain.push_back(w);
  std::vector<Statement> out = g.read(rule, plain);
  if (plain.size() == words.size()) return out;
  std::set<std::string> said;
  for (const Statement& s : out) said.insert(source(s));
  for (Statement& s : g.read(rule, words))
    if (said.insert(source(s)).second) out.push_back(std::move(s));
  return out;
}

// ---- a text's facts

struct Fact {
  Statement fact;               // a write: s v o
  std::string subject, object;  // how the text spells each concept
};
inline std::vector<Fact> factsOf(std::string_view text) {
  std::vector<Fact> out;
  Grammar& g = Grammar::here();
  for (const auto& words : sentencesOf(text)) {
    std::vector<Statement> read = readBoth(g, "sentence", words);
    for (Statement& s : readBoth(g, "namings", words)) read.push_back(std::move(s));   // what it names a concept, whatever else it reads
    // every noun phrase, each with the first -- where the sentence's clauses say nothing else between the two
    std::set<std::pair<std::string, std::string>> linked;
    for (const Statement& s : read) linked.insert({source(s.subject), source(s.object)}), linked.insert({source(s.object), source(s.subject)});
    for (Statement& s : g.read("phrases", words))
      if (!linked.count({source(s.subject), source(s.object)})) read.push_back(std::move(s));
    for (Statement& s : read) {
      if (s.kind != Statement::Fact || s.subject.name.empty() || s.object.name.empty() || s.subject.name == s.object.name) continue;
      Fact f;
      proper(s.subject), proper(s.object);
      f.subject = s.subject.name, f.object = s.object.name;
      written(s);
      if (s.subject.name == s.object.name) continue;
      f.fact = std::move(s);
      out.push_back(std::move(f));
    }
  }
  return out;
}

// ---- a fact said (the English program's say rules run forwards): its subject and object as they are spelled, the
// modifiers before their heads; its verb in its present form, or its base after "does not"; the rule by the fact's form.
// "" where the program has no way to say it.
inline std::string sayFact(const Statement& f, const std::function<std::string(const std::string&)>& spelled) {
  if (f.op.terms.size() != 1 || f.op.terms[0].inner || f.subject.query || f.object.query) return {};
  Grammar& g = Grammar::here();
  const Term& t = f.op.terms[0];
  const auto words = [&](const Concept& c) {
    std::vector<std::string> w;
    for (auto it = c.mods.rbegin(); it != c.mods.rend(); ++it) w.push_back(*it);
    for (const auto& x : code::Evaluator::wordsOf(spelled(c.name))) w.push_back(x);
    return w;
  };
  std::map<std::string, std::vector<std::string>> parts = {{"s", words(f.subject)}, {"o", words(f.object)}};
  std::string rule;
  if (t.verb == "be") {
    rule = t.denied ? "sayNotBe" : "sayBe";
  } else if (t.denied) {
    rule = "sayNot", parts["v"] = {t.verb};
  } else {
    rule = t.role.empty() ? "say" : "sayAt", parts["v"] = {g.present(t.verb)};
    if (!t.role.empty()) parts["p"] = {t.role};
  }
  std::string out;   // each saying as deep as the others, each a sentence of its own
  for (const auto& said : g.say(rule, parts)) {
    std::string one;
    for (const auto& w : said) one += (one.empty() ? "" : " ") + w;
    one[0] = char(std::toupper(static_cast<unsigned char>(one[0])));
    out += (out.empty() ? "" : ". ") + one;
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

// What the question rules read a question as: its statements (queries, tests, a reasoning).
inline std::vector<Statement> readsOf(std::string_view question, const std::string& rule = "question") {
  std::vector<Statement> out;
  Grammar& g = Grammar::here();
  for (const auto& words : sentencesOf(question))
    for (Statement& s : readBoth(g, rule, words)) written(s), out.push_back(std::move(s));
  return out;
}

// A question of how two concepts are related: the reasoning it asks (a ?? b), or none.
inline std::optional<Statement> relationOf(std::string_view question) {
  for (Statement& s : readsOf(question, "related"))
    if (s.kind == Statement::Reason) return std::move(s);
  return std::nullopt;
}

// A concept as said: its modifiers before its name ("green plants").
inline std::string phrase(const Concept& c) {
  std::string out;
  for (auto it = c.mods.rbegin(); it != c.mods.rend(); ++it) out += *it + " ";
  return out + c.name;
}
// The concepts a text names: every noun phrase of each sentence, whatever its form, as the memory is written in (its
// names in lower case, a name spelled with capitals one name).
inline std::vector<Concept> conceptsOf(std::string_view text) {
  std::vector<Concept> out;
  Grammar& g = Grammar::here();
  for (const auto& words : sentencesOf(text))
    for (Statement& s : readBoth(g, "concepts", words)) {
      written(s);
      if (!s.subject.name.empty() && std::none_of(out.begin(), out.end(), [&](const Concept& c) { return phrase(c) == phrase(s.subject); }))
        out.push_back(s.subject);
    }
  return out;
}

// The reads a question asks, each as an Ask; where it names the role a verb opens (s v@p ?, ? v@p o), the verb in each
// other role after them, `wider`.
inline std::vector<Ask> asksOf(std::string_view question) {
  std::vector<Ask> out, wider;
  for (const Statement& s : readsOf(question)) {
    if (s.op.terms.empty() || s.op.terms[0].inner) continue;
    const Term& t = s.op.terms[0];
    Ask a;
    a.read = s, a.verb = t.verb;
    a.verbSaid = (t.denied ? "not " : "") + t.verb + (t.role.empty() ? "" : " " + t.role);
    if (s.kind == Statement::Test) {
      a.polar = true, a.known = phrase(s.subject), a.knownLemma = s.subject.name, a.tested = phrase(s.object);
    } else if (s.kind == Statement::Query) {
      a.back = s.askSubject;
      const Concept& k = s.askSubject ? s.object : s.subject;
      if (k.name.empty() && !k.query) continue;
      a.known = k.query ? source(k) : phrase(k), a.knownLemma = k.query ? a.known : k.name;   // a clause's answer fed on: said as its read
    } else {
      continue;
    }
    if (!a.polar && !t.role.empty())
      for (const std::string& p : Grammar::prepositions()) {
        if (p == t.role) continue;
        Ask w = a;
        w.wider = true, w.read.op.terms[0].role = p, w.verbSaid = (t.denied ? "not " : "") + t.verb + " " + p;
        wider.push_back(std::move(w));
      }
    out.push_back(std::move(a));
  }
  out.insert(out.end(), std::make_move_iterator(wider.begin()), std::make_move_iterator(wider.end()));
  return out;
}

// The concepts a question names (its reads' known concepts), for a conversation's references.
inline std::vector<std::string> named(std::string_view question) {
  std::vector<std::string> out;
  for (const Ask& a : asksOf(question))
    if (!a.wider && std::find(out.begin(), out.end(), a.known) == out.end()) out.push_back(a.known);
  return out;
}

// How a word refers back: as a subject or object ("it", "they"), as a possessive ("its", "their"), or not -- the
// grammar memory's classes.
enum class Reference { None, Subject, Object, Possessive };
inline Reference reference(const std::string& word) {
  Grammar& g = Grammar::here();
  if (g.is(word, "possessive")) return Reference::Possessive;
  if (g.is(word, "pronoun")) return Reference::Subject;
  return Reference::None;
}

}  // namespace synaptic::english
