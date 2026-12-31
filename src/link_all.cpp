// Synaptic - the links of many points at once.
//
// One entry after another, each is searched for in the graph before it is linked, which costs as much as a search each. With all
// of them there, no search is needed. The points are parted into groups of near ones: a few of a group are drawn, each point goes
// to the drawn one it is nearest to, and so on until a group is small. Within a small group all are compared with all, in one
// table of products, and each point keeps those of the group that a link is worth: the nearest, then the nearest that is not
// nearer to one kept already, and so on (the rule of prune_neighbors). Near points can fall in two groups, so the points are
// grouped more than once, each time by others drawn; and so that a search can also go far, the same is done with a half of the
// points drawn at random, with a half of those, and so on. What a point kept in its groups is then put together by the same rule,
// each link is given back by the one it goes to, and a list with room left takes the nearest of what was found. Where points lie
// evenly, groups part many near ones: then each point looks at those its neighbours link to and chooses anew, a few times.
//
// Each step is pieces of a millisecond or so, to be shared out on the threads or done a few at a time (steps.hpp): a point's list is
// written by the thread that works it out alone, and nothing waits for anything within a step. What is drawn is drawn by the points'
// numbers, so the links are the same however the pieces are run.
#include "link_all.hpp"

#include <algorithm>
#include <bit>
#include <limits>
#include <numeric>
#include <utility>

#include "synaptic/common.hpp"
#include "synaptic/math.h"

namespace synaptic {

namespace {

constexpr std::uint32_t kGroup = 256;    // points compared all with all, at most
constexpr std::size_t kDrawn = 64;       // parts a group is split into, at most
constexpr std::uint32_t kLarge = 16384;  // a group whose points are shared out on the threads
constexpr int kDeepest = 40;             // splits after which a group is cut as it lies
constexpr std::size_t kKept = 16;        // what a point keeps of a group: a half of its links, but as many as this
constexpr std::size_t kKeptMost = 64;    // and no more than this
constexpr std::size_t kRun = 64;         // points whose links a thread chooses at a time
constexpr std::size_t kMany = 1024;      // and points it puts into parts
// A point's look at its neighbours' neighbours: how many of them it chooses from, the nearest, and how often all points look.
constexpr std::size_t kAround = 64;
constexpr std::size_t kLooks = 4;
// Whether they look at all is asked of a few points: what share of the links a look would choose is there already. As many as
// kEnough, as where points lie in heaps, and none looks; else they look until it is kDone.
constexpr std::size_t kAsked = 256;
constexpr double kEnough = 0.75;
constexpr double kDone = 0.95;
constexpr std::uint32_t kNobody = std::numeric_limits<std::uint32_t>::max();
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr std::size_t kWide = math::kLanes;

std::size_t padded(std::size_t n) { return (n + kWide - 1) / kWide * kWide; }

/// Points of `order`, from `first` to `last`.
struct Group {
  std::uint32_t first = 0;
  std::uint32_t last = 0;
  std::uint64_t key = 0;
  int depth = 0;
  std::uint32_t size() const { return last - first; }
};

/// Some points side by side (math::dot_columns), with their signs turned, so that the nearest has the smallest product.
void put_side_by_side(const LinkAll& how, const std::uint32_t* which, std::size_t n, std::vector<double>& columns) {
  columns.resize(padded(n) * how.dim);
  for (std::size_t j = 0; j < padded(n); ++j) {
    double* to = columns.data() + j / kWide * kWide * how.dim + j % kWide;
    const double* v = j < n ? how.points[which[j]] : nullptr;
    for (std::size_t i = 0; i < how.dim; ++i) to[i * kWide] = v != nullptr ? -v[i] : 0.0;
  }
}

/// Smaller is nearer: the products of u with points side by side.
void nearness(const LinkAll& how, const double* u, const double* columns, std::size_t n, double* out) {
  math::dot_columns(u, columns, how.dim, n, out);
  if (how.elliptic) {
    for (std::size_t j = 0; j < n; ++j) out[j] = out[j] < 0.0 ? out[j] : -out[j];
  }
}

/// The rule of the links over the points left[0 .. n) of which `left` holds how near they are (infinity: not to be linked):
/// the nearest is kept, then those go out that are nearer to it than their limit, and so on. row_of(k) gives the nearness of
/// point k to each. Of those as near as `spot`, which lie where the point itself does, one is kept: none of them is nearer to
/// another than to the point, so they would take all the places.
template <class RowOf>
std::size_t keep(double* left, const double* limits, double spot, std::size_t n, std::uint32_t* kept, std::size_t most, RowOf&& row_of) {
  std::size_t count = 0;
  std::size_t at = math::next_left(left, limits, limits, n);
  while (count < most && left[at] < kInf) {
    kept[count++] = static_cast<std::uint32_t>(at);
    if (left[at] <= spot) {
      for (std::size_t j = 0; j < n; ++j) left[j] = left[j] <= spot ? kInf : left[j];
    }
    left[at] = kInf;
    at = math::next_left(left, row_of(at), limits, n);
  }
  return count;
}

/// The points parted into groups of at most kGroup near ones: `order` is changed so that each group is a run of it.
class Parting {
 public:
  Parting(const LinkAll& how, std::vector<std::uint32_t>& order) : how_(how), order_(order), moved_(order.size()), part_(order.size()) {}

