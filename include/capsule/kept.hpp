// A capsule kept in the store (svr-net/store's git store): one blob on a branch, `capsule`, with its codec beside it
// (`c/codec`), committed whole. A branch holding another codec is another format: not this capsule.
#pragma once

#include <string>

#include "capsule/capsule.hpp"
#include "synstore/git_store.hpp"

namespace capsule {

inline constexpr const char* kCodec = "capsule-geometry-4";
inline constexpr const char* kPath = "capsule";
inline constexpr const char* kCodecPath = "c/codec";

// Whether `branch` holds a capsule of this codec.
inline bool kept(synstore::GitStore& git, const std::string& branch) {
  std::string codec, err;
  return git.readBlob(branch, kCodecPath, &codec, &err) && codec == kCodec;
}
// The capsule on `branch` into `out`: true when there is one and it decodes whole; `out` as it was otherwise, `err`
// saying why when one is there but is not good.
inline bool read(synstore::GitStore& git, const std::string& branch, Capsule& out, std::string* err) {
  std::string codec, bytes;
  if (!git.readBlob(branch, kCodecPath, &codec, err) || codec != kCodec) {
    if (err && !codec.empty()) *err = "the branch " + branch + " holds another format (" + codec + ")";
    return false;
  }
  if (!git.readBlob(branch, kPath, &bytes, err)) return false;
  if (!decode(bytes, out)) {
    if (err) *err = "the capsule on " + branch + " is damaged: it does not decode";
    return false;
  }
  return true;
}
// `c` committed onto `branch`, whole, in its canonical order.
inline bool write(synstore::GitStore& git, const std::string& branch, Capsule c, const std::string& message, std::string* err,
                  std::string* oid = nullptr) {
  canonical(c);
  return git.commit(branch, {{kPath, encode(c)}, {kCodecPath, kCodec}}, {}, message, oid, err);
}

}  // namespace capsule
