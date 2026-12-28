// Conforma - link grammars (include/conforma/links.hpp): a dictionary of words and their connector formulas, compiled
// to bytes.
//
// What is here is what a program cannot write as well in Conforma: the dictionary's files compiled to bytes, a text cut
// into sentences and tokens by the affix file, a word's class by the regex file, a whole linkage checked by the knowledge
// file, and the dictionary given whole to std:links, whose program puts it in a space and reads sentences from that space
// (src/stdlib.cpp, kLinks).
#include "conforma/links.hpp"

#include "byte_scan.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <deque>
#include <iterator>
#include <set>
#include <thread>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <queue>
#include <regex>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace conforma::links {
namespace {

// --- bytes ----------------------------------------------------------------------------------------------------------

struct Writer {
  std::string out;
  void u8(std::uint8_t v) { out.push_back(static_cast<char>(v)); }
  void var(std::uint64_t v) {
    while (v >= 0x80) {
      out.push_back(static_cast<char>((v & 0x7F) | 0x80));
      v >>= 7;
    }
    out.push_back(static_cast<char>(v));
  }
  void f32(float f) {
    std::uint32_t b = 0;
    std::memcpy(&b, &f, 4);
    for (int k = 0; k < 4; ++k) out.push_back(static_cast<char>((b >> (8 * k)) & 0xFF));
  }
  void f64(double d) {
    std::uint64_t b = 0;
    std::memcpy(&b, &d, 8);
    for (int k = 0; k < 8; ++k) out.push_back(static_cast<char>((b >> (8 * k)) & 0xFF));
  }
  void text(std::string_view s) {
    var(s.size());
    out.append(s);
  }
  void integer(std::int64_t v) { var((static_cast<std::uint64_t>(v) << 1) ^ static_cast<std::uint64_t>(v >> 63)); }
};

struct Reader {
  std::string_view in;
  std::size_t at = 0;
  const char* what = "a link grammar";
  [[noreturn]] void bad(const char* why) const {
    throw std::runtime_error(std::string("not ") + what + ": " + why + " at byte " + std::to_string(at));
  }
  void need(std::size_t n) const {
    if (in.size() - at < n) bad("the bytes end");
  }
  std::uint8_t u8() {
    need(1);
    return static_cast<std::uint8_t>(in[at++]);
  }
  std::uint64_t var() {
    std::uint64_t v = 0;
    for (int shift = 0; shift < 64; shift += 7) {
      const std::uint8_t b = u8();
      v |= static_cast<std::uint64_t>(b & 0x7F) << shift;
      if ((b & 0x80) == 0) return v;
    }
    bad("a number too long");
  }
  float f32() {
    need(4);
    std::uint32_t b = 0;
    for (int k = 0; k < 4; ++k) b |= static_cast<std::uint32_t>(static_cast<unsigned char>(in[at + static_cast<std::size_t>(k)])) << (8 * k);
    at += 4;
    float f = 0;
    std::memcpy(&f, &b, 4);
    return f;
  }
  std::size_t count(std::size_t most) {
    const std::uint64_t n = var();
    if (n > most || n > in.size()) bad("a count too large");
    return static_cast<std::size_t>(n);
  }
  std::uint32_t below(std::size_t limit) {
    const std::uint64_t n = var();
    if (n >= limit) bad("a number out of range");
    return static_cast<std::uint32_t>(n);
  }
  std::string_view view() {
    const std::size_t n = count(in.size());
    need(n);
    at += n;
    return in.substr(at - n, n);
  }
  std::string text() { return std::string(view()); }
};

std::uint64_t hash_bytes(std::string_view s) {
  std::uint64_t h = 1469598103934665603ull;
  for (const char c : s) {
    h ^= static_cast<unsigned char>(c);
    h *= 1099511628211ull;
  }
  return h;
}

bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }
bool is_lower(char c) { return c >= 'a' && c <= 'z'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_alpha(char c) { return is_upper(c) || is_lower(c); }

std::string lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (is_upper(c)) c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

// --- the dictionary -------------------------------------------------------------------------------------------------

constexpr std::uint8_t kCon = 0;
constexpr std::uint8_t kAnd = 1;
constexpr std::uint8_t kOr = 2;
constexpr std::uint8_t kRef = 3;  // while compiling only: a macro or word named in a formula, made an kAnd of it after

constexpr std::uint8_t kUnlimited = 255;

/// A connector as the dictionary writes it, without `@` and its direction: "hWl", "Ss*s".
struct Con {
  std::string name;
  std::uint8_t hd = 0;     ///< 'h' (the head end of its link), 'd' (the dependent end) or 0
  std::uint32_t upper = 0;  ///< the number of its upper-case part
  std::string lower;       ///< its subscript: lower-case letters and '*'
  std::uint8_t limit = 0;  ///< the longest link it makes, in words; 0: the default (`short_length`), 255: any
};

struct Node {
  std::uint8_t type = kAnd;
  char dir = 0;          ///< kCon: '+' (links right) or '-' (links left)
  bool multi = false;    ///< kCon: '@', one or more links
  float cost = 0;
  std::uint32_t con = 0;    ///< kCon: its connector; kRef: the name's number in `refs`
  std::uint32_t first = 0;  ///< kAnd, kOr: its operands, kids[first, first + count)
  std::uint32_t count = 0;
};

struct Entry {
  std::string name;  ///< as the dictionary writes it, with its subscript: "dog.n"
  std::uint32_t root = 0;
};

struct Pattern {
  bool negated = false;
  std::string text;
};

/// A class of words by regex ("<CAPITALIZED-WORDS>"): a word is of it when it matches one of its patterns and none of
/// its negated ones.
struct WordClass {
  std::string name;
  std::vector<Pattern> patterns;
};

/// A rule of the dictionary's knowledge file that a sentence must keep: a link like `trigger` needs a link like one of
/// `required` in the same sentence. In a pattern, '#' stands for any letter and a missing letter for '*'.
struct Rule {
  std::string trigger;
  std::vector<std::string> required;
};

/// What a link name is to the checks of a whole linkage: for each rule, whether the name is the rule's link and whether it
/// is one of the links the rule names; whether it is of each set of links of the knowledge file; and the type of the
/// domain it starts. Worked out once for each name a sentence's linkages have.
struct LabelFacts {
  std::vector<bool> trigger, required, bar_trigger, bar_required, cycle;
  bool ignored = false, starter = false, contained = false, urfl = false, urfl_only = false, left = false, restricted = false;
  char type = 0;
};

/// The word classes from number `first` up to number `last`, their patterns looked for in one pass over a word: `of`
/// gives, for each set of patterns found, the first of those classes the word is of (-1: none).
struct ClassScan {
  ByteScan scan;
  std::vector<std::int32_t> of;
};

/// Finds a word by its spelling wherever it stands, without a copy of it.
struct SpellingHash {
  using is_transparent = void;
  std::size_t operator()(std::string_view s) const { return std::hash<std::string_view>{}(s); }
};

/// A way a form is made of its stem ("?Cy>ies"): where the stem ends in `left` after what `before` asks for ('C' a letter that is no
/// vowel, '?' any letter; `whole`: and nothing before that), `right` takes the place of `left`.
struct EndingRule {
  std::string text;
  std::string before, left, right;
  bool whole = false;
};

/// An ending: the first of its rules that fits a stem makes the form.
struct Ending {
  std::string name;
  std::vector<EndingRule> rules;
};

/// A form the stems of a pattern have: by which ending (-1: the stem itself), what its entry adds to its spelling (".n"), and
/// its formula.
struct FormOf {
  std::int32_t ending = -1;
  std::string subscript;
  std::uint32_t root = 0;
};

/// The placeholder a stem fills: its forms, and for a stem of several words ("at home") the formula of the last of them, by how
/// many there are: `last[0]` for two.
struct StemPattern {
  std::string name;
  std::vector<FormOf> forms;
  std::vector<std::uint32_t> last;
};

/// A stem as it is written for a grammar: in one of its patterns, with the forms no ending of the pattern makes.
struct StemUse {
  std::uint32_t pattern = 0;
  std::vector<std::pair<std::uint32_t, std::string>> other;  ///< the number of the form in the pattern, and the word
};

/// A stem of several words, in its pattern.
struct Phrase {
  std::string stem;  ///< "at_home"
  std::vector<std::string> words;
  std::uint32_t pattern = 0;
};

/// The words a grammar is given beside it (links_words): stems, each with the patterns it is of. The grammar holds none. They are
/// read where they lie in the bytes they came in, so that giving a grammar a hundred thousand of them takes a few milliseconds.
struct GivenWords {
  struct Stem {
    std::string_view word;
    std::uint32_t first = 0, count = 0;  ///< of `uses`: the patterns it is of
  };
  struct Use {
    std::uint32_t pattern = 0;
    std::uint32_t first = 0, count = 0;  ///< of `forms`: those written out for the stem in the pattern
  };
  struct Form {
    std::string_view word, stem;
    std::uint32_t pattern = 0;
    std::uint32_t form = 0;  ///< its number in the pattern
  };

  std::uint64_t digest = 0;
  std::string bytes;
  std::vector<Stem> stems;  // in the order of their spelling
  std::vector<Use> uses;
  std::vector<Form> forms;              // in the order of their stems
  std::vector<std::uint32_t> by_word;   // the numbers of `forms`, by their words, those of one word in that order
  std::vector<std::uint32_t> table;     // where a stem is in `stems`, plus 1, at the place its spelling gives or the next free one; 0 free
  std::unordered_map<std::string, std::vector<Phrase>, SpellingHash, std::equal_to<>> phrases;  // by their first words

  const Stem* find(std::string_view word) const {
    if (table.empty()) return nullptr;
    for (std::size_t at = SpellingHash{}(word) & (table.size() - 1); table[at] != 0; at = (at + 1) & (table.size() - 1)) {
      if (stems[table[at] - 1].word == word) return &stems[table[at] - 1];
    }
    return nullptr;
  }
  /// Whether a form of a stem in a pattern is written out, so that its ending makes none.
  bool writes(const Use& u, std::uint32_t form) const {
    for (std::uint32_t i = u.first; i < u.first + u.count; ++i) {
      if (forms[i].form == form) return true;
    }
    return false;
  }
};

/// A reading of a word as written: its entry, its definition's number, its stem, and the number of the ending (-1: none).
struct Look {
  std::string entry;
  std::uint32_t def = 0;
  std::string stem;
  std::int32_t ending = -1;
};

/// Punctuation split from the middle of a word: a string, or (group >= 0) a regex whose capture group is the punctuation.
struct Splitter {
  std::string text;
  int group = -1;
};

}  // namespace

struct GrammarParts {
  std::vector<std::string> uppers;
  std::vector<Con> cons;
  std::vector<Node> nodes;
  std::vector<std::uint32_t> kids;
  std::vector<Entry> entries;
  std::unordered_map<std::string, std::vector<std::uint32_t>, SpellingHash, std::equal_to<>> words;
  // The patterns file (read_patterns): the letters that are vowels, the endings, and what forms a stem has.
  std::string vowels;
  std::vector<Ending> endings;
  std::vector<StemPattern> patterns;
  // What the words of a stem of several words link to one another by: the first of them, and each between the first and the last.
  std::vector<std::uint32_t> phrase;
  std::vector<WordClass> classes;
  std::vector<std::string> lpunc, rpunc, suffixes, prefixes;
  std::vector<Splitter> mpunc;
  // The affix file's quotation marks and bullets, one character each: a capitalized word after one may be capitalized
  // by convention (and so is read as its lower-case word too).
  std::vector<std::string> quotes, bullets;
  // The knowledge file (read_knowledge): the rules that a link needs another, the rules that it
  // bars others, the links that must lie on a cycle, the domains, and the domain types that must be bounded.
  std::vector<Rule> rules, bars;
  std::vector<std::vector<std::string>> cycles;
  std::vector<std::string> starters, urfl_starters, urfl_only_starters, left_starters, contained, ignored, restricted;
  std::vector<std::pair<std::string, char>> domain_types;
  std::string bounded;
  float max_cost = 10.0F;
  // The dictionary's empty connector ("#define empty-connector ZZZ;"): the word before a word that can link left by it
  // may link to that word by it, at no cost. English uses it for quotation marks that stand anywhere.
  std::string empty_connector;
  std::uint32_t empty_con = 0;   // its connector's number, `cons.size()` when the dictionary has none
  int short_length = 16;

  // Made when loaded.
  std::size_t stride = 0;              // 64-bit words per row of `matches`
  std::vector<std::uint64_t> matches;  // bit b of row a: connectors a and b join
  std::vector<ClassScan> class_scans;  // of the classes in their order, as many together as keep the tables small
  std::vector<std::regex> mpunc_patterns;
  ByteScan mpunc_scan;                     // says which of `mpunc_patterns` a word has before one is looked for
  std::vector<std::size_t> mpunc_numbers;  // per pattern of it, its number in `mpunc`
  // The definitions: the formulas the entries and the forms of the patterns have, each once, in the order the first of them has it.
  std::vector<std::uint32_t> definitions;
  std::unordered_map<std::uint32_t, std::uint32_t> definition_of;  // a formula's number, its definition's
  // Per definition: whether it can link left by the empty connector, has the dictionary's marker of a common noun or adjective that
  // may name something when capitalized (<marker-common-entity>, the connector XXXGIVEN), or of a name (<marker-entity>, XXXENTITY).
  std::vector<bool> empty_left, common_entity, entity;

  // The words given to the grammar once it is loaded (install_words): put here once, with a compare-exchange, and never taken away.
  mutable std::atomic<const GivenWords*> given{nullptr};
  std::uint64_t digest = 0;  // of the grammar's bytes: the words are compiled for them alone

  // Names this grammar apart from every other made while the program runs, for what a thread keeps of it.
  const std::uint64_t serial = next_serial();
  static std::uint64_t next_serial() {
    static std::atomic<std::uint64_t> made{0};
    return made.fetch_add(1, std::memory_order_relaxed) + 1;
  }
  GrammarParts() = default;
  ~GrammarParts() { delete given.load(std::memory_order_acquire); }
  GrammarParts(const GrammarParts&) = delete;
  GrammarParts& operator=(const GrammarParts&) = delete;

