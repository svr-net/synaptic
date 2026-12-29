// Links made for many entries together (src/link_all.cpp), and the entries that wait for them: what is found along them, that
// they are the same on any number of threads, and that nothing ever meets an entry without its links.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "conforma/common.hpp"
#include "conforma/geometry.hpp"
#include "conforma/math.hpp"
#include "steps.hpp"
#include "test_framework.hpp"

using namespace conforma;

namespace {

bool same_bits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

/// `count` points in heaps of some 40, the heaps anywhere: near ones and far ones, as names of things lie.
std::vector<Vec> heaps(std::size_t count, std::size_t dim, std::uint64_t seed) {
  Rng rng(seed);
  const auto number = [&] { return rng.uniform() + rng.uniform() + rng.uniform() - 1.5; };
  std::vector<Vec> middles;
  for (std::size_t h = 0; h < count / 40 + 1; ++h) {
    Vec v(dim);
    for (double& x : v) x = number();
    middles.push_back(normalize(v));
  }
  std::vector<Vec> out;
  for (std::size_t i = 0; i < count; ++i) {
    Vec v = middles[rng.next() % middles.size()];
    for (double& x : v) x += 0.15 * number();
    out.push_back(normalize(v));
  }
  return out;
}

std::vector<Label> numbered(std::size_t count, Label first = 1) {
  std::vector<Label> out(count);
  for (std::size_t i = 0; i < count; ++i) out[i] = first + i;
  return out;
}

struct Made {
  Model model = Model::Spherical;
  std::size_t dim = 8;
  double gamma = 1.0;
  bool uneven = false;  // Omega is not the same everywhere
  std::size_t memory = 0;
  const math::Backend* backend = nullptr;
};

std::unique_ptr<EcHnsw> index_of(const Made& made) {
  Space s;
  s.manifold.dim = made.dim;
  s.manifold.model = made.model;
  s.manifold.backend = made.backend;
  if (made.uneven) {
    for (std::uint64_t k = 0; k < 3; ++k) s.field.add_anchor(Anchor{heaps(1, made.dim, 70 + k)[0], 1.5, 0.6});
  }
  HnswParams p;
  p.seed = 7;
  p.gamma = made.gamma;
  p.memory = made.memory;
  return std::make_unique<EcHnsw>(s, p);
}

/// Of the ten nearest, the share a search finds, over places near an entry and places between two.
double found(const EcHnsw& index, const std::vector<Vec>& points) {
  Rng rng(3);
  std::size_t good = 0;
  constexpr std::size_t kAsked = 100;
  for (std::size_t q = 0; q < kAsked; ++q) {
    Vec at = points[rng.next() % points.size()];
    const Vec& other = points[rng.next() % points.size()];
    const double part = q % 2 == 0 ? 0.05 : 0.4;
    for (std::size_t i = 0; i < at.size(); ++i) at[i] = (1.0 - part) * at[i] + part * other[i];
    const std::vector<Hit> all = index.brute_force(at, 10);
    for (const Hit& hit : index.search(at, 10, 64)) good += hit.dist <= all.back().dist + 1e-12 ? 1 : 0;
  }
  return static_cast<double>(good) / (10.0 * kAsked);
}

std::vector<std::vector<Label>> links_of(const EcHnsw& index, const std::vector<Label>& labels) {
  std::vector<std::vector<Label>> out;
  for (const Label label : labels) {
    for (int l = 0; l <= index.level_of(label); ++l) out.push_back(index.neighbors(label, l));
  }
  return out;
}

bool sound(const EcHnsw& index) {
  std::string why;
  const bool good = index.check_invariants(&why);
  if (!good) std::printf("    %s\n", why.c_str());
  return good;
}

}  // namespace

