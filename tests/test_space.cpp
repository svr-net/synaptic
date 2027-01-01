// A space as the basis of a meaning engine: tags and the filter inside the beam, caps
// (entries with a scope) and how they meet, the graph for reasoning, batches on threads,
// and the file a space is saved in and loaded from - in C++ and in the language.
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <thread>
#include <unordered_set>

#include "synaptic/actor.hpp"
#include "synaptic/bench.hpp"
#include "synaptic/engine.hpp"
#include "synaptic/geometry.hpp"
#include "synaptic/math.hpp"
#include "synaptic/space_file.hpp"
#include "test_framework.hpp"

using namespace synaptic;

namespace {

Space make_space(std::size_t dim, Model model = Model::Elliptic) {
  Space s;
  s.manifold.dim = dim;
  s.manifold.model = model;
  return s;
}

/// An index over a clustered data set with a conformal field (the shape bench::run_hnsw uses).
struct Built {
  std::vector<Vec> data;
  std::vector<Vec> queries;
  std::unique_ptr<EcHnsw> index;
};

Built build(std::size_t n, std::size_t dim, std::uint64_t seed, HnswParams params = {}, bool insert = true) {
  Built b;
  std::vector<Vec> centres;
  b.data = bench::make_dataset(n, dim, 12, 0.35, seed, &centres);
  b.queries = bench::make_dataset(100, dim, 12, 0.35, seed + 1000);
  Space space = make_space(dim);
  space.field.add_anchor(Anchor{centres[0], 1.5, 0.4});
  space.field.add_anchor(Anchor{centres[1], -0.4, 0.3});
  params.seed = seed;
  b.index = std::make_unique<EcHnsw>(space, params);
  if (insert) {
    for (std::size_t i = 0; i < b.data.size(); ++i) b.index->insert_point(static_cast<Label>(i), b.data[i]);
  }
  return b;
}

double recall(const std::vector<Hit>& found, const std::vector<Hit>& truth) {
  if (truth.empty()) return 1.0;
  std::unordered_set<Label> labels;
  for (const Hit& h : truth) labels.insert(h.label);
  double hit = 0.0;
  for (const Hit& h : found) hit += labels.count(h.label) != 0 ? 1.0 : 0.0;
  return hit / static_cast<double>(truth.size());
}

bool same_hits(const std::vector<Hit>& a, const std::vector<Hit>& b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i].label != b[i].label || std::memcmp(&a[i].dist, &b[i].dist, sizeof(double)) != 0) return false;
  }
  return true;
}

/// The list of every label, as the graph's fingerprint.
std::vector<std::vector<Label>> graph_of(const EcHnsw& index, std::size_t n) {
  std::vector<std::vector<Label>> out;
  for (Label i = 0; i < n; ++i) {
    out.push_back(index.neighbors(i));
  }
  return out;
}

std::string temp_path(const std::string& name) {
  return (std::filesystem::temp_directory_path() / ("synaptic_space_" + std::to_string(::getpid()) + "_" + name)).string();
}

/// Writes the index's records and a COMMIT; returns the bytes written.
std::uint64_t save(EcHnsw& index, const std::string& path, bool full) {
  spacefile::Writer w;
  CHECK(w.open(path, full));
  CHECK(index.save_records(w, full));
  spacefile::Out commit;
  commit.u64(7);
  CHECK(w.record(spacefile::kCommit, commit));
  CHECK(w.close(true));
  return w.written();
}

/// Builds an index from every record of the file up to its last COMMIT.
std::unique_ptr<EcHnsw> load(const std::string& path, const Space& space, HnswParams params) {
  spacefile::Scan scan;
  std::string why;
  CHECK_MSG(spacefile::scan(path, scan, why), why);
  auto index = std::make_unique<EcHnsw>(space, params);
  spacefile::Reader in;
  CHECK(in.open(path, why));
  std::uint8_t type = 0;
  std::vector<std::uint8_t> payload;
  while (in.offset() < scan.limit) {
    CHECK(in.next(type, payload) == spacefile::Reader::Next::Record);
    spacefile::In r(payload.data(), payload.size());
    index->load_record(type, r);
  }
  index->finish_load();
  return index;
}

}  // namespace

// --- searches keep their state per thread ------------------------------------------------

TEST(space, searches_on_threads_give_the_digits_of_one_thread) {
  Built b = build(3000, 16, 11);
  const std::vector<std::vector<Hit>> four = b.index->nearest(b.queries, {.k = 10}, 4);
  const std::vector<std::vector<Hit>> one = b.index->nearest(b.queries, {.k = 10}, 1);
  CHECK_EQ(four.size(), b.queries.size());
  for (std::size_t i = 0; i < b.queries.size(); ++i) {
    CHECK(same_hits(four[i], b.index->nearest(b.queries[i], {.k = 10})));
    CHECK(same_hits(one[i], four[i]));
  }
  CHECK(b.index->nearest(std::vector<Vec>{}, {.k = 10}).empty());
  CHECK_THROWS(b.index->nearest({Vec{1.0, 0.0}}, {.k = 10}));
}

TEST(space, a_batch_builds_the_same_graph_on_any_number_of_threads) {
  Built a = build(2500, 12, 21, {}, false);
  Built b = build(2500, 12, 21, {}, false);
  std::vector<Label> labels(a.data.size());
  for (std::size_t i = 0; i < labels.size(); ++i) labels[i] = static_cast<Label>(i);
  CHECK_EQ(a.index->insert_batch(labels, a.data, 1), labels.size());
  CHECK_EQ(b.index->insert_batch(labels, b.data, 4), labels.size());
  std::string why;
  CHECK_MSG(a.index->check_invariants(&why), why);
  CHECK_MSG(b.index->check_invariants(&why), why);
  CHECK(graph_of(*a.index, labels.size()) == graph_of(*b.index, labels.size()));
  CHECK_EQ(a.index->size(), labels.size());
  Built c = build(2500, 12, 21);
  double batch = 0.0;
  double serial = 0.0;
  for (const Vec& q : a.queries) {
    batch += recall(a.index->nearest(q, {.k = 10}), a.index->nearest(q, {.k = 10, .exact = true}));
    serial += recall(c.index->nearest(q, {.k = 10}), c.index->nearest(q, {.k = 10, .exact = true}));
  }
  batch /= static_cast<double>(a.queries.size());
  serial /= static_cast<double>(a.queries.size());
  std::printf("    recall@10 of a batch-built graph %.4f, one insert after another %.4f\n", batch, serial);
  CHECK(batch >= 0.97);
  CHECK(batch >= serial - 0.02);
}