  bool join(std::uint32_t a, std::uint32_t b) const { return (matches[a * stride + b / 64] >> (b % 64)) & 1U; }
  int reach(std::uint32_t c) const {
    const std::uint8_t l = cons[c].limit;
    return l == 0 ? short_length : l;
  }
  const std::vector<std::uint32_t>* find(std::string_view w) const {
    const auto it = words.find(w);
    return it == words.end() ? nullptr : &it->second;
  }
  /// What an ending makes of a stem; "" where none of its rules fits.
  std::string form_by(const Ending& e, std::string_view stem) const;
  /// Calls `say` with the stem, the pattern and the number of the form in it for each way `w` is a form of a stem: as a stem itself,
  /// as a form written out, and by each ending; stops where it returns true, and returns whether it did.
  bool each_form(std::string_view w, const std::function<bool(std::string_view, std::uint32_t, std::uint32_t)>& say) const;
  /// Whether the dictionary has a word as written: as a word of its own or as a form of a stem.
  bool has_word(std::string_view w) const {
    return find(w) != nullptr || each_form(w, [](std::string_view, std::uint32_t, std::uint32_t) { return true; });
  }
  /// The readings of a word as written, in the order of the dictionary.
  std::vector<Look> look_up(std::string_view w) const;
  /// The class a word not in the dictionary is of, as its number: the first of those with entries that has one of its
  /// patterns in the word and none of its negated ones; -1 when there is none.
  std::int32_t word_class(std::string_view w) const {
    for (const ClassScan& c : class_scans) {
      if (const std::int32_t i = c.of[c.scan.scan(w)]; i >= 0) return i;
    }
    return -1;
  }
  void scan_classes(std::size_t first, std::size_t last);
  /// What a link name is to the checks of the knowledge file.
  LabelFacts facts_of(const std::string& label) const;
  /// Whether a linkage passes the checks of the knowledge file: its links' ends, and what each link's name is to them.
  bool acceptable(const std::vector<std::pair<int, int>>& ends, const std::vector<const LabelFacts*>& labels, int words) const;
  void prepare();
};

namespace {

/// Whether two connectors join: their upper-case parts are the same, their subscripts agree letter by letter where both
/// have one (a '*' agrees with any), and they are not both heads or both dependents.
bool connectors_join(const Con& a, const Con& b) {
  if (a.hd != 0 && b.hd != 0 && a.hd == b.hd) return false;
  if (a.upper != b.upper) return false;
  const std::size_t n = std::min(a.lower.size(), b.lower.size());
  for (std::size_t i = 0; i < n; ++i) {
    if (a.lower[i] != '*' && b.lower[i] != '*' && a.lower[i] != b.lower[i]) return false;
  }
  return true;
}

/// Whether a connector or link name is of a rule's pattern: the upper-case parts are the same, and each letter of the
/// pattern after it is '#' or the name's letter there ('*' where the name has none). A leading 'h' or 'd' of the name is
/// passed over.
bool of_pattern(std::string_view pattern, std::string_view name) {
  std::size_t i = 0, j = 0;
  if (j < name.size() && is_lower(name[j])) ++j;
  while ((i < pattern.size() && (is_upper(pattern[i]) || pattern[i] == '_')) || (j < name.size() && (is_upper(name[j]) || name[j] == '_'))) {
    if (i >= pattern.size() || j >= name.size() || pattern[i] != name[j]) return false;
    ++i;
    ++j;
  }
  for (; i < pattern.size(); ++i) {
    const char c = j < name.size() ? name[j++] : '*';
    if (pattern[i] != '#' && pattern[i] != c) return false;
  }
  return true;
}

// --- compiling: the dictionary's text -------------------------------------------------------------------------------

struct Token {
  std::string text;
  bool special = false;  // one of ( ) { } [ ] ; : & | ^
  bool quoted = false;
  int line = 0;
};

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
bool is_special(char c) { return std::strchr("(){}[];:&|^", c) != nullptr && c != '\0'; }

/// The tokens of a dictionary file: '%' starts a comment to the end of the line; a quoted token ends at a '"' that is
/// followed by a space, a special character or the end (so `"""` is the token `"`).
class Lexer {
 public:
  Lexer(std::string_view text, std::string file) : s_(text), file_(std::move(file)) {}

  bool next(Token& t) {
    skip();
    if (at_ >= s_.size()) return false;
    t = Token{};
    t.line = line_;
    const char c = s_[at_];
    if (c == '"') {
      std::size_t i = at_ + 1;
      while (i < s_.size()) {
        if (s_[i] == '"' && i > at_ + 1 && (i + 1 >= s_.size() || is_space(s_[i + 1]) || is_special(s_[i + 1]))) break;
        if (s_[i] == '\n') ++line_;
        ++i;
      }
      if (i >= s_.size()) fail("a quoted word that does not end");
      t.text = std::string(s_.substr(at_ + 1, i - at_ - 1));
      t.quoted = true;
      at_ = i + 1;
      return true;
    }
    if (is_special(c)) {
      t.text = std::string(1, c);
      t.special = true;
      ++at_;
      return true;
    }
    const std::size_t from = at_;
    while (at_ < s_.size() && !is_space(s_[at_]) && !is_special(s_[at_]) && s_[at_] != '%') ++at_;
    t.text = std::string(s_.substr(from, at_ - from));
    return true;
  }

  [[noreturn]] void fail(const std::string& what) const {
    throw std::invalid_argument(file_ + ", line " + std::to_string(line_) + ": " + what);
  }
  const std::string& file() const { return file_; }
  int line() const { return line_; }

 private:
  void skip() {
    while (at_ < s_.size()) {
      const char c = s_[at_];
      if (c == '\n') {
        ++line_;
        ++at_;
      } else if (is_space(c)) {
        ++at_;
      } else if (c == '%') {
        while (at_ < s_.size() && s_[at_] != '\n') ++at_;
      } else {
        break;
      }
    }
  }

  std::string_view s_;
  std::string file_;
  std::size_t at_ = 0;
  int line_ = 1;
};

/// A name as the dictionary writes it, split into the word and its subscript: "dog.n" is "dog" and "n"; "Mr." and
/// "e.g." have none; "<UNKNOWN-WORD>.n" is "<UNKNOWN-WORD>" and "n".
std::pair<std::string, std::string> split_subscript(const std::string& name) {
  if (name.size() > 2 && name[0] == '<') {
    const std::size_t close = name.find('>');
    if (close != std::string::npos) {
      if (close + 2 < name.size() && name[close + 1] == '.') return {name.substr(0, close + 1), name.substr(close + 2)};
      return {name, ""};
    }
  }
  // The last dot starts the subscript, unless it ends the word or a digit or a byte past ASCII follows it ("1.5",
  // "a.m."): "as.e", "as.#while" (read as "as").
  const std::size_t dot = name.rfind('.');
  if (dot != std::string::npos && dot > 0 && dot + 1 < name.size() && static_cast<unsigned char>(name[dot + 1]) < 0x80 &&
      !is_digit(name[dot + 1])) {
    return {name.substr(0, dot), name.substr(dot + 1)};
  }
  return {name, ""};
}

bool is_macro(const std::string& t) { return t.size() > 2 && t.front() == '<' && t.back() == '>'; }

bool is_number(const std::string& t) {
  if (t.empty()) return false;
  std::size_t i = (t[0] == '-' || t[0] == '+') ? 1 : 0;
  bool digit = false;
  for (; i < t.size(); ++i) {
    if (is_digit(t[i])) {
      digit = true;
    } else if (t[i] != '.') {
      return false;
    }
  }
  return digit;
}

/// Reads "LEFT>RIGHT" into the rules of an ending; false when it is none.
bool ending_rule(const std::string& text, Ending& e) {
  const std::size_t cut = text.find('>');
  if (cut == std::string::npos) return false;
  EndingRule r;
  r.text = text;
  r.right = text.substr(cut + 1);
  std::size_t at = 0;
  if (text[0] == '^') {
    r.whole = true;
    at = 1;
  }
  while (at < cut && (text[at] == 'C' || text[at] == '?')) r.before.push_back(text[at++]);
  r.left = text.substr(at, cut - at);
  e.rules.push_back(std::move(r));
  return true;
}

/// The most words a stem of the words given may have ("in_the_event_of" has four).
constexpr int kPhraseWords = 8;

class Compiler {
 public:
  Compiler(GrammarParts& g, const std::map<std::string, std::string>& files, std::string language)
      : g_(g), files_(files), language_(std::move(language)) {}

  void run() {
    read_dialect();
    const std::string dict = language_ + "/4.0.dict";
    const auto it = files_.find(dict);
    if (it == files_.end()) throw std::invalid_argument("no file " + dict);
    read_dictionary(it->second, dict);
    read_patterns();
    resolve();
    flatten();
    read_affixes();
    read_regexes();
    read_knowledge();
  }

 private:
  // The dialect file: sections "[name]", each with "component: cost" lines and the names of sections it takes in.
  void read_dialect() {
    const auto it = files_.find(language_ + "/4.0.dialect");
    if (it == files_.end()) return;
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> sections;  // name -> (component, value or "")
    std::string section;
    std::size_t at = 0;
    const std::string& s = it->second;
    while (at < s.size()) {
      std::size_t end = s.find('\n', at);
      if (end == std::string::npos) end = s.size();
      std::string line = s.substr(at, end - at);
      at = end + 1;
      const std::size_t pct = line.find('%');
      if (pct != std::string::npos) line.resize(pct);
      const auto trim = [](std::string x) {
        while (!x.empty() && is_space(x.back())) x.pop_back();
        std::size_t i = 0;
        while (i < x.size() && is_space(x[i])) ++i;
        return x.substr(i);
      };
      line = trim(line);
      if (line.empty()) continue;
      if (line.front() == '[' && line.back() == ']') {
        section = trim(line.substr(1, line.size() - 2));
        sections[section];
        continue;
      }
      const std::size_t colon = line.find(':');
      if (colon == std::string::npos) {
        sections[section].push_back({line, ""});
      } else {
        sections[section].push_back({trim(line.substr(0, colon)), trim(line.substr(colon + 1))});
      }
    }
    // The default dialect: its components, and those of the sections it names, in order (a later value wins).
    std::vector<std::string> stack;
    const std::function<void(const std::string&)> take = [&](const std::string& name) {
      if (std::find(stack.begin(), stack.end(), name) != stack.end()) {
        throw std::invalid_argument(language_ + "/4.0.dialect: the section [" + name + "] takes itself in");
      }
      const auto sec = sections.find(name);
      if (sec == sections.end()) throw std::invalid_argument(language_ + "/4.0.dialect: no section [" + name + "]");
      stack.push_back(name);
      for (const auto& [component, value] : sec->second) {
        if (value.empty()) {
          take(component);
        } else {
          char* stop = nullptr;
          const float v = std::strtof(value.c_str(), &stop);
          if (stop == value.c_str()) throw std::invalid_argument(language_ + "/4.0.dialect: the cost of " + component + " is no number");
          dialect_[component] = v;
        }
      }
      stack.pop_back();
    };
    if (sections.count("default") != 0) take("default");
  }

  // A part of a formula, once: what is written the same way in another formula is the same part.
  std::uint32_t add_node(const Node& n, std::vector<std::uint32_t> kids = {}) {
    std::string key;
    key.push_back(static_cast<char>(n.type));
    key.push_back(n.dir);
    key.push_back(n.multi ? 1 : 0);
    const auto put = [&key](const void* from, std::size_t size) { key.append(static_cast<const char*>(from), size); };
    put(&n.cost, sizeof n.cost);
    put(&n.con, sizeof n.con);
    for (const std::uint32_t k : kids) put(&k, sizeof k);
    const auto [at, first] = parts_.emplace(std::move(key), static_cast<std::uint32_t>(building_.size()));
    if (first) {
      building_.push_back(n);
      building_kids_.push_back(std::move(kids));
    }
    return at->second;
  }
  std::uint32_t add_join(std::uint8_t type, std::vector<std::uint32_t> kids, float cost = 0) {
    Node n;
    n.type = type;
    n.cost = cost;
    return add_node(n, std::move(kids));
  }
  std::uint32_t empty() { return add_join(kAnd, {}); }

  // A connector, as `is_connector` finds one: "@" for one that joins one or more links, "h" or "d" for the head or the
  // dependent, its upper-case part, its subscript, and its direction.
  std::uint32_t connector(const std::string& t, Lexer& lx) {
    Node n;
    n.type = kCon;
    n.multi = t[0] == '@';
    n.dir = t.back();
    std::string name = t.substr(n.multi ? 1 : 0, t.size() - 1 - (n.multi ? 1 : 0));
    Con c;
    c.name = name;
    std::size_t k = 0;
    if (name[0] == 'h' || name[0] == 'd') {
      c.hd = static_cast<std::uint8_t>(name[0]);
      ++k;
    }
    const std::size_t up = k;
    while (k < name.size() && (is_upper(name[k]) || name[k] == '_')) ++k;
    const std::string upper = name.substr(up, k - up);
    for (std::size_t j = k; j < name.size(); ++j) {
      if (!is_lower(name[j]) && !is_digit(name[j]) && name[j] != '*' && name[j] != '#') lx.fail("a connector's subscript: " + t);
    }
    c.lower = name.substr(k);
    const auto u = upper_ids_.find(upper);
    if (u == upper_ids_.end()) {
      c.upper = static_cast<std::uint32_t>(g_.uppers.size());
      upper_ids_[upper] = c.upper;
      g_.uppers.push_back(upper);
    } else {
      c.upper = u->second;
    }
    const auto known = con_ids_.find(name);
    if (known == con_ids_.end()) {
      n.con = static_cast<std::uint32_t>(g_.cons.size());
      con_ids_[name] = n.con;
      g_.cons.push_back(c);
    } else {
      n.con = known->second;
    }
    return add_node(n);
  }

  std::uint32_t reference(const std::string& name) {
    Node n;
    n.type = kRef;
    const auto [at, first] = ref_ids_.emplace(name, static_cast<std::uint32_t>(refs_.size()));
    if (first) refs_.push_back(name);
    n.con = at->second;
    return add_node(n);
  }

  bool is_connector(const std::string& t) const {
    if (t.size() < 2) return false;
    const char last = t.back();
    if (last != '+' && last != '-') return false;
    std::size_t i = t[0] == '@' ? 1 : 0;
    if (i < t.size() && (t[i] == 'h' || t[i] == 'd')) ++i;
    return i < t.size() && (is_upper(t[i]) || t[i] == '_');
  }

