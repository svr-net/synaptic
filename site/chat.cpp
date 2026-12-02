// The chat's C++ side: everything the server would otherwise decide in JavaScript, so the server only passes requests
// through.
//
//   synaptic chat --local REPO          the chat's one session: {"ready":true,"store","nodes"}, then per request line one
//                                       JSON line --
//     ask<TAB>QUESTION[<TAB>TURN...]    the engine's answer (synaptic/knowledge.hpp: the question read into the read it
//                                       asks, answered by the memory the store's capsule holds, and the fact it read as
//                                       its source), read through the conversation so far (oldest first, its last six
//                                       turns). "timing": this question's
//                                       milliseconds, and the mean and slowest of the last 20
//     suggested[<TAB>SAMPLE...]         the questions the chat offers, each under its label ({suggested, from}): the
//                                       store's own (<repo>.questions) it still answers; else the samples it answers
//                                       confidently (the question's key recovers the answer) -- worked out once
//                                       per session, a slice per request ({"pending":true} until known), so asking never
//                                       waits on it
//   synaptic info --local REPO          {"enabled","nodes","branch","codec","files"}: nodes, the concepts the serve
//                                       branch keeps (each shard's capsules, found by their first lines)
//                                       (its meta) and codec, and the source files the ingest manifest names beside
//                                       the store (<repo>.ingested)
//   synaptic upload --local REPO        a document on stdin onto the local branch, read into facts as one record (its
//                                       paragraphs, whitespace collapsed); its text and any name it had are kept
//                                       nowhere: {"paragraphs"}
#include <algorithm>
#include <cctype>
#include <chrono>
#include <functional>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "glue.hpp"
#include "spread.hpp"
#include "synaptic/knowledge.hpp"
#include "synaptic/english.hpp"

namespace {

using synaptic::knowledge::Store;

constexpr std::size_t kTurns = 6, kTurnBytes = 400, kOwnQuestions = 60;
// The suggested questions are worked out in slices of about this long, between the questions people ask.
constexpr long kSliceMs = 250;
// How many of the last questions the timing reports over (its percentiles need a few hundred to mean anything).
constexpr std::size_t kTimed = 500;

std::vector<std::string> fields(const std::string& line) {
  std::vector<std::string> f(1);
  for (char c : line) {
    if (c == '\t') f.emplace_back();
    else f.back() += c;
  }
  return f;
}
// Whether the link an answer was read from (`said`) holds each word of `question` beyond the English program's function words:
// the question's key recovers the answer from a fact (letters and digits, any case).
bool names(const std::string& said, const std::string& question) {
  const auto words = [](const std::string& t) {
    std::vector<std::string> out(1);
    for (const char ch : t) {
      const unsigned char u = static_cast<unsigned char>(ch);
      if (std::isalnum(u) || u >= 0x80) out.back() += char(std::tolower(u));
      else if (!out.back().empty()) out.emplace_back();
    }
    if (out.back().empty()) out.pop_back();
    return out;
  };
  const std::vector<std::string> in = words(said);
  const auto& function = synaptic::english::Grammar::functionWords();
  for (const std::string& w : words(question))
    if (!function.count(w) && std::find(in.begin(), in.end(), w) == in.end()) return false;
  return true;
}
std::string hexList(const std::vector<uint64_t>& ids) {
  std::string o = "[";
  for (std::size_t i = 0; i < ids.size(); ++i) o += std::string(i ? "," : "") + "\"" + synstore::hex16(ids[i]) + "\"";
  return o + "]";
}

// The store's answer, as the chat shows it: the concept answering, the facts it says and its words, how it was reached
// (a stored program's cap test; an operator composed with itself; navigation; the way between two concepts) and that
// way said, the concept (`lead`, which the person may accept or reject) and the others it reached (`support`, hex
// ids), and why it is not confident when it is not.
std::string storeJson(const synstore::Answer& a, const std::string& resolved) {
  std::vector<uint64_t> support;
  for (const auto& s : a.support) support.push_back(s.node);
  std::string why;
  if (a.found && !a.confident) {
    if (a.how == "chain") why = "uncertain — reached by composing the operator with itself, not by one program's cap test";
    else if (a.how == "navigation") why = "uncertain — no read of the question answered; this is what the concepts it names are related to";
    else why = "uncertain — not reached by one program's cap test";
    if (!a.missing.empty()) {
      why += "; no concept's name holds ";
      for (std::size_t i = 0; i < a.missing.size(); ++i) why += (i ? ", “" : "“") + a.missing[i] + "”";
    }
  }
  return std::string("\"found\":") + (a.found ? "true" : "false") + ",\"confident\":" + (a.confident ? "true" : "false") +
         ",\"stage\":" + std::to_string(a.stage) + ",\"how\":" + glue::jsonText(a.how) + ",\"chain\":" + glue::jsonText(a.chain) +
         ",\"missing\":" + glue::jsonList(a.missing) +
         ",\"answer\":" + glue::jsonText(a.phrase) + ",\"terms\":" + glue::jsonList(a.terms) +
         ",\"source\":" + glue::jsonText(a.source) +
         ",\"lead\":" + glue::jsonText(support.empty() ? std::string() : synstore::hex16(support[0])) +
         ",\"support\":" + hexList(support) + ",\"nodes\":" + std::to_string(support.size()) +
         ",\"resolved\":" + glue::jsonText(resolved) + ",\"why\":" + glue::jsonText(why);
}

class Chat {
 public:
  // `engine`: the served capsule's session, or none when the store holds no capsule yet.
  Chat(std::unique_ptr<synstore::Session> engine, std::string repo) : repo_(std::move(repo)), engine_(std::move(engine)) {}
  synstore::Session* session() const { return engine_.get(); }   // the served session (the meaning judge reads it)