TEST(link_all, points_side_by_side_give_the_digits_of_dot_rows) {
  Rng rng(11);
  for (const std::size_t n : {1, 3, 7, 8, 9, 16, 23, 5000}) {
    for (const std::size_t count : {1, 5, 8, 19}) {
      const std::size_t wide = (count + 7) / 8 * 8;
      std::vector<double> columns(wide * n, 0.0);
      std::vector<Vec> points(count, Vec(n));
      std::vector<const double*> rows;
      Vec u(n);
      for (double& x : u) x = rng.uniform() - 0.5;
      for (std::size_t j = 0; j < count; ++j) {
        for (std::size_t i = 0; i < n; ++i) columns[j / 8 * 8 * n + i * 8 + j % 8] = points[j][i] = rng.uniform() - 0.5;
        rows.push_back(points[j].data());
      }
      std::vector<double> want(count);
      math::dot_rows(u.data(), n, rows.data(), count, want.data());
      const math::ColumnForms forms = math::column_forms();
      CHECK(forms.count >= 1);
      std::vector<double> got(wide);
      const auto same = [&] {
        bool all = true;
        for (std::size_t j = 0; j < count; ++j) all = all && same_bits(want[j], got[j]);
        return all;
      };
      for (std::size_t f = 0; f < forms.count; ++f) {
        std::fill(got.begin(), got.end(), 1.0);
        forms.dots[f](u.data(), columns.data(), n, count, got.data());
        CHECK_MSG(same(), "n = " << n << ", " << count << " points, form " << f);
      }
      std::fill(got.begin(), got.end(), 1.0);
      math::dot_columns(u.data(), columns.data(), n, count, got.data());
      CHECK_MSG(same(), "n = " << n << ", " << count << " points");
    }
  }
}

TEST(link_all, the_next_left_is_the_first_of_the_smallest) {
  Rng rng(12);
  const double inf = std::numeric_limits<double>::infinity();
  const math::ColumnForms forms = math::column_forms();
  for (int round = 0; round < 60; ++round) {
    const std::size_t count = 8 * (1 + rng.next() % 6);
    std::vector<double> left(count);
    std::vector<double> row(count);
    std::vector<double> limits(count);
    for (std::size_t j = 0; j < count; ++j) {  // few values, so that many are equal
      left[j] = rng.next() % 4 == 0 ? inf : static_cast<double>(rng.next() % 5);
      row[j] = static_cast<double>(rng.next() % 5);
      limits[j] = static_cast<double>(rng.next() % 5);
    }
    std::vector<double> want = left;
    std::size_t least = 0;
    for (std::size_t j = 0; j < count; ++j) {
      if (row[j] < limits[j]) want[j] = inf;
    }
    for (std::size_t j = 1; j < count; ++j) {
      if (want[j] < want[least]) least = j;
    }
    for (std::size_t f = 0; f < forms.count; ++f) {
      std::vector<double> got = left;
      const std::size_t at = forms.next[f](got.data(), row.data(), limits.data(), count);
      CHECK_MSG(got == want, "form " << f);
      if (want[least] < inf) CHECK_EQ(at, least);
    }
    std::vector<double> got = left;
    const std::size_t at = math::next_left(got.data(), row.data(), limits.data(), count);
    CHECK(got == want);
    if (want[least] < inf) CHECK_EQ(at, least);
  }
}

TEST(link_all, a_search_finds_what_is_nearest) {
  struct Case {
    const char* name;
    Made made;
  };
  const Case cases[] = {{"spherical", {}},
                        {"three coordinates", {Model::Spherical, 3, 1.0, false, 0, nullptr}},
                        {"elliptic", {Model::Elliptic, 8, 1.0, false, 0, nullptr}},
                        {"a field that is not even", {Model::Spherical, 8, 1.0, true, 0, nullptr}},
                        {"elliptic, not even", {Model::Elliptic, 8, 1.0, true, 0, nullptr}},
                        {"gamma", {Model::Spherical, 8, 1.2, false, 0, nullptr}}};
  for (const Case& c : cases) {
    const std::vector<Vec> points = heaps(3000, c.made.dim, 21);
    const auto index = index_of(c.made);
    CHECK_EQ(index->insert_batch(numbered(points.size()), points, 2), points.size());
    CHECK(sound(*index));
    const double share = found(*index, points);
    CHECK_MSG(share > 0.95, c.name << ": " << share);
    // Each entry is found where it lies.
    std::size_t lost = 0;
    for (std::size_t i = 0; i < points.size(); ++i) lost += index->search(points[i], 1, 64).at(0).label != i + 1 ? 1 : 0;
    CHECK_MSG(lost <= points.size() / 200, c.name << ": " << lost << " lost");
  }
}