  // expression := operand (op operand)*, every op of one level the same ("and" and "or" are not mixed without brackets);
  // "^" (sym) is an and of either order.
  std::uint32_t expression(Lexer& lx, Token& t) {
    std::vector<std::uint32_t> items{operand(lx, t)};
    std::vector<bool> sym{false};
    std::uint8_t op = 0;  // 0 none yet
    while (true) {
      std::uint8_t o = 0;
      bool s = false;
      if ((t.special && t.text == "&") || (!t.quoted && t.text == "and")) {
        o = kAnd;
      } else if ((t.special && t.text == "|") || (!t.quoted && t.text == "or")) {
        o = kOr;
      } else if ((t.special && t.text == "^") || (!t.quoted && t.text == "sym")) {
        o = kAnd;
        s = true;
      } else {
        break;
      }
      if (op != 0 && o != op) lx.fail("\"and\" and \"or\" at one level of a formula");
      op = o;
      if (!lx.next(t)) lx.fail("a formula that ends after an operator");
      items.push_back(operand(lx, t));
      sym.push_back(s);
    }
    if (items.size() == 1) return items[0];
    if (op == kOr) return add_join(kOr, items);
    std::uint32_t acc = items[0];
    std::vector<std::uint32_t> run{acc};
    for (std::size_t i = 1; i < items.size(); ++i) {
      if (!sym[i]) {
        run.push_back(items[i]);
        continue;
      }
      const std::uint32_t left = run.size() == 1 ? run[0] : add_join(kAnd, run);
      run = {add_join(kOr, {add_join(kAnd, {left, items[i]}), add_join(kAnd, {items[i], left})})};
    }
    return run.size() == 1 ? run[0] : add_join(kAnd, run);
  }

  std::uint32_t operand(Lexer& lx, Token& t) {
    if (t.special && (t.text == "(" || t.text == "{" || t.text == "[")) {
      const std::string open = t.text;
      const std::string close = open == "(" ? ")" : open == "{" ? "}" : "]";
      if (!lx.next(t)) lx.fail("a formula that ends after " + open);
      std::uint32_t e;
      if (t.special && t.text == close) {
        e = empty();
      } else {
        e = expression(lx, t);
        if (!(t.special && t.text == close)) lx.fail("expected " + close + ", found " + t.text);
      }
      if (!lx.next(t)) lx.fail("a formula that ends after " + close);
      if (open == "{") return add_join(kOr, {e, empty()});
      if (open == "(") return e;
      float cost = 1.0F;
      if (!t.special && !t.quoted && is_number(t.text)) {
        cost = std::strtof(t.text.c_str(), nullptr);
        if (!lx.next(t)) lx.fail("a formula that ends after a cost");
      } else if (!t.special && !t.quoted && !t.text.empty() && is_alpha(t.text[0]) && t.text != "or" && t.text != "and" &&
                 t.text != "sym" && !is_connector(t.text)) {
        const auto d = dialect_.find(t.text);
        if (d == dialect_.end()) lx.fail("the dialect sets no cost for " + t.text);
        cost = d->second;
        if (!lx.next(t)) lx.fail("a formula that ends after a dialect name");
      }
      return add_join(kAnd, {e}, cost);
    }
    if (t.special) lx.fail("expected a connector or a bracket, found " + t.text);
    std::uint32_t e;
    if (!t.quoted && is_connector(t.text)) {
      e = connector(t.text, lx);
    } else {
      e = reference(t.text);
    }
    if (!lx.next(t)) lx.fail("a formula that ends without ;");
    return e;
  }

  void read_dictionary(const std::string& text, const std::string& file) {
    Lexer lx(text, file);
    Token t;
    while (lx.next(t)) {
      if (!t.special && !t.quoted && t.text == "#define") {
        Token name, value, end;
        if (!lx.next(name) || !lx.next(value) || !lx.next(end) || !(end.special && end.text == ";")) lx.fail("#define name value;");
        defines_[name.text] = value.text;
        if (name.text == "max-disjunct-cost") g_.max_cost = std::strtof(value.text.c_str(), nullptr);
        if (name.text == "empty-connector") g_.empty_connector = value.text;
        continue;
      }
      std::vector<std::string> names;
      while (!(t.special && t.text == ":")) {
        if (t.special) lx.fail("expected a word or ':', found " + t.text);
        if (!t.quoted && !t.text.empty() && t.text[0] == '/') {
          read_word_file(t.text, names, lx);
        } else {
          names.push_back(t.text);
        }
        if (!lx.next(t)) lx.fail("an entry without ':'");
      }
      if (!lx.next(t)) lx.fail("an entry without a formula");
      const std::uint32_t root = expression(lx, t);
      if (!(t.special && t.text == ";")) lx.fail("expected ';', found " + t.text);
      for (const std::string& n : names) add_entry(n, root, lx);
    }
  }

  void read_word_file(const std::string& ref, std::vector<std::string>& names, Lexer& lx) {
    const std::string path = ref.substr(1);
    const auto it = files_.find(path);
    if (it == files_.end()) lx.fail("no word file " + path);
    Lexer words(it->second, path);
    Token w;
    while (words.next(w)) names.push_back(w.text);
  }

  void add_entry(const std::string& name, std::uint32_t root, Lexer& lx) {
    if (name == "UNLIMITED-CONNECTORS") {
      limits_.push_back({root, kUnlimited});
      return;
    }
    if (name.rfind("LENGTH-LIMIT-", 0) == 0) {
      const int n = std::atoi(name.c_str() + 13);
      if (n <= 0 || n > 254) lx.fail("a length limit out of range: " + name);
      limits_.push_back({root, static_cast<std::uint8_t>(n)});
      return;
    }
    const auto [word, sub] = split_subscript(name);
    if (!is_macro(word) && word.find('_') != std::string::npos && word.front() != '_' && word.back() != '_') {
      idiom(name, word, root);
      return;
    }
    entry(name, word, root);
  }

  void entry(const std::string& name, const std::string& word, std::uint32_t root) {
    g_.words[word].push_back(static_cast<std::uint32_t>(g_.entries.size()));
    g_.entries.push_back(Entry{name, root});
  }

  // An idiom "a_b_c": each word links to the next with links of the idiom alone that join neighbours only, and its
  // last word takes the formula.
  void idiom(const std::string& name, const std::string& word, std::uint32_t root) {
    std::vector<std::string> parts;
    std::size_t at = 0;
    while (at <= word.size()) {
      const std::size_t u = word.find('_', at);
      const std::size_t end = u == std::string::npos ? word.size() : u;
      if (end > at) parts.push_back(word.substr(at, end - at));
      if (u == std::string::npos) break;
      at = u + 1;
    }
    if (parts.size() < 2) {
      entry(name, word, root);
      return;
    }
    idiom_refs_[word].push_back({name, root});
    std::string base = "_I";
    for (std::size_t k = idioms_++;; k /= 26) {
      base.push_back(static_cast<char>('A' + k % 26));
      if (k < 26) break;
    }
    std::vector<std::uint32_t> links;
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
      std::string upper = base + "X";
      for (std::size_t k = i;; k /= 26) {
        upper.push_back(static_cast<char>('A' + k % 26));
        if (k < 26) break;
      }
      const std::uint32_t id = static_cast<std::uint32_t>(g_.uppers.size());
      g_.uppers.push_back(upper);
      upper_ids_[upper] = id;
      Con c;
      c.name = upper;
      c.upper = id;
      c.limit = 1;
      con_ids_[upper] = static_cast<std::uint32_t>(g_.cons.size());
      links.push_back(static_cast<std::uint32_t>(g_.cons.size()));
      g_.cons.push_back(c);
    }
    const auto con = [&](std::uint32_t c, char dir) {
      Node n;
      n.type = kCon;
      n.dir = dir;
      n.con = c;
      return add_node(n);
    };
    // The last word takes the formula (its link to the word before it nearest), the others only link to their neighbours.
    const std::size_t last = parts.size() - 1;
    for (std::size_t i = 0; i < last; ++i) {
      const std::uint32_t r = i == 0 ? con(links[0], '+') : add_join(kAnd, {con(links[i - 1], '-'), con(links[i], '+')});
      entry(parts[i] + ".I", parts[i], r);
    }
    entry(name, parts[last], add_join(kAnd, {con(links[last - 1], '-'), root}));
  }

  // The patterns file: "vowels: LETTERS;", "ending NAME: RULES;", "pattern NAME ENDING SUBSCRIPT: FORMULA;" ("-" for the ending: the
  // stem itself), a statement for each form of the pattern, and "phrases NAME N;", a pattern whose stems may be of up to N words.
  void read_patterns() {
    const std::string path = language_ + "/4.0.patterns";
    const auto it = files_.find(path);
    if (it == files_.end()) return;
    Lexer lx(it->second, path);
    Token t;
    const auto word = [&](const char* what) {
      if (!lx.next(t) || t.special) lx.fail(std::string("expected ") + what);
      return t.text;
    };
    const auto special = [&](const char* c) {
      if (!lx.next(t) || !t.special || t.text != c) lx.fail(std::string("expected '") + c + "'");
    };
    std::map<std::string, std::uint32_t> endings, patterns;
    while (lx.next(t)) {
      if (t.special) lx.fail("expected vowels, ending, pattern or phrases, found " + t.text);
      const std::string kind = t.text;
      if (kind == "vowels") {
        special(":");
        while (lx.next(t) && !t.special) g_.vowels += t.text;
        if (t.text != ";") lx.fail("expected ';', found " + t.text);
      } else if (kind == "ending") {
        Ending e;
        e.name = word("the name of an ending");
        if (!endings.emplace(e.name, static_cast<std::uint32_t>(g_.endings.size())).second) lx.fail("the ending " + e.name + " a second time");
        special(":");
        std::string text;
        while (lx.next(t) && !(t.special && t.text == ";")) {
          if (t.special && t.text != "^") lx.fail("expected a rule LEFT>RIGHT, found " + t.text);
          text += t.text;
          if (t.special) continue;
          if (!ending_rule(text, e)) lx.fail("a rule is LEFT>RIGHT, not " + text);
          text.clear();
        }
        g_.endings.push_back(std::move(e));
      } else if (kind == "pattern") {
        const std::string name = word("the name of a pattern");
        const auto [at, first] = patterns.emplace(name, static_cast<std::uint32_t>(g_.patterns.size()));
        if (first) g_.patterns.push_back(StemPattern{name, {}, {}});
        FormOf f;
        const std::string ending = word("an ending");
        if (ending != "-") {
          const auto e = endings.find(ending);
          if (e == endings.end()) lx.fail("no ending " + ending);
          f.ending = static_cast<std::int32_t>(e->second);
        }
        f.subscript = word("a subscript");
        if (f.subscript.size() < 2 || f.subscript[0] != '.') lx.fail("a subscript begins with a dot, not " + f.subscript);
        special(":");
        if (!lx.next(t)) lx.fail("a form without a formula");
        f.root = expression(lx, t);
        if (!(t.special && t.text == ";")) lx.fail("expected ';', found " + t.text);
        for (const FormOf& other : g_.patterns[at->second].forms) {
          if (other.ending == f.ending) lx.fail("the pattern " + name + " has a form by " + ending + " already");
        }
        g_.patterns[at->second].forms.push_back(std::move(f));
      } else if (kind == "phrases") {
        const std::string name = word("the name of a pattern");
        const auto p = patterns.find(name);
        if (p == patterns.end()) lx.fail("no pattern " + name);
        StemPattern& of = g_.patterns[p->second];
        if (of.forms.size() != 1 || of.forms[0].ending >= 0) lx.fail("several words have no ending: the pattern " + name + " has other forms than the stem");
        const std::string most = word("the most words of a phrase");
        const int n = is_number(most) ? std::atoi(most.c_str()) : 0;
        if (n < 2 || n > kPhraseWords) lx.fail("a phrase has 2 to " + std::to_string(kPhraseWords) + " words, not " + most);
        special(";");
        for (std::size_t k = of.last.size(); k + 2 <= static_cast<std::size_t>(n); ++k) {
          of.last.push_back(add_join(kAnd, {phrase_link(k, '-'), of.forms[0].root}));
          if (g_.phrase.size() == k) {
            g_.phrase.push_back(k == 0 ? phrase_link(0, '+') : add_join(kAnd, {phrase_link(k - 1, '-'), phrase_link(k, '+')}));
          }
        }
      } else {
        lx.fail("expected vowels, ending, pattern or phrases, found " + kind);
      }
    }
  }

  // The connector that joins word `k` of a phrase of the words given to the word after it: the same for all of them, as each is met
  // in the text word by word, where the connectors of an idiom of the dictionary are its own.
  std::uint32_t phrase_link(std::size_t k, char dir) {
    const std::string upper = std::string("_I") + static_cast<char>('A' + k);
    const auto [at, first] = con_ids_.emplace(upper, static_cast<std::uint32_t>(g_.cons.size()));
    if (first) {
      Con c;
      c.name = upper;
      c.upper = static_cast<std::uint32_t>(g_.uppers.size());
      c.limit = 1;
      g_.uppers.push_back(upper);
      upper_ids_[upper] = c.upper;
      g_.cons.push_back(c);
    }
    Node n;
    n.type = kCon;
    n.dir = dir;
    n.con = at->second;
    return add_node(n);
  }

