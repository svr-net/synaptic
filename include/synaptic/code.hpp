// synaptic -- the code layer: values, functions, pipelines and matches over the semantic layer, as in F#; its
// statements as data, as in .NET's expression trees (LANGUAGE.md).
//
// The semantic layer says what the memory knows: its facts and definitions are written into the memory and kept. The
// code layer says what a program does with it, and nothing of it is kept: its bindings, functions and strings live as
// long as the interpreter, never in the image.
//
//   let cure = kill >> cause          an operator, bound: the composition kill . cause
//   penicillin |> kill |> cause       a query built step by step: (penicillin kill ?) cause ?, one program
//   let killers = fun x -> ? kill x   a function over concepts
//   match penicillin |> kill with     a query's answer, matched
//   | bacteria -> "an antibiotic"
//   | _ -> "something else"
//   let q = <@ penicillin cure ? @>   a statement as data: shown, compiled, simplified, run when asked
//
// A query is a value: its tree, run when its answer is needed -- said, matched, listed -- and compiled to one program of
// the machine, however it was built. So `penicillin |> kill |> cause`, `penicillin (kill . cause) ?` and
// `(penicillin kill ?) cause ?` are the same program. A write (a fact, a definition) is done when it is reached.
#pragma once

#include <cctype>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "synaptic/syntax.hpp"

namespace synaptic::code {

// What the code layer asks of the interpreter: a statement run, a query's answers, a statement's program.
struct Host {
  virtual ~Host() = default;
  virtual std::string reply(const Statement& s) = 0;                 // run: what it says ("" for a write that says nothing)
  virtual std::vector<std::string> ranked(const Statement& s) = 0;   // a query's answers by name, deepest first
  virtual std::string program(const Statement& s) = 0;               // the machine's instructions (a write: its turns)
  virtual std::string named(const std::string& word, bool op) = 0;   // the memory's name a word reads as ("": none)
  // Whether a word is of a class: the word's concept, turned by "be", lies in the class's cap (a test of the memory's;
  // false where the memory names no such concept). The word's concept is itself, or the memory's name nearest it inside
  // that name's cell (the Lexicon: "kills" reads as "kill"). Of no class named (""): whether the memory holds it so.
  virtual bool is(const std::string& word, const std::string& cls) = 0;
};

struct Fn;
struct Value {
  enum Kind { None, Name, Text, Concept, Operator, Read, Quote, Function, List, Rule } kind = None;
  std::string text;                        // Name: the name; Text: the text
  synaptic::Concept con;               // Concept
  synaptic::Operator op;                   // Operator
  std::shared_ptr<const Statement> stmt;   // Read: a query, test or reasoning, not yet run; Quote: any statement
  std::shared_ptr<const Fn> fn;            // Function, Rule
  std::vector<Value> items;                // List
};
using Env = std::map<std::string, Value>;
enum class Builtin { None, Show, Compile, Run, Answers, Top, Map, Filter, Is, Simplify, Inverse, Parse, Words, Composed, Named };
struct Fn {
  std::vector<std::string> params;         // a function of the program's: its parameters, body and environment
  Ptr body;                                // (a rule: its node, alternatives and actions)
  std::shared_ptr<const Env> env;
  std::string source;
  Builtin builtin = Builtin::None;         // or the language's own
  std::size_t arity = 0;
  std::vector<Value> args;                 // the arguments given so far
};

class Evaluator {
 public:
  explicit Evaluator(Host& host) : host_(host) {}
  Evaluator(const Evaluator&) = delete;
  // The memory replaced under it (an image read back: Interpreter::load): its host and the program's bindings stay.
  Evaluator& operator=(Evaluator&&) noexcept { return *this; }
  // The names the program's `let`s have bound.
  std::set<std::string> bound() const {
    std::set<std::string> out;
    for (const auto& [n, v] : env_) out.insert(n);
    return out;
  }
  // What rule `r` reads a sentence's words as: the statements its actions quote (<@ ... @>), in lists however deep, or
  // that it reads (a query); none where no alternative matches the words or they are more than a rule reads at once.
  std::vector<Statement> quoted(const std::string& r, const std::vector<std::string>& w) {
    std::vector<Statement> out;
    const auto v = env_.find(r);
    if (v == env_.end() || v->second.kind != Value::Rule || w.empty() || w.size() > kWords) return out;
    Memo memo;
    memo_ = &memo;
    try {
      if (auto got = parsed(v->second.fn, w, 0, w.size(), 0)) collect(acted(*got, 0), out);
    } catch (const SyntaxError&) {   // too much to try, or an action that does not hold: nothing read
      out.clear();
    }
    memo_ = nullptr;
    return out;
  }
  static std::vector<std::string> wordsOf(std::string_view t) { return words(t); }
  static void collect(const Value& v, std::vector<Statement>& out) {
    if (v.kind == Value::Quote || v.kind == Value::Read) out.push_back(*v.stmt);
    for (const Value& x : v.items) collect(x, out);
  }
  // An item: a binding made, or an expression evaluated and said ("" when it says nothing). `compiling`: what would be
  // run is said as the machine's instructions instead.
  std::string item(const Ptr& at, bool compiling = false) {
    const Node& n = *at;
    compiling_ = compiling;
    if (n.kind == Node::Let) {
      env_[n.name] = eval(*n.kids[0], env_);
      return {};
    }
    if (n.kind == Node::Rule) {
      Fn f;
      f.body = at, f.env = std::make_shared<Env>(env_), f.source = "rule " + n.name;
      Value r;
      r.kind = Value::Rule, r.fn = std::make_shared<Fn>(std::move(f));
      env_[n.name] = std::move(r);
      return {};
    }
    return said(eval(n, env_));
  }

