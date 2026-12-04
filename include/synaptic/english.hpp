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
inline void step(const qecga::Program& prog, qecga::Note& m, TextRead& t, std::string_view text) {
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
// A question said as a statement, in its own words: a query's words with the gap ("qgap") where the answer stands --
// `gapTail` the words after it that the gap's concept spans ("which architectural building ...": 2) -- or a test's
// statement as asked and that statement with its polarity turned. Empty where the question was read by its rules, not
// as a sentence.
struct Said {
  std::vector<std::string> words, turned;
  std::size_t gapTail = 0;
};

// What the answer agent gives the grammar agent to say (OP_SAY): only what the capsules hold -- the facts that answer,
// each its subject, verb, role, polarity and object, the concepts by their capsules' names -- and the question being
// asked. No source is read or kept; none exists.
//   Query  the answer to "s v ?" / "? v o": `answer` in the question's gap (said), the fact's role where it says
//          another than the read asked (askedRole); the fact itself said where the question has no statement form
//   Test   a yes / no question: the statement as asked (asAsked: the fact's polarity is the question's) or turned
//   Way    how two concepts are related: each fact of the way said, in turn
struct Saying {
  enum Kind { Query, Test, Way } kind = Query;
  std::vector<Statement> facts;
  Said said;
  std::string answer, askedRole;
  std::string aux;   // Query: the question's "do" / "does" / "did" where it asks of its subject ("what do antibiotics
                     // not kill"): a fact said in its stead keeps it, and the number it says
  bool asAsked = true;
  bool several = false;   // Query: the answer names several concepts ("penicillin, ampicillin and streptomycin")
};
inline std::string sayOf(const Saying& s);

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
    qecga::Note m;
    m.receiver = qecga::agentId(qecga::Kind::Grammar, 0);
    runtime_.deliver(grammar::textProgram(), {m});
    read_ = nullptr;
    return std::move(t.facts);
  }
  // An answer said as a sentence (Saying): OP_SAY.
  std::string say(const Saying& what) {
    saying_ = &what, spoken_.clear();
    qecga::Note m;
    m.receiver = qecga::agentId(qecga::Kind::Grammar, 0);
    runtime_.deliver(sayProgram_, {m});
    saying_ = nullptr;
    return std::move(spoken_);
  }
  // What rule `rule` reads `words` as ("sentence"; "tallied" and "listed" a list after a colon): OP_READ alone.
  std::vector<Statement> read(const std::vector<std::string>& words, const std::string& rule = "sentence") {
    sentence_ = &words, rule_ = &rule, said_.clear();
    qecga::Note m;
    m.receiver = qecga::agentId(qecga::Kind::Grammar, 0);
    runtime_.deliver(sentenceProgram_, {m});
    sentence_ = nullptr, rule_ = nullptr;
    return std::move(said_);
  }

 private:
  qecga::Agents runtime_{};
  qecga::Program sentenceProgram_, sayProgram_;
  const Saying* saying_ = nullptr;
  std::string spoken_;
  std::string_view text_;
  TextRead* read_ = nullptr;
  const std::vector<std::string>* sentence_ = nullptr;
  const std::string* rule_ = nullptr;
  std::vector<Statement> said_;
  GrammarAgent() {
    sentenceProgram_.code = {{qecga::OP_READ, 0, 0}};
    sayProgram_.code = {{qecga::OP_SAY, 0, 0}};
    runtime_.serve(qecga::Kind::Grammar, [this](const qecga::Program& prog, std::uint32_t, std::uint32_t, std::vector<qecga::Note>& in, std::vector<qecga::Note>& out) {
      for (qecga::Note& m : in) {
        if (m.pc >= prog.code.size()) continue;   // read
        if (saying_) {
          if (prog.code[m.pc].op != qecga::OP_SAY) throw std::runtime_error("grammar agent: no such op on an answer");
          spoken_ = sayOf(*saying_), ++m.pc;
        } else if (sentence_) {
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
// Whether a noun phrase (its words as said) names many: its head word a plural the grammar knows ("lions": "lion"), or
// one in the regular plural's spelling (an "s" not of "ss", "us" or "is": "antibiotics", not "virus").
inline bool manyOf(const std::vector<std::string>& words) {
  if (words.empty()) return false;
  const std::string w = lower(words.back());
  if (w.size() < 3) return false;
  if (singular(w) != w) return true;
  const auto ends = [&](std::string_view e) { return w.size() > e.size() && w.compare(w.size() - e.size(), e.size(), e) == 0; };
  return w.back() == 's' && !ends("ss") && !ends("us") && !ends("is") && !ends("'s");
}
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
  const bool many = manyOf(parts["s"]);
  std::string rule;
  if (t.verb == "be") {
    rule = t.denied ? "sayNotBe" : "sayBe";
  } else if (t.denied) {
    rule = "sayNot", parts["v"] = {t.verb};
  } else {
    rule = t.role.empty() ? "say" : "sayAt", parts["v"] = {many ? t.verb : g.present(t.verb)};
    if (!t.role.empty()) parts["p"] = {t.role};
  }
  if (many) rule = "sayMany" + rule.substr(3);   // the same saying, its verb agreeing with a subject of many
  std::string out;   // each saying as deep as the others, each a sentence of its own
  for (const auto& said : g.say(rule, parts)) {
    std::string one;
    for (const auto& w : said) one += (one.empty() ? "" : " ") + w;
    one[0] = char(std::toupper(static_cast<unsigned char>(one[0])));
    out += (out.empty() ? "" : ". ") + one;
  }
  return out;
}

// Words said as one sentence: a comma where the reader marked one, the first letter a capital, a full stop at the end.
inline std::string sentenceOf(const std::vector<std::string>& words) {
  std::string out;
  for (const auto& w : words) {
    if (w.empty()) continue;
    if (w == "_c") {   // the reader's comma (sentencesOf)
      if (!out.empty() && out.back() != ',') out += ",";
      continue;
    }
    out += (out.empty() ? "" : " ") + w;
  }
  while (!out.empty() && (out.back() == ',' || out.back() == ' ')) out.pop_back();
  if (out.empty()) return out;
  out[0] = char(std::toupper(static_cast<unsigned char>(out[0])));
  return out + ".";
}
// A query's answer said in the question's own words (Said): the answer where the gap stands; where the gap modifies a
// concept ("which architectural building was demolished"), after that concept's words ("the architectural building
// <answer> was demolished"), or in their place where the answer names that concept itself ("what system ...": "the
// vestibular system ..."); "what are X called": "X are called <answer>"; a "where" / "when" / "how" / "why" that
// stood first, its auxiliary put back before the verb it helps; the preposition before the gap the closing fact's own
// (`role`) where the read asked another (`askedRole`: "where is the funfair held" asks "in", a fact "held on" says
// "on"); "do" before a verb's base let go, "does" with it said as the verb's present; several answering as the subject,
// the verb after them agreeing with many ("penicillin, ampicillin and streptomycin kill bacteria"). "" where the
// question was not read as a sentence.
inline std::string sayFilled(const Said& said, const std::string& answer, const std::string& askedRole, const std::string& role,
                             bool several = false) {
  static const std::string kGap = "qgap";
  Grammar& g = Grammar::here();
  std::vector<std::string> words = said.words;
  std::size_t tail = said.gapTail;
  const auto gapAt = [&] {
    return std::size_t(std::find_if(words.begin(), words.end(), [](const std::string& w) { return lower(w) == kGap; }) - words.begin());
  };
  if (gapAt() == words.size()) return {};
  // a wh-word first with its auxiliary ("where does the energy produced by plants come from"): the auxiliary before
  // its verb, the wh-word let go (the gap says what it asked)
  if (words.size() > 3) {
    const std::string w0 = lower(words[0]), w1 = lower(words[1]);
    if ((w0 == "where" || w0 == "when" || w0 == "how" || w0 == "why") && g.is(w1, "auxiliary"))
      for (std::size_t k = 3; k < words.size() && lower(words[k]) != kGap; ++k)
        if (g.is(lower(words[k]), "base")) {   // the verb it helps: in its base form ("produced" is not)
          std::vector<std::string> v(words.begin() + 2, words.begin() + std::ptrdiff_t(k));
          v.push_back(words[1]);
          v.insert(v.end(), words.begin() + std::ptrdiff_t(k), words.end());
          words = std::move(v);
          break;
        }
  }
  // "what are the little sacs ... called": the sacs are called the answer
  if (gapAt() == 0 && !tail && words.size() > 3 && lower(words.back()) == "called" && g.is(lower(words[1]), "copula")) {
    std::vector<std::string> v(words.begin() + 2, words.end() - 1);
    v.push_back(words[1]), v.push_back("called"), v.push_back(kGap);
    words = std::move(v);
  }
  const std::size_t gap = gapAt();
  std::vector<std::string> w(words.begin(), words.begin() + std::ptrdiff_t(gap));
  if (!role.empty() && !askedRole.empty() && role != askedRole && !w.empty() && lower(w.back()) == askedRole) w.back() = role;
  tail = std::min(tail, words.size() - gap - 1);
  // a kind or a part asked ("what type of drug", "which part of the eye"): the phrase "of" opens is the gap's too, up to
  // where what is said of it begins
  if (tail && gap + 1 + tail < words.size() && lower(words[gap + 1 + tail]) == "of") {
    std::size_t e = gap + 2 + tail;
    while (e < words.size()) {
      const std::string x = lower(words[e]);
      if (g.is(x, "verb") || g.is(x, "base") || g.is(x, "auxiliary") || g.is(x, "copula") || g.is(x, "adverb") || g.is(x, "preposition") ||
          x == "_c")
        break;
      ++e;
    }
    tail = e - gap - 1;
  }
  const auto lastOf = [](const std::string& phrase) {
    std::string l = phrase.substr(phrase.find_last_of(' ') == std::string::npos ? 0 : phrase.find_last_of(' ') + 1);
    return singular(lower(l));
  };
  const bool common = !answer.empty() && std::islower(static_cast<unsigned char>(answer[0]));
  const std::string head = tail ? lower(words[gap + 1]) : std::string();
  if (tail && lastOf(answer) == lastOf(words[gap + tail])) {   // the answer names the asked concept itself
    if (common && (w.empty() || !g.is(lower(w.back()), "determiner"))) w.push_back("the");
  } else if (tail > 1 && (head == "part" || head == "parts") && lower(words[gap + 2]) == "of") {   // "what part of the sperm": the head of the sperm
    if (w.empty() || !g.is(lower(w.back()), "determiner")) w.push_back("the");
    w.push_back(answer);
    for (std::size_t i = gap + 2; i <= gap + tail; ++i) w.push_back(words[i]);
    for (std::size_t i = gap + 1 + tail; i < words.size(); ++i) w.push_back(words[i]);
    return sentenceOf(w);
  } else if (tail) {
    if (w.empty() || !g.is(lower(w.back()), "determiner")) w.push_back("the");
    for (std::size_t i = gap + 1; i <= gap + tail; ++i) w.push_back(words[i]);
  }
  // a preposition the gap stands after, with words after the gap ("the comet did reach in <answer> the inner
  // system"): said at the end, where a circumstance goes
  if (!tail && !w.empty() && g.is(lower(w.back()), "preposition") && gap + 1 < words.size()) {
    const std::string p = w.back();
    w.pop_back();
    for (std::size_t i = gap + 1; i < words.size(); ++i) w.push_back(words[i]);
    w.push_back(p), w.push_back(answer);
  } else {
    w.push_back(answer);
    // several standing first, the subject: the verb after them agreeing with many
    if (several && w.size() == 1 && gap + 1 + tail < words.size()) {
      std::string v = lower(words[gap + 1 + tail]);
      static const std::map<std::string, std::string> kMany = {{"is", "are"}, {"was", "were"}, {"has", "have"}, {"does", "do"}};
      if (const auto it = kMany.find(v); it != kMany.end()) v = it->second;
      else if (g.is(v, "verb") && g.base(v) != v && g.present(g.base(v)) == v) v = g.base(v);
      else v = words[gap + 1 + tail];
      w.push_back(v);
      for (std::size_t i = gap + 2 + tail; i < words.size(); ++i) w.push_back(words[i]);
    } else {
      for (std::size_t i = gap + 1 + tail; i < words.size(); ++i) w.push_back(words[i]);
    }
  }
  // "do" / "does" before a verb's base: the statement says the verb itself
  for (std::size_t i = 0; i + 1 < w.size(); ++i) {
    const std::string a = lower(w[i]), v = lower(w[i + 1]);
    if ((a != "do" && a != "does") || !(g.is(v, "base") || g.is(v, "verb"))) continue;
    if (a == "do") {
      w.erase(w.begin() + std::ptrdiff_t(i));
    } else if (const std::string p = g.present(g.base(v)); p != g.base(v)) {
      w[i + 1] = p, w.erase(w.begin() + std::ptrdiff_t(i));
    }
    break;
  }
  return sentenceOf(w);
}
// A test's answer said: "Yes, " and the statement as asked where the fact that joins its concepts says it so, "No, "
// and the statement turned where the fact says the other polarity. "" where the question was not read as a sentence.
inline std::string sayTested(const Said& said, bool asAsked) {
  const std::vector<std::string>& w = asAsked ? said.words : said.turned;
  if (w.empty()) return {};
  std::string s = sentenceOf(w);
  if (s.empty()) return s;
  // the statement's first word as the question says it (a name keeps its capital, a common word does not)
  if (!w.front().empty() && std::islower(static_cast<unsigned char>(w.front()[0]))) s[0] = w.front()[0];
  return std::string(asAsked ? "Yes, " : "No, ") + s;
}
// The grammar agent's OP_SAY: the answer as a sentence (Saying), from the capsules' facts and the question alone.
inline std::string sayOf(const Saying& s) {
  const auto fact = [](const Statement& f) {   // a fact as the say rules say it, a sentence of its own
    std::string out = sayFact(f, [](const std::string& n) { return n; });
    if (out.empty()) {   // a form the say rules have none for: its parts in turn
      const Term& t = f.op.terms.at(0);
      out = sentenceOf({f.subject.name, t.denied ? "not" : "", t.verb, t.role, f.object.name});
      return out;
    }
    return out + ".";
  };
  switch (s.kind) {
    case Saying::Query: {
      if (s.facts.empty()) return {};
      const Statement& f = s.facts.front();
      const std::string role = f.op.terms.empty() ? std::string() : f.op.terms[0].role;
      if (std::string out = sayFilled(s.said, s.answer, s.askedRole, role, s.several); !out.empty()) return out;
      // no statement form: the fact, with the question's own auxiliary where it has one
      if (!s.aux.empty() && f.op.terms.size() == 1 && !f.op.terms[0].inner && f.op.terms[0].verb != "be") {
        const Term& t = f.op.terms[0];
        if (t.denied) return sentenceOf({f.subject.name, s.aux, "not", t.verb, t.role, f.object.name});
        if (s.aux == "do") return sentenceOf({f.subject.name, t.verb, t.role, f.object.name});
        if (s.aux == "did") return sentenceOf({f.subject.name, "did", t.verb, t.role, f.object.name});
      }
      return fact(f);
    }
    case Saying::Test: {
      if (std::string out = sayTested(s.said, s.asAsked); !out.empty()) return out;
      std::string out = s.asAsked ? "Yes." : "No.";   // and the facts that decide it, each a sentence of its own
      for (const Statement& f : s.facts) out += " " + fact(f);
      return out;
    }
    case Saying::Way: {
      std::string out;
      for (const Statement& f : s.facts) out += (out.empty() ? "" : " ") + fact(f);
      return out;
    }
  }
  return {};
}

// ---- a question's reads

// A read a question asks, and how it is said: the concept asked about, the verb as the question says it.
struct Ask {
  Statement read;       // a query (s v ?, ? v o) or a test (s v o?)
  bool polar = false;   // a test: yes or no
  bool back = false;    // asked of the verb's object (? v o): the answer its subject
  std::string known, knownLemma, verb, verbSaid, tested;   // the concept asked about (as said; its name), the verb, the tested
  Said said;            // the question as a statement: what the answer is said in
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

// A question in the form of a test ("is columbus day a national holiday", "can stress cause skin rashes"): it opens
// with a copula or an auxiliary and names no wh-word -- answered yes or no, never by a gap.
inline bool testAsked(std::string_view question) {
  Grammar& g = Grammar::here();
  for (const auto& words : sentencesOf(question)) {
    if (words.size() < 3) continue;
    const std::string w0 = lower(words.front());
    if (!(g.is(w0, "copula") || g.is(w0, "auxiliary"))) continue;
    bool wh = false;
    for (const auto& w : words) wh = wh || g.is(lower(w), "wh");
    if (!wh) return true;
  }
  return false;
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
// (or a concept the gap modifies: "which architectural building") is a read of the question. `said`: for each read, the
// words it was read from (Said).
inline std::vector<Statement> gapReadsOf(std::string_view question, std::vector<Said>* said = nullptr) {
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
  std::map<std::size_t, std::vector<std::string>> sayAs;   // a list said otherwise than it is read (its auxiliary kept)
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
      // said with its auxiliary before the verb it helps ("a neon light does produce visible light by ...")
      for (std::size_t k = 1; k < v.size(); ++k)
        if (g.is(lower(v[k]), "base") && g.is(lower(words.at(1)), "auxiliary")) {
          std::vector<std::string> u(v.begin(), v.begin() + std::ptrdiff_t(k));
          u.push_back(words.at(1));
          u.insert(u.end(), v.begin() + std::ptrdiff_t(k), v.end());
          sayAs[lists.size()] = std::move(u);
          break;
        }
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
    // the statement with its polarity turned: "not" after the copula or the auxiliary where the question says none
    // ("antibiotics do not kill viruses"), let go where it says one
    std::vector<std::string> turned = v;
    const bool kept = g.is(w0, "copula") || !(g.is(lower(words[i]), "verb") || g.is(lower(words[i]), "base"));
    if (kept) v.push_back(words.front());
    v.insert(v.end(), words.begin() + std::ptrdiff_t(i), words.end());
    bool saysNot = false;
    for (const auto& w : v) saysNot = saysNot || lower(w) == "not";
    if (saysNot) {
      turned.clear();
      for (const auto& w : v)
        if (lower(w) != "not") turned.push_back(w);
    } else {
      turned.push_back(lower(words.front())), turned.push_back("not");
      turned.insert(turned.end(), words.begin() + std::ptrdiff_t(i), words.end());
    }
    // as it is said: an auxiliary that says more than tense kept ("can stress cause skin rashes": stress can cause
    // skin rashes), "do" let go, "does" folded into its verb's present
    std::vector<std::string> stated = v;
    if (kept && i - 1 < stated.size()) stated[i - 1] = lower(stated[i - 1]);   // the copula, now within the sentence
    if (!kept && w0 != "do") {
      stated.assign(words.begin() + 1, words.begin() + std::ptrdiff_t(i));
      std::vector<std::string> rest(words.begin() + std::ptrdiff_t(i), words.end());
      const std::string verb = lower(rest.front()), p = g.present(g.base(verb));
      if (w0 == "does" && p != g.base(verb)) rest.front() = p;
      else stated.push_back(w0);
      stated.insert(stated.end(), rest.begin(), rest.end());
    }
    for (Statement& st : readSentence(v)) {
      if (st.kind != Statement::Fact || st.op.terms.empty() || st.subject.name.empty() || st.object.name.empty()) continue;
      st.kind = Statement::Test;
      written(st);
      out.push_back(std::move(st));
      if (said) said->push_back({saysNot ? v : stated, turned, 0});
      break;
    }
  }
  for (std::size_t li = 0; li < lists.size(); ++li) {
    auto words = lists[li];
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
      // the words after the gap its concept spans: the modifiers nearer its name than the gap, and the name
      std::size_t tail = 0;
      {
        const Concept& c = s ? st.subject : st.object;
        for (std::size_t m = 0; m < c.mods.size(); ++m)
          if (lower(c.mods[m]) == kGap) tail = m + 1;
      }
      st.kind = Statement::Query, st.askSubject = s;
      (s ? st.subject : st.object) = Concept{};
      written(st);
      out.push_back(std::move(st));
      if (said) said->push_back({sayAs.count(li) ? sayAs.at(li) : words, {}, tail});
    }
  }
  return out;
}

// The reads a question asks, each as an Ask (the role a verb opens is the read's; the answer agent widens it to the
// verb's other roles where no fact in that role closes the gap).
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
  qecga::Agents runtime_{};
  qecga::Program program_;
  std::string_view question_;
  std::vector<Ask> reads_;
  QuestionAgent() {
    program_.code = {{qecga::OP_ASK, 0, 0}};
    runtime_.serve(qecga::Kind::Question, [this](const qecga::Program& prog, std::uint32_t, std::uint32_t, std::vector<qecga::Note>& in, std::vector<qecga::Note>& out) {
      for (qecga::Note& m : in) {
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
  qecga::Note m;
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
  std::vector<Ask> out;
  // the question read as a sentence with its gap, each read with the words it was read from
  std::vector<Said> said;
  std::vector<Statement> reads = gapReadsOf(question, &said), rules;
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
  for (std::size_t r = 0; r < reads.size(); ++r) {
    const Statement& s = reads[r];
    if (s.op.terms.empty() || s.op.terms[0].inner) continue;
    const Term& t = s.op.terms[0];
    if (kindAsked && s.kind == Statement::Query && s.askSubject && t.verb == "be" && t.role == "of") continue;
    Ask a;
    a.read = s, a.verb = t.verb;
    if (r < said.size()) a.said = said[r];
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
    out.push_back(std::move(a));
  }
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
    if (std::find(out.begin(), out.end(), a.known) == out.end()) out.push_back(a.known);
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
