// Synaptic - link grammars (include/synaptic/links.hpp): the text of a grammar, and of the words that fill its patterns,
// read into tables.
//
// What is here is read once, when a grammar is made: std:links puts the tables into a space (library/links.synaptic), and a
// text is read from that space alone.
#include "synaptic/links.hpp"

#include "byte_scan.hpp"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace synaptic::links {
namespace {

// --- bytes ----------------------------------------------------------------------------------------------------------

/// Values in the form `unpack` reads (docs/language.md).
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
  void texts(const std::vector<std::string>& xs) {
    var(xs.size());
    for (const std::string& x : xs) text(x);
  }
  void integers(const std::vector<std::int64_t>& xs) {
    var(xs.size());
    for (const std::int64_t x : xs) integer(x);
  }
  void flags(const std::vector<bool>& xs) {
    var(xs.size());
    for (const bool x : xs) u8(x ? 1 : 0);
  }
};

bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }
bool is_lower(char c) { return c >= 'a' && c <= 'z'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_alpha(char c) { return is_upper(c) || is_lower(c); }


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
  std::uint8_t limit = 0;  ///< the longest link it makes, in words; 0: the default (`kShortLength`), 255: any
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

/// An ending, and its rules as they are written ("?Cy>ies"): where a stem ends in what stands left of `>` after what the letters before
/// it ask for ('C' a letter that is no vowel, '?' any letter; '^' first: and nothing before that), what stands right of it takes its
/// place. The first rule that fits a stem makes the form.
struct Ending {
  std::string name;
  std::vector<std::string> rules;
};

/// A form the stems of a pattern have: by which ending ("": the stem itself), what its entry adds to its spelling (".n"), and
/// its formula.
struct FormOf {
  std::string ending;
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

/// A mark the affix file has cut from a word, of a kind ("left" of it, "right", "middle", ..).
struct Mark {
  std::string kind, text;
};

/// A mark told by what stands around it: `sets` are the characters it is found by, one after another, and those from `from` up to
/// `to` are the mark.
struct Cut {
  std::vector<std::bitset<256>> sets;
  std::size_t from = 0, to = 0;
};

constexpr int kShortLength = 16;  ///< the longest link of a connector no LENGTH-LIMIT names

/// What the files say.
struct Parts {
  std::vector<std::string> uppers;
  std::vector<Con> cons;
  std::vector<Node> nodes;
  std::vector<std::uint32_t> kids;
  std::vector<Entry> entries;
  std::unordered_map<std::string, std::vector<std::uint32_t>> words;
  // The patterns file (read_patterns): the letters that are vowels, the endings, and what forms a stem has.
  std::string vowels;
  std::vector<Ending> endings;
  std::vector<StemPattern> patterns;
  // What the words of a stem of several words link to one another by: the first of them, and each between the first and the last.
  std::vector<std::uint32_t> phrase;
  std::vector<WordClass> classes;
  // The affix file: the marks of each kind, the longest first where they are cut from a word's ends, and the quotation marks and
  // bullets, one character each: a capitalized word after one may be capitalized by convention.
  std::vector<Mark> marks;
  std::vector<Cut> cuts;
  // The knowledge file (read_knowledge): the rules that a link needs another, the rules that it
  // bars others, the links that must lie on a cycle, the domains, and the domain types that must be bounded.
  std::vector<Rule> rules, bars;
  std::vector<std::vector<std::string>> cycles;
  std::vector<std::string> starters, urfl_starters, urfl_only_starters, left_starters, contained, ignored;
  std::vector<std::pair<std::string, char>> domain_types;
  std::string bounded;
  float max_cost = 10.0F;
  // The dictionary's empty connector ("#define empty-connector ZZZ;"): the word before a word that can link left by it
  // may link to that word by it, at no cost. English uses it for quotation marks that stand anywhere.
  std::string empty_connector;
};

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

/// The most words a stem of the words given may have ("in_the_event_of" has four).
constexpr int kPhraseWords = 8;

class Compiler {
 public:
  Compiler(Parts& g, const std::map<std::string, std::string>& files, std::string language)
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
    std::map<std::string, std::uint32_t> patterns;
    std::set<std::string> endings;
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
        if (!endings.insert(e.name).second) lx.fail("the ending " + e.name + " a second time");
        special(":");
        std::string text;
        while (lx.next(t) && !(t.special && t.text == ";")) {
          if (t.special && t.text != "^") lx.fail("expected a rule LEFT>RIGHT, found " + t.text);
          text += t.text;
          if (t.special) continue;
          if (text.find('>') == std::string::npos) lx.fail("a rule is LEFT>RIGHT, not " + text);
          e.rules.push_back(std::move(text));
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
          if (endings.count(ending) == 0) lx.fail("no ending " + ending);
          f.ending = ending;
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
        if (of.forms.size() != 1 || !of.forms[0].ending.empty()) lx.fail("several words have no ending: the pattern " + name + " has other forms than the stem");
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

  // The affix file: "strings: CLASS+;" with the classes LPUNC, RPUNC, MPUNC, SUF, PRE, QUOTES and BULLETS (others are kept out). A mark
  // of the class MPUNC may be a regex with one group, "/regex/.\1": the group is the mark, and what stands around it tells it.
  void read_affixes() {
    static const std::map<std::string, std::string> kKinds = {{"LPUNC", "left"}, {"RPUNC", "right"},  {"MPUNC", "middle"}, {"SUF", "suffix"},
                                                              {"PRE", "prefix"}, {"QUOTES", "quote"}, {"BULLETS", "bullet"}};
    const std::string path = language_ + "/4.0.affix";
    const auto it = files_.find(path);
    if (it == files_.end()) return;
    Lexer lx(it->second, path);
    Token t;
    while (lx.next(t)) {
      std::vector<std::string> names;
      while (!(t.special && t.text == ":")) {
        if (t.special) lx.fail("expected an affix or ':', found " + t.text);
        if (!t.quoted && t.text.size() > 1 && t.text[0] == '/' && t.text[1] != '/' && files_.count(t.text.substr(1)) != 0) {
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
      const auto kind = kKinds.find(c);
      for (const std::string& n : names) {
        if (n.size() > 2 && n.front() == '/') {
          if (c != "MPUNC") lx.fail("an affix regex is read for MPUNC only: " + n);
          g_.cuts.push_back(cut_of(n, lx));
        } else if (kind == kKinds.end()) {
          continue;
        } else if (c == "QUOTES" || c == "BULLETS") {
          for (std::size_t i = 0; i < n.size();) {
            const unsigned char b = static_cast<unsigned char>(n[i]);
            const std::size_t len = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1;
            g_.marks.push_back(Mark{kind->second, n.substr(i, len)});
            i += len;
          }
        } else {
          g_.marks.push_back(Mark{kind->second, n});
        }
      }
    }
    std::stable_sort(g_.marks.begin(), g_.marks.end(), [](const Mark& a, const Mark& b) {
      return a.kind == b.kind && a.kind != "middle" && a.kind != "quote" && a.kind != "bullet" ? a.text.size() > b.text.size() : a.kind < b.kind;
    });
  }

  static Cut cut_of(const std::string& affix, const Lexer& lx) {
    const std::size_t close = affix.rfind("/.\\1");
    const std::size_t open = affix.find('('), shut = affix.find(')');
    if (close == std::string::npos || close + 4 != affix.size() || open == std::string::npos || shut == std::string::npos || shut < open) {
      lx.fail("an affix regex has one group and ends /.\\1: " + affix);
    }
    Cut out;
    try {
      const auto add = [&](std::size_t from, std::size_t to) {
        for (const std::bitset<256>& s : ByteScan::sets_of(std::string_view(affix).substr(from, to - from))) out.sets.push_back(s);
        return out.sets.size();
      };
      out.from = add(1, open);
      out.to = add(open + 1, shut);
      add(shut + 1, close);
    } catch (const std::invalid_argument& e) {
      lx.fail(std::string("an affix regex is characters and sets of them, one after another: ") + affix + " (" + e.what() + ")");
    }
    if (out.from == out.to) lx.fail("the group of an affix regex is empty: " + affix);
    return out;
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

  Parts& g_;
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

// --- the tables ----------------------------------------------------------------------------------------------------

/// The regexes of the classes from number `first` up to number `last` as one table of states, or, where it would be a large one, as
/// two of half of them each: how many states a character of each kind leads on from one to (`wide`), the kind of each byte, where each
/// state leads, and the class a word is of that ends in each state (-1: none), the first of those that has one of its patterns in the
/// word and none of its negated ones. A class the dictionary has no entry for is none.
void add_scans(const Parts& g, std::size_t first, std::size_t last, std::vector<std::string>& scans) {
  constexpr std::size_t kStates = 256, kStatesOfOne = 1U << 14;
  ByteScan scan;
  std::vector<std::pair<std::size_t, bool>> of;  // per pattern its class, and whether it is a negated one
  for (std::size_t i = first; i < last; ++i) {
    for (const Pattern& p : g.classes[i].patterns) {
      try {
        scan.add(p.text);
      } catch (const std::invalid_argument&) {
        throw std::invalid_argument("the regex of " + g.classes[i].name + " is not one this reader reads: /" + p.text + "/");
      }
      of.emplace_back(i, p.negated);
    }
  }
  try {
    scan.build(last - first == 1 ? kStatesOfOne : kStates);
  } catch (const std::length_error&) {
    if (last - first == 1) throw std::invalid_argument("the regexes of " + g.classes[first].name + " are too many states for this reader");
    add_scans(g, first, first + (last - first) / 2, scans);
    add_scans(g, first + (last - first) / 2, last, scans);
    return;
  }
  std::vector<std::int64_t> is;
  for (const std::vector<std::uint32_t>& found : scan.found()) {
    is.push_back(-1);
    for (std::size_t k = 0; k < found.size() && is.back() < 0; ++k) {
      const std::size_t i = of[found[k]].first;
      const bool barred = std::any_of(found.begin(), found.end(), [&](std::uint32_t q) { return of[q] == std::make_pair(i, true); });
      if (!barred && g.words.count(g.classes[i].name) != 0) is.back() = static_cast<std::int64_t>(i);
    }
  }
  std::vector<std::int64_t> says;
  for (const std::uint32_t set : scan.ends()) says.push_back(is[set]);
  Writer w;
  w.integer(static_cast<std::int64_t>(scan.wide()));
  w.integers({scan.groups().begin(), scan.groups().end()});
  w.integers({scan.table().begin(), scan.table().end()});
  w.integers(says);
  scans.push_back(std::move(w.out));
}

/// The definitions: the formulas the entries and the forms of the patterns have, each once, in the order the first of them has it.
struct Definitions {
  std::vector<std::uint32_t> roots;
  std::unordered_map<std::uint32_t, std::uint32_t> number;
  void add(std::uint32_t root) {
    if (number.emplace(root, static_cast<std::uint32_t>(roots.size())).second) roots.push_back(root);
  }
  std::int64_t of(std::uint32_t root) const { return static_cast<std::int64_t>(number.at(root)); }
};

Definitions definitions_of(const Parts& g) {
  Definitions d;
  for (const Entry& e : g.entries) d.add(e.root);
  for (const StemPattern& p : g.patterns) {
    for (const FormOf& f : p.forms) d.add(f.root);
    for (const std::uint32_t root : p.last) d.add(root);
  }
  for (const std::uint32_t root : g.phrase) d.add(root);
  return d;
}

/// The knowledge file's rules, each a line: what it is, then the names of links it is of.
std::vector<std::string> rules_of(const Parts& g) {
  std::vector<std::string> out;
  const auto line = [&out](std::string what, const std::vector<std::string>& names) {
    for (const std::string& x : names) what += " " + x;
    out.push_back(std::move(what));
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
  return out;
}

/// The tables, packed for `unpack` into `Dict` of std:links.
std::string packed(const Parts& g) {
  Writer w;
  w.texts(g.uppers);
  w.var(g.cons.size());
  for (const Con& c : g.cons) {
    w.text(c.name);
    w.integer(static_cast<std::int64_t>(c.upper));
    w.text(c.lower);
    w.text(c.hd == 0 ? std::string() : std::string(1, static_cast<char>(c.hd)));
    w.integer(c.limit == kUnlimited ? -1 : static_cast<std::int64_t>(c.limit == 0 ? kShortLength : c.limit));
  }
  w.var(g.nodes.size());
  for (const Node& n : g.nodes) {
    w.integer(n.type);
    w.integer(n.type == kCon ? (n.dir == '+' ? 1 : -1) : 0);
    w.u8(n.multi ? 1 : 0);
    w.f64(n.cost);
    w.integer(n.type == kCon ? static_cast<std::int64_t>(n.con) : -1);
    const auto from = g.kids.begin() + static_cast<std::ptrdiff_t>(n.first);
    w.integers({from, from + static_cast<std::ptrdiff_t>(n.type == kCon ? 0 : n.count)});
  }
  const Definitions defs = definitions_of(g);
  w.integers({defs.roots.begin(), defs.roots.end()});
  // The words by their spelling, each with its entries: what an entry adds to the spelling, or, where it does not begin with it, "=" and
  // the entry whole.
  const std::map<std::string, std::vector<std::uint32_t>> words(g.words.begin(), g.words.end());
  w.var(words.size());
  for (const auto& [word, entries] : words) {
    w.text(word);
    w.var(entries.size());
    for (const std::uint32_t e : entries) {
      const std::string& name = g.entries[e].name;
      w.text(name.compare(0, word.size(), word) == 0 ? name.substr(word.size()) : "=" + name);
      w.integer(defs.of(g.entries[e].root));
      w.text("");
    }
  }
  w.text(g.vowels);
  w.var(g.endings.size());
  for (const Ending& e : g.endings) {
    w.text(e.name);
    w.texts(e.rules);
  }
  const auto numbers = [&defs](const std::vector<std::uint32_t>& roots) {
    std::vector<std::int64_t> out;
    for (const std::uint32_t root : roots) out.push_back(defs.of(root));
    return out;
  };
  w.var(g.patterns.size());
  for (const StemPattern& p : g.patterns) {
    w.text(p.name);
    w.var(p.forms.size());
    for (const FormOf& f : p.forms) {
      w.text(f.subscript);
      w.integer(defs.of(f.root));
      w.text(f.ending);
    }
    w.integers(numbers(p.last));
  }
  w.integers(numbers(g.phrase));
  w.var(g.marks.size());
  for (const Mark& m : g.marks) {
    w.text(m.kind);
    w.text(m.text);
  }
  w.var(g.cuts.size());
  for (const Cut& c : g.cuts) {
    w.integer(static_cast<std::int64_t>(c.from));
    w.integer(static_cast<std::int64_t>(c.to));
    w.var(c.sets.size());
    for (const std::bitset<256>& set : c.sets) {
      std::vector<bool> flags(256);
      for (std::size_t b = 0; b < 256; ++b) flags[b] = set[b];
      w.flags(flags);
    }
  }
  std::vector<std::string> classes, scans;
  for (const WordClass& c : g.classes) classes.push_back(c.name);
  w.texts(classes);
  if (!g.classes.empty()) add_scans(g, 0, g.classes.size(), scans);
  w.var(scans.size());
  for (const std::string& s : scans) w.out += s;
  // The pairs of connectors that join: the right end of the first and the left end of the second.
  const std::size_t n = g.cons.size();
  std::vector<std::int64_t> joins;
  std::vector<std::vector<std::size_t>> by_upper(g.uppers.size());
  for (std::size_t i = 0; i < n; ++i) by_upper[g.cons[i].upper].push_back(i);
  for (std::size_t a = 0; a < n; ++a) {
    for (const std::size_t b : by_upper[g.cons[a].upper]) {
      if (connectors_join(g.cons[a], g.cons[b])) joins.insert(joins.end(), {static_cast<std::int64_t>(a), static_cast<std::int64_t>(b)});
    }
  }
  w.integers(joins);
  w.f64(g.max_cost);
  // Per definition: whether it can link left by the empty connector, has the dictionary's marker of a common noun or adjective that
  // may name something when capitalized (<marker-common-entity>, the connector XXXGIVEN), or of a name (<marker-entity>, XXXENTITY).
  std::size_t empty = n, given = n, named = n;
  for (std::size_t c = 0; c < n; ++c) {
    if (!g.empty_connector.empty() && g.cons[c].name == g.empty_connector) empty = c;
    if (g.cons[c].name == "XXXGIVEN") given = c;
    if (g.cons[c].name == "XXXENTITY") named = c;
  }
  std::vector<bool> links_left(defs.roots.size()), common(defs.roots.size()), names(defs.roots.size());
  for (std::size_t d = 0; d < defs.roots.size() && (empty < n || given < n || named < n); ++d) {
    std::vector<std::uint32_t> todo{defs.roots[d]};
    while (!todo.empty()) {
      const Node& nd = g.nodes[todo.back()];
      todo.pop_back();
      if (nd.type == kCon) {
        if (nd.con == given) common[d] = true;
        if (nd.con == named) names[d] = true;
        if (nd.con == empty && nd.dir == '-') links_left[d] = true;
      } else {
        for (std::uint32_t k = 0; k < nd.count; ++k) todo.push_back(g.kids[nd.first + k]);
      }
    }
  }
  w.integer(empty >= n ? -1 : static_cast<std::int64_t>(empty));
  w.flags(links_left);
  w.flags(common);
  w.flags(names);
  w.texts(rules_of(g));
  return w.out;
}

}  // namespace

std::string read_grammar(const std::map<std::string, std::string>& files, const std::string& language) {
  Parts g;
  Compiler(g, files, language).run();
  return packed(g);
}

std::string read_words(const std::string& text) {
  Writer stems;
  std::uint64_t n = 0;
  Lexer lx(text, "words");
  Token t;
  while (lx.next(t)) {
    if (t.special) lx.fail("expected a pattern, found " + t.text);
    const std::string pattern = t.text;
    if (!lx.next(t) || !t.special || t.text != ":") lx.fail("expected ':'");
    bool more = lx.next(t);
    while (more && !t.special) {
      ++n;
      const std::string stem = t.text;
      stems.text(stem);
      stems.text(pattern);
      stems.integer(lx.line());
      // "(ENDING: FORMS; ENDING: FORMS)", the forms of the stem no ending makes
      Writer forms;
      std::uint64_t written = 0;
      more = lx.next(t);
      if (more && t.special && t.text == "(") {
        do {
          if (!lx.next(t) || t.special) lx.fail("expected an ending after '(' or ';'");
          const std::string ending = t.text;
          if (!lx.next(t) || !t.special || t.text != ":") lx.fail("expected ':' and the forms of " + stem);
          const std::uint64_t before = written;
          while (lx.next(t) && !t.special) {
            forms.text(ending);
            forms.text(t.text);
            ++written;
          }
          if (written == before || !t.special) lx.fail("no form is written for " + stem);
        } while (t.text == ";");
        if (t.text != ")") lx.fail("expected ')', found " + t.text);
        more = lx.next(t);
      }
      stems.var(written);
      stems.out += forms.out;
    }
    if (!more || t.text != ";") lx.fail("expected a stem or ';'");
  }
  Writer w;
  w.var(n);
  return w.out + stems.out;
}

}  // namespace synaptic::links
