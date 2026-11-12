// The image (issue #11): kept and read back whole; anything else refused, the memory as it was. Before the fix an image
// with a count of 2^40 had the process killed for memory, one whose fact named a concept that is not there segfaulted,
// and a failed load emptied the interpreter.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <tuple>
#include <vector>

#include "synaptic/synaptic.hpp"

static int fails = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++fails;                                                    \
    }                                                             \
  } while (0)

namespace {

namespace fs = std::filesystem;
const std::string kDir = (fs::temp_directory_path() / "synaptic-image-test").string();

std::string bytes(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}
void keep(const std::string& path, const std::string& b) { std::ofstream(path, std::ios::binary).write(b.data(), std::streamsize(b.size())); }

// Where an image's parts begin (the layout save writes: a capsule's, capsule/capsule.hpp): its counts (each a varint),
// its first concept's name, its first fact.
struct Layout {
  std::vector<std::size_t> counts;   // where each count begins: concepts, aliases, operators, definitions, compiled, facts
  std::size_t firstName = 0, firstFact = 0;
};
Layout layout(const std::string& b) {
  std::size_t at = 5;
  const auto num = [&] {
    std::uint64_t v = 0;
    for (int shift = 0;; shift += 7) {
      const std::uint8_t x = std::uint8_t(b[at++]);
      v |= std::uint64_t(x & 0x7f) << shift;
      if (!(x & 0x80)) return v;
    }
  };
  const auto names = [&](std::uint64_t n) {   // front-coded: what it shares, then the rest
    for (std::uint64_t i = 0; i < n; ++i) num(), at += num();
  };
  Layout l;
  std::uint64_t c[6];
  for (auto& x : c) l.counts.push_back(at), x = num();
  const auto [C, A, P, DF, K, F] = std::tuple{c[0], c[1], c[2], c[3], c[4], c[5]};
  l.firstName = at;
  names(C);
  for (std::uint64_t i = 0; i < C; ++i) at += num();   // how each is said
  names(A);
  for (std::uint64_t i = 0; i < A; ++i) num();
  names(P);
  for (std::uint64_t i = 0; i < DF; ++i) {
    at += num();
    for (std::uint64_t terms = num(), t = 0; t < terms; ++t)
      for (std::uint64_t turns = num(), u = 0; u < turns; ++u) num();
  }
  for (std::uint64_t i = 0; i < K; ++i) at += num(), num();
  l.firstFact = F ? at : 0;
  return l;
}
// A varint of `v`.
std::string varint(std::uint64_t v) {
  std::string o;
  do o += char(std::uint8_t(v & 0x7f) | (v > 0x7f ? 0x80 : 0)), v >>= 7;
  while (v);
  return o;
}

}  // namespace