  std::string ask(const std::vector<std::string>& f) {
    const std::string q = glue::oneLine(f.size() > 1 ? f[1] : "");
    if (q.empty()) return "{\"error\":\"empty query\"}";
    std::vector<std::string> turns;
    for (std::size_t i = f.size() > 2 + kTurns ? f.size() - kTurns : 2; i < f.size(); ++i) {
      const std::string t = glue::oneLine(f[i], kTurnBytes);
      if (!t.empty()) turns.push_back(t);
    }
    if (!engine_)
      return "{\"found\":false,\"confident\":false,\"answer\":\"\",\"support\":[],\"nodes\":0,"
             "\"reason\":\"the store holds no knowledge yet\"}";
    // the store: the question through the conversation
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    std::string store;
    try {
      const synaptic::knowledge::ConversedAnswer c = synaptic::knowledge::converse(*engine_, q, 8, turns);
      store = storeJson(c.answer, c.resolved.empty() ? q : c.resolved);
    } catch (const std::exception& e) {
      store = "\"found\":false,\"confident\":false,\"answer\":\"\",\"support\":[],\"nodes\":0,\"storeError\":" + glue::jsonText(e.what());
    }
    return "{" + store + ",\"timing\":" + timed(ms(t0, Clock::now())) + "}";
  }

  // The questions the chat offers, worked out a slice at a time: each request does at most one step past kSliceMs, so
  // a question asked meanwhile waits for one step, never for them all. {"pending":true} until they are known.
  std::string suggested(const std::vector<std::string>& f) {
    if (!offered_.empty()) return offered_;
    if (!planned_) plan(f);
    const auto start = std::chrono::steady_clock::now();
    while (next_ < steps_.size()) {
      steps_[next_++]();
      if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(kSliceMs)) break;
    }
    if (next_ < steps_.size()) return "{\"pending\":true}";
    offered_ = "{\"suggested\":" + glue::jsonList(out_) + ",\"from\":" + glue::jsonList(from_) + "}";
    steps_.clear();
    return offered_;
  }

