// experiments/heads.cpp -- skills extracted from source as qecga programs that start from a meaning head (the owner,
// 2026-11-24), beside the engine and never part of it. The LLM way of extracting a skill, each step in qecga:
//
//   examples      facts "s v o": pairs of meaning heads (a concept's whole capsule multivector, settled from its facts)
//   the shared    adaptive, per relation: a fact joins a skill where the skill, its versor added, still carries the
//   transform     subject's head into the object's cap; else it opens one. The versor: the normalized sum of the
//                 facts' rotors (no loss, no fitting)
//   the program   qecga instructions: OP_CONSTRAIN (its domain), OP_BIVECTOR_EXP (its versor's plane and angle),
//                 OP_EXP_DILATE (a contraction toward one object's cap, where every fact leads to that object)
//   when it       its domain cap: the sphere its subjects' heads lie in -- it runs only on a head inside it
//   applies
//   what it       its codomain cap: the sphere its carried points lie in
//   makes
//   the check     every fact it was extracted from must land in its object's cap; a fact that does not is split off
//                 into a skill of its own
//   confidence    never a count: how deep the carried head lands in a cap (the cap test's value)
//   composition   a program whose codomain meets another's domain chains with it (V2 V1), kept where a chain of the
//                 source's facts passes through it
//   retrieval     by incidence only: the skills whose domain cap holds the question's head
//
//   heads STORE QS.tsv OUT.tsv        QS: set<TAB>question<TAB>gold; OUT: question<TAB>gold<TAB>answer
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "qecga/live.hpp"
#include "qecga/answer.hpp"
#include "synstore/git_store.hpp"

using namespace qecga;
using namespace qecga::live;
namespace en = synaptic::english;

