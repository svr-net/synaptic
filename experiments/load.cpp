// experiments/load.cpp -- skills written by hand into a store (the owner, 2026-11-24: Claude extracts the skills from the
// source and writes them in qecga form), beside the engine and never part of it. Each line a fact -- subject, verb (its
// base), role (a preposition, or none), object, polarity (0, or pi for a denial) -- written as the engine's ingest
// writes what it reads: each concept's head made once, each fact an operator under its verb, role and polarity.
//
//   load STORE FACTS.tsv
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "qecga/live.hpp"
#include "synstore/git_store.hpp"

using namespace qecga::live;

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: load STORE FACTS.tsv\n"), 2;
  std::string err;
  auto git = synstore::GitStore::open(argv[1], "", &err);
  if (!git) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
  Kept kept(git.get(), "main");
  std::ifstream in(argv[2]);
  std::size_t n = 0;
  for (std::string line; std::getline(in, line);) {
    std::stringstream ss(line);
    std::string s, v, r, o, pol;
    std::getline(ss, s, '\t'), std::getline(ss, v, '\t'), std::getline(ss, r, '\t'), std::getline(ss, o, '\t'), std::getline(ss, pol, '\t');
    if (s.empty() || v.empty() || o.empty()) continue;
    const std::uint64_t si = kept.make(s, lastWord(s), s).cap.id, oi = kept.make(o, lastWord(o), o).cap.id;
    kept.add(si, kept.pred(v, r, true), oi, pol.empty() ? 0.0 : std::stod(pol));
    ++n;
  }
  std::vector<synstore::GitStore::Put> puts = kept.puts();
  if (!present(*git, "main")) puts.push_back({kCodecPath, kCodec});
  if (!git->commit("main", puts, {}, "load: skills written in qecga form", nullptr, &err)) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
  std::fprintf(stderr, "load: %zu facts\n", n);
  return 0;
}
