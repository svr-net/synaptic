// operators/store.hpp -- the knowledge store as programs: each concept's programs, one an operator, on a branch of the
// git store, read concept by concept as questions ask for them; and a question answered by those programs.
//
// On the branch (format "operators-4", at c/codec):
//   o/c/<concept>      a concept's file. Its first line: its name without modifiers and how a text says it, each left
//                      empty where it is the name's own (the last word; the name itself). Then a program for each
//                      operator the concept is the subject of:
//                        =<TAB>verb<TAB>role<TAB>denied<TAB>the program's numbers (concept.hpp, written): the span's
//                                    basis, the rotation there, the caps -- the operator itself
//                        <TAB>concept  each concept it carries into, a line each (by name: the way to it)
//                      and, for each operator whose programs carry into the concept, the way to them:
//                        <<TAB>verb<TAB>role<TAB>denied
//                        <TAB>concept  each concept whose program under it carries into this one
//   o/w/<word>         the way in: every concept whose name holds the word (lowercased), a line each -- its name, and
//                      its name without modifiers where that is not its last word.
//                      <concept> and <word> are spelled for a path.
// A program is stored once, with its subject; a concept's file names the programs that carry into it, so a session
// reads only the concepts a question reaches -- never the store at once. Every blob is sorted: the store depends on
// what was said, never on the order it was read in.
//   p/<key>            how far an ingest has read a source (scripts resume from it)
// Nothing else: no text, no fact said in words, no document, no order of reading, no link to a source, no count.
//
// Ingest reads texts with synaptic's English program (english::factsOf), and for each fact reads the two concepts'
// files, adds the program's new object and the object's new way back, compiles the changed programs (concept.hpp,
// compileConcept) and writes the files it changed. A session reads a concept's file the first time a question
// reaches it and answers by the programs alone: the concepts a question names (the way in, by its words), their
// programs, cap tests and composition (answer.hpp).
#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "parallel.hpp"
#include "operators/answer.hpp"
#include "operators/build.hpp"
#include "operators/concept.hpp"
#include "synaptic/english.hpp"
#include "synstore/git_store.hpp"
#include "synstore/store.hpp"

namespace operators::store {

inline constexpr const char* kCodec = "operators-4";
inline constexpr const char* kCodecV3 = "operators-3";   // the format before: every concept's programs, no way back
inline constexpr const char* kCodecPath = "c/codec";
inline constexpr const char* kConcept = "o/c/";
inline constexpr const char* kConceptsDir = "o/c";   // as GitStore::list, readAll and dir take it: no trailing slash
inline constexpr const char* kWord = "o/w/";
inline constexpr const char* kWordsDir = "o/w";

// A concept's name spelled for a path: letters, digits, '.', '_' and '-' as they are, every other byte %XX.
inline std::string pathOf(const std::string& key) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (const unsigned char c : key) {
    if (std::isalnum(c) || c == '.' || c == '_' || c == '-') out += char(c);
    else out += '%', out += hex[c >> 4], out += hex[c & 15];
  }
  return out;
}
// A path spelled back as the name it spells (pathOf undone).
inline std::string nameOf(const std::string& path) {
  std::string out;
  for (std::size_t i = 0; i < path.size(); ++i) {
    if (path[i] == '%' && i + 2 < path.size()) {
      const auto hex = [](char c) { return c >= 'A' ? c - 'A' + 10 : c - '0'; };
      out += char(hex(path[i + 1]) * 16 + hex(path[i + 2])), i += 2;
    } else out += path[i];
  }
  return out;
}
inline std::vector<std::string> fields(const std::string& line) {
  std::vector<std::string> out;
  std::size_t a = 0;
  for (std::size_t t; (t = line.find('\t', a)) != std::string::npos; a = t + 1) out.push_back(line.substr(a, t - a));
  out.push_back(line.substr(a));
  return out;
}
inline std::string lowered(const std::string& s) {
  std::string l;
  for (char c : s) l += char(std::tolower(static_cast<unsigned char>(c)));
  return l;
}
inline std::string lastWord(const std::string& name) {
  const std::size_t sp = name.rfind(' ');
  return sp == std::string::npos ? name : name.substr(sp + 1);
}
// A name's words, lowercased, each once.
inline std::vector<std::string> wordsOf(const std::string& name) {
  std::set<std::string> out;
  std::string w;
  for (const char ch : lowered(name) + " ")
    if (ch == ' ') { if (!w.empty()) out.insert(w), w.clear(); }
    else w += ch;
  return {out.begin(), out.end()};
}

// A concept's id as an answer gives it (its `support`): the same in every session, so a verdict sent back names the
// answer it was given on. From the name (FNV-1a): an identity to refer back by -- nothing is grouped, ordered or
// related by it.
inline std::uint64_t nodeOf(const std::string& name) {
  std::uint64_t h = 1469598103934665603ull;
  for (const unsigned char c : name) h = (h ^ c) * 1099511628211ull;
  return h ? h : 1;
}

// ---- a concept's file: what it is called, what its programs carry into, what carries into it