  static double ms(std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
  }
  // This question's milliseconds, and how the last kTimed questions' spread (compute/spread.hpp):
  // {"this":MS,"recent":{"asks","mean","p50","p90","p99","slowest"}}.
  std::string timed(double ms) {
    recent_.push_back(ms);
    if (recent_.size() > kTimed) recent_.erase(recent_.begin());
    const compute::Spread s = compute::spread(recent_);
    auto num = [](double x) { return std::to_string(static_cast<long>(x + 0.5)); };
    return "{\"this\":" + num(ms) + ",\"recent\":{\"asks\":" + std::to_string(recent_.size()) + ",\"mean\":" + num(s.mean) +
           ",\"p50\":" + num(s.p50) + ",\"p90\":" + num(s.p90) + ",\"p99\":" + num(s.p99) + ",\"slowest\":" + num(s.most) + "}}";
  }

  // One step per question to try: the store's own (<repo>.questions) it still answers, under their labels; for a
  // store that names none, the samples it answers confidently (the question's key recovers the answer from a fact).
  void plan(const std::vector<std::string>& f) {
    planned_ = true;
    if (!engine_) return;
    auto offer = [this](const std::string& q, const std::string& label) {
      if (std::find(out_.begin(), out_.end(), q) != out_.end()) return;
      out_.push_back(q), from_.push_back(label);
    };
    std::vector<std::string> own = glue::linesBeside(repo_, ".questions");
    if (own.size() > kOwnQuestions) own.resize(kOwnQuestions);
    for (const auto& l : own) {
      const auto tab = l.find('\t');
      const std::string label = tab == std::string::npos ? "" : glue::oneLine(l.substr(0, tab));
      const std::string q = glue::oneLine(tab == std::string::npos ? l : l.substr(tab + 1));
      if (!q.empty()) steps_.push_back([this, offer, q, label] { if (engine_->answer(q, 1).found) offer(q, label); });
    }
    if (!own.empty()) return;
    for (std::size_t i = 1; i < f.size(); ++i) {
      const std::string q = glue::oneLine(f[i]);
      if (q.empty()) continue;
      steps_.push_back([this, offer, q] {
        const synstore::Answer a = engine_->answer(q, 1);
        if (a.found && a.confident && names(a.source, q)) offer(q, "");
      });
    }
  }

 private:
  std::string repo_;
  std::unique_ptr<synstore::Session> engine_;
  std::string offered_;
  bool planned_ = false;
  std::vector<std::function<void()>> steps_;
  std::size_t next_ = 0;
  std::vector<std::string> out_, from_;
  std::vector<double> recent_;
};

std::string argOf(int argc, char** argv, const std::string& name, std::vector<std::string>* rest = nullptr) {
  std::string v;
  for (int i = 2; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == name && i + 1 < argc) v = argv[++i];
    else if (rest) rest->push_back(a);
  }
  return v;
}

int chat(const std::string& repo) {
  std::string err;
  std::unique_ptr<Store> st = Store::open(repo, &err);
  std::unique_ptr<synstore::Session> engine;
  try {
    if (st) engine = st->session();   // a branch of another format refused, saying so -- never served as an empty one
  } catch (const std::exception& e) {
    err = e.what();
  }
  if (!engine) {
    std::cerr << "synaptic chat: " << err << "\n";
    return 1;
  }
  const std::string serve = st->serve_branch();
  bool knows = false;
  uint64_t nodes = 0;
  for (const auto& b : st->stat())
    if (b.name == serve) knows = synaptic::knowledge::readable(b.codec);
  if (knows) nodes = st->parts(serve);   // the concepts the store keeps (each shard's capsules, by their first lines alone)
  Chat c(knows ? std::move(engine) : nullptr, repo);
  std::cout << "{\"ready\":true,\"store\":\"" << (knows ? serve : std::string("none")) << "\",\"nodes\":" << nodes << "}"
            << std::endl;
  for (std::string l; std::getline(std::cin, l);) {
    while (!l.empty() && (l.back() == '\r' || l.back() == '\n')) l.pop_back();
    const auto f = fields(l);
    if (f[0] == "close") break;
    try {
      if (f[0] == "ask") std::cout << c.ask(f) << std::endl;
      else if (f[0] == "suggested") std::cout << c.suggested(f) << std::endl;
      else std::cout << "{\"error\":" << glue::jsonText("unknown request: " + f[0]) << "}" << std::endl;
    } catch (const std::exception& e) {
      std::cout << "{\"error\":" << glue::jsonText(e.what()) << "}" << std::endl;
    }
  }
  return 0;
}

