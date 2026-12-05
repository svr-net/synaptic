// qecga/acts.hpp -- the English program's rule actions as a memory of the multivector elliptic CGA engine, run by its
// rotors: what a sentence's reading says (its facts, a question's reads) is found by walking that memory, never by an
// interpreter of the program's code.
//
//   a node       each part of an action (a list, a quotation, a function, an application, a name used) a capsule
//   its kind     the cap its "be" fact carries it into ("list", "quote", "fun", ...): the conformal test, nothing looked up
//   its parts    its facts: a list's items "first" and each "then" the next; a function's slots so, and its "body"; an
//                application's "head" and its arguments; a quotation's "subject", "verb", "role", "object", "denial", and
//                the cap its "stmt" carries it into (a fact, a test, a query forwards or back, a reasoning)
//   a name used  "binds" what it stands for: a capture of the alternative, a function's slot, "map" or "concept", a rule,
//                or a word as it is -- bound once, when the action is made, never looked up by name as it runs
//
// Running an action: its alternative's captures given (the words the reading caught, or what the rules they name say),
// each node is evaluated by the caps its facts carry it into and the nodes they carry it onto. The values are what the
// action builds: words, concepts, lists, functions with what they were given, and the statements it says.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "qecga/names.hpp"
#include "synaptic/code.hpp"

namespace qecga {

class Acts {
 public:
  // A query's answers, where an action takes them as a list (the grammar's facts under the query's verb).
  using Answers = std::function<std::vector<std::string>(const synaptic::Statement&)>;
  explicit Acts(Answers answers) : mem_(0x6163), answers_(std::move(answers)) {
    for (const char* k : {"ref", "list", "quote", "read", "atoms", "fun", "apply", "capture", "slot", "map", "concept", "rule", "word"})
      kinds_.push_back(mem_.made(std::string("k:") + k));
    for (const char* k : {"fact", "test", "query", "query-back", "reason"}) stmts_.push_back(mem_.made(std::string("s:") + k));
    denial_ = mem_.made("k:denied");
  }

  // Rule `rule` (its node: alternatives and actions) made into the memory; `before`: the rules bound before it, which a
  // name in its actions stands for where no capture or slot of that name does.
  void make(const void* rule, const synaptic::code::Node& node, const std::set<std::string>& before) {
    Rule r;
    for (std::size_t a = 0; a < node.alts.size(); ++a) {
      std::map<std::string, std::uint64_t> captures;
      std::vector<std::uint64_t> elems;
      for (const synaptic::code::Element& e : node.alts[a]) {
        std::uint64_t c = 0;
        if (!e.capture.empty()) {
          auto [it, made] = captures.try_emplace(e.capture, 0);
          if (made) it->second = fresh(Kind::Capture);
          c = it->second;
        }
        elems.push_back(c);
      }
      std::vector<std::map<std::string, std::uint64_t>> scope{captures};
      r.root.push_back(made(*node.kids[a], scope, before));
      r.elems.push_back(std::move(elems));
    }
    rules_[rule] = std::move(r);
  }

  // What a reading says: its action run on its captures, the statements it quotes or reads (in lists however deep).
  std::vector<synaptic::Statement> statements(const synaptic::code::Parsed& p) {
    std::vector<synaptic::Statement> out;
    calls_ = 0;
    collect(acted(p), out);
    return out;
  }
  // The rules a form's alternative names: its action, a rule's name or a list of them (the names a form says by).
  std::vector<std::string> says(const void* rule, std::size_t alt) {
    std::vector<std::string> out;
    const auto it = rules_.find(rule);
    if (it != rules_.end() && alt < it->second.root.size()) named(it->second.root[alt], out);
    return out;
  }