 private:
  Host& host_;
  Env env_;
  bool compiling_ = false;
  // How deep a program's functions call each other, at most: a function given itself (fun g -> g g) would otherwise
  // call itself until the stack runs out.
  static constexpr int kDeepestCall = 256;
  int calls_ = 0;
  struct Deeper {
    int& at;
    Deeper(int& a, int line) : at(a) {
      if (++at > kDeepestCall) {
        --at;
        throw SyntaxError(line, "functions called within each other more than " + std::to_string(kDeepestCall) + " deep");
      }
    }
    ~Deeper() { --at; }
  };

  [[noreturn]] static void fail(int line, const std::string& what) { throw SyntaxError(line, what); }
  static const char* what(const Value& v) {
    switch (v.kind) {
      case Value::None: return "nothing";
      case Value::Name: return "a name";
      case Value::Text: return "a string";
      case Value::Concept: return "a concept";
      case Value::Operator: return "an operator";
      case Value::Read: return "a read";
      case Value::Quote: return "a quotation";
      case Value::Function: return "a function";
      case Value::List: return "a list";
      case Value::Rule: return "a rule";
    }
    return "a value";
  }
  static Value name(std::string n) {
    Value v;
    v.kind = Value::Name, v.text = std::move(n);
    return v;
  }
  static Value text(std::string t) {
    Value v;
    v.kind = Value::Text, v.text = std::move(t);
    return v;
  }
  static Value of(Value::Kind k, Statement s) {
    Value v;
    v.kind = k, v.stmt = std::make_shared<Statement>(std::move(s));
    return v;
  }
  static Value of(synaptic::Operator o) {
    Value v;
    v.kind = Value::Operator, v.op = std::move(o);
    return v;
  }
  static Value function(Fn f) {
    Value v;
    v.kind = Value::Function, v.fn = std::make_shared<Fn>(std::move(f));
    return v;
  }
  static bool reads(const Statement& s) { return s.kind == Statement::Query || s.kind == Statement::Test || s.kind == Statement::Reason; }