TEST(space, a_batch_on_the_threads_of_a_program_builds_the_same_graph) {
  // The threads of an actor system take the batch's parts (set_loops). A search keeps fewer than a part has entries, so
  // that most of those of its part before it are no choice of an entry.
  SystemConfig config;
  config.threads = 3;
  ActorSystem system(config);
  HnswParams params;
  params.ef_construction = 24;
  Built a = build(1500, 12, 23, params, false);
  Built b = build(1500, 12, 23, params, false);
  std::vector<Label> labels(a.data.size());
  for (std::size_t i = 0; i < labels.size(); ++i) labels[i] = static_cast<Label>(i);
  CHECK_EQ(a.index->insert_batch(labels, a.data, 1), labels.size());
  b.index->set_loops(system.loops());
  CHECK_EQ(b.index->insert_batch(labels, b.data, 4), labels.size());
  std::string why;
  CHECK_MSG(b.index->check_invariants(&why), why);
  CHECK(graph_of(*a.index, labels.size()) == graph_of(*b.index, labels.size()));
  const std::vector<std::vector<Hit>> shared = b.index->nearest(b.queries, {.k = 10}, 4);
  const std::vector<std::vector<Hit>> alone = b.index->nearest(b.queries, {.k = 10}, 1);  // one thread: the caller's
  for (std::size_t i = 0; i < b.queries.size(); ++i) CHECK(same_hits(shared[i], alone[i]));
  double sum = 0.0;
  for (const Vec& q : b.queries) sum += recall(b.index->nearest(q, {.k = 10}), b.index->nearest(q, {.k = 10, .exact = true}));
  CHECK(sum / static_cast<double>(b.queries.size()) >= 0.95);
}

TEST(space, a_batch_goes_into_a_graph_that_has_entries) {
  Built b = build(600, 8, 31);
  const std::vector<Vec> more = bench::make_dataset(1400, 8, 12, 0.35, 32);
  std::vector<Label> labels;
  for (std::size_t i = 0; i < more.size(); ++i) labels.push_back(static_cast<Label>(600 + i));
  b.index->remove(5);
  CHECK_EQ(b.index->insert_batch(labels, more), more.size());
  std::string why;
  CHECK_MSG(b.index->check_invariants(&why), why);
  CHECK_EQ(b.index->size(), 1999u);
  double sum = 0.0;
  for (const Vec& q : b.queries) sum += recall(b.index->nearest(q, {.k = 10}), b.index->nearest(q, {.k = 10, .exact = true}));
  CHECK(sum / static_cast<double>(b.queries.size()) >= 0.97);
  // Nothing goes in when one label is there already or a vector has the wrong size.
  CHECK_THROWS(b.index->insert_batch({5000, 600}, {more[0], more[1]}));
  CHECK_THROWS(b.index->insert_batch({5000, 5000}, {more[0], more[1]}));
  CHECK_THROWS(b.index->insert_batch({5000}, {Vec{1.0}}));
  CHECK_THROWS(b.index->insert_batch({5000}, {}));
  CHECK_EQ(b.index->size(), 1999u);
  CHECK(!b.index->contains(5000));
  // An index of tombstones only: the batch's first entry is the entry point.
  EcHnsw empty(make_space(3), HnswParams{});
  empty.insert_point(1, {1.0, 0.0, 0.0});
  empty.remove(1);
  CHECK_EQ(empty.insert_batch({2, 3, 4}, {{0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}, {1.0, 1.0, 0.0}}), 3u);
  CHECK_MSG(empty.check_invariants(&why), why);
  CHECK_EQ(empty.nearest({0.0, 1.0, 0.1}, {.k = 1}).at(0).label, 2u);
}

// --- tags: the filter inside the beam ----------------------------------------------------

TEST(space, a_tagged_search_fills_the_beam_with_matches_only) {
  Built b = build(4000, 16, 41);
  // Every tenth entry is "kind", entries 7, 1007 and 3007 are "rare".
  for (Label i = 0; i < 4000; i += 10) CHECK(b.index->add_tag(i, "kind"));
  for (const Label i : {7u, 1007u, 3007u}) CHECK(b.index->add_tag(i, "rare"));
  CHECK(!b.index->add_tag(10, "kind"));
  CHECK(!b.index->add_tag(99999, "kind"));
  double sum = 0.0;
  std::size_t post_filter_short = 0;
  for (const Vec& q : b.queries) {
    const std::vector<Hit> found = b.index->nearest(q, {.k = 10, .tag = "kind"});
    const std::vector<Hit> truth = b.index->nearest(q, {.k = 10, .tag = "kind", .exact = true});
    CHECK_EQ(found.size(), 10u);
    CHECK_EQ(truth.size(), 10u);
    for (const Hit& h : found) CHECK(h.label % 10 == 0);
    for (std::size_t i = 1; i < truth.size(); ++i) CHECK(truth[i - 1].dist <= truth[i].dist);
    sum += recall(found, truth);
    // Filtering the 10 nearest afterwards leaves fewer than 10 almost always.
    std::size_t kept = 0;
    for (const Hit& h : b.index->nearest(q, {.k = 10})) kept += h.label % 10 == 0 ? 1 : 0;
    post_filter_short += kept < 10 ? 1 : 0;
  }
  const double mean = sum / static_cast<double>(b.queries.size());
  std::printf("    recall@10 of the tag on 10%% of the entries %.4f; filtering afterwards came up short %zu of %zu times\n", mean,
              post_filter_short, b.queries.size());
  CHECK(mean >= 0.95);
  CHECK(post_filter_short > b.queries.size() / 2);
  // A tag on three entries: the beam reaches every one of them.
  for (const Vec& q : b.queries) {
    const std::vector<Hit> rare = b.index->nearest(q, {.k = 10, .tag = "rare"});
    CHECK(same_hits(rare, b.index->nearest(q, {.k = 10, .tag = "rare", .exact = true})));
  }
  // A tag on few entries (m * m <= ef * M_max0 * live) is scanned: the exact hits, with one distance for each entry that has
  // the tag and no hop of the graph; a tag on every entry goes through the beam.
  const auto with_tag = [&](const std::string& tag) { return b.index->nearest(b.queries[0], {.tag = tag, .exact = true}).size(); };
  CHECK_EQ(with_tag("kind"), 400u);
  for (Label i = 0; i < 4000; ++i) CHECK(b.index->add_tag(i, "all"));
  for (const Vec& q : b.queries) {
    SearchStats scan;
    CHECK(same_hits(b.index->nearest(q, {.k = 10, .tag = "kind"}, &scan), b.index->nearest(q, {.k = 10, .tag = "kind", .exact = true})));
    CHECK_EQ(scan.dist_evals, 400u);
    CHECK_EQ(scan.hops, 0u);
    SearchStats beam;
    CHECK(same_hits(b.index->nearest(q, {.k = 10, .tag = "all"}, &beam), b.index->nearest(q, {.k = 10})));
    CHECK(beam.hops > 0);
    CHECK(same_hits(b.index->nearest(q, {.k = 10, .tag = "all", .exact = true}), b.index->nearest(q, {.k = 10, .exact = true})));
  }
  CHECK(b.index->nearest(b.queries[0], {.k = 10, .tag = "nobody"}).empty());
  CHECK(b.index->nearest(b.queries[0], {.k = 10, .tag = "nobody", .exact = true}).empty());
  CHECK((b.index->tags_of(7) == std::vector<std::string>{"rare", "all"}));  // in the order first used
  CHECK((b.index->tags_of(10) == std::vector<std::string>{"kind", "all"}));
  CHECK(b.index->remove_tag(7, "rare"));
  CHECK(!b.index->remove_tag(7, "rare"));
  CHECK(!b.index->remove_tag(7, "nobody"));
  CHECK((b.index->tags_of(7) == std::vector<std::string>{"all"}));
  CHECK(b.index->tags_of(99999).empty());
  CHECK_EQ(with_tag("rare"), 2u);
  CHECK_EQ(with_tag("nobody"), 0u);
  // A removed entry is never a match.
  b.index->remove(1007);
  for (const Hit& h : b.index->nearest(b.data[1007], {.k = 10, .tag = "rare"})) CHECK(h.label != 1007);
  CHECK_EQ(b.index->nearest(b.data[1007], {.k = 10, .tag = "rare", .exact = true}).size(), 1u);
}