struct Entry {
  std::string name, base, said;
  std::map<std::string, Name> ops;                         // every operator either side names, by its key
  std::map<std::string, std::set<std::string>> out, in;    // by operator key: the objects its program carries into;
                                                           // the subjects whose programs carry into it
  std::map<std::string, std::string> numbers;              // by operator key: its program's numbers as stored
};
inline std::string opFields(const Name& op) { return op.verb + "\t" + op.role + "\t" + (op.denied ? "1" : "0"); }
inline Entry parseEntry(const std::string& name, const std::string& blob) {
  Entry e;
  e.name = name;
  std::istringstream in(blob);
  std::string line;
  std::getline(in, line);
  const auto head = fields(line);
  e.base = head.size() > 0 && !head[0].empty() ? head[0] : lastWord(name);
  e.said = head.size() > 1 && !head[1].empty() ? head[1] : name;
  std::set<std::string>* into = nullptr;
  while (std::getline(in, line)) {
    if (line.rfind("=\t", 0) == 0 || line.rfind("<\t", 0) == 0) {
      const auto f = fields(line);
      into = nullptr;
      if (f.size() < 4) continue;
      const Name op{f[1], f[2], f[3] == "1"};
      const std::string key = op.key();
      e.ops[key] = op;
      if (line[0] == '=') {
        if (f.size() > 4) e.numbers[key] = f[4];
        into = &e.out[key];
      } else into = &e.in[key];
    } else if (into && !line.empty() && line[0] == '\t') into->insert(line.substr(1));
  }
  return e;
}
// A concept's file: its programs compiled from what they carry into (concept.hpp: they depend on which concepts stand
// where, not on their names), then the ways back, each part sorted.
inline std::string entryBlob(const Entry& e) {
  std::string out = (e.base == lastWord(e.name) ? std::string() : e.base) + "\t" + (e.said == e.name ? std::string() : e.said) + "\n";
  std::vector<std::pair<std::string, std::string>> parts;
  for (const auto& [key, objects] : e.out) {
    if (objects.empty()) continue;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> fs;
    std::uint32_t i = 1;
    for (const std::string& o : objects) fs.push_back({0, o == e.name ? 0 : i++});
    std::string text = "=\t" + opFields(e.ops.at(key)) + "\t" + written(compileConcept(fs, 0)) + "\n";
    for (const std::string& o : objects) text += "\t" + o + "\n";
    parts.push_back({"=" + opFields(e.ops.at(key)), text});
  }
  for (const auto& [key, subjects] : e.in) {
    if (subjects.empty()) continue;
    std::string text = "<\t" + opFields(e.ops.at(key)) + "\n";
    for (const std::string& s : subjects) text += "\t" + s + "\n";
    parts.push_back({"<" + opFields(e.ops.at(key)), text});
  }
  std::sort(parts.begin(), parts.end());
  for (const auto& [k, text] : parts) out += text;
  return out;
}
// A word's file: the names (and their names without modifiers, where not their last word) of the concepts holding it.
using WordLines = std::map<std::string, std::string>;   // name -> base
inline WordLines parseWord(const std::string& blob) {
  WordLines w;
  std::istringstream in(blob);
  for (std::string line; std::getline(in, line);) {
    const auto f = fields(line);
    if (!f[0].empty()) w[f[0]] = f.size() > 1 && !f[1].empty() ? f[1] : lastWord(f[0]);
  }
  return w;
}
inline std::string wordBlob(const WordLines& w) {
  std::string out;
  for (const auto& [name, base] : w) out += name + (base == lastWord(name) ? std::string() : "\t" + base) + "\n";
  return out;
}

// ---- the store read lazily: a concept's file the first time it is asked for, a word's the same

class Lazy {
 public:
  Lazy(synstore::GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)) { open(); }
  // (Re)open the branch's tip: what was read is let go (nothing may be unwritten).
  void open() {
    loaded_.clear(), words_.clear(), dirty_.clear(), dirtyWords_.clear();
    std::string err;
    concepts_ = git_ ? git_->dir(branch_, kConceptsDir, &err) : nullptr;
    wordDir_ = git_ ? git_->dir(branch_, kWordsDir, &err) : nullptr;
  }
  std::size_t stored() const { return concepts_ ? concepts_->size() : 0; }   // the concepts at the tip opened
  std::size_t loaded() const { return loaded_.size() + words_.size(); }
  bool changed() const { return !dirty_.empty() || !dirtyWords_.empty(); }
  Entry* find(const std::string& name) {
    if (const auto it = loaded_.find(name); it != loaded_.end()) return &it->second;
    std::string b;
    if (!concepts_ || !concepts_->read(pathOf(name), &b)) return nullptr;
    return &loaded_.emplace(name, parseEntry(name, b)).first->second;
  }
  const WordLines* word(const std::string& w) {
    if (const auto it = words_.find(w); it != words_.end()) return &it->second;
    std::string b;
    if (!wordDir_ || !wordDir_->read(pathOf(w), &b)) return nullptr;
    return &words_.emplace(w, parseWord(b)).first->second;
  }
  // A concept as a text names it: read, or new (its words indexed); how it is said, whatever order the texts came in:
  // as its name where a text spells it so, else the first spelling in sort order.
  Entry& make(const std::string& name, const std::string& base, const std::string& said) {
    if (Entry* e = find(name)) {
      const std::string& candidate = said.empty() ? name : said;
      if (e->said != name && (candidate == name || candidate < e->said)) e->said = candidate, dirty_.insert(name);
      return *e;
    }
    Entry& e = loaded_[name];
    e.name = name, e.base = base.empty() ? lastWord(name) : base, e.said = said.empty() ? name : said;
    dirty_.insert(name);
    for (const std::string& w : wordsOf(name)) {
      if (!word(w)) words_[w];
      words_[w][name] = e.base;
      dirtyWords_.insert(w);
    }
    return e;
  }
  // One fact, once (both concepts made): its subject's program carries into the object, the object's file the way back.
  bool add(const Name& op, const std::string& s, const std::string& o) {
    Entry *S = find(s), *O = find(o);
    if (!S || !O) return false;
    const std::string key = op.key();
    if (!S->out[key].insert(o).second) return false;
    S->ops[key] = op, S->numbers.erase(key), dirty_.insert(s);
    if (s != o) O->ops[key] = op, O->in[key].insert(s), dirty_.insert(o);
    return true;
  }
  bool remove(const Name& op, const std::string& s, const std::string& o) {
    Entry *S = find(s), *O = find(o);
    const std::string key = op.key();
    if (!S || !O || !S->out[key].erase(o)) return false;
    S->numbers.erase(key), dirty_.insert(s);
    if (s != o) O->in[key].erase(s), dirty_.insert(o);
    return true;
  }
  // The files changed since the last, to commit (the changes then forgotten as changes).
  std::vector<synstore::GitStore::Put> puts() {
    std::vector<synstore::GitStore::Put> out;
    for (const std::string& n : dirty_) out.push_back({std::string(kConcept) + pathOf(n), entryBlob(loaded_.at(n))});
    for (const std::string& w : dirtyWords_) out.push_back({std::string(kWord) + pathOf(w), wordBlob(words_.at(w))});
    dirty_.clear(), dirtyWords_.clear();
    return out;
  }
  // Let go of what was read (between questions; nothing unwritten).
  void forget() {
    if (changed()) return;
    loaded_.clear(), words_.clear();
  }

 private:
  synstore::GitStore* git_;
  std::string branch_;
  std::unique_ptr<synstore::GitStore::Dir> concepts_, wordDir_;
  std::map<std::string, Entry> loaded_;
  std::map<std::string, WordLines> words_;
  std::set<std::string> dirty_, dirtyWords_;
};

