// synaptic -- the knowledge (synaptic/knowledge.hpp): the engine's memory kept as a capsule on a branch of the store,
// grown by reading text, asked in English.
#include <algorithm>
#include "synaptic/knowledge.hpp"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include "capsule/kept.hpp"
#include "identity_cga.hpp"
#include "parallel.hpp"
#include "synaptic/english.hpp"
#include "synaptic/synaptic.hpp"
#include "synstore/wire.hpp"

namespace synaptic::knowledge {
namespace {

using synstore::GitStore;
constexpr const char* kMain = "main";
constexpr const char* kLocal = "local";
constexpr const char* kMeta = "meta";   // what an earlier engine kept beside its capsule (a count): gone with it
constexpr std::uint64_t kSeed = 1;      // every memory of a store draws a new name's point alike

std::string blob(GitStore* git, const std::string& branch, const std::string& path) {
  std::string b, e;
  return git->branchExists(branch) && git->readBlob(branch, path, &b, &e) ? b : std::string();
}
// A branch that holds something other than a capsule of this format fails at once, saying what it holds.
void require(GitStore* git, const std::string& branch) {
  if (!git->branchExists(branch) || present(git, branch)) return;
  const std::string codec = blob(git, branch, capsule::kCodecPath);
  if (codec.empty() && blob(git, branch, kMeta).empty()) return;
  throw std::runtime_error("branch '" + branch + "' is not a store of facts in this format (" + capsule::kCodec + "; it holds " +
                           (codec.empty() ? std::string("no codec mark") : codec) +
                           "): wipe it and ingest again (ui: scripts/wipe-knowledge.sh, then scripts/ingest.sh)");
}

// The memory a branch keeps: its capsule, taken; an empty memory where it keeps none.
std::unique_ptr<Interpreter> memoryOf(GitStore* git, const std::string& branch) {
  auto in = std::make_unique<Interpreter>(kSeed);
  capsule::Capsule c;
  std::string err;
  if (capsule::read(*git, branch, c, &err)) {
    if (!in->take(std::move(c))) throw std::runtime_error("the capsule on '" + branch + "' is of a space this machine has not");
  } else if (!err.empty()) {
    throw std::runtime_error(err);
  }
  return in;
}
// The memory committed onto `branch` as its capsule, grouped by meaning, with what else the commit carries (and an
// earlier engine's meta let go); the capsule kept.
capsule::Capsule keep(GitStore* git, const std::string& branch, Interpreter& in, std::vector<GitStore::Put> also, const std::string& message) {
  capsule::Capsule c = in.kept();
  also.push_back({capsule::kPath, capsule::encode(c)});
  also.push_back({capsule::kCodecPath, capsule::kCodec});
  std::string err;
  const std::vector<std::string> gone = blob(git, branch, kMeta).empty() ? std::vector<std::string>{} : std::vector<std::string>{kMeta};
  if (!git->commit(branch, also, gone, message, nullptr, &err)) throw std::runtime_error(message + ": commit failed: " + err);
  return c;
}

std::uint64_t identity(std::string_view s) { return compute::identity::identify(s); }
std::string verbKey(const Operator& op) {
  const Term& t = op.terms.front();
  return t.verb + (t.denied ? "!" : "") + (t.role.empty() ? "" : "@" + t.role);
}
// The modifiers said of each concept -- as a fact's subject, and as its object -- each set as it was said: what an
// answer may be said with.
struct Modifiers {
  std::unordered_map<std::string, std::set<std::vector<std::string>>> subject, object;
};
Modifiers modifiersOf(const capsule::Capsule& c) {
  Modifiers out;
  const auto mod = [&](const capsule::Turn& t) {
    const std::string& n = c.operators[t.part];
    return n[0] == '+' ? n.substr(1) : std::string();
  };
  for (const auto& f : c.facts) {   // a fact: the subject's modifiers, its operator, the object's undone
    std::vector<std::string> s, o;
    for (int t = 0; t < f.n && !f.turn[t].back && !mod(f.turn[t]).empty(); ++t) s.push_back(mod(f.turn[t]));
    for (int t = f.n; t-- > 0 && f.turn[t].back && !mod(f.turn[t]).empty();) o.push_back(mod(f.turn[t]));
    if (!s.empty()) out.subject[c.concepts[f.s]].insert(std::move(s));
    if (!o.empty()) out.object[c.concepts[f.o]].insert(std::move(o));
  }
  return out;
}

// A query's answer: how deep the question's point lies in its cap, the concept, the modifiers it is said with.
struct Found {
  float depth = 0;
  std::string head;
  std::vector<std::string> mods;
};
// An answer said as it lies: the concept alone, or with those of its modifiers the memory says it with here -- the
// question's read, with them undone, lands in its cap ("inner system", not "immune system", for what the comet reached). Its depth stays the
// concept's own: a turn more is no deeper an answer, only a way of saying it.
Found modified(Interpreter& in, const english::Ask& a, float depth, const std::string& head, const Modifiers& m) {
  Found out{depth, head, {}};
  const auto& side = a.back ? m.subject : m.object;
  const auto it = side.find(head);
  if (it == side.end()) return out;
  float deepest = 0;   // said with modifiers where the memory says it so: the read with them undone lands in its cap
  for (const auto& mods : it->second) {
    Concept c;
    c.name = head, c.mods = mods;
    if (const float d = in.depthOf(a.read, c); d > deepest) deepest = d, out.mods = mods;
  }
  return out;
}
// An answer as the memory spells it: its modifiers (the farthest first), then the concept.
std::string spelled(const Interpreter& in, const Found& f) {
  std::string out;
  for (auto m = f.mods.rbegin(); m != f.mods.rend(); ++m) out += *m + " ";
  return out + in.saidAs(f.head);
}
// An answer's name: what was asked of which concept, and the concept answering, as modified (a verdict finds it
// again by it).
std::uint64_t answerId(const english::Ask& a, const std::string& head, const std::vector<std::string>& mods = {}) {
  std::string m;
  for (const auto& x : mods) m += "+" + x;
  return identity("net|" + a.knownLemma + "|" + verbKey(a.read.op) + (a.back ? "|<|" : "|>|") + head + m);
}

// What a question's reads say: a test's, the first the memory answers ("yes" or "no"); else the query whose answer reads
// back (asked the other way, from it, it answers first what was asked: a concept many points land inside answers many
// reads and reads back to few), the deepest of those, its answers; or nothing.
struct Answered {
  english::Ask ask;
  std::vector<Found> found;   // a query's answers, deepest first
  std::string said;           // a test's: yes, no
  bool any = false, back = false;
};
Answered answered(Interpreter& in, std::string_view question, const Modifiers& mods) {
  Answered best;
  std::vector<english::Ask> asks = english::asksOf(question);
  std::stable_partition(asks.begin(), asks.end(), [](const english::Ask& a) { return !a.wider; });
  for (english::Ask& a : asks) {
    if (a.wider && best.any) break;   // a role the question did not say: only where what it said answers nothing
    Answered got;
    if (a.polar) {
      if (best.any) continue;
      got.said = in.tell(a.read);
      if (got.said != "yes" && got.said != "no") continue;
      got.ask = std::move(a), got.any = true;
      return got;
    }
    for (const auto& [depth, head] : in.answersOf(a.read)) got.found.push_back(modified(in, a, depth, head, mods));
    if (got.found.empty()) continue;
    got.back = in.readsBack(a.read, got.found.front().head);
    if (best.any && (best.back > got.back || (best.back == got.back && got.found.front().depth <= best.found.front().depth))) continue;
    got.ask = std::move(a), got.any = true;
    best = std::move(got);
  }
  return best;
}

class Session final : public synstore::Session {
 public:
  explicit Session(std::unique_ptr<Interpreter> in) : in_(std::move(in)) {
    const capsule::Capsule c = in_->memory();
    mods_ = modifiersOf(c);
    const auto spell = [&](const std::string& name) {
      std::size_t a = 0;
      for (std::size_t b; (b = name.find(' ', a)) != std::string::npos; a = b + 1) spelled_.insert(english::lower(name.substr(a, b - a)));
      spelled_.insert(english::lower(name.substr(a)));
    };
    for (std::size_t i = 0; i < c.concepts.size(); ++i) spell(c.concepts[i]), spell(c.said[i]);
    for (const auto& n : c.operators) spell(n[0] == '+' || n[0] == '@' ? n.substr(1) : n);
  }
  std::vector<synstore::Activation> ask(std::string_view query) override { return answer(query, 8).support; }
  synstore::Answer answer(std::string_view query, std::size_t k) override {
    synstore::Answer out;
    if (related(query, out)) return out;
    const Answered a = answered(*in_, query, mods_);
    if (a.any) {
      out.found = true, out.terms = {a.ask.known};
      if (a.ask.polar) {
        out.phrase = a.said, out.stage = 1;
        out.source = a.ask.back ? a.ask.tested + " " + a.ask.verbSaid + " " + a.ask.known : a.ask.known + " " + a.ask.verbSaid + " " + a.ask.tested;
        const std::string head = a.ask.back ? a.ask.read.subject.name : a.ask.read.object.name;
        const std::uint64_t id = answerId(a.ask, head);
        names_[id] = in_->saidAs(head);
        out.support.push_back({id, 1.0f});
      } else {
        out.phrase = spelled(*in_, a.found.front());
        // the answers as deep as the first that read back as it does (asked the other way, each answers first what was
        // asked) are each as much the answer: said together ("feldspar and quartz")
        std::vector<std::string> also;
        for (std::size_t j = 1; j < a.found.size() && a.found[j].depth == a.found.front().depth; ++j)
          if (a.back == in_->readsBack(a.ask.read, a.found[j].head)) also.push_back(spelled(*in_, a.found[j]));
        for (std::size_t j = 0; j < also.size(); ++j) out.phrase += (j + 1 < also.size() ? ", " : " and ") + also[j];
        // confident: the answer holds across the whole of the asked concept, not only at its centre
        out.confident = in_->settled(a.ask.read, a.found.front().head), out.stage = out.confident ? 2 : 1;
        out.source = a.ask.back ? out.phrase + " " + a.ask.verbSaid + " " + a.ask.known : a.ask.known + " " + a.ask.verbSaid + " " + out.phrase;
        for (std::size_t j = 0; j < a.found.size() && out.support.size() < std::max<std::size_t>(k, 1); ++j) {
          const std::uint64_t id = answerId(a.ask, a.found[j].head, a.found[j].mods);
          names_[id] = spelled(*in_, a.found[j]);
          out.support.push_back({id, a.found[j].depth});
        }
      }
    }
    if (!out.found && !english::relationOf(query)) contextOf(query, k, out);   // a relation is of two concepts, or none
    // the words the question names that the memory spells nowhere
    for (const auto& words : english::sentencesOf(query))
      for (const auto& w : words)
        if (const std::string l = english::lower(w); !english::Grammar::functionWords().count(l) && !spelled_.count(l)) out.missing.push_back(w);
    return out;
  }
  // Where the question's reads answer nothing: the context the memory gives at the concepts it names (the skills
  // that reach something from them, and what each operator reaches) -- found, never confident, its source "context".
  // The concepts: those its reads ask about, else each word of it the memory holds as a concept.
  void contextOf(std::string_view query, std::size_t k, synstore::Answer& out) {
    std::vector<std::string> named;
    for (const english::Ask& a : english::asksOf(query))
      if (!a.read.subject.query && !a.read.object.query && std::find(named.begin(), named.end(), a.known) == named.end()) named.push_back(a.known);
    if (named.empty())
      for (const auto& words : english::sentencesOf(query))
        for (const auto& w : words)
          if (const std::string l = english::lower(w); !english::Grammar::functionWords().count(l) && in_->holds(l) &&
                                                       std::find(named.begin(), named.end(), l) == named.end())
            named.push_back(l);
    // each concept's context, its facts by how near their far end lies to the question's other concepts (a cap test:
    // how deep its point lies in theirs), nearest first; as found where nothing is near
    std::vector<std::pair<float, std::string>> ranked;
    std::size_t order = 0;
    for (const std::string& c : named)
      for (const Statement& f : in_->around(c)) {
        const std::string& far = f.subject.name == c ? f.object.name : f.subject.name;
        float near = std::numeric_limits<float>::lowest();
        for (const std::string& n : named)
          if (n != c) near = std::max(near, in_->nearness(far, n));
        // said by the English program's say rules, walked forwards (the decoder); as written where they cannot say it
        std::string said = english::sayFact(f, [&](const std::string& n) { return in_->saidAs(n); });
        if (said.empty()) said = in_->saidAs(f.subject.name) + " " + source(f.op) + " " + in_->saidAs(f.object.name);
        if (std::none_of(ranked.begin(), ranked.end(), [&](const auto& r) { return r.second == said; }))
          ranked.push_back({near > 0 ? near : -float(++order), std::move(said)});
      }
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    std::vector<std::string> facts;
    for (std::size_t i = 0; i < ranked.size() && facts.size() < std::max<std::size_t>(k, 1); ++i) facts.push_back(ranked[i].second);
    if (facts.empty()) return;
    out.found = true, out.confident = false, out.stage = 1, out.terms = named;
    for (const auto& f : facts) out.phrase += (out.phrase.empty() ? "" : ". ") + f;
    out.source = "context: " + out.phrase;
  }
  // A question of how two concepts are related, answered by reasoning: the chain from the one to the other, each step
  // its verb and the concept it reaches ("kill bacteria, then cause infection"), said fact by fact as its source;
  // confident where most of the asked concept's cap lands inside the other.
  bool related(std::string_view query, synstore::Answer& out) {
    const auto rel = english::relationOf(query);   // the program's own words: "relate" is none of the memory's
    if (!rel) return false;
    const Statement s = *rel;
    const Interpreter::Related r = in_->related(s);
    if (r.steps.empty()) return false;
    std::string from = in_->saidAs(s.subject.name);
    for (auto [verb, reached] : r.steps) {
      for (std::size_t d; (d = verb.find('.')) != std::string::npos;) verb.replace(d, 1, ", then ");   // a fused operator's terms
      out.phrase += (out.phrase.empty() ? "" : ", then ") + verb + " " + reached;
      out.source += (out.source.empty() ? "" : "; ") + from + " " + verb + " " + reached;
      from = reached;
    }
    out.found = true, out.confident = r.whole, out.stage = out.confident ? 2 : 1, out.terms = {s.subject.name};
    const std::uint64_t id = identity("related " + out.source);
    names_[id] = out.phrase;
    out.support.push_back({id, r.depth});
    return true;
  }
  std::vector<std::string> name(synstore::NodeId id, std::size_t k) override {
    const auto it = names_.find(id);
    if (it == names_.end() || k == 0) return {};
    return {it->second};
  }