  // Each name in a formula becomes the formula it names (the entries of that macro or word, or-ed); a formula may not
  // name itself.
  void resolve() {
    std::vector<std::uint8_t> state(building_.size(), 0);  // 0 unseen, 1 on the way, 2 done
    const std::function<void(std::uint32_t)> visit = [&](std::uint32_t id) {
      if (state[id] == 2) return;
      state[id] = 1;
      Node& n = building_[id];
      if (n.type == kRef) {
        const std::string& name = refs_[n.con];
        const auto [word, sub] = split_subscript(name);
        const auto w = g_.words.find(word);
        std::vector<std::uint32_t> roots;
        if (w != g_.words.end()) {
          for (const std::uint32_t e : w->second) {
            if (sub.empty() || g_.entries[e].name == name) roots.push_back(g_.entries[e].root);
          }
        }
        const auto idiom = idiom_refs_.find(word);
        if (roots.empty() && idiom != idiom_refs_.end()) {
          for (const auto& [full, root] : idiom->second) {
            if (sub.empty() || full == name) roots.push_back(root);
          }
        }
        if (roots.empty()) throw std::invalid_argument("a formula names " + name + ", which the dictionary does not define");
        resolved_[id] = name;
        n.type = kAnd;
        n.con = 0;
        if (roots.size() == 1) {
          building_kids_[id] = roots;
        } else {
          const std::uint32_t any = add_join(kOr, roots);
          resolved_[any] = name;
          building_kids_[id] = {any};
        }
        state.resize(building_.size(), 0);
      }
      // Only the formulas a name stands for are reached twice: a name reached again on the way to it names itself.
      for (const std::uint32_t k : std::vector<std::uint32_t>(building_kids_[id])) {
        if (state[k] == 1) throw std::invalid_argument("a formula names itself: " + name_of(resolved_.count(k) != 0 ? k : id));
        visit(k);
      }
      state[id] = 2;
    };
    for (std::size_t i = 0; i < building_.size(); ++i) visit(static_cast<std::uint32_t>(i));
    // The length limits: every connector that joins one named in a limit's formula takes the limit, in the order the
    // limits are written.
    for (const auto& [root, limit] : limits_) {
      std::vector<std::uint32_t> named;
      const std::function<void(std::uint32_t)> gather = [&](std::uint32_t id) {
        if (building_[id].type == kCon) named.push_back(building_[id].con);
        for (const std::uint32_t k : building_kids_[id]) gather(k);
      };
      gather(root);
      for (const std::uint32_t n : named) {
        const Con a = g_.cons[n];
        for (Con& c : g_.cons) {
          if (c.upper == a.upper && connectors_join(Con{a.name, 0, a.upper, a.lower, 0}, Con{c.name, 0, c.upper, c.lower, 0})) c.limit = limit;
        }
      }
    }
  }

  std::string name_of(std::uint32_t id) const {
    const auto r = resolved_.find(id);
    return r != resolved_.end() ? r->second : "a formula";
  }

  void flatten() {
    g_.nodes = building_;
    g_.kids.clear();
    for (std::size_t i = 0; i < building_.size(); ++i) {
      g_.nodes[i].first = static_cast<std::uint32_t>(g_.kids.size());
      g_.nodes[i].count = static_cast<std::uint32_t>(building_kids_[i].size());
      g_.kids.insert(g_.kids.end(), building_kids_[i].begin(), building_kids_[i].end());
    }
  }

  // The affix file: "strings: CLASS+;" with the classes LPUNC, RPUNC, MPUNC, SUF, PRE (others are kept out).
  void read_affixes() {
    const std::string path = language_ + "/4.0.affix";
    const auto it = files_.find(path);
    if (it == files_.end()) return;
    Lexer lx(it->second, path);
    Token t;
    while (lx.next(t)) {
      std::vector<std::string> names;
      while (!(t.special && t.text == ":")) {
        if (t.special) lx.fail("expected an affix or ':', found " + t.text);
        if (!t.quoted && !t.text.empty() && t.text[0] == '/' && t.text.size() > 1 && t.text[1] != '/' && files_.count(t.text.substr(1)) != 0) {
          read_word_file(t.text, names, lx);
        } else {
          names.push_back(t.text);
        }
        if (!lx.next(t)) lx.fail("an affix entry without ':'");
      }
      Token cls, end;
      if (!lx.next(cls) || !lx.next(end) || !(end.special && end.text == ";")) lx.fail("expected CLASS+;");
      std::string c = cls.text;
      if (!c.empty() && c.back() == '+') c.pop_back();
      std::vector<std::string>* list = c == "LPUNC" ? &g_.lpunc : c == "RPUNC" ? &g_.rpunc : c == "SUF" ? &g_.suffixes : c == "PRE" ? &g_.prefixes : nullptr;
      for (const std::string& n : names) {
        if (n.size() > 2 && n.front() == '/') {
          // "/regex/.\N": the capture group N of the regex is the affix.
          const std::size_t close = n.rfind("/.\\");
          if (close == std::string::npos || close == 0) lx.fail("an affix regex must end /.\\N: " + n);
          if (c != "MPUNC") lx.fail("an affix regex is read for MPUNC only: " + n);
          g_.mpunc.push_back(Splitter{n.substr(1, close - 1), std::atoi(n.c_str() + close + 3)});
        } else if (c == "MPUNC") {
          g_.mpunc.push_back(Splitter{n, -1});
        } else if (c == "QUOTES" || c == "BULLETS") {
          std::vector<std::string>& chars = c == "QUOTES" ? g_.quotes : g_.bullets;
          for (std::size_t i = 0; i < n.size();) {
            std::size_t len = 1;
            const unsigned char b = static_cast<unsigned char>(n[i]);
            if (b >= 0xF0) len = 4; else if (b >= 0xE0) len = 3; else if (b >= 0xC0) len = 2;
            chars.push_back(n.substr(i, len));
            i += len;
          }
        } else if (list != nullptr) {
          list->push_back(n);
        }
      }
    }
  }

  // The regex file: "<CLASS>: /pattern/" or "<CLASS>: !/pattern/", the pattern ending at the first unescaped '/'.
  void read_regexes() {
    const std::string path = language_ + "/4.0.regex";
    const auto it = files_.find(path);
    if (it == files_.end()) return;
    const std::string& s = it->second;
    std::size_t at = 0;
    int line = 1;
    const auto fail = [&](const std::string& what) { throw std::invalid_argument(path + ", line " + std::to_string(line) + ": " + what); };
    while (true) {
      while (at < s.size()) {
        if (s[at] == '\n') {
          ++line;
          ++at;
        } else if (is_space(s[at])) {
          ++at;
        } else if (s[at] == '%') {
          while (at < s.size() && s[at] != '\n') ++at;
        } else {
          break;
        }
      }
      if (at >= s.size()) break;
      if (s[at] != '<') fail("expected <CLASS>:");
      const std::size_t close = s.find('>', at);
      if (close == std::string::npos || close + 1 >= s.size() || s[close + 1] != ':') fail("expected <CLASS>:");
      const std::string name = s.substr(at, close + 1 - at);
      at = close + 2;
      while (at < s.size() && is_space(s[at])) {
        if (s[at] == '\n') ++line;
        ++at;
      }
      bool negated = false;
      if (at < s.size() && s[at] == '!') {
        negated = true;
        ++at;
      }
      if (at >= s.size() || s[at] != '/') fail("expected /pattern/ after " + name);
      std::size_t end = at + 1;
      while (end < s.size() && s[end] != '/' && s[end] != '\n') end += s[end] == '\\' ? 2 : 1;
      if (end >= s.size() || s[end] != '/') fail("a pattern that does not end: " + name);
      const std::string pattern = s.substr(at + 1, end - at - 1);
      at = end + 1;
      if (g_.classes.empty() || g_.classes.back().name != name) g_.classes.push_back(WordClass{name, {}});
      g_.classes.back().patterns.push_back(Pattern{negated, pattern});
    }
  }

  // The knowledge file: sections "NAME:" of tokens; ';' starts a comment. The sets of links (the links that start a
  // domain, of each kind; those a domain holds; those ignored; those not followed back; the domain type of each
  // starter, in pairs) and the rules, each fields separated by commas and a quoted message ("pattern, patterns,
  // \"message\","; "@NAME" stands for the links of a set): CONTAINS_ONE_RULES, CONTAINS_NONE_RULES, FORM_A_CYCLE_RULES
  // and BOUNDED_RULES (the domain types whose links may not reach left of the domain's root).
  void read_knowledge() {
    const std::string path = language_ + "/4.0.knowledge";
    const auto it = files_.find(path);
    if (it == files_.end()) return;
    const std::string& s = it->second;
    std::map<std::string, std::vector<std::string>> sections;
    std::string section;
    std::size_t at = 0;
    while (at < s.size()) {
      const char c = s[at];
      if (c == ';') {
        while (at < s.size() && s[at] != '\n') ++at;
      } else if (is_space(c)) {
        ++at;
      } else if (c == ',') {
        sections[section].push_back(",");
        ++at;
      } else if (c == '"') {
        const std::size_t end = s.find('"', at + 1);
        if (end == std::string::npos) throw std::invalid_argument(path + ": a quoted message that does not end");
        sections[section].push_back(s.substr(at, end + 1 - at));
        at = end + 1;
      } else {
        const std::size_t from = at;
        while (at < s.size() && !is_space(s[at]) && s[at] != ',' && s[at] != ';') ++at;
        std::string t = s.substr(from, at - from);
        if (t.size() > 1 && t.back() == ':' && is_upper(t[0])) {
          section = t.substr(0, t.size() - 1);
          sections[section];
        } else {
          sections[section].push_back(t);
        }
      }
    }
    const auto expand = [&](const std::string& t, std::vector<std::string>& out) {
      if (t.size() > 1 && t[0] == '@') {
        const auto set = sections.find(t.substr(1));
        if (set == sections.end()) throw std::invalid_argument(path + ": no set " + t.substr(1));
        for (const std::string& x : set->second) {
          if (x != "," && x[0] != '"') out.push_back(x);
        }
      } else {
        out.push_back(t);
      }
    };
    const auto set_of = [&](const char* name) {
      std::vector<std::string> out;
      const auto sec = sections.find(name);
      if (sec == sections.end()) return out;
      for (const std::string& t : sec->second) {
        if (t != "," && t[0] != '"') expand(t, out);
      }
      return out;
    };
    g_.starters = set_of("DOMAIN_STARTER_LINKS");
    g_.urfl_starters = set_of("URFL_DOMAIN_STARTER_LINKS");
    g_.urfl_only_starters = set_of("URFL_ONLY_DOMAIN_STARTER_LINKS");
    g_.left_starters = set_of("LEFT_DOMAIN_STARTER_LINKS");
    g_.contained = set_of("DOMAIN_CONTAINS_LINKS");
    g_.ignored = set_of("IGNORE_THESE_LINKS");
    g_.restricted = set_of("RESTRICTED_LINKS");
    const std::vector<std::string> table = set_of("STARTING_LINK_TYPE_TABLE");
    if (table.size() % 2 != 0) throw std::invalid_argument(path + ": STARTING_LINK_TYPE_TABLE is pairs of a link and a domain type");
    for (std::size_t i = 0; i < table.size(); i += 2) g_.domain_types.push_back({table[i], table[i + 1][0]});
    // Each rule: fields separated by commas, then a quoted message and a comma, the last comma left out at the end.
    const auto rules_of = [&](const char* name, std::size_t fields) {
      std::vector<std::vector<std::vector<std::string>>> out;
      const auto sec = sections.find(name);
      if (sec == sections.end()) return out;
      const std::vector<std::string>& ts = sec->second;
      for (std::size_t i = 0; i < ts.size();) {
        std::vector<std::vector<std::string>> rule(fields);
        for (std::size_t f = 0; f < fields; ++f) {
          while (i < ts.size() && ts[i] != ",") expand(ts[i++], rule[f]);
          if (i++ >= ts.size() || rule[f].empty()) throw std::invalid_argument(path + ": a rule of " + name + " that ends early");
        }
        if (i >= ts.size() || ts[i][0] != '"') throw std::invalid_argument(path + ": a rule of " + name + " without its message");
        ++i;
        if (i < ts.size() && ts[i] == ",") ++i;
        out.push_back(std::move(rule));
      }
      return out;
    };
    for (const auto& r : rules_of("CONTAINS_ONE_RULES", 2)) {
      if (r[0].size() != 1) throw std::invalid_argument(path + ": a rule of CONTAINS_ONE_RULES names one link first");
      g_.rules.push_back(Rule{r[0][0], r[1]});
    }
    for (const auto& r : rules_of("CONTAINS_NONE_RULES", 2)) {
      if (r[0].size() != 1) throw std::invalid_argument(path + ": a rule of CONTAINS_NONE_RULES names one link first");
      g_.bars.push_back(Rule{r[0][0], r[1]});
    }
    for (const auto& r : rules_of("FORM_A_CYCLE_RULES", 1)) g_.cycles.push_back(r[0]);
    for (const auto& r : rules_of("BOUNDED_RULES", 1)) {
      for (const std::string& t : r[0]) g_.bounded.push_back(t[0]);
    }
  }

  GrammarParts& g_;
  const std::map<std::string, std::string>& files_;
  std::string language_;
  std::map<std::string, float> dialect_;
  std::map<std::string, std::string> defines_;
  std::vector<Node> building_;
  std::vector<std::vector<std::uint32_t>> building_kids_;
  std::unordered_map<std::string, std::uint32_t> parts_;  // each part of a formula, by what it is, and its number
  std::vector<std::string> refs_;
  std::unordered_map<std::string, std::uint32_t> ref_ids_;
  std::unordered_map<std::uint32_t, std::string> resolved_;  // a name in a formula, by the node it became
  std::unordered_map<std::string, std::uint32_t> upper_ids_, con_ids_;
  std::vector<std::pair<std::uint32_t, std::uint8_t>> limits_;
  std::unordered_map<std::string, std::vector<std::pair<std::string, std::uint32_t>>> idiom_refs_;  // an idiom's formulas
  std::size_t idioms_ = 0;
};

}  // namespace