// --- spheres: entries with a radius ------------------------------------------------------

TEST(space, how_two_spheres_meet_is_exact) {
  EcHnsw index(make_space(3), HnswParams{});
  const double pi = 3.14159265358979323846;
  const auto at = [](double theta) { return Vec{std::cos(theta), std::sin(theta), 0.0}; };
  index.insert_sphere(1, at(0.0), 0.5, {"concept"});  // A
  index.insert_sphere(2, at(0.1), 0.2);               // B, inside A: 0.1 + 0.2 <= 0.5
  index.insert_sphere(3, at(0.6), 0.3);               // C, which crosses A
  index.insert_sphere(4, at(1.4), 0.1);               // D, apart from A
  index.insert_point(6, at(0.3));                     // a point inside A
  CHECK(index.meets(2, Meet::Inside) == std::vector<Label>{1});
  CHECK(index.meets(1, Meet::Overlaps) == std::vector<Label>{3});
  CHECK(index.meets(4, Meet::Inside).empty() && index.meets(4, Meet::Overlaps).empty());
  // Two spheres whose radii add up to their distance exactly meet in one point: they do not cross.
  const double d = index.space().manifold.geodesic(at(0.0), at(1.4));
  index.insert_sphere(7, at(0.0), d / 2);
  index.insert_sphere(8, at(1.4), d / 2);
  CHECK(index.meets(7, Meet::Overlaps) == std::vector<Label>{3});
  // A radius over the diameter is the diameter: the whole space holds everything.
  index.insert_sphere(9, at(2.0), 100.0);
  CHECK_EQ(index.radius_of(9), pi / 2);
  CHECK_THROWS(index.insert_sphere(10, at(0.0), -1.0));
  CHECK_THROWS(index.insert_sphere(10, at(0.0), std::nan("")));
  CHECK_THROWS(index.meets(12345, Meet::Inside));
  CHECK_EQ(index.radius_of(12345), -1.0);
  CHECK(!index.set_radius(12345, 1.0));
  CHECK_THROWS(index.set_radius(1, -0.5));
  const auto labels = [](const std::vector<Hit>& hits) {
    std::vector<Label> out;
    for (const Hit& h : hits) out.push_back(h.label);
    return out;
  };
  CHECK((labels(index.over(at(0.05))) == std::vector<Label>{2, 1, 7, 9}));  // the smallest first
  CHECK((labels(index.over(2)) == std::vector<Label>{1, 7, 9}));
  CHECK((labels(index.under(1)) == std::vector<Label>{2, 6}));  // by distance from A's centre; 7 is larger than A
  // A point that is given a radius holds what lies within it, and lets go of it when it is a point again.
  CHECK(index.under(6).empty());
  CHECK(index.grade_of(6) == Grade::Point);
  CHECK(index.set_radius(6, 0.45));
  CHECK_EQ(index.radius_of(6), 0.45);
  CHECK(index.grade_of(6) == Grade::Sphere);
  CHECK((labels(index.under(6)) == std::vector<Label>{2}));
  CHECK((labels(index.over(2)) == std::vector<Label>{6, 1, 7, 9}));
  std::string why;
  CHECK_MSG(index.check_invariants(&why), why);
  CHECK(index.set_radius(6, 0.0));
  CHECK(index.grade_of(6) == Grade::Point);
  CHECK((labels(index.over(2)) == std::vector<Label>{1, 7, 9}));
  index.remove(7);
  CHECK((labels(index.over(2)) == std::vector<Label>{1, 9}));
  CHECK_MSG(index.check_invariants(&why), why);
}

TEST(space, what_lies_in_what_agrees_with_every_pair) {
  // 300 points and 60 spheres at random; each answer against every pair.
  const std::vector<Vec> data = bench::make_dataset(360, 6, 8, 0.4, 51);
  EcHnsw index(make_space(6), HnswParams{});
  Rng rng(52);
  std::vector<double> radii;
  for (std::size_t i = 0; i < data.size(); ++i) {
    radii.push_back(i % 6 == 0 ? 0.05 + 0.6 * rng.uniform() : 0.0);
    if (radii[i] > 0.0) {
      index.insert_sphere(i, data[i], radii[i]);
    } else {
      index.insert_point(i, data[i]);
    }
  }
  const auto labels = [](const std::vector<Hit>& hits) {
    std::set<Label> out;
    for (const Hit& h : hits) out.insert(h.label);
    return out;
  };
  for (Label a = 0; a < data.size(); a += 7) {
    std::set<Label> over, under, overlapping, containing;
    for (Label b = 0; b < data.size(); ++b) {
      const double d = index.space().manifold.geodesic(data[a], data[b]);
      if (radii[b] > 0.0 && d <= radii[b]) containing.insert(b);
      if (a == b) continue;
      const bool in_b = radii[b] > 0.0 && d + radii[a] <= radii[b];
      const bool in_a = radii[a] > 0.0 && d + radii[b] <= radii[a];
      if (in_b) over.insert(b);
      if (in_a) under.insert(b);
      if (radii[a] > 0.0 && radii[b] > 0.0 && !in_a && !in_b && d < radii[a] + radii[b]) overlapping.insert(b);
    }
    CHECK(labels(index.over(a)) == over);
    CHECK(labels(index.under(a)) == under);
    CHECK(labels(index.over(data[a])) == containing);
    if (radii[a] > 0.0) {
      const std::vector<Label> met = index.meets(a, Meet::Overlaps);
      CHECK(std::set<Label>(met.begin(), met.end()) == overlapping);
    }
  }
}

// --- the file of a space -----------------------------------------------------------------

