// synaptic -- the syntax: a program's text into statements.
//
//   program    := { statement (newline | ';') }            # a comment runs from '#' to the line's end
//   statement  := name ':=' operator                       # a definition: a new operator, a composition of others
//               | name ':=' concept '??' concept           # ... the chain the reasoning engine finds between two
//               | concept operator concept ['.']           # a fact: a write, learned into the memory ('.' may end it
//                                                         #   with another on the line)
//               | concept operator concept '?'             # a test: yes, no, or unknown
//               | concept operator '?'                     # a query: what the concept's point lies in, turned
//               | '?' operator concept                     # ... the inverse: what turns into the concept
//               | concept '??' concept                     # reasoning: the chains of operators from one to the other
//               | 'learn'                                  # learn what was written, now
//               | 'space'                                  # the memory's space: its qubits, 2^n dimensions
//
//   operator   := term { '.' term }                        # a composition: the first term turns first
//   term       := name ['!'] ['@' name] ['^']              # a verb, its denial, its role (a preposition); '^' the inverse
//               | '(' operator ')' ['^']
//   concept    := name { '+' name }                        # a concept, turned by its modifiers (nearest first)
//               | '(' query ')'                            # a query's answer, fed on
//
// A name is letters, digits and '_', '-', '\'' (any byte past ASCII too), and a '.' between two digits (100.5); names
// are read as written, case and all.
//
// Beside the semantic layer above, the code layer: values, functions, pipelines and matches over it, as in F#, and its
// statements as data, as in .NET's expression trees (LANGUAGE.md). A statement is code when it says so -- a string, a
// '|>', '>>', '->', '=', '|', '[', ']', '<@' or '@>', 'if ... then', 'match ... with' -- or names what a `let` bound:
//   item       := 'let' name {name} '=' expr                # a binding: the program's, never the memory's
//               | rule                                     # a grammar's rule (below)
//               | expr
//   expr       := 'fun' name {name} '->' expr              # a function
//               | 'match' expr 'with' {'|' pattern '->' expr}   # pattern: a name, a string, or '_'
//               | 'if' expr 'then' expr 'else' expr
//               | pipe
//   pipe       := compose {'|>' compose}                   # x |> f: f applied to x
//   compose    := segment {'>>' segment}                   # operators composed (v . w), or functions
//   segment    := a statement of the semantic layer (its names bound by the code substituted)
//               | atom {atom}                             # an application: f x y
//   atom       := name | string | '(' expr ')' | '[' [expr {';' expr}] ']' | '<@' statement '@>'
// and a grammar's rules, as in ANTLR (a rule reads a sentence's words; the first alternative that matches them all wins):
//   rule       := 'rule' name '=' ['|'] alt {'|' alt}
//   alt        := element {element} '->' expr              # the action, the captures bound
//   element    := string [rep]                             # its words, as written (case aside)
//               | name [':' type] [rep]                    # a capture: any word; ':concept' / ':operator' a word the
//                                                         #   memory names (the name nearest it); ':R' rule R's match
//   rep        := '?' | '*' | '+'
// A code statement goes on to the next line when its line ends in '=', '->', '|>', '>>', 'with', 'then' or 'else', or
// the next line starts with '|' (a match's branch, a pipeline's next step).
#pragma once

#include <cctype>
#include <cstdint>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace synaptic {

struct SyntaxError : std::runtime_error {
  int line;
  std::string message;   // what, without its line
  SyntaxError(int l, const std::string& what) : std::runtime_error("line " + std::to_string(l) + ": " + what), line(l), message(what) {}
};

namespace code {
struct Node;
using Ptr = std::shared_ptr<const Node>;
}  // namespace code

// ---- the program's statements

