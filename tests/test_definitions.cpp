// Definitions (issue #13): a definition said again composes as it now says -- the facts the old one compiled into are
// gone (before the fix "penicillin cure ?" still answered infection first after cure was redefined) -- a name the memory holds as
// a verb of its own is not taken over ("kill := cause . cause" once hid every fact of kill), a definition through
// itself is refused, and the compiled facts are worked out from the facts written, never kept in the image.
#include <cstdio>
#include <filesystem>
#include <string>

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

const char* kMemory = R"(
penicillin kill bacteria
bacteria cause infection
mould make penicillin
fleming discover penicillin
antibiotic kill bacteria
virus cause flu
plant need water
cure := kill . cause
)";

std::string first(const std::string& said) { return said.substr(0, said.find_first_of(" ,")); }

}  // namespace

int main() {
  synaptic::Interpreter in(11);
  in.run(kMemory);
  auto said = [&](const std::string& p) {
    const auto out = in.run(p);
    const std::string s = out.empty() ? "" : out.back();
    std::printf("  %-36s -> %s\n", p.c_str(), s.c_str());
    return s;
  };
  const std::size_t written = in.facts();
  CHECK(first(said("penicillin cure ?")) == "infection");
  CHECK(said("penicillin cure infection?") == "yes");
  CHECK(in.compiled("cure"));
  CHECK(in.facts() == written);   // compiled facts are not facts written

  // ---- said again: mould makes penicillin, which kills bacteria -- and the old composition is gone
  in.run("cure := make . kill");
  CHECK(first(said("mould cure ?")) == "bacteria");
  CHECK(said("mould cure bacteria?") == "yes");
  {   // infection no longer answered, nor deep: 0.71 before the definition was said again (a test's "yes" is any depth
      // above 0, which says little -- issue #19 -- so the depth itself is what is checked)
    const std::string c = said("penicillin cure ?");
    CHECK(first(c) != "infection");
    const std::size_t at = c.find("infection (");
    CHECK(at == std::string::npos || std::stof(c.substr(at + 11)) < 0.3f);
  }

  // ---- a verb of the memory's own is not taken over; its facts answer as before
  CHECK(said("kill := cause . cause") == "cannot define kill: it is a verb of the memory's own");
  CHECK(first(said("penicillin kill ?")) == "bacteria");
  CHECK(said("penicillin kill bacteria?") == "yes");
  // ---- nor a definition through itself
  CHECK(said("anc := parent . anc") == "cannot define anc through itself");
  CHECK(said("anc := (parent . anc)^") == "cannot define anc through itself");
  CHECK(said("a anc ?").rfind("unknown", 0) == 0);

  // ---- the image keeps the facts written; what definitions compile to is worked out again from them
  const std::string image = (std::filesystem::temp_directory_path() / "synaptic-definitions.syni").string();
  CHECK(in.save(image));
  synaptic::Interpreter again(11);
  CHECK(again.load(image));
  CHECK(again.facts() == written);
  CHECK(again.run("mould cure ?") == in.run("mould cure ?"));
  again.run("aspirin make penicillin");   // the memory grows: the definition composes with it
  CHECK(first(again.run("aspirin cure ?").back()) == "bacteria");
  std::filesystem::remove(image);

  if (fails) std::printf("definitions: %d checks failed\n", fails);
  else std::printf("definitions: all checks passed\n");
  return fails ? 1 : 0;
}
