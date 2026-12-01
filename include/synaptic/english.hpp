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

#include <cstring>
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
#include <unordered_map>
#include <utility>
#include <vector>

#include "qecga/agents.hpp"
#include "qecga/grammar.hpp"
#include "synaptic/english_syn.hpp"
#include "synaptic/syntax.hpp"
#include "synaptic/reader.hpp"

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
    // English morphology: a word the program teaches nothing of is a verb where its form is a verb's -- "-ize",
    // "-ised", "-ify" and their forms ("photosynthesize", "neutralizes", "quantified"; not "-ise": "exercise",
    // "noise"), or a past or participle in
    // "-ed" ("correlated", "imposed"; not "-eed": "seed", "speed"); every other untaught word is no verb
    g_.formOf = [](const std::string& w) -> std::vector<std::string> {
      const auto ends = [&](const char* e) { const std::size_t n = std::strlen(e); return w.size() > n + 2 && w.compare(w.size() - n, n, e) == 0; };
      for (const char* e : {"ize", "izes", "ized", "izing", "ised", "ising", "ify", "ifies", "ified", "ifying"})
        if (ends(e)) return {"verb"};
      if (ends("ed") && !ends("eed")) return {"verb"};
      if (ends("ly")) return {"adverb"};   // "genetically", "partially": an adverb, never a noun's head
      return {};
    };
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
// forms name its base. A noun the program teaches as invariant, or ending as no plural does ("-ss", "-us", "-is",
// "-ics"), is itself; "-ies" its "-y"; "-sses", "-shes", "-ches", "-xes", "-zes" without their "-es"; else "-s" off.
inline std::string singular(const std::string& w) {
  const auto ends = [&](const char* e) { const std::size_t n = std::strlen(e); return w.size() > n && w.compare(w.size() - n, n, e) == 0; };
  if (w.size() <= 3 || w.back() != 's' || w.find(' ') != std::string::npos) return w;
  if (Grammar::here().is(w, "invariant")) return w;
  if (ends("ss") || ends("us") || ends("is") || ends("ics") || ends("'s")) return w;
  // the plurals in "-ves" of a singular in "-f" or "-fe" (a closed set; every other "-ves" is a "-ve" with "-s")
  static const std::map<std::string, std::string> kVes = {
      {"lives", "life"}, {"wives", "wife"}, {"knives", "knife"}, {"leaves", "leaf"}, {"wolves", "wolf"},
      {"halves", "half"}, {"shelves", "shelf"}, {"selves", "self"}, {"calves", "calf"}, {"loaves", "loaf"},
      {"thieves", "thief"}, {"elves", "elf"}, {"sheaves", "sheaf"}, {"scarves", "scarf"}, {"hooves", "hoof"},
      // the plurals in "-uses" of a singular in "-us" (a closed set; "causes", "houses", "uses" are "-use" with "-s")
      {"viruses", "virus"}, {"buses", "bus"}, {"bonuses", "bonus"}, {"campuses", "campus"}, {"statuses", "status"},
      {"censuses", "census"}, {"fetuses", "fetus"}, {"geniuses", "genius"}, {"octopuses", "octopus"},
      {"sinuses", "sinus"}, {"surpluses", "surplus"}, {"apparatuses", "apparatus"}, {"prospectuses", "prospectus"},
      {"choruses", "chorus"}, {"citruses", "citrus"}, {"walruses", "walrus"}, {"cactuses", "cactus"}};
  if (const auto it = kVes.find(w); it != kVes.end()) return it->second;
  if (ends("ies") && w.size() > 4) return w.substr(0, w.size() - 3) + "y";
  if (ends("sses") || ends("shes") || ends("ches") || ends("xes") || ends("zes")) return w.substr(0, w.size() - 2);
  return w.substr(0, w.size() - 1);
}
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