struct Operator;
// A term of an operator: a verb (its denial, its role) or an operator in brackets; inverted when `inverse`.
struct Term {
  std::string verb;                      // empty: `inner` is the term
  bool denied = false;
  std::string role;                      // a preposition: "@in"'s "in"
  std::shared_ptr<const Operator> inner;
  bool inverse = false;
};
struct Operator {
  std::vector<Term> terms;   // in turn
};
struct Statement;
// A concept: a name and its modifiers (nearest first), what follows its name -- a preposition and the concept it opens
// ("the carrier of genetic information": carrier, "of", genetic information) -- or a query whose answer is fed on.
struct Concept {
  std::string name;
  std::vector<std::string> mods;
  std::shared_ptr<const Statement> query;
  std::string prep;                      // what follows the name: its preposition ...
  std::shared_ptr<const Concept> tail;   // ... and the concept it opens (none: nothing follows)
};
struct Statement {
  enum Kind { Define, Fact, Test, Query, Reason, Learn, Space, Code } kind = Fact;
  int line = 0;
  std::string name;            // Define: the operator's name
  Operator op;
  Concept subject, object;
  bool askSubject = false;     // Query: '?' stands as the subject (the inverse)
  bool reasoned = false;       // Define: the chain reasoning finds from `subject` to `object`
  code::Ptr code;              // Code: the code layer's item
};

// ---- a statement said back, as it would be written

inline std::string source(const Operator& o);
inline std::string source(const Statement& s);
inline std::string source(const Term& t) {
  std::string out = t.inner ? "(" + source(*t.inner) + ")" : t.verb + (t.denied ? "!" : "") + (t.role.empty() ? "" : "@" + t.role);
  return t.inverse ? out + "^" : out;
}
inline std::string source(const Operator& o) {
  std::string out;
  for (const Term& t : o.terms) out += (out.empty() ? "" : " . ") + source(t);
  return out;
}
inline std::string source(const Concept& c) {
  if (c.query) return "(" + source(*c.query) + ")";
  std::string out = c.name;
  for (const auto& m : c.mods) out += "+" + m;
  if (c.tail) out += "~" + c.prep + "~" + source(*c.tail);
  return out;
}
inline std::string source(const Statement& s) {
  const std::string mark = "?";
  switch (s.kind) {
    case Statement::Define: return s.name + " := " + (s.reasoned ? source(s.subject) + " ?? " + source(s.object) : source(s.op));
    case Statement::Fact: return source(s.subject) + " " + source(s.op) + " " + source(s.object);
    case Statement::Test: return source(s.subject) + " " + source(s.op) + " " + source(s.object) + mark;
    case Statement::Query:
      return s.askSubject ? mark + " " + source(s.op) + " " + source(s.object) : source(s.subject) + " " + source(s.op) + " " + mark;
    case Statement::Reason: return source(s.subject) + " ?? " + source(s.object);
    case Statement::Learn: return "learn";
    case Statement::Space: return "space";
    case Statement::Code: return "(code)";
  }
  return {};
}

// An operator in its normal form: brackets opened, inverses taken down to the verbs ((a . b)^ is b^ . a^, (v^)^ is v).
// The same turns in the same order, so the same program on every memory: a law, not a guess.
inline Operator normal(const Operator& o, bool inverted = false) {
  Operator out;
  const auto put = [&](const Term& t) {
    const bool inv = t.inverse != inverted;
    if (t.inner) {
      const Operator n = normal(*t.inner, inv);
      out.terms.insert(out.terms.end(), n.terms.begin(), n.terms.end());
    } else {
      Term v = t;
      v.inverse = inv;
      out.terms.push_back(std::move(v));
    }
  };
  if (inverted)
    for (auto t = o.terms.rbegin(); t != o.terms.rend(); ++t) put(*t);
  else
    for (const Term& t : o.terms) put(t);
  return out;
}
inline Concept normal(const Concept& c);
inline Statement normal(const Statement& s) {
  Statement out = s;
  out.op = normal(s.op);
  out.subject = normal(s.subject), out.object = normal(s.object);
  return out;
}
inline Concept normal(const Concept& c) {
  Concept out = c;
  if (c.query) out.query = std::make_shared<Statement>(normal(*c.query));
  return out;
}

// ---- the code layer's tree