TEST(space, a_saved_index_loads_to_the_same_hits_and_digits) {
  HnswParams params;
  params.M = 8;
  params.ef_construction = 64;
  Built b = build(1200, 10, 71, params);
  for (Label i = 0; i < 1200; i += 9) b.index->add_tag(i, "nine");
  for (Label i = 0; i < 1200; i += 50) b.index->set_radius(i, 0.2);
  for (Label i = 3; i < 1200; i += 101) b.index->remove(i);
  const std::string path = temp_path("index.space");
  const std::uint64_t whole = save(*b.index, path, true);
  std::unique_ptr<EcHnsw> loaded = load(path, b.index->space(), b.index->params());
  const auto same = [&](const EcHnsw& x, const EcHnsw& y) {
    std::string why;
    CHECK_MSG(y.check_invariants(&why), why);
    CHECK_EQ(x.size(), y.size());
    CHECK_EQ(x.tombstones(), y.tombstones());
    CHECK_EQ(x.nearest(b.queries[0], {.tag = "nine", .exact = true}).size(), y.nearest(b.queries[0], {.tag = "nine", .exact = true}).size());
    for (const Vec& q : b.queries) {
      CHECK(same_hits(x.nearest(q, {.k = 10}), y.nearest(q, {.k = 10})));
      CHECK(same_hits(x.nearest(q, {.k = 5, .tag = "nine"}), y.nearest(q, {.k = 5, .tag = "nine"})));
      CHECK(same_hits(x.over(q), y.over(q)));
    }
    for (Label i = 0; i < 1500; ++i) {
      CHECK(x.tags_of(i) == y.tags_of(i));
      CHECK_EQ(x.radius_of(i), y.radius_of(i));
      CHECK(x.neighbors(i) == y.neighbors(i));
    }
  };
  same(*b.index, *loaded);
  // The next insert lands in the same place.
  const Vec extra = bench::make_dataset(1, 10, 1, 0.3, 72)[0];
  b.index->insert_point(5000, extra);
  loaded->insert_point(5000, extra);
  CHECK(b.index->neighbors(5000) == loaded->neighbors(5000));
  // Changes after a save are appended: new entries whole, changed lists, flags and tags alone.
  std::vector<Label> labels;
  const std::vector<Vec> more = bench::make_dataset(299, 10, 12, 0.35, 73);
  for (std::size_t i = 0; i < more.size(); ++i) labels.push_back(static_cast<Label>(1200 + i));
  b.index->insert_batch(labels, more);
  b.index->add_tag(1250, "late");
  b.index->remove(20);
  b.index->update_vec(30, more[3]);
  b.index->set_radius(40, 0.1);
  const std::uint64_t appended = save(*b.index, path, false);
  std::printf("    file: %llu bytes whole for 1200 entries, %llu bytes appended for 300 more and 4 changes\n",
              static_cast<unsigned long long>(whole), static_cast<unsigned long long>(appended));
  CHECK(appended < whole);
  loaded = load(path, b.index->space(), b.index->params());
  same(*b.index, *loaded);
  CHECK((loaded->tags_of(1250) == std::vector<std::string>{"late"}));
  // Saved again with nothing changed: the state alone.
  CHECK(save(*b.index, path, false) < 200u);
  // After compact the ids change: the next save is whole whatever was asked.
  b.index->compact();
  CHECK(b.index->needs_full_save());
  save(*b.index, path, true);
  loaded = load(path, b.index->space(), b.index->params());
  same(*b.index, *loaded);
  std::remove(path.c_str());
}

TEST(space, a_cut_file_loads_to_its_last_commit_and_damage_is_found) {
  Built b = build(300, 6, 81);
  const std::string path = temp_path("cut.space");
  save(*b.index, path, true);
  const auto first_size = std::filesystem::file_size(path);
  const std::vector<Vec> more = bench::make_dataset(50, 6, 4, 0.3, 82);
  for (std::size_t i = 0; i < more.size(); ++i) b.index->insert_point(static_cast<Label>(300 + i), more[i]);
  save(*b.index, path, false);
  const auto full_size = std::filesystem::file_size(path);
  spacefile::Scan scan;
  std::string why;
  CHECK_MSG(spacefile::scan(path, scan, why), why);
  CHECK_EQ(scan.limit, full_size);
  CHECK(spacefile::ends_with_commit(path, full_size, 7));
  CHECK(!spacefile::ends_with_commit(path, full_size, 8));
  CHECK(!spacefile::ends_with_commit(path, full_size - 1, 7));
  // Cut in the middle of the second save: the first save is what the file holds.
  std::filesystem::resize_file(path, first_size + (full_size - first_size) / 2);
  CHECK_MSG(spacefile::scan(path, scan, why), why);
  CHECK_EQ(scan.limit, first_size);
  std::unique_ptr<EcHnsw> loaded = load(path, b.index->space(), b.index->params());
  CHECK_EQ(loaded->size(), 300u);
  // A byte changed inside the first save: damage, not a cut.
  {
    std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(static_cast<std::streamoff>(first_size / 2));
    char c = 0;
    f.read(&c, 1);
    f.seekp(static_cast<std::streamoff>(first_size / 2));
    c = static_cast<char>(c ^ 0x40);
    f.write(&c, 1);
  }
  CHECK(!spacefile::scan(path, scan, why));
  CHECK(why.find("damaged") != std::string::npos);
  // Not a space file; a file with no commit.
  {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << "hello";
  }
  CHECK(!spacefile::scan(path, scan, why));
  CHECK(why.find("not a saved space") != std::string::npos);
  {
    spacefile::Writer w;
    CHECK(w.open(path, true));
    CHECK(w.close(false));
  }
  CHECK(!spacefile::scan(path, scan, why));
  CHECK(why.find("no complete save") != std::string::npos);
  std::remove(path.c_str());
  CHECK(!spacefile::scan(path, scan, why));
  CHECK_EQ(spacefile::crc32(reinterpret_cast<const std::uint8_t*>("123456789"), 9), 0xCBF43926u);
}

TEST(space, records_that_do_not_fit_are_refused) {
  EcHnsw index(make_space(3), HnswParams{});
  const auto refuse = [&](std::uint8_t type, const spacefile::Out& p) {
    spacefile::In in(p.bytes().data(), p.size());
    CHECK_THROWS(index.load_record(type, in));
  };
  spacefile::Out p;
  p.u32(5);  // an entry out of order
  refuse(spacefile::kNode, p);
  p.clear();
  p.u32(0);  // a change to an entry that does not exist
  refuse(spacefile::kLinks, p);
  p.clear();
  p.u32(3);  // tags out of order
  p.u32(0);
  refuse(spacefile::kTags, p);
  p.clear();
  p.u32(1);  // a state for another number of entries
  refuse(spacefile::kState, p);
  p.clear();
  p.u32(0);  // a vector of the wrong dimension
  p.u64(1);
  p.i32(0);
  p.u8(0);
  p.f64(0.0);
  p.u32(0);
  p.u32(2);
  p.f64(1.0);
  p.f64(0.0);
  refuse(spacefile::kNode, p);
}

TEST(space, a_list_longer_than_its_cap_is_refused_on_load) {
  // An entry whose list on layer 0 is longer than M_max0 does not fit the index's storage.
  HnswParams params;
  params.M = 4;
  params.M_max0 = 4;
  EcHnsw index(make_space(3), params);
  CHECK_EQ(index.params().M_max0, 4u);
  spacefile::Out p;
  p.u32(0);  // the entry: id, label, level, tombstone, radius, tags, the point
  p.u64(1);
  p.i32(0);
  p.u8(0);
  p.f64(0.0);
  p.u32(0);
  p.u32(3);
  p.f64(1.0);
  p.f64(0.0);
  p.f64(0.0);
  p.u32(1);  // one layer, five links
  p.u32(5);
  for (std::uint32_t i = 0; i < 5; ++i) p.u32(0);
  spacefile::In in(p.bytes().data(), p.size());
  CHECK_THROWS(index.load_record(spacefile::kNode, in));
}

