// synaptic's knowledge engine as a command (synaptic/knowledge.hpp), over a store on disk. One JSON line per
// session request (synstore/wire.hpp).
//
//   ingest [--local-branch] [--mark KEY] [FILE]  records ("title<TAB>text" per line) from FILE or stdin into main -- or local
//                                       with --local-branch -- the text read, the title never; a line "\x1e<position>" (distill
//                                       --marks) is a mark: with --mark, committed at p/<KEY> with the records before it
//   session                             {"ready":true}, then TAB-delimited requests, one JSON line each
//   serve [QUERY...]                    answer QUERY, or questions from stdin
//   stat                                the branches, their document counts and formats
//   size                                the served capsule: its bytes against its bound and against the text read,
//                                       concepts, operators, facts, the names grouped, its space and bits
//   capsule                             the served capsule's facts as the language writes them, a statement a line
//   facts                               the served capsule's facts, one per line: id, the fact in its own words
//   compact                             the store as its knowledge alone: no history, one pack
//   upgrade                             a store of an earlier segment format indexed, to be read concept by concept
//   settle                              every head built from what is said of it (qecga/live.hpp settle)
//   witness +|- HEXID QUESTION...       the answer HEXID accepted (+: its fact kept) or rejected (-: its denial)
//   judge                               "question<TAB>gold<TAB>answer" per line from stdin: the answer judged by meaning
//                                       against the gold, one JSON line each (qecga/live.hpp, Session::judge)
//   words                               the English program's function words, one per line
// Every command but words takes --local <repo>. Built as `synaptic-engine` (SYNAPTIC_ENGINE_MAIN; without it, its
// main is `synaptic_engine_main`, for a binary that embeds it).
#include <atomic>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "parallel.hpp"
#include "qecga/live.hpp"
#include "synaptic/knowledge.hpp"
#include "synaptic/english.hpp"
#include "synstore/wire.hpp"