namespace code {
// An element of a rule's alternative: a word, or a capture (of a type: "concept", "operator", a rule's name), repeated.
struct Element {
  std::string word, capture, type;
  char repeat = 0;   // '?', '*', '+', or 0: once
};
struct Node {
  enum Kind { Let, Rule, Fun, Match, If, Pipe, Compose, Apply, Name, Text, Read, Quote, List } kind = Name;
  int line = 0;
  std::string name;                        // Let: the name bound; Name: the name; Text: the text
  std::vector<std::string> params;         // Fun: its parameters, in order
  std::vector<Ptr> kids;                   // Let: [value]; Fun: [body]; Match: [scrutinee, its bodies...]; If: [if, then,
                                           // else]; Pipe, Compose: [left, right]; Apply: [function, arguments...]; List:
                                           // its items; Read: its atoms, when its head may be a function as it runs
  std::vector<std::string> patterns;       // Match: each body's ("_": any)
  std::vector<std::vector<Element>> alts;  // Rule: each alternative's elements (kids: each one's action)
  std::shared_ptr<const Statement> stmt;   // Read, Quote: the semantic layer's statement
  std::string source;                      // Fun, Read, Quote: as written
};
}  // namespace code

// ---- reading

namespace code {
// Whether a statement is the code layer's, and the code layer's item read (after the Reader: each reads the other).
inline bool isCode(std::string_view item, const std::set<std::string>& bound);
inline Ptr parse(std::string_view item, int line);
}  // namespace code

class Reader {
 public:
  // The semantic layer only; or, given the names a program has bound so far (`let`), the code layer too.
  explicit Reader(std::string_view text) : t_(text) {}
  Reader(std::string_view text, std::set<std::string> bound) : t_(text), code_(true), bound_(std::move(bound)) {}
  std::vector<Statement> program() {
    std::vector<Statement> out;
    for (;;) {
      skipBlank(true);
      if (at_ >= t_.size()) return out;
      ended_ = false;
      if (code_) {   // a statement that is code: read through its extent
        const std::size_t end = extent(at_);
        const std::string_view item = t_.substr(at_, end - at_);
        if (code::isCode(item, bound_)) {
          Statement c;
          c.kind = Statement::Code, c.line = line_, c.code = code::parse(item, line_);
          if (c.code->kind == code::Node::Let) bound_.insert(c.code->name);
          for (char ch : item) line_ += ch == '\n';
          at_ = end;
          out.push_back(std::move(c));
          continue;
        }
      }
      out.push_back(statement());
      skipBlank(false);
      if (ended_) continue;   // a fact's '.' ends it: another may follow on the line
      if (at_ < t_.size() && t_[at_] != '\n' && t_[at_] != ';') fail("expected the end of the statement");
      if (at_ < t_.size()) line_ += t_[at_] == '\n', ++at_;
    }
  }

 private:
  std::string_view t_;
  std::size_t at_ = 0;
  int line_ = 1;
  bool ended_ = false;   // the last statement ended with its own '.'
  bool code_ = false;    // the code layer read too
  std::set<std::string> bound_;   // the names the program's `let`s bound, so far
  // Brackets within brackets, at most: deeper, and reading them would run the stack out.
  static constexpr int kNest = 64;
  int nest_ = 0;
  struct Nest {
    int& at;
    Nest(int& a, const Reader& r) : at(a) {
      if (++at > kNest) r.fail("brackets within brackets, more than " + std::to_string(kNest) + " deep");
    }
    ~Nest() { --at; }
  };

