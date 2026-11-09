// The unit of knowledge (capsule/capsule.hpp, capsule/kept.hpp):
//   * a capsule comes back from its bytes as it went, and from the store's branch;
//   * the same meaning said in another order is the same capsule, byte for byte -- names sorted, facts grouped by
//     concept, every row and index moved with its name;
//   * bytes that are not a whole capsule -- cut short, a count past what is there, an index past what it names, a name
//     or fact twice (an alias a concept's own name too), a number not finite, anything after the end -- are refused,
//     and what was read into stays as it was;
//   * within a bound: rows in 2..8 bits come back on the sphere, near what they were, smaller the fewer the bits; the
//     names read as another's (aliases) come back read as it.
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

// A capsule of `facts` (subject, operator, object names), said in the order given; its rows drawn from each name.
capsule::Capsule made(const std::vector<std::array<const char*, 3>>& facts) {
  capsule::Capsule c;
  std::map<std::string, std::uint32_t> named, op;
  const auto place = [&](std::map<std::string, std::uint32_t>& m, std::vector<std::string>& names, const std::string& n, bool isConcept) {
    if (auto it = m.find(n); it != m.end()) return it->second;
    std::mt19937_64 own(std::hash<std::string>{}(n));
    const std::uint32_t at = isConcept ? capsule::net::addConcept(c.network, own) : capsule::net::addPart(c.network, own);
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
    big.replace(7, 1, std::string("\x80\x80\x80\x80\x80\x20", 6));   // the concepts' count (a varint after the magic, the space, the bits): 2^40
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
    std::string nan = bytes;
    const float q = std::nanf("");
    std::memcpy(&nan[nan.size() - 20 - 4], &q, 4);   // a number, not finite
    refuse(nan);
    CHECK(refused == tried);
  }
  // within a bound: fewer bits, names read as another's
  {
    capsule::Capsule c = a;
    c.aliases = {{"microbe", 0}, {"germ", 0}};
    c.operatorAliases = {{"destroy", 1}};
    capsule::canonical(c);
    CHECK(c.aliases.front().first == "germ");   // sorted
    std::size_t last = std::string::npos;
    for (const int bits : {8, 6, 4, 3, 2}) {
      c.bits = bits;
      const std::string packed = capsule::encode(c);
      CHECK(packed.size() < last);   // the fewer the bits, the smaller
      last = packed.size();
      capsule::Capsule back;
      CHECK(capsule::decode(packed, back));
      CHECK(back.bits == bits && back.aliases == c.aliases && back.operatorAliases == c.operatorAliases && back.facts.size() == c.facts.size());
      const std::size_t D = c.network.dims();
      double worst = 1;
      for (std::size_t i = 0; i < c.concepts.size(); ++i) {
        double dot = 0;
        for (std::size_t k = 0; k < D; ++k) dot += double(c.network.point[i * D + k]) * back.network.point[i * D + k];
        worst = std::min(worst, dot);
      }
      CHECK(worst > (bits >= 4 ? 0.98 : bits == 3 ? 0.94 : 0.8));
      CHECK(capsule::encode(back) == packed);   // read and kept again: the same bytes
    }
    // a concept kept as where it lies: its point read back as its base's turned by its operator, and kept again the same
    {
      capsule::Capsule d = c;
      d.bits = 8;
      const auto at = [&](const char* n) { return std::uint32_t(std::find(d.concepts.begin(), d.concepts.end(), n) - d.concepts.begin()); };
      const auto op = [&](const char* n) { return std::uint32_t(std::find(d.operators.begin(), d.operators.end(), n) - d.operators.begin()); };
      d.derived = {{at("infection"), at("bacteria"), {{op("cause"), false}}}};
      const std::string packed = capsule::encode(d);
      CHECK(packed.size() < capsule::encode(c).size() || c.bits < 8);   // a row fewer
      capsule::Capsule back;
      CHECK(capsule::decode(packed, back) && back.derived.size() == 1);
      const std::size_t D = back.network.dims(), S = capsule::net::kSpheres;
      std::vector<float> want(D);
      const float* sp[capsule::net::kSpheres];
      float rr[capsule::net::kSpheres];
      for (std::size_t k = 0; k < S; ++k) sp[k] = &back.network.mirror[(op("cause") * S + k) * D], rr[k] = back.network.mirrorR[op("cause") * S + k];
      capsule::net::through(sp, rr, int(S), &back.network.point[at("bacteria") * D], want.data());
      double same = 0;
      for (std::size_t k = 0; k < D; ++k) same += double(want[k]) * back.network.point[at("infection") * D + k];
      CHECK(same > 0.9999);
      CHECK(capsule::encode(back) == packed);
      capsule::Capsule out;
      capsule::Capsule bad = d;
      bad.derived.push_back({at("penicillin"), at("infection"), {{op("kill"), false}}});   // from one itself derived
      CHECK(!capsule::decode(capsule::encode(bad), out));
      bad = d, bad.derived[0].turns.assign(3, {op("cause"), false});   // more than two turns
      CHECK(!capsule::decode(capsule::encode(bad), out));
    }
    // an alias that is a concept's own name, or names one not there: refused
    capsule::Capsule bad = c;
    bad.bits = 32, bad.aliases = {{"bacteria", 0}};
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
  if (fails) std::printf("capsule: %d checks failed\n", fails);
  else std::printf("capsule: all checks passed\n");
  return fails ? 1 : 0;
}
