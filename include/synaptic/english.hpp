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
  // A form's readings, each the word lists its rules say (qecga/grammar.hpp: formed); whether a rule reads the words.
  std::vector<std::vector<std::vector<std::string>>> formed(const std::string& rule, const std::vector<std::string>& words) {
    return g_.formed(rule, words);
  }
  bool reads(const std::string& rule, const std::vector<std::string>& words) { return g_.reads(rule, words); }
  // Rule `rule` said forwards with `parts`; the present form of a verb.
  std::vector<std::vector<std::string>> say(const std::string& rule, const std::map<std::string, std::vector<std::string>>& parts) {
    const auto a = g_.automatonOf(rule);
    return a ? g_.say(*a, parts) : std::vector<std::vector<std::string>>{};
  }
  // A form said again with the parts given (qecga/grammar.hpp: restated); the rules a form names, in turn.
  std::optional<std::vector<std::string>> restated(const std::string& form, const std::vector<std::string>& words,
                                                   const std::map<std::string, std::vector<std::string>>& given) {
    return g_.restated(form, words, given);
  }
  std::vector<std::string> stagesOf(const std::string& form, const std::vector<std::string>& words) { return g_.stagesOf(form, words); }
  std::string present(const std::string& verb) { return g_.present(verb); }
  // A sentence's words and marks as the program says them: each stage "spelling" names, in turn (what a mark says, what
  // words say nothing) -- a stage that does not read them, or reads them in more than one way, leaves them as they are.
  std::vector<std::string> spelled(std::vector<std::string> words) {
    for (const std::string& stage : g_.stagesOf("spelling", words))
      if (auto said = g_.restated(stage, words, {})) words = std::move(*said);
    return words;
  }
  // The words a verdict is said in: what the program's "is-verdict" carries "_verdict" to.
  std::vector<std::string> verdicts() const { return g_.answers("_verdict", "is-verdict"); }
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