  Steps groups(std::uint32_t count, std::uint64_t key, std::vector<Group>& out) {
    std::vector<Group> done;
    std::vector<Group> open{Group{0, count, key, 0}};
    while (!open.empty()) {
      std::vector<Group> next;
      std::vector<Group> small;
      for (const Group& g : open) {
        if (g.size() > kLarge && g.depth < kDeepest) {
          const Drawn drawn(how_, order_, g);
          const std::function<void(std::size_t)> place = [&](std::size_t k) {
            drawn.place(how_, order_, g.first + k * kMany, std::min<std::size_t>(g.last, g.first + (k + 1) * kMany), part_);
          };
          co_await Pieces{(g.size() + kMany - 1) / kMany, place};
          split(g, drawn.parts, next);
        } else {
          small.push_back(g);
        }
      }
      std::vector<std::vector<Group>> parts(small.size());
      const std::function<void(std::size_t)> part = [&](std::size_t k) {
        std::vector<Group> todo{small[k]};
        while (!todo.empty()) {
          const Group g = todo.back();
          todo.pop_back();
          if (g.size() <= kGroup) {
            parts[k].push_back(g);
          } else if (g.depth >= kDeepest) {  // points on one spot: nothing parts them
            for (std::uint32_t at = g.first; at < g.last; at += kGroup) parts[k].push_back(Group{at, std::min(g.last, at + kGroup), 0, 0});
          } else {
            const Drawn drawn(how_, order_, g);
            drawn.place(how_, order_, g.first, g.last, part_);
            split(g, drawn.parts, todo);
          }
        }
      };
      co_await Pieces{small.size(), part};
      for (const std::vector<Group>& p : parts) done.insert(done.end(), p.begin(), p.end());
      open.swap(next);
    }
    // Small groups beside each other are one.
    std::sort(done.begin(), done.end(), [](const Group& a, const Group& b) { return a.first < b.first; });
    out.clear();
    for (const Group& g : done) {
      if (!out.empty() && g.last - out.back().first <= kGroup) {
        out.back().last = g.last;
      } else {
        out.push_back(g);
      }
    }
  }

 private:
  /// The parts of a group: a few points drawn from it, and each goes to the nearest of them.
  struct Drawn {
    std::size_t parts;
    std::vector<double> columns;

