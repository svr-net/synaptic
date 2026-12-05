// synaptic -- the knowledge (synaptic/knowledge.hpp): the engine's memory kept as a capsule on a branch of the store,
// grown by reading text, asked in English.
#include <algorithm>
#include "synaptic/knowledge.hpp"
#include "qecga/live.hpp"

#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>
#include <unordered_set>

#include "identity_cga.hpp"
#include "synaptic/english.hpp"
#include "synstore/wire.hpp"

namespace synaptic::knowledge {
namespace {

using synstore::GitStore;
constexpr const char* kMain = "main";
constexpr const char* kLocal = "local";
constexpr const char* kMeta = "meta";   // what an earlier engine kept beside its capsule (a count): gone with it

std::string blob(GitStore* git, const std::string& branch, const std::string& path) {
  std::string b, e;
  return git->branchExists(branch) && git->readBlob(branch, path, &b, &e) ? b : std::string();
}
// A branch that holds something other than a capsule of this format fails at once, saying what it holds.
void require(GitStore* git, const std::string& branch) {
  if (!git->branchExists(branch) || present(git, branch)) return;
  const std::string codec = blob(git, branch, qecga::live::kCodecPath);
  if (codec.empty() && blob(git, branch, kMeta).empty()) return;
  const bool earlier = qecga::live::earlier(codec);
  throw std::runtime_error("branch '" + branch + "' is not a store of facts in this format (" + std::string(qecga::live::kCodec) + "; it holds " +
                           (codec.empty() ? std::string("no codec mark") : codec) +
                           (earlier ? "): upgrade it in place (synaptic upgrade)"
                                    : "): wipe it and ingest again"));
}

std::uint64_t identity(std::string_view s) { return compute::identity::identify(s); }

}  // namespace

// The store is meaning capsules (qecga/live.hpp: the owner's elliptic CGA micro programs): an earlier store is upgraded
// in place (operators-3, -4, -5), any other rebuilt from its sources.
bool present(GitStore* git, const std::string& branch) { return qecga::live::present(*git, branch); }
const char* format() { return qecga::live::kCodec; }
bool readable(const std::string& codec) { return codec == qecga::live::kCodec; }

std::unique_ptr<synstore::Session> open_session(GitStore* git, const std::string& branch) {
  require(git, branch);
  return std::make_unique<qecga::live::Session>(git, branch);
}

ConversedAnswer converse(synstore::Session& session, const std::string& query, std::size_t k, const std::vector<std::string>& context) {
  ConversedAnswer out;
  // a referring word read as what the conversation's questions last named
  std::string resolved = query;
  std::vector<std::string> named;
  for (auto it = context.rbegin(); it != context.rend() && named.empty(); ++it) {
    named = english::named(*it);
    // each concept as the conversation spelled it ("green plants", not the store's "green plant"), and none already
    // within one named before it ("plant" in "green plants")
    std::vector<std::string> spelled, words;
    for (const auto& ws : english::sentencesOf(*it))
      for (const auto& w : ws) words.push_back(w);
    for (const std::string& n : named) {
      const auto parts = english::sentencesOf(n);
      const std::size_t len = parts.empty() ? 0 : parts[0].size();
      std::string said = n;
      for (std::size_t i = 0; len && i + len <= words.size(); ++i) {
        std::string folded, original;
        for (std::size_t k = 0; k < len; ++k) {
          folded += (k ? " " : "") + english::singular(english::lower(words[i + k]));
          original += (k ? " " : "") + english::lower(words[i + k]);
        }
        if (folded == english::lower(n) || original == english::lower(n)) { said = original; break; }
      }
      bool within = false;
      for (const std::string& e : spelled) within = within || (" " + e + " ").find(" " + said + " ") != std::string::npos;
      if (!within) spelled.push_back(said);
    }
    named = spelled;
  }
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
std::unique_ptr<synstore::Ingestor> Store::ingest(bool local) {
  GitStore* git = impl_->git.get();
  std::string err;
  require(git, kMain);
  if (local && !git->branchFrom(kLocal, kMain, &err)) throw std::runtime_error("seed local branch failed: " + err);
  const std::string branch = local ? kLocal : kMain;
  require(git, branch);
  return std::make_unique<qecga::live::Ingest>(git, branch);
}
void Store::mark(synstore::Ingestor& ingest, const std::string& key, const std::string& value) {
  auto* i = dynamic_cast<qecga::live::Ingest*>(&ingest);
  if (!i) throw std::invalid_argument("mark: not an ingest into the knowledge");
  i->mark(key, value);
}
void Store::readNow(synstore::Ingestor& ingest) {
  auto* i = dynamic_cast<qecga::live::Ingest*>(&ingest);
  if (!i) throw std::invalid_argument("readNow: not an ingest into the knowledge");
  i->readNow();
}
std::string Store::serve_branch() { return present(impl_->git.get(), kLocal) ? kLocal : kMain; }
std::unique_ptr<synstore::Session> Store::session() { return open_session(impl_->git.get(), serve_branch()); }

// The verdict on the answer `lead` (its first support's key) to `question`: accepted, its fact kept; rejected, that fact
// taken out and its denial kept (qecga/live.hpp, keepVerdict). Only what the store answers now, first, is judged.
void Store::witness(const std::string& question, std::uint64_t lead, bool accepted) {
  GitStore* git = impl_->git.get();
  const std::string branch = serve_branch();
  require(git, branch);
  if (!qecga::live::present(*git, branch)) return;
  qecga::live::Session session(git, branch);
  const synstore::Answer a = session.answer(question, 1);
  if (!a.found || a.support.empty() || a.support.front().node != lead || session.lastSaid().empty()) return;
  const auto& f = session.lastSaid().front();
  qecga::live::keepVerdict(*git, branch, f.s, f.p, f.o, accepted);
}

// The capsules the store on `branch` holds: their files, by the store's listing alone.
std::size_t Store::parts(const std::string& branch) {
  GitStore& git = *impl_->git;
  if (!qecga::live::present(git, branch)) return 0;
  std::string err, b;
  // the capsules it keeps, each once: the base's keys, and an earlier store's capsule shards (each key read from its
  // first lines) and capsule files not yet taken into the base
  std::unordered_set<std::uint64_t> keys;
  if (const auto m = git.map(branch, qecga::live::kBasePath, &err))
    for (std::uint64_t k : qecga::live::keysOfBase(m->bytes())) keys.insert(k);
  git.readAll(branch, qecga::live::kShardsDir, [&](const std::string&, std::string_view x) {
    for (std::size_t at = qecga::live::capsuleOpenerAt(x, 0); at != std::string_view::npos; at = qecga::live::capsuleOpenerAt(x, at + 4)) {
      if (x.substr(at + 4, 2) != "k ") continue;
      const std::size_t from = at + 6, to = x.find_first_of(" \n", from);
      if (to != std::string_view::npos) keys.insert(std::stoull(std::string(x.substr(from, to - from)), nullptr, 16));
    }
  }, &err);
  std::size_t n = keys.size();
  if (const auto d = git.dir(branch, qecga::live::kCapsDir, &err)) n += d->size();
  return n;
}
// A store of an earlier format (operators-3, -4, -5) written as capsules, in place, on each branch that holds one.
void Store::upgrade() {
  for (const char* b : {kMain, kLocal}) qecga::live::upgrade(*impl_->git, b);
}
void Store::settle() {
  for (const char* b : {kMain, kLocal}) qecga::live::settle(*impl_->git, b);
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
      br.tip = impl_->git->tip(b), br.codec = blob(impl_->git.get(), b, qecga::live::kCodecPath);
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
  if (!qecga::live::present(git, branch)) return s;
  std::string err;
  std::set<std::uint16_t> preds;
  if (const auto m = git.map(branch, qecga::live::kBasePath, &err)) s.bytes += m->bytes().size();   // the base's bytes
  for (const char* dir : {qecga::live::kShardsDir, qecga::live::kCapsDir})   // and an earlier store's capsule files'
    git.readAll(branch, dir, [&](const std::string&, std::string_view x) { s.bytes += x.size(); }, &err);
  qecga::live::forEachCapsule(git, branch, [&](qecga::live::Entry&& e) {
    ++s.concepts, s.facts += e.out.size();
    for (const auto& [p, o, pol] : e.out) preds.insert(p);
  }, &err);
  s.operators = preds.size();
  return s;
}
// A branch's facts as statements of the language, a line each.
std::vector<std::string> Store::program(const std::string& branch) {
  require(impl_->git.get(), branch);
  std::vector<std::string> out;
  for (const Listed& l : listed(branch)) out.push_back(l.said);
  return out;
}
std::vector<Listed> Store::listed(const std::string& branch) {
  require(impl_->git.get(), branch);
  std::vector<Listed> out;
  GitStore& git = *impl_->git;
  if (!qecga::live::present(git, branch)) return out;
  std::map<std::uint64_t, qecga::live::Entry> all;
  std::string err;
  qecga::live::forEachCapsule(git, branch, [&](qecga::live::Entry&& e) { all[e.cap.id] = std::move(e); }, &err);
  qecga::live::Kept k(&git, branch);
  for (const auto& [id, e] : all)
    for (const auto& [p, o, pol] : e.out) {
      const auto it = all.find(o);
      if (it == all.end()) continue;
      Listed l;
      const auto& pr = k.preds();   // the verb as the English program writes it: "chase", "chase !", "live @in"
      const auto v = pr.find(p);
      const std::string key = v == pr.end() ? "?" : v->second.first + (pol != 0 ? " !" : "") + (v->second.second.empty() ? "" : " @" + v->second.second);
      l.said = e.cap.label + " " + key + " " + it->second.cap.label;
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

std::string judged(synstore::Session& session, const std::string& question, const std::string& gold, const std::string& answer) {
  auto* s = dynamic_cast<qecga::live::Session*>(&session);
  const auto list = [](const std::vector<std::string>& v) {
    std::string out = "[";
    for (std::size_t i = 0; i < v.size(); ++i) out += (i ? "," : "") + synstore::jsonStr(v[i]);
    return out + "]";
  };
  if (!s) return "{\"meaning\":\"uncheckable\",\"said\":" + synstore::jsonStr(answer) + ",\"answered\":[],\"gold\":[]}";
  const auto j = s->judge(question, gold, answer);
  return "{\"meaning\":" + synstore::jsonStr(j.meaning) + ",\"said\":" + synstore::jsonStr(j.said) + ",\"answered\":" + list(j.answered) +
         ",\"gold\":" + list(j.gold) + "}";
}

std::string questions(const std::string& text) {
  // each question once, its gold every object the text states of it so (what the text says the subject is, all of it)
  std::vector<std::string> order;
  std::map<std::string, std::vector<std::string>> golds;
  for (const auto& f : english::factsOf(text))
    if (const auto a = english::askedOf(f.fact)) {
      auto [it, made] = golds.try_emplace(a->question);
      if (made) order.push_back(a->question);
      if (std::find(it->second.begin(), it->second.end(), a->gold) == it->second.end()) it->second.push_back(a->gold);
    }
  std::string out = "{\"questions\":[";
  for (std::size_t i = 0; i < order.size(); ++i)
    out += (i ? "," : "") + std::string("{\"q\":") + synstore::jsonStr(order[i]) + ",\"gold\":" + synstore::jsonStr(english::listedOf(golds[order[i]])) + "}";
  return out + "]}";
}

}  // namespace synaptic::knowledge
