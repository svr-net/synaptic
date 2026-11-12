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
#include "synstore/grammar.hpp"
#include "synstore/wire.hpp"

namespace synaptic::knowledge {
namespace {

using synstore::GitStore;
constexpr const char* kMain = "main";
constexpr const char* kLocal = "local";
constexpr const char* kMeta = "meta";   // "count=N" and "read=B": the documents read, and their text's bytes
constexpr std::size_t kFloor = std::size_t(64) << 10;   // a store's bound: max(64 KiB, the text read / 1000)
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
// A branch's meta: how many documents it read, and how many bytes of their text.
struct Meta {
  std::uint64_t count = 0, read = 0;
};
Meta metaOf(GitStore* git, const std::string& branch) {
  Meta m;
  const std::string text = blob(git, branch, kMeta);
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string line = text.substr(at, end - at);
    if (line.rfind("count=", 0) == 0) m.count = std::strtoull(line.c_str() + 6, nullptr, 10);
    else if (line.rfind("read=", 0) == 0) m.read = std::strtoull(line.c_str() + 5, nullptr, 10);
    at = end + 1;
  }
  return m;
}
std::string metaText(const Meta& m) { return "count=" + std::to_string(m.count) + "\nread=" + std::to_string(m.read); }
// The bound a store's capsule keeps within (the owner's): a thousandth of the text it read, 64 KiB at the least.
std::size_t boundOf(std::uint64_t read) { return std::max<std::size_t>(kFloor, std::size_t(read / 1000)); }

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
// The memory committed onto `branch` as its capsule within `bound` bytes, with what else the commit carries; the
// capsule kept.
capsule::Capsule keep(GitStore* git, const std::string& branch, Interpreter& in, std::vector<GitStore::Put> also, const std::string& message,
                      std::size_t bound) {
  capsule::Capsule c = in.bounded(bound);
  also.push_back({capsule::kPath, capsule::encode(c)});
  also.push_back({capsule::kCodecPath, capsule::kCodec});
  std::string err;
  if (!git->commit(branch, also, {}, message, nullptr, &err)) throw std::runtime_error(message + ": commit failed: " + err);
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
  const synstore::Frames frames = [&](const std::string& lemma) { return in.verb(lemma); };
  synstore::UsingFrames use(&frames);
  Answered best;
  std::vector<english::Ask> asks = english::asksOf(synstore::readQuestion(std::string(question)));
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
    // the words the question names that the memory spells nowhere
    const synstore::Frames frames = [&](const std::string& lemma) { return in_->verb(lemma); };
    synstore::UsingFrames use(&frames);
    for (const auto& c : synstore::readQuestion(std::string(query)).reading) {
      if (c.hasPred && !in_->verb(c.pred.lemma)) out.missing.push_back(c.pred.surface);
      for (const auto& s : c.slots)
        for (const auto& w : s.words)
          if (!spelled_.count(english::lower(w.lemma)) && !spelled_.count(english::lower(w.surface))) out.missing.push_back(w.surface);
    }
    return out;
  }
  // A question of how two concepts are related, answered by reasoning: the chain from the one to the other, each step
  // its verb and the concept it reaches ("kill bacteria, then cause infection"), said fact by fact as its source;
  // confident where most of the asked concept's cap lands inside the other.
  bool related(std::string_view query, synstore::Answer& out) {
    const auto rel = english::relationOf(synstore::readQuestion(std::string(query)));   // the grammar's own verbs: "relate" is none of the memory's
    if (!rel) return false;
    Statement s;
    s.kind = Statement::Reason, s.subject = english::conceptOf(rel->first), s.object = english::conceptOf(rel->second);
    const Interpreter::Related r = in_->related(s);
    if (r.steps.empty()) return false;
    std::string from = in_->saidAs(s.subject.name);
    for (auto [verb, reached] : r.steps) {
      for (std::size_t d; (d = verb.find('.')) != std::string::npos;) verb.replace(d, 1, ", then ");   // a fused operator's terms
      out.phrase += (out.phrase.empty() ? "" : ", then ") + verb + " " + reached;
      out.source += (out.source.empty() ? "" : "; ") + from + " " + verb + " " + reached;
      from = reached;
    }
    out.found = true, out.confident = r.whole, out.stage = out.confident ? 2 : 1, out.terms = {rel->first.surface};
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
  Ingest(GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)), in_(memoryOf(git_, branch_)), meta_(metaOf(git_, branch_)) {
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
  std::size_t bytes_ = 0, unwritten_ = 0;
  Meta meta_;
  std::map<std::string, std::string> marks_;
  bool committed_ = false;

  void flush(bool final) {
    read();
    unwritten_ += bytes_, meta_.count += batch_.size(), meta_.read += bytes_, batch_.clear(), bytes_ = 0;
    in_->bound(boundOf(meta_.read));
    if (!final && unwritten_ < kWriteEvery) return;
    unwritten_ = 0;
    std::vector<GitStore::Put> also = {{kMeta, metaText(meta_)}};
    for (const auto& [key, value] : marks_) also.push_back({"p/" + key, value});
    marks_.clear();
    in_->fuse();   // reasoning a step on, grown into operators of the memory's own while its facts are here
    capsule::Capsule kept = keep(git_, branch_, *in_, std::move(also), "ingest: meaning", boundOf(meta_.read));
    const Interpreter::Fit& f = in_->fit();
    std::fprintf(stderr, "kept: %zu bytes of %zu bound (text read %llu); of %zu reads of its facts, the memory answered %zu, "
                 "the capsule %zu; of the %zu of what it answered already, the memory %zu, the capsule %zu\n", f.bytes, boundOf(meta_.read),
                 (unsigned long long)meta_.read, f.reads, f.whole, f.kept, f.held, f.heldWhole, f.heldKept);
    in_ = std::make_unique<Interpreter>(kSeed);   // read on from what was kept, and nothing else
    if (!in_->take(std::move(kept))) throw std::runtime_error("the capsule kept on '" + branch_ + "' does not read back");
    in_->bound(boundOf(meta_.read));
    committed_ = true;
  }
  // A batch read into facts -- the verbs the grammar takes: its rules', and those the memory or the batch holds as
  // verbs -- and each fact written.
  void read() {
    if (batch_.empty()) return;
    std::vector<std::vector<std::string>> verbs(batch_.size());
    compute::lanes(batch_.size(), [&](std::size_t i) {
      for (const auto& c : synstore::readText(batch_[i]))
        if (c.hasPred) verbs[i].push_back(c.pred.lemma);
    });
    std::unordered_set<std::string> lemmas;
    for (auto& v : verbs)
      for (auto& w : v) lemmas.insert(std::move(w));
    const synstore::Frames frames = [&](const std::string& lemma) { return lemmas.count(lemma) > 0 || in_->verb(lemma); };
    std::vector<std::vector<english::Fact>> got(batch_.size());
    compute::lanes(batch_.size(), [&](std::size_t i) {
      synstore::UsingFrames use(&frames);
      got[i] = english::factsOf(synstore::readText(batch_[i]));
    });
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
  for (auto it = context.rbegin(); it != context.rend() && named.empty(); ++it) named = synstore::named(*it);
  // a question that names something of its own says whose with "its" ("the reactor ... its energy"): not the conversation's
  const bool ownsPossessives = !synstore::named(query).empty();
  if (!named.empty()) {
    std::string name;
    for (const auto& w : named) name += (name.empty() ? "" : " ") + w;
    std::string rebuilt, w;
    bool changed = false;
    const auto flush = [&]() {
      if (w.empty()) return;
      const auto r = synstore::reference(english::lower(w));
      if (r == synstore::Reference::Subject || r == synstore::Reference::Object) rebuilt += name, changed = true;
      else if (r == synstore::Reference::Possessive && !ownsPossessives) rebuilt += name + "'s", changed = true;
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
  keep(git, branch, *in, {}, accepted ? "witness: kept" : "witness: denied", boundOf(metaOf(git, branch).read));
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
      br.count = metaOf(impl_->git.get(), b).count;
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
  s.read = metaOf(impl_->git.get(), branch).read, s.bound = boundOf(s.read);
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
