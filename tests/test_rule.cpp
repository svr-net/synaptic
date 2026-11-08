// The owner's rule (CLAUDE.md), as the interpreter keeps it: no store holds a source's clauses in order (issue #9).
// The same meaning written in any order -- clauses shuffled, repeated -- is the same memory: the same answers and,
// byte for byte, the same image. So nothing the memory keeps can tell the order the clauses came in. And a meaning
// written twice is one fact, never two, never a count.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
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

const std::vector<std::string> kClauses = {
    "penicillin kill bacteria", "bacteria cause infection", "mould make penicillin",  "fleming discover penicillin",
    "penicillin discover@in 1928", "antibiotic kill bacteria", "antibiotic kill! virus", "virus cause flu",
    "plant+green use sunlight", "plant need water", "zeta meet alpha", "mike see bravo", "alpha follow zeta"};
const char* kReads = "penicillin kill ?\n? discover penicillin\nantibiotic kill virus?\npenicillin cure ?\nfleming ?? mould\n";

std::string bytes(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}
struct Kept {
  std::vector<std::string> said;
  std::string image;
  std::size_t facts = 0;
};
Kept write(std::vector<std::string> clauses, const std::string& tag) {
  synaptic::Interpreter in(11);
  std::string text;
  for (const auto& c : clauses) text += c + "\n";
  in.run(text + "cure := kill . cause\n");
  Kept k;
  k.said = in.run(kReads);
  k.facts = in.facts();
  const std::string path = (std::filesystem::temp_directory_path() / ("synaptic-rule-" + tag + ".syni")).string();
  CHECK(in.save(path));
  k.image = bytes(path);
  std::filesystem::remove(path);
  return k;
}

}  // namespace

int main() {
  const Kept asWritten = write(kClauses, "a");
  std::vector<std::string> reversed(kClauses.rbegin(), kClauses.rend());
  std::vector<std::string> shuffled = kClauses;
  std::shuffle(shuffled.begin(), shuffled.end(), std::mt19937_64(3));
  std::vector<std::string> repeated = shuffled;   // every clause said again, by another source
  repeated.insert(repeated.end(), kClauses.begin(), kClauses.end());

  for (const auto& [name, clauses] : {std::pair{"reversed", reversed}, std::pair{"shuffled", shuffled}, std::pair{"repeated", repeated}}) {
    const Kept other = write(clauses, name);
    std::printf("  %-9s %zu facts, image %zu bytes, %s\n", name, other.facts, other.image.size(),
                other.image == asWritten.image ? "the same image" : "A DIFFERENT IMAGE");
    CHECK(other.facts == asWritten.facts);     // a meaning repeated is one fact
    CHECK(other.said == asWritten.said);       // the same memory answers the same
    CHECK(other.image == asWritten.image);     // and keeps the same bytes: no trace of the order
  }
  CHECK(!asWritten.image.empty());
  // no text of the clauses is kept as such: a clause's words never stand together in the image
  for (const auto& c : kClauses) CHECK(asWritten.image.find(c) == std::string::npos);

  if (fails) std::printf("rule: %d checks failed\n", fails);
  else std::printf("rule: all checks passed\n");
  return fails ? 1 : 0;
}