// ---- the reading program (synaptic/reader.hpp): one pass of each step over a sentence's words, no rule search
namespace reading {

inline Cls classOf(const std::string& word) {
  Grammar& g = Grammar::here();
  const std::string w = lower(word);
  if (w == "_c") return Cls::Comma;
  if (w == "and") return Cls::And;
  if (w == "or") return Cls::Or;
  if (w == "that") return Cls::That;
  if (w == "which" || w == "who") return Cls::Which;
  if (w == "to") return Cls::To;
  if (!w.empty() && std::isdigit(static_cast<unsigned char>(w[0]))) return Cls::Number;
  if (g.is(w, "denial")) return Cls::Denial;
  if (g.is(w, "copula")) return Cls::Copula;
  if (g.is(w, "auxiliary")) return Cls::Auxiliary;
  if (g.is(w, "determiner")) return Cls::Determiner;
  if (g.is(w, "possessive")) return Cls::Possessive;
  if (g.is(w, "preposition")) return Cls::Preposition;
  if (g.is(w, "particle")) return Cls::Particle;
  if (g.is(w, "pronoun") || g.is(w, "existential")) return Cls::Pronoun;
  if (g.is(w, "wh") || g.is(w, "whereabout") || g.is(w, "meaning")) return Cls::Wh;
  if (g.is(w, "conjunction")) return Cls::Other;
  if (g.is(w, "adverb")) return Cls::Adverb;
  if (g.is(w, "verb") || g.is(w, "base")) return Cls::Verb;
  return Cls::Word;
}

// A noun phrase from position i: determiners, then modifiers and a head (words, numbers; a verb's form only after a
// determiner or a preposition and before a word: "most living things", "of moving particles"; adverbs passed over).
inline bool hasVerb(const std::vector<Cls>& c) {
  for (Cls x : c)
    if (x == Cls::Verb || x == Cls::Copula || x == Cls::Auxiliary) return true;
  return false;
}
inline bool nounAt(const std::vector<std::string>& w, const std::vector<Cls>& c, std::size_t& i, bool afterPrep, Concept* out) {
  const bool verbless = !hasVerb(c);   // a sentence with no verb it knows: the word before a determiner is its verb
  std::size_t j = i;
  bool det = afterPrep;
  while (j < w.size() && (c[j] == Cls::Determiner || c[j] == Cls::Possessive)) ++j, det = true;
  std::vector<std::string> parts;
  static const std::set<std::string> naming = {"called", "named", "termed"};
  for (; j < w.size(); ++j) {
    // "tissues called tendons": the phrase ends at the noun the name names (the chunker reads the name)
    if (!parts.empty() && naming.count(lower(w[j]))) break;
    // a number is a head ("8 ounces": ounces, 8 its modifier; "Equation 3.30": the phrase ends at the number)
    if (c[j] == Cls::Number && !parts.empty()) { parts.push_back(w[j]); ++j; break; }
    // a word a determiner or possessive follows, after a noun, is the verb between them ("scientists base their
    // measurements", "Corvane borders the Silver Sea")
    if (verbless && c[j] == Cls::Word && !parts.empty() && j + 1 < w.size() && (c[j + 1] == Cls::Determiner || c[j + 1] == Cls::Possessive)) break;
    // the same word again (a heading run into its sentence: "Gametogenesis ... Gametogenesis, the production")
    if (c[j] == Cls::Word && !parts.empty() && lower(parts.back()) == lower(w[j])) continue;
    if (c[j] == Cls::Determiner && parts.size() == 1 && lower(parts[0]) == "qgap") continue;   // "what other thing"
    if (c[j] == Cls::Word || c[j] == Cls::Number) parts.push_back(w[j]);
    else if (c[j] == Cls::Adverb && j + 1 < w.size() && (c[j + 1] == Cls::Word || c[j + 1] == Cls::Adverb)) continue;
    else if (c[j] == Cls::Verb && (det || !parts.empty()) && j + 1 < w.size() && c[j + 1] == Cls::Word && parts.empty())
      parts.push_back(w[j]);
    // after a preposition, a verb's form where no word of the phrase follows it -- the sentence ends, or a comma, "and",
    // "or", a copula or another preposition does -- is a noun: "problems with sleep and energy was", "a solution to
    // climate change." (a verb there would have nothing to say)
    else if (c[j] == Cls::Verb && afterPrep && !verbless) {
      const auto cap = [](const std::string& x) { return !x.empty() && std::isupper(static_cast<unsigned char>(x[0])); };
      const bool end = j + 1 == w.size() || c[j + 1] == Cls::Comma;
      const bool alone = parts.empty() && (end || c[j + 1] == Cls::And || c[j + 1] == Cls::Or || c[j + 1] == Cls::Copula ||
                                           c[j + 1] == Cls::Preposition);
      // after a word of the phrase, only where nothing could follow a verb (the end, a comma) or a name goes on ("the
      // Chicago Bears in"): "of a base depends on" keeps its verb
      const bool after = !parts.empty() && (end || (cap(w[j]) && cap(parts.back())));
      if (!alone && !after) break;
      parts.push_back(w[j]), ++j;
      break;
    }
    else break;
  }
  if (parts.empty()) return false;
  out->name = parts.back();
  out->mods.clear();
  for (std::size_t k = parts.size() - 1; k-- > 0;) out->mods.push_back(parts[k]);
  i = j;
  return true;
}

// Pass 2: the sentence as chunks.
inline std::vector<Chunk> chunk(const std::vector<std::string>& w, const std::vector<Cls>& c) {
  std::vector<Chunk> out;
  for (std::size_t i = 0; i < w.size();) {
    Chunk k;
    Concept np;
    // a subordinate clause, after what it qualifies ("form when nitrogen and oxygen combine", "arises due to crossing
    // over"): its word the role it opens ("due to", "because of": "due", "because")
    if (i > 0 && !out.empty()) {
      const std::string l = lower(w[i]), n = i + 1 < w.size() ? lower(w[i + 1]) : "";
      static const std::set<std::string> subs = {"when", "whenever", "while", "because", "if", "unless"};
      // "due to", "because of": a role whose objects are the noun (or list) after it ("arises due to crossing over")
      if ((l == "due" && n == "to") || (l == "because" && n == "of")) {
        std::size_t j = i + 2;
        if (j < w.size() && nounAt(w, c, j, true, &np)) {
          k.kind = Chunk::Prep, k.pp.prep = l, k.pp.objs = {np};
          out.push_back(k), i = j;
          continue;
        }
      }
      if (subs.count(l)) {
        k.kind = Chunk::Sub, k.pp.prep = l;
        out.push_back(k), ++i;
        continue;
      }
    }
    // a noun phrase, then "called" / "named" / "termed" and a name ("tough connective tissues called tendons"): the name
    // stands for the phrase, and is what it names
    const auto named = [&](std::size_t& j, Concept& x) {
      if (j + 1 >= w.size()) return;
      const std::string l = lower(w[j]);
      if (l != "called" && l != "named" && l != "termed") return;
      std::size_t m = j + 1;
      Concept name;
      if (!nounAt(w, c, m, true, &name)) return;
      k.names.push_back({name, x});
      x = name, j = m;
    };
    if (c[i] == Cls::Preposition) {
      std::size_t j = i + 1;
      if (j < w.size() && nounAt(w, c, j, true, &np)) {
        named(j, np);
        k.kind = Chunk::Prep, k.pp.prep = lower(w[i]), k.pp.objs = {np};
        out.push_back(k), i = j;
        continue;
      }
      ++i;
      continue;
    }
    if (c[i] == Cls::To) {   // "to" a verb (a purpose) or "to" a noun (a role)
      std::size_t j = i + 1;
      if (j < w.size() && nounAt(w, c, j, true, &np) && !(i + 1 < w.size() && c[i + 1] == Cls::Verb)) {
        k.kind = Chunk::Prep, k.pp.prep = "to", k.pp.objs = {np};
        out.push_back(k), i = j;
        continue;
      }
      k.kind = Chunk::To, out.push_back(k), ++i;
      continue;
    }
    if (c[i] == Cls::Auxiliary || c[i] == Cls::Copula || c[i] == Cls::Verb || c[i] == Cls::Denial ||
        (c[i] == Cls::Adverb && i + 1 < w.size() && (c[i + 1] == Cls::Verb || c[i + 1] == Cls::Auxiliary || c[i + 1] == Cls::Copula || c[i + 1] == Cls::Denial))) {
      // a verb group: auxiliaries, adverbs, a denial, a copula and / or a verb, a particle
      std::size_t j = i;
      std::string aux, verb;
      bool copula = false, denied = false;
      for (; j < w.size(); ++j) {
        if (c[j] == Cls::Auxiliary) aux = lower(w[j]);
        else if (c[j] == Cls::Adverb) continue;
        else if (c[j] == Cls::Denial) denied = true;
        else if (c[j] == Cls::Copula) copula = true;
        else break;
      }
      if (j < w.size() && c[j] == Cls::Verb) verb = w[j++];
      while (j < w.size() && c[j] == Cls::Particle) ++j;   // "break down": the particle is the verb's
      // an adverb after the verb, before a preposition ("are found mainly in the skin"): the verb's, its role kept
      if (!verb.empty())
        while (j + 1 < w.size() && c[j] == Cls::Adverb && c[j + 1] == Cls::Preposition) ++j;
      if (verb.empty() && !copula) {
        if (aux == "have" || aux == "has" || aux == "had") verb = aux;   // "birds have feathers": have as a verb
        else { ++i; continue; }
      }
      k.kind = Chunk::Verb, k.vg.verb = verb.empty() ? "be" : verb, k.vg.copula = copula && verb.empty();
      k.vg.passive = copula && !verb.empty(), k.vg.denied = denied;
      out.push_back(k), i = j;
      continue;
    }
    if (!hasVerb(c) && c[i] == Cls::Word && !out.empty() && out.back().kind == Chunk::Noun && i + 1 < w.size() &&
        (c[i + 1] == Cls::Determiner || c[i + 1] == Cls::Possessive)) {
      k.kind = Chunk::Verb, k.vg.verb = w[i];   // a verb the grammar does not teach, placed by what is around it
      out.push_back(k), ++i;
      continue;
    }
    if (nounAt(w, c, i, false, &np)) {
      named(i, np);
      k.kind = Chunk::Noun, k.nps = {np};
      out.push_back(k);
      continue;
    }
    k.kind = c[i] == Cls::Comma ? Chunk::Comma : c[i] == Cls::And ? Chunk::And : c[i] == Cls::Or ? Chunk::Or
             : c[i] == Cls::That ? Chunk::That : c[i] == Cls::Which ? Chunk::Which : Chunk::Other;
    out.push_back(k), ++i;
  }
  // lists: a noun, then nouns after commas, the last after "and"/"or" ("tree rings, ice cores, and varves"; "sperm
  // and eggs") -- in a preposition phrase too ("the production of sperm and eggs")
  std::vector<Chunk> merged;
  for (std::size_t i = 0; i < out.size(); ++i) {
    if (out[i].kind != Chunk::Noun && out[i].kind != Chunk::Prep) { merged.push_back(out[i]); continue; }
    std::vector<Concept>& list = out[i].kind == Chunk::Noun ? out[i].nps : out[i].pp.objs;
    std::size_t j = i + 1;
    std::vector<Concept> more;
    bool closed = false;
    while (j < out.size()) {
      std::size_t k = j;
      if (out[k].kind == Chunk::Comma) ++k;
      bool last = false;
      if (k < out.size() && (out[k].kind == Chunk::And || out[k].kind == Chunk::Or)) ++k, last = true;
      if (k >= out.size() || out[k].kind != Chunk::Noun || (k == j)) break;
      if (!last && out[j].kind != Chunk::Comma) break;
      // after a verb, a noun that its own verb follows (past its roles) is the next clause's subject, not a list's item:
      // "... is called spermatogenesis and the production of eggs is called oogenesis"
      bool verbBefore = false;
      for (const Chunk& m : merged) verbBefore = verbBefore || m.kind == Chunk::Verb;
      std::size_t after = k + 1;
      while (after < out.size() && out[after].kind == Chunk::Prep) ++after;
      if (verbBefore && after < out.size() && out[after].kind == Chunk::Verb) break;
      more.insert(more.end(), out[k].nps.begin(), out[k].nps.end());
      j = k + 1;
      if (last) { closed = true; break; }
    }
    if (closed) list.insert(list.end(), more.begin(), more.end()), merged.push_back(out[i]), i = j - 1;
    else merged.push_back(out[i]);
  }
  return merged;
}

inline Statement fact(const Concept& s, const std::string& verb, bool denied, const std::string& role, const Concept& o) {
  Statement st;
  st.kind = Statement::Fact, st.subject = s, st.object = o;
  Term t;
  t.verb = verb, t.denied = denied, t.role = role;
  st.op.terms.push_back(t);
  return st;
}

// Pass 3: each verb group with its subject and what follows it, written as facts.
inline std::vector<Statement> clauses(std::vector<Chunk> k) {
  std::vector<Statement> out;
  for (const Chunk& x : k)   // each name a phrase gave: the name is what it names ("tendons be tissues")
    for (const auto& [name, what] : x.names) out.push_back(fact(name, "be", false, "", what));
  // an aside after a noun ("gametogenesis, the production of sperm and eggs, involves ..."): what the noun is, and the
  // aside's roles; the aside then let go
  for (std::size_t i = 0; i + 3 < k.size(); ++i)
    if (k[i].kind == Chunk::Noun && k[i + 1].kind == Chunk::Comma && k[i + 2].kind == Chunk::Noun) {
      std::size_t j = i + 3;
      std::vector<PP> ps;
      while (j < k.size() && k[j].kind == Chunk::Prep) ps.push_back(k[j].pp), ++j;
      // a list goes on after the second comma ("more energy, protein, fat, and saturated fat"): no aside
      const bool list = j + 1 < k.size() && (k[j + 1].kind == Chunk::Noun || k[j + 1].kind == Chunk::And || k[j + 1].kind == Chunk::Or);
      if (j < k.size() && k[j].kind == Chunk::Comma && !list) {
        for (const Concept& s : k[i].nps)
          for (const Concept& a : k[i + 2].nps) {
            out.push_back(fact(s, "be", false, "", a));
            for (const PP& p : ps)
              for (const Concept& o : p.objs) out.push_back(fact(s, "be", false, p.prep, o)), out.push_back(fact(a, "be", false, p.prep, o));
          }
        k.erase(k.begin() + std::ptrdiff_t(i + 1), k.begin() + std::ptrdiff_t(j + 1));
      }
    }
  const auto said = [&](const std::vector<Concept>& subs, const VG& v, const std::vector<Concept>& objs, const std::vector<PP>& ps) {
    const std::string verb = v.copula ? "be" : v.verb;
    for (const Concept& s : subs) {
      for (const Concept& o : objs) out.push_back(fact(s, verb, v.denied, "", o));
      if (v.denied) continue;
      for (const PP& p : ps)
        for (const Concept& x : p.objs) {
          out.push_back(fact(s, verb, false, p.prep, x));
          if (!v.passive)
            for (const Concept& o : objs) out.push_back(fact(o, verb, false, p.prep, x));
        }
    }
  };
  std::size_t i = 0;
  while (i < k.size()) {
    // the next verb group, and the subject before it (with the subject's own roles: "the products of photosynthesis")
    std::size_t v = i;
    while (v < k.size() && k[v].kind != Chunk::Verb) ++v;
    if (v >= k.size()) break;
    std::size_t s = v;
    std::vector<PP> sp;
    while (s > i && k[s - 1].kind == Chunk::Prep) sp.insert(sp.begin(), k[s - 1].pp), --s;
    if (s == i || k[s - 1].kind != Chunk::Noun) { i = v + 1; continue; }
    const std::vector<Concept> subs = k[s - 1].nps;
    for (const Concept& sub : subs)
      for (const PP& p : sp)
        for (const Concept& x : p.objs) out.push_back(fact(sub, "be", false, p.prep, x));
    // what follows the verb: its objects (none for a passive), then its roles
    std::size_t j = v + 1;
    std::vector<Concept> objs;
    // naming (a clause of type SVOC): a naming verb in the passive says what its subject is -- "the inside of the small
    // intestine is called the lumen", "a copy of an organism is known as a clone": the subject be the name
    if (k[v].vg.passive && !k[v].vg.denied) {
      static const std::set<std::string> naming = {"call", "name", "term", "dub"};
      const std::string b = Grammar::here().base(lower(k[v].vg.verb));
      const bool as = j < k.size() && k[j].kind == Chunk::Prep && k[j].pp.prep == "as" && (naming.count(b) || b == "know");
      if (as || (naming.count(b) && j < k.size() && k[j].kind == Chunk::Noun)) {
        objs = as ? k[j].pp.objs : k[j].nps, ++j;
        k[v].vg.verb = "be", k[v].vg.copula = true, k[v].vg.passive = false;
      }
    }
    // "is able to transmit", "was unable to walk", "is likely to rain": the adjective says how the verb after it holds,
    // not what the subject is -- no "be able"; the verb is the subject's (denied after "unable", "unwilling")
    bool modalDenied = false;
    if (k[v].vg.copula && !k[v].vg.denied && objs.empty() && j + 2 < k.size() && k[j].kind == Chunk::Noun &&
        k[j].nps.size() == 1 && k[j].nps[0].mods.empty() && k[j + 1].kind == Chunk::To && k[j + 2].kind == Chunk::Verb) {
      static const std::set<std::string> modal = {"able", "likely", "sure", "certain", "bound", "willing", "about", "set", "due"};
      static const std::set<std::string> denying = {"unable", "unlikely", "unwilling"};
      const std::string a = lower(k[j].nps[0].name);
      if (modal.count(a) || denying.count(a)) modalDenied = denying.count(a) != 0, ++j;
    }
    if (!k[v].vg.passive && objs.empty() && j < k.size() && k[j].kind == Chunk::Noun) objs = k[j].nps, ++j;
    // "is known as", "is commonly called" ("known", "called" read as adverbs in the verb group): a copula and nothing
    // more, then "as" -- a name too
    if (k[v].vg.copula && !k[v].vg.denied && objs.empty() && j < k.size() && k[j].kind == Chunk::Prep && k[j].pp.prep == "as")
      objs = k[j].pp.objs, ++j;
    std::vector<PP> ps;
    while (j < k.size() && k[j].kind == Chunk::Prep) ps.push_back(k[j].pp), ++j;
    said(subs, k[v].vg, objs, ps);
    // a subordinate clause after the verb last said ("nitrogen oxides form when nitrogen and oxygen combine", "a
    // disease that occurs when the cell cycle is no longer regulated"): a role of that verb, its object each noun the
    // clause opens with (its subject, or a list "due to" names); the clause then read as a clause of its own
    const auto subordinate = [&](const std::vector<Concept>& who, const VG& vg) {
      if (j + 1 >= k.size() || k[j].kind != Chunk::Sub || k[j + 1].kind != Chunk::Noun) return false;
      // its subject a list ("when nitrogen and oxygen combine"): every noun of it, the role's and the clause's
      while (j + 3 < k.size() && k[j + 2].kind == Chunk::And && k[j + 3].kind == Chunk::Noun) {
        for (const Concept& x : k[j + 3].nps) k[j + 1].nps.push_back(x);
        k.erase(k.begin() + std::ptrdiff_t(j + 2), k.begin() + std::ptrdiff_t(j + 4));
      }
      PP role;
      role.prep = k[j].pp.prep, role.objs = k[j + 1].nps;
      if (!vg.denied) said(who, vg, {}, {role});
      ++j;   // the clause's subject: where the next clause begins
      return true;
    };
    bool sub = subordinate(subs, k[v].vg);
    // what more the clause says, of whom
    while (!sub && j < k.size()) {
      // ", which ..." after a role: said of that role's noun ("the process of gametogenesis, which is the production
      // of what")
      if (k[j].kind == Chunk::Comma && j + 2 < k.size() && k[j + 1].kind == Chunk::Which && k[j + 2].kind == Chunk::Verb && !ps.empty()) {
        std::size_t m = j + 3;
        std::vector<Concept> o2;
        if (!k[j + 2].vg.passive && m < k.size() && k[m].kind == Chunk::Noun) o2 = k[m].nps, ++m;
        std::vector<PP> p2;
        while (m < k.size() && k[m].kind == Chunk::Prep) p2.push_back(k[m].pp), ++m;
        said(ps.back().objs, k[j + 2].vg, o2, p2);
        j = m;
        continue;
      }
      const bool rel = k[j].kind == Chunk::That || k[j].kind == Chunk::Which;
      const bool purpose = k[j].kind == Chunk::To;
      const bool second = k[j].kind == Chunk::And;
      if (!(rel || purpose || second) || j + 1 >= k.size() || k[j + 1].kind != Chunk::Verb) break;
      std::size_t m = j + 2;
      std::vector<Concept> o2;
      if (!k[j + 1].vg.passive && m < k.size() && k[m].kind == Chunk::Noun) o2 = k[m].nps, ++m;
      std::vector<PP> p2;
      while (m < k.size() && k[m].kind == Chunk::Prep) p2.push_back(k[m].pp), ++m;
      // a relative clause is said of the object ("the heart pumps blood that carries oxygen"), of the subject after a
      // copula ("enzymes are catalysts that speed up reactions"); a purpose and a second verb of the subject
      const std::vector<Concept>& who = rel && !k[v].vg.copula && !objs.empty() ? objs : subs;
      VG vg2 = k[j + 1].vg;
      if (purpose && modalDenied) vg2.denied = true, modalDenied = false;
      said(who, vg2, o2, p2);
      j = m;
      if (subordinate(who, vg2)) break;
    }
    i = j;
  }
  return out;
}

}  // namespace reading

