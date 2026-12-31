// Spans out of memory: an index with a memory limit keeps its nodes in spans, writes the spans
// it used least lately out to a file of its own and reads them back when they are needed. These
// tests check that an index with a limit answers as the same index without one, saves and
// loads the same, and reads spans back on many threads at once.

#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "conforma/geometry.hpp"
#include "conforma/space_file.hpp"
#include "index_tools.hpp"
#include "test_framework.hpp"

using namespace conforma;
using conforma::testing::edges_in;
using conforma::testing::edges_out;

namespace {

Space space16() {
  Space s;
  s.manifold.dim = 16;
  s.manifold.model = Model::Spherical;
  s.manifold.kappa = 1.0;
  return s;
}

HnswParams params_with(std::size_t memory) {
  HnswParams p;
  p.M = 6;
  p.M_max0 = 12;
  p.ef_construction = 24;
  p.ef_search = 24;
  p.seed = 7;
  p.memory = memory;
  return p;
}

Vec point_of_number(std::size_t i) {
  Vec v(16);
  for (std::size_t k = 0; k < 16; ++k) v[k] = std::sin(static_cast<double>(i * 31 + k * 7) * 0.37);
  return v;
}

/// n points, labels 1..n, put in one at a time (one thread: the same graph each time).
void fill(EcHnsw& index, std::size_t n, std::size_t from = 1) {
  for (std::size_t i = from; i <= n; ++i) {
    index.insert_point(i, point_of_number(i), 0);
  }
}

bool sound(const EcHnsw& index) {
  std::string why;
  const bool ok = index.check_invariants(&why);
  if (!ok) std::fprintf(stderr, "invariant: %s\n", why.c_str());
  return ok;
}

std::string temp_path(const std::string& name) {
  return (std::filesystem::temp_directory_path() / ("conforma_spans_" + std::to_string(::getpid()) + "_" + name)).string();
}

void save_to(EcHnsw& index, const std::string& path, bool fresh) {
  spacefile::Writer w;
  CHECK(w.open(path, fresh));
  CHECK(index.save_records(w, fresh));
  CHECK(w.close(false));
}

std::unique_ptr<EcHnsw> load_from(const std::string& path, const HnswParams& params) {
  auto index = std::make_unique<EcHnsw>(space16(), params);
  spacefile::Reader r;
  std::string why;
  CHECK(r.open(path, why));
  std::uint8_t type = 0;
  std::vector<std::uint8_t> payload;
  while (r.next(type, payload) == spacefile::Reader::Next::Record) {
    spacefile::In in(payload.data(), payload.size());
    index->load_record(type, in);
  }
  index->finish_load();
  return index;
}

/// The same answers: searches (labels and distances, to the bit), points and edges.
void same_answers(EcHnsw& a, EcHnsw& b, std::size_t n) {
  CHECK_EQ(a.size(), b.size());
  CHECK_EQ(a.edge_count(), b.edge_count());
  for (std::size_t i = 1; i <= n; i += 37) {
    const std::vector<Hit> ha = a.nearest(point_of_number(i * 3 + 1), {.k = 8});
    const std::vector<Hit> hb = b.nearest(point_of_number(i * 3 + 1), {.k = 8});
    CHECK_EQ(ha.size(), hb.size());
    for (std::size_t k = 0; k < ha.size() && k < hb.size(); ++k) {
      CHECK_EQ(ha[k].label, hb[k].label);
      CHECK(ha[k].dist == hb[k].dist);
    }
    Vec pa;
    Vec pb;
    CHECK(a.point_of(i, pa));
    CHECK(b.point_of(i, pb));
    CHECK(pa == pb);
    CHECK(edges_out(a, i) == edges_out(b, i));
    CHECK(edges_in(a, i) == edges_in(b, i));
  }
}

/// Edges from i to (i * 7 + 3) mod n, 13 further on each time round, so that no two are the same, tags t0 .. t4.
void edges_of(std::size_t n, std::size_t count, std::vector<Label>& froms, std::vector<Label>& tos, std::vector<std::string>& tags) {
  for (std::size_t i = 0; i < count; ++i) {
    const Label from = i % n + 1;
    Label to = (i * 7 + 3 + i / n * 13) % n + 1;
    if (to == from) to = to % n + 1;
    froms.push_back(from);
    tos.push_back(to);
    tags.push_back("t" + std::to_string(i % 5));
  }
}

}  // namespace

