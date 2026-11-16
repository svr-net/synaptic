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
    got.back = in.readsBack(a.read, got.found.front().head, got.found.front().mods);
    if (best.any && (best.back > got.back || (best.back == got.back && got.found.front().depth <= best.found.front().depth))) continue;
    got.ask = std::move(a), got.any = true;
    best = std::move(got);
  }
  return best;
}

// A session: questions asked of the store. Over a store read concept by concept (capsule::Reader), its memory holds
// only what reasoning has reached: each concept a virtual actor of the session, activated -- its facts read from the
// store's index into the memory -- when a question names it or a read reaches it, and let go when the memory passes its
// budget (the concepts the latest question did not reach). Nothing is read as it opens. A question is answered, the
// concepts its reads reached and the memory does not hold yet are activated, and it is answered again -- until it
// reaches nothing new, or the budget is reached (then it is answered with what is held: slower and narrower, never
// stopped). The budget: SYNAPTIC_MEMORY_LIMIT (MiB, default 1024) -- half the memory read in, a quarter the rotations
// learned (compute's operators::budget()), a quarter the store's parts read (the Reader's). Within it, a question
// works with a span of its own (kSpanFacts, kReachParts): the time it takes follows what it reaches, not the store's
// size nor how long the session has run.
//
// A store not read concept by concept (one an earlier engine kept, until an ingest upgrades it) is read whole, as a
// memory given whole is (the witness's tests).
class Session final : public synstore::Session {
 public:
  Session(GitStore* git, const std::string& branch) {
    const std::size_t limit = memoryLimit();
    compute::operators::budget() = limit / 4;
    reader_ = std::make_unique<capsule::Reader>(*git, branch, limit / 4);
    working_ = std::min(limit / 2, kSpanFacts * kFactBytes);
    if (!reader_->indexed()) {
      std::fprintf(stderr, "session: the store on '%s' (%s) is read whole -- an ingest upgrades it to be read concept by concept\n",
                   branch.c_str(), reader_->codec().c_str());
      whole(memoryOf(git, branch)), reader_.reset();
      return;
    }
    afresh();
  }
  explicit Session(std::unique_ptr<Interpreter> in) { whole(std::move(in)); }
  // The memory a question is answered in, its concepts activated as answering it reaches them.
  Interpreter& memoryFor(std::string_view question) {
    answer(question, 8);
    return *in_;
  }
  const Modifiers& modifiers() const { return mods_; }
  std::vector<synstore::Activation> ask(std::string_view query) override { return answer(query, 8).support; }
  // ---- the canvas (SYNAPTIC_CANVAS: being measured against the answers as they are; architecture/06)
  static bool canvasOn() {
    const char* c = std::getenv("SYNAPTIC_CANVAS");
    return c && *c;
  }
  // The words of a question the memory holds as concepts, function words aside, each once.
  std::vector<std::string> namedIn(std::string_view query) const {
    std::vector<std::string> named;
    for (const auto& words : english::sentencesOf(query))
      for (const auto& w : words)
        if (const std::string l = english::lower(w); !english::Grammar::functionWords().count(l) && in_->holds(l) &&
                                                     std::find(named.begin(), named.end(), l) == named.end())
          named.push_back(l);
    return named;
  }
  // The question met from all sides as one program of the machine: its read (if any) and every other concept it names.
  // Found: the answer said with the concepts met, uncertain, its source the program's sides.
  bool canvas(const Statement* read, const std::vector<std::string>& named, synstore::Answer& out) {
    const Interpreter::CanvasAnswer c = in_->canvasAnswer(read, named);
    if (c.answers.empty()) return false;
    std::vector<std::string> said;
    for (const std::string& a : c.answers) said.push_back(in_->saidAs(a));
    std::sort(said.begin(), said.end()), said.erase(std::unique(said.begin(), said.end()), said.end());
    std::string phrase;
    for (std::size_t i = 0; i < said.size() && i < 4; ++i) phrase += (i ? (i + 1 == std::min<std::size_t>(said.size(), 4) ? " and " : ", ") : "") + said[i];
    out.found = true, out.confident = false, out.stage = 1, out.phrase = phrase, out.terms = named;
    out.source = "canvas: met from " ;
    for (std::size_t i = 0; i < named.size(); ++i) out.source += (i ? ", " : "") + in_->saidAs(named[i]);
    out.support.clear();
    const std::uint64_t id = identity("canvas " + out.source + " " + phrase);
    names_[id] = phrase, out.support.push_back({id, c.depth});
    return true;
  }
  synstore::Answer answer(std::string_view query, std::size_t k) override {
    if (!reader_) return answerNow(query, k);
    ++tick_;
    if (bytes() > working_) letGo();
    activate(namesOf(query));
    in_->reached();   // (what reads before this question reached: not this question's)
    synstore::Answer out = answerNow(query, k);
    for (int round = 0; round < kRounds; ++round) {
      std::vector<std::string> more;
      for (std::string& n : in_->reached()) {
        const auto it = active_.find(n);
        if (it == active_.end()) more.push_back(std::move(n));
        else it->second = tick_;
      }
      if (more.empty() || !activate(more)) break;
      out = answerNow(query, k);
    }
    return out;
  }
  synstore::Answer answerNow(std::string_view query, std::size_t k) {
    synstore::Answer out;
    if (related(query, out)) return out;
    const Answered a = answered(*in_, query, mods_);
    if (a.any && !a.ask.polar && canvasOn()) {   // the read's answers narrowed by every other concept the question names
      std::vector<std::string> others;
      for (const std::string& n : namedIn(query))
        if (n != a.ask.knownLemma && n != a.ask.known) others.push_back(n);
      if (!others.empty() && canvas(&a.ask.read, others, out)) return out;
    }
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
          if (a.back == in_->readsBack(a.ask.read, a.found[j].head, a.found[j].mods)) also.push_back(spelled(*in_, a.found[j]));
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
        if (const std::string l = english::lower(w); !english::Grammar::functionWords().count(l) && !spelled_.count(l) && !(reader_ && reader_->holds(l)))
          out.missing.push_back(w);
    return out;
  }
  // Where the question's reads answer nothing: the context the memory gives at the concepts it names (the skills
  // that reach something from them, and what each operator reaches) -- found, never confident, its source "context".
  // The concepts: those its reads ask about, else each word of it the memory holds as a concept.
  void contextOf(std::string_view query, std::size_t k, synstore::Answer& out) {
    std::vector<std::string> named;
    for (const english::Ask& a : english::asksOf(query))
      if (!a.read.subject.query && !a.read.object.query && std::find(named.begin(), named.end(), a.knownLemma) == named.end()) named.push_back(a.knownLemma);
    if (named.empty())
      for (const auto& words : english::sentencesOf(query))
        for (const auto& w : words)
          if (const std::string l = english::lower(w); !english::Grammar::functionWords().count(l) && in_->holds(l) &&
                                                       std::find(named.begin(), named.end(), l) == named.end())
            named.push_back(l);
    // (SYNAPTIC_CANVAS, being measured: what every concept the question names reaches, met -- architecture/06)
    if (canvasOn() && named.size() >= 2 && canvas(nullptr, named, out)) return;
    // the context in elliptic CGA to the end (Interpreter::contextFor), decoded once: each fact said by the decoder
    std::vector<std::string> facts;
    for (const Statement& f : in_->contextFor(named, 4 * std::max<std::size_t>(k, 1))) {
      if (facts.size() >= std::max<std::size_t>(k, 1)) break;
      std::string said = english::sayFact(f, [&](const std::string& n) { return in_->saidAs(n); });
      if (said.empty()) said = in_->saidAs(f.subject.name) + " " + source(f.op) + " " + in_->saidAs(f.object.name);
      if (std::find(facts.begin(), facts.end(), said) == facts.end()) facts.push_back(std::move(said));
    }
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
  static constexpr int kRounds = 3;                 // a question answered again at most this often, as it reaches on
  static constexpr std::size_t kFactBytes = 700;    // what a fact held takes, its copies and indexes with it (measured)
  static constexpr std::size_t kNameBytes = 200;    // ... and a name
  // What a question works with, however large the store or the budget: the memory is learned again as concepts are
  // activated, so the time a question takes grows with the facts held -- and a common word is said of by most of a
  // store. Past kSpanFacts held, the concepts the latest question did not reach are let go before the next; of what
  // others say of a concept, at most kReachParts parts of the store are read (the first in the store's order).
  static constexpr std::size_t kSpanFacts = 32000;
  static constexpr std::size_t kReachParts = 128;
  static constexpr std::size_t kNamesAtOnce = 4;
  static std::size_t memoryLimit() {
    const char* e = std::getenv("SYNAPTIC_MEMORY_LIMIT");
    const long mib = e ? std::atol(e) : 0;
    return std::size_t(mib > 0 ? mib : 1024) << 20;
  }
  std::size_t bytes() const { return in_->factsHeld() * kFactBytes + in_->namesHeld() * kNameBytes; }
  // A memory given whole: its words and modifiers read from it at once.
  void whole(std::unique_ptr<Interpreter> in) {
    in_ = std::move(in);
    in_->fusingAsAsked();   // the skills its facts close are fused as it is asked, at the concepts a question names
    learnWords(in_->names());
  }
  void learnWords(const capsule::Capsule& c) {
    for (auto& [n, m] : modifiersOf(c).subject) mods_.subject[n].insert(m.begin(), m.end());
    for (auto& [n, m] : modifiersOf(c).object) mods_.object[n].insert(m.begin(), m.end());
    const auto spell = [&](const std::string& name) {
      std::size_t a = 0;
      for (std::size_t b; (b = name.find(' ', a)) != std::string::npos; a = b + 1) spelled_.insert(english::lower(name.substr(a, b - a)));
      spelled_.insert(english::lower(name.substr(a)));
    };
    for (std::size_t i = 0; i < c.concepts.size(); ++i) spell(c.concepts[i]), spell(i < c.said.size() ? c.said[i] : std::string());
    for (const auto& n : c.operators) spell(n[0] == '+' || n[0] == '@' ? n.substr(1) : n);
  }
  // An empty memory: the store's definitions alone, no concept active.
  void afresh() {
    in_ = std::make_unique<Interpreter>(kSeed);
    in_->fusingAsAsked();
    active_.clear(), mods_ = Modifiers{}, spelled_.clear();
    if (!defs_) defs_ = std::make_unique<capsule::Capsule>(reader_->definitions());   // (read once: a session reads one tip)
    in_->absorb(*defs_), learnWords(*defs_);
  }
  // Past the span: every concept let go. The next question activates what it names and reaches, from the parts the
  // reader still holds -- reading back in what the last question reached (hundreds of concepts, for a broad one) cost
  // the next question more than its own answer did, whatever it asked.
  void letGo() { afresh(); }
  // The concepts `names` activated where they are not: what the store says of each read into the memory. False where
  // nothing was (none new, or the budget reached).
  bool activate(const std::vector<std::string>& names) {
    std::vector<std::string> fresh;
    for (const std::string& n : names)
      if (!n.empty() && active_.try_emplace(n, tick_).second) fresh.push_back(n);
    const std::size_t most = std::max<std::size_t>(64, working_ / kFactBytes / 8);   // a concept of more facts: its first
    bool any = false;   // a few names at a time, so that the budget stops the reading too, not only what follows it
    for (std::size_t at = 0; at < fresh.size() && bytes() <= working_; at += kNamesAtOnce) {
      const std::vector<std::string> some(fresh.begin() + std::ptrdiff_t(at), fresh.begin() + std::ptrdiff_t(std::min(fresh.size(), at + kNamesAtOnce)));
      const capsule::Capsule c = reader_->about(some, most, kReachParts);
      if (c.concepts.empty()) continue;
      in_->absorb(c), learnWords(c), any = true;
    }
    return any;
  }
  // The names a question may mean: its words and runs of up to four of them, and what its reads ask of.
  static std::vector<std::string> namesOf(std::string_view query) {
    std::vector<std::string> out;
    for (const auto& words : english::sentencesOf(query)) {
      std::vector<std::string> w;
      for (const auto& x : words) w.push_back(english::lower(x));
      for (std::size_t i = 0; i < w.size(); ++i) {
        std::string n;
        for (std::size_t j = i; j < w.size() && j < i + 4; ++j) {
          n += (j > i ? " " : "") + w[j];
          if (j > i || !english::Grammar::functionWords().count(n)) out.push_back(n);
        }
      }
    }
    for (const english::Ask& a : english::asksOf(query))
      for (const std::string* n : {&a.read.subject.name, &a.read.object.name, &a.known, &a.knownLemma, &a.tested}) out.push_back(*n);
    if (const auto r = english::relationOf(query)) out.push_back(r->subject.name), out.push_back(r->object.name);
    std::sort(out.begin(), out.end()), out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }

  std::unique_ptr<capsule::Reader> reader_;   // the store, read concept by concept (none: a memory given whole)
  std::unique_ptr<capsule::Capsule> defs_;    // its definitions
  std::unique_ptr<Interpreter> in_;
  std::unordered_map<std::string, std::uint64_t> active_;   // each concept active: the question that last reached it
  std::uint64_t tick_ = 0;                                  // the questions asked
  std::size_t working_ = 0;
  Modifiers mods_;
  std::unordered_set<std::string> spelled_;
  std::unordered_map<std::uint64_t, std::string> names_;   // an answer's id: the answer, as spelled
};

// Text read into the store: records in batches, each batch's facts written into a memory of this ingest's own -- the
// store is never read whole -- and, once enough has been read since the last, that memory added to the store as a
// segment (capsule::append: the cost is the segment's, and a merge's as levels fill) with the file's mark, and let go.
// When the ingest finishes, its commits are squashed into one. Memory: one batch window's facts, whatever the store
// holds or the text's size.
class Ingest final : public synstore::Ingestor {
 public:
  Ingest(GitStore* git, std::string branch) : git_(git), branch_(std::move(branch)), in_(std::make_unique<Interpreter>(kSeed)) {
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
  static constexpr std::size_t kWriteEvery = std::size_t(64) << 20;   // the text read between two segments
  GitStore* git_;
  std::string branch_, base_;
  std::unique_ptr<Interpreter> in_;
  std::vector<std::string> batch_;
  std::size_t bytes_ = 0, unwritten_ = 0, read_ = 0;   // read_: this ingest's text, for what it says as it writes (never kept)
  std::map<std::string, std::string> marks_;
  bool committed_ = false;

  void flush(bool final) {
    read();
    unwritten_ += bytes_, read_ += bytes_, batch_.clear(), bytes_ = 0;
    if (!final && unwritten_ < kWriteEvery) return;
    unwritten_ = 0;
    std::vector<GitStore::Put> also;
    for (const auto& [key, value] : marks_) also.push_back({"p/" + key, value});
    marks_.clear();
    const capsule::Capsule segment = in_->names();   // the window's names and facts (grouped by meaning when merged whole)
    std::string err;
    if (!capsule::append(*git_, branch_, segment, std::move(also), "ingest: meaning", &err)) throw std::runtime_error("ingest: commit failed: " + err);
    std::fprintf(stderr, "written: a segment of %zu concepts, %zu facts (this ingest read %zu bytes of text so far)\n", segment.concepts.size(),
                 segment.facts.size(), read_);
    in_ = std::make_unique<Interpreter>(kSeed);   // the next window starts afresh: nothing of the store is held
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
bool readable(const std::string& codec) { return codec == capsule::kCodec || codec == capsule::kSegments1 || codec == capsule::kOlder; }

std::unique_ptr<synstore::Session> open_session(GitStore* git, const std::string& branch) {
  require(git, branch);
  if (!git->branchExists(branch) || !capsule::kept(*git, branch)) return std::make_unique<Session>(std::make_unique<Interpreter>(kSeed));
  return std::make_unique<Session>(git, branch);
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
  if (!git->branchExists(branch) || !capsule::kept(*git, branch)) return;
  Session session(git, branch);
  Interpreter& in = session.memoryFor(question);   // the question's concepts, as answering it reaches them
  const Answered a = answered(in, question, session.modifiers());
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
  Statement said = fact;   // what is kept: the fact, or (rejected) its denial in place of it
  if (!so) said.op.terms.front().denied = !said.op.terms.front().denied;
  // the fact kept added to the store, and (rejected) the fact it denies taken out where it is: the subject's parts alone,
  // never the whole store
  const auto named = [&](const Statement& st, capsule::NamedFact& f) {
    return in.factNamed(st, f.s, f.o, f.turns, true) && f.turns.size() <= std::size_t(capsule::kTurns);
  };
  capsule::NamedFact keepIt, goes;
  if (!named(said, keepIt) || (!so && !named(fact, goes))) return;
  std::string err;
  if (!capsule::amend(*git, branch, so ? nullptr : &goes, &keepIt, accepted ? "witness: kept" : "witness: denied", &err))
    throw std::runtime_error("witness: commit failed: " + err);
}

std::size_t Store::parts(const std::string& branch) {
  GitStore& git = *impl_->git;
  if (!git.branchExists(branch) || !capsule::kept(git, branch)) return 0;
  if (capsule::codecOf(git, branch) == capsule::kOlder) return 1;
  std::string err;
  std::size_t n = 0;
  for (const capsule::Segment& s : capsule::segments(git, branch, &err)) n += s.parts.size();
  return n;
}
void Store::upgrade() {
  const char* e = std::getenv("SYNAPTIC_MEMORY_LIMIT");
  const long mib = e ? std::atol(e) : 0;
  const std::size_t memory = std::size_t(mib > 0 ? mib : 1024) << 19;   // half of it
  for (const char* b : {kMain, kLocal}) {
    std::string err;
    if (impl_->git->branchExists(b) && !capsule::upgrade(*impl_->git, b, memory, &err)) throw std::runtime_error("upgrade " + std::string(b) + ": " + err);
  }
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
// What a branch holds, read a part at a time (never the store at once): its bytes; its facts, concepts, operators and
// aliases as its segments' parts hold them (a fact said in two segments not yet merged, or a concept named in two parts,
// is in each); its definitions. Worked out as asked, never kept.
Summary Store::summary(const std::string& branch) {
  Summary s;
  GitStore& git = *impl_->git;
  if (!git.branchExists(branch) || !capsule::kept(git, branch)) return s;
  std::string err;
  s.bytes = capsule::bytes(git, branch);
  if (capsule::codecOf(git, branch) == capsule::kOlder) {
    capsule::Capsule c;
    if (!capsule::read(git, branch, c, &err)) return s;
    s.concepts = c.concepts.size(), s.operators = c.operators.size(), s.facts = c.facts.size(), s.definitions = c.definitions.size();
    s.aliases = c.aliases.size();
    return s;
  }
  for (const capsule::Segment& seg : capsule::segments(git, branch, &err)) {
    for (const std::uint32_t p : seg.parts) {
      capsule::Capsule c;
      if (!capsule::readPart(git, branch, seg, p, c, &err)) continue;
      s.concepts += c.concepts.size(), s.operators += c.operators.size(), s.facts += c.facts.size(), s.aliases += c.aliases.size();
      s.definitions += c.definitions.size();
    }
    capsule::Capsule d;
    if (seg.defs && capsule::readDefs(git, branch, seg, d, &err)) s.definitions += d.definitions.size();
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