// A sentence's words read by the program: its facts (and, for a question read with its gap, its reads).
// The grammar agent (qecga/agents.hpp): a synaptic agent that owns the grammar's memory (Grammar::here, words as
// capsules, classes as caps) and reads a sentence by its program -- OP_CLASSIFY (each word's class, a cap test),
// OP_CHUNK, OP_CLAUSE -- the sentence (English, at the edge) its message, what each pass made held by the agent alone
// between its steps. One a thread, as the grammar is.
class GrammarAgent {
 public:
  static GrammarAgent& here() {
    thread_local GrammarAgent a;
    return a;
  }
  std::vector<Statement> read(const std::vector<std::string>& words) {
    words_ = &words, classes_.clear(), chunks_.clear(), facts_.clear();
    qecga::Message m;
    m.receiver = qecga::agentId(qecga::Kind::Grammar, 0);
    runtime_.deliver(program_, {m});
    words_ = nullptr;
    return std::move(facts_);
  }

 private:
  qecga::Store none_;   // the agent's runtime holds no capsules: the grammar's memory is the agent's own
  qecga::Runtime runtime_{none_};
  qecga::Program program_;
  const std::vector<std::string>* words_ = nullptr;
  std::vector<reading::Cls> classes_;
  std::vector<reading::Chunk> chunks_;
  std::vector<Statement> facts_;
  GrammarAgent() {
    program_.code = {{qecga::OP_CLASSIFY, 0, 0}, {qecga::OP_CHUNK, 0, 0}, {qecga::OP_CLAUSE, 0, 0}};
    runtime_.serve(qecga::Kind::Grammar, [this](const qecga::Program& prog, std::uint32_t, std::uint32_t, std::vector<qecga::Message>& in,
                                                std::vector<qecga::Message>& out, std::vector<qecga::Answer>&, qecga::ReasoningTrace&,
                                                std::vector<qecga::InduceRequest>&, std::vector<std::uint32_t>&) {
      for (qecga::Message& m : in) {
        if (m.pc >= prog.code.size()) continue;   // read
        switch (prog.code[m.pc].op) {
          case qecga::OP_CLASSIFY:
            classes_.reserve(words_->size());
            for (const auto& w : *words_) classes_.push_back(reading::classOf(w));
            break;
          case qecga::OP_CHUNK: chunks_ = reading::chunk(*words_, classes_); break;
          case qecga::OP_CLAUSE: facts_ = reading::clauses(std::move(chunks_)); break;
          default: throw std::runtime_error("grammar agent: no such op");
        }
        ++m.pc;
        out.push_back(std::move(m));
      }
    });
  }
};
inline std::vector<Statement> readProgram(const std::vector<std::string>& words) { return GrammarAgent::here().read(words); }
// Whether sentences are read by the program (the default) or by the rule grammar's search (SYNAPTIC_READER=rules).
inline bool byProgram() {
  static const bool on = [] {
    const char* r = std::getenv("SYNAPTIC_READER");
    return !(r && std::string(r) == "rules");
  }();
  return on;
}

