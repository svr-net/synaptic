// The spheres within spheres a search goes down by (src/router.hpp).
#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "synaptic/bench.hpp"
#include "synaptic/common.hpp"
#include "synaptic/geometry.hpp"
#include "synaptic/space_file.hpp"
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

TEST(router, a_tag_that_is_asked_for_often_has_spheres_and_links_of_its_own) {
  const std::vector<Vec> points = bench::make_dataset(9000, 16, 12, 0.3, 8);
  EcHnsw index(space_of(16, Model::Spherical), HnswParams{});
  index.insert_batch(numbered(8000), {points.begin(), points.begin() + 8000}, 2);
  (void)index.nearest(points[0], {.k = 1});
  for (Label i = 0; i < 8000; i += 2) index.add_tag(i, "even");
  std::set<Label> with;
  for (Label i = 0; i < 8000; i += 2) with.insert(i);
  std::size_t own = 0;
  const auto ask = [&](std::size_t times) {  // the share found of the ten nearest that have the tag
    std::size_t right = 0;
    own = 0;
    for (std::size_t i = 0; i < times; ++i) {
      const Vec& q = points[i * 37 % points.size()];
      SearchStats stats;
      const auto found = index.nearest(q, {.k = 10, .tag = "even"}, &stats);
      if (!stats.channels.empty() && stats.channels[0].of_tag) ++own;
      CHECK_EQ(found.size(), std::size_t{10});
      const auto truly = index.nearest(q, {.k = 10, .tag = "even", .exact = true});
      for (const Hit& h : found) {
        CHECK(with.count(h.label) != 0);
        right += std::any_of(truly.begin(), truly.end(), [&](const Hit& t) { return t.label == h.label; }) ? 1 : 0;
      }
      if (!stats.channels.empty() && stats.channels[0].of_tag && stats.channels[0].closed) CHECK(same(found, truly));
    }
    return static_cast<double>(right) / static_cast<double>(10 * times);
  };
  const std::uint64_t before = index.memory_bytes();
  CHECK(ask(100) > 0.97);
  CHECK_EQ(own, std::size_t{0});  // not before they pay
  (void)ask(450);
  CHECK(ask(200) > 0.97);
  CHECK_EQ(own, std::size_t{200});
  CHECK(index.memory_bytes() > before);
  // What comes, goes and moves after that.
  for (Label i = 8000; i < 8060; ++i) {
    index.insert_point(i, points[i], {"even"});
    with.insert(i);
  }
  for (Label i = 0; i < 80; i += 2) {
    if (i % 4 == 0) {
      CHECK(index.remove_tag(i, "even"));
    } else {
      CHECK(index.remove(i));
    }
    with.erase(i);
  }
  for (Label i = 80; i < 120; i += 2) CHECK(index.update_vec(i, points[8500 + i]));
  for (Label i = 8000; i < 8010; ++i) {
    CHECK(index.remove(i));
    with.erase(i);
  }
  CHECK(index.add_tag(0, "even"));
  with.insert(0);
  CHECK(ask(200) > 0.97);
  CHECK_EQ(own, std::size_t{200});
  // Too much has changed: they are let go, and made anew when as many have asked.
  for (Label i = 8060; i < 8400; ++i) {
    index.insert_point(i, points[i], {"even"});
    with.insert(i);
  }
  CHECK(ask(50) > 0.97);
  CHECK_EQ(own, std::size_t{0});
  (void)ask(600);
  CHECK(ask(100) > 0.97);
  CHECK_EQ(own, std::size_t{100});
  // The entries get other numbers, and all are linked anew.
  CHECK(index.compact() > 0);
  CHECK(ask(50) > 0.97);
  CHECK_EQ(own, std::size_t{0});
  CHECK(sound(index));
}

TEST(router, a_space_asked_by_one_tag_alone_gets_its_links_when_they_pay) {
  const std::vector<Vec> points = bench::make_dataset(4000, 16, 12, 0.3, 12);
  EcHnsw index(space_of(16, Model::Spherical), HnswParams{});
  index.insert_batch(numbered(points.size()), points, 2);
  for (Label i = 0; i < 4000; i += 3) index.add_tag(i, "third");
  const auto looked = [&](const Vec& q) {  // whether it went by spheres, not compared all
    SearchStats stats;
    (void)index.nearest(q, {.k = 5, .tag = "third"}, &stats);
    return !stats.channels.empty();
  };
  std::size_t first = 0;
  while (first < 4000 && !looked(points[first])) ++first;
  CHECK(first > 1000 && first < 2000);
  for (std::size_t i = 0; i < 200; ++i) (void)looked(points[i]);
  std::size_t right = 0;
  for (std::size_t i = 0; i < 100; ++i) {
    const auto truly = index.nearest(points[i * 31], {.k = 5, .tag = "third", .exact = true});
    for (const Hit& h : index.nearest(points[i * 31], {.k = 5, .tag = "third"})) {
      right += std::any_of(truly.begin(), truly.end(), [&](const Hit& t) { return t.label == h.label; }) ? 1 : 0;
    }
  }
  CHECK(right >= 485);
  CHECK(sound(index));
}