    Drawn(const LinkAll& how, const std::vector<std::uint32_t>& order, const Group& g)
        : parts(std::clamp<std::size_t>(2 * static_cast<std::size_t>(g.size()) / kGroup / kWide * kWide, kWide, kDrawn)) {
      std::uint32_t drawn[kDrawn];
      const std::size_t apart = g.size() / parts;
      for (std::size_t p = 0; p < parts; ++p) drawn[p] = order[g.first + p * apart + Rng::mix(g.key, p) % apart];
      put_side_by_side(how, drawn, parts, columns);
    }

    /// The part of each point of a run of `order`, into part_of.
    void place(const LinkAll& how, const std::vector<std::uint32_t>& order, std::size_t first, std::size_t last, std::vector<std::uint8_t>& part_of) const {
      double near[kDrawn];
      for (std::size_t i = first; i < last; ++i) {
        nearness(how, how.points[order[i]], columns.data(), parts, near);
        part_of[i] = static_cast<std::uint8_t>(math::next_left(near, near, near, parts));
      }
    }
  };

  /// The points of a group put in the order of their parts, which are groups themselves.
  void split(const Group& g, std::size_t parts, std::vector<Group>& out) {
    const std::uint32_t size = g.size();
    std::uint32_t ends[kDrawn + 1] = {};
    for (std::size_t i = g.first; i < g.last; ++i) ++ends[part_[i] + 1u];
    for (std::size_t p = 0; p < parts; ++p) ends[p + 1] += ends[p];
    std::uint32_t at[kDrawn];
    std::copy(ends, ends + parts, at);
    for (std::size_t i = g.first; i < g.last; ++i) moved_[g.first + at[part_[i]]++] = order_[i];
    std::copy(moved_.begin() + g.first, moved_.begin() + g.last, order_.begin() + g.first);
    for (std::size_t p = 0; p < parts; ++p) {
      if (ends[p + 1] == ends[p]) continue;
      const Group part{g.first + ends[p], g.first + ends[p + 1], Rng::mix(g.key, kDrawn + p), g.depth + 1};
      // All in one part: they lie on one spot, or as good as.
      out.push_back(part.size() == size ? Group{part.first, part.last, part.key, kDeepest} : part);
    }
  }

  const LinkAll& how_;
  std::vector<std::uint32_t>& order_;
  std::vector<std::uint32_t> moved_;
  std::vector<std::uint8_t> part_;
};

/// All of a group with all: what each keeps of it, into found(point)[0 .. most), the rest of it kNobody.
struct Table {
  std::vector<double> columns;
  std::vector<double> near;    // size rows, padded(size) apart
  std::vector<double> limits;  // the same, where they are not `near` itself
  std::vector<double> left;
  std::vector<const double*> rows;

  template <class Found>
  void of(const LinkAll& how, const std::uint32_t* which, std::size_t size, std::size_t most, Found&& found) {
    const std::size_t wide = padded(size);
    near.resize(size * wide);
    left.resize(wide);
    if (how.measure) {
      limits.resize(size * wide);
      for (std::size_t i = 0; i < size; ++i) how.measure(which[i], which, size, &near[i * wide], &limits[i * wide]);
    } else if (!offered(how, which, size, wide)) {
      put_side_by_side(how, which, size, columns);
      for (std::size_t i = 0; i < size; ++i) nearness(how, how.points[which[i]], columns.data(), size, &near[i * wide]);
    }
    for (std::size_t i = 0; i < size; ++i) {
      for (std::size_t j = size; j < wide; ++j) near[i * wide + j] = kInf;
      if (how.measure) {
        // With a gamma above 1 the rule leaves few: that is for the list, not for what it is chosen from.
        const double gamma = std::min(how.gamma, 1.0);
        for (std::size_t j = 0; j < size; ++j) limits[i * wide + j] *= gamma;
        std::fill(&limits[i * wide] + size, &limits[i * wide] + wide, kInf);
      }
    }
    const std::vector<double>& limit = how.measure ? limits : near;
    for (std::size_t i = 0; i < size; ++i) {
      std::copy(&near[i * wide], &near[i * wide] + wide, left.begin());
      left[i] = kInf;
      std::uint32_t kept[kKeptMost];
      const double spot = near[i * wide + i];
      const std::size_t count = keep(left.data(), &limit[i * wide], spot, wide, kept, most, [&](std::size_t k) { return &near[k * wide]; });
      std::uint32_t* out = found(which[i]);
      for (std::size_t k = 0; k < most; ++k) out[k] = k < count ? which[kept[k]] : kNobody;
    }
  }