// The facts of a branch, as held in memory: the concepts, each operator's facts, and the ways in.
struct Held {
  Facts facts;
  std::map<std::string, std::uint32_t> byName;
  std::map<std::string, std::vector<std::uint32_t>> byBase, byLower;
  std::map<std::string, std::set<std::pair<std::uint32_t, std::uint32_t>>> seen;   // each operator's facts, once
  std::set<std::uint32_t> changed;   // concepts whose programs are to be written: new, said anew, given or losing a fact
  // each concept's program under each operator it is the subject of: (operator, concept) -> the program
  std::map<std::pair<std::string, std::uint32_t>, std::shared_ptr<const ConceptTurn>> programs;

  std::uint32_t conceptId(const std::string& name, const std::string& base, const std::string& said) {
    if (const auto it = byName.find(name); it != byName.end()) {
      // how it is said, whatever order the texts came in: as its name where a text spells it so, else the first spelling
      // in sort order
      std::string& now = facts.concepts[it->second].said;
      const std::string& candidate = said.empty() ? name : said;
      if (now != name && (candidate == name || candidate < now)) now = candidate, changed.insert(it->second);
      return it->second;
    }
    const auto id = std::uint32_t(facts.concepts.size());
    facts.concepts.push_back({name, base, said.empty() ? name : said});
    byName[name] = id, byBase[base].push_back(id), byLower[lowered(name)].push_back(id);
    changed.insert(id);
    return id;
  }
  // One fact, once: whether it is new.
  bool add(const Name& op, std::uint32_t s, std::uint32_t o) {
    const std::string key = op.key();
    if (!seen[key].insert({s, o}).second) return false;
    auto& slot = facts.ops[key];
    slot.first = op, slot.second.push_back({s, o});
    outOf(s).push_back({key, o});
    changed.insert(s);
    return true;
  }
  // What a stored program carries into, as it was read (nothing to write).
  void addRead(const Name& op, std::uint32_t s, std::uint32_t o) {
    const std::string key = op.key();
    if (!seen[key].insert({s, o}).second) return;
    auto& slot = facts.ops[key];
    slot.first = op, slot.second.push_back({s, o});
    outOf(s).push_back({key, o});
  }
  // One fact taken out (a verdict's rejection): whether it was held.
  bool remove(const Name& op, std::uint32_t s, std::uint32_t o) {
    const std::string key = op.key();
    const auto it = facts.ops.find(key);
    if (it == facts.ops.end() || !seen[key].erase({s, o})) return false;
    auto& fs = it->second.second;
    fs.erase(std::remove(fs.begin(), fs.end(), std::pair<std::uint32_t, std::uint32_t>{s, o}), fs.end());
    auto& out = outOf(s);
    out.erase(std::remove(out.begin(), out.end(), std::pair<std::string, std::uint32_t>{key, o}), out.end());
    if (std::none_of(out.begin(), out.end(), [&](const auto& x) { return x.first == key; })) programs.erase({key, s});   // its last
    changed.insert(s);
    return true;
  }

