// Link grammars (include/conforma/links.hpp): the text of a small dictionary of a small English written here (so that no
// dictionary of anyone else's is needed) and of the words that fill its patterns, read into tables, and what is wrong
// with a text. What is made of the tables, and reading by them, is std:links, a program in Conforma: it is tested in
// tests/native/links.conforma, compiled and in the interpreter.
#include <map>
#include <stdexcept>
#include <string>

#include "conforma/links.hpp"
#include "test_framework.hpp"

using namespace conforma::links;

namespace {

/// The files of the small dictionary, under the language "xx".
std::map<std::string, std::string> small_files() {
  std::map<std::string, std::string> f;
  f["xx/4.0.dict"] = R"lg(% A small grammar of a small English.
#define max-disjunct-cost 5;
#define empty-connector ZZZ;

LEFT-WALL: (Wd+ & {RW+ or Xp+}) or (Wi+ & {RW+ or Xp+}) or [[ZZZ+ & Wd+ & {RW+ or Xp+}]];
RIGHT-WALL: RW-;

<noun>: {@A-} & {D-} & ((Wd- & Ss+) or O- or J-);
<name>: (Wd- & Ss+) or O- or J-;

the a: D+;
/xx/words/words.n: <noun>;
cat.n: <noun> or [A+]colloquial;
ice_cream: <noun>;
big small: A+;
very: EA+;
<adj-very>: {EA-} & A+;
tall: <adj-very>;
sees chases.v: Ss- & {O+} & {@MV+};
says: Ss- & QU+;
runs: (Ss- & {@MV+}) or [Wi-]0.5;
see: Wi- & O+;
in on: MV- & J+;
.: Xp- & RW+;
""": [[ZZZ-]] or QU-;
<NUMBERS>: A+;
<CAPITALIZED-WORDS>: <name>;
<UNKNOWN-WORD>: <noun>;
Paris.p: <name> or XXXENTITY+;
dogs: <noun> or XXXGIVEN+;
Rexes: <name> or XXXENTITY+;
pets: hA- or dA+;

UNLIMITED-CONNECTORS: MV+;
LENGTH-LIMIT-1: ZZZ+ & EA+;
)lg";
  f["xx/words/words.n"] = "dog park\nfish\n";
  f["xx/4.0.affix"] = R"lg(% Punctuation split from words.
"(" """: LPUNC+;
")" "." ":" """: RPUNC+;
's: SUF+;
un: PRE+;
"/[a-z](--)[a-z]/.\1": MPUNC+;
""«»": QUOTES+;
"•": BULLETS+;
)lg";
  f["xx/4.0.regex"] = R"lg(% The classes of words the dictionary does not list.
<NUMBERS>: /^[0-9]+$/
<CAPITALIZED-WORDS>: /^[A-Z][a-z]+$/
<CAPITALIZED-WORDS>: !/^Zz/
)lg";
  f["xx/4.0.dialect"] = R"lg(% Costs of the named brackets.
[default]
casual
[casual]
colloquial: 1.5
)lg";
  f["xx/4.0.knowledge"] = R"lg(; The checks of a whole linkage.
DOMAIN_STARTER_LINKS: Ss MV;
URFL_DOMAIN_STARTER_LINKS: Wi;
URFL_ONLY_DOMAIN_STARTER_LINKS: Wd;
LEFT_DOMAIN_STARTER_LINKS: QU;
DOMAIN_CONTAINS_LINKS: Ss MV;
IGNORE_THESE_LINKS: Xp;
RESTRICTED_LINKS: J;
MUST_FORM_A_CYCLE_LINKS: EA;
STARTING_LINK_TYPE_TABLE: Ss s MV m Wi i Wd d QU q;
CONTAINS_ONE_RULES:
O, Ss Wi, "an object needs a subject or a command",
CONTAINS_NONE_RULES:
Wi, Ss, "a command has no subject",
FORM_A_CYCLE_RULES:
@MUST_FORM_A_CYCLE_LINKS, "a link that must close a cycle"
BOUNDED_RULES:
m, "a link of a modifier's domain reaches past it",
)lg";
  return f;
}

/// What is wrong with the small dictionary with `file` set to `text` ("" when it compiles).
std::string wrong(const std::string& file, const std::string& text) {
  std::map<std::string, std::string> f = small_files();
  f[file] = text;
  try {
    (void)read_grammar(f, "xx");
  } catch (const std::invalid_argument& e) {
    return e.what();
  }
  return "";
}

/// What is wrong with the small dictionary with `line` added to its 4.0.dict.
std::string wrong_entry(const std::string& line) { return wrong("xx/4.0.dict", small_files()["xx/4.0.dict"] + line + "\n"); }

/// What is wrong with a patterns file of these lines, and with a text of words.
std::string wrong_patterns(const std::string& text) { return wrong("xx/4.0.patterns", text); }
std::string wrong_words(const std::string& text) {
  try {
    (void)read_words(text);
  } catch (const std::invalid_argument& e) {
    return e.what();
  }
  return "";
}

}  // namespace

TEST(links, the_same_text_gives_the_same_tables) {
  const std::string d = read_grammar(small_files(), "xx");
  CHECK(read_grammar(small_files(), "xx") == d);
  // The knowledge file's rules, a line each.
  CHECK(d.find("needs O Ss Wi") != std::string::npos);
  CHECK(d.find("bars Wi Ss") != std::string::npos);
  CHECK(d.find("starts Ss MV") != std::string::npos);
  CHECK(d.find("loop EA") != std::string::npos);
  std::map<std::string, std::string> f = small_files();
  f["xx/4.0.dict"] += "extra: A+;\n";
  CHECK(read_grammar(f, "xx") != d);
}

TEST(links, what_formulas_say_alike_is_kept_once) {
  // Two hundred words by the same long formula, written out for each, take little more than their spellings.
  std::string dict;
  for (int i = 0; i < 200; ++i) {
    dict += "w" + std::to_string(i) + ": {@A-} & {D-} & ((Wd- & Ss+) or O- or J-) & {@MV+} & {[A+]0.25 or [EA+]0.5};\n";
  }
  std::map<std::string, std::string> f = small_files();
  const std::size_t before = read_grammar(f, "xx").size();
  f["xx/4.0.dict"] += dict;
  const std::size_t after = read_grammar(f, "xx").size();
  CHECK_MSG(after - before < 200 * 40, after - before << " bytes for 200 words");
}

TEST(links, the_stems_of_a_text_are_read_with_their_lines_and_forms) {
  // The count, then per stem its spelling, its pattern, its line and the forms written out, each with its ending.
  const auto text = [](const char* x) { return std::string(1, static_cast<char>(std::string(x).size())) + x; };
  CHECK_EQ(read_words("noun: dog\n leaf(many: leaves leafs);"),
           std::string(1, 2) + text("dog") + text("noun") + std::string(1, 2) + std::string(1, '\0') + text("leaf") + text("noun") + std::string(1, 4) + std::string(1, 2) +
               text("many") + text("leaves") + text("many") + text("leafs"));
}

TEST(links, what_is_wrong_with_a_dictionary_is_said_with_where) {
  CHECK_EQ(wrong_entry(""), std::string(""));
  CHECK_EQ(wrong_entry("x: A+ & B+ or C+;"), std::string("xx/4.0.dict, line 36: \"and\" and \"or\" at one level of a formula"));
  CHECK_EQ(wrong_entry("x: A+ &"), std::string("xx/4.0.dict, line 37: a formula that ends after an operator"));
  CHECK_EQ(wrong_entry("x: ("), std::string("xx/4.0.dict, line 37: a formula that ends after ("));
  CHECK_EQ(wrong_entry("x: (A+;"), std::string("xx/4.0.dict, line 36: expected ), found ;"));
  CHECK_EQ(wrong_entry("x: (A+)"), std::string("xx/4.0.dict, line 37: a formula that ends after )"));
  CHECK_EQ(wrong_entry("x: [A+]2"), std::string("xx/4.0.dict, line 37: a formula that ends after a cost"));
  CHECK_EQ(wrong_entry("x: [A+]formal;"), std::string("xx/4.0.dict, line 36: the dialect sets no cost for formal"));
  CHECK_EQ(wrong_entry("x: [A+]colloquial"), std::string("xx/4.0.dict, line 37: a formula that ends after a dialect name"));
  CHECK_EQ(wrong_entry("x: ;"), std::string("xx/4.0.dict, line 36: expected a connector or a bracket, found ;"));
  CHECK_EQ(wrong_entry("x: A+"), std::string("xx/4.0.dict, line 37: a formula that ends without ;"));
  CHECK_EQ(wrong_entry("x: A+ B+;"), std::string("xx/4.0.dict, line 36: expected ';', found B+"));
  CHECK_EQ(wrong_entry("#define x;"), std::string("xx/4.0.dict, line 37: #define name value;"));
  CHECK_EQ(wrong_entry("x ;"), std::string("xx/4.0.dict, line 36: expected a word or ':', found ;"));
  CHECK_EQ(wrong_entry("x"), std::string("xx/4.0.dict, line 37: an entry without ':'"));
  CHECK_EQ(wrong_entry("x:"), std::string("xx/4.0.dict, line 37: an entry without a formula"));
  CHECK_EQ(wrong_entry("/xx/words/none: A+;"), std::string("xx/4.0.dict, line 36: no word file xx/words/none"));
  CHECK_EQ(wrong_entry("LENGTH-LIMIT-0: A+;"), std::string("xx/4.0.dict, line 36: a length limit out of range: LENGTH-LIMIT-0"));
  // What is not a connector is a name: "aA+" is no connector (a connector begins with its upper-case part, after "h"
  // or "d").
  CHECK_EQ(wrong_entry("x: aA+;"), std::string("a formula names aA+, which the dictionary does not define"));
  CHECK_EQ(wrong_entry("x: Ab-c+;"), std::string("xx/4.0.dict, line 36: a connector's subscript: Ab-c+"));
  CHECK_EQ(wrong_entry("x: \"unended"), std::string("xx/4.0.dict, line 37: a quoted word that does not end"));
  CHECK_EQ(wrong_entry("<loop>: <loop>;"), std::string("a formula names itself: <loop>"));
  CHECK_EQ(wrong_entry("<one>: A+ & <two>;\n<two>: <one>;"), std::string("a formula names itself: <two>"));
  CHECK_EQ(wrong_entry("x.a: A+;\nx.b: <x>;\n<x>: x;"), std::string("a formula names itself: <x>"));
  CHECK_EQ(wrong_entry("x: <none>;"), std::string("a formula names <none>, which the dictionary does not define"));
  CHECK_EQ(wrong_entry("x: dog.v;"), std::string("a formula names dog.v, which the dictionary does not define"));
  CHECK_EQ(wrong("xx/4.0.dialect", "[default]\nfancy\n"), std::string("xx/4.0.dialect: no section [fancy]"));
  CHECK_EQ(wrong("xx/4.0.dialect", "[default]\nloop\n[loop]\ndefault\n"), std::string("xx/4.0.dialect: the section [default] takes itself in"));
  CHECK_EQ(wrong("xx/4.0.dialect", "[default]\ncolloquial: much\n"), std::string("xx/4.0.dialect: the cost of colloquial is no number"));
  CHECK_EQ(wrong("xx/4.0.affix", "x ;"), std::string("xx/4.0.affix, line 1: expected an affix or ':', found ;"));
  CHECK_EQ(wrong("xx/4.0.affix", "x"), std::string("xx/4.0.affix, line 1: an affix entry without ':'"));
  CHECK_EQ(wrong("xx/4.0.affix", "x: LPUNC+"), std::string("xx/4.0.affix, line 1: expected CLASS+;"));
  CHECK_EQ(wrong("xx/4.0.affix", "\"/x/\": MPUNC+;"), std::string("xx/4.0.affix, line 1: an affix regex has one group and ends /.\\1: /x/"));
  CHECK_EQ(wrong("xx/4.0.affix", "\"/a()/.\\1\": MPUNC+;"), std::string("xx/4.0.affix, line 1: the group of an affix regex is empty: /a()/.\\1"));
  CHECK_EQ(wrong("xx/4.0.affix", "\"/a(x*)b/.\\1\": MPUNC+;"),
           std::string("xx/4.0.affix, line 1: an affix regex is characters and sets of them, one after another: /a(x*)b/.\\1 (more than a set in one place)"));
  CHECK_EQ(wrong("xx/4.0.affix", "\"/(x)/.\\1\": LPUNC+;"), std::string("xx/4.0.affix, line 1: an affix regex is read for MPUNC only: /(x)/.\\1"));
  CHECK_EQ(wrong("xx/4.0.regex", "NUMBERS: /1/\n"), std::string("xx/4.0.regex, line 1: expected <CLASS>:"));
  CHECK_EQ(wrong("xx/4.0.regex", "<NUMBERS> /1/\n"), std::string("xx/4.0.regex, line 1: expected <CLASS>:"));
  CHECK_EQ(wrong("xx/4.0.regex", "<NUMBERS>: 1\n"), std::string("xx/4.0.regex, line 1: expected /pattern/ after <NUMBERS>"));
  CHECK_EQ(wrong("xx/4.0.regex", "<NUMBERS>: /1\n"), std::string("xx/4.0.regex, line 1: a pattern that does not end: <NUMBERS>"));
  CHECK_EQ(wrong("xx/4.0.knowledge", "X: \"unended"), std::string("xx/4.0.knowledge: a quoted message that does not end"));
  CHECK_EQ(wrong("xx/4.0.knowledge", "CONTAINS_ONE_RULES: O, @NONE, \"m\""), std::string("xx/4.0.knowledge: no set NONE"));
  CHECK_EQ(wrong("xx/4.0.knowledge", "STARTING_LINK_TYPE_TABLE: Ss s MV;"), std::string("xx/4.0.knowledge: STARTING_LINK_TYPE_TABLE is pairs of a link and a domain type"));
  CHECK_EQ(wrong("xx/4.0.knowledge", "CONTAINS_ONE_RULES: O, Ss"), std::string("xx/4.0.knowledge: a rule of CONTAINS_ONE_RULES that ends early"));
  CHECK_EQ(wrong("xx/4.0.knowledge", "CONTAINS_ONE_RULES: O, Ss, Wi"), std::string("xx/4.0.knowledge: a rule of CONTAINS_ONE_RULES without its message"));
  CHECK_EQ(wrong("xx/4.0.knowledge", "CONTAINS_ONE_RULES: O D, Ss, \"m\""), std::string("xx/4.0.knowledge: a rule of CONTAINS_ONE_RULES names one link first"));
  CHECK_EQ(wrong("xx/4.0.knowledge", "CONTAINS_NONE_RULES: O D, Ss, \"m\""), std::string("xx/4.0.knowledge: a rule of CONTAINS_NONE_RULES names one link first"));
  CHECK_EQ(wrong_patterns(""), std::string(""));
  CHECK_EQ(wrong_patterns("; "), std::string("xx/4.0.patterns, line 1: expected vowels, ending, pattern or phrases, found ;"));
  CHECK_EQ(wrong_patterns("words: a;"), std::string("xx/4.0.patterns, line 1: expected vowels, ending, pattern or phrases, found words"));
  CHECK_EQ(wrong_patterns("vowels a;"), std::string("xx/4.0.patterns, line 1: expected ':'"));
  CHECK_EQ(wrong_patterns("vowels: a:"), std::string("xx/4.0.patterns, line 1: expected ';', found :"));
  CHECK_EQ(wrong_patterns("ending: >s;"), std::string("xx/4.0.patterns, line 1: expected the name of an ending"));
  CHECK_EQ(wrong_patterns("ending many: >s;\nending many: >s;"), std::string("xx/4.0.patterns, line 2: the ending many a second time"));
  CHECK_EQ(wrong_patterns("ending many: (s;"), std::string("xx/4.0.patterns, line 1: expected a rule LEFT>RIGHT, found ("));
  CHECK_EQ(wrong_patterns("ending many: s;"), std::string("xx/4.0.patterns, line 1: a rule is LEFT>RIGHT, not s"));
  CHECK_EQ(wrong_patterns("pattern noun many .p: A+;"), std::string("xx/4.0.patterns, line 1: no ending many"));
  CHECK_EQ(wrong_patterns("pattern noun - n: A+;"), std::string("xx/4.0.patterns, line 1: a subscript begins with a dot, not n"));
  CHECK_EQ(wrong_patterns("pattern noun - .n:"), std::string("xx/4.0.patterns, line 1: a form without a formula"));
  CHECK_EQ(wrong_patterns("pattern noun - .n: A+:"), std::string("xx/4.0.patterns, line 1: expected ';', found :"));
  CHECK_EQ(wrong_patterns("pattern noun - .n: A+;\npattern noun - .m: A+;"), std::string("xx/4.0.patterns, line 2: the pattern noun has a form by - already"));
  CHECK_EQ(wrong_patterns("phrases noun 2;"), std::string("xx/4.0.patterns, line 1: no pattern noun"));
  CHECK_EQ(wrong_patterns("pattern noun - .n: <none>;"), std::string("a formula names <none>, which the dictionary does not define"));
  const std::string noun = "ending many: >s;\npattern noun - .n: A+;\npattern noun many .p: A+;\n";
  CHECK_EQ(wrong_patterns(noun + "phrases noun 2;"),
           std::string("xx/4.0.patterns, line 4: several words have no ending: the pattern noun has other forms than the stem"));
  CHECK_EQ(wrong_patterns("pattern x - .x: A+;\nphrases x 1;"), std::string("xx/4.0.patterns, line 2: a phrase has 2 to 8 words, not 1"));
  CHECK_EQ(wrong_patterns("pattern x - .x: A+;\nphrases x many;"), std::string("xx/4.0.patterns, line 2: a phrase has 2 to 8 words, not many"));
  CHECK_EQ(wrong_patterns("pattern x - .x: A+;\nphrases x 9;"), std::string("xx/4.0.patterns, line 2: a phrase has 2 to 8 words, not 9"));
  CHECK_EQ(wrong_patterns("pattern x - .x: A+;\nphrases x 2 3;"), std::string("xx/4.0.patterns, line 2: expected ';'"));
  CHECK_EQ(wrong_words(""), std::string(""));
  CHECK_EQ(wrong_words(";"), std::string("words, line 1: expected a pattern, found ;"));
  CHECK_EQ(wrong_words("noun dog;"), std::string("words, line 1: expected ':'"));
  CHECK_EQ(wrong_words("noun: dog"), std::string("words, line 1: expected a stem or ';'"));
  CHECK_EQ(wrong_words("noun: dog\ncat:"), std::string("words, line 2: expected a stem or ';'"));
  CHECK_EQ(wrong_words("noun: dog(;"), std::string("words, line 1: expected an ending after '(' or ';'"));
  CHECK_EQ(wrong_words("noun: dog(many doges);"), std::string("words, line 1: expected ':' and the forms of dog"));
  CHECK_EQ(wrong_words("noun: dog(many: );"), std::string("words, line 1: no form is written for dog"));
  CHECK_EQ(wrong_words("noun: dog(many: doges:"), std::string("words, line 1: expected ')', found :"));
  std::map<std::string, std::string> none = small_files();
  none.erase("xx/4.0.dict");
  CHECK_THROWS(read_grammar(none, "xx"));
  CHECK_THROWS(read_grammar(small_files(), "yy"));
  // A regex this reader cannot read.
  std::string why;
  try {
    std::map<std::string, std::string> f = small_files();
    f["xx/4.0.regex"] = "<NUMBERS>: /[/\n";
    (void)read_grammar(f, "xx");
  } catch (const std::invalid_argument& e) {
    why = e.what();
  }
  CHECK_EQ(why.rfind("the regex of <NUMBERS> is not one this reader reads", 0), std::size_t{0});
  // One class whose patterns alone are too many states, and many classes that are not when they are looked for in several tables.
  CHECK_EQ(wrong("xx/4.0.regex", "<NUMBERS>: /1.{15}$/\n"), std::string("the regexes of <NUMBERS> are too many states for this reader"));
}
