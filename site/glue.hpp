// What the ui's own C++ commands (docker/chat.cpp: chat, info, upload) share: the small JSON they speak, and the files
// beside the store. The server (server/*.mjs) only passes requests to these commands and their replies back.
#pragma once

#include <cctype>
#include <string>
#include <vector>

#include "synstore/wire.hpp"

namespace glue {

// A string as JSON: quotes and backslashes escaped, line breaks and tabs as spaces, other control bytes dropped.
inline std::string jsonText(const std::string& s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\', o += c;
    else if (c == '\n' || c == '\r' || c == '\t') o += ' ';
    else if (static_cast<unsigned char>(c) < 0x20) continue;
    else o += c;
  }
  return o + "\"";
}
inline std::string jsonList(const std::vector<std::string>& xs) {
  std::string o = "[";
  for (std::size_t i = 0; i < xs.size(); ++i) o += (i ? "," : "") + jsonText(xs[i]);
  return o + "]";
}
// A request or a field as one line: runs of whitespace one space, trimmed, at most `most` bytes.
inline std::string oneLine(const std::string& s, std::size_t most = std::string::npos) {
  std::string o;
  for (char c : s) {
    if (std::isspace(static_cast<unsigned char>(c))) {
      if (!o.empty() && o.back() != ' ') o += ' ';
    } else {
      o += c;
    }
  }
  while (!o.empty() && o.back() == ' ') o.pop_back();
  return o.size() > most ? o.substr(0, most) : o;
}

// A file beside the store (`<repo><ext>`, the repo's trailing slashes dropped), and its lines, trimmed, the empty ones
// left out (docker/chat.cpp).
std::string beside(const std::string& repo, const std::string& ext);
std::vector<std::string> linesBeside(const std::string& repo, const std::string& ext);

}  // namespace glue