TEST(space, a_file_with_layers_of_links_loads) {
  // Before 15.0 an entry had links on as many layers as its level said: those of the lowest are all that is read.
  EcHnsw index(make_space(3), HnswParams{});
  const Vec points[2] = {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
  for (std::uint32_t i = 0; i < 2; ++i) {
    spacefile::Out p;
    p.u32(i);
    p.u64(i + 1);
    p.i32(2);
    p.u8(0);
    p.f64(0.0);
    p.u32(0);
    p.u32(3);
    for (const double x : points[i]) p.f64(x);
    p.u32(3);
    for (int layer = 0; layer < 3; ++layer) {
      p.u32(1);
      p.u32(1 - i);
    }
    spacefile::In in(p.bytes().data(), p.size());
    index.load_record(spacefile::kNode, in);
    spacefile::Out g;
    g.u32(i);
    g.u8(1);
    g.u8(0);
    g.u32(0);
    spacefile::In grade(g.bytes().data(), g.size());
    index.load_record(spacefile::kGrade, grade);
  }
  spacefile::Out state;
  state.u32(2);
  state.u32(0);
  state.i32(2);
  state.u64(2);
  state.u64(0);
  for (int word = 0; word < 4; ++word) state.u64(1);
  state.u32(0);
  spacefile::In in(state.bytes().data(), state.size());
  index.load_record(spacefile::kState, in);
  index.finish_load();
  std::string why;
  CHECK_MSG(index.check_invariants(&why), why);
  CHECK(index.neighbors(1) == std::vector<Label>{2});
  CHECK_EQ(index.nearest(points[1], {.k = 1})[0].label, Label{2});
}

TEST(space, where_an_entry_lies_is_given_to_the_bit) {
  Built b = build(50, 8, 31);
  Vec at;
  CHECK(b.index->point_of(7, at));
  CHECK(at == normalize(b.data[7]));
  const std::vector<Vec> more = bench::make_dataset(3000, 8, 12, 0.35, 32);
  for (std::size_t i = 0; i < more.size(); ++i) b.index->insert_point(static_cast<Label>(1000 + i), more[i]);
  CHECK(b.index->point_of(7, at));
  CHECK(at == normalize(b.data[7]));
  CHECK(b.index->update_vec(7, more[0]));
  CHECK(b.index->point_of(7, at));
  CHECK(at == normalize(more[0]));
  CHECK(!b.index->point_of(8000, at));
}

namespace {

/// A backend that runs the kernels of the bound that lets a search skip distances (MAP
/// kernels with 7 scalars) from their description, and checks each result against the
/// distance it bounds; it hands every other kernel back.
std::atomic<std::size_t> bounds_checked{0};
std::atomic<std::size_t> bounds_over{0};
int run_bound(void*, const synaptic_math_kernel* k, double* out) {
  if (k->shape != SYNAPTIC_MATH_MAP || k->n_scalars != 7 || k->n_inputs != 2) return 0;
  math::run_described(*k, out);
  const double* omegas = k->inputs[0].data;
  const double* d = k->inputs[1].data;
  const double omega_u = k->scalars[1];
  const double scale = k->scalars[2];
  for (std::size_t r = 0; r < k->n; ++r) {
    // The conformal distance on the elliptic model, from the dot product.
    const double exact = (0.5 * (omega_u + omegas[r])) * (scale * math::acos_clip(std::fabs(d[r])));
    if (!(out[r] <= exact * exact * (1.0 + 1e-13))) bounds_over.fetch_add(1);
    bounds_checked.fetch_add(1);
  }
  return 1;
}

}  // namespace

TEST(space, the_bound_that_skips_distances_is_under_each_distance) {
  const synaptic_math_vtable vtable{&run_bound};
  CHECK(math::register_backend("bound_check", vtable, nullptr));
  bool known = false;
  const math::Backend* backend = math::find_backend("bound_check", &known);
  CHECK(backend != nullptr);
  HnswParams limited;  // each entry is linked by a search of its own, which asks for the bounds
  limited.memory = std::uint64_t{1} << 30;
  Built a = build(1500, 12, 41, limited, false);
  Built b = build(1500, 12, 41, limited, false);
  Space space = b.index->space();
  space.manifold.backend = backend;
  HnswParams params = b.index->params();
  b.index = std::make_unique<EcHnsw>(space, params);
  for (std::size_t i = 0; i < a.data.size(); ++i) {
    a.index->insert_point(static_cast<Label>(i), a.data[i]);
    b.index->insert_point(static_cast<Label>(i), a.data[i]);
  }
  std::printf("    %zu bounds checked\n", bounds_checked.load());
  CHECK(bounds_checked.load() > 10000);
  CHECK_EQ(bounds_over.load(), 0u);
  // The bounds from the description skip what the compiled loop skips: the same graph, the
  // same hits.
  CHECK(graph_of(*a.index, a.data.size()) == graph_of(*b.index, a.data.size()));
  for (const Vec& q : a.queries) CHECK(same_hits(a.index->nearest(q, {.k = 10}), b.index->nearest(q, {.k = 10})));
}

TEST(space, the_described_kernels_build_the_graph_of_the_compiled_loops) {
  // Every kernel of the index from its description (the backend `shared`): the dot products,
  // the bounds, the distances and the chords give the digits of the loops the CPU runs.
  bool known = false;
  const math::Backend* shared = math::find_backend("shared", &known);
  CHECK(shared != nullptr);
  Built a = build(1200, 12, 43, {}, false);
  Built b = build(1200, 12, 43, {}, false);
  Space space = b.index->space();
  space.manifold.backend = shared;
  b.index = std::make_unique<EcHnsw>(space, b.index->params());
  std::vector<Label> labels(a.data.size());
  for (std::size_t i = 0; i < labels.size(); ++i) labels[i] = static_cast<Label>(i);
  // A few points twice, so that some pairs are near (the chords).
  for (std::size_t i = 0; i < 20; ++i) a.data[600 + i] = a.data[i];
  CHECK_EQ(a.index->insert_batch(labels, a.data, 2), labels.size());
  CHECK_EQ(b.index->insert_batch(labels, a.data, 2), labels.size());
  CHECK(graph_of(*a.index, labels.size()) == graph_of(*b.index, labels.size()));
  for (const Vec& q : a.queries) {
    CHECK(same_hits(a.index->nearest(q, {.k = 10}), b.index->nearest(q, {.k = 10})));
    CHECK(same_hits(a.index->nearest(q, {.k = 10, .exact = true}), b.index->nearest(q, {.k = 10, .exact = true})));
  }
}

TEST(space, memory_is_counted_per_entry) {
  Built b = build(2000, 32, 91);
  const std::uint64_t bytes = b.index->memory_bytes();
  // At least the vectors themselves; at most what vectors and full lists would take.
  CHECK(bytes > 2000u * 32u * 8u);
  CHECK(bytes < 2000u * (32u * 8u + 2u * 32u * 4u + 600u));
}

// --- in the language -----------------------------------------------------------------------

namespace {

struct Lines {
  SpinWord word;
  std::vector<std::string> lines;
};

std::vector<std::string> run_program(const std::string& source, bool* ok = nullptr) {
  Lines out;
  EngineOptions options;
  options.out = [&out](std::string_view line) {
    const SpinHold hold(out.word);
    out.lines.emplace_back(line);
  };
  std::vector<Diagnostic> diagnostics;
  bool good = false;
  {
    Engine engine(std::move(options));
    good = engine.run(source, diagnostics);
  }
  if (ok != nullptr) *ok = good;
  if (!good && ok == nullptr) {
    std::string text;
    for (const Diagnostic& d : diagnostics) text += d.code + " line " + std::to_string(d.span.line) + ": " + d.message + "\n";
    CHECK_MSG(good, "the program failed:\n" << text);
  }
  return out.lines;
}

const char* kSpace = R"(
space S { dim: 4, model: elliptic, M: 6, ef_search: 24, seed: 5 }
)";

}  // namespace