 private:
  enum class Kind : std::uint8_t { Ref, List, Quote, Read, Atoms, Fun, Apply, Capture, Slot, Map, Concept, Rule, Word, None };
  struct Val;
  using Env = std::map<std::uint64_t, Val>;
  struct Val {
    enum Of : std::uint8_t { None, Word, Concept, List, Fn, Rule, Quote, Read } of = None;
    std::string text;                                    // Word: the word
    synaptic::Concept con;                               // Concept
    std::shared_ptr<const synaptic::Statement> stmt;     // Quote, Read
    std::vector<Val> items;                              // List
    std::uint64_t node = 0;                              // Fn: its function's node ("fun", "map" or "concept")
    std::shared_ptr<const Env> env;                      // Fn: what its body is evaluated in
    std::vector<Val> args;                               // Fn: what it was given so far
  };
  struct Rule {
    std::vector<std::uint64_t> root;                     // each alternative's action
    std::vector<std::vector<std::uint64_t>> elems;       // each alternative's elements: the capture each binds (0: none)
  };

  Names mem_;
  Answers answers_;
  std::vector<std::uint64_t> kinds_, stmts_;
  std::uint64_t denial_ = 0;
  std::unordered_map<const void*, Rule> rules_;
  std::uint64_t count_ = 0;
  int calls_ = 0;
  static constexpr int kDeepestCall = 256;   // functions called within each other, at most (fun g -> g g)
  std::unordered_map<std::uint64_t, Kind> kindOf_;
  std::unordered_map<std::uint64_t, std::vector<std::uint64_t>> step_[16];