void GrammarParts::prepare() {
  const std::size_t n = cons.size();
  stride = (n + 63) / 64;
  matches.assign(n * stride, 0);
  std::vector<std::vector<std::uint32_t>> by_upper(uppers.size());
  for (std::uint32_t i = 0; i < n; ++i) by_upper[cons[i].upper].push_back(i);
  for (const std::vector<std::uint32_t>& group : by_upper) {
    for (const std::uint32_t a : group) {
      for (const std::uint32_t b : group) {
        if (connectors_join(cons[a], cons[b])) matches[a * stride + b / 64] |= std::uint64_t{1} << (b % 64);
      }
    }
  }
  // The definitions, and which have the markers of names (common_entity, entity) or can link left by the empty connector.
  definitions.clear();
  definition_of.clear();
  const auto define = [this](std::uint32_t root) {
    if (definition_of.emplace(root, static_cast<std::uint32_t>(definitions.size())).second) definitions.push_back(root);
  };
  for (const Entry& e : entries) define(e.root);
  for (const StemPattern& p : patterns) {
    for (const FormOf& f : p.forms) define(f.root);
    for (const std::uint32_t root : p.last) define(root);
  }
  for (const std::uint32_t root : phrase) define(root);
  common_entity.assign(definitions.size(), false);
  entity.assign(definitions.size(), false);
  empty_left.assign(definitions.size(), false);
  std::uint32_t given = n, named = n;
  empty_con = n;
  for (std::uint32_t c = 0; c < n; ++c) {
    if (cons[c].name == "XXXGIVEN") given = c;
    if (cons[c].name == "XXXENTITY") named = c;
    if (!empty_connector.empty() && cons[c].name == empty_connector) empty_con = c;
  }
  if (given < n || named < n || empty_con < n) {
    for (std::size_t d = 0; d < definitions.size(); ++d) {
      std::vector<std::uint32_t> todo{definitions[d]};
      while (!todo.empty()) {
        const Node& nd = nodes[todo.back()];
        todo.pop_back();
        if (nd.type == kCon) {
          if (nd.con == given) common_entity[d] = true;
          if (nd.con == named) entity[d] = true;
          if (nd.con == empty_con && nd.dir == '-') empty_left[d] = true;
        } else {
          for (std::uint32_t k = 0; k < nd.count; ++k) todo.push_back(kids[nd.first + k]);
        }
      }
    }
  }
  class_scans.clear();
  if (!classes.empty()) scan_classes(0, classes.size());
  mpunc_patterns.clear();
  mpunc_numbers.clear();
  mpunc_scan = ByteScan();
  for (const Splitter& s : mpunc) {
    if (s.group < 0) {
      mpunc_patterns.emplace_back();
      continue;
    }
    mpunc_numbers.push_back(mpunc_patterns.size());
    try {
      mpunc_scan.add(s.text);
      mpunc_patterns.emplace_back(s.text, std::regex::ECMAScript | std::regex::optimize);
    } catch (const std::exception&) {
      throw std::runtime_error("the regex of an MPUNC affix is not one this reader reads: /" + s.text + "/");
    }
  }
  mpunc_scan.build();
  const auto longest_first = [](std::vector<std::string>& v) {
    std::stable_sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
  };
  longest_first(lpunc);
  longest_first(rpunc);
  longest_first(suffixes);
  longest_first(prefixes);
}

std::string GrammarParts::form_by(const Ending& e, std::string_view stem) const {
  for (const EndingRule& r : e.rules) {
    if (stem.size() < r.left.size() + r.before.size() || stem.substr(stem.size() - r.left.size()) != r.left) continue;
    const std::size_t kept = stem.size() - r.left.size();
    if (r.whole && kept != r.before.size()) continue;
    bool fits = true;
    for (std::size_t i = 0; i < r.before.size() && fits; ++i) {
      const char c = stem[kept - r.before.size() + i];
      fits = r.before[i] == '?' || vowels.find(c) == std::string::npos;
    }
    if (fits) return std::string(stem.substr(0, kept)) + r.right;
  }
  return {};
}

bool GrammarParts::each_form(std::string_view w, const std::function<bool(std::string_view, std::uint32_t, std::uint32_t)>& say) const {
  const GivenWords* words_given = given.load(std::memory_order_acquire);
  if (words_given == nullptr) return false;
  const GivenWords& its = *words_given;
  if (const GivenWords::Stem* stem = its.find(w)) {
    for (std::uint32_t i = stem->first; i < stem->first + stem->count; ++i) {
      const std::vector<FormOf>& forms = patterns[its.uses[i].pattern].forms;
      for (std::uint32_t k = 0; k < forms.size(); ++k) {
        if (forms[k].ending < 0 && say(stem->word, its.uses[i].pattern, k)) return true;
      }
    }
  }
  for (auto it = std::lower_bound(its.by_word.begin(), its.by_word.end(), w, [&its](std::uint32_t i, std::string_view x) { return its.forms[i].word < x; });
       it != its.by_word.end() && its.forms[*it].word == w; ++it) {
    if (say(its.forms[*it].stem, its.forms[*it].pattern, its.forms[*it].form)) return true;
  }
  for (std::size_t e = 0; e < endings.size(); ++e) {
    for (std::size_t r = 0; r < endings[e].rules.size(); ++r) {
      const EndingRule& rule = endings[e].rules[r];
      if (w.size() < rule.right.size() || w.substr(w.size() - rule.right.size()) != rule.right) continue;
      const std::string stem = std::string(w.substr(0, w.size() - rule.right.size())) + rule.left;
      const GivenWords::Stem* there = its.find(stem);
      if (there == nullptr || form_by(endings[e], stem) != w) continue;
      // (two rules may take a word back to the same stem: the first says it)
      bool said = false;
      for (std::size_t q = 0; q < r && !said; ++q) {
        const EndingRule& other = endings[e].rules[q];
        said = w.size() >= other.right.size() && w.substr(w.size() - other.right.size()) == other.right &&
               std::string(w.substr(0, w.size() - other.right.size())) + other.left == stem;
      }
      if (said) continue;
      for (std::uint32_t i = there->first; i < there->first + there->count; ++i) {
        const std::vector<FormOf>& forms = patterns[its.uses[i].pattern].forms;
        for (std::uint32_t k = 0; k < forms.size(); ++k) {
          if (forms[k].ending == static_cast<std::int32_t>(e) && !its.writes(its.uses[i], k) && say(there->word, its.uses[i].pattern, k)) return true;
        }
      }
    }
  }
  return false;
}

std::vector<Look> GrammarParts::look_up(std::string_view w) const {
  std::vector<Look> out;
  if (const std::vector<std::uint32_t>* listed = find(w)) {
    for (const std::uint32_t e : *listed) out.push_back(Look{entries[e].name, definition_of.at(entries[e].root), std::string(w), -1});
  }
  each_form(w, [&](std::string_view stem, std::uint32_t p, std::uint32_t k) {
    const FormOf& f = patterns[p].forms[k];
    out.push_back(Look{std::string(w) + f.subscript, definition_of.at(f.root), std::string(stem), f.ending});
    return false;
  });
  return out;
}

// The classes from number `first` up to number `last` as one table of states, or, where it would be a large one, as two of
// half of them each.
void GrammarParts::scan_classes(std::size_t first, std::size_t last) {
  constexpr std::size_t kStates = 256, kStatesOfOne = 1U << 14;
  ClassScan c;
  std::vector<std::pair<std::size_t, bool>> of;  // per pattern its class, and whether it is a negated one
  for (std::size_t i = first; i < last; ++i) {
    for (const Pattern& p : classes[i].patterns) {
      try {
        c.scan.add(p.text);
      } catch (const std::invalid_argument&) {
        throw std::runtime_error("the regex of " + classes[i].name + " is not one this reader reads: /" + p.text + "/");
      }
      of.emplace_back(i, p.negated);
    }
  }
  try {
    c.scan.build(last - first == 1 ? kStatesOfOne : kStates);
  } catch (const std::length_error&) {
    if (last - first == 1) throw std::runtime_error("the regexes of " + classes[first].name + " are too many states for this reader");
    scan_classes(first, first + (last - first) / 2);
    scan_classes(first + (last - first) / 2, last);
    return;
  }
  for (const std::vector<std::uint32_t>& found : c.scan.found()) {
    std::int32_t is = -1;
    for (std::size_t k = 0; k < found.size() && is < 0; ++k) {
      const std::size_t i = of[found[k]].first;
      const bool barred = std::any_of(found.begin(), found.end(), [&](std::uint32_t q) { return of[q] == std::make_pair(i, true); });
      if (!barred && find(classes[i].name) != nullptr) is = static_cast<std::int32_t>(i);
    }
    c.of.push_back(is);
  }
  class_scans.push_back(std::move(c));
}

namespace {
bool any_of_patterns(const std::vector<std::string>& patterns, const std::string& label) {
  for (const std::string& p : patterns) {
    if (of_pattern(p, label)) return true;
  }
  return false;
}
}  // namespace

// The checks of a whole linkage (the link grammar's post-processing). The links that start a domain each gather the
// links reachable from one of their ends, not going back past the other: a domain from its right word without passing
// its left one (DOMAIN_STARTER_LINKS); with the left one (URFL_DOMAIN_STARTER_LINKS, the link itself in it); from its
// left word to the right, short of its right word (URFL_ONLY_DOMAIN_STARTER_LINKS); from its left word, without passing
// its right one (LEFT_DOMAIN_STARTER_LINKS). A link of RESTRICTED_LINKS back to the left of the root is not followed.
// Each link belongs to the smallest domain that holds it. Then: a link of a rule needs one of the rule's links in the
// linkage, and in its domain (CONTAINS_ONE_RULES); a link bars the rule's links from its domain (CONTAINS_NONE_RULES);
// a link that must form a cycle has its ends linked without it (FORM_A_CYCLE_RULES); and no link of a domain of a
// bounded type reaches left of the domain's root (BOUNDED_RULES).
LabelFacts GrammarParts::facts_of(const std::string& label) const {
  LabelFacts f;
  for (const Rule& r : rules) {
    f.trigger.push_back(of_pattern(r.trigger, label));
    f.required.push_back(any_of_patterns(r.required, label));
  }
  for (const Rule& r : bars) {
    f.bar_trigger.push_back(of_pattern(r.trigger, label));
    f.bar_required.push_back(any_of_patterns(r.required, label));
  }
  for (const std::vector<std::string>& c : cycles) f.cycle.push_back(any_of_patterns(c, label));
  f.ignored = any_of_patterns(ignored, label);
  f.starter = any_of_patterns(starters, label);
  f.contained = any_of_patterns(contained, label);
  f.urfl = any_of_patterns(urfl_starters, label);
  f.urfl_only = any_of_patterns(urfl_only_starters, label);
  f.left = any_of_patterns(left_starters, label);
  f.restricted = any_of_patterns(restricted, label);
  for (const auto& [pattern, type] : domain_types) {
    if (of_pattern(pattern, label)) {
      f.type = type;
      break;
    }
  }
  return f;
}

bool GrammarParts::acceptable(const std::vector<std::pair<int, int>>& ends, const std::vector<const LabelFacts*>& labels, int words) const {
  const std::size_t n = ends.size();
  for (std::size_t r = 0; r < rules.size(); ++r) {
    bool has = false, met = false;
    for (std::size_t i = 0; i < n && !has; ++i) has = labels[i]->trigger[r];
    if (!has) continue;
    for (std::size_t i = 0; i < n && !met; ++i) met = labels[i]->required[r];
    if (!met) return false;
  }
  struct Adj {
    int word;
    std::size_t link;
  };
  std::vector<std::vector<Adj>> adj(static_cast<std::size_t>(words));
  std::vector<bool> skip(n, false);
  for (std::size_t i = 0; i < n; ++i) {
    if (labels[i]->ignored) {
      skip[i] = true;
      continue;
    }
    adj[static_cast<std::size_t>(ends[i].first)].push_back(Adj{ends[i].second, i});
    adj[static_cast<std::size_t>(ends[i].second)].push_back(Adj{ends[i].first, i});
  }
  struct Domain {
    std::size_t start = 0;
    char type = 0;
    std::vector<std::size_t> links;
  };
  std::vector<Domain> domains;
  std::vector<bool> seen(static_cast<std::size_t>(words), false);
  const auto barred_back = [&](const Adj& a, int root, int w) { return a.word < root && a.word < w && labels[a.link]->restricted; };
  // kind 0: from the right word, never through the root; 1: with the root, not leaving it leftwards; 2: from the root,
  // short of the right word; the links to the left of each word reached are gathered (from the root too for kind 0).
  const std::function<void(int, int, int, std::size_t, int)> walk = [&](int w, int root, int right, std::size_t start, int kind) {
    seen[static_cast<std::size_t>(w)] = true;
    for (const Adj& a : adj[static_cast<std::size_t>(w)]) {
      if (a.word < w && a.link != start && (kind == 0 || w != root)) domains.back().links.push_back(a.link);
    }
    for (const Adj& a : adj[static_cast<std::size_t>(w)]) {
      if (seen[static_cast<std::size_t>(a.word)] || barred_back(a, root, w)) continue;
      if (kind == 0 && a.word == root) continue;
      if (kind == 1 && w == root && a.word < w) continue;
      if (kind == 2 && w == root && (a.word >= right || a.word < root)) continue;
      walk(a.word, root, right, start, kind);
    }
  };
  for (std::size_t i = 0; i < n; ++i) {
    if (skip[i]) continue;
    const int l = ends[i].first, r = ends[i].second;
    const auto begin = [&]() {
      domains.push_back(Domain{i, labels[i]->type, {}});
      std::fill(seen.begin(), seen.end(), false);
    };
    if (labels[i]->starter) {
      begin();
      if (labels[i]->contained) domains.back().links.push_back(i);
      walk(r, l, 0, i, 0);
    } else if (labels[i]->urfl) {
      begin();
      domains.back().links.push_back(i);
      walk(r, l, 0, i, 1);
    } else if (labels[i]->urfl_only) {
      begin();
      walk(l, l, r, i, 2);
    } else if (labels[i]->left) {
      begin();
      seen[static_cast<std::size_t>(l)] = true;
      for (const Adj& a : adj[static_cast<std::size_t>(l)]) {
        if (a.word < l && a.link != i) domains.back().links.push_back(a.link);
      }
      for (const Adj& a : adj[static_cast<std::size_t>(l)]) {
        if (!seen[static_cast<std::size_t>(a.word)] && a.word != r) walk(a.word, r, 0, i, 0);
      }
    }
  }
  std::stable_sort(domains.begin(), domains.end(), [](const Domain& a, const Domain& b) { return a.links.size() < b.links.size(); });
  // Each link's group: the smallest domain that holds it.
  std::vector<std::vector<std::size_t>> group(domains.size());
  for (std::size_t i = 0; i < n; ++i) {
    for (std::size_t d = 0; d < domains.size(); ++d) {
      if (std::find(domains[d].links.begin(), domains[d].links.end(), i) != domains[d].links.end()) {
        group[d].push_back(i);
        break;
      }
    }
  }
  const auto group_has = [&](const std::vector<std::size_t>& g, const std::vector<bool> LabelFacts::*which, std::size_t r) {
    for (const std::size_t i : g) {
      if ((labels[i]->*which)[r]) return true;
    }
    return false;
  };
  for (std::size_t r = 0; r < rules.size(); ++r) {
    for (const auto& g : group) {
      if (group_has(g, &LabelFacts::trigger, r) && !group_has(g, &LabelFacts::required, r)) return false;
    }
  }
  for (std::size_t r = 0; r < bars.size(); ++r) {
    for (const auto& g : group) {
      if (group_has(g, &LabelFacts::bar_trigger, r) && group_has(g, &LabelFacts::bar_required, r)) return false;
    }
  }
  for (std::size_t c = 0; c < cycles.size(); ++c) {
    for (std::size_t i = 0; i < n; ++i) {
      if (!labels[i]->cycle[c]) continue;
      const int a = ends[i].first, b = ends[i].second;
      std::fill(seen.begin(), seen.end(), false);
      std::vector<int> stack{a};
      seen[static_cast<std::size_t>(a)] = true;
      while (!stack.empty()) {
        const int w = stack.back();
        stack.pop_back();
        for (const Adj& x : adj[static_cast<std::size_t>(w)]) {
          if ((w == a && x.word == b) || (w == b && x.word == a) || seen[static_cast<std::size_t>(x.word)]) continue;
          seen[static_cast<std::size_t>(x.word)] = true;
          stack.push_back(x.word);
        }
      }
      if (!seen[static_cast<std::size_t>(b)]) return false;
    }
  }
  for (const char type : bounded) {
    for (const Domain& d : domains) {
      if (d.type != type) continue;
      const int root = ends[d.start].first;
      for (const std::size_t i : d.links) {
        if (ends[i].first < root) return false;
      }
    }
  }
  return true;
}