TEST(space_lang, tags_spheres_and_many_searches_in_a_program) {
  const std::vector<std::string> lines = run_program(std::string(kSpace) + R"(
var names: List<String> = [];
var places: List<Vec> = [];
for i in 0 .. 300 {
  let t = float(i);
  names = push(names, "p" + str(i));
  places = push(places, [sin(t), cos(t * 1.3), sin(t * 0.7), cos(t * 2.1)]);
}
put(S, names, at: places);
put(S, "q", at: [1.0, 0.2, 0.0, 0.0], tags: ["kind", "rare"]);
put(S, "p3", tags: "kind");
print(size(S), tags(S, "q"), tags(S, "p3"), remove(S, "p4", tags: "kind"), remove(S, "nobody", tags: "kind"));
let near = nearest(S, [1.0, 0.0, 0.0, 0.0], 5, tag: "kind");
let truth = nearest(S, [1.0, 0.0, 0.0, 0.0], 5, tag: "kind", exact: true);
print(len(near), len(truth), near == truth, truth[0].name);
put(S, "animal", at: [1.0, 0.0, 0.0, 0.0], radius: 0.6);
put(S, "dog", at: [1.0, 0.1, 0.0, 0.0], radius: 0.2, tags: ["concept"]);
put(S, "plant", at: [0.0, 0.0, 1.0, 0.0], radius: 0.3);
print(meets(S, "dog", "inside"), meets(S, "plant", "inside"), meets(S, "plant", "overlaps"));
print(radius(S, "dog"));
put(S, "dog", radius: 0.25);
var over: List<String> = [];
for h in over(S, "dog") {
  over = push(over, h.name);
}
print(radius(S, "dog"), over, len(over(S, [1.0, 0.05, 0.0, 0.0])) >= 2, under(S, "animal")[0].name);
let many = nearest(S, [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0]], 3);
print(len(many), len(many[0]), many[1][0].name == nearest(S, [0.0, 1.0, 0.0, 0.0], 1)[0].name);
print(size(S, "bytes") > 300 * 4 * 8);
)");
  CHECK_EQ(lines.size(), 7u);
  if (lines.size() < 7) return;
  CHECK_EQ(lines[0], "301 [kind, rare] [kind] 0 0");
  CHECK_EQ(lines[1], "2 2 true q");  // "q" and "p3" carry the tag
  CHECK_EQ(lines[2], "[animal] [] []");
  CHECK_EQ(lines[3], "0.2");
  CHECK_EQ(lines[4], "0.25 [animal] true dog");
  CHECK_EQ(lines[5], "2 3 true");
  CHECK_EQ(lines[6], "true");
}

TEST(space_lang, a_space_saved_by_one_program_is_loaded_by_another) {
  const std::string path = temp_path("program.space");
  std::remove(path.c_str());
  const std::string build_part = std::string(kSpace) + R"(
for i in 0 .. 400 {
  let t = float(i);
  put(S, "p" + str(i), at: [sin(t), cos(t * 1.3), sin(t * 0.7), cos(t * 2.1)], tags: ["all"]);
}
zoom(S, 2.5, at: [1.0, 0.0, 0.0, 0.0], width: 0.4);
put(S, "c", at: [0.0, 1.0, 0.0, 0.0], radius: 0.5);
remove(S, "p7");
)";
  const std::string query_part = R"(
for h in nearest(S, [0.3, 0.5, -0.2, 0.7], 5) {
  print(h.name, h.dist);
}
print(point(S, [1.0, 0.0, 0.0, 0.0]) ~ point(S, "p9"), size(S), radius(S, "c"), tags(S, "p9"));
)";
  const std::vector<std::string> first =
      run_program(build_part + "match (save(S, \"" + path + "\")) {\n  Ok(n) => { print(n); }\n  Err(e) => { print(e); }\n}\n" + query_part);
  const std::vector<std::string> second =
      run_program(std::string(kSpace) + "match (load(S, \"" + path + "\")) {\n  Ok(n) => { print(n); }\n  Err(e) => { print(e); }\n}\n" + query_part);
  CHECK_EQ(first.size(), 7u);
  CHECK_EQ(second.size(), 7u);
  if (first.size() != 7 || second.size() != 7) return;
  CHECK(std::stoll(first[0]) > 0);
  CHECK_EQ(second[0], "400");
  for (std::size_t i = 1; i < 7; ++i) CHECK_EQ(first[i], second[i]);
  // The second program adds and saves again: an append, smaller than the whole.
  const std::string grow = std::string(kSpace) + "let _ = load(S, \"" + path + "\");\n" + R"(
