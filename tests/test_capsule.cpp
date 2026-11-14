// The unit of knowledge (capsule/capsule.hpp, capsule/kept.hpp):
//   * a capsule comes back from its bytes as it went, and from the store's branch;
//   * the same meaning said in another order is the same capsule, byte for byte -- names sorted, facts grouped by
//     concept, every index moved with its name;
//   * it holds names and facts and nothing else: no point, no cap, no sphere (the geometry follows from them);
//   * bytes that are not a whole capsule -- cut short, a count past what is there, an index past what it names, a name
//     or fact twice (an alias a concept's own name too), anything after the end -- are refused, and what was read
//     into stays as it was;
//   * grouped by meaning: the names read as another's (aliases) come back read as it.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "capsule/kept.hpp"

static int fails = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++fails;                                                    \
    }                                                             \
  } while (0)

namespace {

// A capsule of `facts` (subject, operator, object names), said in the order given.
capsule::Capsule made(const std::vector<std::array<const char*, 3>>& facts) {
  capsule::Capsule c;
  std::map<std::string, std::uint32_t> named, op;
  const auto place = [&](std::map<std::string, std::uint32_t>& m, std::vector<std::string>& names, const std::string& n, bool isConcept) {
    if (auto it = m.find(n); it != m.end()) return it->second;
    const std::uint32_t at = std::uint32_t(names.size());
    names.push_back(n), m[n] = at;
    if (isConcept) c.said.push_back(n == "fleming" ? "Alexander Fleming" : "");
    return at;
  };
  for (const auto& [s, v, o] : facts) {
    capsule::Fact f;
    f.s = place(named, c.concepts, s, true), f.o = place(named, c.concepts, o, true), f.n = 1;
    f.turn[0].part = place(op, c.operators, v, false);
    c.facts.push_back(f);
  }
  c.definitions["cure"] = {{{op.at("kill"), false}}, {{op.at("cause"), false}}};
  return c;
}

}  // namespace