Grammar::Grammar() : p_(std::make_unique<GrammarParts>()) {}
Grammar::~Grammar() = default;
Grammar::Grammar(Grammar&&) noexcept = default;
Grammar& Grammar::operator=(Grammar&&) noexcept = default;

Grammar Grammar::compile(const std::map<std::string, std::string>& files, const std::string& language) {
  Grammar g;
  Compiler(*g.p_, files, language).run();
  try {
    g.p_->digest = hash_bytes(g.save());
    g.p_->prepare();
  } catch (const std::runtime_error& e) {
    throw std::invalid_argument(e.what());
  }
  return g;
}

namespace {
constexpr char kMagic[] = "conforma link grammar 1\n";
constexpr char kWithPatterns[] = "conforma link grammar 2\n";  // the patterns after the rest
constexpr char kWords[] = "conforma link words 1\n";
}

std::string Grammar::save() const {
  const GrammarParts& g = *p_;
  Writer w;
  const bool with_patterns = !g.endings.empty() || !g.patterns.empty();
  w.out.append(with_patterns ? kWithPatterns : kMagic);
  w.f32(g.max_cost);
  w.text(g.empty_connector);
  w.var(static_cast<std::uint64_t>(g.short_length));
  w.var(g.uppers.size());
  for (const std::string& u : g.uppers) w.text(u);
  w.var(g.cons.size());
  for (const Con& c : g.cons) {
    w.text(c.name);
    w.u8(c.hd);
    w.var(c.upper);
    w.text(c.lower);
    w.u8(c.limit);
  }
  w.var(g.nodes.size());
  for (const Node& n : g.nodes) {
    w.u8(n.type);
    if (n.type == kCon) {
      w.u8(n.dir == '+' ? 1 : 0);
      w.u8(n.multi ? 1 : 0);
      w.var(n.con);
    } else {
      w.var(n.first);
      w.var(n.count);
    }
    w.f32(n.cost);
  }
  w.var(g.kids.size());
  for (const std::uint32_t k : g.kids) w.var(k);
  w.var(g.entries.size());
  for (const Entry& e : g.entries) {
    w.text(e.name);
    w.var(e.root);
  }
  std::vector<const std::pair<const std::string, std::vector<std::uint32_t>>*> words;
  for (const auto& kv : g.words) words.push_back(&kv);
  std::sort(words.begin(), words.end(), [](const auto* a, const auto* b) { return a->first < b->first; });
  w.var(words.size());
  for (const auto* kv : words) {
    w.text(kv->first);
    w.var(kv->second.size());
    for (const std::uint32_t e : kv->second) w.var(e);
  }
  w.var(g.classes.size());
  for (const WordClass& c : g.classes) {
    w.text(c.name);
    w.var(c.patterns.size());
    for (const Pattern& p : c.patterns) {
      w.u8(p.negated ? 1 : 0);
      w.text(p.text);
    }
  }
  for (const std::vector<std::string>* list : {&g.lpunc, &g.rpunc, &g.suffixes, &g.prefixes}) {
    w.var(list->size());
    for (const std::string& s : *list) w.text(s);
  }
  for (const std::vector<std::string>* list : {&g.quotes, &g.bullets}) {
    w.var(list->size());
    for (const std::string& x : *list) w.text(x);
  }
  w.var(g.mpunc.size());
  for (const Splitter& s : g.mpunc) {
    w.text(s.text);
    w.var(static_cast<std::uint64_t>(s.group + 1));
  }
  for (const std::vector<Rule>* list : {&g.rules, &g.bars}) {
    w.var(list->size());
    for (const Rule& r : *list) {
      w.text(r.trigger);
      w.var(r.required.size());
      for (const std::string& q : r.required) w.text(q);
    }
  }
  w.var(g.cycles.size());
  for (const auto& c : g.cycles) {
    w.var(c.size());
    for (const std::string& x : c) w.text(x);
  }
  for (const std::vector<std::string>* list : {&g.starters, &g.urfl_starters, &g.urfl_only_starters, &g.left_starters, &g.contained, &g.ignored, &g.restricted}) {
    w.var(list->size());
    for (const std::string& x : *list) w.text(x);
  }
  w.var(g.domain_types.size());
  for (const auto& [pattern, type] : g.domain_types) {
    w.text(pattern);
    w.u8(static_cast<std::uint8_t>(type));
  }
  w.text(g.bounded);
  if (!with_patterns) return w.out;
  w.text(g.vowels);
  w.var(g.endings.size());
  for (const Ending& e : g.endings) {
    w.text(e.name);
    w.var(e.rules.size());
    for (const EndingRule& r : e.rules) w.text(r.text);
  }
  w.var(g.patterns.size());
  for (const StemPattern& p : g.patterns) {
    w.text(p.name);
    w.var(p.forms.size());
    for (const FormOf& f : p.forms) {
      w.var(static_cast<std::uint64_t>(f.ending + 1));
      w.text(f.subscript);
      w.var(f.root);
    }
  }
  for (const StemPattern& p : g.patterns) {
    w.var(p.last.size());
    for (const std::uint32_t root : p.last) w.var(root);
  }
  w.var(g.phrase.size());
  for (const std::uint32_t root : g.phrase) w.var(root);
  return w.out;
}

Grammar Grammar::load(std::string_view bytes) {
  Grammar out;
  GrammarParts& g = *out.p_;
  Reader r{bytes};
  const std::size_t magic = std::strlen(kMagic);
  const bool with_patterns = bytes.substr(0, magic) == std::string_view(kWithPatterns, magic);
  if (!with_patterns && bytes.substr(0, magic) != std::string_view(kMagic, magic)) r.bad("it does not begin as one");
  r.at = magic;
  g.max_cost = r.f32();
  g.empty_connector = r.text();
  g.short_length = static_cast<int>(r.count(254));
  g.uppers.resize(r.count(bytes.size()));
  for (std::string& u : g.uppers) u = r.text();
  g.cons.resize(r.count(bytes.size()));
  for (Con& c : g.cons) {
    c.name = r.text();
    c.hd = r.u8();
    c.upper = r.below(g.uppers.size());
    c.lower = r.text();
    c.limit = r.u8();
  }
  g.nodes.resize(r.count(bytes.size()));
  for (Node& n : g.nodes) {
    n.type = r.u8();
    if (n.type == kCon) {
      n.dir = r.u8() != 0 ? '+' : '-';
      n.multi = r.u8() != 0;
      n.con = r.below(g.cons.size());
    } else if (n.type == kAnd || n.type == kOr) {
      n.first = static_cast<std::uint32_t>(r.var());
      n.count = static_cast<std::uint32_t>(r.var());
    } else {
      r.bad("a formula of no kind");
    }
    n.cost = r.f32();
  }
  g.kids.resize(r.count(bytes.size()));
  for (std::uint32_t& k : g.kids) k = r.below(g.nodes.size());
  for (const Node& n : g.nodes) {
    if (n.type != kCon && (n.first > g.kids.size() || n.count > g.kids.size() - n.first)) r.bad("a formula's operands out of range");
  }
  g.entries.resize(r.count(bytes.size()));
  for (Entry& e : g.entries) {
    e.name = r.text();
    e.root = r.below(g.nodes.size());
  }
  const std::size_t words = r.count(bytes.size());
  g.words.reserve(words);
  for (std::size_t i = 0; i < words; ++i) {
    std::string w = r.text();
    std::vector<std::uint32_t> es(r.count(bytes.size()));
    for (std::uint32_t& e : es) e = r.below(g.entries.size());
    g.words.emplace(std::move(w), std::move(es));
  }
  g.classes.resize(r.count(bytes.size()));
  for (WordClass& c : g.classes) {
    c.name = r.text();
    c.patterns.resize(r.count(bytes.size()));
    for (Pattern& p : c.patterns) {
      p.negated = r.u8() != 0;
      p.text = r.text();
    }
  }
  for (std::vector<std::string>* list : {&g.lpunc, &g.rpunc, &g.suffixes, &g.prefixes}) {
    list->resize(r.count(bytes.size()));
    for (std::string& s : *list) s = r.text();
  }
  for (std::vector<std::string>* list : {&g.quotes, &g.bullets}) {
    list->resize(r.count(bytes.size()));
    for (std::string& x : *list) x = r.text();
  }
  g.mpunc.resize(r.count(bytes.size()));
  for (Splitter& s : g.mpunc) {
    s.text = r.text();
    s.group = static_cast<int>(r.count(1000)) - 1;
  }
  for (std::vector<Rule>* list : {&g.rules, &g.bars}) {
    list->resize(r.count(bytes.size()));
    for (Rule& rule : *list) {
      rule.trigger = r.text();
      rule.required.resize(r.count(bytes.size()));
      for (std::string& q : rule.required) q = r.text();
    }
  }
  g.cycles.resize(r.count(bytes.size()));
  for (auto& c : g.cycles) {
    c.resize(r.count(bytes.size()));
    for (std::string& x : c) x = r.text();
  }
  for (std::vector<std::string>* list : {&g.starters, &g.urfl_starters, &g.urfl_only_starters, &g.left_starters, &g.contained, &g.ignored, &g.restricted}) {
    list->resize(r.count(bytes.size()));
    for (std::string& x : *list) x = r.text();
  }
  g.domain_types.resize(r.count(bytes.size()));
  for (auto& [pattern, type] : g.domain_types) {
    pattern = r.text();
    type = static_cast<char>(r.u8());
  }
  g.bounded = r.text();
  if (with_patterns) {
    g.vowels = r.text();
    g.endings.resize(r.count(bytes.size()));
    for (Ending& e : g.endings) {
      e.name = r.text();
      for (std::size_t n = r.count(bytes.size()); n > 0; --n) {
        if (!ending_rule(r.text(), e)) r.bad("a rule of an ending that is none");
      }
    }
    g.patterns.resize(r.count(bytes.size()));
    for (StemPattern& p : g.patterns) {
      p.name = r.text();
      p.forms.resize(r.count(bytes.size()));
      for (FormOf& f : p.forms) {
        f.ending = static_cast<std::int32_t>(r.below(g.endings.size() + 1)) - 1;
        f.subscript = r.text();
        f.root = r.below(g.nodes.size());
      }
    }
    for (StemPattern& p : g.patterns) {
      p.last.resize(r.count(kPhraseWords));
      for (std::uint32_t& root : p.last) root = r.below(g.nodes.size());
    }
    g.phrase.resize(r.count(kPhraseWords));
    for (std::uint32_t& root : g.phrase) root = r.below(g.nodes.size());
    for (const StemPattern& p : g.patterns) {
      if (p.last.size() > g.phrase.size() || (!p.last.empty() && p.forms.size() != 1)) r.bad("a phrase without its links");
    }
  }
  if (r.at != bytes.size()) r.bad("bytes after the grammar");
  // A formula may not hold itself: its operands come before or after it, but walking down never meets it again.
  std::vector<std::uint8_t> state(g.nodes.size(), 0);
  std::vector<std::pair<std::uint32_t, std::uint32_t>> stack;
  for (std::uint32_t i = 0; i < g.nodes.size(); ++i) {
    if (state[i] != 0) continue;
    stack.push_back({i, 0});
    state[i] = 1;
    while (!stack.empty()) {
      auto& [id, k] = stack.back();
      const Node& n = g.nodes[id];
      if (n.type == kCon || k == n.count) {
        state[id] = 2;
        stack.pop_back();
        continue;
      }
      const std::uint32_t kid = g.kids[n.first + k++];
      if (state[kid] == 1) r.bad("a formula that holds itself");
      if (state[kid] == 0) {
        state[kid] = 1;
        stack.push_back({kid, 0});
      }
    }
  }
  g.digest = hash_bytes(bytes);
  g.prepare();
  return out;
}

// --- the words given to a grammar -----------------------------------------------------------------------------------

namespace {
// "ENDING: FORMS; ENDING: FORMS)", the forms of a stem that are written out.
void other_forms(Lexer& lx, const GrammarParts& g, const std::string& stem, StemUse& use) {
  Token t;
  const StemPattern& p = g.patterns[use.pattern];
  do {
    if (!lx.next(t) || t.special) lx.fail("expected an ending after '(' or ';'");
    std::size_t k = 0;
    while (k < p.forms.size() && (p.forms[k].ending < 0 || g.endings[static_cast<std::size_t>(p.forms[k].ending)].name != t.text)) ++k;
    if (k == p.forms.size()) lx.fail("the pattern " + p.name + " of " + stem + " has no form by " + t.text);
    if (!lx.next(t) || !t.special || t.text != ":") lx.fail("expected ':' and the forms of " + stem);
    const std::size_t before = use.other.size();
    while (lx.next(t) && !t.special) use.other.emplace_back(static_cast<std::uint32_t>(k), t.text);
    if (use.other.size() == before || !t.special) lx.fail("no form is written for " + stem);
  } while (t.text == ";");
  if (t.text != ")") lx.fail("expected ')', found " + t.text);
}

// A stem of several words as they stand in a text; a stem of one word, as it is.
std::vector<std::string> words_in(const std::string& stem) {
  std::vector<std::string> out;
  std::size_t at = 0;
  while (true) {
    const std::size_t cut = stem.find('_', at);
    out.push_back(stem.substr(at, cut == std::string::npos ? cut : cut - at));
    if (cut == std::string::npos) return out;
    at = cut + 1;
  }
}

// Whether a pattern takes a stem of so many words.
bool takes_words(const StemPattern& p, const std::vector<std::string>& words) {
  if (words.size() == 1) return true;
  return words.size() - 1 <= p.last.size() && std::none_of(words.begin(), words.end(), [](const std::string& w) { return w.empty(); });
}
}  // namespace