  // ---- names: the program's, the language's own, or the memory's
  static const std::map<std::string, std::pair<Builtin, std::size_t>>& builtins() {
    static const std::map<std::string, std::pair<Builtin, std::size_t>> b = {
        {"show", {Builtin::Show, 1}},       {"compile", {Builtin::Compile, 1}}, {"run", {Builtin::Run, 1}},
        {"answers", {Builtin::Answers, 1}}, {"top", {Builtin::Top, 1}},         {"map", {Builtin::Map, 2}},
        {"filter", {Builtin::Filter, 2}},   {"is", {Builtin::Is, 2}},           
        {"simplify", {Builtin::Simplify, 1}}, {"inverse", {Builtin::Inverse, 1}}, {"parse", {Builtin::Parse, 2}},
        {"words", {Builtin::Words, 1}},     {"concept", {Builtin::Named, 2}}};
    return b;
  }
  static Value lookup(const std::string& n, const Env& env) {
    if (auto v = env.find(n); v != env.end()) return v->second;
    if (auto b = builtins().find(n); b != builtins().end()) {
      Fn f;
      f.builtin = b->second.first, f.arity = b->second.second, f.source = n;
      return function(std::move(f));
    }
    return name(n);   // the memory's: a concept or an operator, as it is used
  }

  // ---- the code's values put into the semantic layer's statements
  synaptic::Concept put(const synaptic::Concept& c, const Env& env, int line) const {
    synaptic::Concept out = c;
    if (c.query) {
      out.query = std::make_shared<Statement>(statement(*c.query, env, line));
      return out;
    }
    for (auto& m : out.mods)
      if (auto v = env.find(m); v != env.end()) {
        if (v->second.kind != Value::Name) fail(line, m + " is " + what(v->second) + ", not a modifier");
        m = v->second.text;
      }
    const auto v = env.find(c.name);
    if (v == env.end()) return out;
    const Value& b = v->second;
    if (b.kind == Value::Name) {
      out.name = b.text;
    } else if (b.kind == Value::Concept && !b.con.query) {
      out.name = b.con.name;
      out.mods.insert(out.mods.begin(), b.con.mods.begin(), b.con.mods.end());
    } else if ((b.kind == Value::Concept && b.con.query) || (b.kind == Value::Read && b.stmt->kind == Statement::Query)) {
      if (!out.mods.empty()) fail(line, "a query's answer takes no modifier");
      out = b.kind == Value::Concept ? b.con : synaptic::Concept{};
      if (b.kind == Value::Read) out.query = b.stmt;
    } else {
      fail(line, c.name + " is " + what(b) + ", not a concept");
    }
    return out;
  }
  synaptic::Operator op(const synaptic::Operator& o, const Env& env, int line) const {
    synaptic::Operator out;
    for (const Term& t : o.terms) {
      Term x = t;
      if (t.inner) {
        x.inner = std::make_shared<synaptic::Operator>(op(*t.inner, env, line));
      } else if (auto v = env.find(t.verb); v != env.end()) {
        if (auto r = t.role.empty() ? env.end() : env.find(t.role); r != env.end() && r->second.kind == Value::Name) x.role = r->second.text;
        const Value& b = v->second;
        const bool verb = b.kind == Value::Operator && b.op.terms.size() == 1 && !b.op.terms[0].inner && !b.op.terms[0].denied &&
                          b.op.terms[0].role.empty() && !b.op.terms[0].inverse;
        if (b.kind == Value::Name) x.verb = b.text;
        else if (verb) x.verb = b.op.terms[0].verb;
        else if (b.kind != Value::Operator) fail(line, t.verb + " is " + what(b) + ", not an operator");
        else if (t.denied || !x.role.empty()) fail(line, "a denial or a role takes a verb, not the operator " + source(b.op));
        else x.verb.clear(), x.inner = std::make_shared<synaptic::Operator>(b.op);
      }
      out.terms.push_back(std::move(x));
    }
    return out;
  }
  Statement statement(const Statement& s, const Env& env, int line) const {
    Statement out = s;
    out.line = line;
    switch (s.kind) {
      case Statement::Define:
        if (s.reasoned) out.subject = put(s.subject, env, line), out.object = put(s.object, env, line);
        else out.op = op(s.op, env, line);
        break;
      case Statement::Fact:
      case Statement::Test:
        out.subject = put(s.subject, env, line), out.op = op(s.op, env, line), out.object = put(s.object, env, line);
        if (out.object.query) fail(line, "a fact or a test names its object");
        if (s.kind == Statement::Fact && out.subject.query) fail(line, "a fact names its subject");
        break;
      case Statement::Query:
        out.op = op(s.op, env, line);
        if (s.askSubject) out.object = put(s.object, env, line);
        else out.subject = put(s.subject, env, line);
        break;
      case Statement::Reason:
        out.subject = put(s.subject, env, line), out.object = put(s.object, env, line);
        break;
      default: break;
    }
    return out;
  }
  synaptic::Concept asConcept(const Value& v, int line) const {
    synaptic::Concept c;
    if (v.kind == Value::Name) c.name = v.text;
    else if (v.kind == Value::Concept) c = v.con;
    else if (v.kind == Value::Read && v.stmt->kind == Statement::Query) c.query = v.stmt;   // its answer, fed on
    else fail(line, std::string("expected a concept, not ") + what(v));
    return c;
  }
  synaptic::Operator asOp(const Value& v, int line) const {
    if (v.kind == Value::Operator) return v.op;
    if (v.kind != Value::Name) fail(line, std::string("expected an operator, not ") + what(v));
    synaptic::Operator o;
    o.terms.push_back(Term{v.text});
    return o;
  }