// A name spelled with a capital, its modifiers so spelled before it, is one name ("Alexander Fleming"), as spelled: what
// the program's "proper" says of the concept's words -- the modifiers left, and the name's words (one name, each word
// as written). As it was where the form does not read them, or reads them in more than one way.
inline void proper(Concept& c) {
  if (c.name.empty() || c.query) return;
  std::vector<std::string> w(c.mods.rbegin(), c.mods.rend());
  w.push_back(c.name);
  std::set<std::pair<std::vector<std::string>, std::vector<std::string>>> said;
  for (const auto& lists : Grammar::here().formed("proper", w))
    if (lists.size() == 2 && !lists[1].empty()) said.insert({lists[0], lists[1]});
  if (said.size() != 1) return;
  const auto& [mods, name] = *said.begin();
  c.mods.assign(mods.rbegin(), mods.rend());
  c.name.clear();
  for (const std::string& x : name) c.name += (c.name.empty() ? "" : " ") + x;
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

// A sentence's words and marks, as the text spells them -- the reader's edge, which decides nothing: each word (letters
// or digits, marks only inside it), and each mark a word of its own -- a comma "_c" (none between two digits: "300,000"
// is a number's spelling), an opening bracket "_o" and a closing one "_x" ("(", "[" / ")", "]"; a bracketed part within
// a word is of the word's spelling, below), a blank "_b" (three
// underscores or more: "the concentration of _______ it produces"), a word cut at a hyphen "_h" after it ("pre-, mid-,
// and 2 h postrace"). What each mark says -- an aside let go, a blank the question's gap, a cut word nothing, a comma a
// part -- is the English program's ("spelling", Grammar::spelled).
inline std::vector<std::string> wordsWithMarks(std::string_view t) {
  std::vector<std::string> out;
  std::string held;
  const auto mark = [&](const char* m) {
    for (auto& w : code::Rules::wordsOf(held)) out.push_back(std::move(w));
    held.clear();
    if (m) out.emplace_back(m);
  };
  for (std::size_t i = 0; i < t.size(); ++i) {
    const char c = t[i];
    if (c == '(' || c == '[') {
      // a bracketed part within a word -- nothing spaced in it, the word on both sides ("benzo(a)pyrene", "401(k)s",
      // "p[3]otential"): of the word's spelling, which is the word without it
      std::size_t j = i + 1;
      while (j < t.size() && t[j] != ')' && t[j] != ']' && t[j] != '(' && t[j] != '[' && !std::isspace(static_cast<unsigned char>(t[j]))) ++j;
      if (i > 0 && !std::isspace(static_cast<unsigned char>(t[i - 1])) && t[i - 1] != ',' && j < t.size() && (t[j] == ')' || t[j] == ']') && j + 1 < t.size() &&
          !std::isspace(static_cast<unsigned char>(t[j + 1])) && t[j + 1] != ',' && t[j + 1] != '.' && t[j + 1] != ';' && t[j + 1] != ':') {
        i = j;
        continue;
      }
      mark("_o");
      continue;
    }
    if (c == ')' || c == ']') { mark("_x"); continue; }
    if (c == '_' && i + 2 < t.size() && t[i + 1] == '_' && t[i + 2] == '_') {
      while (i + 1 < t.size() && t[i + 1] == '_') ++i;
      mark("_b");
      continue;
    }
    if (c == '-' && i > 0 && std::isalpha(static_cast<unsigned char>(t[i - 1])) &&
        (i + 1 == t.size() || t[i + 1] == ',' || std::isspace(static_cast<unsigned char>(t[i + 1])))) {
      mark("_h");
      continue;
    }
    if (c == ',') {
      if (!(i > 0 && i + 1 < t.size() && std::isdigit(static_cast<unsigned char>(t[i - 1])) &&
            std::isdigit(static_cast<unsigned char>(t[i + 1]))))
        mark("_c");
      continue;
    }
    held += c;
  }
  mark(nullptr);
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
      std::vector<std::string> w = wordsWithMarks(text.substr(from, to - from));
      // a question's or an exclamation's mark ends it, nothing more: neither is a word of a concept's name
      w.erase(std::remove_if(w.begin(), w.end(), [](const std::string& x) { return x == "?" || x == "!"; }), w.end());
      // what its marks say, and what words say nothing (a section's heading before its first sentence): the program's
      if (!w.empty()) w = Grammar::here().spelled(w);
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
//   OP_SENTENCES the text into its sentences, each its words and marks (the edge), as the program's "spelling" says them
//   OP_READ    each sentence's states carried by each word's labels' rotors, read where the last lands in the cap of
//              "accept", the deepest reading's actions quoting its facts; after a colon, a list read first with the
//              sentence before it, by the rules the program's "colonRead" names in turn (each item one of what that
//              sentence counted, else of the concept right before the colon)
//   OP_REFER   each fact written: a pronoun stands for what the text was last about -- the subject of the fact its last
//              sentence's own clause says (the program's "sentence": its clause's facts first) -- held while the text is
//              read and nowhere after; a fact of one concept with itself let go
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
      for (const std::string& stage : g.stagesOf("colonRead", w))   // the program's rules for it, in turn
        if (r.empty()) r = g.read(stage, w);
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
  std::vector<std::string> answers;   // Query: each concept that answers, as the capsules name it
  std::string askedRole;
  std::string aux;   // Query: the question's "do" / "does" / "did" where it asks of its subject ("what do antibiotics
                     // not kill"): a fact said in its stead keeps it, and the number it says
  bool asAsked = true;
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

// ---- saying (the English program's say rules run forwards): which words are said, in which order and form, is the
// program's alone; here, only the parts each rule is given, and the words it says set down as text.
// Words as text -- the edge, as wordsWithMarks reads it, the other way: each word after a space, and each mark the
// program says what it is spelled as: a comma ("_c"), a full stop ("_p"), a question's mark ("_q") after the word
// before it; a comma with nothing after it is not written.
inline std::string textOf(const std::vector<std::string>& words) {
  std::string out;
  for (const auto& w : words) {
    if (w.empty()) continue;
    const char* mark = w == "_c" ? "," : w == "_p" ? "." : w == "_q" ? "?" : nullptr;
    if (mark) {
      if (!out.empty() && out.back() != mark[0]) out += mark;
      continue;
    }
    while (!out.empty() && out.back() == ',' && w == "_p") out.pop_back();
    out += (out.empty() ? "" : " ") + w;
  }
  while (!out.empty() && (out.back() == ',' || out.back() == ' ')) out.pop_back();
  return out;
}
// Words said as a sentence, as the program writes one ("written": a capital first, a full stop after); a question as it
// writes a question ("writtenAsked"). "" for no words.
inline std::string sentenceOf(const std::vector<std::string>& words, bool asked = false) {
  std::vector<std::string> w;
  for (const auto& x : words)
    if (!x.empty()) w.push_back(x);
  if (w.empty()) return {};
  if (auto said = Grammar::here().restated(asked ? "writtenAsked" : "written", w, {})) return textOf(*said);
  return textOf(w);
}
// Each saying of rule `rule` with `parts` a sentence of its own ("" where it says nothing).
inline std::string sentencesSaid(const std::string& rule, const std::map<std::string, std::vector<std::string>>& parts) {
  std::string out;
  for (const auto& said : Grammar::here().say(rule, parts)) out += (out.empty() ? "" : " ") + sentenceOf(said);
  return out;
}
// A concept's words as the capsules name it: its modifiers, then its name's words.
inline std::vector<std::string> wordsOf(const Concept& c, const std::function<std::string(const std::string&)>& spelled) {
  std::vector<std::string> w;
  for (auto it = c.mods.rbegin(); it != c.mods.rend(); ++it) w.push_back(*it);
  for (const auto& x : code::Rules::wordsOf(spelled(c.name))) w.push_back(x);
  return w;
}
// A fact said by the program's "sayFact": its subject's words ("s"), verb ("v"), polarity ("n", there where it is
// denied), role ("p") and object's words ("o"). "" where it names a query's gap or no verb.
inline std::string sayFact(const Statement& f, const std::function<std::string(const std::string&)>& spelled) {
  if (f.op.terms.empty() || f.subject.query || f.object.query) return {};
  const Term& t = f.op.terms[0];
  std::map<std::string, std::vector<std::string>> parts = {{"s", wordsOf(f.subject, spelled)}, {"v", {t.verb}}, {"o", wordsOf(f.object, spelled)},
                                                           {"n", {}}, {"p", {}}};
  if (t.denied) parts["n"] = {"denied"};
  if (!t.role.empty()) parts["p"] = {t.role};
  std::string out = sentencesSaid("sayFact", parts);
  if (!out.empty()) out.pop_back();   // the caller's full stop
  return out;
}
// A query's answer said in the question's own words (Said): the program's "filled" names the forms that say it, in
// turn, given the answer's words ("answer"), whether several concepts answer ("several") and the closing fact's role
// where the read asked another ("role"; the role asked, "asked"). "" where the question was not read as a sentence, or
// no form placed the answer.
inline std::string sayFilled(const Said& said, const std::vector<std::string>& answers, const std::string& askedRole,
                             const std::string& role) {
  static const std::string kGap = "qgap", kTail = "qtail";
  Grammar& g = Grammar::here();
  std::vector<std::string> words = said.words;
  const auto gap = std::find(words.begin(), words.end(), kGap);
  if (gap == words.end() || answers.empty()) return {};
  if (said.gapTail)   // the concept the gap asks of, as the reader read it: its words end where "qtail" stands
    words.insert(gap + std::ptrdiff_t(std::min(said.gapTail, std::size_t(words.end() - gap) - 1)) + 1, kTail);
  // the answer's words: each concept's, as the capsules name it, a comma ("_c") before each but the first -- said as
  // the program's "answersListed" says a list, and "several" where its "answersSeveral" reads one
  std::vector<std::string> named;
  for (const std::string& a : answers) {
    if (!named.empty()) named.push_back("_c");
    for (std::size_t x = 0; x < a.size();) {
      const std::size_t y = std::min(a.find(' ', x), a.size());
      if (y > x) named.push_back(a.substr(x, y - x));
      x = y + 1;
    }
  }
  std::map<std::string, std::vector<std::string>> given = {{"answer", named}, {"several", {}}, {"role", {}}};
  if (auto listed = g.restated("answersListed", named, {})) given["answer"] = std::move(*listed);
  if (auto several = g.restated("answersSeveral", named, {})) given["several"] = std::move(*several);
  if (!role.empty() && !askedRole.empty() && role != askedRole) given["role"] = {role}, given["asked"] = {askedRole};
  for (const std::string& form : g.stagesOf("filled", words))
    if (auto w = g.restated(form, words, given)) words = std::move(*w);
  if (std::find(words.begin(), words.end(), kGap) != words.end() || std::find(words.begin(), words.end(), kTail) != words.end()) return {};
  return sentenceOf(words);
}
// The question a fact a text states answers, and its gold: the question as the program's "sayWhatIs" says it of the
// fact's subject (a fact of "be", in no role, affirmed: none of any other), the gold its object's words, as the
// capsules name them. Nothing where the program says no question of the fact.
struct Asked {
  std::string question, gold;
};
// Several concepts as one phrase: each as the capsules name it, said as the program's "answersListed" says a list
// ("penicillin, ampicillin and streptomycin"); one alone as it is.
inline std::string listedOf(const std::vector<std::string>& names) {
  std::vector<std::string> words;
  for (const std::string& n : names) {
    if (!words.empty()) words.push_back("_c");
    for (std::size_t x = 0; x < n.size();) {
      const std::size_t y = std::min(n.find(' ', x), n.size());
      if (y > x) words.push_back(n.substr(x, y - x));
      x = y + 1;
    }
  }
  if (auto listed = Grammar::here().restated("answersListed", words, {})) return textOf(*listed);
  return textOf(words);
}
inline std::optional<Asked> askedOf(const Statement& f) {
  if (f.kind != Statement::Fact || f.op.terms.size() != 1 || f.op.terms[0].inner) return std::nullopt;
  const Term& t = f.op.terms[0];
  const auto same = [](const std::string& n) { return n; };
  std::map<std::string, std::vector<std::string>> parts = {{"s", wordsOf(f.subject, same)}, {"v", {t.verb}}};
  if (!t.role.empty()) parts["p"] = {t.role};
  if (t.denied) parts["n"] = {"denied"};
  for (const auto& said : Grammar::here().say("sayWhatIs", parts)) {
    const std::string q = sentenceOf(said, true);
    if (q.empty()) continue;
    std::string gold;
    for (const auto& w : wordsOf(f.object, same)) gold += (gold.empty() ? "" : " ") + w;
    return Asked{q, gold};
  }
  return std::nullopt;
}
// A test's answer said: the program's "sayYes" with the statement as asked where the fact that joins its concepts says
// it so, "sayNo" with the statement turned where the fact says the other polarity. The word alone where the question
// was not read as a sentence.
inline std::string sayTested(const Said& said, bool asAsked) {
  return sentencesSaid(asAsked ? "sayYes" : "sayNo", {{"s", asAsked ? said.words : said.turned}});
}
// The grammar agent's OP_SAY: the answer as a sentence (Saying), from the capsules' facts and the question alone.
inline std::string sayOf(const Saying& s) {
  const auto fact = [](const Statement& f) { return sayFact(f, [](const std::string& n) { return n; }) + "."; };
  switch (s.kind) {
    case Saying::Query: {
      if (s.facts.empty()) return {};
      const Statement& f = s.facts.front();
      const std::string role = f.op.terms.empty() ? std::string() : f.op.terms[0].role;
      if (std::string out = sayFilled(s.said, s.answers, s.askedRole, role); !out.empty()) return out;
      // no statement form: the fact, with the question's own auxiliary where it has one ("sayAsked", then "folded")
      if (!s.aux.empty() && !f.op.terms.empty()) {
        const Term& t = f.op.terms[0];
        const auto words = [](const std::string& n) { return code::Rules::wordsOf(n); };
        std::map<std::string, std::vector<std::string>> parts = {{"s", words(f.subject.name)}, {"x", {s.aux}}, {"n", {}}, {"v", {t.verb}},
                                                                 {"p", {}}, {"o", words(f.object.name)}};
        if (t.denied) parts["n"] = {"denied"};
        if (!t.role.empty()) parts["p"] = {t.role};
        for (auto said : Grammar::here().say("sayAsked", parts)) {
          if (auto w = Grammar::here().restated("folded", said, {})) said = std::move(*w);
          return sentenceOf(said);
        }
      }
      return fact(f);
    }
    case Saying::Test: {
      std::string out = sayTested(s.said, s.asAsked);   // and where it is the word alone, the facts that decide it
      if (!(s.asAsked ? s.said.words : s.said.turned).empty()) return out;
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

// A question in the form of a test ("is columbus day a national holiday", "can stress cause skin rashes"): what the
// program's "testing" reads -- answered yes or no, never by a gap.
inline bool testAsked(std::string_view question) {
  Grammar& g = Grammar::here();
  for (const auto& words : sentencesOf(question))
    if (g.reads("testing", words)) return true;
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
// A question read by its forms (the program's: "named", else "asked"; "tested"), each a statement in its words with
// the gap where the answer stands, read as a sentence: each fact it reads whose subject or object is the gap (or a
// concept the gap modifies: "which architectural building") a read of the question; a test's statement, its first
// fact, a test. `said`: for each read, the words its answer is said in (Said).
inline std::vector<Statement> gapReadsOf(std::string_view question, std::vector<Said>* said = nullptr) {
  std::vector<Statement> out;
  Grammar& g = Grammar::here();
  const auto isGap = [&](const Concept& c) {
    if (g.is(c.name, "gap")) return true;
    for (const auto& m : c.mods)
      if (g.is(m, "gap")) return true;
    return false;
  };
  const auto sentences = sentencesOf(question);
  // each form's statement to read, and the one its answer is said in -- a statement once
  std::vector<std::pair<std::vector<std::string>, std::vector<std::string>>> lists;
  for (const auto& words : sentences) {
    auto forms = g.formed("named", words);
    if (forms.empty()) forms = g.formed("asked", words);
    for (const auto& f : forms) {
      if (f.empty() || f[0].empty()) continue;
      if (std::find_if(lists.begin(), lists.end(), [&](const auto& l) { return l.first == f[0]; }) != lists.end()) continue;
      lists.push_back({f[0], f.size() > 1 && !f[1].empty() ? f[1] : f[0]});
    }
  }
  // a yes / no question: the statement it tests, its first fact; said as asked, and turned
  for (const auto& words : sentences) {
    bool tested = false;
    for (const auto& f : g.formed("tested", words)) {
      if (f.size() < 3 || f[0].empty()) continue;
      for (Statement& st : readSentence(f[0])) {
        if (st.kind != Statement::Fact || st.op.terms.empty() || st.subject.name.empty() || st.object.name.empty()) continue;
        st.kind = Statement::Test;
        written(st);
        out.push_back(std::move(st));
        if (said) said->push_back({f[1], f[2], 0});
        tested = true;
        break;
      }
      if (tested) break;
    }
  }
  for (const auto& [words, as] : lists) {
    for (Statement& st : readSentence(words)) {
      if (st.kind != Statement::Fact || st.op.terms.empty() || st.op.terms[0].inner) continue;
      const bool s = isGap(st.subject), o = isGap(st.object);
      if (s == o) continue;   // the gap on neither side, or both
      Concept& known = s ? st.object : st.subject;
      if (known.name.empty() || g.is(known.name, "gap")) continue;
      // the words after the gap its concept spans: the modifiers nearer its name than the gap, and the name
      std::size_t tail = 0;
      {
        const Concept& c = s ? st.subject : st.object;
        for (std::size_t m = 0; m < c.mods.size(); ++m)
          if (g.is(c.mods[m], "gap")) tail = m + 1;
      }
      st.kind = Statement::Query, st.askSubject = s;
      (s ? st.subject : st.object) = Concept{};
      written(st);
      out.push_back(std::move(st));
      if (said) said->push_back({as, {}, tail});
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
// nothing more: what the program's "defined" reads (one sentence). It asks what the concept is (X be ?), never what
// is it (? be X): "mid be dna" says nothing of what DNA is.
inline bool definitionAsked(std::string_view question) {
  const auto ss = sentencesOf(question);
  return ss.size() == 1 && Grammar::here().reads("defined", ss[0]);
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
  bool nested = false;   // a relative clause inside the question: one question asked inside another (the program's "nested")
  for (const auto& ws : sentencesOf(question)) nested = nested || Grammar::here().reads("nested", ws);
  if (!any || nested) rules = readsOf(question);
  reads.insert(reads.end(), rules.begin(), rules.end());
  // the reads no question of this form asks (the program's "unasked"; "defined" where it asks a definition): a read of
  // the same kind, verb and role as one of those is not the question's
  std::vector<Statement> unasked;
  {
    const auto ss = sentencesOf(question);
    for (const auto& ws : ss)
      for (Statement& st : Grammar::here().read("unasked", ws)) unasked.push_back(std::move(st));
    if (ss.size() == 1)
      for (Statement& st : Grammar::here().read("defined", ss[0])) unasked.push_back(std::move(st));
  }
  const auto isUnasked = [&](const Statement& s) {
    if (s.op.terms.size() != 1 || s.op.terms[0].inner) return false;
    for (const Statement& u : unasked)
      if (u.kind == s.kind && u.askSubject == s.askSubject && u.op.terms.size() == 1 && u.op.terms[0].verb == s.op.terms[0].verb &&
          u.op.terms[0].role == s.op.terms[0].role && u.op.terms[0].denied == s.op.terms[0].denied)
        return true;
    return false;
  };
  for (std::size_t r = 0; r < reads.size(); ++r) {
    const Statement& s = reads[r];
    if (s.op.terms.empty() || s.op.terms[0].inner) continue;
    const Term& t = s.op.terms[0];
    if (isUnasked(s)) continue;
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
