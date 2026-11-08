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

// Where an image's parts begin (the layout save writes: a capsule's, capsule/capsule.hpp): header, names, definitions, facts.
struct Layout {
  std::size_t counts = 13, firstName = 53, facts = 0, firstFactS = 0;
};
Layout layout(const std::string& b) {
  auto u64 = [&](std::size_t at) { std::uint64_t v; std::memcpy(&v, b.data() + at, 8); return v; };
  Layout l;
  const std::uint64_t C = u64(13), P = u64(21), D = u64(29);
  std::size_t at = 53;
  for (std::uint64_t i = 0; i < 2 * C + P; ++i) at += 8 + u64(at);   // each concept's name and how it is said; each operator's name
  for (std::uint64_t i = 0; i < D; ++i) {
    at += 8 + u64(at);
    const std::uint64_t terms = u64(at);
    at += 8;
    for (std::uint64_t t = 0; t < terms; ++t) at += 8 + 5 * u64(at);
  }
  l.facts = at, l.firstFactS = at;
  return l;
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
  // counts past what the file holds (2^40 concepts: once killed the process for memory)
  for (std::size_t c = 0; c < 5; ++c) {
    std::string b = image;
    const std::uint64_t huge = std::uint64_t(1) << 40;
    std::memcpy(b.data() + 13 + 8 * c, &huge, 8);
    refuse("count " + std::to_string(c) + " = 2^40", b);
  }
  // a space this machine has not
  {
    std::string b = image;
    const std::uint64_t q = 30;
    std::memcpy(b.data() + 5, &q, 8);
    refuse("30 qubits", b);
  }
  const Layout l = layout(image);
  // a fact naming a concept that is not there (once segfaulted), a part that is not there, a turn's direction not 0 or 1,
  // a fact of no turns
  {
    std::string b = image;
    const std::uint32_t far = 4000000000u;
    std::memcpy(b.data() + l.firstFactS, &far, 4);
    refuse("fact subject out of range", b);
    b = image, std::memcpy(b.data() + l.firstFactS + 4, &far, 4);
    refuse("fact object out of range", b);
    b = image, std::memcpy(b.data() + l.firstFactS + 9, &far, 4);
    refuse("fact part out of range", b);
    b = image, b[l.firstFactS + 13] = 7;
    refuse("fact turn back = 7", b);
    b = image, b[l.firstFactS + 8] = 0;
    refuse("fact of no turns", b);
    b = image, b[l.firstFactS + 8] = char(synaptic::kTurns + 1);
    refuse("fact of too many turns", b);
  }
  // two concepts of one name: a memory of two names as long, the second made the first
  {
    synaptic::Interpreter two(1);
    two.run("ab rel cd");
    const std::string path = kDir + "/two.syni";
    CHECK(two.save(path));
    std::string b = bytes(path);
    const std::size_t first = 53, second = first + 8 + 2 + 8;   // "ab" (and how it is said: as its name), then "cd"
    CHECK(b.substr(first + 8, 2) == "ab" && b.substr(second + 8, 2) == "cd");
    synaptic::Interpreter ok(1);
    CHECK(ok.load(path));
    b.replace(second + 8, 2, "ab");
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
