// synaptic on the GPU (--backend webgpu, compute's simulated QPU): on the memory the CPU learned, every read answers as
// the CPU's does -- queries, tests, a query fed on, a definition, the simulator and the reasoning engine leading with
// the same answer; and learned on the GPU from the program itself, the program's answers right, its reads all at once
// on the actors the same as each alone. Skipped (77) where there is no GPU, unless QPU_REQUIRE is set.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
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

std::string first(const std::string& said) { return said.substr(0, said.find_first_of(" ,")); }
std::string said(synaptic::Interpreter& in, const std::string& p) {
  const auto out = in.run(p);
  return out.empty() ? "" : out.back();
}

const char* kMedicine = R"(
penicillin kill bacteria
bacteria cause infection
mould make penicillin
fleming discover penicillin
penicillin discover@in 1928
antibiotic kill bacteria
antibiotic kill! virus
virus cause flu
plant+green use sunlight
plant need water
lion eat zebra;  tiger eat deer;  dog chase cat;  cat chase mouse
cure := kill . cause
)";
// reads whose every word is the machine's run: said the same, word for word
const std::vector<std::string> kExact = {"penicillin kill ?", "? discover penicillin", "penicillin discover@in ?", "plant+green use ?",
                                         "? make (? discover^ fleming)", "antibiotic kill virus?", "antibiotic kill bacteria?",
                                         "penicillin cure ?", "? cure infection", "? chase (? chase mouse)", "lion eat ?"};
// reads the simulator or the reasoning engine answers: led by the same answer
const std::vector<std::string> kLed = {"penicillin kill ?~", "lion eat ?~", "penicillin ?? infection", "fleming ?? mould"};

}  // namespace

int main() {
  std::shared_ptr<synaptic::Backend> gpu;
  try {
    gpu = synaptic::backend("webgpu");
  } catch (const std::exception& e) {
    std::printf("webgpu: %s\n", e.what());
    return std::getenv("QPU_REQUIRE") ? 1 : 77;
  }
  std::printf("%s\n", gpu->name().c_str());
  CHECK(gpu->name().rfind("webgpu", 0) == 0);

  // ---- the memory the CPU learned, read on the GPU
  synaptic::Interpreter cpu(11);
  cpu.run(kMedicine);
  const std::string image = (std::filesystem::temp_directory_path() / "synaptic-webgpu-test.syni").string();
  CHECK(cpu.save(image));
  synaptic::Interpreter on(11, gpu);
  CHECK(on.load(image));
  std::filesystem::remove(image);
  for (const auto& r : kExact) {
    const std::string c = said(cpu, r), g = said(on, r);
    std::printf("  %-30s cpu: %-28s gpu: %s\n", r.c_str(), c.c_str(), g.c_str());
    CHECK(g == c);
  }
  for (const auto& r : kLed) {
    const std::string c = said(cpu, r), g = said(on, r);
    std::printf("  %-30s cpu: %-28s gpu: %s\n", r.c_str(), c.c_str(), g.c_str());
    CHECK(first(g) == first(c));
  }

  // ---- learned on the GPU: the program's own answers
  synaptic::Interpreter med(11, gpu);
  med.run(kMedicine);
  auto ask = [&](const std::string& p) {
    const std::string s = said(med, p);
    std::printf("  %-30s -> %s\n", p.c_str(), s.c_str());
    return s;
  };
  CHECK(first(ask("penicillin kill ?")) == "bacteria");
  CHECK(first(ask("? discover penicillin")) == "fleming");
  CHECK(first(ask("penicillin discover@in ?")) == "1928");
  CHECK(first(ask("? make (? discover^ fleming)")) == "mould");
  CHECK(ask("antibiotic kill virus?") == "no");
  CHECK(ask("antibiotic kill bacteria?") == "yes");
  CHECK(first(ask("penicillin cure ?")) == "infection");
  CHECK(first(ask("? chase (? chase mouse)")) == "dog");
  CHECK(first(ask("penicillin kill ?~")) == "bacteria");
  CHECK(ask("penicillin ?? infection").rfind("cure (", 0) == 0);
  CHECK(ask("explains := fleming ?? mould") == "explains := discover . make^");
  CHECK(first(ask("fleming explains ?")) == "mould");
  med.run("aspirin kill bacteria");   // written after: learned again, the memory given to the GPU again
  CHECK(first(ask("aspirin cure ?")) == "infection");

  // ---- the reads all at once, on the actors, each run on the GPU: the same as each alone
  {
    std::vector<std::string> reads = kExact;
    reads.insert(reads.end(), {"penicillin kill ?~", "fleming ?? mould"});
    std::string together;
    for (int round = 0; round < 3; ++round)
      for (const auto& r : reads) together += r + "\n";
    const auto t0 = std::chrono::steady_clock::now();
    const auto all = med.run(together);   // the actors' GPU reads gathered into batches
    const double atOnce = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    bool same = all.size() == 3 * reads.size();
    const auto t1 = std::chrono::steady_clock::now();
    for (std::size_t i = 0; same && i < all.size(); ++i) same = all[i] == med.run(reads[i % reads.size()]).front();
    const double alone = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
    CHECK(same);
    std::printf("  %zu reads: %.0f ms at once (gathered), %.0f ms one by one\n", all.size(), atOnce * 1e3, alone * 1e3);
  }

  if (fails) std::printf("webgpu: %d checks failed\n", fails);
  else std::printf("webgpu: all checks passed\n");
  return fails ? 1 : 0;
}