namespace {

using synaptic::knowledge::Store;

constexpr const char* kUsage =
    "synaptic knowledge -- the engine over a store of capsules\n"
    "usage: <command> --local <repo>\n"
    "  ingest [--local-branch] [--mark KEY] [FILE] | session | serve [QUERY...] | stat | size | facts | compact | upgrade | settle |\n"
    "  capsule |\n"
    "  witness +|- HEXID QUESTION... | judge | walk | require | meet | agentwalk | words\n";

struct Args {
  std::string command;
  std::map<std::string, std::string> opt;
  std::set<std::string> flag;
  std::vector<std::string> pos;
};
Args parse(int argc, char** argv) {
  static const std::set<std::string> valued = {"--local", "--mark"};
  Args a;
  if (argc > 1) a.command = argv[1];
  for (int i = 2; i < argc; ++i) {
    const std::string t = argv[i];
    if (t.rfind("--", 0) == 0) {
      if (valued.count(t) && i + 1 < argc) a.opt[t] = argv[++i];
      else a.flag.insert(t);
    } else {
      a.pos.push_back(t);
    }
  }
  return a;
}
std::string opt(const Args& a, const std::string& k) {
  const auto it = a.opt.find(k);
  return it == a.opt.end() ? std::string() : it->second;
}
std::unique_ptr<Store> open(const Args& a) {
  std::string err;
  auto s = Store::open(opt(a, "--local"), &err);
  if (!s) throw std::runtime_error("open failed: " + err);
  return s;
}

int ingest(const Args& a) {
  auto store = open(a);
  const bool local = a.flag.count("--local-branch") > 0;
  const std::string mark = opt(a, "--mark");   // the key the input's marks are committed under (p/<key>)
  auto ing = store->ingest(local);
  // The input read on while a batch is learned and kept, so what feeds it (distill) never waits on a full pipe: lines
  // held in a ring between the reader and the ingest -- each index an atomic only its side moves, each side spinning
  // while the ring is full or empty. No lock.
  struct Ring {
    std::ifstream file;
    std::istream* in = &std::cin;
    std::vector<std::string> slot = std::vector<std::string>(16384);
    std::atomic<std::size_t> head{0}, tail{0};   // read up to head, written up to tail
    std::atomic<bool> done{false};
  };
  auto ring = std::make_shared<Ring>();
  if (!a.pos.empty()) {
    ring->file.open(a.pos.front());
    if (!ring->file) {
      std::fprintf(stderr, "cannot open %s\n", a.pos.front().c_str());
      return 1;
    }
    ring->in = &ring->file;
  }
  std::thread([ring] {
    Ring& r = *ring;
    for (std::string line; std::getline(*r.in, line);) {
      if (line.empty()) continue;
      const std::size_t t = r.tail.load(std::memory_order_relaxed);
      compute::spin([&] { return t - r.head.load(std::memory_order_acquire) < r.slot.size(); });
      r.slot[t % r.slot.size()] = std::move(line);
      r.tail.store(t + 1, std::memory_order_release);
    }
    r.done.store(true, std::memory_order_release);
  }).detach();
  std::size_t n = 0;
  for (Ring& r = *ring;;) {
    const std::size_t h = r.head.load(std::memory_order_relaxed);
    bool end = false;
    compute::spin([&] {
      if (r.tail.load(std::memory_order_acquire) > h) return true;
      return end = r.done.load(std::memory_order_acquire) && r.tail.load(std::memory_order_acquire) == h;
    });
    if (end) break;
    const std::string line = std::move(r.slot[h % r.slot.size()]);
    r.head.store(h + 1, std::memory_order_release);
    if (line[0] == '\x1e') {   // a mark: how far the source is in, committed with the records before it
      if (!mark.empty()) Store::mark(*ing, mark, line.substr(1));
      continue;
    }
    const auto tab = line.find('\t');
    ing->append(tab == std::string::npos ? synstore::Record{"", line} : synstore::Record{line.substr(0, tab), line.substr(tab + 1)});
    ++n;
  }
  ing->finish();
  std::fprintf(stderr, "ingested %zu record(s) into %s\n", n, local ? "local" : "main");
  return 0;
}
int judge(const Args& a) {
  auto store = open(a);
  auto own = store->session();
  auto* s = dynamic_cast<qecga::live::Session*>(own.get());
  if (!s) {
    std::fprintf(stderr, "judge: the store holds no capsules to judge by\n");
    return 1;
  }
  const auto list = [](const std::vector<std::string>& v) {
    std::string out = "[";
    for (std::size_t i = 0; i < v.size(); ++i) out += (i ? "," : "") + synstore::jsonStr(v[i]);
    return out + "]";
  };
  for (std::string line; std::getline(std::cin, line);) {
    const auto t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
    if (t2 == std::string::npos) {
      std::printf("{\"error\":\"want question<TAB>gold<TAB>answer\"}\n");
      continue;
    }
    const auto j = s->judge(line.substr(0, t1), line.substr(t1 + 1, t2 - t1 - 1), line.substr(t2 + 1));
    std::printf("{\"meaning\":%s,\"said\":%s,\"answered\":%s,\"gold\":%s}\n", synstore::jsonStr(j.meaning).c_str(),
                synstore::jsonStr(j.said).c_str(), list(j.answered).c_str(), list(j.gold).c_str());
    std::fflush(stdout);
  }
  return 0;
}
int session(const Args& a) {
  auto store = open(a);
  synaptic::knowledge::Protocol p(store->session());
  std::printf("{\"ready\":true}\n");
  std::fflush(stdout);
  std::string line, out;
  while (std::getline(std::cin, line) && !(out = p.respond(line)).empty()) {
    std::printf("%s\n", out.c_str());
    std::fflush(stdout);
  }
  return 0;
}
int serve(const Args& a) {
  auto store = open(a);
  auto s = store->session();
  const auto answer = [&](const std::string& q) {
    if (q.empty()) return;
    const synstore::Answer ans = s->answer(q, 8);
    std::printf("# query: %s\n", q.c_str());
    for (const auto& act : ans.support) std::printf("%.6f\t%s\n", act.energy, synstore::hex16(act.node).c_str());
    if (ans.found) std::printf("= %s%s\n", ans.phrase.c_str(), ans.confident ? "" : "  (uncertain)");
    std::fflush(stdout);
  };
  if (!a.pos.empty()) {
    std::string q;
    for (const auto& w : a.pos) q += (q.empty() ? "" : " ") + w;
    answer(q);
  } else {
    for (std::string line; std::getline(std::cin, line);) answer(line);
  }
  return 0;
}
int stat(const Args& a) {
  auto store = open(a);
  std::printf("store: %s\n", opt(a, "--local").c_str());
  for (const auto& b : store->stat()) {
    if (!b.present) std::printf("  %-20s (absent)\n", b.name.c_str());
    else
      std::printf("  %-20s tip=%.12s  codec=%s\n", b.name.c_str(), b.tip.c_str(),
                  b.codec.empty() ? "(none)" : b.codec.c_str());
  }
  return 0;
}
int size(const Args& a) {
  auto store = open(a);
  const std::string b = store->serve_branch();
  const auto s = store->summary(b);
  std::printf("%s: %llu bytes: %llu concepts (+%llu names read as one), "
              "%llu operators, %llu facts, %llu definitions; %d dimensions, %d bits a coordinate, %llu caps wider than a point\n",
              b.c_str(), (unsigned long long)s.bytes, (unsigned long long)s.concepts, (unsigned long long)s.aliases,
              (unsigned long long)s.operators, (unsigned long long)s.facts, (unsigned long long)s.definitions, s.qubits ? 1 << s.qubits : 0,
              s.bits, (unsigned long long)s.wide);
  return 0;
}
int capsuleSource(const Args& a) {
  auto store = open(a);
  for (const auto& line : store->program(store->serve_branch())) std::printf("%s\n", line.c_str());
  return 0;
}
int walk(const Args& a) {   // question<TAB>gold per line: the walk that reaches the gold (Session::walk), one JSON line each
  auto store = open(a);
  auto own = store->session();
  auto* s = dynamic_cast<qecga::live::Session*>(own.get());
  if (!s) return 1;
  for (std::string line; std::getline(std::cin, line);) {
    const auto t = line.find('\t');
    if (t == std::string::npos) continue;
    std::printf("%s\n", s->walk(line.substr(0, t), line.substr(t + 1)).c_str());
    std::fflush(stdout);
  }
  return 0;
}
int require(const Args& a) {   // question<TAB>gold per line: the operator the question needs (Session::require)
  auto store = open(a);
  auto own = store->session();
  auto* s = dynamic_cast<qecga::live::Session*>(own.get());
  if (!s) return 1;
  for (std::string line; std::getline(std::cin, line);) {
    const auto t = line.find('\t');
    if (t == std::string::npos) continue;
    std::printf("%s\n", s->require(line.substr(0, t), line.substr(t + 1)).c_str());
    std::fflush(stdout);
  }
  return 0;
}
int meet(const Args& a) {   // question<TAB>gold per line: the multi-directional gap's meet (Session::meet); --by-verb
  auto store = open(a);
  auto own = store->session();
  auto* s = dynamic_cast<qecga::live::Session*>(own.get());
  if (!s) return 1;
  const bool byVerb = std::getenv("MEET_BY_VERB") != nullptr;
  for (std::string line; std::getline(std::cin, line);) {
    const auto t = line.find('\t');
    if (t == std::string::npos) continue;
    std::printf("%s\n", s->meet(line.substr(0, t), line.substr(t + 1), byVerb).c_str());
    std::fflush(stdout);
  }
  return 0;
}
int agentwalk(const Args& a) {   // question<TAB>gold per line: the multi-directional walk by agents (Session::agentWalk)
  auto store = open(a);
  auto own = store->session();
  auto* s = dynamic_cast<qecga::live::Session*>(own.get());
  if (!s) return 1;
  const std::uint32_t most = std::getenv("WALK_STEPS") ? std::uint32_t(std::atoi(std::getenv("WALK_STEPS"))) : 3;
  for (std::string line; std::getline(std::cin, line);) {
    const auto t = line.find('\t');
    if (t == std::string::npos) continue;
    std::printf("%s\n", s->agentWalk(line.substr(0, t), line.substr(t + 1), most).c_str());
    std::fflush(stdout);
  }
  return 0;
}
int facts(const Args& a) {
  auto store = open(a);
  for (const auto& f : store->listed(store->serve_branch())) std::printf("%s\t%s\n", synstore::hex16(f.id).c_str(), f.said.c_str());
  return 0;
}

}  // namespace