put(S, "late", at: [0.3, 0.5, -0.2, 0.7]);
match (save(S, ")" + path + R"(")) {
  Ok(n) => { print(n); }
  Err(e) => { print(e); }
}
)";
  const std::vector<std::string> grown = run_program(grow);
  CHECK_EQ(grown.size(), 1u);
  if (grown.size() == 1) {
    std::printf("    a program's save: %s bytes whole, %s bytes appended for one more entry\n", first[0].c_str(), grown[0].c_str());
    CHECK(std::stoll(grown[0]) < std::stoll(first[0]) / 4);
  }
  const std::vector<std::string> third =
      run_program(std::string(kSpace) + "let _ = load(S, \"" + path + "\");\nprint(size(S), nearest(S, [0.3, 0.5, -0.2, 0.7], 1)[0].name);\n");
  CHECK((third == std::vector<std::string>{"401 late"}));
  // Errors are values: a space that is not empty, a file that is not there, another shape.
  const std::vector<std::string> errors = run_program(R"(
space S { dim: 4, model: elliptic }
space T { dim: 5, model: elliptic }
put(S, "x", at: [1.0, 0.0, 0.0, 0.0]);
match (load(S, ")" + path + R"(")) {
  Ok(n) => { print(n); }
  Err(e) => { print(e); }
}
match (load(T, ")" + path + R"(")) {
  Ok(n) => { print(n); }
  Err(e) => { print(e); }
}
match (load(T, ")" + path + R"(.missing")) {
  Ok(n) => { print(n); }
  Err(e) => { print(e); }
}
)");
  CHECK_EQ(errors.size(), 3u);
  if (errors.size() == 3) {
    CHECK(errors[0].find("needs an empty space") != std::string::npos);
    CHECK(errors[1].find("holds a space of dim 4") != std::string::npos);
    CHECK(errors[2].find("cannot open") != std::string::npos);
  }
  // A file whose names are not the labels of its entries (one label moved to the label of
  // the removed entry, its CRC made good again) is refused, and the space stays empty:
  // the index the router had loaded goes with the names.
  {
    std::vector<std::uint8_t> bytes;
    {
      std::FILE* f = std::fopen(path.c_str(), "rb");
      CHECK(f != nullptr);
      if (f == nullptr) return;
      std::uint8_t buf[4096];
      std::size_t got = 0;
      while ((got = std::fread(buf, 1, sizeof buf, f)) > 0) bytes.insert(bytes.end(), buf, buf + got);
      std::fclose(f);
    }
    const auto get32 = [&](std::size_t at) {
      return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 |
             static_cast<std::uint32_t>(bytes[at + 2]) << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
    };
    const auto get64 = [&](std::size_t at) { return static_cast<std::uint64_t>(get32(at)) | static_cast<std::uint64_t>(get32(at + 4)) << 32; };
    std::set<std::uint64_t> labels;
    std::uint64_t next = 0;
    std::size_t first_record = 0;  // where the first NAMES record starts
    std::size_t first_label = 0;   // where its first label is
    for (std::size_t at = spacefile::kHeaderBytes; at + 5 <= bytes.size();) {
      const std::uint8_t type = bytes[at];
      const std::uint32_t n = get32(at + 1);
      const std::size_t body = at + 5;
      if (type == spacefile::kCoord) next = get64(body);
      if (type == spacefile::kNames) {
        std::size_t q = body + 4;
        for (std::uint32_t i = 0, count = get32(body); i < count; ++i) {
          const std::uint8_t op = bytes[q];
          const std::uint64_t label = get64(q + 1);
          if (first_label == 0) {
            first_record = at;
            first_label = q + 1;
          }
          q += 9;
          if (op == 1) {
            labels.insert(label);
            q += 4 + get32(q);
          } else {
            labels.erase(label);
          }
        }
      }
      at = body + n + 4;
    }
    std::uint64_t gap = 1;
    while (labels.count(gap) != 0) ++gap;
    CHECK(gap < next && first_label != 0);
    if (gap >= next || first_label == 0) return;
    for (int i = 0; i < 8; ++i) bytes[first_label + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(gap >> (8 * i));
    const std::uint32_t n = get32(first_record + 1);
    const std::uint32_t crc = spacefile::crc32(bytes.data() + first_record + 5, n, spacefile::crc32(bytes.data() + first_record, 5));
    for (int i = 0; i < 4; ++i) bytes[first_record + 5 + n + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(crc >> (8 * i));
    const std::string bad = path + ".bad";
    std::FILE* f = std::fopen(bad.c_str(), "wb");
    CHECK(f != nullptr);
    if (f == nullptr) return;
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
    const std::vector<std::string> refused = run_program(std::string(kSpace) + R"(
match (load(S, ")" + bad + R"(")) {
  Ok(n) => { print(n); }
  Err(e) => { print(e); }
}
print(size(S), len(nearest(S, [0.3, 0.5, -0.2, 0.7], 3)));
match (load(S, ")" + path + R"(")) {
  Ok(n) => { print(n); }
  Err(e) => { print(e); }
}
print(size(S), nearest(S, [0.3, 0.5, -0.2, 0.7], 1)[0].name);
)");
    CHECK_EQ(refused.size(), 4u);
    if (refused.size() == 4) {
      CHECK(refused[0].find("are not the labels of its 401 entries") != std::string::npos);
      CHECK_EQ(refused[1], "0 0");
      CHECK_EQ(refused[2], "401");
      CHECK_EQ(refused[3], "401 late");
    }
    std::remove(bad.c_str());
  }
  std::remove(path.c_str());
}

TEST(space_lang, the_checker_knows_the_calls_of_a_space) {
  bool ok = true;
  (void)run_program("space S { dim: 3, model: elliptic }\ndef f() { put(S, \"a\", at: [1.0, 0.0, 0.0], radius: 0.5); }\n", &ok);
  CHECK(!ok);  // actor_io is not declared
  (void)run_program("space S { dim: 3, model: elliptic }\nlet x = nearest(S, [1.0, 0.0, 0.0], 2, tag: 7);\n", &ok);
  CHECK(!ok);  // the tag is a String
  (void)run_program("space S { dim: 3, model: elliptic }\nlet x = save(S, \"p\") + 1;\n", &ok);
  CHECK(!ok);  // a Result, not an Int
  (void)run_program("space S { dim: 3, model: elliptic }\nput(S, \"a\", at: [1.0, 0.0], tags: [\"t\"]);\n", &ok);
  CHECK(!ok);  // two coordinates in a space of three
  (void)run_program("space S { dim: 3, model: elliptic }\nlet x = prepare(S, 20);\n", &ok);
  CHECK(!ok);  // for how long is a Duration
}

// --- measured at 10^5 entries ------------------------------------------------------------

namespace {

double seconds_since(std::chrono::steady_clock::time_point t) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}

/// The resident memory of this process, from /proc/self/statm (0 where there is none).
double rss_mb() {
  std::ifstream f("/proc/self/statm");
  long pages = 0;
  long resident = 0;
  if (!(f >> pages >> resident)) return 0.0;
  return static_cast<double>(resident) * static_cast<double>(::sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0);
}

}  // namespace