  /// The table as one kernel on the backend given: the products of all rows with all.
  bool offered(const LinkAll& how, const std::uint32_t* which, std::size_t size, std::size_t wide) {
    if (how.backend == nullptr) return false;
    rows.resize(wide);
    for (std::size_t j = 0; j < wide; ++j) rows[j] = how.points[which[j < size ? j : 0]];
    static constexpr std::uint8_t code[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_MUL};
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_BY_ROW, nullptr, rows.data()}, {SYNAPTIC_MATH_BY_COL, nullptr, rows.data()}};
    const synaptic_math_kernel k{SYNAPTIC_MATH_SUM, code, sizeof code, in, 2, nullptr, 0, how.dim, size, wide};
    if (!math::offer(how.backend, k, near.data())) return false;
    for (double& x : near) x = how.elliptic && x < 0.0 ? x : -x;
    return true;
  }
};

/// How near a point is to each of some others.
struct Nearness {
  std::vector<double> columns;
  std::vector<double> near;    // padded, infinity past the last
  std::vector<double> limits;  // where they are not `near` itself
  const std::uint32_t* to = nullptr;
  std::size_t n = 0;

  void of(const LinkAll& how, std::uint32_t i, const std::vector<std::uint32_t>& others) {
    to = others.data();
    n = others.size();
    near.resize(padded(n));
    limits.resize(how.measure ? padded(n) : 0);
    if (!how.measure) put_side_by_side(how, to, n, columns);
    from(how, i, near, limits);
  }
  /// Another point to the same.
  void from(const LinkAll& how, std::uint32_t i, std::vector<double>& out, std::vector<double>& its_limits) const {
    if (how.measure) {
      how.measure(i, to, n, out.data(), its_limits.data());
      for (std::size_t j = 0; j < n; ++j) its_limits[j] *= how.gamma;
      std::fill(its_limits.begin() + static_cast<std::ptrdiff_t>(n), its_limits.end(), kInf);
    } else {
      nearness(how, how.points[i], columns.data(), n, out.data());
    }
    std::fill(out.begin() + static_cast<std::ptrdiff_t>(n), out.end(), kInf);
  }
};

/// A point's links chosen from some others.
struct Choice {
  Nearness nearness;
  std::vector<double> left;
  std::vector<double> row;
  std::vector<double> unused;
  std::vector<std::uint32_t> kept;
  std::vector<std::pair<double, std::uint32_t>> others;

  /// The points worth a link of `from`, each there once, into out, then the nearest of the others while there is room: how many
  /// are worth one, and in `all` how many there are.
  std::uint32_t of(const LinkAll& how, std::uint32_t i, const std::vector<std::uint32_t>& from, std::uint32_t* out, std::uint32_t* all) {
    nearness.of(how, i, from);
    std::vector<double>& near = nearness.near;
    left = near;
    row.resize(near.size());
    unused.resize(nearness.limits.size());
    kept.resize(how.room);
    double spot = 0.0;
    if (!how.measure) {
      math::dot_rows(how.points[i], how.dim, &how.points[i], 1, &spot);
      spot = -spot;
    }
    const double* limits = how.measure ? nearness.limits.data() : near.data();
    const std::size_t count = keep(left.data(), limits, spot, near.size(), kept.data(), how.room, [&](std::size_t k) {
      nearness.from(how, from[k], row, unused);
      return row.data();
    });
    for (std::size_t k = 0; k < count; ++k) {
      out[k] = from[kept[k]];
      near[kept[k]] = kInf;
    }
    std::size_t total = count;
    if (how.fill && total < how.room) {
      others.clear();
      for (std::size_t j = 0; j < from.size(); ++j) {
        if (near[j] < kInf) others.emplace_back(near[j], from[j]);
      }
      const std::size_t more = std::min(how.room - total, others.size());
      std::partial_sort(others.begin(), others.begin() + static_cast<std::ptrdiff_t>(more), others.end());
      for (std::size_t k = 0; k < more; ++k) out[total++] = others[k].second;
    }
    *all = static_cast<std::uint32_t>(total);
    return static_cast<std::uint32_t>(count);
  }
};