TEST(link_all, the_links_do_not_depend_on_the_threads_or_the_backend) {
  const std::vector<Vec> points = heaps(2500, 8, 22);
  const std::vector<Label> labels = numbered(points.size());
  std::vector<std::vector<Label>> first;
  bool known = false;
  const math::Backend* shared = math::find_backend("shared", &known);  // the description of each kernel, run on the CPU
  for (const Model model : {Model::Spherical, Model::Elliptic}) {
    first.clear();
    for (const unsigned threads : {1u, 2u, 5u}) {
      for (const math::Backend* backend : {static_cast<const math::Backend*>(nullptr), shared}) {
        if (backend != nullptr && threads != 2u) continue;
        const auto index = index_of({model, 8, 1.0, false, 0, backend});
        index->insert_batch(labels, points, threads);
        const std::vector<std::vector<Label>> links = links_of(*index, labels);
        if (first.empty()) first = links;
        CHECK_MSG(links == first, threads << " threads" << (backend != nullptr ? ", described" : ""));
      }
    }
  }
}

TEST(link_all, whatever_goes_along_the_links_links_those_that_wait_first) {
  const std::vector<Vec> points = heaps(1500, 8, 23);
  const std::vector<Label> labels = numbered(points.size());
  const auto fresh = [&] {
    auto index = index_of({});
    index->insert_batch(labels, points, 2);
    return index;
  };
  const auto known = fresh();
  const std::vector<std::vector<Label>> links = links_of(*known, labels);
  const auto hits = [](const std::vector<Hit>& all) {
    std::vector<Label> out;
    for (const Hit& h : all) out.push_back(h.label);
    return out;
  };
  CHECK_EQ(fresh()->size(), points.size());
  CHECK_EQ(fresh()->max_level(), known->max_level());
  CHECK(hits(fresh()->search(points[4], 5)) == hits(known->search(points[4], 5)));
  CHECK(hits(fresh()->search_radius(points[4], 0.3, 64)) == hits(known->search_radius(points[4], 0.3, 64)));
  CHECK(hits(fresh()->search_arc(points[4], points[9], 3, 2)) == hits(known->search_arc(points[4], points[9], 3, 2)));
  CHECK(hits(fresh()->search_batch({points[4]}, 5, 64, 2)[0]) == hits(known->search(points[4], 5, 64)));
  CHECK(hits(fresh()->expand(5, 2, 50)) == hits(known->expand(5, 2, 50)));
  CHECK(fresh()->graph_path(5, 900, 12) == known->graph_path(5, 900, 12));
  CHECK(fresh()->neighbors(5, 0) == known->neighbors(5, 0));
  CHECK(fresh()->graph_stats().edges_per_layer == known->graph_stats().edges_per_layer);
  {
    const auto index = fresh();
    CHECK(index->remove(5));  // it has no links yet, and none are made to it
    CHECK(sound(*index));
    const auto after = hits(index->search(points[4], 5));
    CHECK(std::find(after.begin(), after.end(), Label{5}) == after.end());
    CHECK_EQ(index->repair(), 0u);
    CHECK(index->remove(6));  // it has, by now
    CHECK(index->repair() > 0);
    CHECK_EQ(index->compact(), 2u);
    CHECK(sound(*index));
  }
  {
    const auto index = fresh();
    CHECK(index->update_vec(5, points[900]));
    CHECK(sound(*index));
    const auto after = hits(index->search(points[900], 2));
    CHECK(std::find(after.begin(), after.end(), Label{5}) != after.end());
  }
  {
    // Entries put in alone wait too once there are many, and are linked with the next that asks.
    const auto index = fresh();
    index->insert(5000, points[7]);
    CHECK(links_of(*index, labels).size() == links.size());
    index->insert(5001, points[8]);
    CHECK(sound(*index));
    CHECK(!index->neighbors(5000, 0).empty());
    CHECK(!index->neighbors(5001, 0).empty());
  }
}

TEST(link_all, a_few_more_are_linked_without_touching_all) {
  const std::vector<Vec> points = heaps(3000, 8, 24);
  const std::vector<Label> labels = numbered(points.size());
  const auto index = index_of({});
  index->insert_batch(labels, points, 2);
  const std::vector<std::vector<Label>> before = links_of(*index, labels);
  const std::vector<Vec> more = heaps(15, 8, 25);
  index->insert_batch(numbered(more.size(), 9000), more, 2);
  const std::vector<std::vector<Label>> after = links_of(*index, labels);
  std::size_t kept = 0;
  for (std::size_t i = 0; i < before.size(); ++i) kept += before[i] == after[i] ? 1 : 0;
  CHECK_MSG(kept > before.size() / 2 && kept < before.size(), kept << " of " << before.size() << " lists as they were");
  for (std::size_t i = 0; i < more.size(); ++i) CHECK_EQ(index->search(more[i], 1).at(0).label, Label{9000 + i});
  CHECK(sound(*index));
  // As many again: all are linked together, and what was removed leads nowhere.
  CHECK(index->remove(17));
  const std::vector<Vec> many = heaps(3000, 8, 26);
  index->insert_batch(numbered(many.size(), 20000), many, 2);
  CHECK(sound(*index));
  CHECK_EQ(index->repair(), 0u);
  std::vector<Vec> all = points;
  all.insert(all.end(), many.begin(), many.end());
  const double share = found(*index, all);
  CHECK_MSG(share > 0.95, share);
}