  // ---- making: each node a capsule, each part a fact
  std::uint64_t fresh(Kind k) {
    const std::uint64_t id = mem_.made("n" + std::to_string(++count_));
    mem_.store.fact({id, mem_.predicate("be"), kinds_[std::size_t(k)], 0, 1});
    return id;
  }
  void fact(std::uint64_t s, const char* v, std::uint64_t o) { mem_.store.fact({s, mem_.predicate(v), o, 0, 1}); }
  std::uint64_t word(const std::string& w) {
    const std::string n = "w:" + w;
    if (const std::uint64_t id = mem_.found(n)) return id;
    const std::uint64_t id = mem_.made(n);
    fact(id, "be", kinds_[std::size_t(Kind::Word)]);
    return id;
  }
  std::uint64_t builtin(const std::string& n, Kind k) {
    const std::string name = "b:" + n;
    if (const std::uint64_t id = mem_.found(name)) return id;
    const std::uint64_t id = mem_.made(name);
    fact(id, "be", kinds_[std::size_t(k)]);
    return id;
  }
  void chain(std::uint64_t parent, const std::vector<std::uint64_t>& items) {
    for (std::size_t i = 0; i < items.size(); ++i) fact(i ? items[i - 1] : parent, i ? "then" : "first", items[i]);
  }
  // What a name in an action stands for: a function's slot or a capture (the nearest), a rule bound before, "map" or
  // "concept", else the word itself.
  std::uint64_t bound(const std::string& n, const std::vector<std::map<std::string, std::uint64_t>>& scope, const std::set<std::string>& before) {
    for (auto it = scope.rbegin(); it != scope.rend(); ++it)
      if (const auto b = it->find(n); b != it->end()) return b->second;
    if (before.count(n)) {
      const std::string name = "r:" + n;
      if (const std::uint64_t id = mem_.found(name)) return id;
      const std::uint64_t id = mem_.made(name);
      fact(id, "be", kinds_[std::size_t(Kind::Rule)]);
      return id;
    }
    if (n == "map") return builtin(n, Kind::Map);
    if (n == "concept") return builtin(n, Kind::Concept);
    return word(n);
  }
  std::uint64_t ref(const std::string& n, const std::vector<std::map<std::string, std::uint64_t>>& scope, const std::set<std::string>& before) {
    const std::uint64_t id = fresh(Kind::Ref);
    fact(id, "binds", bound(n, scope, before));
    fact(id, "name", word(n));   // the name as the action says it (a form's action names the rules that say it)
    return id;
  }
  // A statement's parts: each name a capture or slot stands for, else the word as it is.
  void parts(std::uint64_t id, const synaptic::Statement& s, int line, const std::vector<std::map<std::string, std::uint64_t>>& scope,
             const std::set<std::string>& before) {
    const auto fail = [&](const std::string& what) { throw synaptic::SyntaxError(line, "an action's statement " + what); };
    std::size_t k = 0;
    switch (s.kind) {
      case synaptic::Statement::Fact: k = 0; break;
      case synaptic::Statement::Test: k = 1; break;
      case synaptic::Statement::Query: k = s.askSubject ? 3 : 2; break;
      case synaptic::Statement::Reason: k = 4; break;
      default: fail("is a fact, a test, a query or a reasoning");
    }
    fact(id, "stmt", stmts_[k]);
    const auto local = [&](const std::string& n) {   // a capture or slot, else a rule bound before (a part it fails)
      for (auto it = scope.rbegin(); it != scope.rend(); ++it)
        if (const auto b = it->find(n); b != it->end()) return b->second;
      return before.count(n) ? bound(n, scope, before) : std::uint64_t(0);
    };
    const auto side = [&](const synaptic::Concept& c, const char* v) {
      if (!c.mods.empty() || c.query) fail("names its concepts by one word each");
      if (!c.name.empty()) fact(id, v, local(c.name) ? local(c.name) : word(c.name));
    };
    side(s.subject, "subject"), side(s.object, "object");
    if (s.op.terms.size() > 1) fail("has one verb");
    for (const synaptic::Term& t : s.op.terms) {
      if (t.inner || t.inverse) fail("has one verb");
      if (!t.verb.empty()) fact(id, "verb", local(t.verb) ? local(t.verb) : word(t.verb));
      if (!t.role.empty()) {   // a role a capture or slot gives where it is a word, else the role as written
        fact(id, "role-said", word(t.role));
        if (const std::uint64_t b = local(t.role)) fact(id, "role", b);
      }
      if (t.denied) fact(id, "denial", denial_);
    }
  }
  std::uint64_t made(const synaptic::code::Node& n, std::vector<std::map<std::string, std::uint64_t>>& scope, const std::set<std::string>& before) {
    using N = synaptic::code::Node;
    switch (n.kind) {
      case N::Name: return ref(n.name, scope, before);
      case N::List: {
        const std::uint64_t id = fresh(Kind::List);
        std::vector<std::uint64_t> items;
        for (const auto& k : n.kids) items.push_back(made(*k, scope, before));
        chain(id, items);
        return id;
      }
      case N::Quote: {
        const std::uint64_t id = fresh(Kind::Quote);
        parts(id, *n.stmt, n.line, scope, before);
        return id;
      }
      case N::Read: {
        const bool atoms = !n.kids.empty() && n.kids[0]->kind == N::Name;
        const std::uint64_t id = fresh(atoms ? Kind::Atoms : Kind::Read);
        parts(id, *n.stmt, n.line, scope, before);
        if (atoms) {
          fact(id, "head", made(*n.kids[0], scope, before));
          std::vector<std::uint64_t> args;
          for (std::size_t i = 1; i < n.kids.size(); ++i) args.push_back(made(*n.kids[i], scope, before));
          chain(id, args);
        }
        return id;
      }
      case N::Fun: {
        const std::uint64_t id = fresh(Kind::Fun);
        std::map<std::string, std::uint64_t> slots;
        std::vector<std::uint64_t> order;
        for (const std::string& p : n.params) order.push_back(slots[p] = fresh(Kind::Slot));
        chain(id, order);
        scope.push_back(std::move(slots));
        fact(id, "body", made(*n.kids[0], scope, before));
        scope.pop_back();
        return id;
      }
      case N::Apply: {
        const std::uint64_t id = fresh(Kind::Apply);
        fact(id, "head", made(*n.kids[0], scope, before));
        std::vector<std::uint64_t> args;
        for (std::size_t i = 1; i < n.kids.size(); ++i) args.push_back(made(*n.kids[i], scope, before));
        chain(id, args);
        return id;
      }
      default: throw synaptic::SyntaxError(n.line, "an action is a list, a quotation, a function, an application or a name");
    }
  }

