// synaptic -- the English program's rules: each rule's alternatives (the words or classes each element reads, and the
// capture it binds), compiled into an automaton whose states are concepts of a memory of their own (qecga/grammar.hpp,
// its Walker) and read by its walk; a reading's matches, as the rule's action takes them (Parsed). What an action says
// is run by qecga/acts.hpp, the action itself a memory of facts: nothing of the program is interpreted here.
#pragma once

#include <algorithm>
#include <cctype>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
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
  friend class Rules;
  mutable std::deque<State> states_;
  mutable std::vector<std::shared_ptr<const Fn>> rules_;
  mutable std::vector<From> froms_;
  mutable std::vector<std::uint8_t> made_;
  std::function<void(std::uint32_t)> expand_;
};
// What the rules ask of the memory they are read in.
struct Host {
  virtual ~Host() = default;
  virtual std::string named(const std::string& word, bool op) = 0;   // the memory's name a word reads as ("": none)
  // Whether a word is of a class: the word's concept, turned by "be", lies in the class's cap (a test of the memory's;
  // false where the memory names no such concept). Of no class named (""): whether the memory answers it "be" at all.
  virtual bool is(const std::string& word, const std::string& cls) = 0;
  // The states a rule's automaton reads words at, one a word: every reading its geometry gives as deepest (none where
  // it reads them in no way) -- the walk of the memory the automaton's steps are facts of. `each`: a form's walk --
  // each alternative of the rule its own, every reading of it as deep as its deepest (how deep alone: the turns and the
  // geometry's tie-break left out), so every way a form reads the words is given.
  virtual std::vector<std::vector<std::uint32_t>> walk(const Automaton& a, const std::vector<std::string>& words, bool each = false) = 0;
};

// A rule: its node (alternatives and actions) and where it was written.
struct Fn {
  Ptr body;
  std::string source;
};

// A reading as a rule's action takes it: the rule and alternative it was read at, and what each capture caught.
struct Parsed;
struct Caught {
  std::string name;
  std::size_t elem = 0;                    // the element of the alternative it is
  std::vector<std::string> words;          // a word capture's words (the memory's names, for a typed one)
  std::vector<std::shared_ptr<const Parsed>> subs;   // a rule capture's matches
  bool list = false;                       // repeated: a list, however many
};
struct Parsed {
  std::shared_ptr<const Fn> rule;
  std::size_t alt = 0;
  std::vector<Caught> caught;
};

// The program's rules, by name: each compiled into its automaton when first read.
class Rules {
 public:
  explicit Rules(Host& host) : host_(host) {}
  Rules(const Rules&) = delete;
  // The names of the rules made.
  std::set<std::string> bound() const {
    std::set<std::string> out;
    for (const auto& [n, r] : rules_) out.insert(n);
    return out;
  }
  // A program's item: a rule made (a rule's name names one rule: a second of the same name is an error). The program's
  // code is its rules; nothing else is run.
  void item(const Ptr& at) {
    const Node& n = *at;
    if (n.kind != Node::Rule) throw SyntaxError(n.line, "the program's code is its rules");
    if (rules_.count(n.name)) throw std::runtime_error("rule " + n.name + " is defined twice");
    auto f = std::make_shared<Fn>();
    f->body = at, f->source = "rule " + n.name;
    std::set<std::string> before;
    for (const auto& [m, r] : rules_) before.insert(m);
    rules_[n.name] = f, before_[f.get()] = std::move(before);
  }
  // The rules made, each with the names of the rules made before it.
  std::vector<std::pair<std::shared_ptr<const Fn>, std::set<std::string>>> rulesMade() const {
    std::vector<std::pair<std::shared_ptr<const Fn>, std::set<std::string>>> out;
    for (const auto& [n, f] : rules_) out.push_back({f, before_.at(f.get())});
    return out;
  }
  // A form (rule `r` read as a form): each reading of each alternative as deep as its deepest (Host::walk, each), in
  // the alternatives' order -- the rule and alternative, and the words each of its captures read, as written (a capture
  // that read none: there, empty). What a form's action names is its memory's (qecga/acts.hpp, says).
  struct Formed {
    const Fn* rule = nullptr;
    std::size_t alt = 0;
    std::map<std::string, std::vector<std::string>> parts;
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
      f.rule = rule.get(), f.alt = top.alt;
      for (const Element& e : alt)
        if (!e.capture.empty()) f.parts[e.capture];
      for (std::size_t i = 0; i < w.size(); ++i)
        if (const Element& e = alt[at->state(path[i]).stack[0].elem]; !e.capture.empty()) f.parts[e.capture].push_back(w[i]);
      out.push_back(std::move(f));
    }
    std::stable_sort(out.begin(), out.end(), [](const Formed& a, const Formed& b) { return a.alt < b.alt; });
    return out;
  }
  // The captures rule `r`'s alternatives name.
  std::set<std::string> captures(const std::string& r) {
    std::set<std::string> out;
    if (const auto v = rules_.find(r); v != rules_.end())
      for (const auto& alt : v->second->body->alts)
        for (const Element& e : alt)
          if (!e.capture.empty()) out.insert(e.capture);
    return out;
  }
  // The type of capture `c` in rule `r` (its first alternative that names it): "" for any word.
  std::string captureType(const std::string& r, const std::string& c) {
    if (const auto v = rules_.find(r); v != rules_.end())
      for (const auto& alt : v->second->body->alts)
        for (const Element& e : alt)
          if (e.capture == c) return e.type;
    return {};
  }
  static std::vector<std::string> wordsOf(std::string_view t) { return words(t); }
  static constexpr std::size_t kWords = 256;   // the words a rule reads at once
  static constexpr int kNested = 3;            // a rule within itself, at most so deep (no left recursion, no loop)

  // ---- a grammar's rules as elliptic CGA (Automaton, above)
  // Rule `r` compiled; null where `r` is no rule.
  std::shared_ptr<const Automaton> automaton(const std::string& r) {
    if (const auto it = automata_.find(r); it != automata_.end()) return it->second;
    const auto v = rules_.find(r);
    if (v == rules_.end()) return nullptr;
    auto a = std::make_shared<Automaton>();
    auto c = std::make_shared<Compiler>(Compiler{*this, *a, {}, {}, {}});
    c->ruleOf(v->second);
    a->states_.push_back({});
    const std::shared_ptr<const Fn> top = v->second;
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
  // The reading the states the host walked words through say: the rule's match, what each capture caught.
  std::shared_ptr<const Parsed> parsed(const Automaton& a, const std::vector<std::uint32_t>& path, const std::vector<std::string>& w) {
    return built(a, path, w, 0, 0, path.size());
  }

 private:
  Host& host_;
  std::map<std::string, std::shared_ptr<const Fn>> rules_;
  std::map<const Fn*, std::set<std::string>> before_;
  // ---- a sentence's words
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
  std::map<std::string, std::shared_ptr<const Automaton>> automata_;
  struct Compiler {
    Rules& ev;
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
      const auto v = ev.rules_.find(n);
      return v != ev.rules_.end() ? v->second : nullptr;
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
      c.name = el.capture, c.elem = k, c.list = el.repeat == '*' || el.repeat == '+';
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
};

}  // namespace synaptic::code