std::string Grammar::words(const std::string& text) const {
  const GrammarParts& g = *p_;
  std::unordered_map<std::string_view, std::uint32_t> patterns;
  for (std::uint32_t i = 0; i < g.patterns.size(); ++i) patterns.emplace(g.patterns[i].name, i);
  std::map<std::string, std::vector<StemUse>, std::less<>> made;  // by their spelling
  Lexer lx(text, "words");
  Token t;
  while (lx.next(t)) {
    if (t.special) lx.fail("expected a pattern, found " + t.text);
    const auto p = patterns.find(t.text);
    if (p == patterns.end()) lx.fail("the grammar has no pattern " + t.text);
    if (!lx.next(t) || !t.special || t.text != ":") lx.fail("expected ':'");
    bool more = lx.next(t);
    while (more && !t.special) {
      const std::string stem = t.text;
      if (!takes_words(g.patterns[p->second], words_in(stem))) lx.fail("the pattern " + g.patterns[p->second].name + " takes no phrase like " + stem);
      StemUse use;
      use.pattern = p->second;
      more = lx.next(t);
      if (more && t.special && t.text == "(") {
        other_forms(lx, g, stem, use);
        more = lx.next(t);
      }
      made[stem].push_back(std::move(use));
    }
    if (!more || t.text != ";") lx.fail("expected a stem or ';'");
  }
  Writer w;
  w.out.append(kWords);
  w.var(g.digest);
  w.var(made.size());
  for (const auto& [stem, uses] : made) {
    w.text(stem);
    w.var(uses.size());
    for (const StemUse& u : uses) {
      w.var(u.pattern);
      w.var(u.other.size());
      for (const auto& [form, word] : u.other) {
        w.var(form);
        w.text(word);
      }
    }
  }
  return w.out;
}

std::string Grammar::give_words(std::string_view bytes) const {
  const GrammarParts& g = *p_;
  const std::uint64_t digest = hash_bytes(bytes);
  const auto same = [&](const GivenWords* there) {
    return there->digest == digest ? std::string() : std::string("the grammar has been given other words already");
  };
  if (const GivenWords* there = g.given.load(std::memory_order_acquire)) return same(there);
  auto made = std::make_unique<GivenWords>();
  made->digest = digest;
  made->bytes = std::string(bytes);
  Reader r{made->bytes};
  r.what = "the words of a link grammar";
  const std::size_t magic = std::strlen(kWords);
  if (bytes.substr(0, magic) != std::string_view(kWords, magic)) return "not the words of a link grammar: they do not begin as such";
  r.at = magic;
  try {
    if (r.var() != g.digest) return "the words are those of another link grammar";
    const std::size_t stems = r.count(bytes.size());
    made->stems.reserve(stems);
    made->uses.reserve(stems + stems / 8);
    std::size_t places = 16;
    while (places < 2 * stems) places *= 2;
    made->table.assign(places, 0);
    for (std::size_t i = 0; i < stems; ++i) {
      GivenWords::Stem s;
      s.word = r.view();
      if (i > 0 && !(made->stems.back().word < s.word)) r.bad("stems out of their order");
      s.first = static_cast<std::uint32_t>(made->uses.size());
      s.count = static_cast<std::uint32_t>(r.count(bytes.size()));
      const std::vector<std::string> words = s.word.find('_') == std::string_view::npos ? std::vector<std::string>() : words_in(std::string(s.word));
      for (std::uint32_t k = 0; k < s.count; ++k) {
        GivenWords::Use u;
        u.pattern = r.below(g.patterns.size());
        if (!words.empty()) {
          if (!takes_words(g.patterns[u.pattern], words)) r.bad("a phrase its pattern does not take");
          made->phrases[words[0]].push_back(Phrase{std::string(s.word), words, u.pattern});
        }
        u.first = static_cast<std::uint32_t>(made->forms.size());
        u.count = static_cast<std::uint32_t>(r.count(bytes.size()));
        for (std::uint32_t f = 0; f < u.count; ++f) {
          GivenWords::Form form;
          form.stem = s.word;
          form.pattern = u.pattern;
          form.form = r.below(g.patterns[u.pattern].forms.size());
          form.word = r.view();
          made->forms.push_back(form);
        }
        made->uses.push_back(u);
      }
      std::size_t at = SpellingHash{}(s.word) & (places - 1);
      while (made->table[at] != 0) at = (at + 1) & (places - 1);
      made->table[at] = static_cast<std::uint32_t>(i + 1);
      made->stems.push_back(s);
    }
    if (r.at != bytes.size()) r.bad("bytes after them");
  } catch (const std::runtime_error& e) {
    return e.what();
  }
  made->by_word.resize(made->forms.size());
  for (std::uint32_t i = 0; i < made->by_word.size(); ++i) made->by_word[i] = i;
  std::stable_sort(made->by_word.begin(), made->by_word.end(), [&made](std::uint32_t a, std::uint32_t b) { return made->forms[a].word < made->forms[b].word; });
  const GivenWords* none = nullptr;
  if (g.given.compare_exchange_strong(none, made.get(), std::memory_order_acq_rel, std::memory_order_acquire)) {
    made.release();
    return "";
  }
  return same(none);
}

std::size_t Grammar::word_count() const {
  std::size_t n = p_->words.size();
  if (const GivenWords* more = p_->given.load(std::memory_order_acquire)) {
    for (const GivenWords::Stem& s : more->stems) n += p_->find(s.word) == nullptr ? 1 : 0;
  }
  return n;
}
std::size_t Grammar::entry_count() const {
  std::size_t n = p_->entries.size();
  if (const GivenWords* more = p_->given.load(std::memory_order_acquire)) {
    for (const GivenWords::Use& u : more->uses) n += p_->patterns[u.pattern].forms.size();
  }
  return n;
}
std::vector<std::string> Grammar::link_names() const { return p_->uppers; }

std::vector<std::string> Grammar::entries_of(const std::string& word) const {
  std::vector<std::string> out;
  for (const Look& l : p_->look_up(word)) {
    if (std::find(out.begin(), out.end(), l.entry) == out.end()) out.push_back(l.entry);
  }
  return out;
}

std::string Grammar::lookup(const std::string& word) const {
  Writer w;
  const std::vector<Look> all = p_->look_up(word);
  w.var(all.size());
  for (const Look& l : all) {
    w.text(l.entry);
    w.text(l.stem);
    w.text(l.ending < 0 ? std::string_view() : std::string_view(p_->endings[static_cast<std::size_t>(l.ending)].name));
    w.integer(l.def);
  }
  return w.out;
}

std::int64_t Grammar::stem(const std::string& word) const {
  const GivenWords* its = p_->given.load(std::memory_order_acquire);
  const GivenWords::Stem* s = its == nullptr ? nullptr : its->find(word);
  return s == nullptr ? -1 : s - its->stems.data();
}

std::vector<std::string> Grammar::forms_by(const std::string& stem, const std::string& ending) const {
  std::vector<std::string> out;
  const GivenWords* its = p_->given.load(std::memory_order_acquire);
  const GivenWords::Stem* s = its == nullptr ? nullptr : its->find(stem);
  const auto say = [&out](std::string_view form) {
    if (std::find(out.begin(), out.end(), form) == out.end()) out.emplace_back(form);
  };
  for (std::uint32_t i = 0; s != nullptr && i < s->count; ++i) {
    const GivenWords::Use& u = its->uses[s->first + i];
    const std::vector<FormOf>& forms = p_->patterns[u.pattern].forms;
    for (std::uint32_t k = 0; k < forms.size(); ++k) {
      if ((forms[k].ending < 0 ? std::string_view() : std::string_view(p_->endings[static_cast<std::size_t>(forms[k].ending)].name)) != ending) continue;
      for (std::uint32_t f = u.first; f < u.first + u.count; ++f) {
        if (its->forms[f].form == k) say(its->forms[f].word);
      }
      if (!its->writes(u, k)) say(forms[k].ending < 0 ? stem : p_->form_by(p_->endings[static_cast<std::size_t>(forms[k].ending)], stem));
    }
  }
  return out;
}

std::string Grammar::phrases(const std::string& word) const {
  const GrammarParts& g = *p_;
  Writer w;
  const GivenWords* more = g.given.load(std::memory_order_acquire);
  const std::vector<Phrase>* from = nullptr;
  if (more != nullptr) {
    if (const auto it = more->phrases.find(word); it != more->phrases.end()) from = &it->second;
  }
  w.var(from == nullptr ? 0 : from->size());
  if (from == nullptr) return w.out;
  for (const Phrase& p : *from) {
    const std::size_t n = p.words.size();
    w.var(n);
    for (const std::string& x : p.words) w.text(x);
    w.var(n);
    for (std::size_t k = 0; k < n; ++k) {
      const bool last = k + 1 == n;
      const StemPattern& of = g.patterns[p.pattern];
      w.text(last ? p.stem + of.forms[0].subscript : p.words[k] + ".I");
      w.text(last ? p.stem : p.words[k]);
      w.text("");
      w.integer(g.definition_of.at(last ? of.last[n - 2] : g.phrase[k]));
    }
  }
  return w.out;
}

// --- reading --------------------------------------------------------------------------------------------------------

namespace {

/// A token where it stands in its text.
struct Tok {
  std::string_view text;
  std::size_t start = 0;
  std::size_t end = 0;
};

bool starts_with(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr(0, p.size()) == p; }
bool ends_with(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr(s.size() - p.size()) == p; }

/// A token after which a sentence may end: one made of full stops, question and exclamation marks and ellipses.
bool ends_sentence(std::string_view t) {
  if (t.empty()) return false;
  std::size_t i = 0;
  while (i < t.size()) {
    if (t[i] == '.' || t[i] == '?' || t[i] == '!') {
      ++i;
    } else if (t.compare(i, 3, "\xE2\x80\xA6") == 0 || t.compare(i, 3, "\xE3\x80\x82") == 0) {  // … 。
      i += 3;
    } else {
      return false;
    }
  }
  return true;
}

/// A token that closes what a sentence's end may be inside of: quotes and brackets.
bool closes(std::string_view t) {
  static const char* const kClosers[] = {")", "]", "}", "\"", "'", "\xE2\x80\x9D", "\xE2\x80\x99", "\xC2\xBB", "''"};
  for (const char* c : kClosers) {
    if (t == c) return true;
  }
  return false;
}

/// A token a sentence may begin with: a capital letter or a digit first, an opening quote or bracket, or a letter
/// outside ASCII.
bool may_begin(std::string_view t) {
  if (t.empty()) return false;
  const unsigned char c = static_cast<unsigned char>(t[0]);
  return is_upper(t[0]) || is_digit(t[0]) || c >= 0x80 || t[0] == '"' || t[0] == '(' || t[0] == '[' || t[0] == '\'';
}

}  // namespace