  // Read from a branch: every concept's programs, in one walk of the tree; what they carry into once every concept is
  // known.
  static Held read(synstore::GitStore& git, const std::string& branch) {
    Held h;
    std::vector<std::pair<std::string, std::string>> blobs;   // (concept name, its programs)
    std::string err;
    const std::size_t dir = std::string(kConcept).size();
    git.readAll(branch, kConceptsDir, [&](const std::string& path, std::string_view b) { blobs.push_back({nameOf(path.substr(dir)), std::string(b)}); }, &err);
    std::vector<std::uint32_t> ids(blobs.size());
    for (std::size_t i = 0; i < blobs.size(); ++i) {
      const std::string& name = blobs[i].first;
      const auto f = fields(blobs[i].second.substr(0, blobs[i].second.find('\n')));
      std::string base = f.size() > 0 ? f[0] : "", said = f.size() > 1 ? f[1] : "";
      if (base.empty()) base = name.substr(name.rfind(' ') == std::string::npos ? 0 : name.rfind(' ') + 1);
      if (said.empty()) said = name;
      ids[i] = h.conceptId(name, base, said);
    }
    for (std::size_t i = 0; i < blobs.size(); ++i) {
      std::istringstream in(blobs[i].second);
      std::string line;
      std::getline(in, line);
      std::shared_ptr<ConceptTurn> t;
      Name op;
      const auto done = [&]() {
        if (!t) return;
        std::sort(t->objects.begin(), t->objects.end());
        h.programs[{op.key(), ids[i]}] = t;
        for (std::uint32_t o : t->objects) h.addRead(op, ids[i], o);
        t.reset();
      };
      while (std::getline(in, line)) {
        if (line.rfind("=\t", 0) == 0) {
          done();
          const auto f = fields(line);
          if (f.size() < 5) continue;
          op = Name{f[1], f[2], f[3] == "1"};
          t = std::make_shared<ConceptTurn>();
          t->c = ids[i];
          if (!readInto(*t, f[4])) t.reset();
        } else if (line.rfind("<\t", 0) == 0) {
          done();   // a way back: read from the programs themselves
        } else if (t && !line.empty() && line[0] == '\t') {
          if (const auto o = h.byName.find(line.substr(1)); o != h.byName.end()) t->objects.push_back(o->second);
        }
      }
      done();
    }
    h.changed.clear();
    return h;
  }
  // A concept's programs, compiled from what it is said to carry into under each operator, and written: its first
  // line, then each program's numbers and the concepts it carries into, sorted.
  std::string conceptBlob(std::uint32_t c) {
    const Concept& k = facts.concepts[c];
    const std::string last = k.name.substr(k.name.rfind(' ') == std::string::npos ? 0 : k.name.rfind(' ') + 1);
    std::string out = (k.base == last ? std::string() : k.base) + "\t" + (k.said == k.name ? std::string() : k.said) + "\n";
    std::map<std::string, std::vector<std::pair<std::uint32_t, std::uint32_t>>> byOp;
    if (c < out_.size())
      for (const auto& [key, o] : out_[c]) byOp[key].push_back({c, o});
    std::vector<std::pair<std::string, std::string>> parts;   // (sort key, text)
    for (const auto& [key, fs] : byOp) {
      const Name& op = facts.ops.at(key).first;
      auto t = std::make_shared<ConceptTurn>(compileConcept(fs, c));
      std::vector<std::string> names;
      for (std::uint32_t o : t->objects) names.push_back(facts.concepts[o].name);
      std::sort(names.begin(), names.end());
      std::string text = "=\t" + op.verb + "\t" + op.role + "\t" + (op.denied ? "1" : "0") + "\t" + written(*t) + "\n";
      for (const auto& n : names) text += "\t" + n + "\n";
      parts.push_back({op.verb + "\t" + op.role + "\t" + (op.denied ? "1" : "0"), text});
      programs[{key, c}] = std::move(t);
    }
    std::sort(parts.begin(), parts.end());
    for (const auto& [sortKey, text] : parts) out += text;
    return out;
  }
  // The changed concepts' programs, to commit (and the changes forgotten).
  std::vector<synstore::GitStore::Put> changedPuts() {
    std::vector<synstore::GitStore::Put> puts;
    for (std::uint32_t c : changed) puts.push_back({std::string(kConcept) + pathOf(facts.concepts[c].name), conceptBlob(c)});
    changed.clear();
    return puts;
  }
  std::size_t factCount() const {
    std::size_t n = 0;
    for (const auto& [k, op] : facts.ops) n += op.second.size();
    return n;
  }

 private:
  std::vector<std::vector<std::pair<std::string, std::uint32_t>>> out_;   // a concept's facts as subject: (operator, object)
  std::vector<std::pair<std::string, std::uint32_t>>& outOf(std::uint32_t s) {
    if (out_.size() <= s) out_.resize(std::size_t(s) + 1);
    return out_[s];
  }
};

// Whether a branch holds a store of this format.
inline bool present(synstore::GitStore& git, const std::string& branch) {
  std::string codec, err;
  return git.branchExists(branch) && git.readBlob(branch, kCodecPath, &codec, &err) && codec == kCodec;
}
inline std::string codecOf(synstore::GitStore& git, const std::string& branch) {
  std::string codec, err;
  if (!git.branchExists(branch) || !git.readBlob(branch, kCodecPath, &codec, &err)) return {};
  return codec;
}