  // ---- evaluating
  Value eval(const Node& n, const Env& env) {
    switch (n.kind) {
      case Node::Name: return lookup(n.name, env);
      case Node::Text: return text(n.name);
      case Node::List: {
        Value l;
        l.kind = Value::List;
        for (const Ptr& k : n.kids) l.items.push_back(eval(*k, env));
        return l;
      }
      case Node::Quote: return of(Value::Quote, statement(*n.stmt, env, n.line));
      case Node::Read: {
        if (!n.kids.empty() && n.kids[0]->kind == Node::Name)
          if (Value head = lookup(n.kids[0]->name, env); head.kind == Value::Function) {   // an application after all
            for (std::size_t i = 1; i < n.kids.size(); ++i) head = apply(head, eval(*n.kids[i], env), n.line);
            return head;
          }
        Statement s = statement(*n.stmt, env, n.line);
        return reads(s) ? of(Value::Read, std::move(s)) : write(s);
      }
      case Node::Fun: {
        Fn f;
        f.params = n.params, f.body = n.kids[0], f.env = std::make_shared<Env>(env), f.source = n.source;
        return function(std::move(f));
      }
      case Node::Apply: {
        Value f = eval(*n.kids[0], env);
        for (std::size_t i = 1; i < n.kids.size(); ++i) f = apply(f, eval(*n.kids[i], env), n.line);
        return f;
      }
      case Node::Pipe: {
        Value x = eval(*n.kids[0], env);
        return apply(eval(*n.kids[1], env), std::move(x), n.line);
      }
      case Node::Compose: {
        Value a = eval(*n.kids[0], env), b = eval(*n.kids[1], env);
        if (a.kind == Value::Function || b.kind == Value::Function) {
          if (a.kind != Value::Function || b.kind != Value::Function) fail(n.line, "'>>' composes two functions, or two operators");
          Fn f;
          f.builtin = Builtin::Composed, f.arity = 3, f.args = {std::move(a), std::move(b)}, f.source = ">>";
          return function(std::move(f));
        }
        synaptic::Operator o = asOp(a, n.line);
        const synaptic::Operator w = asOp(b, n.line);
        o.terms.insert(o.terms.end(), w.terms.begin(), w.terms.end());
        return of(std::move(o));
      }
      case Node::Match: {
        const std::string k = key(eval(*n.kids[0], env), n.line);
        for (std::size_t i = 0; i < n.patterns.size(); ++i)
          if (n.patterns[i] == "_" || n.patterns[i] == k) return eval(*n.kids[i + 1], env);
        fail(n.line, "no pattern matches " + (k.empty() ? std::string("nothing") : k));
      }
      case Node::If: return truth(eval(*n.kids[0], env)) ? eval(*n.kids[1], env) : eval(*n.kids[2], env);
      case Node::Let: fail(n.line, "a let binds at a program's top level");
      case Node::Rule: fail(n.line, "a rule is made at a program's top level");
    }
    return {};
  }
  Value write(const Statement& s) {
    const std::string said = compiling_ ? host_.program(s) : host_.reply(s);
    return said.empty() ? Value{} : text(said);
  }
  // f x: a function called (or given one more argument); an operator applied to a concept -- the query (x f ?).
  Value apply(const Value& f, Value x, int line) {
    if (f.kind == Value::Name || f.kind == Value::Operator) {
      Statement q;
      q.kind = Statement::Query, q.line = line, q.subject = asConcept(x, line), q.op = asOp(f, line);
      return of(Value::Read, std::move(q));
    }
    if (f.kind != Value::Function) fail(line, std::string(what(f)) + " is not a function");
    Fn g = *f.fn;
    g.args.push_back(std::move(x));
    const std::size_t need = g.builtin == Builtin::None ? g.params.size() : g.arity;
    if (g.args.size() < need) return function(std::move(g));
    if (g.builtin != Builtin::None) return builtin(g, line);
    Env env = *g.env;
    for (std::size_t i = 0; i < g.params.size(); ++i) env[g.params[i]] = std::move(g.args[i]);
    const Deeper deeper(calls_, line);
    return eval(*g.body, env);
  }
  std::vector<Value> items(const Value& v, int line) {
    if (v.kind == Value::List) return v.items;
    if (v.kind == Value::Read && v.stmt->kind == Statement::Query) {   // a query's answers
      std::vector<Value> out;
      for (auto& a : host_.ranked(*v.stmt)) out.push_back(name(std::move(a)));
      return out;
    }
    fail(line, std::string("expected a list, or a query's answers, not ") + what(v));
  }
  const Statement& statementOf(const Value& v, int line) const {
    if ((v.kind == Value::Read || v.kind == Value::Quote) && v.stmt) return *v.stmt;
    if (v.kind == Value::Concept && v.con.query) return *v.con.query;
    fail(line, std::string("expected a statement, not ") + what(v));
  }
  Value builtin(const Fn& f, int line) {
    const auto& a = f.args;
    switch (f.builtin) {
      case Builtin::Show: return text(shown(a[0]));
      case Builtin::Compile: return text(host_.program(statementOf(a[0], line)));
      case Builtin::Run: {
        if (a[0].kind == Value::Read) return a[0];
        if (a[0].kind != Value::Quote) fail(line, std::string("run takes a quotation, not ") + what(a[0]));
        return reads(*a[0].stmt) ? of(Value::Read, *a[0].stmt) : write(*a[0].stmt);
      }
      case Builtin::Answers: {
        Value l;
        l.kind = Value::List, l.items = items(a[0], line);
        return l;
      }
      case Builtin::Top: {
        const std::vector<Value> all = items(a[0], line);
        return all.empty() ? text("nothing on that") : all.front();
      }
      case Builtin::Map:
      case Builtin::Filter: {
        Value l;
        l.kind = Value::List;
        for (Value& x : items(a[1], line)) {
          Value y = apply(a[0], x, line);
          if (f.builtin == Builtin::Map) l.items.push_back(std::move(y));
          else if (truth(y)) l.items.push_back(std::move(x));
        }
        return l;
      }
      case Builtin::Is: {   // is o (s v ?): the test s v o?  --  is s (? v o): the test s v o?
        if (a[1].kind != Value::Read || a[1].stmt->kind != Statement::Query) fail(line, "is takes a concept and a query");
        Statement t = *a[1].stmt;
        const synaptic::Concept c = asConcept(a[0], line);
        if (c.query) fail(line, "a test names its object");
        if (t.askSubject) t.subject = c;
        else t.object = c;
        if (t.object.query) fail(line, "a test names its object");
        t.kind = Statement::Test, t.askSubject = false;
        return of(Value::Read, std::move(t));
      }
      case Builtin::Simplify:
        if (a[0].kind == Value::Operator || a[0].kind == Value::Name) return of(normal(asOp(a[0], line)));
        return of(a[0].kind == Value::Quote ? Value::Quote : Value::Read, normal(statementOf(a[0], line)));
      case Builtin::Inverse: {
        synaptic::Operator o;
        Term t;
        t.inner = std::make_shared<synaptic::Operator>(asOp(a[0], line)), t.inverse = true;
        o.terms.push_back(std::move(t));
        return of(normal(o));
      }
      case Builtin::Parse: {
        if (a[0].kind != Value::Rule) fail(line, std::string("parse takes a rule, not ") + what(a[0]));
        if (a[1].kind != Value::Text && a[1].kind != Value::Name) fail(line, std::string("parse reads a string, not ") + what(a[1]));
        const std::vector<std::string> w = words(a[1].text);
        if (w.size() > kWords) fail(line, "a rule reads a sentence: " + std::to_string(kWords) + " words at most");
        Memo memo;
        memo.line = line;
        memo_ = &memo;
        std::shared_ptr<const Parsed> got;
        try {
          got = parsed(a[0].fn, w, 0, w.size(), 0);
        } catch (...) {
          memo_ = nullptr;
          throw;
        }
        memo_ = nullptr;
        return got ? acted(*got, line) : text("no parse");
      }
      case Builtin::Words: {
        if (a[0].kind != Value::Text && a[0].kind != Value::Name) fail(line, std::string("words reads a string, not ") + what(a[0]));
        Value l;
        l.kind = Value::List;
        for (auto& w : words(a[0].text)) l.items.push_back(name(std::move(w)));
        return l;
      }
      case Builtin::Composed: return apply(a[1], apply(a[0], a[2], line), line);
      case Builtin::Named: {   // concept h ms: the concept h, turned by the modifiers ms (said before it: the last nearest)
        if (a[0].kind != Value::Name) fail(line, std::string("concept names its head, not ") + what(a[0]));
        Value c;
        c.kind = Value::Concept, c.con.name = a[0].text;
        if (a[1].kind == Value::List) {
          for (auto it = a[1].items.rbegin(); it != a[1].items.rend(); ++it)
            if (it->kind == Value::Name && it->text != c.con.name) c.con.mods.push_back(it->text);
        } else if (a[1].kind == Value::Name && a[1].text != c.con.name) {
          c.con.mods.push_back(a[1].text);
        }
        return c;
      }
      case Builtin::None: break;
    }
    return {};
  }

