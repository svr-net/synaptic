// Things put in by what they lie in (EcHnsw::put, and `put`, `link` and `nearest` of a program): what lies in what is what was
// said, whatever the order, the shape of the space and the number of holders, and nobody gives a position.
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "conforma/common.hpp"
#include "conforma/geometry.hpp"
#include "conforma/interop.hpp"
#include "conforma/space_file.hpp"
#include "index_tools.hpp"
#include "test_framework.hpp"

using namespace conforma;
using conforma::testing::edges_in;
using conforma::testing::edges_out;
using conforma::testing::point_of;

namespace {

Space space_of(Model model, std::size_t dim) {
  Space s;
  s.manifold.dim = dim;
  s.manifold.model = model;
  return s;
}

HnswParams by_grade() {
  HnswParams p;
  return p;
}

Vec named(Label label, std::size_t dim) { return (*interop::find_embedding("hash"))("thing " + std::to_string(label), dim); }

using Said = std::map<Label, std::set<Label>>;  ///< each with what it was said to lie in

/// Everything it lies in, by what was said.
std::set<Label> above(const Said& said, Label label) {
  std::set<Label> out;
  std::vector<Label> next{label};
  while (!next.empty()) {
    const Label one = next.back();
    next.pop_back();
    for (const Label h : said.at(one)) {
      if (out.insert(h).second) next.push_back(h);
    }
  }
  return out;
}

std::set<Label> labels_of(const std::vector<Hit>& hits) {
  std::set<Label> out;
  for (const Hit& hit : hits) out.insert(hit.label);
  CHECK(out.size() == hits.size());
  return out;
}

/// Whether over() and under() of each are what was said, and nothing else.
void check_said(const EcHnsw& index, const Said& said) {
  std::string why;
  const bool sound = index.check_invariants(&why);
  if (!sound) std::fprintf(stderr, "invariant: %s\n", why.c_str());
  CHECK(sound);
  std::map<Label, std::set<Label>> below;
  std::size_t wrong = 0;
  for (const auto& [label, holders] : said) {
    const std::set<Label> want = above(said, label);
    wrong += labels_of(index.over(label)) == want ? 0 : 1;
    for (const Label h : want) below[h].insert(label);
  }
  for (const auto& [label, holders] : said) wrong += labels_of(index.under(label)) == below[label] ? 0 : 1;
  CHECK(wrong == 0);
}

}  // namespace

TEST(put, a_thing_lies_in_what_it_was_put_in) {
  for (const Model model : {Model::Elliptic, Model::Spherical}) {
    for (const std::size_t dim : {std::size_t{3}, std::size_t{16}}) {
      EcHnsw index(space_of(model, dim), by_grade());
      Said said;
      const auto put = [&](Label label, std::vector<Label> within) {
        index.put(label, named(label, dim), within, label * 977);
        said[label].insert(within.begin(), within.end());
      };
      put(1, {});            // animal
      put(2, {1});           // dog
      put(3, {1});           // cat
      put(4, {2});           // poodle
      put(5, {});            // pet
      CHECK(index.grade_of(5) == Grade::Point);
      put(2, {5});           // a dog is a pet too, and what lies in it
      CHECK(index.grade_of(5) == Grade::Sphere);
      put(3, {5});
      put(6, {});            // living thing
      put(1, {6});           // put later over all of the animals
      put(4, {2});           // said again: nothing changes
      check_said(index, said);
      CHECK(index.size() == 6);
      CHECK(index.why_not_in(6, 4) != nullptr);  // a living thing in a poodle
      CHECK(index.why_not_in(4, 4) != nullptr);
      CHECK(index.why_not_in(7, 99) != nullptr);
      CHECK_THROWS(index.put(6, named(6, dim), {4}, 0));
      CHECK_THROWS(index.put(7, Vec{1.0}, {}, 0));
      check_said(index, said);
    }
  }
}

TEST(put, whatever_is_said_in_whatever_order) {
  for (const Model model : {Model::Elliptic, Model::Spherical}) {
    for (const std::size_t dim : {std::size_t{3}, std::size_t{4}, std::size_t{16}}) {
      Rng rng(dim * 31 + static_cast<std::size_t>(model));
      EcHnsw index(space_of(model, dim), by_grade());
      Said said;
      for (Label step = 1; step <= 400; ++step) {
        // A new thing, or one more thing said of one that is there, in up to three others.
        const bool fresh = said.size() < 5 || rng.next() % 4 != 0;
        const Label label = fresh ? step : std::next(said.begin(), static_cast<std::ptrdiff_t>(rng.next() % said.size()))->first;
        std::vector<Label> within;
        for (std::uint64_t n = rng.next() % 4; n > 0 && !said.empty(); --n) {
          const Label h = std::next(said.begin(), static_cast<std::ptrdiff_t>(rng.next() % said.size()))->first;
          if (h != label && above(said, h).count(label) == 0) within.push_back(h);
        }
        index.put(label, named(label, dim), within, rng.next());
        said[label].insert(within.begin(), within.end());
        if (step % 100 == 0) {
          check_said(index, said);
          (void)index.nearest(named(1, dim), {.k = 3, .grade = Grade::Point});  // what waits for its links is given them
        }
      }
      check_said(index, said);
      // One that goes leaves the rest in what held it.
      for (int k = 0; k < 40; ++k) {
        const Label gone = std::next(said.begin(), static_cast<std::ptrdiff_t>(rng.next() % said.size()))->first;
        const std::set<Label> over_it = said[gone];
        said.erase(gone);
        for (auto& [label, holders] : said) {
          if (holders.erase(gone) != 0) holders.insert(over_it.begin(), over_it.end());
        }
        CHECK(index.remove(gone));
      }
      check_said(index, said);
    }
  }
}