namespace {

/// The sentences of a text as the grammar's tokens: a line ends a sentence, and so does a token that ends one (with the
/// closing marks after it) when what follows may begin one.
std::vector<std::vector<Tok>> sentences_of(const GrammarParts& g, std::string_view text) {
  std::vector<std::vector<Tok>> found;
  // Is a token a word the grammar reads as it is (no punctuation to split off)?
  const auto known = [&](std::string_view t) {
    if (g.has_word(t)) return true;
    if (!t.empty() && is_upper(t[0]) && g.has_word(lower_ascii(t))) return true;
    return g.word_class(t) >= 0;
  };

  // The tokens of one run of characters without spaces.
  const auto split = [&](std::string_view chunk, std::size_t base, std::vector<Tok>& toks) {
    // Punctuation in the middle of the run splits it.
    std::vector<Tok> pieces;
    std::size_t from = 0;
    if (!known(chunk)) {
      std::size_t i = 1;
      while (i + 1 < chunk.size()) {
        std::size_t cut = 0, len = 0;
        for (std::size_t m = 0; m < g.mpunc.size() && len == 0; ++m) {
          if (g.mpunc[m].group >= 0) continue;
          const std::string& p = g.mpunc[m].text;
          if (i + p.size() < chunk.size() && chunk.compare(i, p.size(), p) == 0) {
            cut = i;
            len = p.size();
          }
        }
        if (len == 0) {
          ++i;
          continue;
        }
        if (cut > from) pieces.push_back(Tok{chunk.substr(from, cut - from), base + from, base + cut});
        pieces.push_back(Tok{chunk.substr(cut, len), base + cut, base + cut + len});
        from = cut + len;
        i = from + 1;
      }
    }
    if (from < chunk.size()) pieces.push_back(Tok{chunk.substr(from), base + from, base + chunk.size()});
    // Regex splitters: the capture group, inside the piece, is a token of its own.
    const std::vector<std::vector<std::uint32_t>>& found = g.mpunc_scan.found();
    for (std::size_t q = 0; q < g.mpunc_numbers.size(); ++q) {
      const std::size_t m = g.mpunc_numbers[q];
      const auto has = [&](std::string_view t) {
        const std::vector<std::uint32_t>& in = found[g.mpunc_scan.scan(t)];
        return std::find(in.begin(), in.end(), static_cast<std::uint32_t>(q)) != in.end();
      };
      std::vector<Tok> next;
      for (const Tok& p : pieces) {
        Tok rest = p;
        while (has(rest.text) && !known(rest.text)) {
          std::cmatch mt;
          if (!std::regex_search(rest.text.data(), rest.text.data() + rest.text.size(), mt, g.mpunc_patterns[m])) break;
          const std::size_t gi = static_cast<std::size_t>(g.mpunc[m].group);
          if (gi >= mt.size() || !mt[gi].matched) break;
          const std::size_t s = static_cast<std::size_t>(mt.position(static_cast<long>(gi)));
          const std::size_t l = static_cast<std::size_t>(mt.length(static_cast<long>(gi)));
          if (s == 0 || s + l >= rest.text.size() || l == 0) break;
          next.push_back(Tok{rest.text.substr(0, s), rest.start, rest.start + s});
          next.push_back(Tok{rest.text.substr(s, l), rest.start + s, rest.start + s + l});
          rest = Tok{rest.text.substr(s + l), rest.start + s + l, rest.end};
        }
        next.push_back(rest);
      }
      pieces = std::move(next);
    }
    // Punctuation and affixes at the ends come off, until the rest is a word the grammar reads.
    for (const Tok& p : pieces) {
      std::vector<Tok> front, back;
      Tok w = p;
      for (int guard = 0; guard < 64 && !known(w.text); ++guard) {
        bool cut = false;
        for (const std::string& a : g.lpunc) {
          if (w.text.size() > a.size() && starts_with(w.text, a)) {
            front.push_back(Tok{w.text.substr(0, a.size()), w.start, w.start + a.size()});
            w = Tok{w.text.substr(a.size()), w.start + a.size(), w.end};
            cut = true;
            break;
          }
        }
        if (cut) continue;
        for (const std::vector<std::string>* list : {&g.rpunc, &g.suffixes}) {
          for (const std::string& a : *list) {
            if (w.text.size() > a.size() && ends_with(w.text, a)) {
              back.insert(back.begin(), Tok{w.text.substr(w.text.size() - a.size()), w.end - a.size(), w.end});
              w = Tok{w.text.substr(0, w.text.size() - a.size()), w.start, w.end - a.size()};
              cut = true;
              break;
            }
          }
          if (cut) break;
        }
        if (cut) continue;
        for (const std::string& a : g.prefixes) {
          if (w.text.size() > a.size() && starts_with(w.text, a)) {
            front.push_back(Tok{w.text.substr(0, a.size()), w.start, w.start + a.size()});
            w = Tok{w.text.substr(a.size()), w.start + a.size(), w.end};
            cut = true;
            break;
          }
        }
        if (!cut) break;
      }
      toks.insert(toks.end(), front.begin(), front.end());
      toks.push_back(w);
      toks.insert(toks.end(), back.begin(), back.end());
    }
  };

  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    // The tokens of the line.
    std::vector<Tok> toks;
    std::size_t i = at;
    while (i < end) {
      while (i < end && (is_space(text[i]) || (static_cast<unsigned char>(text[i]) == 0xC2 && i + 1 < end && static_cast<unsigned char>(text[i + 1]) == 0xA0))) {
        i += static_cast<unsigned char>(text[i]) == 0xC2 ? 2 : 1;
      }
      const std::size_t from = i;
      while (i < end && !is_space(text[i]) && !(static_cast<unsigned char>(text[i]) == 0xC2 && i + 1 < end && static_cast<unsigned char>(text[i + 1]) == 0xA0)) ++i;
      if (i > from) split(text.substr(from, i - from), from, toks);
    }
    // Its sentences.
    std::vector<Tok> current;
    for (std::size_t k = 0; k < toks.size(); ++k) {
      current.push_back(toks[k]);
      if (!ends_sentence(toks[k].text)) continue;
      std::size_t j = k + 1;
      while (j < toks.size() && closes(toks[j].text)) current.push_back(toks[j++]);
      const bool initial = k > 0 && toks[k - 1].text.size() == 1 && is_upper(toks[k - 1].text[0]) && toks[k].text == ".";
      if ((j == toks.size() || may_begin(toks[j].text)) && !initial) {
        found.push_back(std::move(current));
        current.clear();
      }
      k = j - 1;
    }
    if (!current.empty()) found.push_back(std::move(current));
    at = end + 1;
  }
  return found;
}


}  // namespace

std::vector<std::vector<LinkToken>> Grammar::sentences(std::string_view text) const {
  std::vector<std::vector<LinkToken>> out;
  for (const std::vector<Tok>& toks : sentences_of(*p_, text)) {
    std::vector<LinkToken> s;
    s.reserve(toks.size());
    for (const Tok& t : toks) s.push_back(LinkToken{std::string(t.text), t.start, t.end});
    out.push_back(std::move(s));
  }
  return out;
}

bool Grammar::acceptable(int words, const std::vector<std::pair<int, int>>& ends, const std::vector<std::string>& labels) const {
  if (ends.size() != labels.size() || words < 0) return false;
  for (const std::pair<int, int>& e : ends) {
    if (e.first < 0 || e.second >= words || e.first >= e.second) return false;
  }
  // What each link name is to the knowledge file's checks, kept by each thread for the grammar it last checked with:
  // a reading checks linkage after linkage with the same few names.
  thread_local std::uint64_t kept_for = 0;
  thread_local std::unordered_map<std::string, LabelFacts> facts;
  if (kept_for != p_->serial || facts.size() > (std::size_t{1} << 16)) {
    facts.clear();
    kept_for = p_->serial;
  }
  std::vector<const LabelFacts*> of;
  of.reserve(labels.size());
  for (const std::string& l : labels) {
    auto it = facts.find(l);
    if (it == facts.end()) it = facts.emplace(l, p_->facts_of(l)).first;
    of.push_back(&it->second);
  }
  return p_->acceptable(ends, of, words);
}




// --- loaded grammars ------------------------------------------------------------------------------------------------

namespace {
struct Installed {
  std::string name;
  std::uint64_t digest = 0;
  std::size_t size = 0;
  Grammar grammar;
  const Installed* next = nullptr;
};
// The newest grammar loaded; each points to the one loaded before it. Never freed: a program loads few, and a reader
// may hold one while another is loaded.
std::atomic<const Installed*> g_installed{nullptr};

const Installed* find_installed(std::string_view name) {
  for (const Installed* x = g_installed.load(std::memory_order_acquire); x != nullptr; x = x->next) {
    if (x->name == name) return x;
  }
  return nullptr;
}
}  // namespace

std::string install(const std::string& name, std::string_view bytes) {
  const std::uint64_t digest = hash_bytes(bytes);
  const auto same = [&](const Installed* x) -> std::string {
    if (x->digest == digest && x->size == bytes.size()) return "";
    return "the name `" + name + "` holds another link grammar already";
  };
  if (const Installed* x = find_installed(name)) return same(x);
  auto* made = new Installed;
  try {
    made->grammar = Grammar::load(bytes);
  } catch (const std::exception& e) {
    delete made;
    return e.what();
  }
  made->name = name;
  made->digest = digest;
  made->size = bytes.size();
  const Installed* head = g_installed.load(std::memory_order_acquire);
  while (true) {
    for (const Installed* x = head; x != nullptr; x = x->next) {
      if (x->name == name) {
        delete made;
        return same(x);
      }
    }
    made->next = head;
    if (g_installed.compare_exchange_weak(head, made, std::memory_order_acq_rel, std::memory_order_acquire)) return "";
  }
}

std::string install_words(std::string_view name, std::string_view bytes) {
  const Installed* x = find_installed(name);
  if (x == nullptr) return "no link grammar is loaded under the name `" + std::string(name) + "`";
  return x->grammar.give_words(bytes);
}

const Grammar* installed(std::string_view name) {
  const Installed* x = find_installed(name);
  return x == nullptr ? nullptr : &x->grammar;
}

std::string pack_tokens(const std::vector<std::vector<LinkToken>>& sentences) {
  Writer w;
  w.var(sentences.size());
  for (const std::vector<LinkToken>& s : sentences) {
    w.var(s.size());
    for (const LinkToken& t : s) {
      w.text(t.form);
      w.integer(static_cast<std::int64_t>(t.start));
      w.integer(static_cast<std::int64_t>(t.end));
    }
  }
  return w.out;
}


std::string Grammar::class_of(const std::string& word) const {
  const std::int32_t i = p_->word_class(word);
  return i < 0 ? std::string() : p_->classes[static_cast<std::size_t>(i)].name;
}

std::string Grammar::dictionary() const {
  const GrammarParts& g = *p_;
  Writer w;
  w.var(g.uppers.size());
  for (const std::string& u : g.uppers) w.text(u);
  w.var(g.cons.size());
  for (const Con& c : g.cons) {
    w.text(c.name);
    w.integer(static_cast<std::int64_t>(c.upper));
    w.text(c.lower);
    w.text(c.hd == 0 ? std::string() : std::string(1, static_cast<char>(c.hd)));
    w.integer(c.limit == kUnlimited ? -1 : static_cast<std::int64_t>(c.limit == 0 ? g.short_length : c.limit));
  }
  w.var(g.nodes.size());
  for (const Node& n : g.nodes) {
    w.integer(n.type);
    w.integer(n.type == kCon ? (n.dir == '+' ? 1 : -1) : 0);
    w.u8(n.multi ? 1 : 0);
    w.f64(n.cost);
    w.integer(n.type == kCon ? static_cast<std::int64_t>(n.con) : -1);
    w.var(n.type == kCon ? 0 : n.count);
    if (n.type != kCon) {
      for (std::uint32_t i = 0; i < n.count; ++i) w.integer(static_cast<std::int64_t>(g.kids[n.first + i]));
    }
  }
  w.var(g.definitions.size());
  for (const std::uint32_t root : g.definitions) w.integer(static_cast<std::int64_t>(root));
  // The words and the stems by their spelling, each with its forms: what the entry adds to the spelling, its definition and its ending.
  const auto def = [&g](std::uint32_t root) { return static_cast<std::int64_t>(g.definition_of.at(root)); };
  static const GivenWords none;
  const GivenWords* more = g.given.load(std::memory_order_acquire);
  const GivenWords& given = more == nullptr ? none : *more;
  const auto ending = [&g](std::int32_t e) { return e < 0 ? std::string() : g.endings[static_cast<std::size_t>(e)].name; };
  std::vector<std::string_view> words;
  words.reserve(g.words.size() + given.stems.size());
  for (const auto& kv : g.words) words.push_back(kv.first);
  for (const GivenWords::Stem& s : given.stems) {
    if (g.find(s.word) == nullptr) words.push_back(s.word);
  }
  std::sort(words.begin(), words.end());
  const auto listed = [&](std::string_view word, std::string_view as) {
    const std::vector<std::uint32_t>* es = g.find(word);
    const GivenWords::Stem* stem = as == word ? given.find(word) : nullptr;
    std::size_t n = es == nullptr ? 0 : es->size();
    for (std::uint32_t i = 0; stem != nullptr && i < stem->count; ++i) n += g.patterns[given.uses[stem->first + i].pattern].forms.size();
    w.text(as);
    w.var(n);
    if (es != nullptr) {
      for (const std::uint32_t e : *es) {
        const std::string& name = g.entries[e].name;
        w.text(name.compare(0, as.size(), as) == 0 ? name.substr(as.size()) : "=" + name);
        w.integer(def(g.entries[e].root));
        w.text("");
      }
    }
    for (std::uint32_t i = 0; stem != nullptr && i < stem->count; ++i) {
      const StemPattern& of = g.patterns[given.uses[stem->first + i].pattern];
      const std::size_t words = static_cast<std::size_t>(std::count(word.begin(), word.end(), '_')) + 1;
      for (const FormOf& f : of.forms) {
        w.text(f.subscript);
        w.integer(def(words == 1 ? f.root : of.last[words - 2]));
        w.text(ending(f.ending));
      }
    }
  };
  w.var(words.size() + 3);
  for (const std::string_view word : words) listed(word, word);
  listed("LEFT-WALL", "=LEFT-WALL");
  listed("RIGHT-WALL", "=RIGHT-WALL");
  listed("<UNKNOWN-WORD>", "=UNKNOWN");
  // The endings with their rules, and the forms written out, each with its ending and its stem.
  w.var(g.endings.size());
  for (const Ending& e : g.endings) {
    w.text(e.name);
    w.var(e.rules.size());
    for (const EndingRule& r : e.rules) w.text(r.text);
  }
  std::vector<std::array<std::string, 3>> others;
  for (const GivenWords::Form& f : given.forms) {
    others.push_back({ending(g.patterns[f.pattern].forms[f.form].ending), std::string(f.word), std::string(f.stem)});
  }
  std::sort(others.begin(), others.end());
  others.erase(std::unique(others.begin(), others.end()), others.end());
  w.var(others.size());
  for (const std::array<std::string, 3>& o : others) {
    for (const std::string& x : o) w.text(x);
  }
  std::vector<std::int64_t> joins;
  for (std::size_t a = 0; a < g.cons.size(); ++a) {
    for (std::size_t b = 0; b < g.cons.size(); ++b) {
      if ((g.matches[a * g.stride + b / 64] >> (b % 64)) & 1U) {
        joins.push_back(static_cast<std::int64_t>(a));
        joins.push_back(static_cast<std::int64_t>(b));
      }
    }
  }
  w.var(joins.size());
  for (const std::int64_t x : joins) w.integer(x);
  w.f64(g.max_cost);
  w.integer(g.empty_con >= g.cons.size() ? -1 : static_cast<std::int64_t>(g.empty_con));
  const auto flags = [&w](const std::vector<bool>& xs, std::size_t n) {
    w.var(n);
    for (std::size_t i = 0; i < n; ++i) w.u8(i < xs.size() && xs[i] ? 1 : 0);
  };
  flags(g.empty_left, g.definitions.size());
  flags(g.common_entity, g.definitions.size());
  flags(g.entity, g.definitions.size());
  w.var(g.quotes.size());
  for (const std::string& q : g.quotes) w.text(q);
  w.var(g.bullets.size());
  for (const std::string& b : g.bullets) w.text(b);
  // The knowledge file's rules, each a line: what it is, then the names of links it is of.
  std::vector<std::string> rules;
  const auto line = [&rules](std::string what, const std::vector<std::string>& names) {
    for (const std::string& x : names) what += " " + x;
    rules.push_back(std::move(what));
  };
  for (const Rule& r : g.rules) line("needs " + r.trigger, r.required);
  for (const Rule& r : g.bars) line("bars " + r.trigger, r.required);
  line("starts", g.starters);
  line("holds", g.urfl_starters);
  line("between", g.urfl_only_starters);
  line("left", g.left_starters);
  line("inside", g.contained);
  line("ignored", g.ignored);
  std::vector<std::string> names;
  for (const std::vector<std::string>& c : g.cycles) names.insert(names.end(), c.begin(), c.end());
  line("loop", names);
  names.clear();
  for (const auto& [pattern, type] : g.domain_types) {
    names.push_back(pattern);
    names.emplace_back(1, type);
  }
  line("types", names);
  names.clear();
  for (const char type : g.bounded) names.emplace_back(1, type);
  line("bounded", names);
  w.var(rules.size());
  for (const std::string& x : rules) w.text(x);
  return w.out;
}



}  // namespace conforma::links
