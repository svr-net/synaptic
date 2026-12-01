// synaptic -- English, read: text into the memory's facts, a question into the read it asks. What reads it is a program
// of the language (english_syn.hpp): its facts teach the closed classes of English words into a memory of its own --
// the grammar's memory, where a class is a cap and a word is of it when its concept, turned by "be", lies inside -- and
// its rules, as in ANTLR, read a sentence's words; their actions quote the facts it says, or the read a question asks.
// No rule of C++ reads English; no word is stemmed, no form is guessed.
//
//   a text      each sentence's facts: what a verb's subject does to its object, what its prepositions open (s v@in x),
//               what a copula equates (s be o), a quality a copula says of it (s be@quality elusive), a denial its
//               verb's (s v! o); a noun phrase a concept turned by its modifiers (plants+green). Nothing else of a
//               text is kept: not its words, not its order.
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
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "qecga/agents.hpp"
#include "qecga/grammar.hpp"
#include "synaptic/english_syn.hpp"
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
  Grammar() {
    g_.run(kEnglish);
  }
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
  std::string singular(const std::string& word) { return g_.singular(word); }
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
// A noun's singular: a plural names the concept its singular does ("immune systems", "immune system"), as a verb's
// forms name its base -- what the English program's endings and plurals say (Grammar::singular).
inline std::string singular(const std::string& w) { return Grammar::here().singular(w); }
// A statement's names in lower case and its verb in the form it is a form of: what the memory is written and asked in.
inline void written(Statement& s) {
  Grammar& g = Grammar::here();
  const auto lowered = [](Concept& c) {
    proper(c);
    c.name = singular(lower(std::move(c.name)));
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

// A sentence's words, with what its marks say kept as words of their own: a comma ("_c") parts a list, an aside and
// what it adds; an aside in brackets ("long-chain hydrocarbons (such as motor oils) are viscous") is let go; a blank
// ("the concentration of _______ it produces") is the question's gap, "what".
inline std::vector<std::string> wordsWithCommas(std::string_view t) {
  std::string held;
  int depth = 0;
  for (std::size_t i = 0; i < t.size(); ++i) {
    const char c = t[i];
    if (c == '(' || c == '[') { ++depth; continue; }
    if (c == ')' || c == ']') { if (depth > 0) --depth; continue; }
    if (depth > 0) continue;
    if (c == '_' && i + 2 < t.size() && t[i + 1] == '_' && t[i + 2] == '_') {
      while (i + 1 < t.size() && t[i + 1] == '_') ++i;
      held += " what ";
      continue;
    }
    // a word cut at a hyphen ("pre-, mid-, and 2 h postrace"; "pre- and post-treatment") names nothing on its own: let go
    if (c == '-' && i > 0 && std::isalpha(static_cast<unsigned char>(t[i - 1])) &&
        (i + 1 == t.size() || t[i + 1] == ',' || std::isspace(static_cast<unsigned char>(t[i + 1])))) {
      while (!held.empty() && std::isalpha(static_cast<unsigned char>(held.back()))) held.pop_back();
      continue;
    }
    if (c == ',') {
      const bool digits = i > 0 && i + 1 < t.size() && std::isdigit(static_cast<unsigned char>(t[i - 1])) &&
                          std::isdigit(static_cast<unsigned char>(t[i + 1]));   // "300,000" is a number
      held += digits ? std::string{} : std::string(" _c ");
      continue;
    }
    held += c;
  }
  std::vector<std::string> out;
  std::size_t from = 0;
  for (std::size_t at; (at = held.find(" _c ", from)) != std::string::npos; from = at + 4) {
    for (auto& w : code::Evaluator::wordsOf(std::string_view(held).substr(from, at - from))) out.push_back(std::move(w));
    if (!out.empty() && out.back() != "_c") out.push_back("_c");
  }
  for (auto& w : code::Evaluator::wordsOf(std::string_view(held).substr(from))) out.push_back(std::move(w));
  while (!out.empty() && out.back() == "_c") out.pop_back();
  return out;
}

// A text's sentences, each its words as they are spelled: a sentence ends at '.', '!', '?', ';' or ':' before a space or the
// end (a '.' between two digits is a number's), or at a line's end. '?' and '!' say nothing more.
// colon: where given, whether each sentence ended at a ':' (what follows it then spells out what came before).
inline std::vector<std::vector<std::string>> sentencesOf(std::string_view text, std::vector<bool>* colon = nullptr) {
  std::vector<std::vector<std::string>> out;
  std::size_t from = 0;
  const auto flush = [&](std::size_t to) {
    const bool atColon = to > from && text[to - 1] == ':';
    if (to > from) {
      std::vector<std::string> w = wordsWithCommas(text.substr(from, to - from));
      // a question's or an exclamation's mark ends it, nothing more: neither is a word of a concept's name
      w.erase(std::remove_if(w.begin(), w.end(), [](const std::string& x) { return x == "?" || x == "!"; }), w.end());
      // a section's number and heading before its first sentence ("4 Protein Metabolism Digestion of proteins
      // begins ..."): the number, then words a capital starts, the last of them the sentence's first -- the heading
      // says nothing
      if (w.size() > 3 && std::isdigit(static_cast<unsigned char>(w[0][0]))) {
        const auto capital = [](const std::string& x) { return !x.empty() && std::isupper(static_cast<unsigned char>(x[0])); };
        std::size_t k = 1;
        while (k < w.size() && capital(w[k])) ++k;
        if (k >= 3 && k < w.size()) w.erase(w.begin(), w.begin() + std::ptrdiff_t(k - 1));
      }
      if (!w.empty()) {
        out.push_back(std::move(w));
        if (colon) colon->push_back(atColon);
      }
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

// ---- the grammar agent (qecga/agents.hpp): a synaptic agent that owns the grammar's memory (Grammar::here: words as
// capsules, classes as caps, the English program's rules as automata whose states are capsules and whose steps are
// rotors), one a thread as the grammar is. Its program on a text:
//   OP_SENTENCES the text into its sentences (English, at the edge: its marks, its commas kept as words)
//   OP_READ    each sentence's states carried by each word's labels' rotors, read where the last lands in the cap of
//              "accept", the deepest reading's actions quoting its facts; after a colon, a list read first with the
//              sentence before it -- each item one of what that sentence counted ("tallied"), else of the concept right
//              before the colon ("listed")
//   OP_REFER   each fact written: a pronoun stands for what the text was last about (the subject of its last sentence's
//              first fact), held while the text is read and nowhere after; a fact of one concept with itself let go
// and on one sentence (a question's, read with its gap), OP_READ alone.

struct Fact {
  Statement fact;               // a write: s v o
  std::string subject, object;  // how the text spells each concept
};
// A text as the grammar agent reads it: its sentences, each one's reading, its facts.
struct TextRead {
  std::vector<std::vector<std::string>> sentences;
  std::vector<bool> colon;
  std::vector<std::vector<Statement>> reads;
  std::vector<Fact> facts;
};
namespace grammar {
inline void split(TextRead& t, std::string_view text) { t.colon.clear(), t.sentences = sentencesOf(text, &t.colon); }
inline void read(TextRead& t) {
  Grammar& g = Grammar::here();
  t.reads.assign(t.sentences.size(), {});
  for (std::size_t si = 0; si < t.sentences.size(); ++si) {
    std::vector<Statement>& r = t.reads[si];
    if (si > 0 && t.colon[si - 1]) {
      std::vector<std::string> w = t.sentences[si - 1];
      w.push_back("_k");
      w.insert(w.end(), t.sentences[si].begin(), t.sentences[si].end());
      r = g.read("tallied", w);
      if (r.empty()) r = g.read("listed", w);
    }
    if (r.empty()) r = g.read("sentence", t.sentences[si]);
  }
}
inline void refer(TextRead& t) {
  const auto same = [](const Concept& a, const Concept& b) { return a.name == b.name && a.mods == b.mods; };
  Grammar& g = Grammar::here();
  t.facts.clear();
  Concept centre;
  for (std::vector<Statement>& r : t.reads) {
    Concept about;
    for (Statement& s : r) {
      if (s.kind != Statement::Fact) continue;
      bool lost = false;
      for (Concept* c : {&s.subject, &s.object})
        if (c->mods.empty() && !c->name.empty() && g.is(c->name, "pronoun")) {
          if (centre.name.empty()) lost = true;
          else *c = centre;
        }
      // a fact of one concept with itself says nothing; two concepts of one head ("single bonds", "sigma bonds") are two
      if (lost || s.subject.name.empty() || s.object.name.empty() || same(s.subject, s.object)) continue;
      if (about.name.empty()) about = s.subject;
      Fact f;
      proper(s.subject), proper(s.object);
      f.subject = s.subject.name, f.object = s.object.name;
      written(s);
      if (same(s.subject, s.object)) continue;
      f.fact = std::move(s);
      t.facts.push_back(std::move(f));
    }
    if (!about.name.empty()) centre = about;
  }
  t.reads.clear(), t.sentences.clear(), t.colon.clear();   // what the text said is let go once its facts are written
}
// One message's op of the grammar agent's program on a text (its text the caller's), the message then on to the next.
inline void step(const qecga::Program& prog, qecga::Message& m, TextRead& t, std::string_view text) {
  switch (prog.code[m.pc].op) {
    case qecga::OP_SENTENCES: split(t, text); break;
    case qecga::OP_READ: read(t); break;
    case qecga::OP_REFER: refer(t); break;
    default: throw std::runtime_error("grammar agent: no such op");
  }
  ++m.pc;
}
inline const qecga::Program& textProgram() {
  static const qecga::Program p = [] {
    qecga::Program x;
    x.code = {{qecga::OP_SENTENCES, 0, 0}, {qecga::OP_READ, 0, 0}, {qecga::OP_REFER, 0, 0}};
    return x;
  }();
  return p;
}
}  // namespace grammar

// The grammar agent of this thread, for a text or a sentence asked of it alone (a question's reads, a text added).
class GrammarAgent {
 public:
  static GrammarAgent& here() {
    thread_local GrammarAgent a;
    return a;
  }
  // A text's facts: OP_SENTENCES, OP_READ, OP_REFER.
  std::vector<Fact> facts(std::string_view text) {
    text_ = text, sentence_ = nullptr;
    TextRead t;
    read_ = &t;
    qecga::Message m;
    m.receiver = qecga::agentId(qecga::Kind::Grammar, 0);
    runtime_.deliver(grammar::textProgram(), {m});
    read_ = nullptr;
    return std::move(t.facts);
  }
  // What rule `rule` reads `words` as ("sentence"; "tallied" and "listed" a list after a colon): OP_READ alone.
  std::vector<Statement> read(const std::vector<std::string>& words, const std::string& rule = "sentence") {
    sentence_ = &words, rule_ = &rule, said_.clear();
    qecga::Message m;
    m.receiver = qecga::agentId(qecga::Kind::Grammar, 0);
    runtime_.deliver(sentenceProgram_, {m});
    sentence_ = nullptr, rule_ = nullptr;
    return std::move(said_);
  }

 private:
  qecga::Store none_;   // the agent's runtime holds no capsules: the grammar's memory is the agent's own
  qecga::Runtime runtime_{none_};
  qecga::Program sentenceProgram_;
  std::string_view text_;
  TextRead* read_ = nullptr;
  const std::vector<std::string>* sentence_ = nullptr;
  const std::string* rule_ = nullptr;
  std::vector<Statement> said_;
  GrammarAgent() {
    sentenceProgram_.code = {{qecga::OP_READ, 0, 0}};
    runtime_.serve(qecga::Kind::Grammar, [this](const qecga::Program& prog, std::uint32_t, std::uint32_t, std::vector<qecga::Message>& in,
                                                std::vector<qecga::Message>& out, std::vector<qecga::Answer>&, qecga::ReasoningTrace&,
                                                std::vector<qecga::InduceRequest>&, std::vector<std::uint32_t>&) {
      for (qecga::Message& m : in) {
        if (m.pc >= prog.code.size()) continue;   // read
        if (sentence_) {
          if (prog.code[m.pc].op != qecga::OP_READ) throw std::runtime_error("grammar agent: no such op on a sentence");
          said_ = Grammar::here().read(*rule_, *sentence_), ++m.pc;
        } else {
          grammar::step(prog, m, *read_, text_);
        }
        out.push_back(std::move(m));
      }
    });
  }
};
inline std::vector<Statement> readSentence(const std::vector<std::string>& words, const std::string& rule = "sentence") {
  return GrammarAgent::here().read(words, rule);
}
// A text's facts, read by this thread's grammar agent.
inline std::vector<Fact> factsOf(std::string_view text) { return GrammarAgent::here().facts(text); }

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
    for (Statement& s : g.read(rule, words)) written(s), out.push_back(std::move(s));
  return out;
}

// A question of how two concepts are related: the reasoning it asks (a ?? b), or none.
inline std::optional<Statement> relationOf(std::string_view question) {
  for (Statement& s : readsOf(question, "related"))
    if (s.kind == Statement::Reason) return std::move(s);
  return std::nullopt;
}

// A word that names a concept: one of no class the program teaches (a number, a name, a noun), or a verb's form.
inline bool contentWord(const std::string& word) {
  Grammar& g = Grammar::here();
  const std::string w = lower(word);
  return !g.is(w, "") || g.is(w, "verb") || g.is(w, "base");
}
// A concept as said: its modifiers before its name ("green plants").
inline std::string phrase(const Concept& c) {
  std::string out;
  for (auto it = c.mods.rbegin(); it != c.mods.rend(); ++it) out += *it + " ";
  return out + c.name;
}
// A question no question rule reads, read as a sentence with a gap: the wh-word ("what", "which", "who", "whom") the
// gap where it stands, else -- the question ending on a preposition or an article ("Steam can vary in?", "Newton was
// recognized by the?") -- a gap at its end. Each fact the sentence program reads whose subject or object is the gap
// (or a concept the gap modifies: "which architectural building") is a read of the question.
inline std::vector<Statement> gapReadsOf(std::string_view question) {
  static const std::string kGap = "qgap";
  std::vector<Statement> out;
  Grammar& g = Grammar::here();
  const auto isGap = [&](const Concept& c) {
    return lower(c.name) == kGap || std::find_if(c.mods.begin(), c.mods.end(), [&](const std::string& m) { return lower(m) == kGap; }) != c.mods.end();
  };
  // a question's word lists read as sentences: the wh-word the gap where it stands; "where" / "when" the gap after "in";
  // a question that puts its auxiliary before its subject ("Where was X born?", "What did England do in ...?") read
  // with the auxiliary after each subject it may have (the subject a run of words before the verb), as it would be said
  std::vector<std::vector<std::string>> lists;
  for (auto words : sentencesOf(question)) {
    if (words.empty()) continue;
    // a question for a name (naming, a clause of type SVOC, asked): "what is the name of X", "what is another term for
    // X", "what term means X", "what word describes X" -- what X is called: X is the gap
    {
      std::vector<std::string> lw;
      for (const auto& w : words) lw.push_back(lower(w));
      static const std::set<std::string> nameWords = {"name", "term", "word"};
      std::size_t from = 0;
      if (lw.size() > 4 && (lw[0] == "what" || lw[0] == "which") && g.is(lw[1], "copula")) {   // what is the/another name of|for X
        std::size_t k = 2;
        while (k < lw.size() && (g.is(lw[k], "determiner") || lw[k] == "another" || lw[k] == "other" || lw[k] == "scientific" ||
                                 lw[k] == "common" || lw[k] == "technical" || lw[k] == "general"))
          ++k;
        if (k + 1 < lw.size() && nameWords.count(lw[k]) && (lw[k + 1] == "of" || lw[k + 1] == "for")) from = k + 2;
      } else if (lw.size() > 3 && (lw[0] == "what" || lw[0] == "which") && nameWords.count(lw[1]) &&
                 (lw[2] == "means" || lw[2] == "describes" || lw[2] == "refers")) {   // what term means X
        from = lw[2] == "refers" && lw.size() > 4 && lw[3] == "to" ? 4 : 3;
      }
      if (from && from < words.size()) {
        std::vector<std::string> v(words.begin() + std::ptrdiff_t(from), words.end());
        while (!v.empty() && lower(v.back()) == "called") v.pop_back();
        v.push_back("is"), v.push_back(kGap);
        lists.push_back(std::move(v));
        continue;
      }
    }
    const std::string w0 = lower(words.front());
    const bool where = w0 == "where" || w0 == "when";
    if ((w0 == "what" || w0 == "which" || w0 == "who" || w0 == "whom" || where) && words.size() > 2) {
      const std::string w1 = lower(words.at(1));
      if (g.is(w1, "auxiliary") || g.is(w1, "copula")) {   // inverted: wh aux subject ... -> subject aux ... gap
        // the subject ends where its verb begins; with no verb the program teaches, after an auxiliary, at the last
        // word ("what does Pelmark export"; never after a copula: "what are the two most common silicates")
        bool taught = !g.is(w1, "auxiliary");
        for (std::size_t k = 3; k < words.size(); ++k) taught = taught || g.is(lower(words[k]), "verb") || g.is(lower(words[k]), "base");
        for (std::size_t k = 3; k < words.size(); ++k) {
          const std::string next = lower(words.at(k));
          if (taught ? !g.is(next, "verb") && !g.is(next, "base") : k + 1 != words.size() || !contentWord(next)) continue;
          std::vector<std::string> v(words.begin() + 2, words.begin() + k);
          v.push_back(words.at(1));
          v.insert(v.end(), words.begin() + k, words.end());
          if (where) v.push_back("in");
          // the gap the verb's object, right after the verb ("what do waves deposit to form sandbars": waves deposit
          // what), as well as at the end
          {
            std::vector<std::string> u(words.begin() + 2, words.begin() + k);
            u.push_back(words.at(1)), u.push_back(words.at(k));
            std::size_t m = k + 1;
            while (m < words.size() && g.is(lower(words.at(m)), "particle")) u.push_back(words.at(m++));
            if (where) u.push_back("in");
            u.push_back(kGap);
            u.insert(u.end(), words.begin() + std::ptrdiff_t(m), words.end());
            if (m < words.size()) lists.push_back(std::move(u));
          }
          v.push_back(kGap);
          lists.push_back(std::move(v));
        }
        // a copula and no verb ("what is the most abundant metal of the earth's crust", "who is the head coach of the
        // Broncos", "what is the mayor of Warsaw called"): what it names is the gap, as well as the gap it
        if (g.is(w1, "copula")) {
          bool verb = false;
          for (std::size_t k = 2; k < words.size(); ++k) verb = verb || g.is(lower(words.at(k)), "verb");
          std::vector<std::string> v(words.begin() + 2, words.end());
          if (!v.empty() && lower(v.back()) == "called") v.pop_back();
          if (!verb && !v.empty()) {
            v.push_back(words.at(1));
            if (where) v.push_back("in");
            v.push_back(kGap);
            lists.push_back(std::move(v));
          }
        }
      }
    }
    // how something is done ("how does a neon light produce visible light"): by what
    if (w0 == "how" && words.size() > 3 && (g.is(lower(words.at(1)), "auxiliary") || g.is(lower(words.at(1)), "copula"))) {
      std::vector<std::string> v(words.begin() + 2, words.end());
      v.push_back("by"), v.push_back(kGap);
      lists.push_back(std::move(v));
    }
    lists.push_back(words);
  }
  // a yes / no question ("is columbus day a national holiday in the united states", "do antibiotics kill viruses"): the
  // statement it tests, read with its auxiliary put back after its subject
  for (auto words : sentencesOf(question)) {
    if (words.size() < 3) continue;
    const std::string w0 = lower(words.front());
    if (!(g.is(w0, "copula") || g.is(w0, "auxiliary"))) continue;
    bool wh = false;
    for (const auto& w : words) wh = wh || g.is(lower(w), "wh");
    if (wh) continue;
    // the subject ends where a determiner, a possessive, a preposition or a verb begins what is said of it; a copula goes
    // back there, an auxiliary is let go before its verb
    std::size_t i = 2;
    while (i + 1 < words.size() && !(g.is(lower(words[i]), "determiner") || g.is(lower(words[i]), "possessive") ||
                                     g.is(lower(words[i]), "preposition") || g.is(lower(words[i]), "verb") || g.is(lower(words[i]), "base")))
      ++i;
    std::vector<std::string> v(words.begin() + 1, words.begin() + std::ptrdiff_t(i));
    if (g.is(w0, "copula") || !(g.is(lower(words[i]), "verb") || g.is(lower(words[i]), "base"))) v.push_back(words.front());
    v.insert(v.end(), words.begin() + std::ptrdiff_t(i), words.end());
    for (Statement& st : readSentence(v)) {
      if (st.kind != Statement::Fact || st.op.terms.empty() || st.subject.name.empty() || st.object.name.empty()) continue;
      st.kind = Statement::Test;
      written(st);
      out.push_back(std::move(st));
      break;
    }
    }
  for (auto words : lists) {
    bool gap = std::find(words.begin(), words.end(), kGap) != words.end();
    for (auto& w : words) {
      const std::string l = lower(w);
      if (!gap && (l == "what" || l == "which" || l == "who" || l == "whom")) w = kGap, gap = true;
    }
    if (!gap && !words.empty()) {
      const std::string l = lower(words.back());
      if (g.is(l, "determiner")) words.pop_back();
      if (!words.empty() && (g.is(lower(words.back()), "preposition") || g.is(lower(words.back()), "copula"))) words.push_back(kGap), gap = true;
    }
    if (!gap) continue;
    for (Statement& st : readSentence(words)) {
      if (st.kind != Statement::Fact || st.op.terms.empty() || st.op.terms[0].inner) continue;
      const bool s = isGap(st.subject), o = isGap(st.object);
      if (s == o) continue;   // the gap on neither side, or both
      Concept& known = s ? st.object : st.subject;
      if (known.name.empty() || lower(known.name) == kGap) continue;
      st.kind = Statement::Query, st.askSubject = s;
      (s ? st.subject : st.object) = Concept{};
      written(st);
      out.push_back(std::move(st));
    }
  }
  return out;
}

// The reads a question asks, each as an Ask; where it names the role a verb opens (s v@p ?, ? v@p o), the verb in each
// other role after them, `wider`.
inline std::vector<Ask> asksOfUncached(std::string_view question);
// A question read once: the engine asks for a question's reads several times while it answers (the path it takes, the
// region it opens, the answer), so the last questions' reads are kept here, in memory, while they are asked -- never
// written anywhere, and dropped as new questions come.
// The question agent (qecga/agents.hpp): a synaptic agent that holds the question forms (the gap rewrites, naming,
// polar tests) and turns a question into the reads it asks by its program, OP_ASK. One a thread.
class QuestionAgent {
 public:
  static QuestionAgent& here() {
    thread_local QuestionAgent a;
    return a;
  }
  std::vector<Ask> ask(std::string_view question);

 private:
  qecga::Store none_;
  qecga::Runtime runtime_{none_};
  qecga::Program program_;
  std::string_view question_;
  std::vector<Ask> reads_;
  QuestionAgent() {
    program_.code = {{qecga::OP_ASK, 0, 0}};
    runtime_.serve(qecga::Kind::Question, [this](const qecga::Program& prog, std::uint32_t, std::uint32_t, std::vector<qecga::Message>& in,
                                                 std::vector<qecga::Message>& out, std::vector<qecga::Answer>&, qecga::ReasoningTrace&,
                                                 std::vector<qecga::InduceRequest>&, std::vector<std::uint32_t>&) {
      for (qecga::Message& m : in) {
        if (m.pc >= prog.code.size()) continue;
        if (prog.code[m.pc].op != qecga::OP_ASK) throw std::runtime_error("question agent: no such op");
        reads_ = asksOfUncached(question_);
        ++m.pc;
        out.push_back(std::move(m));
      }
    });
  }
};
inline std::vector<Ask> QuestionAgent::ask(std::string_view question) {
  question_ = question, reads_.clear();
  qecga::Message m;
  m.receiver = qecga::agentId(qecga::Kind::Question, 0);
  runtime_.deliver(program_, {m});
  return std::move(reads_);
}
// A definition asked: "What is DNA?", "What is a cell?", "What are enzymes?" -- the question names the concept and
// nothing more (no "the", no superlative, no clause or role after it), so it asks what the concept is (X be ?), never
// what is it (? be X): "mid be dna" says nothing of what DNA is. "What is the most abundant metal ...?" and "What is a
// fiber that is found only in mammals?" say more than a name: not definitions.
inline bool definitionAsked(std::string_view question) {
  const auto ss = sentencesOf(question);
  if (ss.size() != 1 || ss[0].size() < 3 || lower(ss[0][0]) != "what" || !Grammar::here().is(lower(ss[0][1]), "copula")) return false;
  std::size_t i = 2;
  if (lower(ss[0][i]) == "a" || lower(ss[0][i]) == "an") ++i;
  const std::size_t n = ss[0].size() - i;
  if (n < 1 || n > 3) return false;
  for (; i < ss[0].size(); ++i)
    if (!contentWord(ss[0][i]) || Grammar::here().is(lower(ss[0][i]), "verb") || lower(ss[0][i]) == "most") return false;
  return true;
}

inline std::vector<Ask> asksOf(std::string_view question) {
  thread_local std::vector<std::pair<std::string, std::vector<Ask>>> recent;
  for (const auto& [q, a] : recent)
    if (q == question) return a;
  auto a = QuestionAgent::here().ask(question);
  if (recent.size() >= 8) recent.erase(recent.begin());
  recent.emplace_back(std::string(question), a);
  return a;
}
inline std::vector<Ask> asksOfUncached(std::string_view question) {
  std::vector<Ask> out, wider;
  // the question read as a sentence with its gap
  std::vector<Statement> reads = gapReadsOf(question), rules;
  // the rule grammar's question forms for a question the program reads nothing of (one asked
  // inside another, "what chased the animal that chased the mouse"; a verb the grammar does not teach after "does")
  bool any = false;
  for (const Statement& st : reads) any = any || st.kind == Statement::Query || st.kind == Statement::Test;
  bool nested = false;   // a relative clause inside the question: one question asked inside another
  for (const auto& ws : sentencesOf(question))
    for (std::size_t i = 1; i < ws.size(); ++i) nested = nested || lower(ws[i]) == "that" || (lower(ws[i]) == "which" && i > 1);
  if (!any || nested) rules = readsOf(question);
  reads.insert(reads.end(), rules.begin(), rules.end());
  // "what type of drug", "which part of the eye": the answer is a kind or a part of what "of" opens -- never something
  // said to be of it ("effectiveness is of the drug"); that read is not the question's, and what "of" opens is left for
  // the answer to meet
  bool kindAsked = false;
  for (const auto& ws : sentencesOf(question))
    for (std::size_t i = 0; i + 2 < ws.size(); ++i) {
      const std::string w = lower(ws[i]), n = lower(ws[i + 1]);
      if ((w == "what" || w == "which") && lower(ws[i + 2]) == "of" &&
          (n == "type" || n == "types" || n == "kind" || n == "kinds" || n == "sort" || n == "part" || n == "parts" || n == "form"))
        kindAsked = true;
    }
  for (const Statement& s : reads) {
    if (s.op.terms.empty() || s.op.terms[0].inner) continue;
    const Term& t = s.op.terms[0];
    if (kindAsked && s.kind == Statement::Query && s.askSubject && t.verb == "be" && t.role == "of") continue;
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
  // a definition asked ("What is DNA?"): what the concept is (X be ?), never what is it (? be X) -- see definitionAsked
  {
    const bool definition = definitionAsked(question);
    if (definition)
      std::erase_if(out, [](const Ask& a) {
        return a.back && !a.polar && a.read.op.terms.size() == 1 && a.read.op.terms[0].verb == "be" && a.read.op.terms[0].role.empty();
      });
  }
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
