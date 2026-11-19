// synaptic -- the grammar skill, generated from reference grammars of English.
//
//   grammar KITTREDGE_FARLEY.txt ENGLISH_SYN.hpp > include/synaptic/grammar_syn.hpp
//
// Reads G. L. Kittredge and F. E. Farley, "An Advanced English Grammar" (1913; Project Gutenberg #45814, kept on
// svr-net/knowledge's `grammars` branch, the owner's recorded exception) and writes a program of the language
// (synaptic source, `kGrammar`) that the English program runs with (english.hpp):
//
//   * the word classes the book lists, each word "be" its class, as the English program teaches its own: the
//     prepositions (§ 355), the coordinate and subordinate conjunctions (§ 362, § 366);
//   * every verb of the book's list of verbs (Appendix, list I): its principal parts -- past, past participle -- each a
//     form of its verb ("throve form thrive"), so a sentence that says one is written in its verb. Of a verb the English
//     program teaches, the parts are classed as its own are ("swum be verb"); of one it does not, they are forms only,
//     with no class, so the base and its parts stay words a noun phrase may be made of ("light", "wound"). The present's
//     "-s" and "-ing" forms are not made: as often nouns ("rings", "building"), they would head no noun phrase;
//   * the building blocks the book's syntax describes, as rules of the language (below, `kBlocks`), each citing its
//     section: the passive voice, the compound predicate, the relative clause (of the subject, and of the predicate's
//     noun).
//
// What is written is word classes, verb forms and rules: no sentence of the book, nothing from which it could be read
// back. A word the English program already teaches a class of (ENGLISH_SYN.hpp) is left as it teaches it -- a word has
// one class -- and a form it already gives, as it gives it. The output depends only on the two files: the same bytes
// every run.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::vector<std::string> linesOf(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("grammar: cannot read " + path);
  std::vector<std::string> out;
  for (std::string l; std::getline(in, l);) {
    if (!l.empty() && l.back() == '\r') l.pop_back();
    out.push_back(l);
  }
  return out;
}
bool word(const std::string& w) {
  return !w.empty() && std::all_of(w.begin(), w.end(), [](unsigned char c) { return std::islower(c); });
}
std::string trim(std::string s) {
  const auto a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
// A cell of the book's text: italics (_x_), marks (*), footnotes ([52]) and what is in brackets taken out; its
// comma-separated words, each one word of lower case letters (a phrase -- "according to" -- is no one word).
std::vector<std::string> wordsIn(std::string cell) {
  cell = std::regex_replace(cell, std::regex("\\[[0-9]+\\]"), "");
  cell = std::regex_replace(cell, std::regex("\\([^)]*\\)?"), "");
  cell.erase(std::remove_if(cell.begin(), cell.end(), [](char c) { return c == '_' || c == '*' || c == '+'; }), cell.end());
  std::vector<std::string> out;
  std::stringstream ss(cell);
  for (std::string part; std::getline(ss, part, ',');)
    if (const std::string w = trim(part); word(w)) out.push_back(w);
  return out;
}
// The list after the line that holds `anchor` (a section's number, "+355.+"): its indented lines up to the first blank
// line after them.
std::vector<std::string> listAfter(const std::vector<std::string>& L, const std::string& anchor) {
  std::size_t i = 0;
  while (i < L.size() && L[i].find(anchor) == std::string::npos) ++i;
  if (i == L.size()) throw std::runtime_error("grammar: no section " + anchor);
  while (i < L.size() && !(L[i].rfind("  ", 0) == 0 && L[i].size() > 2 && std::islower(static_cast<unsigned char>(L[i][2])))) ++i;
  std::vector<std::string> out;
  for (; i < L.size() && !trim(L[i]).empty(); ++i)
    for (const std::string& w : wordsIn(L[i])) out.push_back(w);
  return out;
}

struct Verb {
  std::string base;
  std::vector<std::string> past, participle;
};
// The book's list of verbs (Appendix, list I): three columns, a cell carried on to the next line where it is long.
std::vector<Verb> verbsOf(const std::vector<std::string>& L) {
  std::size_t i = 0;
  while (i < L.size() && L[i].find("LISTS OF VERBS") == std::string::npos) ++i;
  while (i < L.size() && L[i].find("PRESENT TENSE") == std::string::npos) ++i;
  if (i == L.size()) throw std::runtime_error("grammar: no list of verbs");
  const std::string& head = L[i];
  const std::size_t pastAt = head.find("PAST TENSE"), partAt = head.find("PAST PARTICIPLE");
  std::vector<Verb> out;
  for (++i; i < L.size(); ++i) {
    const std::string& l = L[i];
    // the table has no blank line inside it: the first after its rows ends it (notes on archaic forms follow)
    if (trim(l).empty()) {
      if (out.empty()) continue;
      break;
    }
    const auto cell = [&](std::size_t from, std::size_t to) { return from < l.size() ? l.substr(from, to == std::string::npos ? std::string::npos : to - from) : std::string(); };
    const bool carried = l.find_first_not_of(' ') >= pastAt - 2;   // a cell carried on from the line before
    if (carried) {
      if (out.empty()) continue;
      for (const auto& w : wordsIn(cell(pastAt - 2, partAt - 2))) out.back().past.push_back(w);
      for (const auto& w : wordsIn(cell(partAt - 2, std::string::npos))) out.back().participle.push_back(w);
      continue;
    }
    const std::vector<std::string> present = wordsIn(cell(0, pastAt - 2));
    Verb v;
    if (present.empty() || present[0] == "am") continue;   // "am (subjunctive, be)": the copula the program teaches itself
    v.base = present[0];
    v.past = wordsIn(cell(pastAt - 2, partAt - 2)), v.participle = wordsIn(cell(partAt - 2, std::string::npos));
    if (v.past.empty() && v.participle.empty()) continue;   // "bless (see p. 298)": its forms given elsewhere, not as a list
    out.push_back(std::move(v));
  }
  return out;
}

// The syntax the book describes, as building blocks of the language: rules any program may name, the English program's
// among them. Each reads a construction the book's sections define and writes what it says as facts (an action quoting
// the writes) or the read it asks.
constexpr const char* kBlocks = R"SYN(
# ---- building blocks: the constructions of Kittredge and Farley, "An Advanced English Grammar" (1913)

# The passive voice (§ 270-273): the subject receives the act, the agent said with "by" -- what the agent does to the
# subject. "Sugar is made by plants": plants make sugar (and, as before, sugar make@by plants: a read asked either way
# finds it).
rule passive =
  | c:copula a:adverb* v:verbal "by" o:np ps:pp* -> fun s -> [<@ o v s @>; <@ s v@by o @>; map (fun f -> f s v) ps]
  | a:auxiliary+ c:copula a2:adverb* v:verbal "by" o:np ps:pp* -> fun s -> [<@ o v s @>; <@ s v@by o @>; map (fun f -> f s v) ps]

# The compound predicate (§ 42): two verbs of one subject joined by "and", sharing the object. "Leaves absorb and store
# water": leaves absorb water; leaves store water.
rule predicates =
  | a:auxiliary* x:adverb* v:verbal "and" w:verbal o:np ps:pp* -> fun s -> [<@ s v o @>; <@ s w o @>; map (fun f -> f s v) ps]

# The relative pronouns (§ 143): who, which, that, as they bring in a relative clause.
rule relative =
  | "who" -> "who"
  | "which" -> "which"
  | "that" -> "that"

# The relative clause (§ 143-151): a clause brought in by a relative pronoun says something more of the noun before it
# -- the subject, where the sentence's own predicate follows it ("Plants that grow in shade need little light": plants
# grow in shade; plants need little light), read only as a sentence's first clause;
rule relativeClause =
  | s:np r:relative v1:vp v2:vp -> [v1 s; v2 s]
# -- or the predicate's noun, the relative clause ending the sentence ("Plant hormones are chemical signals that control
# growth": plant hormones are chemical signals; chemical signals control growth).
rule objectRelative =
  | c:copula a:adverb* o:np r:relative w:vp -> fun s -> [<@ s be o @>; w o]
  | a:auxiliary* x:adverb* v:verbal o:np r:relative w:vp -> fun s -> [<@ s v o @>; w o]
)SYN";

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: grammar KITTREDGE_FARLEY.txt ENGLISH_SYN.hpp > include/synaptic/grammar_syn.hpp\n");
    return 2;
  }
  try {
    const std::vector<std::string> book = linesOf(argv[1]);
    // what the English program already teaches: its classed words, and the forms it gives
    std::set<std::string> classed, formed;
    std::map<std::string, std::string> taught;   // each word the English program classes: its class
    {
      std::ifstream in(argv[2]);
      std::stringstream ss;
      ss << in.rdbuf();
      const std::string t = ss.str();
      const std::regex fact("(^|[;\\n])\\s*([a-z']+) (be|form) [a-z']+");
      for (auto it = std::sregex_iterator(t.begin(), t.end(), fact); it != std::sregex_iterator(); ++it)
        if ((*it)[3] == "be") classed.insert((*it)[2]), taught.emplace((*it)[2], (*it)[0].str().substr((*it)[0].str().rfind(' ') + 1));
        else formed.insert((*it)[2]);
    }
    std::map<std::string, std::string> classOf;   // each word the book gives, its class: the first the book gives it
    const auto take = [&](const std::vector<std::string>& ws, const std::string& cls) {
      for (const std::string& w : ws)
        if (!classed.count(w)) classOf.emplace(w, cls);
    };
    take(listAfter(book, "+355.+"), "preposition");
    take(listAfter(book, "+362.+"), "conjunction");
    take(listAfter(book, "+366.+"), "conjunction");
    std::map<std::string, std::set<std::string>> formsOf;   // base -> its forms (never itself)
    std::set<std::string> bases;
    for (const Verb& v : verbsOf(book)) {
      // a verb whose base the English program teaches as something else (an auxiliary, a preposition ...) is left so
      if (const auto t = taught.find(v.base); t != taught.end() && t->second != "base" && t->second != "verb") continue;
      bases.insert(v.base);
      for (const auto* list : {&v.past, &v.participle})
        for (const std::string& f : *list) formsOf[v.base].insert(f);
      // only the book's principal parts: the present's "-s" and "-ing" forms are as often nouns (rings, lights, springs;
      // building), and a classed word heads no noun phrase ("tree rings" read "rings" as a verb). The English program
      // gives the present forms of the verbs it teaches itself.
    }
    std::ostringstream out;
    out << "// synaptic -- the grammar skill: GENERATED by tools/grammar.cpp from G. L. Kittredge and F. E. Farley, \"An Advanced\n"
           "// English Grammar\" (1913) -- do not edit by hand; run the generator again. Word classes, verb forms and the\n"
           "// building blocks of the book's syntax, as a program of the language the English program runs with (english.hpp).\n"
           "// Nothing of the book's text is in it.\n"
           "#pragma once\n\nnamespace synaptic::english {\n\ninline constexpr const char* kGrammar = R\"SYN(\n";
    out << "# ---- word classes the book lists (§ 355 prepositions; § 362, § 366 conjunctions), each word its one class\n";
    std::size_t n = 0;
    for (const auto& [w, cls] : classOf) out << w << " be " << cls << (++n % 6 && n < classOf.size() ? "; " : "\n");
    out << "\n# ---- the book's list of verbs (Appendix, list I): each verb's principal parts as its forms; of a verb the English\n"
           "# program teaches, classed as its own are\n";
    n = 0;
    std::size_t forms = 0, verbs = 0;
    for (const std::string& b : bases) {
      std::vector<std::string> line;
      // a verb the English program teaches (a base): its forms classed as its are ("drew be verb; drew form draw"). One
      // it does not: its principal parts only as forms of it ("throve form thrive"), no class -- the base and its parts
      // stay words a noun phrase may be made of ("light", "wound"), and a part read as a verb is still written as its base
      const bool teaches = taught.count(b) != 0;
      if (!teaches) ++verbs;
      for (const std::string& f : formsOf[b]) {
        if (f == b || classed.count(f) || formed.count(f)) continue;   // the English program's own, as it gives them
        if (teaches) line.push_back(f + " be verb");
        line.push_back(f + " form " + b), ++forms;
        formed.insert(f);
        if (teaches) classed.insert(f);
      }
      if (line.empty()) continue;
      for (std::size_t k = 0; k < line.size(); ++k) out << line[k] << (k + 1 < line.size() ? "; " : "\n");
    }
    out << kBlocks << ")SYN\";\n\n}  // namespace synaptic::english\n";
    std::cout << out.str();
    std::fprintf(stderr, "grammar: %zu words classed, %zu verbs, %zu forms\n", classOf.size(), verbs, forms);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
