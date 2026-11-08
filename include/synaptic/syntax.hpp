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
// A '?' followed by '~' -- a query's ("s v ?~", "?~ v o") or a test's ("s v o?~") -- is the Monte Carlo simulator's:
// the concept's cap sampled, the shares of its draws given.
//   operator   := term { '.' term }                        # a composition: the first term turns first
//   term       := name ['!'] ['@' name] ['^']              # a verb, its denial, its role (a preposition); '^' the inverse
//               | '(' operator ')' ['^']
//   concept    := name { '+' name }                        # a concept, turned by its modifiers (nearest first)
//               | '(' query ')'                            # a query's answer, fed on
//
// A name is letters, digits and '_', '-', '\'' (any byte past ASCII too), and a '.' between two digits (100.5); names
// are read as written, case and all.
#pragma once

#include <cctype>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace synaptic {

struct SyntaxError : std::runtime_error {
  int line;
  SyntaxError(int l, const std::string& what) : std::runtime_error("line " + std::to_string(l) + ": " + what), line(l) {}
};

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
// A concept: a name and its modifiers (nearest first), or a query whose answer is fed on.
struct Concept {
  std::string name;
  std::vector<std::string> mods;
  std::shared_ptr<const Statement> query;
};
struct Statement {
  enum Kind { Define, Fact, Test, Query, Reason, Learn, Space } kind = Fact;
  int line = 0;
  std::string name;            // Define: the operator's name
  Operator op;
  Concept subject, object;
  bool askSubject = false;     // Query: '?' stands as the subject (the inverse)
  bool sampled = false;        // Query, Test: the simulator's ('?~')
  bool reasoned = false;       // Define: the chain reasoning finds from `subject` to `object`
};

// ---- reading

class Reader {
 public:
  explicit Reader(std::string_view text) : t_(text) {}
  std::vector<Statement> program() {
    std::vector<Statement> out;
    for (;;) {
      skipBlank(true);
      if (at_ >= t_.size()) return out;
      ended_ = false;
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
      s.kind = Statement::Query, s.askSubject = true, s.sampled = eat('~'), s.op = op(), s.object = conceptTerm();
      return s;
    }
    s.subject = conceptTerm();
    if (eat("??")) {   // concept ?? concept
      s.kind = Statement::Reason, s.object = conceptTerm();
      return s;
    }
    s.op = op();
    if (eat('?')) {   // concept operator ?
      s.kind = Statement::Query, s.sampled = eat('~');
      return s;
    }
    s.object = conceptTerm();
    if (s.object.query) fail("a fact or a test names its object");
    if (eat('?')) s.kind = Statement::Test, s.sampled = eat('~');
    else {
      s.kind = Statement::Fact;
      ended_ = eat('.');
    }
    if (s.kind == Statement::Fact && s.subject.query) fail("a fact names its subject");
    return s;
  }
};

inline std::vector<Statement> read(std::string_view text) { return Reader(text).program(); }

}  // namespace synaptic