// ---- a text's facts

struct Fact {
  Statement fact;               // a write: s v o
  std::string subject, object;  // how the text spells each concept
};
inline std::vector<Fact> factsOf(std::string_view text) {
  std::vector<Fact> out;
  const auto same = [](const Concept& a, const Concept& b) { return a.name == b.name && a.mods == b.mods; };
  Grammar& g = Grammar::here();
  std::vector<bool> colon;
  const auto sentences = sentencesOf(text, &colon);
  std::vector<Statement> before;   // the last sentence's facts
  // a list after a colon, with no verb of its own ("three sites: A, B, and C"; "eight states had never reached the
  // LLWS: Alaska, Colorado, and Kansas"): each item is one of what the clause before counted -- the concept a number
  // modifies there (a cardinal word, or digits), else the last concept it names
  std::size_t si = 0;
  const auto listed = [&](const std::vector<std::string>& words) {
    std::vector<Statement> made;
    std::vector<reading::Cls> c;
    for (const auto& w : words) c.push_back(reading::classOf(w));
    if (reading::hasVerb(c) || before.empty()) return made;
    static const std::set<std::string> cardinal = {"two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
                                                   "eleven", "twelve", "several", "many", "both"};
    const auto counted = [&](const Concept& x) {
      for (const auto& m : x.mods)
        if (cardinal.count(lower(m)) || (!m.empty() && std::isdigit(static_cast<unsigned char>(m[0])))) return true;
      return false;
    };
    const Concept* of = nullptr;
    for (const Statement& st : before)
      for (const Concept* x : {&st.subject, &st.object})
        if (!of && !x->name.empty() && counted(*x)) of = x;
    // else the concept right before the colon ("at selected time points: pre-, mid-, and 2 h postrace"): the last noun
    // the sentence names, at its end -- not whatever its last fact's object was
    Concept last;
    if (!of) {
      const auto& pw = sentences[si - 1];
      std::vector<reading::Cls> pc;
      for (const auto& w : pw) pc.push_back(reading::classOf(w));
      const auto pk = reading::chunk(pw, pc);
      if (pk.empty()) return made;
      if (pk.back().kind == reading::Chunk::Noun && !pk.back().nps.empty()) last = pk.back().nps.back();
      else if (pk.back().kind == reading::Chunk::Prep && !pk.back().pp.objs.empty()) last = pk.back().pp.objs.back();
      else return made;
      of = &last;
    }
    if (of->name.empty()) return made;
    Concept whole = *of;
    std::erase_if(whole.mods, [&](const std::string& m) { return cardinal.count(lower(m)) || (!m.empty() && std::isdigit(static_cast<unsigned char>(m[0]))); });
    for (const reading::Chunk& k : reading::chunk(words, c))
      if (k.kind == reading::Chunk::Noun)
        for (const Concept& item : k.nps) made.push_back(reading::fact(item, "be", false, "", whole));
    return made;
  };
  for (si = 0; si < sentences.size(); ++si) {
    const auto& words = sentences[si];
    std::vector<Statement> read = byProgram() ? readProgram(words) : g.read("sentence", words);
    if (byProgram() && si > 0 && colon[si - 1] && read.empty()) read = listed(words);
    before.clear();
    for (const Statement& st : read)
      if (st.kind == Statement::Fact) before.push_back(st);
    for (Statement& s : read) {
      // a fact of one concept with itself says nothing; two concepts of one head ("single bonds", "sigma bonds") are two
      if (s.kind != Statement::Fact || s.subject.name.empty() || s.object.name.empty() || same(s.subject, s.object)) continue;
      Fact f;
      proper(s.subject), proper(s.object);
      f.subject = s.subject.name, f.object = s.object.name;
      written(s);
      if (same(s.subject, s.object)) continue;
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
    for (Statement& s : g.read(rule, words)) written(s), out.push_back(std::move(s));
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
        for (std::size_t k = 3; k < words.size(); ++k) {
          const std::string next = lower(words.at(k));   // the subject ends where its verb begins
          if (!g.is(next, "verb") && !g.is(next, "base")) continue;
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
  if (byProgram())
    for (auto words : sentencesOf(question)) {
      if (words.size() < 3) continue;
      const std::string w0 = lower(words.front());
      if (!(g.is(w0, "copula") || g.is(w0, "auxiliary"))) continue;
      bool wh = false;
      for (const auto& w : words) wh = wh || g.is(lower(w), "wh");
      if (wh) continue;
      std::vector<reading::Cls> c;
      for (const auto& w : words) c.push_back(reading::classOf(w));
      std::size_t i = 1;
      Concept subj;
      if (!reading::nounAt(words, c, i, false, &subj)) continue;
      std::vector<std::string> v(words.begin() + 1, words.begin() + std::ptrdiff_t(i));
      if (g.is(w0, "copula") || (i < words.size() && !g.is(lower(words.at(i)), "verb") && !g.is(lower(words.at(i)), "base"))) v.push_back(words.front());
      v.insert(v.end(), words.begin() + std::ptrdiff_t(i), words.end());
      for (Statement& st : readProgram(v)) {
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
    for (Statement& st : byProgram() ? readProgram(words) : g.read("sentence", words)) {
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
    if (reading::classOf(ss[0][i]) != reading::Cls::Word || lower(ss[0][i]) == "most") return false;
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
  // the question read as a sentence with a gap -- the sentence program reads more of it than a question rule -- then the
  // question rules' reads, tried in turn
  // the question read as a sentence with its gap, by the reading program; the rule grammar's question forms only where
  // asked for (SYNAPTIC_QUESTIONS=rules)
  std::vector<Statement> reads = gapReadsOf(question), rules;
  static const bool byRules = [] { const char* r = std::getenv("SYNAPTIC_QUESTIONS"); return r && std::string(r) == "rules"; }();
  // the rule grammar's question forms where asked for, or for a question the program reads nothing of (one asked
  // inside another, "what chased the animal that chased the mouse"; a verb the grammar does not teach after "does")
  bool any = false;
  for (const Statement& st : reads) any = any || st.kind == Statement::Query || st.kind == Statement::Test;
  bool nested = false;   // a relative clause inside the question: one question asked inside another
  for (const auto& ws : sentencesOf(question))
    for (std::size_t i = 1; i < ws.size(); ++i) nested = nested || lower(ws[i]) == "that" || (lower(ws[i]) == "which" && i > 1);
  if (byRules || !byProgram() || !any || nested) rules = readsOf(question);
  reads.insert(reads.end(), rules.begin(), rules.end());
  for (const Statement& s : reads) {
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