int main() {
  const std::vector<std::array<const char*, 3>> said = {
      {"penicillin", "kill", "bacteria"}, {"bacteria", "cause", "infection"}, {"fleming", "discover", "penicillin"}, {"mould", "make", "penicillin"}};
  auto other = said;
  std::reverse(other.begin(), other.end());
  capsule::Capsule a = made(said), b = made(other);
  capsule::canonical(a), capsule::canonical(b);
  const std::string bytes = capsule::encode(a);
  CHECK(bytes == capsule::encode(b));   // another order, the same capsule
  CHECK(std::is_sorted(a.concepts.begin(), a.concepts.end()) && std::is_sorted(a.operators.begin(), a.operators.end()));
  for (std::size_t i = 1; i < a.facts.size(); ++i) CHECK(a.facts[i - 1].s <= a.facts[i].s);   // grouped by concept
  {
    capsule::Capsule back;
    CHECK(capsule::decode(bytes, back));
    CHECK(capsule::encode(back) == bytes);
    const auto f = std::find(back.concepts.begin(), back.concepts.end(), "fleming") - back.concepts.begin();
    CHECK(back.said[std::size_t(f)] == "Alexander Fleming");
    CHECK(back.definitions.at("cure").size() == 2);
  }
  // broken bytes refused, and what was read into kept as it was
  {
    capsule::Capsule into = a;
    const std::string was = capsule::encode(into);
    int refused = 0, tried = 0;
    const auto refuse = [&](const std::string& bad) {
      ++tried;
      if (!capsule::decode(bad, into)) ++refused;
      CHECK(capsule::encode(into) == was);
    };
    for (std::size_t n = 0; n < bytes.size(); n += 7) refuse(bytes.substr(0, n));   // cut short
    refuse(bytes + "x");                                                           // something after it
    std::string big = bytes;
    big.replace(5, 1, std::string("\x80\x80\x80\x80\x80\x20", 6));   // the concepts' count (a varint after the magic): 2^40
    refuse(big);
    std::mt19937_64 rng(3);
    for (int k = 0; k < 400; ++k) {   // a byte changed anywhere: decoded whole, or refused -- never anything else
      std::string bad = bytes;
      bad[rng() % bad.size()] ^= char(1 + rng() % 255);
      capsule::Capsule out;
      if (capsule::decode(bad, out)) {
        for (const auto& fact : out.facts) CHECK(fact.s < out.concepts.size() && fact.o < out.concepts.size());
      }
    }
    CHECK(refused == tried);
  }
  // meaning only: the bytes are the names and the facts -- a point of 64 coordinates a concept would not fit in them
  CHECK(bytes.size() < a.concepts.size() * 64);
  // grouped by meaning: names read as another's
  {
    capsule::Capsule c = a;
    c.aliases = {{"microbe", 0}, {"germ", 0}};
    capsule::canonical(c);
    CHECK(c.aliases.front().first == "germ");   // sorted
    {
      const std::string packed = capsule::encode(c);
      capsule::Capsule back;
      CHECK(capsule::decode(packed, back));
      CHECK(back.aliases == c.aliases && back.facts.size() == c.facts.size());
      CHECK(capsule::encode(back) == packed);   // read and kept again: the same bytes
    }
    // an alias that is a concept's own name, or names one not there: refused
    capsule::Capsule bad = c;
    bad.aliases = {{"bacteria", 0}};
    capsule::Capsule out;
    CHECK(!capsule::decode(capsule::encode(bad), out));
    bad.aliases = {{"germ", 99}};
    CHECK(!capsule::decode(capsule::encode(bad), out));
  }
  // kept on a branch of the store, and read back
  {
    const std::string dir = (std::filesystem::temp_directory_path() / "capsule-kept-test").string();
    std::filesystem::remove_all(dir);
    std::string err;
    auto git = synstore::GitStore::open(dir, "", &err);
    CHECK(git != nullptr);
    if (git) {
      capsule::Capsule none;
      CHECK(!capsule::kept(*git, "main") && !capsule::read(*git, "main", none, &err));
      CHECK(capsule::write(*git, "main", b, "the capsule", &err));
      CHECK(capsule::kept(*git, "main"));
      capsule::Capsule back;
      CHECK(capsule::read(*git, "main", back, &err));
      CHECK(capsule::encode(back) == bytes);
    }
    std::filesystem::remove_all(dir);
  }
  // segments: a capsule split by its facts' subjects and merged back is the same capsule; written a segment a time, the
  // store merges as its levels fill and keeps each fact once; a store kept as one blob is read, and turned into a
  // segment at the first write
  {
    std::vector<capsule::Capsule> parts = capsule::split(a);
    std::size_t facts = 0;
    for (const auto& part : parts) facts += part.facts.size();
    CHECK(facts == a.facts.size());
    CHECK(capsule::encode(capsule::merged(parts)) == bytes);
    const std::string dir = (std::filesystem::temp_directory_path() / "capsule-segments-test").string();
    std::filesystem::remove_all(dir);
    std::string err;
    auto git = synstore::GitStore::open(dir, "", &err);
    CHECK(git != nullptr);
    if (git) {
      CHECK(git->commit("main", {{capsule::kPath, bytes}, {capsule::kCodecPath, capsule::kOlder}}, {}, "an older store", nullptr, &err));
      capsule::Capsule back;
      CHECK(capsule::kept(*git, "main") && capsule::read(*git, "main", back, &err) && capsule::encode(back) == bytes);
      for (std::size_t k = 0; k < capsule::kFanIn * capsule::kFanIn + 1; ++k) {   // the same facts again, and one more each time
        const std::string fresh = "c" + std::to_string(k);
        capsule::Capsule more = made({{"penicillin", "kill", "bacteria"}, {"bacteria", "cause", "infection"}, {fresh.c_str(), "kill", "bacteria"}});
        CHECK(capsule::append(*git, "main", more, {}, "a segment", &err));
      }
      std::string blob;
      CHECK(!git->readBlob("main", capsule::kPath, &blob, &err));   // the older blob turned into a segment
      std::map<int, std::size_t> levels;
      for (const auto& seg : capsule::segments(*git, "main", &err)) ++levels[seg.level];
      for (const auto& [level, n] : levels) CHECK(n < capsule::kFanIn);   // every full level merged into the next
      CHECK(levels.size() >= 2);
      capsule::Capsule whole;
      CHECK(capsule::read(*git, "main", whole, &err));
      CHECK(whole.facts.size() == a.facts.size() + capsule::kFanIn * capsule::kFanIn + 1);   // each fact once
      CHECK(whole.definitions.at("cure").size() == 2);
      CHECK(capsule::write(*git, "main", a, "the whole capsule", &err));
      CHECK(capsule::segments(*git, "main", &err).size() == 1 && capsule::read(*git, "main", back, &err) && capsule::encode(back) == bytes);
    }
    std::filesystem::remove_all(dir);
  }
  if (fails) std::printf("capsule: %d checks failed\n", fails);
  else std::printf("capsule: all checks passed\n");
  return fails ? 1 : 0;
}
