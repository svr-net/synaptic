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
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "synaptic/syntax.hpp"

namespace synaptic::code {


struct Fn;
// A grammar's rule as elliptic CGA (the owner's): compiled into an automaton whose states are concepts of a memory of
// their own and whose steps are its facts -- "p L q": from state p, a word of class L is read at state q. A sentence is
// read by turning the states it is in by each word's classes' operators: the caps the points land in are the states it
// is in next; it is read where the last lands in the cap of "accept" (the host's walk). Each state is an element of a
// rule within the rules it is read in (`stack`), so the states a sentence was read at say which word each element
// caught -- and the rules' actions run on those, as written.
// The operator a rule's word is read by ("w-" and the word, in lower case; a byte no name holds, as _xHH).
inline std::string literalOf(std::string_view word) {
  std::string out = "w-";
  for (const char ch : word) {
    const auto u = static_cast<unsigned char>(ch);
    if (std::isalnum(u) || ch == '-' || ch == '\'' || u >= 0x80) out += char(std::tolower(u));
    else out += "_x" + std::string(1, "0123456789abcdef"[u >> 4]) + "0123456789abcdef"[u & 15];
  }
  return out;
}
struct Automaton {
  struct Frame {
    std::uint32_t rule = 0;   // in `rules`
    std::size_t alt = 0, elem = 0;
  };
  struct State {
    std::vector<Frame> stack;   // the rules it is read within; the last, the element it reads a word at
    std::string label;          // the class of word it reads: a class, "word", "any" (any word), or "w-" its word
    int turn = 0;               // a repeated element's two states, read in turn (no state steps into itself: a fact's
                                // two ends are two points)
  };
  // The steps from a state -- "p L q": from p, a word of class L is read at q -- and whether a sentence may end at it.
  struct From {
    std::vector<std::pair<std::string, std::uint32_t>> steps;
    bool accept = false;
  };
  // A state's steps, worked out the first time a sentence reaches it: the rules are inlined within each other, so the
  // automaton holds far more states than sentences reach, and only those reached are ever made.
  const From& from(std::uint32_t p) const {
    if (p >= froms_.size() || !made_[p]) expand_(p);
    return froms_[p];
  }
  // The states made so far (a deque: a state's place never moves as more are made); 0: where a sentence starts.
  const State& state(std::uint32_t q) const { return states_[q]; }
  const std::shared_ptr<const Fn>& rule(std::uint32_t r) const { return rules_[r]; }