int synaptic_engine_main(int argc, char** argv) {
  const Args a = parse(argc, argv);
  if (a.command.empty() || a.command == "help" || a.command == "--help" || a.command == "-h") {
    std::fputs(kUsage, stderr);
    return a.command.empty() ? 1 : 0;
  }
  if (a.command == "words") {
    const std::set<std::string> sorted(synaptic::english::Grammar::functionWords().begin(), synaptic::english::Grammar::functionWords().end());
    for (const auto& w : sorted) std::printf("%s\n", w.c_str());
    return 0;
  }
  if (opt(a, "--local").empty()) {
    std::fprintf(stderr, "error: --local <repo> is required\n");
    return 1;
  }
  try {
    if (a.command == "ingest") return ingest(a);
    if (a.command == "session") return session(a);
    if (a.command == "judge") return judge(a);
    if (a.command == "serve") return serve(a);
    if (a.command == "stat") return stat(a);
    if (a.command == "size") return size(a);
    if (a.command == "facts") return facts(a);
    if (a.command == "walk") return walk(a);
    if (a.command == "require") return require(a);
    if (a.command == "meet") return meet(a);
    if (a.command == "agentwalk") return agentwalk(a);
    if (a.command == "capsule") return capsuleSource(a);
    if (a.command == "compact") return open(a)->compact(), 0;
    if (a.command == "upgrade") return open(a)->upgrade(), 0;
    if (a.command == "settle") return open(a)->settle(), 0;
    if (a.command == "witness") {
      if (a.pos.size() < 3 || (a.pos[0] != "+" && a.pos[0] != "-")) throw std::runtime_error("witness: +|- HEXID QUESTION...");
      std::string q;
      for (std::size_t i = 2; i < a.pos.size(); ++i) q += (q.empty() ? "" : " ") + a.pos[i];
      open(a)->witness(q, std::stoull(a.pos[1], nullptr, 16), a.pos[0] == "+");
      return 0;
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
  std::fprintf(stderr, "unknown command: %s\n", a.command.c_str());
  std::fputs(kUsage, stderr);
  return 1;
}

#if defined(SYNAPTIC_ENGINE_MAIN)
int main(int argc, char** argv) { return synaptic_engine_main(argc, argv); }
#endif