TEST(put, things_on_one_spot_come_apart_when_one_holds_something) {
  for (const bool linked : {false, true}) {
    EcHnsw index(space_of(Model::Elliptic, 4), by_grade());
    Said said{{1, {}}, {2, {}}, {3, {}}, {4, {1}}, {5, {2}}, {6, {4}}};
    const Vec spot{1.0, 2.0, 3.0, 4.0};
    for (const Label label : {1, 2, 3}) index.put(label, spot, {}, label);
    if (linked) CHECK(index.nearest(spot, {.k = 3, .grade = Grade::Point}).size() == 3);
    for (const Label label : {4, 5, 6}) index.put(label, spot, {label == 6 ? 4 : static_cast<Label>(label) - 3}, label);
    check_said(index, said);
    CHECK(index.space().manifold.geodesic(point_of(index, 3), normalize(spot)) < 1e-9);
  }
}

TEST(put, a_thing_goes_where_it_is_said_to_with_what_lies_in_it) {
  EcHnsw index(space_of(Model::Spherical, 3), by_grade());
  Said said{{1, {}}, {2, {1}}, {3, {2}}, {4, {}}};
  const Vec north{0.0, 0.0, 1.0};
  const Vec east{1.0, 0.0, 0.0};
  index.put(1, north, {}, 1);
  index.put(2, north, {1}, 2);
  index.put(3, north, {2}, 3);
  index.put(4, Vec{0.0, 1.0, 0.0}, {}, 4);
  const Manifold& m = index.space().manifold;
  CHECK(m.geodesic(point_of(index, 1), north) < 1e-9);
  index.put(1, east, {}, 0, {}, true);
  check_said(index, said);
  CHECK(m.geodesic(point_of(index, 1), east) < 1e-9);
  CHECK(m.geodesic(point_of(index, 3), east) < 0.5);
}

TEST(put, a_long_chain_and_many_in_one) {
  EcHnsw index(space_of(Model::Elliptic, 16), by_grade());
  Said said;
  for (Label label = 1; label <= 60; ++label) {  // each in the one before
    std::vector<Label> within;
    if (label > 1) within.push_back(label - 1);
    index.put(label, named(label, 16), within, label * 31);
    said[label].insert(within.begin(), within.end());
  }
  for (Label label = 1000; label < 2000; ++label) {
    index.put(label, named(label, 16), {1}, label * 31);
    said[label].insert(1);
  }
  check_said(index, said);
  CHECK(index.under(1).size() == 1059);
}

TEST(put, tags_and_edges_go_along_and_the_nearest_are_others) {
  EcHnsw index(space_of(Model::Elliptic, 16), by_grade());
  for (Label label = 1; label <= 30; ++label) index.put(label, named(label, 16), {}, label * 7, {"t"});
  index.insert_edge(4, 5, "likes");
  index.insert_edge(6, 4, "likes");
  (void)index.nearest(named(1, 16), {.k = 3, .grade = Grade::Point});
  for (Label label = 31; label <= 33; ++label) index.put(label, named(label, 16), {4}, label * 7, {"small"});
  index.put(4, named(4, 16), {7}, 0, {"moved"});
  CHECK(index.tags_of(4) == (std::vector<std::string>{"t", "moved"}));
  CHECK(edges_out(index, 4).size() == 1);
  CHECK(edges_in(index, 4).size() == 1);
  CHECK(labels_of(index.over(32)) == (std::set<Label>{4, 7}));
  const std::vector<Hit> near = index.nearest(4, {.k = 40});
  const std::set<Label> found = labels_of(near);
  CHECK(found.size() == 28);  // all but itself, the one it lies in and the three in it
  for (const Label not_there : {4, 7, 31, 32, 33}) CHECK(found.count(static_cast<Label>(not_there)) == 0);
  for (std::size_t i = 1; i < near.size(); ++i) CHECK(near[i - 1].dist <= near[i].dist);
  CHECK(index.nearest(named(9, 16), {.k = 1}).front().label == 9);
}