 private:
  friend class Evaluator;
  mutable std::deque<State> states_;
  mutable std::vector<std::shared_ptr<const Fn>> rules_;
  mutable std::vector<From> froms_;
  mutable std::vector<std::uint8_t> made_;
  std::function<void(std::uint32_t)> expand_;
};
// What the code layer asks of the interpreter: a statement run, a query's answers, a statement's program.
struct Host {
  virtual ~Host() = default;
  virtual std::string reply(const Statement& s) = 0;                 // run: what it says ("" for a write that says nothing)
  virtual std::vector<std::string> ranked(const Statement& s) = 0;   // a query's answers by name, deepest first
  virtual std::string program(const Statement& s) = 0;               // the machine's instructions (a write: its turns)
  virtual std::string named(const std::string& word, bool op) = 0;   // the memory's name a word reads as ("": none)
  // Whether a word is of a class: the word's concept, turned by "be", lies in the class's cap (a test of the memory's;
  // false where the memory names no such concept). The word's concept is itself, or the memory's name nearest it inside
  // that name's cell (the Lexicon). Of no class named (""): whether the memory answers the word's concept "be" at all.
  virtual bool is(const std::string& word, const std::string& cls) = 0;
  // The states a rule's automaton reads words at, one a word: every reading its geometry gives as deepest (none where
  // it reads them in no way) -- the walk of the memory the automaton's steps are facts of. `each`: a form's walk --
  // each alternative of the rule its own, every reading of it as deep as its deepest (how deep alone: the turns and the
  // geometry's tie-break left out), so every way a form reads the words is given.
  virtual std::vector<std::vector<std::uint32_t>> walk(const Automaton& a, const std::vector<std::string>& words, bool each = false) = 0;
  // ---- skills: a compiled operator run on the memory's concepts (the owner's: a skill a generic inference engine,
  // the memory its input). Its context from a concept: the facts on its way, each step to every cap the turned point
  // lands in at its centre. Its domain: the concepts it reaches something from. The skills: the memory's definitions.
  virtual std::vector<Statement> context(const synaptic::Operator& skill, const std::string& from) = 0;
  virtual std::vector<std::string> domain(const synaptic::Operator& skill) = 0;
  virtual std::vector<std::string> skills() = 0;
};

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
enum class Builtin { None, Show, Compile, Run, Answers, Top, Map, Filter, Is, Simplify, Inverse, Parse, Words, Composed, Named, Context, Domain, Skills };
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
  // The memory replaced under it: its host and the program's bindings stay.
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
    const auto at = automaton(r);
    if (!at || w.empty() || w.size() > kWords) return out;
    std::set<std::string> said;   // each reading's statements, a statement once whichever readings say it
    for (const std::vector<std::uint32_t>& path : host_.walk(*at, w)) {
      std::vector<Statement> one;
      try {
        collect(actedOn(*at, path, w, 0), one);
      } catch (const SyntaxError&) {   // an action that does not hold: nothing read by this reading
        continue;
      }
      for (Statement& st : one)
        if (said.insert(source(st)).second) out.push_back(std::move(st));
    }
    return out;
  }
  // A form (rule `r` read as a form): each reading of each alternative as deep as its deepest (Host::walk, each), in
  // the alternatives' order -- the words each of its captures read, as written (a capture that read none: there,
  // empty), and the rules its action names, each to say them forwards. No action is run: a form's action is the
  // names of the rules that say it.
  struct Formed {
    std::size_t alt = 0;
    std::map<std::string, std::vector<std::string>> parts;
    std::vector<std::string> says;
  };
  std::vector<Formed> formed(const std::string& r, const std::vector<std::string>& w) {
    std::vector<Formed> out;
    const auto at = automaton(r);
    if (!at || w.empty() || w.size() > kWords) return out;
    for (const std::vector<std::uint32_t>& path : host_.walk(*at, w, true)) {
      const Automaton::Frame& top = at->state(path[0]).stack[0];
      const auto& rule = at->rule(top.rule);
      const auto& alt = rule->body->alts[top.alt];
      Formed f;
      f.alt = top.alt;
      for (const Element& e : alt)
        if (!e.capture.empty()) f.parts[e.capture];
      for (std::size_t i = 0; i < w.size(); ++i)
        if (const Element& e = alt[at->state(path[i]).stack[0].elem]; !e.capture.empty()) f.parts[e.capture].push_back(w[i]);
      namesOf(*rule->body->kids[top.alt], f.says);
      out.push_back(std::move(f));
    }
    std::stable_sort(out.begin(), out.end(), [](const Formed& a, const Formed& b) { return a.alt < b.alt; });
    return out;
  }
  // The captures rule `r`'s alternatives name.
  std::set<std::string> captures(const std::string& r) {
    std::set<std::string> out;
    if (const auto v = env_.find(r); v != env_.end() && v->second.kind == Value::Rule)
      for (const auto& alt : v->second.fn->body->alts)
        for (const Element& e : alt)
          if (!e.capture.empty()) out.insert(e.capture);
    return out;
  }
  // The type of capture `c` in rule `r` (its first alternative that names it): "" for any word.
  std::string captureType(const std::string& r, const std::string& c) {
    if (const auto v = env_.find(r); v != env_.end() && v->second.kind == Value::Rule)
      for (const auto& alt : v->second.fn->body->alts)
        for (const Element& e : alt)
          if (e.capture == c) return e.type;
    return {};
  }
  static void namesOf(const Node& n, std::vector<std::string>& out) {
    if (n.kind == Node::Name) out.push_back(n.name);
    else if (n.kind == Node::List)
      for (const Ptr& k : n.kids) namesOf(*k, out);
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
      // a rule's name names one rule: a second of the same name would take the first's place unseen
      if (const auto it = env_.find(n.name); it != env_.end() && it->second.kind == Value::Rule)
        throw std::runtime_error("rule " + n.name + " is defined twice");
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
        {"words", {Builtin::Words, 1}},     {"concept", {Builtin::Named, 2}},   {"context", {Builtin::Context, 2}},
        {"domain", {Builtin::Domain, 1}},   {"skills", {Builtin::Skills, 1}}};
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
      } else {
        // a role bound to a preposition the rule read takes it, whether the verb is bound or said ("be@p")
        if (auto r = t.role.empty() ? env.end() : env.find(t.role); r != env.end() && r->second.kind == Value::Name) x.role = r->second.text;
        const auto v = env.find(t.verb);
        if (v == env.end()) {
          out.terms.push_back(std::move(x));
          continue;
        }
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
      case Node::List: {   // a list's items, a list among them spliced in: [a; bs; c] is a, each of bs, c
        Value l;
        l.kind = Value::List;
        for (const Ptr& k : n.kids) {
          Value v = eval(*k, env);
          if (v.kind == Value::List) l.items.insert(l.items.end(), std::make_move_iterator(v.items.begin()), std::make_move_iterator(v.items.end()));
          else l.items.push_back(std::move(v));
        }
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
        std::string r;
        for (const auto& [n, v] : env_)
          if (v.kind == Value::Rule && v.fn == a[0].fn) r = n;
        const auto at = automaton(r);
        const std::vector<std::vector<std::uint32_t>> paths = at && !w.empty() ? host_.walk(*at, w) : std::vector<std::vector<std::uint32_t>>{};
        if (paths.empty()) return text("no parse");
        if (paths.size() == 1) return actedOn(*at, paths[0], w, line);
        Value l;   // readings as deep as each other: each one's value
        l.kind = Value::List;
        for (const auto& path : paths) l.items.push_back(actedOn(*at, path, w, line));
        return l;
      }
      case Builtin::Words: {
        if (a[0].kind != Value::Text && a[0].kind != Value::Name) fail(line, std::string("words reads a string, not ") + what(a[0]));
        Value l;
        l.kind = Value::List;
        for (auto& w : words(a[0].text)) l.items.push_back(name(std::move(w)));
        return l;
      }
      case Builtin::Composed: return apply(a[1], apply(a[0], a[2], line), line);
      case Builtin::Context: {   // context SKILL CONCEPT: the facts the skill goes through from the concept
        Value l;
        l.kind = Value::List;
        for (Statement& st : host_.context(asOp(a[0], line), asConcept(a[1], line).name)) l.items.push_back(of(Value::Quote, std::move(st)));
        return l;
      }
      case Builtin::Domain: {   // domain SKILL: the concepts it reaches something from
        Value l;
        l.kind = Value::List;
        for (std::string& n : host_.domain(asOp(a[0], line))) l.items.push_back(name(std::move(n)));
        return l;
      }
      case Builtin::Skills: {   // skills _: the memory's skills, by name (what it is given is not read)
        Value l;
        l.kind = Value::List;
        for (std::string& n : host_.skills()) l.items.push_back(name(std::move(n)));
        return l;
      }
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
  // A text with its typographic marks as the plain ones: a curly apostrophe an apostrophe, a hyphen's other spellings
  // a hyphen, and a dash, a curly or angled quote and an ellipsis a space -- marks, never letters of a word (every
  // other byte above ASCII is a letter of some script).
  static std::string plain(std::string_view t) {
    std::string out;
    out.reserve(t.size());
    for (std::size_t i = 0; i < t.size(); ++i) {
      const auto b = [&](std::size_t k) { return i + k < t.size() ? static_cast<unsigned char>(t[i + k]) : 0u; };
      if (b(0) == 0xE2 && b(1) == 0x80) {
        const unsigned c = b(2);
        if (c == 0x98 || c == 0x99) { out += '\''; i += 2; continue; }                       // ‘ ’
        if (c == 0x90 || c == 0x91) { out += '-'; i += 2; continue; }                         // ‐ ‑
        if ((c >= 0x92 && c <= 0x95) || (c >= 0x9A && c <= 0x9F) || c == 0xA6) { out += ' '; i += 2; continue; }   // – — ― ‚ “ ” „ ‟ …
      }
      if (b(0) == 0xC2 && (b(1) == 0xAB || b(1) == 0xBB)) { out += ' '; i += 1; continue; }   // « »
      out += t[i];
    }
    return out;
  }
  static std::vector<std::string> words(std::string_view text) {   // words; '?' and '!' each one; the rest of the marks none
    const std::string held = plain(text);
    const std::string_view t = held;
    std::vector<std::string> out;
    for (std::size_t i = 0; i < t.size();) {
      const auto u = static_cast<unsigned char>(t[i]);
      if (std::isalnum(u) || t[i] == '_' || t[i] == '-' || t[i] == '\'' || u >= 0x80) {
        std::size_t j = i;
        while (j < t.size() && (std::isalnum(static_cast<unsigned char>(t[j])) || t[j] == '_' || t[j] == '-' || t[j] == '\'' ||
                                static_cast<unsigned char>(t[j]) >= 0x80))
          ++j;
        // a word is letters or digits, with marks only inside it: a run of marks alone ("--", "-") is no word, and
        // the marks at a word's ends ("-like", "word--") are not of it
        std::size_t a = i, b = j;
        const auto mark = [&](std::size_t k) { return t[k] == '-' || t[k] == '\'' || t[k] == '_'; };
        while (a < b && mark(a)) ++a;
        while (b > a && mark(b - 1)) --b;
        if (b > a) out.emplace_back(t.substr(a, b - a));
        i = j;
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

  static constexpr std::size_t kWords = 256;   // the words a rule reads at once
  static constexpr int kNested = 3;            // a rule within itself, at most so deep (no left recursion, no loop)

 public:
  // ---- a grammar's rules as elliptic CGA (Automaton, above)
  // Rule `r` compiled; null where `r` is no rule.
  std::shared_ptr<const Automaton> automaton(const std::string& r) {
    if (const auto it = automata_.find(r); it != automata_.end()) return it->second;
    const auto v = env_.find(r);
    if (v == env_.end() || v->second.kind != Value::Rule) return nullptr;
    auto a = std::make_shared<Automaton>();
    auto c = std::make_shared<Compiler>(Compiler{*this, *a, {}, {}, {}});
    c->ruleOf(v->second.fn);
    a->states_.push_back({});
    const std::shared_ptr<const Fn> top = v->second.fn;
    a->expand_ = [c, top](std::uint32_t p) {
      Automaton& at = c->a;
      std::vector<std::uint32_t> next;   // the states a step reaches, ascending once each (sorted below)
      bool end = false;
      if (p == 0) {
        for (std::size_t alt = 0; alt < top->body->alts.size(); ++alt) c->advance({{0, alt, 0}}, 0, next, end);
      } else {
        const auto stack = at.states_[p].stack;
        const Element& e = c->elementAt(stack.back());
        if (e.repeat == '*' || e.repeat == '+') next.push_back(c->stateOf(stack, 1 - at.states_[p].turn));
        c->advance(stack, stack.back().elem + 1, next, end);
      }
      Compiler::once(next);
      if (at.froms_.size() < at.states_.size()) at.froms_.resize(at.states_.size()), at.made_.resize(at.states_.size(), 0);
      Automaton::From& f = at.froms_[p];
      f.accept = end;
      for (const std::uint32_t q : next) f.steps.push_back({at.states_[q].label, q});
      at.made_[p] = 1;
    };
    return automata_[r] = a;
  }
  // What rule `r` reads words as, the states the host walked them through (`path`, one a word) given: its action's value.
  Value actedOn(const Automaton& a, const std::vector<std::uint32_t>& path, const std::vector<std::string>& w, int line) {
    return acted(*built(a, path, w, 0, 0, path.size()), line);
  }

 private:
  std::map<std::string, std::shared_ptr<const Automaton>> automata_;
  struct Compiler {
    Evaluator& ev;
    Automaton& a;
    std::map<const Fn*, std::uint32_t> ruleAt;
    std::unordered_map<std::string, std::uint32_t> stateAt;
    std::map<std::pair<std::string, std::size_t>, std::pair<std::vector<std::uint32_t>, bool>> advanced;
    // states gathered: ascending, each once
    static void once(std::vector<std::uint32_t>& v) {
      std::sort(v.begin(), v.end());
      v.erase(std::unique(v.begin(), v.end()), v.end());
    }
    std::uint32_t ruleOf(const std::shared_ptr<const Fn>& f) {
      if (const auto it = ruleAt.find(f.get()); it != ruleAt.end()) return it->second;
      a.rules_.push_back(f);
      return ruleAt[f.get()] = std::uint32_t(a.rules_.size() - 1);
    }
    const Element& elementAt(const Automaton::Frame& f) const { return a.rules_[f.rule]->body->alts[f.alt][f.elem]; }
    // a stack's first frames as a key: each frame's rule, alternative and element, their bytes as they are
    static std::string key(const std::vector<Automaton::Frame>& s, std::size_t upTo) {
      std::string k;
      k.reserve(upTo * 12 + 8);
      for (std::size_t d = 0; d < upTo; ++d) {
        const std::uint32_t f[3] = {s[d].rule, std::uint32_t(s[d].alt), std::uint32_t(s[d].elem)};
        k.append(reinterpret_cast<const char*>(f), sizeof f);
      }
      return k;
    }
    std::shared_ptr<const Fn> ruleNamed(const std::string& n) const {
      const auto v = ev.env_.find(n);
      return v != ev.env_.end() && v->second.kind == Value::Rule ? v->second.fn : nullptr;
    }
    static std::string labelOf(const Element& e) {
      if (!e.word.empty()) return literalOf(e.word);
      if (e.type.empty()) return "any";
      return e.type;   // a class, "word", or "concept" / "operator": a word the memory names (the name nearest it)
    }
    std::uint32_t stateOf(const std::vector<Automaton::Frame>& s, int turn = 0) {
      std::string k = key(s, s.size());
      k.push_back(char(turn));
      if (const auto it = stateAt.find(k); it != stateAt.end()) return it->second;
      a.states_.push_back({s, labelOf(elementAt(s.back())), turn});
      return stateAt[k] = std::uint32_t(a.states_.size() - 1);
    }
    // The states a word may next be read at, from element `i` of the top frame's alternative on (and whether the
    // sentence may end there).
    void advance(std::vector<Automaton::Frame> s, std::size_t i, std::vector<std::uint32_t>& out, bool& end) {
      std::pair<std::string, std::size_t> memo = {key(s, s.size() - 1), i};
      const std::uint32_t top[2] = {s.back().rule, std::uint32_t(s.back().alt)};
      memo.first.append(reinterpret_cast<const char*>(top), sizeof top);
      if (const auto it = advanced.find(memo); it != advanced.end()) {
        out.insert(out.end(), it->second.first.begin(), it->second.first.end()), end = end || it->second.second;
        return;
      }
      std::vector<std::uint32_t> got;
      bool ends = false;
      const auto& alt = a.rules_[s.back().rule]->body->alts[s.back().alt];
      if (i == alt.size()) {   // the alternative read whole: on in the rule it is read within
        s.pop_back();
        if (s.empty()) {
          ends = true;
        } else {
          const Element& e = elementAt(s.back());
          if (e.repeat == '*' || e.repeat == '+') descend(s, got, ends);   // once more
          advance(s, s.back().elem + 1, got, ends);
        }
      } else {
        const Element& e = alt[i];
        s.back().elem = i;
        const std::shared_ptr<const Fn> sub = e.word.empty() && !e.type.empty() ? ruleNamed(e.type) : nullptr;
        if (sub) descend(s, got, ends);
        else got.push_back(stateOf(s));
        if (e.repeat == '?' || e.repeat == '*') advance(s, i + 1, got, ends);
      }
      once(got);
      out.insert(out.end(), got.begin(), got.end()), end = end || ends;
      advanced[memo] = {std::move(got), ends};
    }
    // Into the rule the top frame's element names: each of its alternatives, from its first element.
    void descend(const std::vector<Automaton::Frame>& s, std::vector<std::uint32_t>& out, bool& end) {
      const std::shared_ptr<const Fn> sub = ruleNamed(elementAt(s.back()).type);
      const std::uint32_t r = ruleOf(sub);
      int within = 0;
      for (const auto& f : s) within += f.rule == r;
      if (within >= kNested) return;
      for (std::size_t alt = 0; alt < sub->body->alts.size(); ++alt) {
        auto t = s;
        t.push_back({r, alt, 0});
        advance(t, 0, out, end);
      }
    }
  };
  // Whether word b, read at state sb after word a at sa, is in the same match of the rule at depth d as a: read at the
  // same alternative, at an element after a's -- or at a's own, where it is a repeated word, or a rule (a match of it
  // goes on, or another begins, within this one).
  static bool sameMatch(const Automaton& at, const Automaton::State& sa, const Automaton::State& sb, std::size_t d) {
    if (d >= sa.stack.size() || d >= sb.stack.size()) return false;
    const auto &fa = sa.stack[d], &fb = sb.stack[d];
    if (fa.rule != fb.rule || fa.alt != fb.alt) return false;
    if (fb.elem != fa.elem) return fb.elem > fa.elem;
    const bool wa = d + 1 == sa.stack.size(), wb = d + 1 == sb.stack.size();
    if (wa != wb) return false;
    if (!wa) return true;
    const Element& e = at.rule(fa.rule)->body->alts[fa.alt][fa.elem];
    return e.repeat == '*' || e.repeat == '+';
  }
  // The match of the rule at depth d that words [b, e) were read in, as the actions take it.
  std::shared_ptr<const Parsed> built(const Automaton& at, const std::vector<std::uint32_t>& path, const std::vector<std::string>& w,
                                      std::size_t d, std::size_t b, std::size_t e) {
    auto p = std::make_shared<Parsed>();
    const Automaton::Frame& f = at.state(path[b]).stack[d];
    p->rule = at.rule(f.rule), p->alt = f.alt;
    const auto& alt = at.rule(f.rule)->body->alts[f.alt];
    for (std::size_t k = 0; k < alt.size(); ++k) {
      const Element& el = alt[k];
      if (el.capture.empty()) continue;
      Caught c;
      c.name = el.capture, c.list = el.repeat == '*' || el.repeat == '+';
      for (std::size_t i = b; i < e;) {
        const auto& st = at.state(path[i]);
        if (st.stack[d].elem != k) { ++i; continue; }
        if (st.stack.size() == d + 1) {   // a word read at this element: itself, or the memory's name it reads as
          c.words.push_back(el.type == "concept" || el.type == "operator" ? host_.named(w[i], el.type == "operator") : w[i]), ++i;
          continue;
        }
        std::size_t j = i + 1;   // a match of the rule it names: the words read within it, in one match
        while (j < e && at.state(path[j]).stack[d].elem == k && sameMatch(at, at.state(path[j - 1]), at.state(path[j]), d + 1)) ++j;
        c.subs.push_back(built(at, path, w, d + 1, i, j));
        i = j;
      }
      p->caught.push_back(std::move(c));
    }
    return p;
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
