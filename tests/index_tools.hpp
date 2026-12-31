// What the tests of the index ask of it in more than one of them.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "synaptic/geometry.hpp"

namespace synaptic::testing {

/// One sphere, or a point for a radius of 0, fitted into the spheres `within`: what `fit_spheres` and `fit_points` say of it.
inline std::vector<Label> fit_one(EcHnsw& index, Label label, const Vec& centre, double radius, const std::vector<Label>& within,
                                  std::uint64_t key, const std::vector<std::string>& tags = {}) {
  return (radius > 0.0 ? index.fit_spheres({label}, {centre}, {radius}, {within}, {key}, {tags})
                       : index.fit_points({label}, {centre}, {within}, {key}, {tags}))[0];
}

using Ends = std::vector<std::pair<Label, std::uint32_t>>;  ///< the other end of each edge, and its label

inline Ends edges_out(EcHnsw& index, Label label) {
  Ends out;
  for (const EcHnsw::Walked& w : index.every({.any = false, .names = {label}}, {{.along = EcHnsw::Arrow::Along::Out, .tags = {}}}, {})) {
    out.emplace_back(w.edge.to, w.edge.tag);
  }
  return out;
}

inline Ends edges_in(EcHnsw& index, Label label) {
  Ends out;
  for (const EcHnsw::Walked& w : index.every({.any = false, .names = {label}}, {{.along = EcHnsw::Arrow::Along::In, .tags = {}}}, {})) {
    out.emplace_back(w.edge.from, w.edge.tag);
  }
  return out;
}

/// Where an entry lies; no coordinates for one that is not there.
inline Vec point_of(const EcHnsw& index, Label label) {
  Vec at;
  if (!index.point_of(label, at)) at.clear();
  return at;
}

}  // namespace synaptic::testing