TEST(link_all, threads_that_ask_at_once_link_them_once) {
  const std::vector<Vec> points = heaps(2000, 8, 27);
  const std::vector<Label> labels = numbered(points.size());
  const auto known = index_of({});
  known->insert_batch(labels, points, 1);
  const std::vector<std::vector<Label>> links = links_of(*known, labels);
  for (int round = 0; round < 3; ++round) {
    const auto index = index_of({});
    index->insert_batch(labels, points, 1);
    std::atomic<int> right{0};
    std::vector<std::thread> asking;
    for (std::size_t t = 0; t < 4; ++t) {
      asking.emplace_back([&, t] {
        if (index->search(points[t], 1).at(0).label == t + 1) right.fetch_add(1);
      });
    }
    for (std::thread& t : asking) t.join();
    CHECK_EQ(right.load(), 4);
    CHECK(links_of(*index, labels) == links);
  }
}

TEST(link_all, many_points_on_one_spot_do_not_hide_the_others) {
  std::vector<Vec> points = heaps(700, 8, 28);
  const std::vector<Vec> others = points;
  points.insert(points.end(), 2000, normalize(Vec{1.0, 0.2, 0.0, 0.0, 0.0, 0.0, 0.0, 0.3}));
  const auto index = index_of({});
  index->insert_batch(numbered(points.size()), points, 2);
  CHECK(sound(*index));
  std::size_t lost = 0;
  for (std::size_t i = 0; i < others.size(); ++i) lost += index->search(others[i], 1).at(0).label != i + 1 ? 1 : 0;
  CHECK_MSG(lost <= others.size() / 50, lost << " lost");
  CHECK(index->search(points.back(), 1).at(0).dist < 1e-9);
}

TEST(link_all, an_index_larger_than_its_memory_links_as_it_goes) {
  const std::vector<Vec> points = heaps(1500, 8, 29);
  const auto index = index_of({Model::Spherical, 8, 1.0, false, 300000, nullptr});
  index->insert_batch(numbered(points.size()), points, 2);
  CHECK(sound(*index));
  CHECK(index->span_stats().written > 0);
  const double share = found(*index, points);
  CHECK_MSG(share > 0.9, share);
}

TEST(link_all, each_grade_has_links_of_its_own) {
  Space s;
  s.manifold.dim = 8;
  s.manifold.model = Model::Spherical;
  HnswParams p;
  p.channels = true;
  EcHnsw index(s, p);
  const std::vector<Vec> points = heaps(1600, 8, 30);
  const std::vector<Vec> centres = heaps(1300, 8, 31);
  index.insert_batch(numbered(points.size()), points, 2);
  std::vector<Label> balls = numbered(centres.size(), 5000);
  for (std::size_t i = 0; i < centres.size(); ++i) index.insert_sphere(balls[i], centres[i], 0.001, Rng::mix(i, 5));
  CHECK(sound(index));
  std::size_t right = 0;
  for (std::size_t i = 0; i < 200; ++i) {
    right += index.search_grade(points[i], Grade::Point, 1).at(0).label == i + 1 ? 1 : 0;
    right += index.search_grade(centres[i], Grade::Sphere, 1).at(0).label == 5000 + i ? 1 : 0;
  }
  CHECK_MSG(right >= 396, right << " of 400");
  for (const Label label : index.neighbors(5000, 0)) CHECK(label >= 5000);
}

// --- links made a little at a time (link_some, src/steps.hpp) ----------------------------------

