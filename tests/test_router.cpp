// The spheres within spheres a search goes down by (src/router.hpp).
#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "synaptic/bench.hpp"
#include "synaptic/common.hpp"
#include "synaptic/geometry.hpp"
#include "test_framework.hpp"

using namespace synaptic;

namespace {

Space space_of(std::size_t dim, Model model) {
  Space s;
  s.manifold.dim = dim;
  s.manifold.model = model;
  return s;
}

std::vector<Label> numbered(std::size_t n) {
  std::vector<Label> out(n);
  for (std::size_t i = 0; i < n; ++i) out[i] = i;
  return out;
}

bool sound(const EcHnsw& index) {
  std::string why;
  const bool ok = index.check_invariants(&why);
  CHECK_MSG(ok, why);
  return ok;
}

bool same(const std::vector<Hit>& a, const std::vector<Hit>& b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Hit& x, const Hit& y) { return x.label == y.label && x.dist == y.dist; });
}

}  // namespace

TEST(router, where_entries_lie_in_tight_groups_the_spheres_alone_tell_the_nearest) {
  for (const Model model : {Model::Spherical, Model::Elliptic}) {
    EcHnsw index(space_of(8, model), HnswParams{});
    const std::vector<Vec> points = bench::make_dataset(6000, 8, 60, 0.02, 3);
    index.insert_batch(numbered(points.size()), points, 2);
    std::size_t closed = 0;
    for (std::size_t i = 0; i < points.size(); i += 60) {
      SearchStats stats;
      const auto found = index.nearest(points[i], {.k = 10}, &stats);
      CHECK_EQ(stats.channels.size(), std::size_t{1});
      if (!stats.channels[0].closed) continue;
      ++closed;
      CHECK_EQ(stats.channels[0].hops, 0u);
      CHECK(same(found, index.nearest(points[i], {.k = 10, .exact = true})));
    }
    CHECK(closed >= 50);
    CHECK(sound(index));
  }
}

TEST(router, crowded_spheres_are_divided_and_sparse_ones_are_not) {
  EcHnsw few(space_of(8, Model::Spherical), HnswParams{});
  const std::vector<Vec> points = bench::make_dataset(5000, 8, 40, 0.1, 4);
  few.insert_batch(numbered(60), {points.begin(), points.begin() + 60}, 1);
  CHECK_EQ(few.graph_stats().spheres, std::size_t{1});
  EcHnsw many(space_of(8, Model::Spherical), HnswParams{});
  many.insert_batch(numbered(points.size()), points, 1);
  CHECK(many.graph_stats().levels >= 3);
  // No deeper than it may go.
  HnswParams flat;
  flat.max_level = 1;
  EcHnsw two(space_of(8, Model::Spherical), flat);
  two.insert_batch(numbered(points.size()), points, 1);
  CHECK_EQ(two.graph_stats().levels, 2);
  CHECK(sound(two));
  // Things on one spot cannot be parted.
  EcHnsw spot(space_of(3, Model::Spherical), HnswParams{});
  for (Label i = 0; i < 300; ++i) spot.insert_point(i, Vec{1.0, 0.0, 0.0});
  CHECK_EQ(spot.nearest(Vec{1.0, 0.0, 0.0}, {.k = 5}).size(), std::size_t{5});
  CHECK_EQ(spot.graph_stats().spheres, std::size_t{1});
  CHECK(sound(spot));
}

TEST(router, entries_that_come_go_and_move_stay_in_spheres_that_hold_them) {
  EcHnsw index(space_of(6, Model::Elliptic), HnswParams{});
  const std::vector<Vec> points = bench::make_dataset(4000, 6, 30, 0.1, 5);
  index.insert_batch(numbered(3000), {points.begin(), points.begin() + 3000}, 2);
  (void)index.nearest(points[0], {.k = 1});
  for (Label i = 3000; i < 3400; ++i) {  // one by one: too few to link all again
    index.insert_point(i, points[i]);
    if (i % 8 == 0) (void)index.nearest(points[i], {.k = 1});
  }
  CHECK(sound(index));
  for (Label i = 0; i < 3000; i += 3) CHECK(index.remove(i));
  for (Label i = 1; i < 3000; i += 30) CHECK(index.update_vec(i, points[3400 + i % 600]));
  CHECK(sound(index));
  CHECK_EQ(index.compact(), std::size_t{1000});
  CHECK(sound(index));
  std::size_t right = 0;
  for (Label i = 3000; i < 3400; ++i) right += index.nearest(points[i], {.k = 1})[0].dist < 1e-6 ? 1 : 0;
  CHECK(right >= 398);
}

TEST(router, the_spheres_know_a_tag_that_many_have) {
  const std::vector<Vec> points = bench::make_dataset(8000, 4, 50, 0.1, 6);
  EcHnsw index(space_of(4, Model::Spherical), HnswParams{});
  index.insert_batch(numbered(points.size()), points, 2);
  (void)index.nearest(points[0], {.k = 1});
  for (Label i = 0; i < 8000; i += 4) index.add_tag(i, "fourth");  // known when the 1024th has it
  index.insert_point(9000, points[1], {"fourth"});
  (void)index.nearest(points[0], {.k = 1});
  CHECK(sound(index));
  std::size_t closed = 0;
  for (std::size_t i = 0; i < 100; ++i) {
    SearchStats stats;
    const auto found = index.nearest(points[i * 80], {.k = 10, .tag = "fourth"}, &stats);
    for (const Hit& h : found) CHECK(h.label == 9000 || h.label % 4 == 0);
    if (stats.channels.empty() || !stats.channels[0].closed) continue;
    ++closed;
    CHECK(stats.dist_evals < 2000);  // not all that have the tag
    CHECK(same(found, index.nearest(points[i * 80], {.k = 10, .tag = "fourth", .exact = true})));
  }
  CHECK(closed >= 50);
  // Made anew with the links, the spheres know it from the start; one that loses the tag is not found by it.
  index.insert_batch({9001, 9002}, {points[2], points[3]}, 1);
  CHECK(index.remove_tag(0, "fourth"));
  for (const Hit& h : index.nearest(points[0], {.k = 10, .tag = "fourth"})) CHECK(h.label != 0);
  CHECK(sound(index));
}

TEST(router, the_spheres_are_the_same_on_any_number_of_threads_and_in_steps) {
  const std::vector<Vec> points = bench::make_dataset(9000, 8, 70, 0.1, 7);
  std::vector<std::vector<std::vector<Hit>>> answers;
  std::vector<std::size_t> spheres;
  for (const int way : {1, 4, 0}) {
    EcHnsw index(space_of(8, Model::Spherical), HnswParams{});
    index.insert_batch(numbered(points.size()), points, way == 0 ? 1 : static_cast<unsigned>(way));
    if (way == 0) {
      while (!index.link_some(1, [n = 0]() mutable { return n++ < 3; })) {
      }
    }
    std::vector<std::vector<Hit>> found;
    for (std::size_t i = 0; i < 200; ++i) found.push_back(index.nearest(points[i * 45], {.k = 5}));
    answers.push_back(std::move(found));
    spheres.push_back(index.graph_stats().spheres);
    CHECK(sound(index));
  }
  for (std::size_t w = 1; w < answers.size(); ++w) {
    CHECK_EQ(spheres[w], spheres[0]);
    for (std::size_t i = 0; i < answers[0].size(); ++i) CHECK(same(answers[w][i], answers[0][i]));
  }
}