/// The points linked step by step.
class Linking {
 public:
  Linking(const LinkAll& all, std::vector<std::uint32_t>& to, std::vector<std::uint32_t>& how_many)
      : how(all), n(all.count), room(all.room), lists(to), counts(how_many) {}

  Steps run() {
    using Gather = std::function<void(std::uint32_t, std::vector<std::uint32_t>&)>;
    rank_all();
    co_await group_all();
    const Gather found = [this](std::uint32_t i, std::vector<std::uint32_t>& from) { found_by(i, from); };
    co_await choose_all(found);
    passes = {};
    co_await link_both_ways();
    if (n <= kGroup) co_return;  // each was compared with all the others
    const Gather look_around = [this](std::uint32_t i, std::vector<std::uint32_t>& from) { around(i, from); };
    double wanted = kEnough;
    double share = 0.0;
    co_await share_there(share);
    for (std::size_t look = 0; look < kLooks && share < wanted; ++look) {
      co_await choose_all(look_around);
      co_await link_both_ways();
      wanted = kDone;
      if (look + 1 < kLooks) co_await share_there(share);
    }
  }

 private:
  const LinkAll& how;
  const std::size_t n;
  const std::size_t room;
  std::vector<std::uint32_t>& lists;   // room places for each point
  std::vector<std::uint32_t>& counts;  // and how many are taken
  // The points in an order that has those of each half first, so that one number says where a point is in all of them.
  std::vector<std::size_t> sizes;     // of all, of a half of them, of a half of those ...
  std::vector<std::uint32_t> ranked;  // the points in that order
  std::vector<std::uint32_t> rank;    // each point's place in it
  std::vector<std::uint32_t> beside;  // the points, near ones beside each other: the order the threads take them in
  struct Pass {
    std::size_t size;                  // over the first `size` of the ranked points
    std::vector<std::uint32_t> found;  // what each keeps of its group, `most` places for each
  };
  std::vector<Pass> passes;
  std::size_t most = 0;
  std::vector<std::uint32_t> own;   // each point's own choice, room places for each: those worth a link first
  std::vector<std::uint32_t> kept;  // how many those are
  std::vector<std::uint32_t> all;   // and how many there are

  Steps for_each(const std::function<void(std::uint32_t)>& body) const {
    const std::function<void(std::size_t)> some = [&](std::size_t k) {
      for (std::size_t o = k * kRun; o < std::min(n, (k + 1) * kRun); ++o) body(beside[o]);
    };
    co_await Pieces{(n + kRun - 1) / kRun, some};
  }

