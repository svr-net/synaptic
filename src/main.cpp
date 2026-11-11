// synaptic -- the language's command:
//
//   synaptic run [--image FILE] PROGRAM...   run programs (a file, or '-' for standard input): what each read answers,
//                                            a line each; with an image, the memory read from it first and kept to it
//   synaptic compile [--image FILE] PROGRAM   the programs a file compiles to, as the machine's instructions -- over
//                                            an image's concepts, with one
//   synaptic source --image FILE              an image -- a capsule -- as a program of the language: its definitions
//                                            and facts, a statement a line; run on an empty memory, the same capsule
//   synaptic repl [--image FILE]              statements read and run a line at a time
//   synaptic backends                         the backends there are, and the one this CPU runs
//
// --backend NAME gives the interpreter its machine (cpu: compute's geometric learning on its fused kernels).
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "synaptic/synaptic.hpp"

namespace {

std::string slurp(const std::string& path) {
  if (path == "-") return std::string(std::istreambuf_iterator<char>(std::cin), {});
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

int usage() {
  std::fprintf(stderr,
               "usage: synaptic run [--image FILE] [--backend NAME] PROGRAM... | synaptic compile [--image FILE] PROGRAM | "
               "synaptic source --image FILE | synaptic repl [--image FILE] | synaptic backends\n");
  return 2;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return usage();
  const std::string cmd = argv[1];
  std::string image, machine = synaptic::backends().front();
  std::vector<std::string> files;
  for (int i = 2; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--image" && i + 1 < argc) image = argv[++i];
    else if (a == "--backend" && i + 1 < argc) machine = argv[++i];
    else files.push_back(a);
  }
  try {
    if (cmd == "backends") {
      for (const auto& b : synaptic::backends()) {
        try {
          std::printf("%s: %s\n", b.c_str(), synaptic::backend(b)->name().c_str());
        } catch (const std::exception& e) {
          std::printf("%s: none here (%s)\n", b.c_str(), e.what());
        }
      }
      std::printf("actors: %zu workers, and every thread that waits\n", synaptic::actors::Runtime::defaultWorkers());
      return 0;
    }
    synaptic::Interpreter in(1, synaptic::backend(machine));
    if (!image.empty()) {
      std::ifstream probe(image);
      if (probe && !in.load(image)) throw std::runtime_error(image + " is not a synaptic image of this machine");
    }
    if (cmd == "run") {
      if (files.empty()) return usage();
      for (const auto& f : files)
        for (const auto& line : in.run(slurp(f))) std::printf("%s\n", line.c_str());
    } else if (cmd == "compile") {
      if (files.size() != 1) return usage();
      for (const auto& line : in.compile(slurp(files[0]))) std::printf("%s\n", line.c_str());
      return 0;   // compiling keeps nothing
    } else if (cmd == "source") {
      if (image.empty()) return usage();
      for (const auto& line : in.source()) std::printf("%s\n", line.c_str());
      return 0;
    } else if (cmd == "repl") {
      for (std::string line; std::printf("> "), std::fflush(stdout), std::getline(std::cin, line);) {
        try {
          for (const auto& said : in.run(line)) std::printf("%s\n", said.c_str());
        } catch (const synaptic::SyntaxError& e) {
          std::printf("%s\n", e.what());
        }
      }
    } else {
      return usage();
    }
    if (!image.empty() && !in.save(image)) throw std::runtime_error("cannot keep the image at " + image);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "synaptic: %s\n", e.what());
    return 1;
  }
  return 0;
}