  // ---- a grammar's rules: a sentence's words matched, then the actions run (a match tried and let go does nothing)
  static std::vector<std::string> words(std::string_view t) {   // words; '?' and '!' each one; the rest of the marks none
    std::vector<std::string> out;
    for (std::size_t i = 0; i < t.size();) {
      const auto u = static_cast<unsigned char>(t[i]);
      if (std::isalnum(u) || t[i] == '_' || t[i] == '-' || t[i] == '\'' || u >= 0x80) {
        std::size_t j = i;
        while (j < t.size() && (std::isalnum(static_cast<unsigned char>(t[j])) || t[j] == '_' || t[j] == '-' || t[j] == '\'' ||
                                static_cast<unsigned char>(t[j]) >= 0x80))
          ++j;
        out.emplace_back(t.substr(i, j - i)), i = j;
      } else {
        if (t[i] == '?' || t[i] == '!') out.emplace_back(1, t[i]);
        ++i;
      }
    }
    return out;
  }
  static bool same(std::string_view a, std::string_view b) {   // case aside
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
      if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
  }
  struct Parsed;
  struct Caught {
    std::string name;
    std::vector<std::string> words;          // a word capture's words (the memory's names, for a typed one)
    std::vector<std::shared_ptr<const Parsed>> subs;   // a rule capture's matches
    bool list = false;                       // repeated: a list, however many
  };
  struct Parsed {
    std::shared_ptr<const Fn> rule;
    std::size_t alt = 0;
    std::vector<Caught> caught;
  };
  static constexpr int kDeepest = 32;               // rules within rules, at most
  static constexpr std::size_t kWords = 256;         // the words a rule reads at once
  static constexpr std::size_t kTries = 2000000;     // the elements a parse tries, at most: a rule set whose repetitions
                                                     // and alternatives would try more is said to be too much
  // A parse under way: each rule's match over each span found once (a packrat parser's memo) -- so a rule that names
  // itself is tried once a span, and one that starts with itself fails there rather than going round -- and the
  // elements tried so far.
  struct Memo {
    std::map<std::tuple<const Fn*, std::size_t, std::size_t>, std::shared_ptr<const Parsed>> done;
    std::set<std::tuple<const Fn*, std::size_t, std::size_t>> trying;
    std::size_t tries = 0;
    int line = 0;
  };
  Memo* memo_ = nullptr;
  // Rule `r` matched against words [from, to), whole: the first alternative that matches, or null.
  std::shared_ptr<const Parsed> parsed(const std::shared_ptr<const Fn>& r, const std::vector<std::string>& w, std::size_t from,
                                       std::size_t to, int depth) {
    if (depth > kDeepest) return nullptr;
    const auto key = std::make_tuple(r.get(), from, to);
    if (auto d = memo_->done.find(key); d != memo_->done.end()) return d->second;
    if (!memo_->trying.insert(key).second) return nullptr;   // the rule within itself, over the same words: not there
    std::shared_ptr<const Parsed> got;
    const Node& n = *r->body;
    for (std::size_t a = 0; a < n.alts.size() && !got; ++a) {
      auto p = std::make_shared<Parsed>();
      p->rule = r, p->alt = a;
      if (matches(n.alts[a], 0, w, from, to, depth, p->caught)) got = p;
    }
    memo_->trying.erase(key);
    return memo_->done[key] = got;
  }
  // One element's single match at word `at`: its capture's word (the memory's name, when typed), or nothing.
  bool one(const Element& e, const std::vector<std::string>& w, std::size_t at, std::size_t to, std::string& got) {
    if (at >= to) return false;
    if (!e.word.empty()) return same(w[at], e.word);
    if (e.type.empty()) return got = w[at], true;
    if (e.type != "concept" && e.type != "operator") {   // a class: the word itself, where it lies in the class's cap
      const bool word = e.type == "word";               // "word": a word the memory reads as none of its concepts
      if (word ? host_.is(w[at], "") : !host_.is(w[at], e.type)) return false;
      return got = w[at], true;
    }
    got = host_.named(w[at], e.type == "operator");
    return !got.empty();
  }
  bool matches(const std::vector<Element>& alt, std::size_t i, const std::vector<std::string>& w, std::size_t at, std::size_t to,
               int depth, std::vector<Caught>& caught) {
    if (++memo_->tries > kTries) throw SyntaxError(memo_->line, "the rules try too much to read this: more than " + std::to_string(kTries) + " steps");
    if (i == alt.size()) return at == to;
    const Element& e = alt[i];
    const std::size_t least = e.repeat == '+' || !e.repeat ? 1 : 0;
    const std::size_t most = e.repeat == '*' || e.repeat == '+' ? to - at : 1;
    const auto ruleOf = e.type.empty() || e.type == "concept" || e.type == "operator" ? env_.end() : env_.find(e.type);
    const bool ruled = ruleOf != env_.end() && ruleOf->second.kind == Value::Rule;   // else a class (one)
    if (ruled) {   // another rule's matches: the longest first
      const auto v = ruleOf;
      std::function<bool(std::size_t, Caught&)> next = [&](std::size_t pos, Caught& c) -> bool {
        if (c.subs.size() >= least) {
          caught.push_back(c);
          if (matches(alt, i + 1, w, pos, to, depth, caught)) return true;
          caught.pop_back();
        }
        if (c.subs.size() >= most) return false;
        for (std::size_t end = to; end > pos; --end)
          if (auto p = parsed(v->second.fn, w, pos, end, depth + 1)) {
            c.subs.push_back(p);
            if (next(end, c)) return true;
            c.subs.pop_back();
          }
        return false;
      };
      Caught c;
      c.name = e.capture, c.list = e.repeat == '*' || e.repeat == '+';
      return next(at, c);
    }
    std::vector<std::string> run;   // as many as match, then fewer
    for (std::string got; run.size() < most && one(e, w, at + run.size(), to, got);) run.push_back(got);
    for (std::size_t k = run.size() + 1; k-- > least;) {
      if (!e.capture.empty()) {
        Caught c;
        c.name = e.capture, c.list = e.repeat == '*' || e.repeat == '+';
        c.words.assign(run.begin(), run.begin() + std::ptrdiff_t(k));
        caught.push_back(std::move(c));
      }
      if (matches(alt, i + 1, w, at + k, to, depth, caught)) return true;
      if (!e.capture.empty()) caught.pop_back();
    }
    return false;
  }
  // The action of a match, its captures bound: a word (or none, for an optional one not there), a list of them, or the
  // value of another rule's action.
  Value acted(const Parsed& p, int line) {
    Env env = *p.rule->env;
    for (const Caught& c : p.caught) {
      Value v;
      if (!c.subs.empty() || (c.words.empty() && c.list)) {
        std::vector<Value> vs;
        for (const auto& s : c.subs) vs.push_back(acted(*s, line));
        for (const auto& x : c.words) vs.push_back(name(x));
        if (c.list) v.kind = Value::List, v.items = std::move(vs);
        else if (!vs.empty()) v = std::move(vs.front());
      } else if (c.list) {
        v.kind = Value::List;
        for (const auto& x : c.words) v.items.push_back(name(x));
      } else if (!c.words.empty()) {
        v = name(c.words.front());
      }
      env[c.name] = std::move(v);
    }
    return eval(*p.rule->body->kids[p.alt], env);
  }