  // ---- reading the memory: the caps a node's facts carry it into, each deduced once (the memory never changes as it
  // is read)
  const std::vector<std::uint64_t>& step(std::uint64_t id, const char* v, std::size_t slot) {
    auto& memo = step_[slot];
    if (const auto it = memo.find(id); it != memo.end()) return it->second;
    return memo.emplace(id, mem_.deduced(id, v)).first->second;
  }
  std::uint64_t one(std::uint64_t id, const char* v, std::size_t slot) {
    const auto& s = step(id, v, slot);
    return s.empty() ? 0 : s.front();
  }
  Kind kind(std::uint64_t id) {
    if (const auto it = kindOf_.find(id); it != kindOf_.end()) return it->second;
    Kind k = Kind::None;
    for (const std::uint64_t c : step(id, "be", 0))
      for (std::size_t i = 0; i < kinds_.size(); ++i)
        if (kinds_[i] == c) k = Kind(i);
    return kindOf_[id] = k;
  }
  std::uint64_t binds(std::uint64_t id) { return one(id, "binds", 1); }
  std::uint64_t head(std::uint64_t id) { return one(id, "head", 2); }
  std::uint64_t body(std::uint64_t id) { return one(id, "body", 3); }
  std::vector<std::uint64_t> items(std::uint64_t id) {
    std::vector<std::uint64_t> out;
    for (std::uint64_t k = one(id, "first", 4); k; k = one(k, "then", 5)) out.push_back(k);
    return out;
  }
  std::string text(std::uint64_t w) { return mem_.name(w).substr(2); }   // a word's node: "w:" and the word
  std::size_t stmtOf(std::uint64_t id) {
    const std::uint64_t s = one(id, "stmt", 6);
    for (std::size_t i = 0; i < stmts_.size(); ++i)
      if (stmts_[i] == s) return i;
    return stmts_.size();
  }