  // Where a statement that may be code ends: its line's end, or a ';', outside brackets, quotations and strings -- and
  // on through the lines that go on with it (a line ending in '=', '->', '|>', '>>', 'with', 'then' or 'else'; a next
  // line starting with '|').
  std::size_t extent(std::size_t i) const {
    int depth = 0;
    for (;;) {
      std::size_t last = std::string_view::npos;   // the line's last byte before a comment
      while (i < t_.size() && t_[i] != '\n') {
        const char c = t_[i];
        if (c == '#') {
          while (i < t_.size() && t_[i] != '\n') ++i;
          break;
        }
        if (c == '"') {
          for (++i; i < t_.size() && t_[i] != '"' && t_[i] != '\n';) ++i;
          last = i;
          if (i < t_.size() && t_[i] == '"') ++i;
          continue;
        }
        if (c == ';' && depth <= 0) return i;
        if (c == '(' || c == '[') ++depth;
        else if (c == ')' || c == ']') --depth;
        else if (c == '<' && i + 1 < t_.size() && t_[i + 1] == '@') ++depth, ++i;
        else if (c == '@' && i + 1 < t_.size() && t_[i + 1] == '>') --depth, ++i;
        if (c != ' ' && c != '\t' && c != '\r') last = i;
        ++i;
      }
      if (i >= t_.size()) return i;
      bool on = depth > 0;
      if (!on && last != std::string_view::npos) {
        const std::string_view line = t_.substr(0, last + 1);
        const auto ends = [&](std::string_view w, bool word) {
          if (line.size() < w.size() || line.substr(line.size() - w.size()) != w) return false;
          return !word || line.size() == w.size() || !nameByte(line[line.size() - w.size() - 1]);
        };
        on = (ends("=", false) && !ends(":=", false)) || ends("->", false) || ends("|>", false) || ends(">>", false) ||
             ends("with", true) || ends("then", true) || ends("else", true);
      }
      if (!on) {   // the next line with anything on it: a '|' goes on
        std::size_t j = i + 1;
        while (j < t_.size() && (t_[j] == ' ' || t_[j] == '\t' || t_[j] == '\r' || t_[j] == '\n')) ++j;
        on = j < t_.size() && t_[j] == '|';
      }
      if (!on) return i;
      ++i;
    }
  }

  [[noreturn]] void fail(const std::string& what) const { throw SyntaxError(line_, what); }
  static bool nameByte(char c) {
    const auto u = static_cast<unsigned char>(c);
    return std::isalnum(u) || c == '_' || c == '-' || c == '\'' || u >= 0x80;
  }
  // Spaces and comments; newlines and ';' too when `lines`.
  void skipBlank(bool lines) {
    while (at_ < t_.size()) {
      const char c = t_[at_];
      if (c == '#') {
        while (at_ < t_.size() && t_[at_] != '\n') ++at_;
      } else if (c == ' ' || c == '\t' || c == '\r') {
        ++at_;
      } else if (lines && (c == '\n' || c == ';')) {
        line_ += c == '\n', ++at_;
      } else {
        return;
      }
    }
  }
  char peek() {
    skipBlank(false);
    return at_ < t_.size() ? t_[at_] : '\0';
  }
  bool eat(char c) {
    if (peek() != c) return false;
    ++at_;
    return true;
  }
  bool eat(std::string_view s) {
    skipBlank(false);
    if (t_.substr(at_, s.size()) != s) return false;
    at_ += s.size();
    return true;
  }
  bool atName() { return nameByte(peek()); }
  std::string name() {
    if (!atName()) fail("expected a name");
    const std::size_t from = at_;
    auto digit = [&](std::size_t i) { return i < t_.size() && std::isdigit(static_cast<unsigned char>(t_[i])); };
    while (at_ < t_.size() && (nameByte(t_[at_]) || (t_[at_] == '.' && at_ > from && digit(at_ - 1) && digit(at_ + 1)))) ++at_;   // 100.5
    return std::string(t_.substr(from, at_ - from));
  }
  // Whether the statement ends here: a newline, ';', a comment or the text's end.
  bool atEnd() {
    const char c = peek();
    return c == '\0' || c == '\n' || c == ';' || c == '#';
  }
  // A '.' that ends a fact: nothing of the statement after it.
  bool atFinalDot() {
    if (peek() != '.') return false;
    const std::size_t was = at_;
    ++at_;
    const bool end = atEnd();
    at_ = was;
    return end;
  }