  // ---- what a value says, how it is shown, what it matches
  std::string said(const Value& v) {
    switch (v.kind) {
      case Value::None: return {};
      case Value::Name:
      case Value::Text: return v.text;
      case Value::Concept: return v.con.query ? said(of(Value::Read, *v.con.query)) : source(v.con);
      case Value::Operator: return source(v.op);
      case Value::Read: return compiling_ ? host_.program(*v.stmt) : host_.reply(*v.stmt);
      case Value::Quote: return "<@ " + source(*v.stmt) + " @>";
      case Value::Function:
      case Value::Rule: return v.fn->source;
      case Value::List: {
        std::string out = "[";
        for (std::size_t i = 0; i < v.items.size(); ++i) out += (i ? "; " : "") + said(v.items[i]);
        return out + "]";
      }
    }
    return {};
  }
  std::string shown(const Value& v) const {
    switch (v.kind) {
      case Value::Text: return "\"" + v.text + "\"";
      case Value::Read:
      case Value::Quote: return source(*v.stmt);
      case Value::Concept: return source(v.con);
      case Value::Operator: return source(v.op);
      case Value::List: {
        std::string out = "[";
        for (std::size_t i = 0; i < v.items.size(); ++i) out += (i ? "; " : "") + shown(v.items[i]);
        return out + "]";
      }
      case Value::Function:
      case Value::Rule: return v.fn->source;
      case Value::Name: return v.text;
      case Value::None: return "()";
    }
    return {};
  }
  // What a match compares: a query's first answer ("" for none), a test's yes / no / unknown, a name or a string.
  std::string key(const Value& v, int line) {
    switch (v.kind) {
      case Value::Name:
      case Value::Text: return v.text;
      case Value::Concept:
        if (!v.con.query) return v.con.name;
        return key(of(Value::Read, *v.con.query), line);
      case Value::Read:
        if (v.stmt->kind == Statement::Query) {
          const auto all = host_.ranked(*v.stmt);
          return all.empty() ? std::string() : all.front();
        }
        return host_.reply(*v.stmt);
      default: fail(line, std::string("a match takes a read, a name or a string, not ") + what(v));
    }
  }
  bool truth(const Value& v) {
    switch (v.kind) {
      case Value::None: return false;
      case Value::Name:
      case Value::Text: return !v.text.empty() && v.text != "no" && v.text != "unknown";
      case Value::List: return !v.items.empty();
      case Value::Read:
        if (v.stmt->kind == Statement::Test) return host_.reply(*v.stmt) == "yes";
        if (v.stmt->kind == Statement::Query) return !host_.ranked(*v.stmt).empty();
        return host_.reply(*v.stmt) != "no chain";
      default: return true;
    }
  }
};

}  // namespace synaptic::code