TEST(spans, an_index_over_its_limit_writes_spans_out_and_answers_as_one_without_a_limit) {
  constexpr std::size_t n = 3000;  // 12 spans
  EcHnsw free(space16(), params_with(0));
  EcHnsw tight(space16(), params_with(1));  // a byte: every span not in use goes out
  fill(free, n);
  fill(tight, n);
  std::vector<Label> froms;
  std::vector<Label> tos;
  std::vector<std::string> tags;
  edges_of(n, 20000, froms, tos, tags);
  CHECK_EQ(free.insert_edges(froms, tos, tags, 1), std::size_t{20000});
  CHECK_EQ(tight.insert_edges(froms, tos, tags, 4), std::size_t{20000});
  tight.trim();
  const EcHnsw::SpanStats stats = tight.span_stats();
  CHECK_EQ(stats.spans, std::size_t{12});
  CHECK(stats.in_memory < stats.spans);
  CHECK(stats.written > 0);
  CHECK(stats.read > 0);
  CHECK_EQ(tight.memory_limit(), std::size_t{1});
  same_answers(free, tight, n);
  CHECK(sound(tight));
  // Removed and compacted, with its spans going out and coming back all the while.
  for (Label l = 2; l <= n; l += 3) {
    CHECK(free.remove(l));
    CHECK(tight.remove(l));
  }
  CHECK_EQ(free.compact(), tight.compact());
  tight.trim();
  CHECK(sound(tight));
  CHECK_EQ(free.size(), tight.size());
  for (Label l = 1; l <= n; l += 3) CHECK(edges_out(free, l) == edges_out(tight, l));
}

TEST(spans, ways_through_edges_out_of_memory_are_those_with_them_in_it) {
  constexpr std::size_t n = 3000;
  EcHnsw free(space16(), params_with(0));
  EcHnsw tight(space16(), params_with(1));
  fill(free, n);
  fill(tight, n);
  std::vector<Label> froms;
  std::vector<Label> tos;
  std::vector<std::string> tags;
  for (std::size_t i = 0; i < 9000; ++i) {
    froms.push_back(i % n + 1);
    tos.push_back((i * 7 + 131 * (i / n) + 2) % n + 1);
    if (tos.back() == froms.back()) tos.back() = tos.back() % n + 1;
    tags.push_back("t" + std::to_string(i % 5));
  }
  free.insert_edges(froms, tos, tags, 1);
  tight.insert_edges(froms, tos, tags, 1);
  tight.trim();
  const auto read = tight.span_stats().read;
  using Along = EcHnsw::Arrow::Along;
  const auto same = [&](Label from, const std::vector<EcHnsw::Stretch>& pattern) {
    const EcHnsw::Stop start{false, false, false, {from}};
    const auto a = free.ways(start, pattern, EcHnsw::kNoEnd);
    const auto b = tight.ways(start, pattern, EcHnsw::kNoEnd);
    bool out = a.size() == b.size();
    for (std::size_t i = 0; out && i < a.size(); ++i) {
      out = a[i].size() == b[i].size();
      for (std::size_t k = 0; out && k < a[i].size(); ++k) {
        out = a[i][k].edge.from == b[i][k].edge.from && a[i][k].edge.to == b[i][k].edge.to && a[i][k].edge.tag == b[i][k].edge.tag &&
              a[i][k].forward == b[i][k].forward;
      }
    }
    CHECK(out);
    return a.size();
  };
  const EcHnsw::Stop any;
  CHECK(same(1, {{{{Along::Out, true, false, {}}}, 1, EcHnsw::kNoEnd, any}}) > 1000);
  CHECK(same(5, {{{{Along::Either, false, true, {"t1"}}}, 1, 6, any}}) > 100);
  for (Label to = 2; to < 40; to += 3) {
    CHECK(same(1, {{{{Along::Either, true, false, {}}}, 1, EcHnsw::kNoEnd, EcHnsw::Stop{false, false, false, {to}}}}) == 1);
  }
  CHECK(tight.span_stats().read > read);  // spans went out and came back while it walked
}

TEST(spans, edges_in_a_batch_are_the_edges_made_one_at_a_time) {
  constexpr std::size_t n = 1000;
  EcHnsw one(space16(), params_with(0));
  EcHnsw batch(space16(), params_with(0));
  fill(one, n);
  fill(batch, n);
  std::vector<Label> froms;
  std::vector<Label> tos;
  std::vector<std::string> tags;
  edges_of(n, 5000, froms, tos, tags);
  for (std::size_t i = 0; i < froms.size(); ++i) one.insert_edge(froms[i], tos[i], tags[i]);
  CHECK_EQ(batch.insert_edges(froms, tos, tags), froms.size());
  same_answers(one, batch, n);
  // Made again, they are there already.
  CHECK_EQ(batch.insert_edges(froms, tos, tags), std::size_t{0});
  same_answers(one, batch, n);
  // Each is checked before any is made.
  const std::size_t before = batch.edge_count();
  CHECK_THROWS(batch.insert_edges({1, 2}, {2, 99999}, {"a", "b"}));
  CHECK_THROWS(batch.insert_edges({1}, {2, 3}, {"a"}));
  CHECK_EQ(batch.edge_count(), before);
}

