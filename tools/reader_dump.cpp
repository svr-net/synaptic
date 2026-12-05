// reader-dump -- what the English program reads each line as: a passage's facts (P) or a question's reads (Q) and how
// sentences say facts back (S), one line each, for comparing two readers' output byte for byte.
//
//   reader-dump p FILE   (one passage a line; a tab-separated id before it is skipped)
//   reader-dump q FILE   (one question a line)
#include <fstream>
#include <iostream>

#include "synaptic/english.hpp"

namespace en = synaptic::english;

int main(int argc, char** argv) {
  if (argc < 3) return std::cerr << "usage: reader-dump p|q FILE\n", 2;
  const bool passages = std::string(argv[1]) == "p";
  std::ifstream in(argv[2]);
  std::string line;
  while (std::getline(in, line)) {
    if (const auto tab = line.find('\t'); passages && tab != std::string::npos && tab < 16) line = line.substr(tab + 1);
    if (passages) {
      for (const auto& f : en::factsOf(line)) {
        std::cout << "P " << synaptic::source(f.fact) << " | " << f.subject << " | " << f.object << '\n';
        std::cout << "S " << en::sayFact(f.fact, [&](const std::string& n) { return n; }) << '\n';
      }
    } else {
      for (const auto& a : en::asksOf(line))
        std::cout << "Q " << synaptic::source(a.read) << " | " << a.polar << a.back << " | " << a.known << " | " << a.verbSaid
                  << " | " << a.tested << '\n';
      for (const auto& a : en::asksOf(line)) {
        std::cout << "W";
        for (const auto& w : a.said.words) std::cout << ' ' << w;
        std::cout << " |";
        for (const auto& w : a.said.turned) std::cout << ' ' << w;
        std::cout << " | " << a.said.gapTail << '\n';
      }
      if (const auto r = en::relationOf(line)) std::cout << "R " << synaptic::source(*r) << '\n';
      for (const std::string& n : en::named(line)) std::cout << "N " << n << '\n';
    }
    std::cout << "--\n";
  }
}