TEST(router, spheres_of_a_file_that_cannot_be_are_refused) {
  const std::vector<Vec> points = bench::make_dataset(3000, 8, 20, 0.1, 5);
  EcHnsw index(space_of(8, Model::Spherical), HnswParams{});
  index.insert_batch(numbered(points.size()), points, 1);
  (void)index.nearest(points[0], {.k = 1});
  spacefile::Writer writer;
  writer.open_memory(true);
  CHECK(index.save_records(writer, true));
  const std::vector<std::uint8_t> file = writer.take();
  // What is said when the record of the spheres is changed before it is read; nothing when it loads.
  const auto refusal = [&](const std::function<void(std::vector<std::uint8_t>&)>& change) {
    spacefile::Reader reader;
    std::string why;
    CHECK(reader.open_memory(file.data(), file.size(), why));
    EcHnsw again(space_of(8, Model::Spherical), HnswParams{});
    std::uint8_t type = 0;
    std::vector<std::uint8_t> payload;
    std::size_t seen = 0;
    try {
      while (reader.next(type, payload) == spacefile::Reader::Next::Record) {
        if (type == spacefile::kSpheres && seen++ == 0) change(payload);
        spacefile::In in(payload.data(), payload.size());
        again.load_record(type, in);
      }
      again.finish_load();
    } catch (const std::runtime_error& e) {
      return std::string(e.what());
    }
    CHECK(seen > 0);
    CHECK(sound(again));
    CHECK(same(again.nearest(points[9], {.k = 5}), index.nearest(points[9], {.k = 5})));
    return std::string();
  };
  // The channel, whether it is whole, how many spheres, the judgement (9 bytes), how many follow; then the first: its number,
  // its room, its radius, whether it is divided, how many lie in it.
  CHECK_EQ(refusal([](auto&) {}), std::string());
  CHECK(refusal([](auto& x) { x[0] = 200; }).find("spheres of no channel") != std::string::npos);
  CHECK(refusal([](auto& x) { x[5] = x[6] = x[7] = x[8] = 0; }).find("fewer spheres than there were") != std::string::npos);
  CHECK(refusal([](auto& x) { x[22] = 0x7f; x[5] = 1; x[6] = x[7] = x[8] = 0; }).find("a sphere out of range") != std::string::npos);
  CHECK(refusal([](auto& x) { x.push_back(0); }).find("a record longer than its contents") != std::string::npos);
  // Spheres that do not hold what the index holds are not believed: they are made again.
  CHECK_EQ(refusal([](auto& x) {
             spacefile::Out one;
             one.u32(1);
             one.u8(1);
             one.u32(1);
             one.u8(0);
             one.u64(0);
             one.u32(0);
             x = one.bytes();
           }),
           std::string());
}

TEST(router, a_tag_that_all_have_but_one_does_not_give_that_one) {
  const std::vector<Vec> points = bench::make_dataset(3001, 16, 12, 0.3, 9);
  EcHnsw index(space_of(16, Model::Spherical), HnswParams{});
  index.insert_batch(numbered(3000), {points.begin(), points.begin() + 3000}, 1);
  for (Label i = 0; i < 3000; ++i) index.add_tag(i, "all");
  CHECK(same(index.nearest(points[5], {.k = 10, .tag = "all"}), index.nearest(points[5], {.k = 10})));
  CHECK(index.remove(7));
  index.insert_point(3000, points[3000]);
  for (const Hit& h : index.nearest(points[3000], {.k = 10, .tag = "all"})) CHECK(h.label != 3000 && h.label != 7);
}

TEST(router, what_lies_too_close_for_positions_in_short_is_told_apart) {
  // Two thousand entries within a thousandth of a radian, and as many spread out.
  for (const Model model : {Model::Spherical, Model::Elliptic}) {
    std::vector<Vec> points = bench::make_dataset(4000, 16, 12, 0.3, 10);
    Rng rng(4);
    for (std::size_t i = 0; i < 2000; ++i) {
      points[i] = points[0];
      for (double& x : points[i]) x += 0.0005 * (rng.uniform() - 0.5);
    }
    EcHnsw index(space_of(16, model), HnswParams{});
    index.insert_batch(numbered(points.size()), points, 2);
    std::size_t right = 0;
    for (std::size_t i = 0; i < 4000; i += 40) {
      const auto truly = index.nearest(points[i], {.k = 10, .exact = true});
      for (const Hit& h : index.nearest(points[i], {.k = 10})) {
        right += std::any_of(truly.begin(), truly.end(), [&](const Hit& t) { return t.label == h.label && t.dist == h.dist; }) ? 1 : 0;
      }
    }
    CHECK(right >= 970);
  }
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