// ---- upgrade: a store of the format before (every concept's programs, no way back, no word index) written in this
// one, in place: the same programs, each concept's file given the ways back to the programs carrying into it, and the
// words' files. Streamed: one walk of the concepts' files gathers the ways back (names interned once, as numbers),
// a second rewrites each file as it is read -- never the store held whole -- committed in parts.
inline bool upgrade(synstore::GitStore& git, const std::string& branch, std::FILE* say = stderr) {
  if (codecOf(git, branch) != kCodecV3) return false;
  std::vector<std::string> names, keys;
  std::unordered_map<std::string, std::uint32_t> nameIx, keyIx;
  std::map<std::string, Name> opOf;
  const auto intern = [](std::vector<std::string>& v, std::unordered_map<std::string, std::uint32_t>& ix, const std::string& x) {
    const auto [it, fresh] = ix.emplace(x, std::uint32_t(v.size()));
    if (fresh) v.push_back(x);
    return it->second;
  };
  std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>> ways;   // by object: (operator, subject)
  std::string err;
  const std::size_t dir = std::string(kConcept).size();
  // the first walk: each program's objects, their way back
  git.readAll(branch, kConceptsDir, [&](const std::string& path, std::string_view b) {
    const std::string name = nameOf(path.substr(dir));
    const std::uint32_t s = intern(names, nameIx, name);
    const Entry e = parseEntry(name, std::string(b));
    for (const auto& [key, objects] : e.out) {
      const std::uint32_t k = intern(keys, keyIx, key);
      opOf[key] = e.ops.at(key);
      for (const std::string& o : objects) {
        if (o == name) continue;
        const std::uint32_t oi = intern(names, nameIx, o);
        if (ways.size() <= oi) ways.resize(std::size_t(oi) + 1);
        ways[oi].push_back({k, s});
      }
    }
  }, &err);
  if (say) std::fprintf(say, "upgrade: %zu concepts read, their ways back gathered\n", names.size());
  // the second walk: each file written again with its ways back; its words gathered (as numbers)
  std::unordered_map<std::string, std::vector<std::uint32_t>> words;
  std::vector<std::string> bases(names.size());
  std::vector<synstore::GitStore::Put> puts;
  std::size_t written = 0;
  const std::size_t part = 200000;
  const auto commit = [&](const char* what) {
    if (puts.empty()) return;
    if (!git.commit(branch, puts, {}, what, nullptr, &err)) throw std::runtime_error("upgrade: commit failed: " + err);
    puts.clear();
  };
  git.readAll(branch, kConceptsDir, [&](const std::string& path, std::string_view b) {
    const std::string name = nameOf(path.substr(dir));
    Entry e = parseEntry(name, std::string(b));
    const std::uint32_t c = nameIx.at(name);
    if (c < ways.size())
      for (const auto& [k, sub] : ways[c]) e.ops[keys[k]] = opOf.at(keys[k]), e.in[keys[k]].insert(names[sub]);
    bases[c] = e.base;
    for (const std::string& w : wordsOf(name)) words[w].push_back(c);
    puts.push_back({path, entryBlob(e)});
    if (++written % part == 0) {
      commit("upgrade: the ways back");
      if (say) std::fprintf(say, "upgrade: %zu of %zu concepts written\n", written, names.size());
    }
  }, &err);
  commit("upgrade: the ways back");
  ways.clear(), ways.shrink_to_fit();
  std::size_t w = 0;
  for (const auto& [word, cs] : words) {
    WordLines lines;
    for (std::uint32_t c : cs) lines[names[c]] = bases[c].empty() ? lastWord(names[c]) : bases[c];
    puts.push_back({std::string(kWord) + pathOf(word), wordBlob(lines)});
    if (++w % part == 0) commit("upgrade: the words");
  }
  puts.push_back({kCodecPath, kCodec});
  commit("upgrade: operators-4");
  if (say) std::fprintf(say, "upgrade: %zu concepts, %zu words: the store is %s\n", written, words.size(), kCodec);
  return true;
}

// ---- ingest: texts read into facts, each added once to its subject's program

class Ingest : public synstore::Ingestor {
 public:
  Ingest(synstore::GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)), lazy_(git, branch_) {
    const std::string codec = codecOf(*git_, branch_);
    if (!codec.empty() && codec != kCodec)
      throw std::runtime_error("ingest: '" + branch_ + "' holds a store of format " + codec + "; upgrade it first (synaptic upgrade)");
    base_ = git_->tip(branch_);
  }
  void mark(const std::string& key, const std::string& value) { marks_[key] = value; }
  synstore::NodeId append(const synstore::Record& rec) override {
    batch_.push_back(rec.text);   // the text alone: a title is never read
    bytes_ += rec.text.size();
    if (batch_.size() >= 2000 || bytes_ >= (8u << 20)) flush(false);
    return 0;
  }
  void finish() override {
    flush(true);
    std::string err;
    if (committed_ && !git_->squash(branch_, base_, "ingest: meaning", &err)) throw std::runtime_error("ingest squash failed: " + err);
  }

 private:
  static constexpr std::size_t kWriteEvery = std::size_t(64) << 20;   // the text read between two commits
  synstore::GitStore* git_;
  std::string branch_, base_;
  Lazy lazy_;
  std::vector<std::string> batch_;
  std::size_t bytes_ = 0, unwritten_ = 0, read_ = 0;
  std::map<std::string, std::string> marks_;
  bool committed_ = false;

  void flush(bool final) {
    read();
    unwritten_ += bytes_, read_ += bytes_, batch_.clear(), bytes_ = 0;
    if (!final && unwritten_ < kWriteEvery) return;
    unwritten_ = 0;
    std::vector<synstore::GitStore::Put> puts = lazy_.puts();
    const std::size_t files = puts.size();
    if (!present(*git_, branch_)) puts.push_back({kCodecPath, kCodec});
    for (const auto& [key, value] : marks_) puts.push_back({"p/" + key, value});
    if (puts.empty()) return;
    std::string err;
    if (!git_->commit(branch_, puts, {}, "ingest: meaning", nullptr, &err)) throw std::runtime_error("ingest: commit failed: " + err);
    lazy_.open();   // the new tip: what was read let go
    std::fprintf(stderr, "written: %zu files; the store holds %zu concepts (this ingest read %zu bytes of text so far)\n", files, lazy_.stored(), read_);
    marks_.clear(), committed_ = true;
  }
  // A concept as a text says it: its modifiers (as english::phrase orders them), then its head as the text spells it.
  static std::string saidAs(const synaptic::Concept& c, const std::string& head) {
    std::string out;
    for (auto it = c.mods.rbegin(); it != c.mods.rend(); ++it) out += *it + " ";
    return out + (head.empty() ? c.name : head);
  }
  // A batch read into facts by the English program, each text on a lane of its own; each fact added once.
  void read() {
    if (batch_.empty()) return;
    std::vector<std::vector<synaptic::english::Fact>> got(batch_.size());
    compute::lanes(batch_.size(), [&](std::size_t i) { got[i] = synaptic::english::factsOf(batch_[i]); });
    for (const auto& doc : got)
      for (const auto& f : doc) {
        const auto& st = f.fact;
        if (st.op.terms.size() != 1 || st.op.terms[0].inner || st.op.terms[0].verb.empty()) continue;
        if (st.subject.name.empty() || st.object.name.empty() || st.subject.query || st.object.query) continue;
        const auto& t = st.op.terms[0];
        const std::string s = synaptic::english::phrase(st.subject), o = synaptic::english::phrase(st.object);
        lazy_.make(s, st.subject.name, saidAs(st.subject, f.subject));
        lazy_.make(o, st.object.name, saidAs(st.object, f.object));
        lazy_.add(Name{t.verb, t.role, t.denied}, s, o);
      }
  }
};

