// Synaptic - the links of many points at once (a layer of an EC-HNSW index), on all the threads or in steps. See link_all.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "synaptic/math.hpp"
#include "steps.hpp"

namespace synaptic {

struct LinkAll {
  std::size_t count = 0;                  ///< the points, by their numbers 0 .. count - 1
  std::size_t dim = 0;                    ///< and their coordinates
  const double* const* points = nullptr;  ///< each of length 1
  bool elliptic = false;                  ///< a point and its opposite are one
  std::size_t room = 0;                   ///< links a point has at most
  std::size_t passes = 1;                 ///< how many times the points are grouped
  bool fill = true;                       ///< a list with room left takes the nearest of the others too
  double gamma = 1.0;                     ///< how much nearer to one kept than to the point lets another out (HnswParams::gamma)
  std::uint64_t seed = 0;                 ///< what the groups are drawn by
  const math::Backend* backend = nullptr;
  /// Where distances are not ordered as the points' products are, or gamma is not 1: the distances from point `i` to
  /// `to[0 .. n)`, and what each of those must be nearer than to one kept to go out, with a gamma of 1, into `limits`. Without
  /// it both are the order of the products.
  std::function<void(std::uint32_t i, const std::uint32_t* to, std::size_t n, double* distances, double* limits)> measure;
};

/// The links of point i are lists[i * room .. i * room + counts[i]) when all steps are done. They do not depend on the threads,
/// nor on how many steps are done at a time. What is given stays as it is until then.
Steps link_all(const LinkAll& how, std::vector<std::uint32_t>& lists, std::vector<std::uint32_t>& counts);

}  // namespace synaptic