 private:
  std::unique_ptr<Interpreter> in_;
  Modifiers mods_;
  std::unordered_set<std::string> spelled_;
  std::unordered_map<std::uint64_t, std::string> names_;   // an answer's id: the answer, as spelled
};

// The memory written into as text is read: records in batches, each batch's facts written, the memory learned and kept
// within its bound once enough has been read since it last was -- and read on from the capsule kept, so what is not
// kept (the facts, the caps grouped) is let go -- and when the ingest finishes, its commits squashed into one.
class Ingest final : public synstore::Ingestor {
 public:
  Ingest(GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)), in_(memoryOf(git_, branch_)) {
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
  static constexpr std::size_t kWriteEvery = std::size_t(64) << 20;   // the text read between two capsules kept
  GitStore* git_;
  std::string branch_, base_;
  std::unique_ptr<Interpreter> in_;
  std::vector<std::string> batch_;
  std::size_t bytes_ = 0, unwritten_ = 0, read_ = 0;   // read_: this ingest's text, for what it says as it keeps (never kept)
  std::map<std::string, std::string> marks_;
  bool committed_ = false;

  void flush(bool final) {
    read();
    in_->fuse();   // the skills the batch's facts close, fused as they are read (incremental: the new facts alone)
    unwritten_ += bytes_, read_ += bytes_, batch_.clear(), bytes_ = 0;
    if (!final && unwritten_ < kWriteEvery) return;
    unwritten_ = 0;
    std::vector<GitStore::Put> also;
    for (const auto& [key, value] : marks_) also.push_back({"p/" + key, value});
    marks_.clear();
    capsule::Capsule kept = keep(git_, branch_, *in_, std::move(also), "ingest: meaning");
    const Interpreter::Fit& f = in_->fit();
    std::fprintf(stderr, "kept: %zu bytes (this ingest read %zu bytes of text so far); of %zu reads of its facts, the memory "
                 "answered %zu, the capsule %zu; of the %zu of what it answered already, the memory %zu, the capsule %zu\n", f.bytes, read_,
                 f.reads, f.whole, f.kept, f.held, f.heldWhole, f.heldKept);
    in_ = std::make_unique<Interpreter>(kSeed);   // read on from what was kept, and nothing else
    if (!in_->take(std::move(kept))) throw std::runtime_error("the capsule kept on '" + branch_ + "' does not read back");
    committed_ = true;
  }
  // A batch read into facts by the English program (english.hpp), each text on a lane of its own, and each fact
  // written.
  void read() {
    if (batch_.empty()) return;
    std::vector<std::vector<english::Fact>> got(batch_.size());
    compute::lanes(batch_.size(), [&](std::size_t i) { got[i] = english::factsOf(batch_[i]); });
    for (const auto& doc : got)
      for (const auto& f : doc) {
        in_->tell(f.fact);
        in_->sayAs(f.fact.subject.name, f.subject), in_->sayAs(f.fact.object.name, f.object);
      }
  }
};

}  // namespace

bool present(GitStore* git, const std::string& branch) { return git->branchExists(branch) && capsule::kept(*git, branch); }
const char* format() { return capsule::kCodec; }

std::unique_ptr<synstore::Session> open_session(GitStore* git, const std::string& branch) {
  require(git, branch);
  return std::make_unique<Session>(memoryOf(git, branch));
}

ConversedAnswer converse(synstore::Session& session, const std::string& query, std::size_t k, const std::vector<std::string>& context) {
  ConversedAnswer out;
  // a referring word read as what the conversation's questions last named
  std::string resolved = query;
  std::vector<std::string> named;
  for (auto it = context.rbegin(); it != context.rend() && named.empty(); ++it) named = english::named(*it);
  // a question that names something of its own says whose with "its" ("the reactor ... its energy"): not the conversation's
  const bool ownsPossessives = !english::named(query).empty();
  if (!named.empty()) {
    std::string name;
    for (const auto& w : named) name += (name.empty() ? "" : " ") + w;
    std::string rebuilt, w;
    bool changed = false;
    const auto flush = [&]() {
      if (w.empty()) return;
      const auto r = english::reference(english::lower(w));
      if (r == english::Reference::Subject || r == english::Reference::Object) rebuilt += name, changed = true;
      else if (r == english::Reference::Possessive && !ownsPossessives) rebuilt += name + "'s", changed = true;
      else rebuilt += w;
      w.clear();
    };
    for (char c : query) {
      if (std::isalnum(static_cast<unsigned char>(c)) || c == '\'') w += c;
      else flush(), rebuilt += c;
    }
    flush();
    if (changed) resolved = rebuilt;
  }
  out.resolved = resolved == query ? "" : resolved;
  out.answer = session.answer(resolved, k);
  return out;
}

// ---- the store

struct Store::Impl {
  std::unique_ptr<GitStore> git;
};
Store::Store(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Store::~Store() = default;

std::unique_ptr<Store> Store::open(const std::string& local, std::string* err) {
  auto impl = std::make_unique<Impl>();
  impl->git = GitStore::open(local, "", err);
  if (!impl->git) return nullptr;
  return std::unique_ptr<Store>(new Store(std::move(impl)));
}
std::unique_ptr<synstore::Ingestor> Store::ingest(bool ui) {
  GitStore* git = impl_->git.get();
  std::string err;
  require(git, kMain);
  if (ui && !git->branchFrom(kLocal, kMain, &err)) throw std::runtime_error("seed local branch failed: " + err);
  const std::string branch = ui ? kLocal : kMain;
  require(git, branch);
  return std::make_unique<Ingest>(git, branch);
}
void Store::mark(synstore::Ingestor& ingest, const std::string& key, const std::string& value) {
  auto* i = dynamic_cast<Ingest*>(&ingest);
  if (!i) throw std::invalid_argument("mark: not an ingest into the knowledge");
  i->mark(key, value);
}
std::string Store::serve_branch() { return present(impl_->git.get(), kLocal) ? kLocal : kMain; }
std::unique_ptr<synstore::Session> Store::session() { return open_session(impl_->git.get(), serve_branch()); }

void Store::witness(const std::string& question, std::uint64_t lead, bool accepted) {
  GitStore* git = impl_->git.get();
  const std::string branch = serve_branch();
  require(git, branch);
  auto in = memoryOf(git, branch);
  const Answered a = answered(*in, question, modifiersOf(in->memory()));
  if (!a.any) return;   // only what the store answers now, first, is judged
  const english::Ask& k = a.ask;
  Statement fact;
  fact.kind = Statement::Fact, fact.op = k.read.op;
  bool so = accepted;
  if (k.polar) {
    if (answerId(k, k.back ? k.read.subject.name : k.read.object.name) != lead) return;
    fact.subject = k.read.subject, fact.object = k.read.object;
    so = accepted == (a.said == "yes");   // "no" accepted: not so
  } else {
    const Found& f = a.found.front();
    if (answerId(k, f.head, f.mods) != lead) return;
    Concept answer;
    answer.name = f.head, answer.mods = f.mods;
    fact.subject = k.back ? answer : k.read.subject, fact.object = k.back ? k.read.object : answer;
  }
  if (fact.subject.query || fact.object.query) return;   // asked through another clause: no one fact to keep
  if (!so) {   // rejected: the fact let go, its denial kept
    in->retract(fact);
    fact.op.terms.front().denied = !fact.op.terms.front().denied;
  }
  in->tell(fact);
  keep(git, branch, *in, {}, accepted ? "witness: kept" : "witness: denied");
}

void Store::compact() {
  std::string err;
  if (!impl_->git->compact(&err)) throw std::runtime_error(err);
}
std::vector<Store::Branch> Store::stat() {
  std::vector<Branch> out;
  for (const char* b : {kMain, kLocal}) {
    Branch br;
    br.name = b, br.present = impl_->git->branchExists(b);
    if (br.present) {
      br.tip = impl_->git->tip(b), br.codec = blob(impl_->git.get(), b, capsule::kCodecPath);
    }
    out.push_back(br);
  }
  return out;
}
Summary Store::summary(const std::string& branch) {
  Summary s;
  capsule::Capsule c;
  std::string err;
  if (!capsule::read(*impl_->git, branch, c, &err)) return s;
  s.bytes = blob(impl_->git.get(), branch, capsule::kPath).size();
  s.concepts = c.concepts.size(), s.operators = c.operators.size(), s.facts = c.facts.size(), s.definitions = c.definitions.size();
  s.aliases = c.aliases.size();
  if (c.geometry.of(c.concepts.size())) {
    s.qubits = c.geometry.qubits, s.bits = c.geometry.bits;
    s.wide = std::uint64_t(std::count(c.geometry.wide.begin(), c.geometry.wide.end(), std::uint8_t(1)));
  }
  return s;
}
std::vector<std::string> Store::program(const std::string& branch) {
  require(impl_->git.get(), branch);
  capsule::Capsule c;
  std::string err;
  Interpreter in(kSeed);
  if (!capsule::read(*impl_->git, branch, c, &err) || !in.take(std::move(c))) return {};
  return in.source();
}
std::vector<std::string> Store::interpret(const std::string& branch, const std::string& text, bool compiled) {
  require(impl_->git.get(), branch);
  capsule::Capsule c;
  std::string err;
  Interpreter in(kSeed);
  if (!capsule::read(*impl_->git, branch, c, &err) || !in.take(std::move(c)))
    throw std::runtime_error("no capsule on '" + branch + "'" + (err.empty() ? std::string() : ": " + err));
  return compiled ? in.compile(text) : in.run(text);
}
std::vector<Listed> Store::listed(const std::string& branch) {
  require(impl_->git.get(), branch);
  std::vector<Listed> out;
  capsule::Capsule c;
  std::string err;
  if (!capsule::read(*impl_->git, branch, c, &err)) return out;
  for (const auto& f : c.facts) {
    Listed l;
    l.said = c.said[f.s].empty() ? c.concepts[f.s] : c.said[f.s];
    for (int t = 0; t < f.n; ++t) l.said += " " + c.operators[f.turn[t].part] + (f.turn[t].back ? "^" : "");
    l.said += " " + (c.said[f.o].empty() ? c.concepts[f.o] : c.said[f.o]);
    l.id = identity("fact|" + l.said);
    out.push_back(std::move(l));
  }
  return out;
}

std::string Protocol::respond(const std::string& line) {
  synstore::Session& s = *session_;
  const auto t1 = line.find('\t');
  const std::string op = line.substr(0, t1);
  const std::string rest = t1 == std::string::npos ? std::string() : line.substr(t1 + 1);
  const auto t2 = rest.find('\t');
  const std::string first = rest.substr(0, t2);
  const std::string second = t2 == std::string::npos ? std::string() : rest.substr(t2 + 1);
  if (op == "close") return "";
  if (op == "answer") {
    const std::size_t k = std::size_t(std::atoi(first.c_str()));
    return synstore::jsonAnswer(s.answer(second, k ? k : 8));
  }
  if (op == "converse") {
    const std::size_t k = std::size_t(std::atoi(first.c_str()));
    std::vector<std::string> turns;
    for (std::size_t at = 0; at <= second.size();) {
      const std::size_t tab = second.find('\t', at);
      turns.push_back(second.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
      if (tab == std::string::npos) break;
      at = tab + 1;
    }
    const std::string q = turns.front();
    turns.erase(turns.begin());
    const auto c = converse(s, q, k ? k : 8, turns);
    std::string out = synstore::jsonAnswer(c.answer);
    out.pop_back();
    return out + ",\"resolved\":" + synstore::jsonStr(c.resolved) + "}";
  }
  return "{\"error\":" + synstore::jsonStr("unknown op: " + op) + "}";
}

}  // namespace synaptic::knowledge