BENCH(space_basis_at_1e5_entries) {
  const std::size_t n = 100000;
  const std::size_t dim = 32;
  std::vector<Vec> centres;
  const std::vector<Vec> data = bench::make_dataset(n, dim, 32, 0.35, 42, &centres);
  const std::vector<Vec> queries = bench::make_dataset(1000, dim, 32, 0.35, 43);
  Space space = make_space(dim);
  for (std::size_t a = 0; a < 4; ++a) space.field.add_anchor(Anchor{centres[a], 1.5, 0.4});
  HnswParams params;
  std::vector<Label> labels(n);
  for (std::size_t i = 0; i < n; ++i) labels[i] = static_cast<Label>(i);
  const unsigned cores = std::thread::hardware_concurrency();
  std::printf("    n %zu, dim %zu, M %zu, M_max0 %zu, ef_construction %zu, ef_search %zu, %u cores\n", n, dim, params.M, params.M_max0,
              params.ef_construction, params.ef_search, cores);

  const auto measure = [&](const EcHnsw& index, const char* what) {
    std::vector<std::vector<Hit>> truth(queries.size());
    for (std::size_t i = 0; i < queries.size(); ++i) truth[i] = index.nearest(queries[i], {.k = 10, .exact = true});
    double found = 0.0;
    const auto t = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < queries.size(); ++i) found += recall(index.nearest(queries[i], {.k = 10}), truth[i]);
    const double latency = seconds_since(t) / static_cast<double>(queries.size()) * 1e6;
    std::printf("    %s: recall@10 %.4f, %.1f us a query\n", what, found / static_cast<double>(queries.size()), latency);
  };

  double before = rss_mb();
  auto serial = std::make_unique<EcHnsw>(space, params);
  auto t = std::chrono::steady_clock::now();
  for (std::size_t i = 0; i < n; ++i) serial->insert_point(labels[i], data[i]);
  const double serial_s = seconds_since(t);
  const double serial_mb = rss_mb() - before;
  std::printf("    one insert after another: %.2f s; memory %.1f MB resident (%.0f bytes an entry), %.0f bytes an entry counted\n", serial_s,
              serial_mb, serial_mb * 1024 * 1024 / static_cast<double>(n),
              static_cast<double>(serial->memory_bytes()) / static_cast<double>(n));
  measure(*serial, "one insert after another");

  for (const unsigned threads : {1u, 4u}) {
    EcHnsw batch(space, params);
    t = std::chrono::steady_clock::now();
    batch.insert_batch(labels, data, threads);
    std::printf("    insert_batch on %u thread%s: %.2f s\n", threads, threads == 1 ? "" : "s", seconds_since(t));
    if (threads == 4) measure(batch, "insert_batch");
  }

  for (const unsigned threads : {1u, 4u}) {
    t = std::chrono::steady_clock::now();
    const auto hits = serial->nearest(queries, {.k = 10}, threads);
    std::printf("    %zu queries at once on %u thread%s: %.3f s\n", queries.size(), threads, threads == 1 ? "" : "s",
                seconds_since(t));
  }

  for (std::size_t i = 0; i < n; i += 10) serial->add_tag(static_cast<Label>(i), "tenth");
  for (std::size_t i = 0; i < n; i += 1000) serial->add_tag(static_cast<Label>(i), "thousandth");
  for (std::size_t i = 0; i < n; i += 2) serial->add_tag(static_cast<Label>(i), "half");
  for (const char* tag : {"half", "tenth", "thousandth"}) {
    for (const bool exact : {false, true}) {
      double found = 0.0;
      double latency = 0.0;
      for (const Vec& q : queries) {
        const auto truth = serial->nearest(q, {.k = 10, .tag = tag, .exact = true});
        t = std::chrono::steady_clock::now();
        const auto hits = serial->nearest(q, {.k = 10, .tag = tag, .exact = exact});
        latency += seconds_since(t);
        found += recall(hits, truth);
      }
      std::printf("    the tag %s, %s: recall@10 %.4f, %.1f us a query\n", tag, exact ? "every entry compared" : "as nearest does",
                  found / static_cast<double>(queries.size()), latency / static_cast<double>(queries.size()) * 1e6);
    }
  }

  const std::string path = temp_path("bench.space");
  t = std::chrono::steady_clock::now();
  const std::uint64_t whole = save(*serial, path, true);
  const double save_s = seconds_since(t);
  before = rss_mb();
  t = std::chrono::steady_clock::now();
  std::unique_ptr<EcHnsw> loaded = load(path, serial->space(), serial->params());
  std::printf("    save whole: %.1f MB in %.2f s; load: %.2f s, %.1f MB resident more\n", static_cast<double>(whole) / (1024 * 1024), save_s,
              seconds_since(t), rss_mb() - before);
  std::vector<Label> more_labels;
  const std::vector<Vec> more = bench::make_dataset(1000, dim, 32, 0.35, 44);
  for (std::size_t i = 0; i < more.size(); ++i) more_labels.push_back(static_cast<Label>(n + i));
  serial->insert_batch(more_labels, more);
  t = std::chrono::steady_clock::now();
  const std::uint64_t appended = save(*serial, path, false);
  std::printf("    1000 more entries appended: %.2f MB in %.3f s\n", static_cast<double>(appended) / (1024 * 1024), seconds_since(t));
  std::remove(path.c_str());
}

namespace {

/// A digest of the whole graph (every entry's links, by label), so
/// that two builds can be compared for the same graph.
std::uint64_t graph_digest(const EcHnsw& index, std::size_t n) {
  std::uint64_t h = 0;
  for (std::size_t i = 0; i < n; ++i) {
    const Label label = static_cast<Label>(i);
    h = Rng::mix(h, label);
    for (const Label other : index.neighbors(label)) h = Rng::mix(h, other + 1);
    h = Rng::mix(h, 0xffffu);
  }
  return h;
}

/// A digest of hits: their labels and the bits of their distances.
std::uint64_t hits_digest(const std::vector<std::vector<Hit>>& all) {
  std::uint64_t h = 0;
  for (const auto& hits : all) {
    for (const Hit& hit : hits) {
      std::uint64_t bits = 0;
      std::memcpy(&bits, &hit.dist, sizeof bits);
      h = Rng::mix(h ^ hit.label, bits);
    }
    h = Rng::mix(h, 0xffffu);
  }
  return h;
}

}  // namespace

// The shape of space_basis_at_1e5_entries at a size set by SYNAPTIC_PROFILE_N (20000 by
// default), with digests of the graph and of the hits, so that two builds can be compared.
BENCH(space_basis_profile) {
  const char* env = std::getenv("SYNAPTIC_PROFILE_N");
  const std::size_t n = env != nullptr ? static_cast<std::size_t>(std::strtoull(env, nullptr, 10)) : 20000;
  const std::size_t dim = 32;
  std::vector<Vec> centres;
  const std::vector<Vec> data = bench::make_dataset(n, dim, 32, 0.35, 42, &centres);
  const std::vector<Vec> queries = bench::make_dataset(1000, dim, 32, 0.35, 43);
  Space space = make_space(dim);
  for (std::size_t a = 0; a < 4; ++a) space.field.add_anchor(Anchor{centres[a], 1.5, 0.4});
  HnswParams params;
  std::vector<Label> labels(n);
  for (std::size_t i = 0; i < n; ++i) labels[i] = static_cast<Label>(i);
  EcHnsw serial(space, params);
  auto t = std::chrono::steady_clock::now();
  for (std::size_t i = 0; i < n; ++i) serial.insert_point(labels[i], data[i]);
  std::printf("    n %zu: one insert after another %.3f s, graph %016llx\n", n, seconds_since(t),
              static_cast<unsigned long long>(graph_digest(serial, n)));
  std::vector<std::vector<Hit>> truth(queries.size());
  for (std::size_t i = 0; i < queries.size(); ++i) truth[i] = serial.nearest(queries[i], {.k = 10, .exact = true});
  std::vector<std::vector<Hit>> found(queries.size());
  t = std::chrono::steady_clock::now();
  for (std::size_t i = 0; i < queries.size(); ++i) found[i] = serial.nearest(queries[i], {.k = 10});
  const double latency = seconds_since(t) / static_cast<double>(queries.size()) * 1e6;
  double r = 0.0;
  for (std::size_t i = 0; i < queries.size(); ++i) r += recall(found[i], truth[i]);
  std::printf("    recall@10 %.4f, %.1f us a query, hits %016llx, truth %016llx\n", r / static_cast<double>(queries.size()), latency,
              static_cast<unsigned long long>(hits_digest(found)), static_cast<unsigned long long>(hits_digest(truth)));
  for (const unsigned threads : {1u, 4u}) {
    EcHnsw batch(space, params);
    t = std::chrono::steady_clock::now();
    batch.insert_batch(labels, data, threads);
    const double s = seconds_since(t);
    t = std::chrono::steady_clock::now();
    const auto hits = batch.nearest(queries, {.k = 10}, threads);
    std::printf("    insert_batch on %u: %.3f s, graph %016llx; the queries at once %.3f s, hits %016llx\n", threads, s,
                static_cast<unsigned long long>(graph_digest(batch, n)), seconds_since(t),
                static_cast<unsigned long long>(hits_digest(hits)));
  }
}