int main() {
  fs::create_directories(kDir);
  const std::string good = kDir + "/good.syni";
  synaptic::Interpreter med(11);
  med.run("penicillin kill bacteria\nbacteria cause infection\nantibiotic kill! virus\nplant+green use sunlight\npenicillin discover@in 1928\ncure := kill . cause");
  const std::vector<std::string> reads = {"penicillin kill ?", "penicillin cure ?", "antibiotic kill virus?", "plant+green use ?"};
  std::vector<std::string> said;
  for (const auto& r : reads) said.push_back(med.run(r).back());
  CHECK(med.save(good));
  CHECK(!fs::exists(good + ".tmp"));   // kept beside, then put in place
  const std::string image = bytes(good);

  // ---- read back: the same memory
  {
    synaptic::Interpreter again(11);
    CHECK(again.load(good));
    CHECK(again.facts() == med.facts() && again.concepts() == med.concepts() && again.operators() == med.operators());
    for (std::size_t i = 0; i < reads.size(); ++i) CHECK(again.run(reads[i]).back() == said[i]);
    const std::string twice = kDir + "/twice.syni";
    CHECK(again.save(twice));
    CHECK(bytes(twice) == image);   // read and kept again: the same bytes
  }

  // ---- an image is a program of the language: its source, run on an empty memory, is the same image
  {
    synaptic::Interpreter again(11);
    CHECK(again.load(good));
    const std::vector<std::string> source = again.source();
    CHECK(source.size() == med.facts() + 1);   // each fact, and the definition
    std::string program;
    for (const auto& line : source) {
      CHECK(line.rfind("#", 0) != 0);   // every one written, none a comment
      program += line + "\n";
    }
    synaptic::Interpreter fresh(11);
    fresh.run(program);
    const std::string twice = kDir + "/source.syni";
    CHECK(fresh.save(twice));
    CHECK(bytes(twice) == image);
    for (std::size_t i = 0; i < reads.size(); ++i) CHECK(fresh.run(reads[i]).back() == said[i]);
  }

  // ---- refused, and the memory as it was: the interpreter that tries holds a memory of its own
  synaptic::Interpreter mine(3);
  mine.run("lion eat zebra\ndog chase cat");
  const std::string mineSaid = mine.run("lion eat ?").back();
  const std::size_t mineFacts = mine.facts();
  int refused = 0, tried = 0;
  auto refuse = [&](const std::string& what, const std::string& b) {
    const std::string bad = kDir + "/bad.syni";
    keep(bad, b);
    ++tried;
    const bool loaded = mine.load(bad);
    const bool kept = mine.facts() == mineFacts && mine.run("lion eat ?").back() == mineSaid;
    if (!loaded && kept) ++refused;
    else std::printf("  not refused (or the memory lost): %s\n", what.c_str());
  };
  // every truncation
  for (std::size_t n = 0; n < image.size(); n += n < 600 ? 1 : 97) refuse("cut at " + std::to_string(n), image.substr(0, n));
  // trailing bytes
  refuse("a byte after", image + '\0');
  const Layout l = layout(image);
  // counts past what the file holds (2^40 concepts: once killed the process for memory)
  for (std::size_t c = 0; c < l.counts.size(); ++c) {
    std::string b = image;
    b.replace(l.counts[c], 1, varint(std::uint64_t(1) << 40));
    refuse("count " + std::to_string(c) + " = 2^40", b);
  }
  // a fact naming a concept that is not there (once segfaulted), a part that is not there, a fact of no turns or of
  // too many, a number that never ends
  {
    CHECK(l.firstFact > 0 && std::uint8_t(image[l.firstFact]) < 0x80 && std::uint8_t(image[l.firstFact + 1]) < 0x80);
    std::string b = image;
    b[l.firstFact] = 0x7f;
    refuse("fact subject out of range", b);
    b = image, b[l.firstFact + 1] = 0x7f;
    refuse("fact object out of range", b);
    b = image, b[l.firstFact + 3] = 0x7e;
    refuse("fact part out of range", b);
    b = image, b[l.firstFact + 2] = 0;
    refuse("fact of no turns", b);
    b = image, b[l.firstFact + 2] = char(synaptic::kTurns + 1);
    refuse("fact of too many turns", b);
    b = image.substr(0, l.firstFact) + std::string(11, char(0xff));
    refuse("a number that never ends", b);
  }
  // two concepts of one name: a memory of two names as long, the second made the first
  {
    synaptic::Interpreter two(1);
    two.run("ab rel cd");
    const std::string path = kDir + "/two.syni";
    CHECK(two.save(path));
    std::string b = bytes(path);
    const std::size_t first = layout(b).firstName, second = first + 4;   // "ab" (shares nothing, 2 letters), then "cd"
    CHECK(b.substr(first + 2, 2) == "ab" && b.substr(second + 2, 2) == "cd");
    synaptic::Interpreter ok(1);
    CHECK(ok.load(path));
    b.replace(second + 2, 2, "ab");
    refuse("a name twice", b);
  }
  // not an image at all
  refuse("empty", "");
  refuse("text", "penicillin kill bacteria\n");
  std::printf("  %d/%d broken images refused, the memory as it was\n", refused, tried);
  CHECK(refused == tried);
  CHECK(!mine.load(kDir + "/no-such-file.syni"));
  CHECK(mine.facts() == mineFacts);

  // ---- a save that cannot be made leaves what was there
  CHECK(!med.save(kDir + "/no-such-dir/x.syni"));
  CHECK(bytes(good) == image);

  fs::remove_all(kDir);
  if (fails) std::printf("image: %d checks failed\n", fails);
  else std::printf("image: all checks passed\n");
  return fails ? 1 : 0;
}