  Term term() {
    Term t;
    if (eat('(')) {
      const Nest nest(nest_, *this);
      t.inner = std::make_shared<Operator>(op());
      if (!eat(')')) fail("expected ')'");
    } else {
      t.verb = name();
      t.denied = eat('!');
      if (eat('@')) t.role = name();
    }
    t.inverse = eat('^');
    return t;
  }
  Operator op() {
    Operator o;
    o.terms.push_back(term());
    while (peek() == '.' && !atFinalDot()) {
      ++at_;
      o.terms.push_back(term());
    }
    return o;
  }
  Concept conceptTerm() {
    Concept c;
    if (eat('(')) {
      const Nest nest(nest_, *this);
      Statement q = statement();
      if (q.kind != Statement::Query) fail("a concept in brackets is a query");
      c.query = std::make_shared<Statement>(std::move(q));
      if (!eat(')')) fail("expected ')'");
      return c;
    }
    c.name = name();
    while (eat('+')) c.mods.push_back(name());
    return c;
  }
  Statement statement() {
    Statement s;
    s.line = line_;
    skipBlank(false);
    const std::size_t was = at_;
    if (atName()) {   // a definition, or `learn`
      const std::string n = name();
      if (eat(":=")) {
        s.kind = Statement::Define, s.name = n;
        const std::size_t from = at_;
        if (atName()) {   // a concept ?? a concept: what reasoning finds
          s.subject = conceptTerm();
          if (eat("??")) {
            s.reasoned = true, s.object = conceptTerm();
            return s;
          }
          s.subject = {}, at_ = from;
        }
        s.op = op();
        return s;
      }
      if ((n == "learn" || n == "space") && (atEnd() || peek() == ')')) {
        s.kind = n == "learn" ? Statement::Learn : Statement::Space;
        return s;
      }
      at_ = was;
    }
    if (eat('?')) {   // ? operator concept
      s.kind = Statement::Query, s.askSubject = true, s.op = op(), s.object = conceptTerm();
      return s;
    }
    s.subject = conceptTerm();
    if (eat("??")) {   // concept ?? concept
      s.kind = Statement::Reason, s.object = conceptTerm();
      return s;
    }
    s.op = op();
    if (eat('?')) {   // concept operator ?
      s.kind = Statement::Query;
      return s;
    }
    s.object = conceptTerm();
    if (s.object.query) fail("a fact or a test names its object");
    if (eat('?')) s.kind = Statement::Test;
    else {
      s.kind = Statement::Fact;
      ended_ = eat('.');
    }
    if (s.kind == Statement::Fact && s.subject.query) fail("a fact names its subject");
    return s;
  }
};

// The semantic layer's statements; given the names bound so far, the code layer's too.
inline std::vector<Statement> read(std::string_view text) { return Reader(text).program(); }
inline std::vector<Statement> read(std::string_view text, std::set<std::string> bound) { return Reader(text, std::move(bound)).program(); }

// ---- the code layer, read