// ---- a verdict on an answer, kept as meaning (no count): accepted, its fact kept; rejected, that fact taken out and its
// denial kept in its place ("dog chase cat" rejected: "dog chase ! cat")
inline bool keepVerdict(synstore::GitStore& git, const std::string& branch, const std::string& s, const Name& op, const std::string& o, bool accepted) {
  if (!present(git, branch)) return false;
  Lazy l(&git, branch);
  if (!l.find(s) || !l.find(o)) return false;
  Name denial = op;
  denial.denied = !op.denied;
  if (accepted) {
    if (!l.add(op, s, o)) return false;   // held already: nothing to keep
    l.remove(denial, s, o);
  } else {
    const bool was = l.remove(op, s, o);
    const bool denied = l.add(denial, s, o);
    if (!was && !denied) return false;
  }
  std::string err;
  if (!git.commit(branch, l.puts(), {}, accepted ? "witness: kept" : "witness: denied", nullptr, &err))
    throw std::runtime_error("witness: commit failed: " + err);
  return true;
}

// ---- a session: each question answered by the programs of the concepts it reaches, each read as it is reached

class Session : public synstore::Session {
 public:
  Session(synstore::GitStore* git, const std::string& branch)
      : lazy_(git && present(*git, branch) ? git : nullptr, branch) {
    // one frame of names for the session, grown as concepts are reached; the stored programs, each activated as a read
    // first asks for it
    space_.resolve = [this](const std::string& phrase, const std::string& base) { return resolve(phrase, base); };
    space_.lowered = [this](const std::string& phrase) { return lowerNamed(phrase); };
    std::size_t mib = 1024;
    if (const char* e = std::getenv("SYNAPTIC_MEMORY_LIMIT")) mib = std::max<std::size_t>(1, std::strtoull(e, nullptr, 10));
    limit_ = mib << 18;   // a quarter of the budget for the active programs
    programs_ = std::make_unique<Programs>([this](const std::string& k, std::uint32_t c) { return activate(k, c); },
                                           [this](std::uint32_t c) { return operatorsOf(c); },
                                           [this](const Point& P) { at(P); });
    answerer_ = std::make_unique<Answerer>(space_, *programs_);
  }