  void rank_all() {
    std::vector<std::uint8_t> halves(n);  // how many halves a point is in
    sizes.assign(65, 0);
    for (std::size_t i = 0; i < n; ++i) {
      halves[i] = static_cast<std::uint8_t>(std::countr_one(Rng::mix(how.seed, i)));
      ++sizes[halves[i]];
    }
    for (std::size_t h = 64; h-- > 0;) sizes[h] += sizes[h + 1];
    std::vector<std::size_t> at(sizes.begin() + 1, sizes.end());
    at.push_back(0);
    ranked.resize(n);
    rank.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
      rank[i] = static_cast<std::uint32_t>(at[halves[i]]++);
      ranked[rank[i]] = static_cast<std::uint32_t>(i);
    }
  }

  Steps group_all() {
    most = std::clamp(room / 2, kKept, kKeptMost);
    std::vector<std::uint32_t> order(n);
    Parting parting(how, order);
    for (std::size_t half = 0; half < sizes.size() && sizes[half] > 1; ++half) {
      const std::size_t size = sizes[half];
      for (std::size_t pass = 0; pass < (size <= kGroup ? 1 : how.passes); ++pass) {
        std::copy(ranked.begin(), ranked.begin() + static_cast<std::ptrdiff_t>(size), order.begin());
        std::vector<Group> groups;
        co_await parting.groups(static_cast<std::uint32_t>(size), Rng::mix(how.seed, (static_cast<std::uint64_t>(half) << 32) + pass), groups);
        if (beside.empty()) beside = order;
        passes.push_back(Pass{size, std::vector<std::uint32_t>(size * most)});
        std::vector<std::uint32_t>& found = passes.back().found;
        const std::function<void(std::size_t)> compare = [&](std::size_t k) {
          thread_local Table table;
          table.of(how, &order[groups[k].first], groups[k].size(), most, [&](std::uint32_t point) { return &found[rank[point] * most]; });
        };
        co_await Pieces{groups.size(), compare};
      }
      if (size <= kGroup) break;
    }
  }

  /// What point i kept of its groups.
  void found_by(std::uint32_t i, std::vector<std::uint32_t>& from) const {
    from.clear();
    for (const Pass& pass : passes) {
      if (rank[i] >= pass.size) break;
      const std::uint32_t* f = &pass.found[rank[i] * most];
      for (const std::uint32_t* end = f + most; f != end && *f != kNobody; ++f) {
        if (std::find(from.begin(), from.end(), *f) == from.end()) from.push_back(*f);
      }
    }
  }

  /// Those point i links to, and the nearest of those they link to.
  void around(std::uint32_t i, std::vector<std::uint32_t>& from) const {
    thread_local std::vector<std::uint32_t> seen;  // the points taken already, by a hash
    thread_local Nearness nearness;
    thread_local std::vector<std::pair<double, std::uint32_t>> nearest;
    const std::size_t slots = std::bit_ceil(2 * room * (room + 1) + 2);
    seen.assign(slots, kNobody);
    const auto fresh = [&](std::uint32_t p) {
      std::size_t at = (p * 2654435761u) & (slots - 1);
      while (seen[at] != kNobody && seen[at] != p) at = (at + 1) & (slots - 1);
      return std::exchange(seen[at], p) != p;
    };
    const std::uint32_t* mine = &lists[i * room];
    const std::size_t count = counts[i];
    from.assign(mine, mine + count);
    (void)fresh(i);
    for (const std::uint32_t p : from) (void)fresh(p);
    for (std::size_t k = 0; k < count; ++k) {
      const std::uint32_t* theirs = &lists[mine[k] * room];
      for (std::size_t j = 0; j < counts[mine[k]]; ++j) {
        if (fresh(theirs[j])) from.push_back(theirs[j]);
      }
    }
    if (from.size() <= count + kAround) return;
    nearness.of(how, i, from);
    nearest.clear();
    for (std::size_t k = count; k < from.size(); ++k) nearest.emplace_back(nearness.near[k], from[k]);
    std::nth_element(nearest.begin(), nearest.begin() + static_cast<std::ptrdiff_t>(kAround), nearest.end());
    for (std::size_t k = 0; k < kAround; ++k) from[count + k] = nearest[k].second;
    from.resize(count + kAround);
  }

  /// Each point's own choice, from what `gather(i, from)` puts together.
  Steps choose_all(const std::function<void(std::uint32_t, std::vector<std::uint32_t>&)>& gather) {
    own.resize(n * room);
    kept.resize(n);
    all.resize(n);
    const std::function<void(std::uint32_t)> choose = [&](std::uint32_t i) {
      thread_local Choice choice;
      thread_local std::vector<std::uint32_t> from;
      gather(i, from);
      kept[i] = choice.of(how, i, from, &own[i * room], &all[i]);
    };
    co_await for_each(choose);
  }

  /// The lists: what each point chose and who chose it; too many are chosen from again, and a list with room left takes the
  /// nearest of the others found.
  Steps link_both_ways() {
    std::vector<std::size_t> ends(n + 1, 0);
    for (std::size_t i = 0; i < n; ++i) {
      for (std::uint32_t k = 0; k < kept[i]; ++k) ++ends[own[i * room + k] + 1u];
    }
    std::partial_sum(ends.begin(), ends.end(), ends.begin());
    std::vector<std::uint32_t> back(ends[n]);  // who chose each point, in the order of their numbers
    std::vector<std::size_t> at(ends.begin(), ends.end() - 1);
    for (std::size_t i = 0; i < n; ++i) {
      for (std::uint32_t k = 0; k < kept[i]; ++k) back[at[own[i * room + k]]++] = static_cast<std::uint32_t>(i);
    }
    const std::function<void(std::uint32_t)> join = [&](std::uint32_t i) {
      thread_local Choice choice;
      thread_local std::vector<std::uint32_t> from;
      const std::uint32_t* mine = &own[i * room];
      from.assign(mine, mine + kept[i]);
      for (std::size_t k = ends[i]; k < ends[i + 1]; ++k) {
        if (std::find(mine, mine + kept[i], back[k]) == mine + kept[i]) from.push_back(back[k]);
      }
      std::uint32_t* out = &lists[i * room];
      if (from.size() > room) {
        (void)choice.of(how, i, from, out, &counts[i]);
        return;
      }
      for (std::uint32_t k = kept[i]; k < all[i] && from.size() < room; ++k) {
        if (std::find(from.begin(), from.end(), mine[k]) == from.end()) from.push_back(mine[k]);
      }
      std::copy(from.begin(), from.end(), out);
      counts[i] = static_cast<std::uint32_t>(from.size());
    };
    co_await for_each(join);
  }

  /// Of the links a few points would choose by a look around, the share there already.
  Steps share_there(double& share) const {
    const std::size_t asked = std::min(n, kAsked);
    std::vector<std::uint32_t> there(asked);
    std::vector<std::uint32_t> chosen(asked);
    const std::function<void(std::size_t)> ask = [&](std::size_t k) {
      thread_local Choice choice;
      thread_local std::vector<std::uint32_t> from;
      const std::uint32_t i = ranked[k];
      const std::uint32_t* mine = &lists[i * room];
      std::vector<std::uint32_t> out(room);
      std::uint32_t total = 0;
      around(i, from);
      chosen[k] = choice.of(how, i, from, out.data(), &total);
      for (std::uint32_t c = 0; c < chosen[k]; ++c) there[k] += std::find(mine, mine + counts[i], out[c]) != mine + counts[i] ? 1u : 0u;
    };
    co_await Pieces{asked, ask};
    const auto sum = [](const std::vector<std::uint32_t>& of) { return static_cast<double>(std::accumulate(of.begin(), of.end(), 0u)); };
    share = sum(there) / std::max(sum(chosen), 1.0);
  }
};

}  // namespace

Steps link_all(const LinkAll& how, std::vector<std::uint32_t>& lists, std::vector<std::uint32_t>& counts) {
  counts.assign(how.count, 0);
  lists.assign(how.count * how.room, 0);
  if (how.count < 2) co_return;
  Linking linking(how, lists, counts);
  co_await linking.run();
}

}  // namespace synaptic