namespace code {

struct Token {
  enum Kind { Name, Kw, Text, Sym, End } kind = End;
  std::string s;
  std::size_t at = 0, end = 0;   // its bytes in the item
  int line = 0;
};
inline bool keyword(std::string_view w) {
  return w == "let" || w == "fun" || w == "match" || w == "with" || w == "if" || w == "then" || w == "else";
}
// An item's tokens, ending with an End. A name after '@' (a role) is a name, whatever it spells.
inline std::vector<Token> tokens(std::string_view t, int line) {
  std::vector<Token> out;
  const auto nameByte = [](char c) {
    const auto u = static_cast<unsigned char>(c);
    return std::isalnum(u) || c == '_' || c == '-' || c == '\'' || u >= 0x80;
  };
  const auto digit = [&](std::size_t i) { return i < t.size() && std::isdigit(static_cast<unsigned char>(t[i])); };
  std::size_t i = 0;
  while (i < t.size()) {
    const char c = t[i];
    if (c == '\n') { ++line, ++i; continue; }
    if (c == ' ' || c == '\t' || c == '\r') { ++i; continue; }
    if (c == '#') { while (i < t.size() && t[i] != '\n') ++i; continue; }
    Token k;
    k.at = i, k.line = line;
    if (c == '"') {
      std::size_t j = i + 1;
      while (j < t.size() && t[j] != '"' && t[j] != '\n') ++j;
      if (j >= t.size() || t[j] != '"') throw SyntaxError(line, "a string ends on its line, with '\"'");
      k.kind = Token::Text, k.s = std::string(t.substr(i + 1, j - i - 1)), i = j + 1;
    } else if (nameByte(c) && !(c == '-' && i + 1 < t.size() && t[i + 1] == '>')) {
      std::size_t j = i;
      // a '.' between two digits is a number's (100.5); between two letters, a fused skill's name (kill.spread)
      const auto letter = [&](std::size_t x) { return x < t.size() && std::isalpha(static_cast<unsigned char>(t[x])); };
      while (j < t.size() && (nameByte(t[j]) || (t[j] == '.' && j > i && ((digit(j - 1) && digit(j + 1)) || (letter(j - 1) && letter(j + 1))))) &&
             !(t[j] == '-' && j + 1 < t.size() && t[j + 1] == '>'))
        ++j;
      k.s = std::string(t.substr(i, j - i)), i = j;
      const bool role = !out.empty() && out.back().kind == Token::Sym && out.back().s == "@";
      k.kind = keyword(k.s) && !role ? Token::Kw : Token::Name;
    } else {
      static const char* const two[] = {"|>", ">>", "->", "<@", "@>", ":=", "??"};
      k.kind = Token::Sym;
      for (const char* w : two)
        if (t.substr(i, 2) == w) k.s = w;
      if (k.s.empty()) {
        if (std::string_view("()[];=|?!@^+.~:*").find(c) == std::string_view::npos) throw SyntaxError(line, std::string("unexpected '") + c + "'");
        k.s = std::string(1, c);
      }
      i += k.s.size();
    }
    k.end = i;
    out.push_back(std::move(k));
  }
  Token e;
  e.at = e.end = t.size(), e.line = line;
  out.push_back(e);
  return out;
}

inline bool isCode(std::string_view item, const std::set<std::string>& bound) {
  std::vector<Token> tk;
  try {
    tk = tokens(item, 1);
  } catch (const SyntaxError&) {
    return false;   // the semantic layer's to read, and to say what is wrong
  }
  // a skill's run, its domain, the skills held: code, said with the builtin first ("context cure penicillin")
  if (tk.size() > 1 && tk[0].kind == Token::Name && (tk[0].s == "context" || tk[0].s == "domain" || tk[0].s == "skills")) return true;
  bool clause = false;   // 'then', 'else' or 'with' after a leading keyword
  for (std::size_t i = 0; i < tk.size(); ++i) {
    const Token& t = tk[i];
    if (t.kind == Token::Text) return true;
    if (t.kind == Token::Sym && (t.s == "|>" || t.s == ">>" || t.s == "->" || t.s == "<@" || t.s == "@>" || t.s == "[" || t.s == "]" ||
                                 t.s == "|" || t.s == "="))
      return true;
    if (t.kind == Token::Kw && i > 0 && (t.s == "then" || t.s == "else" || t.s == "with")) clause = true;
    if (t.kind == Token::Name && bound.count(t.s) && !(i > 0 && tk[i - 1].kind == Token::Sym && tk[i - 1].s == "@")) return true;
  }
  return clause && tk[0].kind == Token::Kw;
}

class Parser {
 public:
  Parser(std::string_view text, int line) : t_(text), tk_(tokens(text, line)) {}
  Ptr item() {
    Ptr out;
    if (peek().kind == Token::Name && peek().s == "rule" && tk_[i_ + 1].kind == Token::Name && tk_[i_ + 2].kind == Token::Sym &&
        tk_[i_ + 2].s == "=") {
      out = rule();
    } else if (kw("let")) {
      auto n = node(Node::Let);
      ++i_;
      n->name = name();
      std::vector<std::string> params;
      while (peek().kind == Token::Name) params.push_back(name());
      expect("=");
      const std::size_t from = i_;
      Ptr v = expr();
      if (!params.empty()) v = fun(std::move(params), std::move(v), from, n->line);
      n->kids.push_back(std::move(v));
      out = n;
    } else {
      out = expr();
    }
    if (peek().kind != Token::End) fail("expected the end of the statement");
    return out;
  }

 private:
  std::string_view t_;
  std::vector<Token> tk_;
  std::size_t i_ = 0;
  static constexpr int kNest = 64;   // expressions within expressions, at most (as the Reader's brackets)
  int nest_ = 0;