namespace {
}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) return std::fprintf(stderr, "usage: heads STORE QS.tsv OUT.tsv\n"), 2;
  std::string err;
  auto git = synstore::GitStore::open(argv[1], "", &err);
  if (!git) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
  Kept kept(git.get(), "main");
  std::vector<Entry> es;
  git->readAll("main", kCapsDir, [&](const std::string&, std::string_view b) {
    Entry e;
    if (parseBlob(std::string(b), e)) es.push_back(std::move(e));
  }, &err);
  std::map<std::uint16_t, MV> fileVerbs;
  {
    std::string b;
    if (git->readBlob("main", kVerbsPath, &b, &err)) {
      std::istringstream in(b);
      for (std::string l; std::getline(in, l);) {
        const auto f = fieldsOf(l);
        if (f.size() < 2) continue;
        MV U;
        std::istringstream cs(f[1]);
        for (double& c : U.c) {
          std::string v;
          cs >> v;
          c = std::strtod(v.c_str(), nullptr);
        }
        fileVerbs[std::uint16_t(std::stoul(f[0]))] = U;
      }
    }
  }
  std::fprintf(stderr, "%zu settled verbs read\n", fileVerbs.size());
  // a concept's senses, where the dense store parts it (dense mode): its base capsule's key -> its senses' keys
  std::unordered_map<std::uint64_t, std::vector<std::uint64_t>> senseOf;
  // the answering, on any set of heads with its verbs' versors: the whole store as settled, or the region of the dense
  // store one question opens, settled on its own
  const auto solve = [&](std::vector<Entry>& es, std::map<std::uint16_t, MV>& verbV, const std::vector<std::string>& lines, std::ostream& out) {
    for (const std::string& line : lines) {
      std::stringstream ss(line);
      std::string set, q, gold;
      std::getline(ss, set, '\t'), std::getline(ss, q, '\t'), std::getline(ss, gold, '\t');
      std::string said = answering::solveOne(es, verbV, kept, q, senseOf);
      for (char& c : said) if (c == '\t' || c == '\n') c = ' ';
      out << q << '\t' << gold << '\t' << said << '\n';
    }
  };

  std::vector<std::string> lines;
  {
    std::ifstream qs(argv[2]);
    for (std::string l; std::getline(qs, l);) lines.push_back(l);
  }
  std::ofstream out(argv[3]);
  const bool dense = argc > 4 && std::string(argv[4]) == "dense";
  if (!dense) {
    solve(es, fileVerbs, lines, out);
    return 0;
  }
  // the dense store translated into capsule space, dynamically: for each question, the region its concepts open --
  // the concepts it names and every concept within two facts of them, either way -- settled on its own (the owner's
  // settled placement, on the region), its skills built there, the question answered there
  std::unordered_map<std::uint64_t, std::size_t> idx;
  for (std::size_t i = 0; i < es.size(); ++i) idx[es[i].cap.id] = i;
  std::vector<std::vector<std::size_t>> ins(es.size());
  for (std::size_t i = 0; i < es.size(); ++i)
    for (const auto& [p, o, pol] : es[i].out)
      if (idx.count(o)) ins[idx[o]].push_back(i);
  // a concept's senses, by incidence (the engine's own parting, live::partSenses), where the store is not settled yet
  {
    const auto made = partSenses(es, kept.pred("kind", "", false), stderr);
    for (const Sense& m : made) senseOf[m.of].push_back(m.id);
    idx.clear();
    for (std::size_t i = 0; i < es.size(); ++i) idx[es[i].cap.id] = i;
    ins.assign(es.size(), {});
    for (std::size_t i = 0; i < es.size(); ++i)
      for (const auto& [p, o, pol] : es[i].out)
        if (idx.count(o)) ins[idx[o]].push_back(i);
  }
  const std::size_t hops = argc > 5 ? std::stoul(argv[5]) : 2;
  for (const std::string& line : lines) {
    std::stringstream ss(line);
    std::string set, q;
    std::getline(ss, set, '\t'), std::getline(ss, q, '\t');
    std::string said_ = " ";
    for (const auto& w : en::sentencesOf(q))
      for (const auto& x : w) said_ += en::singular(lowered(x)) + " ";
    const auto says = [&](const std::string& label) {   // a concept the question names, wherever it stands in it
      std::string f;
      for (const auto& w : en::sentencesOf(label))
        for (const auto& x : w) f += (f.empty() ? "" : " ") + en::singular(lowered(x));
      return !f.empty() && !en::Grammar::functionWords().count(f) && said_.find(" " + f + " ") != std::string::npos;
    };
    std::set<std::size_t> region;
    std::vector<std::size_t> front;
    const auto start = [&](std::size_t i) { if (region.insert(i).second) front.push_back(i); };
    // every concept the question names, wherever it stands in it (not only where a read starts): the region opens from
    // all of them, so every part of the question brings its facts
    {
      std::vector<std::string> ws;
      for (const auto& w : en::sentencesOf(q))
        for (const auto& x : w) ws.push_back(en::singular(lowered(x)));
      for (std::size_t i = 0; i < ws.size(); ++i)
        for (std::size_t n = 1; n <= 4 && i + n <= ws.size(); ++n) {
          std::string ph;
          for (std::size_t k = 0; k < n; ++k) ph += (k ? " " : "") + ws[i + k];
          if (en::Grammar::functionWords().count(ph)) continue;
          if (const auto* ls = kept.word(ws[i + n - 1]))
            for (const WordLine& l : *ls)
              if (lowered(l.phrase) == ph && idx.count(l.id)) start(idx[l.id]);
        }
    }
    for (const en::Ask& x : en::asksOf(q))
      for (const std::string* w : {&x.known, &x.knownLemma})
        if (const auto* ls = kept.word(lowered(lastWord(*w))))
          for (const WordLine& l : *ls)
            if (lowered(l.phrase) == lowered(*w) && idx.count(l.id)) {
              start(idx[l.id]);
              // its senses: those whose facts relate it to a concept the question names (incidence with the question);
              // every sense where the question names none of theirs
              const auto it = senseOf.find(l.id);
              if (it == senseOf.end()) continue;
              std::vector<std::size_t> met;
              for (std::uint64_t sid : it->second) {
                bool m = false;
                for (const auto& [p, o, pol] : es[idx[sid]].out) m = m || (idx.count(o) && says(es[idx[o]].cap.label));
                for (std::size_t j : ins[idx[sid]]) m = m || says(es[j].cap.label);
                if (m) met.push_back(idx[sid]);
              }
              if (met.empty())
                for (std::uint64_t sid : it->second) met.push_back(idx[sid]);
              for (std::size_t j : met) start(j);
            }
    for (std::size_t h = 0; h < hops; ++h) {
      std::vector<std::size_t> next;
      for (std::size_t i : front) {
        for (const auto& [p, o, pol] : es[i].out)
          if (idx.count(o) && region.insert(idx[o]).second) next.push_back(idx[o]);
        for (std::size_t j : ins[i])
          if (region.insert(j).second) next.push_back(j);
      }
      front = std::move(next);
    }
    std::vector<Entry> local;
    std::unordered_set<std::uint64_t> in;
    for (std::size_t i : region) in.insert(es[i].cap.id);
    for (std::size_t i : region) {
      Entry e = es[i];
      std::erase_if(e.out, [&](const auto& f) { return !in.count(std::get<1>(f)); });
      local.push_back(std::move(e));
    }
    std::map<std::uint16_t, MV> localVerbs;
    settleIn(local, &localVerbs);
    std::fprintf(stderr, "region: %zu heads for %s\n", local.size(), q.substr(0, 60).c_str());
    solve(local, localVerbs, {line}, out);
  }
  return 0;
}