  // ---- running
  [[noreturn]] static void fail(const std::string& what) { throw synaptic::SyntaxError(0, what); }
  static Val wordVal(std::string w) {
    Val v;
    v.of = Val::Word, v.text = std::move(w);
    return v;
  }
  static bool reads(const synaptic::Statement& s) {
    return s.kind == synaptic::Statement::Query || s.kind == synaptic::Statement::Test || s.kind == synaptic::Statement::Reason;
  }
  // A reading's action: its captures bound to what each caught -- a word (none, for an optional one not there), a list
  // of them, or what the rules it names say.
  Val acted(const synaptic::code::Parsed& p) {
    const auto it = rules_.find(p.rule.get());
    if (it == rules_.end()) fail("a rule not made");
    const Rule& r = it->second;
    Env env;
    for (const synaptic::code::Caught& c : p.caught) {
      Val v;
      if (!c.subs.empty() || (c.words.empty() && c.list)) {
        std::vector<Val> vs;
        for (const auto& s : c.subs) vs.push_back(acted(*s));
        for (const auto& x : c.words) vs.push_back(wordVal(x));
        if (c.list) v.of = Val::List, v.items = std::move(vs);
        else if (!vs.empty()) v = std::move(vs.front());
      } else if (c.list) {
        v.of = Val::List;
        for (const auto& x : c.words) v.items.push_back(wordVal(x));
      } else if (!c.words.empty()) {
        v = wordVal(c.words.front());
      }
      env[r.elems[p.alt][c.elem]] = std::move(v);
    }
    return eval(r.root[p.alt], env);
  }
  Val eval(std::uint64_t id, const Env& env) {
    switch (kind(id)) {
      case Kind::Ref: {
        const std::uint64_t b = binds(id);
        switch (kind(b)) {
          case Kind::Capture:
          case Kind::Slot: {
            const auto v = env.find(b);
            if (v == env.end()) fail("a capture or slot unbound");
            return v->second;
          }
          case Kind::Map:
          case Kind::Concept: {
            Val f;
            f.of = Val::Fn, f.node = b;
            return f;
          }
          case Kind::Rule: {
            Val r;
            r.of = Val::Rule;
            return r;
          }
          default: return wordVal(text(b));
        }
      }
      case Kind::List: {   // a list's items, a list among them spliced in: [a; bs; c] is a, each of bs, c
        Val l;
        l.of = Val::List;
        for (const std::uint64_t k : items(id)) {
          Val v = eval(k, env);
          if (v.of == Val::List) l.items.insert(l.items.end(), std::make_move_iterator(v.items.begin()), std::make_move_iterator(v.items.end()));
          else l.items.push_back(std::move(v));
        }
        return l;
      }
      case Kind::Quote: {
        Val q;
        q.of = Val::Quote, q.stmt = std::make_shared<synaptic::Statement>(statement(id, env));
        return q;
      }
      case Kind::Atoms: {   // a function's application, where its head stands for one; else the statement it writes
        Val f = eval(head(id), env);
        if (f.of == Val::Fn) {
          for (const std::uint64_t a : items(id)) f = apply(f, eval(a, env));
          return f;
        }
        [[fallthrough]];
      }
      case Kind::Read: {
        synaptic::Statement s = statement(id, env);
        if (!reads(s)) return {};   // a write: the grammar's memory takes none from a reading
        Val r;
        r.of = Val::Read, r.stmt = std::make_shared<synaptic::Statement>(std::move(s));
        return r;
      }
      case Kind::Fun: {
        Val f;
        f.of = Val::Fn, f.node = id, f.env = std::make_shared<Env>(env);
        return f;
      }
      case Kind::Apply: {
        Val f = eval(head(id), env);
        for (const std::uint64_t a : items(id)) f = apply(f, eval(a, env));
        return f;
      }
      default: fail("an action's node of no kind");
    }
  }
  static synaptic::Concept asConcept(const Val& v) {
    synaptic::Concept c;
    if (v.of == Val::Word) c.name = v.text;
    else if (v.of == Val::Concept) c = v.con;
    else if (v.of == Val::Read && v.stmt->kind == synaptic::Statement::Query) c.query = v.stmt;   // its answer, fed on
    else fail("expected a concept");
    return c;
  }
  // f x: a function given one more argument (called where it has them all); a word applied to a concept -- the query
  // (x f ?).
  Val apply(const Val& f, Val x) {
    if (f.of == Val::Word) {
      synaptic::Statement q;
      q.kind = synaptic::Statement::Query, q.subject = asConcept(x);
      synaptic::Term t;
      t.verb = f.text;
      q.op.terms.push_back(std::move(t));
      Val r;
      r.of = Val::Read, r.stmt = std::make_shared<synaptic::Statement>(std::move(q));
      return r;
    }
    if (f.of != Val::Fn) fail("not a function");
    Val g = f;
    g.args.push_back(std::move(x));
    const Kind k = kind(g.node);
    const std::vector<std::uint64_t> slots = k == Kind::Fun ? items(g.node) : std::vector<std::uint64_t>{};
    const std::size_t need = k == Kind::Fun ? slots.size() : 2;
    if (g.args.size() < need) return g;
    if (k == Kind::Map) {
      Val l;
      l.of = Val::List;
      for (Val& y : listOf(g.args[1])) l.items.push_back(apply(g.args[0], std::move(y)));
      return l;
    }
    if (k == Kind::Concept) return conceptOf(g.args[0], g.args[1]);
    Env env = *g.env;
    for (std::size_t i = 0; i < slots.size(); ++i) env[slots[i]] = std::move(g.args[i]);
    if (++calls_ > kDeepestCall) fail("functions called within each other too deep");
    Val out = eval(body(g.node), env);
    --calls_;
    return out;
  }
  std::vector<Val> listOf(const Val& v) {
    if (v.of == Val::List) return v.items;
    if (v.of == Val::Read && v.stmt->kind == synaptic::Statement::Query) {   // a query's answers
      std::vector<Val> out;
      for (auto& a : answers_(*v.stmt)) out.push_back(wordVal(std::move(a)));
      return out;
    }
    fail("expected a list, or a query's answers");
  }
  // concept h ms: the concept h, turned by the modifiers ms (said before it: the last nearest).
  static Val conceptOf(const Val& h, const Val& ms) {
    if (h.of != Val::Word) fail("concept names its head by a word");
    Val c;
    c.of = Val::Concept, c.con.name = h.text;
    if (ms.of == Val::List) {
      for (auto it = ms.items.rbegin(); it != ms.items.rend(); ++it)
        if (it->of == Val::Word && it->text != c.con.name) c.con.mods.push_back(it->text);
    } else if (ms.of == Val::Word && ms.text != c.con.name) {
      c.con.mods.push_back(ms.text);
    }
    return c;
  }
  // A quotation's or read's statement: each part what its capture or slot is bound to, else the word as written.
  synaptic::Statement statement(std::uint64_t id, const Env& env) {
    synaptic::Statement out;
    const std::size_t k = stmtOf(id);
    out.kind = k == 0 ? synaptic::Statement::Fact : k == 1 ? synaptic::Statement::Test : k == 4 ? synaptic::Statement::Reason : synaptic::Statement::Query;
    out.askSubject = k == 3;
    static const Val rule = [] {
      Val r;
      r.of = Val::Rule;
      return r;
    }();
    const auto value = [&](std::uint64_t b) -> const Val* {
      const Kind bk = kind(b);
      if (bk == Kind::Rule) return &rule;
      if (bk != Kind::Capture && bk != Kind::Slot) return nullptr;
      const auto v = env.find(b);
      if (v == env.end()) fail("a capture or slot unbound");
      return &v->second;
    };
    const auto put = [&](const char* v, std::size_t slot, synaptic::Concept& c) {
      const std::uint64_t b = one(id, v, slot);
      if (!b) return;
      const Val* x = value(b);
      if (!x) {
        c.name = text(b);
      } else if (x->of == Val::Word) {
        c.name = x->text;
      } else if (x->of == Val::Concept && !x->con.query) {
        c.name = x->con.name, c.mods = x->con.mods;
      } else if ((x->of == Val::Concept && x->con.query) || (x->of == Val::Read && x->stmt->kind == synaptic::Statement::Query)) {
        c = x->of == Val::Concept ? x->con : synaptic::Concept{};
        if (x->of == Val::Read) c.query = x->stmt;
      } else {
        fail("not a concept");
      }
    };
    synaptic::Term t;
    bool term = false;
    if (const std::uint64_t r = one(id, "role-said", 7)) {
      term = true;
      t.role = text(r);
      if (const std::uint64_t b = one(id, "role", 8))
        if (const Val* x = value(b); x && x->of == Val::Word) t.role = x->text;
    }
    if (const std::uint64_t v = one(id, "verb", 9)) {
      term = true;
      const Val* x = value(v);
      if (!x) t.verb = text(v);
      else if (x->of == Val::Word) t.verb = x->text;
      else fail("not an operator");
    }
    if (one(id, "denial", 10)) term = true, t.denied = true;
    if (term) out.op.terms.push_back(std::move(t));
    switch (out.kind) {
      case synaptic::Statement::Fact:
      case synaptic::Statement::Test:
        put("subject", 11, out.subject), put("object", 12, out.object);
        if (out.object.query) fail("a fact or a test names its object");
        if (out.kind == synaptic::Statement::Fact && out.subject.query) fail("a fact names its subject");
        break;
      case synaptic::Statement::Query:
        if (out.askSubject) put("object", 12, out.object);
        else put("subject", 11, out.subject);
        break;
      default: put("subject", 11, out.subject), put("object", 12, out.object);
    }
    return out;
  }
  static void collect(const Val& v, std::vector<synaptic::Statement>& out) {
    if (v.of == Val::Quote || v.of == Val::Read) out.push_back(*v.stmt);
    for (const Val& x : v.items) collect(x, out);
  }
  void named(std::uint64_t id, std::vector<std::string>& out) {
    const Kind k = kind(id);
    if (k == Kind::Ref) {
      if (const std::uint64_t n = one(id, "name", 13)) out.push_back(text(n));
    } else if (k == Kind::List) {
      for (const std::uint64_t x : items(id)) named(x, out);
    }
  }
};

}  // namespace qecga