  const Token& peek() const { return tk_[i_]; }
  bool sym(std::string_view s) const { return peek().kind == Token::Sym && peek().s == s; }
  bool kw(std::string_view s) const { return peek().kind == Token::Kw && peek().s == s; }
  [[noreturn]] void fail(const std::string& what) const { throw SyntaxError(peek().line, what); }
  void expect(std::string_view s) {
    if (!sym(s)) fail("expected '" + std::string(s) + "'");
    ++i_;
  }
  std::string name() {
    if (peek().kind != Token::Name) fail("expected a name");
    return tk_[i_++].s;
  }
  std::shared_ptr<Node> node(Node::Kind k) const {
    auto n = std::make_shared<Node>();
    n->kind = k, n->line = peek().line;
    return n;
  }
  std::string text(std::size_t from, std::size_t to) const {   // tokens [from, to) as written
    return from >= to ? std::string() : std::string(t_.substr(tk_[from].at, tk_[to - 1].end - tk_[from].at));
  }
  Ptr fun(std::vector<std::string> params, Ptr body, std::size_t from, int line) const {
    auto f = std::make_shared<Node>();
    f->kind = Node::Fun, f->line = line, f->params = std::move(params), f->kids.push_back(std::move(body));
    std::string head = "fun";
    for (const auto& p : f->params) head += " " + p;
    f->source = head + " -> " + text(from, i_);
    return f;
  }
  Ptr rule() {
    auto r = node(Node::Rule);
    ++i_;
    r->name = name();
    expect("=");
    if (sym("|")) ++i_;
    for (;;) {
      std::vector<Element> alt;
      while (!sym("->")) {
        std::vector<Element> got;
        if (peek().kind == Token::Text) {   // its words, one element each
          const std::string& w = tk_[i_++].s;
          for (std::size_t a = 0; a < w.size();) {
            const std::size_t b = std::min(w.find(' ', a), w.size());
            if (b > a) got.push_back(Element{w.substr(a, b - a)});
            a = b + 1;
          }
          if (got.empty()) fail("a rule's string holds a word");
        } else if (peek().kind == Token::Name) {
          Element e;
          e.capture = name();
          if (sym(":")) ++i_, e.type = name();
          got.push_back(std::move(e));
        } else {
          fail("a rule's alternative is words (\"...\") and captures (x, x:concept, x:operator, x:rule), then '->'");
        }
        if (sym("?") || sym("*") || sym("+")) {
          if (got.size() != 1) fail("a repetition takes one word or one capture");
          got[0].repeat = tk_[i_++].s[0];
        }
        alt.insert(alt.end(), got.begin(), got.end());
      }
      if (alt.empty()) fail("a rule's alternative matches something");
      ++i_;
      r->alts.push_back(std::move(alt));
      r->kids.push_back(expr());
      if (!sym("|")) break;
      ++i_;
    }
    return r;
  }
  Ptr expr() {
    if (++nest_ > kNest) fail("expressions within expressions, more than " + std::to_string(kNest) + " deep");
    struct Out {
      int& at;
      ~Out() { --at; }
    } out{nest_};
    if (kw("fun")) {
      const int line = peek().line;
      ++i_;
      std::vector<std::string> params;
      while (peek().kind == Token::Name) params.push_back(name());
      if (params.empty()) fail("a function takes a name");
      expect("->");
      const std::size_t from = i_;
      Ptr body = expr();
      return fun(std::move(params), std::move(body), from, line);
    }
    if (kw("match")) {
      auto m = node(Node::Match);
      ++i_;
      m->kids.push_back(expr());
      if (!kw("with")) fail("expected 'with'");
      ++i_;
      while (sym("|")) {
        ++i_;
        if (peek().kind != Token::Name && peek().kind != Token::Text) fail("a pattern is a name, a string or '_'");
        m->patterns.push_back(tk_[i_++].s);
        expect("->");
        m->kids.push_back(expr());
      }
      if (m->patterns.empty()) fail("a match takes a branch: '| pattern -> ...'");
      return m;
    }
    if (kw("if")) {
      auto n = node(Node::If);
      ++i_;
      n->kids.push_back(expr());
      if (!kw("then")) fail("expected 'then'");
      ++i_;
      n->kids.push_back(expr());
      if (!kw("else")) fail("expected 'else'");
      ++i_;
      n->kids.push_back(expr());
      return n;
    }
    return pipe();
  }
  Ptr pipe() {
    Ptr l = compose();
    while (sym("|>")) {
      auto n = node(Node::Pipe);
      ++i_;
      n->kids = {std::move(l), compose()};
      l = n;
    }
    return l;
  }
  Ptr compose() {
    Ptr l = segment();
    while (sym(">>")) {
      auto n = node(Node::Compose);
      ++i_;
      n->kids = {std::move(l), segment()};
      l = n;
    }
    return l;
  }
  bool stop() const {
    const Token& t = peek();
    if (t.kind == Token::End || t.kind == Token::Kw) return true;
    if (t.kind != Token::Sym) return false;
    return t.s == "|>" || t.s == ">>" || t.s == "->" || t.s == ")" || t.s == "]" || t.s == ";" || t.s == "@>" || t.s == "|" || t.s == "=";
  }
  // A statement of the semantic layer read alone (`line`: where its text starts).
  static Statement statement(std::string_view text, int line) {
    try {
      std::vector<Statement> one = Reader(text).program();
      if (one.size() != 1) throw SyntaxError(1, "expected one statement");
      return std::move(one.front());
    } catch (const SyntaxError& e) {
      throw SyntaxError(line + e.line - 1, e.message);
    }
  }
  Ptr segment() {
    const std::size_t from = i_;
    const int line = peek().line;
    std::vector<Ptr> atoms;
    bool atomic = true;   // atoms only: it may be an application
    while (!stop()) {
      const Token& t = peek();
      if (t.kind == Token::Name || t.kind == Token::Text) {
        auto a = node(t.kind == Token::Name ? Node::Name : Node::Text);
        a->name = t.s, ++i_;
        atoms.push_back(a);
      } else if (sym("(")) {   // an expression in brackets -- or the semantic layer's, read with the rest
        const std::size_t at = i_;
        try {
          ++i_;
          Ptr e = expr();
          expect(")");
          atoms.push_back(std::move(e));
        } catch (const SyntaxError&) {
          i_ = at;
          for (int depth = 0; peek().kind != Token::End; ++i_) {
            depth += sym("(") - sym(")");
            if (depth == 0) break;
          }
          if (peek().kind == Token::End) fail("expected ')'");
          ++i_, atomic = false;
        }
      } else if (sym("[")) {
        auto l = node(Node::List);
        ++i_;
        if (!sym("]")) {
          l->kids.push_back(expr());
          while (sym(";")) ++i_, l->kids.push_back(expr());
        }
        expect("]");
        atoms.push_back(l);
      } else if (sym("<@")) {
        auto q = node(Node::Quote);
        const std::size_t at = ++i_;
        while (peek().kind != Token::End && !sym("@>")) ++i_;
        if (peek().kind == Token::End) fail("a quotation ends with '@>'");
        q->source = text(at, i_);
        q->stmt = std::make_shared<Statement>(statement(q->source, tk_[at].line));
        ++i_;
        atoms.push_back(q);
      } else {   // the semantic layer's own: ? ?? := ! @ ^ + . ~
        ++i_, atomic = false;
      }
    }
    if (i_ == from) fail("expected an expression");
    const bool word = atomic && atoms.size() == 1 && atoms[0]->kind == Node::Name;
    if (atomic && atoms.size() == 1 && !(word && (atoms[0]->name == "learn" || atoms[0]->name == "space"))) return atoms[0];
    // a statement of the semantic layer -- or, where its head is a function as it runs, an application
    auto r = node(Node::Read);
    r->line = line, r->source = text(from, i_);
    try {
      r->stmt = std::make_shared<Statement>(statement(r->source, line));
    } catch (const SyntaxError&) {
      if (!atomic) throw;
      auto a = std::make_shared<Node>();
      a->kind = Node::Apply, a->line = line, a->kids = std::move(atoms);
      return a;
    }
    if (atomic) r->kids = std::move(atoms);
    return r;
  }
};

inline Ptr parse(std::string_view item, int line) { return Parser(item, line).item(); }

}  // namespace code

}  // namespace synaptic