TEST(spans, edges_saved_with_spans_out_of_memory_load_in_the_order_they_were_made) {
  // Edges into 1 made from the last entry down, then out of it to every tenth: saved whole
  // with a limit of a byte, so that spans go out and come back while the edges are written.
  constexpr std::size_t n = 2000;
  EcHnsw tight(space16(), params_with(1));
  fill(tight, n);
  std::vector<Label> froms;
  std::vector<Label> tos;
  std::vector<std::string> tags;
  for (Label from = n; from >= 2; --from) {
    froms.push_back(from);
    tos.push_back(1);
    tags.push_back("t" + std::to_string(from % 3));
  }
  for (Label to = n; to >= 2; to -= 10) {
    froms.push_back(1);
    tos.push_back(to);
    tags.push_back("out");
  }
  tight.insert_edges(froms, tos, tags, 2);
  const std::string path = temp_path("edge-order");
  save_to(tight, path, true);
  const auto loaded = load_from(path, params_with(1));
  CHECK(sound(*loaded));
  const auto in = edges_in(*loaded, 1);
  CHECK_EQ(in.size(), std::size_t{n - 1});
  CHECK(in.front().first == n);
  CHECK(in.back().first == 2);
  CHECK(in == edges_in(tight, 1));
  CHECK(edges_out(*loaded, 1) == edges_out(tight, 1));
  CHECK(edges_out(*loaded, 1).front().first == n);
  std::filesystem::remove(path);
}

TEST(spans, saved_and_loaded_with_spans_out_of_memory) {
  constexpr std::size_t n = 2000;
  EcHnsw tight(space16(), params_with(1));
  fill(tight, n);
  std::vector<Label> froms;
  std::vector<Label> tos;
  std::vector<std::string> tags;
  edges_of(n, 6000, froms, tos, tags);
  tight.insert_edges(froms, tos, tags, 2);
  const std::string path = temp_path("whole");
  save_to(tight, path, true);
  {
    const auto loaded = load_from(path, params_with(0));
    CHECK(sound(*loaded));
    same_answers(tight, *loaded, n);
  }
  // Appended: more points, an edge removed, more edges. With a limit of a byte the list of the
  // edges made since the save is let go at once: the append writes every edge, after the mark
  // that clears those the file holds.
  fill(tight, n + 300, n + 1);
  CHECK_EQ(tight.remove_edge(froms[0], tos[0], tags[0]), std::size_t{1});
  tight.insert_edges({n + 1, n + 2}, {1, n + 300}, {"late", "late"});
  save_to(tight, path, false);
  {
    const auto loaded = load_from(path, params_with(1));
    CHECK(sound(*loaded));
    same_answers(tight, *loaded, n + 300);
    CHECK_EQ(edges_in(*loaded, 1).size(), edges_in(tight, 1).size());
  }
  // The same without a limit: the append writes the edges made and removed, as it always did.
  EcHnsw free(space16(), params_with(0));
  fill(free, n);
  free.insert_edges(froms, tos, tags);
  save_to(free, path, true);
  CHECK_EQ(free.remove_edge(froms[0], tos[0], tags[0]), std::size_t{1});
  free.insert_edge(1, 2, "late");
  save_to(free, path, false);
  {
    const auto loaded = load_from(path, params_with(0));
    same_answers(free, *loaded, n);
  }
  std::filesystem::remove(path);
}

TEST(spans, read_back_on_many_threads_at_once) {
  constexpr std::size_t n = 4000;
  EcHnsw free(space16(), params_with(0));
  EcHnsw tight(space16(), params_with(1));
  fill(free, n);
  fill(tight, n);
  tight.trim();
  CHECK_EQ(tight.span_stats().in_memory, std::size_t{0});
  std::vector<Vec> queries;
  for (std::size_t i = 0; i < 400; ++i) queries.push_back(point_of_number(i * 11 + 5));
  const auto a = free.nearest(queries, {.k = 6}, 1);
  const auto b = tight.nearest(queries, {.k = 6}, 8);  // the spans are read back by whichever thread needs one first
  CHECK_EQ(a.size(), b.size());
  for (std::size_t q = 0; q < a.size() && q < b.size(); ++q) {
    CHECK_EQ(a[q].size(), b[q].size());
    for (std::size_t k = 0; k < a[q].size() && k < b[q].size(); ++k) CHECK_EQ(a[q][k].label, b[q][k].label);
  }
  CHECK(sound(tight));
}

TEST(spans, a_limit_set_later_lets_the_spans_go_and_none_keeps_them) {
  constexpr std::size_t n = 1500;
  EcHnsw index(space16(), params_with(0));
  fill(index, n);
  if (index.memory_limit() != 0) return;  // a run that sets a limit for every index (CONFORMA_SPACE_MEMORY)
  Vec before;
  CHECK(index.point_of(7, before));
  index.trim();
  CHECK_EQ(index.span_stats().in_memory, index.span_stats().spans);
  CHECK_EQ(index.span_stats().written, std::uint64_t{0});
  index.set_memory(1);
  CHECK_EQ(index.span_stats().in_memory, std::size_t{0});
  CHECK(index.span_stats().written > 0);
  Vec p;
  CHECK(index.point_of(7, p));
  CHECK(p == before);
  CHECK_EQ(index.span_stats().in_memory, std::size_t{1});
  index.set_memory(0);
  index.trim();  // no limit: nothing goes
  CHECK(sound(index));
  CHECK_EQ(index.size(), n);
}