  synstore::Answer answer(std::string_view query, std::size_t k) override {
    const auto t0 = std::chrono::steady_clock::now();
    synstore::Answer out = answerOf(query, k);
    if (std::getenv("OPERATORS_EXPLAIN"))
      std::fprintf(stderr, "answer: %.0f ms (%s)\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(),
                   out.found ? out.source.substr(0, 60).c_str() : "nothing");
    return out;
  }
  synstore::Answer answerOf(std::string_view query, std::size_t k) {
    synstore::Answer out;
    const std::string q(query);
    rest();
    for (const auto& words : synaptic::english::sentencesOf(q))   // the question's words no concept's name holds
      for (const auto& w : words) {
        const std::string l = lowered(w);
        if (l == "commasep" || synaptic::english::Grammar::functionWords().count(l)) continue;
        if (!lazy_.word(l)) out.missing.push_back(w);
      }
    if (const auto rel = synaptic::english::relationOf(q)) return related(*rel);
    return answerByConcepts(q, k, std::move(out));
  }
  // A question answered by the concepts' own programs, each (concept, operator) program an actor woken by the walk.
  synstore::Answer answerByConcepts(const std::string& q, std::size_t k, synstore::Answer out) {
    auto named = namedBy(q);
    for (bool grew = true; grew;) {   // a clause's answers fed on, until no clause adds a concept
      grew = false;
      for (std::uint32_t c : answerer_->clausesAnswered(q))
        if (named.insert(c).second) grew = true;
    }
    std::size_t touching = 0;
    for (std::uint32_t n : named)
      if (const Entry* e = entry(n)) touching += e->out.size() + e->in.size();
    if (std::getenv("OPERATORS_EXPLAIN"))
      std::fprintf(stderr, "store: %zu concepts; the question names %zu, in %zu programs; %zu concepts read, %zu actors held\n", lazy_.stored(),
                   named.size(), touching, space_.concepts.size(), actors_.size());
    if (!touching) return out;
    const operators::Answer a = answerer_->ask(q);
    const std::string said = answerer_->said(a);
    last_.clear();
    for (const auto& f : a.facts) last_.push_back({space_.concepts[f.s].name, space_.concepts[f.o].name, f.op});
    if (said.empty()) return out;
    out.found = true;
    out.confident = a.how == "cap test";
    out.stage = out.confident ? 2 : 1;
    out.how = a.how, out.chain = a.chain;
    out.phrase = said;
    for (const auto& f : a.facts)   // the facts it says; none where no one fact says it (navigation, a chain, a "no")
      if (a.polar != "no") out.source += (out.source.empty() ? "" : "; ") + space_.concepts[f.s].said + " " + f.op.said() + " " + space_.concepts[f.o].said;
    for (const auto& words : synaptic::english::sentencesOf(said))
      for (const auto& w : words)
        if (w != "commasep") out.terms.push_back(w);
    for (std::size_t i = 0; i < a.concepts.size() && i < k; ++i)   // each answer's weight: how deep the carried point lies on it
      out.support.push_back({nodeOf(space_.concepts[a.concepts[i]].name), i < a.depth.size() ? float(a.depth[i]) : 1.0f});
    if (std::getenv("OPERATORS_EXPLAIN"))
      std::fprintf(stderr, "walk: %zu steps; actors made %zu, woken %zu, left %zu, dropped %zu; %zu held\n", walked_.steps, walked_.made,
                   walked_.woken, walked_.left, walked_.dropped, actors_.size());
    return out;
  }
  // How two concepts are related: the way from the one to the other by the stored programs (each step what a program
  // carries a concept into: incidence), each step confirmed by its cap test and said back.
  synstore::Answer related(const synaptic::Statement& rel) {
    synstore::Answer out;
    operators::Answer a;
    if (!answerer_->related(rel, a)) return out;
    out.found = out.confident = true, out.stage = 2;
    out.how = "related", out.chain = a.chain;
    out.phrase = a.relation, out.source = a.chain, out.terms = {rel.subject.name};   // the way's facts, each a cap test
    out.support.push_back({nodeOf(space_.concepts[a.concepts.front()].name), 1.0f});
    return out;
  }
  std::vector<synstore::Activation> ask(std::string_view query) override { return answer(query, 8).support; }
  // A concept named by its own words: how a text says it, whole.
  std::vector<std::string> name(synstore::NodeId id, std::size_t k) override {
    if (k == 0) return {};
    for (const Concept& c : space_.concepts)   // the concepts reached so far
      if (nodeOf(c.name) == id) return {c.said};
    return {};
  }
  // The facts the last answer said (subject, object by name, operator), its first answer's first.
  struct Said {
    std::string s, o;
    Name op;
  };
  const std::vector<Said>& lastSaid() const { return last_; }
  // What the last question's walk did with the actors: steps it took; actors made (first reached), woken (reached again,
  // idle till then), left (the walk moved off their concept), dropped (idle, past the memory budget).
  struct Walked {
    std::size_t steps = 0, made = 0, woken = 0, left = 0, dropped = 0;
  };
  const Walked& walked() const { return walked_; }
  std::size_t held() const { return actors_.size(); }
  // whether the concept's actors are active (the walk stands on it)
  bool active(const std::string& concept_) const {
    const auto it = id_.find(concept_);
    return it != id_.end() && on_.count(it->second);
  }

 private:
  Lazy lazy_;
  std::vector<Said> last_;
  std::map<std::string, std::uint32_t> id_;   // the concepts reached so far, by name: their place in the frame
  Space space_;
  std::unique_ptr<Programs> programs_;
  std::unique_ptr<Answerer> answerer_;
  std::map<std::pair<std::string, std::uint32_t>, std::shared_ptr<const ConceptTurn>> turns_;   // programs read
  // The actors: a concept's micro program under an operator (none where no fact of the operator names the concept).
  // Virtual: made the first time the walk reaches it, active while the walk stands on its concept, idle once the walk
  // has left -- kept warm for the next walk -- and dropped, the longest idle first, past the memory budget.
  using ActorKey = std::pair<std::uint32_t, std::string>;
  struct Actor {
    std::optional<OperatorProgram> program;
    std::list<ActorKey>::iterator used;
    std::size_t bytes = 0;
  };
  std::map<ActorKey, Actor> actors_;
  std::list<ActorKey> lru_;   // most recently used first
  std::set<std::uint32_t> on_;   // the concepts the walk stands on: their actors active
  Walked walked_;
  std::size_t bytes_ = 0, limit_ = 0;
  static constexpr std::size_t kReadAtOnce = 400000;   // files read and held before they are let go (between questions)