TEST(link_all, made_a_little_at_a_time_the_links_are_the_same) {
  const std::vector<Vec> points = heaps(3000, 8, 32);
  const std::vector<Label> labels = numbered(points.size());
  const auto whole = index_of({});
  whole->insert_batch(labels, points, 2);
  const auto links = links_of(*whole, labels);
  for (const unsigned threads : {1u, 3u}) {
    const auto index = index_of({});
    CHECK(index->link_some(threads, [] { return false; }));  // nothing waits
    index->insert_batch(labels, points, 2);
    int steps = 0;
    while (!index->link_some(threads, [] { return false; }) && steps < 3) ++steps;
    CHECK_EQ(steps, 3);  // asked for none, it makes none
    // Until the links are there a search compares every entry.
    while (!index->link_some(threads, [looks = 0]() mutable { return ++looks < 2; })) {
      const Vec& q = points[static_cast<std::size_t>(steps++) * 7 % points.size()];
      const std::vector<Hit> near = index->search(q, 5);
      const std::vector<Hit> exact = index->brute_force(q, 5);
      CHECK_EQ(near.size(), exact.size());
      for (std::size_t i = 0; i < near.size(); ++i) CHECK(near[i].label == exact[i].label && same_bits(near[i].dist, exact[i].dist));
    }
    CHECK_MSG(steps > 20, steps << " steps");
    CHECK(links_of(*index, labels) == links);
    CHECK(sound(*index));
  }
}

TEST(link_all, a_search_does_not_wait_for_links_that_are_being_made) {
  const std::vector<Vec> points = heaps(3000, 8, 33);
  const auto index = index_of({});
  index->insert_batch(numbered(points.size() - 1), std::vector<Vec>(points.begin(), points.end() - 1), 2);
  CHECK(index->add_tag(4, "odd"));
  const auto step = [&] { return index->link_some(1, [looks = 0]() mutable { return ++looks < 3; }); };
  CHECK(!step());
  index->insert(points.size(), points.back());  // comes between two steps
  CHECK(!step());
  const Vec& q = points.back();
  const std::vector<Hit> exact = index->brute_force(q, 200);
  const auto same = [&](const std::vector<Hit>& hits, std::size_t count) {
    CHECK_EQ(hits.size(), count);
    for (std::size_t i = 0; i < count; ++i) CHECK_EQ(hits[i].label, exact[i].label);
  };
  same(index->search(q, 200), 200);
  same(index->search_batch({q, q}, 3, 0, 2).at(1), 3);
  same(index->search_radius(q, exact[9].dist), 10);
  same(index->search_arc(q, q, 1, 4), 4);
  CHECK_EQ(index->search_tagged(q, 1, "odd").at(0).label, 4u);
  const RouteState high = index->descend(q, 1);
  CHECK_EQ(high.layer, 1);
  CHECK(index->level_of(high.candidates.at(0).label) >= 1);
  same(index->refine(q, high, 20).candidates, 20);
  same(index->refine(q, RouteState{}, 5).candidates, 5);
  CHECK(!step());                    // and none of these had the rest made
  CHECK(!index->neighbors(1, 0).empty());  // which what goes along the links does
  CHECK(index->link_some(1, [] { return false; }));
  CHECK(sound(*index));
}

TEST(link_all, an_error_in_a_piece_ends_the_steps) {
  std::vector<int> ran;
  const auto inner = [&](int fails) -> Steps {
    const std::function<void(std::size_t)> piece = [&](std::size_t k) {
      if (static_cast<int>(k) == fails) throw std::runtime_error("a piece");
      ran.push_back(static_cast<int>(k));
    };
    co_await Pieces{3, piece};
    if (fails == 7) throw std::runtime_error("between pieces");
  };
  const auto outer = [&](int fails) -> Steps {
    co_await inner(fails);
    ran.push_back(100);
    co_await inner(-1);
  };
  const auto run = [](std::size_t n, const std::function<void(std::size_t)>& body) {
    for (std::size_t k = 0; k < n; ++k) body(k);
  };
  Steps whole = outer(-1);
  int looks = 0;
  while (!whole.go_on(2, run, [] { return false; })) ++looks;
  CHECK_EQ(looks, 4);
  CHECK(ran == std::vector<int>({0, 1, 2, 100, 0, 1, 2}));
  for (const auto& [fails, said] : {std::pair<int, std::string>{1, "a piece"}, {7, "between pieces"}}) {
    Steps failing = outer(fails);
    std::string what;
    try {
      (void)failing.go_on(8, run, [] { return true; });
    } catch (const std::exception& e) {
      what = e.what();
    }
    CHECK_EQ(what, said);
  }
  Steps left = outer(-1);  // let go before it is done
  CHECK(!left.go_on(1, run, [] { return false; }));
  left = outer(-1);
}