int info(const std::string& repo) {
  std::string err;
  std::unique_ptr<Store> st = Store::open(repo, &err);
  if (!st) {
    std::cout << "{\"enabled\":false,\"error\":" << glue::jsonText(err) << "}" << std::endl;
    return 1;
  }
  const std::string serve = st->serve_branch();
  uint64_t nodes = 0;
  std::string codec;
  for (const auto& b : st->stat())
    if (b.name == serve && b.present) codec = b.codec;
  nodes = st->parts(serve);   // the concepts the store keeps (each shard's capsules, by their first lines; no count kept)
  std::vector<std::string> files;
  for (const auto& n : glue::linesBeside(repo, ".ingested"))
    if (std::find(files.begin(), files.end(), n) == files.end()) files.push_back(n);
  std::cout << "{\"enabled\":true,\"nodes\":" << nodes << ",\"branch\":\"" << serve << "\",\"codec\":" << glue::jsonText(codec)
            << ",\"files\":" << glue::jsonList(files) << "}" << std::endl;
  return 0;
}

int upload(const std::string& repo) {
  std::vector<std::string> paragraphs;
  std::string cur;
  for (std::string l; std::getline(std::cin, l);) {
    if (l.find_first_not_of(" \t\r\f\v") == std::string::npos) {
      if (!glue::oneLine(cur).empty()) paragraphs.push_back(glue::oneLine(cur));
      cur.clear();
    } else {
      cur += " " + l;
    }
  }
  if (!glue::oneLine(cur).empty()) paragraphs.push_back(glue::oneLine(cur));
  if (!paragraphs.empty()) {
    std::string err;
    std::unique_ptr<Store> st = Store::open(repo, &err);
    if (!st) {
      std::cerr << "synaptic upload: " << err << "\n";
      return 1;
    }
    // one document, one record: its facts, its text kept nowhere, no name kept for it
    std::string text;
    for (const auto& p : paragraphs) text += (text.empty() ? "" : "\n") + p;
    auto ing = st->ingest(true);
    ing->append({"", text});
    ing->finish();
  }
  std::cout << "{\"paragraphs\":" << paragraphs.size() << "}" << std::endl;
  return 0;
}

}  // namespace

std::string glue::beside(const std::string& repo, const std::string& ext) {
  std::string base = repo;
  while (!base.empty() && base.back() == '/') base.pop_back();
  return base + ext;
}
std::vector<std::string> glue::linesBeside(const std::string& repo, const std::string& ext) {
  std::vector<std::string> out;
  std::ifstream in(beside(repo, ext));
  for (std::string l; std::getline(in, l);) {
    while (!l.empty() && std::isspace(static_cast<unsigned char>(l.back()))) l.pop_back();
    std::size_t s = 0;
    while (s < l.size() && std::isspace(static_cast<unsigned char>(l[s]))) ++s;
    if (s < l.size()) out.push_back(l.substr(s));
  }
  return out;
}

int synaptic_chat_main(int argc, char** argv) {
  const std::string repo = argOf(argc, argv, "--local");
  const std::string cmd = argv[1];
  if (repo.empty()) {
    std::cerr << "usage: synaptic chat | info | upload --local REPO\n";
    return 2;
  }
  if (cmd == "chat") return chat(repo);
  if (cmd == "info") return info(repo);
  return upload(repo);
}