  // A concept's place in the frame, read the first time it is reached (none if the store holds no such concept).
  std::optional<std::uint32_t> idOf(const std::string& name) {
    if (const auto it = id_.find(name); it != id_.end()) return it->second;
    const Entry* e = lazy_.find(name);
    if (!e) return std::nullopt;
    const auto id = std::uint32_t(space_.concepts.size());
    space_.concepts.push_back({e->name, e->base, e->said});
    id_.emplace(name, id);
    return id;
  }
  const Entry* entry(std::uint32_t c) { return c < space_.concepts.size() ? lazy_.find(space_.concepts[c].name) : nullptr; }
  // The concepts a phrase names: itself where it is a concept's name, else every concept of its base name.
  std::vector<std::uint32_t> resolve(const std::string& phrase, const std::string& base) {
    std::vector<std::uint32_t> out;
    if (const WordLines* w = lazy_.word(lowered(lastWord(phrase))); w && w->count(phrase)) {
      if (const auto id = idOf(phrase)) return {*id};
    }
    if (const WordLines* w = lazy_.word(lowered(lastWord(base))))
      for (const auto& [name, b] : *w)
        if (b == base)
          if (const auto id = idOf(name)) out.push_back(*id);
    return out;
  }
  // The concepts whose name, lowercased, is the phrase.
  std::vector<std::uint32_t> lowerNamed(const std::string& phrase) {
    std::vector<std::uint32_t> out;
    if (const WordLines* w = lazy_.word(lastWord(phrase)))
      for (const auto& [name, b] : *w)
        if (lowered(name) == phrase)
          if (const auto id = idOf(name)) out.push_back(*id);
    return out;
  }
  // A program as stored (its numbers; compiled from what it carries into where none are stored), placed in the frame.
  std::shared_ptr<const ConceptTurn> turnOf(const std::string& key, std::uint32_t c, const Entry& e) {
    if (const auto it = turns_.find({key, c}); it != turns_.end()) return it->second;
    const auto objects = e.out.find(key);
    if (objects == e.out.end() || objects->second.empty()) return nullptr;
    auto t = std::make_shared<ConceptTurn>();
    const auto num = e.numbers.find(key);
    if (num == e.numbers.end() || !readInto(*t, num->second)) {
      std::vector<std::pair<std::uint32_t, std::uint32_t>> fs;
      std::uint32_t i = 1;
      for (const std::string& o : objects->second) fs.push_back({0, o == e.name ? 0 : i++});
      *t = compileConcept(fs, 0);
    }
    t->c = c, t->objects.clear();
    for (const std::string& o : objects->second)
      if (const auto id = idOf(o)) t->objects.push_back(*id);
    std::sort(t->objects.begin(), t->objects.end());
    turns_.emplace(std::make_pair(key, c), t);
    return t;
  }
  // The walk reaches c under `key`: its actor active (made where it was not yet).
  const OperatorProgram* activate(const std::string& key, std::uint32_t c) {
    const ActorKey id{c, key};
    const bool reached = on_.insert(c).second;
    if (const auto it = actors_.find(id); it != actors_.end()) {
      lru_.splice(lru_.begin(), lru_, it->second.used);
      if (reached && it->second.program) ++walked_.woken;
      return it->second.program ? &*it->second.program : nullptr;
    }
    Actor a;
    a.bytes = 48;
    const Entry* e = entry(c);
    if (e && e->ops.count(key)) {
      const Name op = e->ops.at(key);
      auto own = turnOf(key, c, *e);
      std::vector<std::shared_ptr<const ConceptTurn>> into;
      if (const auto in = e->in.find(key); in != e->in.end()) {
        const std::set<std::string> subjects = in->second;   // (reading them may let `e` go)
        for (const std::string& s : subjects)
          if (const auto sid = idOf(s))
            if (const Entry* se = entry(*sid))
              if (auto t = turnOf(key, *sid, *se)) into.push_back(std::move(t));
      }
      if (own || !into.empty()) {
        a.program.emplace();
        a.program->name = op;
        if (own) a.program->turned = std::move(own);
        else {
          auto none = std::make_shared<ConceptTurn>();   // c carries into nothing under it: only carried into
          none->c = c;
          a.program->turned = std::move(none);
        }
        a.program->into = std::move(into);
        a.bytes += 16 + 16 * a.program->into.size();
        ++walked_.made;
      }
    }
    lru_.push_front(id);
    a.used = lru_.begin();
    bytes_ += a.bytes;
    auto& slot = actors_.emplace(id, std::move(a)).first->second;
    return slot.program ? &*slot.program : nullptr;
  }
  // The walk now stands where P lies: the actors of the concepts it left idle, the idle past the budget dropped.
  void at(const Point& P) {
    ++walked_.steps;
    std::set<std::uint32_t> now;
    for (const auto& [c, w] : P)
      if (w != 0) now.insert(c);
    for (const std::uint32_t c : on_)
      if (!now.count(c))
        for (auto it = actors_.lower_bound({c, std::string()}); it != actors_.end() && it->first.first == c; ++it)
          if (it->second.program) ++walked_.left;
    on_ = std::move(now);
    drop();
  }
  void drop() {
    for (auto it = lru_.end(); bytes_ > limit_ && it != lru_.begin();) {
      if (on_.count((--it)->first)) continue;
      const auto a = actors_.find(*it);
      bytes_ -= a->second.bytes, ++walked_.dropped;
      actors_.erase(a), it = lru_.erase(it);
    }
  }
  // Between questions: the walk stands nowhere (every actor idle), and the files read past what is held at once let go
  // (the frame of names stays).
  void rest() {
    at({});
    if (lazy_.loaded() > kReadAtOnce) actors_.clear(), lru_.clear(), bytes_ = 0, turns_.clear(), lazy_.forget();
    walked_ = {};
  }
  std::vector<std::string> operatorsOf(std::uint32_t c) {
    std::vector<std::string> out;
    if (const Entry* e = entry(c))
      for (const auto& [key, op] : e->ops) out.push_back(key);
    return out;
  }
  // The concepts a question names: its reads' concepts, and its longest runs of words that are a concept's name.
  std::set<std::uint32_t> namedBy(const std::string& q) {
    std::set<std::uint32_t> out;
    for (const auto& x : synaptic::english::asksOf(q)) {
      for (std::uint32_t c : resolve(x.known, x.knownLemma)) out.insert(c);
      if (x.polar)
        for (std::uint32_t c : resolve(x.tested, x.read.object.name)) out.insert(c);
    }
    for (std::uint32_t c : answerer_->namedIn(q)) out.insert(c);
    return out;
  }
};

}  // namespace operators::store
