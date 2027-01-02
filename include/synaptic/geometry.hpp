// Synaptic - elliptic / spherical manifold math, the conformal scale field
// Omega(u), distance metrics and the Elliptic Conformal Geometric HNSW index
// (EC-HNSW).
//
// Mathematical conventions (docs/specification.md, section 2)
// -----------------------------------------------------------
//  * Points are unit vectors u in S^{d-1}; curvature kappa > 0, R = 1/sqrt(kappa).
//  * ip(u, v) = |<u, v>| for `model: elliptic` (antipodal points are the same
//    point), <u, v> for `model: spherical`.
//  * Base geodesic distance:  d_E(u, v) = (1/sqrt(kappa)) * acos(clip(ip, -1, 1)).
//    Angles under about 2.6 degrees are taken from the chord, 2 asin(|u -+ v| / 2),
//    because acos loses half of its digits next to 1.
//  * Conformal field:  Omega(u) = Omega_0 + sum_k w_k exp(-d_E(u, a_k)^2 / (2 sigma_k^2)),
//    multiplied by a uniform zoom factor and clamped to at least 1e-6.
//  * Conformal distance (symmetric midpoint rule):
//        d_EC(u, v) = (Omega(u) + Omega(v)) / 2 * d_E(u, v).
//
// All of this math runs as fused kernels (synaptic/math.h), many distances in one kernel:
// a batch of distances from u to the points v_r is one sum kernel of the dot products <u, v_r>
// (in the order of `dot`), one map kernel of the angles (ABS, ACOS, a scale), the chord
// kernels for the pairs closer than about 2.6 degrees, and for d_EC one map kernel of
// (Omega(u) + Omega(v_r)) / 2 * d_E. Omega(u) is a batch of the anchors' distances and one
// sum kernel of w_k exp(-d^2 / (2 sigma_k^2)), in the order of math.h, added to Omega_0.
// Each kernel is offered first to the backend the manifold names (`math { backend: ... }`
// in a program); with none, the CPU runs its compiled loops.
//
// Trade-offs that callers must know about
// ---------------------------------------
//  * d_EC is NOT a metric. It is symmetric and zero on identical points, but
//    the triangle inequality fails whenever Omega is larger at the endpoints
//    than at an intermediate point (tests/test_geometry.cpp computes a
//    concrete violation). HNSW only needs a dissimilarity, but pruning
//    arguments that rely on metric properties do not hold; recall is measured,
//    never assumed.
//  * EC-HNSW is an approximate index: `nearest` can miss true nearest
//    neighbours. With `exact` it compares every entry, the reference.
//  * A search goes down to what is near by spheres within spheres (src/router.hpp),
//    then along the links between near neighbours. Where the spheres alone say that
//    nothing else can be nearer, its answer is the exact one.
//  * Concurrency: an EcHnsw instance is meant to be owned by exactly one actor
//    (the LayerRouterActor) and reached through messages, which serialise every
//    change. Its const queries keep their search state per thread (no member is
//    written by a search), so any number of threads may search one index at once
//    while nothing changes it: a search for many positions does
//    that, on threads that claim work by fetch-add and are awaited by spinning
//    (no lock, no join). Changing an index while another thread searches it is a
//    data race; nothing here guards against it.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "synaptic/common.hpp"
#include "synaptic/map.hpp"
#include "synaptic/math.hpp"

namespace synaptic {

class KernelPool;
class Steps;
class Router;

namespace math {
struct Backend;
}

using Vec = std::vector<double>;

enum class Model { Elliptic, Spherical };
const char* model_name(Model model) noexcept;

/// Norms at or below this value are treated as zero and replaced by the
/// deterministic fallback unit vector e_0.
inline constexpr double kNormEpsilon = 1e-12;
/// Lower clamp of the conformal factor.
inline constexpr double kOmegaFloor = 1e-6;

/// Numeric kernels. This namespace is the SIMD/GPU seam: build with
/// -DSYNAPTIC_SIMD=ON for the AVX2/FMA implementation of `dot`.
namespace kernels {
double dot(const double* a, const double* b, std::size_t n) noexcept;
const char* backend_name() noexcept;
}  // namespace kernels

double dot(const Vec& a, const Vec& b) noexcept;
double norm(const Vec& a) noexcept;
double clip(double x, double lo, double hi) noexcept;
/// The fallback unit vector e_0 = (1, 0, ..., 0).
Vec fallback_unit(std::size_t dim);
/// Returns v / |v|, or the fallback unit vector if |v| is zero, tiny or not finite.
Vec normalize(const Vec& v, bool* used_fallback = nullptr);
/// Great-circle interpolation between unit vectors (t in [0, 1]).
Vec slerp(const Vec& a, const Vec& b, double t);

struct Manifold {
  std::size_t dim = 3;
  double kappa = 1.0;
  Model model = Model::Elliptic;
  /// The backend each kernel of the geometry is offered first (`math { backend: ... }`);
  /// null: the CPU's compiled loops.
  const math::Backend* backend = nullptr;

  double radius() const noexcept;
  /// |<u,v>| (elliptic) or <u,v> (spherical).
  double ip(const Vec& u, const Vec& v) const noexcept;
  /// acos(clip(ip, -1, 1)) in radians (from the chord for small angles).
  double angle(const Vec& u, const Vec& v) const noexcept;
  /// d_E(u, v).
  double geodesic(const Vec& u, const Vec& v) const noexcept;
  /// d_E(u, *vs[r]) for r < count, into out: one batch of fused kernels. Each *vs[r] has at
  /// least u.size() coordinates. geodesic(u, v) is the batch of one, so the two agree.
  void geodesics(const Vec& u, const Vec* const* vs, std::size_t count, double* out) const;
  /// angle(u, *vs[r]) for r < count, into out, the same way.
  void angles(const Vec& u, const Vec* const* vs, std::size_t count, double* out) const;
  /// Largest possible d_E: pi*R/2 (elliptic) or pi*R (spherical).
  double diameter() const noexcept;
  /// v, or -v when the model is elliptic and -v lies on u's hemisphere.
  Vec representative(const Vec& u, const Vec& v) const;
  /// Point at parameter t on the geodesic from u to (the representative of) v.
  Vec arc_point(const Vec& u, const Vec& v, double t) const;
  /// Angle at vertex b between the geodesics b->a and b->c. Conformal
  /// rescaling leaves this angle unchanged.
  double vertex_angle(const Vec& a, const Vec& b, const Vec& c) const;
  /// Exact equality of points (modulo the antipodal identification).
  bool same_point(const Vec& u, const Vec& v) const noexcept;
};

struct Anchor {
  Vec a;               ///< unit vector
  double w = 0.0;      ///< weight; negative weights compress (Omega < Omega_0)
  double sigma = 1.0;  ///< width in geodesic-distance units
};

/// Smooth positive scalar field Omega(u) with dynamic anchors.
class ConformalField {
 public:
  explicit ConformalField(double omega0 = 1.0) : omega0_(omega0) {}

  double omega0() const noexcept { return omega0_; }
  void set_omega0(double omega0) noexcept;
  /// Uniform zoom factor multiplying the whole field (1 by default).
  double zoom() const noexcept { return zoom_; }
  void set_zoom(double zoom) noexcept;

  const std::vector<Anchor>& anchors() const noexcept { return anchors_; }
  std::size_t add_anchor(Anchor anchor);
  bool update_anchor(std::size_t index, double w, double sigma);

  double omega(const Manifold& m, const Vec& u) const noexcept;

  /// Puts back a field as it was saved: the anchors' positions are taken as they are (they
  /// were normalised when added), so a loaded field gives the saved values to the last digit.
  void restore(double omega0, double zoom, std::vector<Anchor> anchors);

  /// Incremented by every mutation; lets caches detect staleness.
  std::uint64_t version() const noexcept { return version_; }

 private:
  double omega0_ = 1.0;
  double zoom_ = 1.0;
  std::vector<Anchor> anchors_;
  std::uint64_t version_ = 0;
};

/// A manifold together with its conformal field.
struct Space {
  Manifold manifold;
  ConformalField field;

  double omega(const Vec& u) const noexcept { return field.omega(manifold, u); }
  double geodesic(const Vec& u, const Vec& v) const noexcept { return manifold.geodesic(u, v); }
  /// d_EC(u, v), the symmetric midpoint conformal distance.
  double conformal(const Vec& u, const Vec& v) const noexcept;
};

/// Distance interface used for routing and for reranking. Implementations
/// may be true metrics or mere dissimilarities; `is_metric` says which.
class IDistanceMetric {
 public:
  virtual ~IDistanceMetric() = default;
  virtual double distance(const Vec& u, const Vec& v) const = 0;
  /// Fast path when Omega at both endpoints is already known (the index
  /// caches Omega per node). The default ignores the cached values.
  virtual double distance_cached(const Vec& u, double omega_u, const Vec& v, double omega_v) const {
    (void)omega_u;
    (void)omega_v;
    return distance(u, v);
  }
  /// distance_cached(u, omega_u, *vs[r], omegas[r]) for r < count, into out: the index asks
  /// for its distances in batches. The metrics of this file run a batch as a few fused
  /// kernels; this default calls distance_cached for each.
  virtual void distances_cached(const Vec& u, double omega_u, const Vec* const* vs, const double* omegas,
                                std::size_t count, double* out) const;
  virtual const char* name() const noexcept = 0;
  /// True only when the triangle inequality is guaranteed.
  virtual bool is_metric() const noexcept = 0;
  /// True when distances may be asked from several threads at once (the batches of
  /// EcHnsw::nearest and insert_batch). False unless a metric says otherwise.
  virtual bool concurrent() const noexcept { return false; }
};

/// d_E. A true metric.
class GeodesicMetric final : public IDistanceMetric {
 public:
  explicit GeodesicMetric(Manifold m) : m_(m) {}
  double distance(const Vec& u, const Vec& v) const override { return m_.geodesic(u, v); }
  void distances_cached(const Vec& u, double omega_u, const Vec* const* vs, const double* omegas, std::size_t count,
                        double* out) const override;
  const char* name() const noexcept override { return "geodesic"; }
  bool is_metric() const noexcept override { return true; }
  bool concurrent() const noexcept override { return m_.backend == nullptr; }
  const Manifold& manifold() const noexcept { return m_; }

 private:
  Manifold m_;
};

/// d_EC, the symmetric midpoint rule. Not a metric. Holds a non-owning
/// pointer to the Space, which must outlive the metric.
class MidpointConformalMetric final : public IDistanceMetric {
 public:
  explicit MidpointConformalMetric(const Space* space) : space_(space) {}
  double distance(const Vec& u, const Vec& v) const override { return space_->conformal(u, v); }
  double distance_cached(const Vec& u, double omega_u, const Vec& v, double omega_v) const override {
    return 0.5 * (omega_u + omega_v) * space_->manifold.geodesic(u, v);
  }
  void distances_cached(const Vec& u, double omega_u, const Vec* const* vs, const double* omegas, std::size_t count,
                        double* out) const override;
  const char* name() const noexcept override { return "conformal-midpoint"; }
  bool is_metric() const noexcept override { return false; }
  bool concurrent() const noexcept override { return space_->manifold.backend == nullptr; }
  const Space* space() const noexcept { return space_; }

 private:
  const Space* space_;
};

/// Conformal length of the base geodesic: integral of Omega along the
/// great-circle arc from u to v (composite Simpson rule with `steps`
/// sub-intervals). With steps == 1 it is the trapezoid rule, i.e. exactly the
/// midpoint formula d_EC. It is the length of one specific path, hence an
/// upper bound on the true conformal geodesic distance (a shortest path
/// would bend toward regions of small Omega); it is not a metric either.
class PathIntegralConformalMetric final : public IDistanceMetric {
 public:
  PathIntegralConformalMetric(const Space* space, std::size_t steps = 32);
  double distance(const Vec& u, const Vec& v) const override;
  const char* name() const noexcept override { return "conformal-path-integral"; }
  bool is_metric() const noexcept override { return false; }
  bool concurrent() const noexcept override { return space_->manifold.backend == nullptr; }
  std::size_t steps() const noexcept { return steps_; }

 private:
  const Space* space_;
  std::size_t steps_;
};

// ---------------------------------------------------------------------------
// Neighbour pruning (a free function so it can be tested in isolation; EcHnsw
// uses exactly this).
// ---------------------------------------------------------------------------

/// How the minimum angular separation theta_min is measured during pruning.
enum class PruneAngleMode {
  /// Elliptic angle between the candidate and an already kept neighbour,
  /// acos(ip(e, r)). This is the default reading of the specification.
  PointSeparation,
  /// Angle at the query between the geodesics q->e and q->r (rejects
  /// collinear edges even when the two endpoints are far apart).
  EdgeAngle,
};

struct PruneParams {
  double gamma = 1.0;      ///< diversity factor in tau(q, e) = gamma * Omega(q)/Omega(e)
  double theta_min = 0.0;  ///< minimum angular separation in radians (0 disables)
  PruneAngleMode mode = PruneAngleMode::PointSeparation;
  bool backfill = true;    ///< refill from pruned candidates while degree < cap
};

struct PruneCandidate {
  std::uint32_t id = 0;
  const Vec* v = nullptr;
  double omega = 1.0;
  double dist = 0.0;  ///< routing distance to the query
};

/// Angular-geodesic neighbour selection. Candidates are visited in order of
/// increasing distance to q; e is kept unless, for some already kept r,
///     d(e, r) < tau(q, e) * d(q, e)        (conformal diversity), or
///     separation(e, r) < theta_min          (angular redundancy).
/// With gamma = 1 and a constant field the first rule is the classic HNSW
/// heuristic. If fewer than `cap` are kept and `backfill` is set, pruned
/// candidates are appended in order of distance. `pruned_out`, if given,
/// receives the ids rejected by the two rules (before backfill).
std::vector<std::uint32_t> prune_neighbors(const Manifold& m, const IDistanceMetric& metric,
                                           const PruneParams& params, const Vec& q, double omega_q,
                                           std::vector<PruneCandidate> candidates, std::size_t cap,
                                           std::vector<std::uint32_t>* pruned_out = nullptr);

// ---------------------------------------------------------------------------
// EC-HNSW
// ---------------------------------------------------------------------------

using Label = std::uint64_t;

struct HnswParams {
  std::size_t M = 16;        ///< the least M_max may be, at least 2
  std::size_t M_max0 = 32;   ///< degree cap ("M_max")
  std::size_t ef_construction = 200;
  std::size_t ef_search = 64;
  double alpha = 1.0;        ///< read and kept; levels were drawn by it up to 14.6
  double gamma = 1.0;        ///< diversity factor of the pruning threshold
  double min_angle_deg = 0.0;
  PruneAngleMode prune_mode = PruneAngleMode::PointSeparation;
  bool backfill = true;
  int max_level = 24;        ///< how deep the router's spheres lie in one another, at most
  std::uint64_t seed = 42;
  /// The bytes the index's spans may hold in memory (0: no limit). Past it, trim() writes the
  /// spans used least lately to a file of the index's own and lets them go; a span is read
  /// back when it is next used.
  std::size_t memory = 0;
};

/// What an entry is: a point (grade 1), a point pair (2), a circle or a line (3), a sphere or a plane (4). Each grade has a
/// graph of its own, with its own router. None: no entry.
enum class Grade : std::uint8_t { None = 0, Point = 1, Pair = 2, Circle = 3, Sphere = 4 };

/// How an entry meets another, said of the first. Inside: in the closed ball of a sphere (a
/// plane is a sphere whose radius is a quarter turn); Holds: the converse. On: a point on a
/// sphere's boundary, a point on a circle or a line, a pair whose ends are on a circle;
/// Through: the converse. End: a point that ends a pair; Joins: a pair, of its ends.
/// Overlaps: two spheres that cross (they share more than a point and neither holds the
/// other: some of one are the other); its own converse.
enum class Meet : std::uint8_t { Inside = 1, Holds = 2, On = 3, Through = 4, End = 5, Joins = 6, Overlaps = 7 };
/// "inside", "holds", "on", "through", "end", "joins", "overlaps".
const char* meet_name(Meet how) noexcept;
/// The Meet of a name meet_name gives; false for any other name.
bool meet_from_name(const std::string& name, Meet& out) noexcept;

struct Hit {
  Label label = 0;
  double dist = 0.0;
};

/// How a search went in one channel: down the spheres of its router, then, unless nothing else could be nearer, along its links.
struct ChannelTrace {
  Grade grade = Grade::None;
  std::uint32_t spheres = 0;     ///< the spheres of the router
  std::uint32_t opened = 0;      ///< and those looked into
  std::uint32_t by_spheres = 0;  ///< distances measured on the way down, to centres and entries
  bool closed = false;           ///< nothing in the spheres not opened could be nearer: what was found is exact
  std::uint32_t hops = 0;        ///< node expansions along the links
  std::uint32_t by_links = 0;    ///< and the distances measured there
  bool of_tag = false;           ///< by the spheres and links of those alone that have the tag asked for
  double best = 0.0;
};

/// A "hop" is one sphere opened or one node expansion (its adjacency list is scanned).
struct SearchStats {
  std::uint64_t hops = 0;
  std::uint64_t dist_evals = 0;
  std::vector<ChannelTrace> channels;
};

/// The records of a saved index (synaptic/space_file.hpp writes and reads them).
namespace spacefile {
class Writer;
class Out;
class In;
struct Part;
}  // namespace spacefile

struct GraphStats {
  std::size_t nodes = 0;       ///< stored nodes including tombstones
  std::size_t live = 0;
  std::size_t tombstones = 0;
  std::size_t links = 0;       ///< of the live nodes, to near neighbours
  std::size_t spheres = 0;     ///< of the routers
  int levels = 0;              ///< how deep they lie in one another
};

class EcHnsw {
 public:
  EcHnsw(Space space, HnswParams params);
  ~EcHnsw();
  EcHnsw(const EcHnsw&) = delete;
  EcHnsw& operator=(const EcHnsw&) = delete;

  const Space& space() const noexcept { return space_; }
  const HnswParams& params() const noexcept { return params_; }

  /// Replaces the conformal field and refreshes the cached Omega of every
  /// node. Existing edges are kept: the graph stays navigable, but it was
  /// pruned under the previous field (measure recall if that matters).
  void set_field(const ConformalField& field);
  /// Overrides the routing metric (default: MidpointConformalMetric over this
  /// index's space). The index was built for dissimilarities, not metrics.
  void set_route_metric(std::shared_ptr<const IDistanceMetric> metric);
  /// The pool whose threads take the batches' work (kernel.hpp; it lives longer than the index). None: a batch
  /// starts threads of its own.
  void set_loops(KernelPool* loops) noexcept { loops_ = loops; }
  const IDistanceMetric& route_metric() const noexcept { return *metric_; }

  // --- dynamic maintenance -------------------------------------------------
  /// Many points at once, in the order given; returns how many. They wait, and are linked together
  /// (link_all.hpp) on `threads` threads (0: one per core, at most 16) by the first call that needs
  /// the links: the same links on any number of threads. With a limit on memory, a rule of angles or
  /// a metric that is not d_EC, each is linked by a search as it comes. What each new point meets is found on the threads and linked in order. Throws, inserting nothing, on a
  /// duplicate label or a wrong dimension.
  std::size_t insert_batch(const std::vector<Label>& labels, const std::vector<Vec>& vs,
                           unsigned threads = 0);
  /// Moves an entry exactly there, with all that lies in it; what holds it then is what the numbers say. The lists of its former
  /// neighbours are mended and it is linked again; links from others lead to it still. False for an
  /// unknown label.
  bool update_vec(Label label, const Vec& v);
  /// Links some of the entries that wait for their links, a piece of a millisecond or so after another while more() says so, on
  /// `threads` threads (0: one per core, at most 16): whether every entry has its links. From the first call on until then no
  /// search waits for the links, but compares its point with every entry; what else needs them makes the rest. The links are
  /// those one call would have made.
  bool link_some(unsigned threads, const std::function<bool()>& more);
  /// Soft delete: the node stays in the graph as a traversable tombstone but
  /// is never returned or linked to again.
  bool remove(Label label);
  /// Takes the tombstones out of the memory: every live entry whose links lead to one is linked past it, and the ids are given
  /// anew (labels are stable). Returns how many there were.
  std::size_t compact();

  // --- queries ---------------------------------------------------------------
  /// What is asked of a search: the `k` nearest, or as many as there are `within` a distance; of one grade, with a tag.
  struct Wanted {
    std::size_t k = std::numeric_limits<std::size_t>::max();
    std::string tag = {};
    Grade grade = Grade::None;  ///< None: of every grade
    double within = std::numeric_limits<double>::infinity();
    bool exact = false;  ///< every entry is compared, not those met along the links
  };
  /// The nearest by the routing distance, the nearest first, then by label. Along the links it is approximate: a beam of
  /// ef_search or k entries in the graph of each grade. A tag filters inside the beam: every entry still leads on, but only those
  /// with the tag fill it. Such a beam measures about ef * M_max0 * live / m distances for a tag on m entries and a scan m, so
  /// where m * m <= ef * M_max0 * live the m are compared, which is exact.
  std::vector<Hit> nearest(const Vec& q, const Wanted& wanted, SearchStats* stats = nullptr) const;
  /// The same for each of many positions, on up to `threads` threads (0: one per core, at most 16; one when the routing metric is
  /// not concurrent()).
  std::vector<std::vector<Hit>> nearest(const std::vector<Vec>& queries, const Wanted& wanted, unsigned threads = 0) const;
  /// The others nearest to an entry: not itself, what holds it and what lies in it; with no grade asked for, points and spheres.
  std::vector<Hit> nearest(Label label, const Wanted& wanted, SearchStats* stats = nullptr) const;

  // --- tags ----------------------------------------------------------------------
  /// Adds a tag to an entry (false if the label is unknown or the entry has it already).
  bool add_tag(Label label, const std::string& tag);
  bool remove_tag(Label label, const std::string& tag);
  /// The entry's tags in the order they were first used in the index.
  std::vector<std::string> tags_of(Label label) const;
  // --- radii ---------------------------------------------------------------------
  /// Gives a point or a sphere a radius, 0 for a point: what it holds then is what lies within it. False for an unknown label.
  bool set_radius(Label label, double radius);
  /// The entry's radius, or -1 if the label is unknown.
  double radius_of(Label label) const;

  // --- router channels by grade ----------------------------------------------------------
  // Each grade is a graph of its own: an entry links only to entries of its grade, from the
  // channel's own router. The links across channels say
  // where objects meet, found exactly at the insert (no tolerance but 1e-9 of the diameter,
  // within which a point counts as on a boundary, a circle or a line): a point inside a
  // sphere or on it, on a circle or a line, at the end of a pair; a pair, a circle or a
  // sphere inside a sphere; a pair on a circle. Containment is kept as its direct links (to
  // the smallest spheres that hold an entry), so a walk up or down them is every sphere that
  // holds it or everything inside it. Each throws std::invalid_argument on an unknown label, an
  // end that is no point, or a label already present.

  /// A point (grade 1).
  void insert_point(Label label, const Vec& v, const std::vector<std::string>& tags = {});
  /// A sphere (grade 4): the closed ball of geodesic radius `radius` > 0 about `centre` (a
  /// radius of a quarter turn, pi / (2 sqrt(kappa)), is a plane: its boundary is a great sphere).
  void insert_sphere(Label label, const Vec& centre, double radius, const std::vector<std::string>& tags = {});
  /// Spheres put where they fit, one after the other: labels[i] about centres[i] with radii[i] (above 0) with its spheres of
  /// `withins[i]` (each a live sphere of the index before the call; one at least), with tags[i] (no tags
  /// at all: an empty list). One fits where it lies in one of `within` at least, in no sphere but those of `within` and the
  /// spheres that hold them, holds no entry and crosses no sphere past its centre. It goes at its centre with its radius when
  /// that fits and lies in every sphere of `within`; else in the lens of all of them, or of all but one, and so on (left out
  /// first: the one that meets the fewest of the rest, missing them by most; when each meets every other, the one the point
  /// deepest in them lies furthest out of; then the smallest): about the point deepest inside them, no larger than its radius nor
  /// than half of how deep that point is; the proposal, when it fits, is kept unless that lies in more of them; in none together,
  /// in one alone, the widest first. Which of `within` it lies in does not depend on their order. Returns for each the labels of
  /// `within` it lies in, in their order; none when it fits nowhere, and then it is not put in. The places are found on up to
  /// `threads` threads, and are the same on any number.
  std::vector<std::vector<Label>> fit_spheres(const std::vector<Label>& labels, const std::vector<Vec>& centres,
                                              const std::vector<double>& radii, const std::vector<std::vector<Label>>& withins,
                                              const std::vector<std::vector<std::string>>& tags = {}, unsigned threads = 0);
  /// Points put where they fit in the same way: in as many of `withins[i]` as they can lie in together, in no other sphere, and
  /// not on an entry.
  std::vector<std::vector<Label>> fit_points(const std::vector<Label>& labels, const std::vector<Vec>& centres,
                                             const std::vector<std::vector<Label>>& withins,
                                             const std::vector<std::vector<std::string>>& tags = {}, unsigned threads = 0);
  /// A thing put in by what it lies in, its place worked out: a point in the entries `within` (at the top, in none, when none
  /// is given), `about` there when they hold that, else the way `about` lies from the middle of them. An entry that comes to
  /// hold something becomes a sphere where it is, as wide as leaves what lies beside it as much room. An entry the index
  /// holds goes into `within` too, with all that lies in it, by one conformal map, and with `there` to `about`. What cannot
  /// be placed in all of `within` (spheres that do not meet hold no point together) lies in the rest because it was said:
  /// over() and under() give both. Throws std::invalid_argument when it cannot lie there (why_not_in).
  void put(Label label, const Vec& about, const std::vector<Label>& within, const std::vector<std::string>& tags = {},
           bool there = false);
  /// What a batch of put says of one entry.
  struct Thing {
    Label label = 0;
    const Vec* about = nullptr;  ///< where it goes, or near where
    bool there = false;          ///< `about` is where the program says, not where the name puts it
    double radius = -1.0;        ///< below 0: not said
    std::vector<Label> in = {};
    const std::vector<std::string>* tags = nullptr;
  };
  /// Many things, each after those before it, which it may lie in; the same on any number of threads. With a position or a
  /// radius and nothing it lies in, an entry lies exactly there, and what holds what is what the numbers say; with something
  /// it lies in, it is fitted there, near `about` and as large as fits, and lies in what it does not fit in because it was
  /// said. An entry the index holds is moved, resized, tagged or put in more.
  void put(const std::vector<Thing>& things, unsigned threads = 0);
  /// Why `label` cannot be put in `holder`, null when it can.
  const char* why_not_in(Label label, Label holder) const;
  /// The pair of the points a and b (grade 2), routed at the middle of the arc between them;
  /// its radius is half the arc. In an elliptic space b is taken on a's side.
  void insert_pair(Label label, Label a, Label b, const std::vector<std::string>& tags = {});
  /// The circle through the points a, b and c (grade 3): the sphere's section by the plane of
  /// the three, routed at its centre on the sphere (a great circle, a line, at a). In an
  /// elliptic space b and c are taken on a's side. Throws when two of them are one point.
  void insert_circle(Label label, Label a, Label b, Label c, const std::vector<std::string>& tags = {});
  /// Why the pair (two points) or the circle (three) through `points` cannot be made: the
  /// message insert_pair or insert_circle would throw, empty when it can.
  std::string shape_error(const std::vector<Label>& points) const;
  /// The entry's grade: None for an unknown label.
  Grade grade_of(Label label) const;
  /// The live entries `label` meets as `how` (direct links), by label; what a pair joins in the order it was made of them.
  std::vector<Label> meets(Label label, Meet how) const;
  /// Every sphere whose closed ball holds the entry, walked up the links: Hit.dist is its
  /// radius, the smallest first (the most specific).
  std::vector<Hit> over(Label label) const;
  /// Every entry inside the sphere `label`, walked down the links: Hit.dist is d_E from the
  /// sphere's centre to the entry's, the nearest first. Nothing for an entry that is no sphere.
  std::vector<Hit> under(Label label) const;
  /// The spheres that hold a position, the smallest first, with their radii.
  std::vector<Hit> over(const Vec& q) const;
  // --- edges: tagged links from one entry to another, found from either end ----------
  /// An edge from `from` to `to` with the tag `tag`: entries of the index, of any grade; an
  /// edge has no name and no place in the search graph. An edge made twice is there once.
  /// An entry may have an edge to itself. Throws for a label the index does not hold.
  void insert_edge(Label from, Label to, const std::string& tag);
  /// Many edges, as insert_edge one after another in the order given; each is checked before
  /// any is made. The lists are filled span by span: with a memory limit, the spans out of
  /// memory that the next ones need are read back ahead on `threads` threads (0: the cores, at
  /// most 16), so that each span is read once a batch, not once an edge.
  /// Gives how many were not there before.
  std::size_t insert_edges(const std::vector<Label>& froms, const std::vector<Label>& tos, const std::vector<std::string>& tags,
                           unsigned threads = 0);
  /// Removes the edge from `from` to `to` with the tag: how many there were, 1 at most but in an index loaded from a file that an
  /// earlier release saved with an edge made twice.
  std::size_t remove_edge(Label from, Label to, const std::string& tag);
  /// An edge: its two ends' labels and its tag's id.
  struct Edge {
    Label from = 0;
    std::uint32_t tag = 0;
    Label to = 0;
  };
  /// What an entry on a way may be: any; one of `names`; with `within`, also what lies in one of them; with `but`, any but those.
  struct Stop {
    bool any = true;
    bool but = false;
    bool within = false;
    std::vector<Label> names;
  };
  /// Edges a way may go along: out of the entry it is at, into it, or either, with any tag, one of `tags`, or any but those.
  struct Arrow {
    enum class Along { Out, In, Either };
    Along along = Along::Out;
    bool any = true;
    bool but = false;
    std::vector<std::string> tags;
  };
  /// A part of a pattern: edges that fit one of `arrows`, `least` to `most` of them one after another, each to an entry `each`,
  /// then an entry `to`.
  struct Stretch {
    std::vector<Arrow> arrows;
    std::size_t least = 1;
    std::size_t most = 1;  ///< kNoEnd: as many as it takes
    Stop to;
    Stop each = {};
  };
  static constexpr std::size_t kNoEnd = std::numeric_limits<std::size_t>::max();
  /// An edge a way goes along: the edge as it is kept, and whether it is gone along from its `from` to its `to`.
  struct Walked {
    Edge edge;
    bool forward = true;
  };
  /// Every edge that one of `arrows` fits, as it is gone along: those of the entries `from` names, in the order named, each
  /// one's in the order they were made; where `from` names none, or means what lies in them too, by the entries, in the order
  /// these were put in.
  std::vector<Walked> every(const Stop& from, const std::vector<Arrow>& arrows, const Stop& to, std::size_t limit = kNoEnd);
  /// The ways through the edges that fit a pattern: from an entry of `from` (which names some) along `pattern`, a stretch after
  /// the other. One way, of one edge or more, for each entry the pattern ends at: one with the fewest edges; the ways with the
  /// fewest edges first, at most `limit`. A way may pass an entry twice, but never goes straight back along the edge it has come
  /// by. Of ways with as many edges, the first found: from the entries in the order given, by the arrows in the order given, along
  /// each entry's edges in the order they were made. With `last`, of each way its last edge alone.
  std::vector<std::vector<Walked>> ways(const Stop& from, const std::vector<Stretch>& pattern, std::size_t limit, bool last = false);
  /// The number of edges.
  std::size_t edge_count() const noexcept { return edge_count_; }
  /// The name of a tag by its id.
  std::string_view tag_name(std::uint32_t tag) const { return tag_names_.name_at(tag); }

  // --- persistence (synaptic/space_file.hpp) ----------------------------------------
  /// Writes the index's records: all of them when `full` (or when its nodes were renumbered
  /// since the last save), otherwise only what changed since the last save - the new
  /// entries, the lists, flags, tags and radii that changed, the tags first used - and the
  /// state. Marks the index saved. Returns false (with the writer's reason) on an I/O error;
  /// the next save then writes everything.
  bool save_records(spacefile::Writer& out, bool full);
  /// True when the next save_records(out, false) would have to write everything.
  bool needs_full_save() const noexcept { return renumbered_; }
  /// Reads one record into an index being loaded (an empty one). Throws on a record that
  /// does not fit (an id out of order, a wrong length, a value out of range).
  void load_record(std::uint8_t type, spacefile::In& in);
  /// Ends a load: checks the structure (check_invariants) and the counters, and marks the
  /// index saved. Throws std::runtime_error with the reason if they do not hold.
  void finish_load();
  /// What the index holds in memory, in bytes (vectors, lists, tags and maps as allocated;
  /// the allocator's own overhead is not counted).
  std::uint64_t memory_bytes() const;
  /// A digest of the live labels that does not depend on their order: the sum of
  /// Rng::mix(label, 0). A load checks the directory of names against it.
  std::uint64_t label_digest() const;

  // --- a part of an index: a thing and all that lies in it ----------------------------------
  /// The labels of a part's entries, the one all others lie in first, then in the order they were put in; and those of the things
  /// outside that links from them lead to. Throws std::invalid_argument when the thing lies in another itself.
  struct PartLabels {
    std::vector<Label> all;
    std::vector<Label> outside;
  };
  PartLabels part_of(Label top) const;
  /// The PART record of these entries (space_file.hpp), by their names. A link into the part from outside is not in it.
  void save_part(const PartLabels& labels, const std::vector<std::string_view>& names, const std::vector<std::string_view>& outside,
                 spacefile::Out& out) const;
  /// Adds a part to what the index holds: its entries get the labels from `first` on. An entry is opened when it is
  /// asked for, with those near it; until then it stays as it was saved. Throws, and changes nothing, when something is where it lay.
  void load_part(std::shared_ptr<const spacefile::Part> part, Label first, const std::vector<Label>& outside);
  /// Takes out all but its loaded parts, which stay as they are with the links made among their entries. False, and nothing is
  /// changed, unless they are `n`, came first, and are as they came: an index made anew is then to load them again.
  bool keep_parts(std::size_t n);
  /// The label of the entry that came last, of those it holds and of those removed since.
  Label last_label() const { return labels_.back(); }

  // --- introspection -----------------------------------------------------------
  bool contains(Label label) const;
  /// Copies the entry's point (unit length) into out; false if the label is unknown.
  bool point_of(Label label, Vec& out) const;
  /// The entry's links, to live entries only, in their stored order.
  std::vector<Label> neighbors(Label label) const;
  std::size_t size() const noexcept { return live_; }
  std::size_t tombstones() const noexcept { return tombstones_; }
  GraphStats graph_stats() const;
  /// Structural self-check (degree caps, valid ids, no self loops or
  /// duplicates, spheres that hold what lies in them). Returns false and fills `why` on failure.
  bool check_invariants(std::string* why = nullptr) const;

  // --- memory -------------------------------------------------------------------------
  /// With a memory limit: the spans not used since the last trim are written out and let go,
  /// the least lately used first, until those in memory fit the limit. Call it where no
  /// pointer into the index's storage is held: between calls, as the engine does after each
  /// message; the index calls it itself inside its own long runs (batches, loads, saves).
  void trim();
  /// The limit (0: none); setting it trims.
  void set_memory(std::size_t bytes);
  std::size_t memory_limit() const noexcept { return params_.memory; }
  /// How many spans there are, how many are in memory, and how many times a span was written
  /// out and read back.
  struct SpanStats {
    std::size_t spans = 0;
    std::size_t in_memory = 0;
    std::uint64_t written = 0;
    std::uint64_t read = 0;
  };
  SpanStats span_stats() const;

 private:
  struct Node;
  struct Cand;
  struct Ahead;
  struct Counters;
  struct OwnWays;
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

  /// Memory that starts on a cache line: a point of 8 coordinates, or a multiple of 8, then
  /// takes whole lines and no more.
  template <class T>
  struct LineAllocator {
    using value_type = T;
    LineAllocator() = default;
    template <class U>
    LineAllocator(const LineAllocator<U>&) noexcept {}
    T* allocate(std::size_t n) { return static_cast<T*>(::operator new(n * sizeof(T), std::align_val_t{64})); }
    void deallocate(T* p, std::size_t) noexcept { ::operator delete(p, std::align_val_t{64}); }
    friend bool operator==(const LineAllocator&, const LineAllocator&) noexcept { return true; }
    friend bool operator!=(const LineAllocator&, const LineAllocator&) noexcept { return false; }
  };

  // --- storage: what each node holds, in spans of kSpan node ids (see Span) ---
  // The accessors are defined in geometry.cpp, the one file that uses them. A pointer or a
  // reference they give stays good until the next trim(), which runs only where none is held.
  struct Span;
  struct Slot;
  static constexpr std::uint32_t kSpanBits = 8;
  static constexpr std::uint32_t kSpan = 1u << kSpanBits;
  /// The span of node `id`, brought in when it is out; `write`: it will change (it is kept
  /// until it is written out, before it may go).
  Span& span_of(std::uint32_t id, bool write) const;
  /// The bytes a span holds in memory.
  static std::size_t span_bytes(const Span& s);
  /// A span written out, read back into its slot (the copy another thread put there first wins).
  Span* bring_in(Slot& slot) const;
  void write_out(Slot& slot, const Span& span);
  std::vector<std::uint8_t> encode_span(const Span& span) const;
  std::unique_ptr<Span> decode_span(const std::vector<std::uint8_t>& bytes) const;
  /// A part that was added: its entries are the nodes from `base` on.
  struct Added;
  /// The entries of a part from number `from` on that belong in one span, into it.
  void open_entries(const Added& added, std::uint32_t from, Span& span) const;
  /// Where the engine puts points that are said to lie in one sphere, by their names alone: dim_ numbers of `out` for each.
  void place_by_names(const std::vector<std::string_view>& names, const double* centre, double radius, double* out) const;
  /// trim(), within the index's own runs: only when the spans in memory may have outgrown the
  /// limit since the last one.
  void trim_now();
  std::size_t clock_ = 0;               ///< the clock's hand: where in resident_ trim looks next
  // The slots whose spans are in memory, as trim knows them, and those that came into memory
  // since (a stack any thread pushes onto by compare-exchange; trim takes it whole), so that a
  // trim costs what is in memory, not the whole index.
  std::vector<std::uint32_t> resident_;
  struct Arrival {
    std::uint32_t slot;
    Arrival* next;
  };
  mutable std::atomic<Arrival*> arrivals_{nullptr};
  void arrived(std::uint32_t slot) const;
  void take_arrivals();
  int spill_ = -1;                      ///< the file spans are written to (-1: none yet)
  std::uint64_t spill_end_ = 0;         ///< its length
  std::uint64_t written_ = 0;           ///< spans written out
  mutable std::atomic<std::uint64_t> read_{0};  ///< spans read back
  std::size_t since_trim_ = 0;          ///< nodes added or changed since the last trim (trim_now)
  inline const double* row(std::uint32_t id) const;
  inline double* row(std::uint32_t id);
  inline bool dead(std::uint32_t id) const;
  inline void set_dead(std::uint32_t id, bool dead);
  inline double omega_of(std::uint32_t id) const;
  inline void set_omega(std::uint32_t id, double omega);
  inline const Node& node(std::uint32_t id) const;
  inline Node& node_w(std::uint32_t id);
  inline std::uint8_t grade_byte(std::uint32_t id) const;
  inline void set_grade(std::uint32_t id, std::uint8_t grade);
  inline const std::uint32_t* block0(std::uint32_t id) const;
  inline std::uint32_t* block0_w(std::uint32_t id);
  /// The links of `id`: *count ids from the pointer.
  inline const std::uint32_t* links(std::uint32_t id, std::size_t* count) const;
  std::vector<std::uint32_t> links_of(std::uint32_t id) const;
  void set_links(std::uint32_t id, const std::uint32_t* ids, std::size_t count);
  /// Keeps the first `kept` node ids, each as it is, and drops the rest.
  void shrink_to(std::uint32_t kept);
  /// Appends a node and its storage (no links yet); returns its id.
  std::uint32_t add_node(Label label, const Vec& unit, double omega);
  /// Omega at the node's point.
  double omega_at(std::uint32_t id) const;
  // --- distances ---
  /// The routing distances from q (with Omega(q) = omega_q) to the points rows[j], whose Omega
  /// are omegas[j], j < count, into out: the built-in metrics run their batch of kernels on
  /// the rows themselves; any other metric is handed copies of the points. A distance that is
  /// surely at least `limit` may come out as +infinity instead (the built-in metrics then skip
  /// its exact value); every distance under the limit is exact.
  void route_rows(const double* q, double omega_q, const double* const* rows, const double* omegas, std::size_t count,
                  double* out, double limit = std::numeric_limits<double>::infinity()) const;
  /// The routing distances from q to the nodes ids[0 .. count), into out: one batch (with
  /// route_rows' `limit`).
  void dist_batch(const double* q, double omega_q, const std::uint32_t* ids, std::size_t count, double* out,
                  Counters& c, double limit = std::numeric_limits<double>::infinity()) const;
  /// The beam search along the links: the ef nearest live nodes found from `entries`, ascending,
  /// into out (which may be `entries` itself).
  void search_layer(const double* q, double omega_q, const std::vector<Cand>& entries, std::size_t ef, Counters& c,
                    std::uint32_t exclude, std::vector<Cand>& out, const OwnWays* own = nullptr) const;
  std::vector<std::uint32_t> select(std::uint32_t self, const double* q, double omega_q,
                                    const std::vector<Cand>& candidates) const;
  /// Writes `selected` as the list of id, and links each of them back to id.
  void link(std::uint32_t id, const std::vector<std::uint32_t>& selected);
  /// The link back from `other` to `id`: appended while other's list has room, else
  /// that list chosen again with id. Writes only other's list and marks nothing for the next
  /// save; false when id was in the list already.
  bool link_back(std::uint32_t other, std::uint32_t id);
  /// Links a node to its nearest, found from where its channel's router leads.
  void connect(std::uint32_t id);
  /// The list of id chosen again (the rules of select) from itself and `extra`;
  /// choose_again writes only that list and marks nothing for the next save.
  void reselect(std::uint32_t id, const std::uint32_t* extra, std::size_t extra_count);
  void choose_again(std::uint32_t id, const std::uint32_t* extra, std::size_t extra_count);
  // --- positions in short ---
  // A quarter of a position's memory, by which a search along the links compares; what it has found it then measures as it lies.
  /// By node, kSpan of them together: made when the node is put in a router, as no link leads to one before that.
  std::vector<std::unique_ptr<std::int16_t[]>> shorts_;
  bool shorts_whole_ = true;  ///< there was no time without them (a memory limit)
  std::size_t short_dim() const { return (dim_ + math::kShortStep - 1) / math::kShortStep * math::kShortStep; }
  const std::int16_t* short_row(std::uint32_t id) const { return &shorts_[id >> kSpanBits][(id & (kSpan - 1)) * short_dim()]; }
  void shorten(std::uint32_t id);
  /// Whether nearer by them is nearer: by a metric of the index's own, on the CPU, where the space is stretched everywhere alike.
  bool by_shorts(std::size_t ch) const;
  /// search_layer by them. False, and `out` is to be searched on from as they lie, when what it found lies too close for them.
  bool search_short(const double* q, double omega_q, const std::vector<Cand>& entries, std::size_t ef, Counters& c, std::vector<Cand>& out,
                    const OwnWays* own) const;
  // --- the routers (src/router.hpp) ---
  static constexpr std::size_t kFirst = 128;        ///< distances on the way down to where the links go on
  static constexpr std::size_t kSeeds = 16;         ///< entries a new one's neighbours are looked for from
  static constexpr std::size_t kThrough = 1500;     ///< distances after which the spheres alone are no shorter way than the links
  static constexpr std::size_t kEachWanted = 32;    ///< or so many for each entry asked for
  /// A router for each channel, as entry_ had an entry point: made with the links, and kept as entries come and go.
  std::vector<std::unique_ptr<Router>> routers_;
  std::vector<std::uint32_t> lies_in_;  ///< by node: the narrowest sphere of its channel's router (kNone: it is in none yet)
  /// All of a channel that is linked, but for `but` (sorted), put into a router made anew.
  std::unique_ptr<Router> new_router() const;
  Steps arrange(int ch, const std::vector<std::uint32_t>& but);
  /// One more entry of its channel, or one less.
  void route(std::uint32_t id);
  void unroute(std::uint32_t id);
  /// Whether a search of this channel, or of what has a tag there, is worth taking to its end by the spheres alone: asked of some
  /// of its entries.
  void judge(int ch, std::uint32_t tag = kNone);
  /// The most distances such a search is to take.
  std::size_t most_through(std::uint32_t tag) const;
  void judge_all();
  /// The spheres of a channel know the tags that many have.
  void know_tags(int ch);
  bool spheres_read_ = false;  ///< of a file being loaded: nothing that changes what lies where came after its spheres
  /// The spheres know a tag that many have come to have.
  void route_tag(std::uint32_t tag);
  /// What many entries of a channel with one tag have for themselves where the spheres of all do not do: their own spheres and links.
  /// Made when as many searches have asked for the tag as it takes to pay for, so that what is never asked for costs nothing.
  struct OwnWaysGone {
    void operator()(OwnWays* own) const noexcept;
  };
  std::unordered_map<std::uint64_t, std::unique_ptr<OwnWays, OwnWaysGone>> own_ways_;  ///< by channel and tag
  static std::uint64_t own_key(std::size_t ch, std::uint32_t tag) { return std::uint64_t{ch} << 32 | tag; }
  /// Those of a tag in a channel, when they are there; `alone`: and made when it is time.
  const OwnWays* own_ways(std::size_t ch, std::uint32_t tag, bool alone) const;
  void make_own_ways(std::size_t ch, std::uint32_t tag, OwnWays& own);
  /// The entry came to the tag or to its place, or goes from it.
  void own_came(std::uint32_t id, std::uint32_t tag);
  void own_gone(std::uint32_t id, std::uint32_t tag);
  void drop_own_ways(const std::function<bool(std::size_t ch, std::uint32_t tag)>& which, bool for_good);
  /// The nearest by what those with one tag have for themselves, and of the few that came since, compared one by one.
  void search_own(const double* q, double omega_q, std::size_t k, std::size_t width, double within, const OwnWays& own, bool shorts, Counters& c, Counters& by_spheres,
                  bool* all, std::vector<Cand>& out) const;
  /// Down the spheres of a channel, the nearest first, to the k nearest entries (with a tag only those that have it, which the
  /// router knows), ascending, into out. True when no sphere left can hold anything nearer, or within `within`; false when `most`
  /// distances were measured before that, and k were found or `wander` is not.
  /// `unsure`: the links may be the shorter way, and it is to stop, after kFirst distances or later, when more is left than `most`.
  bool through_spheres(const double* q, double omega_q, const Router& router, std::size_t k, double within, std::uint32_t tag, std::size_t most,
                       Counters& c, std::vector<Cand>& out, bool unsure = false) const;
  /// Whether searches by this router are to go to their end by the spheres alone: asked of some of its entries.
  bool judge_router(const Router& router) const;
  /// d_EC is at least this much of d_E, from a point whose Omega is omega_q (0: nothing is known of the metric).
  double least_stretch(double omega_q) const;
  /// Points the built-in routing metrics at their manifold (route_), after the metric changed.
  void refresh_route() noexcept;
  /// The search state of the calling thread (visit marks, heaps and the batch buffers), sized for
  /// this index: searches write nothing of the index, so threads can search it together.
  struct Scratch;
  static Scratch& scratch();
  void search_layer_tagged(const double* q, double omega_q, const std::vector<Cand>& entries, std::size_t ef, Counters& c,
                           std::uint32_t tag, std::vector<Cand>& out) const;
  bool has_tag(std::uint32_t id, std::uint32_t tag) const noexcept;
  std::uint32_t tag_id(const std::string& tag) const noexcept;
  std::uint32_t id_of(Label label) const;    ///< the live node of a label, else kNone
  void know_labels();                        ///< makes ids_ again, with room for as many more
  std::uint32_t node_of(Label label) const;  ///< throws std::invalid_argument when unknown
  double clamp_radius(double radius) const;
  /// d_E from the point `from` to each node of ids, into out (batches of kernels).
  void geodesic_batch(const double* from, const std::vector<std::uint32_t>& ids, std::vector<double>& out) const;
  /// Runs body(i) for i in [0, n) on up to `threads` threads: those of the pool given (set_loops), else
  /// detached helpers that claim runs of items by fetch-add; the caller works too and spins until
  /// the helpers are out.
  void parallel_for(std::size_t n, unsigned threads, const std::function<void(std::size_t)>& body) const;
  // --- entries that wait for their links ---
  // A new entry waits, and whatever goes along the links, changes them or saves them has those that wait linked first (settle):
  // many together with all others (link_all), a few by a search for each. But once a program has some made at a time (link_some), a
  // search does not wait for the rest: until all are there it compares its point with every entry (scan).
  // The entries of a loaded part are linked among themselves alone. A search looks into a part when something in there may be nearer
  // than what it has found, and the first times it does it compares its point with all of them, as linking them takes longer.
  static constexpr std::size_t kWorthAll = 128;  ///< one waiting for each so many entries, and all are linked together
  static constexpr std::size_t kFirstLooks = 256;
  enum LinksState : int { kLinked, kWaiting, kSome };
  /// The links being made, as far as they are (steps.hpp): what is left of link_those.
  struct Making;
  struct MakingGone {
    void operator()(Making* making) const noexcept;
  };
  /// How far the links of the entries that are linked with one another are: of those of one part, or of all that are of none.
  struct Links {
    std::atomic<int> state{kLinked};
    std::atomic<std::size_t> looks{0};  ///< searches that looked into the part before it was linked
    std::unique_ptr<Making, MakingGone> making;
  };
  /// A loaded part: its entries from the first to past the last; where they lie, all as near to its first entry as `reach`; and the
  /// tags their edges have: a part none of whose edges has the tag asked for is not looked through for it, and its entries stay
  /// closed.
  struct LoadedPart {
    std::uint32_t first = 0;
    std::uint32_t past = 0;
    Vec centre;
    double reach = 0.0;
    std::vector<std::uint8_t> has;
    bool known = false;  ///< its edges are among tag_edges_
    Links links;
    bool holds(std::uint32_t id) const { return id >= first && id < past; }
  };
  std::deque<LoadedPart> parts_;
  Links own_links_;                          ///< of the entries of no part
  mutable std::atomic<bool> linking_{false};  ///< a thread makes links
  /// Which entries are linked with one another: 0 those of no part, else those of parts_[group - 1].
  std::size_t group_of(std::uint32_t id) const {
    std::size_t at = 0;
    while (at < parts_.size() && !parts_[at].holds(id)) ++at;
    return at < parts_.size() ? at + 1 : 0;
  }
  Links& links_of_group(std::size_t group) const {
    auto& self = const_cast<EcHnsw&>(*this);  // the links are the index's own affair: what it answers is the same before and after
    return group == 0 ? self.own_links_ : self.parts_[group - 1].links;
  }
  /// An entry of a part lies somewhere else now.
  void moved_in_part(std::uint32_t id);
  /// Past the entries of the last part loaded.
  std::uint32_t past_parts() const noexcept { return parts_.empty() ? 0 : parts_.back().past; }
  std::size_t part_tags_ = 0;  ///< the tags there were when the last part had been loaded
  bool part_changed_ = false;  ///< an entry of a part is no longer all that it came as, but for its links to other entries (keep_parts)
  /// No distance from q (whose Omega is omega_q) to anything of a part is less.
  double least_to(const LoadedPart& part, const Vec& q, double omega_q) const;
  /// The parts as if their entries had been put in one by one: before the ids change, and before all is saved.
  void dissolve_parts();
  std::vector<std::uint32_t> waiting_;  ///< those of no part, by node id, in the order they came
  unsigned waiting_threads_ = 1;        ///< they are linked on so many, as the last batch gave them
  /// Entries follow, to be linked on so many threads: whether they wait.
  bool expect(unsigned threads);
  bool waits(std::uint32_t id) const;
  /// The entry waits no more, as it is about to go: whether it did.
  bool wait_no_more(std::uint32_t id);
  /// Has those of a group that wait linked. Threads that ask at once do it once: the others spin until it is done.
  void settle(std::size_t group) const {
    if (links_of_group(group).state.load(std::memory_order_acquire) != kLinked) link_waiting(group);
  }
  void settle() const {
    for (std::size_t group = 0; group <= parts_.size(); ++group) settle(group);
  }
  void link_waiting(std::size_t group) const;
  /// Goes on making a group's links on so many threads while more() says so: whether all are made.
  bool make_links(std::size_t group, unsigned threads, const std::function<bool()>& more);
  Steps link_those(std::vector<std::uint32_t> ids);
  Steps link_part(std::size_t group);
  Steps link_channel(int ch);          ///< all entries of a channel together
  /// The links of these entries among themselves, as link_all gives them.
  Steps link_among(const std::vector<std::uint32_t>& on, std::uint64_t seed, std::vector<std::uint32_t>& lists, std::vector<std::uint32_t>& counts);
  /// Before a search: whether it is to go along the links of a group, which are there then, or to compare its point with every entry.
  /// Of searches that run at once (not `alone`) none makes links, so that all of them look the same way.
  bool along_links(std::size_t group, bool alone) const {
    Links& its = links_of_group(group);
    const int state = its.state.load(std::memory_order_acquire);
    if (state == kLinked) return true;
    if (state == kSome) return false;
    if (group > 0 && (its.looks.fetch_add(1, std::memory_order_relaxed) < kFirstLooks || !alone)) return false;
    settle(group);
    return true;
  }
  /// The same for a tag that few enough have to compare them all: links are made for it once that took longer than making them does.
  bool may_link(std::size_t group, std::uint32_t tag, bool alone) const {
    constexpr std::size_t kLinkingOne = 512;  // linking an entry takes as long as comparing so many
    Links& its = links_of_group(group);
    if (its.state.load(std::memory_order_acquire) == kLinked) return true;
    const std::size_t looks = its.looks.fetch_add(1, std::memory_order_relaxed);
    return looks >= kLinkingOne * live_ / tag_members_[tag].size() && along_links(group, alone);
  }
  /// nearest(), with those of `without` left out; `things`: of points and spheres alone; `alone`: no other search runs.
  std::vector<Hit> nearest(const Vec& q, const Wanted& wanted, SearchStats* stats, const std::unordered_set<Label>& without, bool things,
                           bool alone) const;
  /// The same with every entry that fits compared: of one group, or of kEvery.
  static constexpr std::size_t kEvery = static_cast<std::size_t>(-1);
  std::vector<Hit> scan(const Vec& q, const Wanted& wanted, SearchStats* stats, const std::unordered_set<Label>& without, bool things,
                        std::size_t group) const;
  /// And along the links of one group, behind the hits found already.
  bool search_group(const Vec& q, const Wanted& wanted, SearchStats* stats, const std::unordered_set<Label>& without, bool things,
                    std::size_t group, std::uint32_t tag, bool whole, bool alone, std::vector<Hit>& found) const;
  /// The k nearest of one grade: by the spheres, *all when they say that nothing else is nearer (or within `within`); else along the
  /// links from there, a beam `width` wide, which with a tag only the entries that carry it fill (else kNone). `whole`: without that.
  std::vector<Hit> search_in(const Vec& q, std::size_t ch, std::size_t k, std::size_t width, double within, std::uint32_t tag, bool whole,
                             bool alone, SearchStats* stats, bool* all) const;
  // The parts of a batch (put): what is there already; a new entry that goes where there is room; new ones from `first` on that
  // lie where the program says, and such as are fitted, which go in together. The latter two give the first after them.
  void put_again(const Thing& thing);
  void put_new(const Thing& thing);
  std::size_t put_where(const std::vector<Thing>& things, std::size_t first, unsigned threads);
  std::size_t put_fitting(const std::vector<Thing>& things, std::size_t first, unsigned threads);
  /// Links every live node that points at a tombstone past it, then takes the tombstones' links away: the first half of compact.
  void repair();
  /// What check_invariants asks, of the entries and their links, and of the spheres they lie in.
  bool check_graph(std::string* why) const;
  bool check_spheres(std::string* why) const;
  void connect_new(std::uint32_t id);  ///< one entry, by a search for its neighbours
  /// insert_batch, with what holds each new point (the smallest spheres, sorted) when that is known: null, it is searched for.
  std::size_t insert_batch(const std::vector<Label>& labels, const std::vector<Vec>& vs,
                           const std::vector<std::vector<std::uint32_t>>* held_by, unsigned threads);
  // What changed since the last save, for the next incremental save.
  enum Dirty : std::uint8_t { kDirtyLinks = 1, kDirtyMeta = 2, kDirtyNode = 4, kDirtyMeets = 8 };
  void touch(std::uint32_t id, std::uint8_t what);

  Space space_;
  HnswParams params_;
  PruneParams prune_;
  std::shared_ptr<const IDistanceMetric> metric_;
  KernelPool* loops_ = nullptr;      ///< whose threads the batches run on (set_loops)
  const Manifold* route_ = nullptr;  ///< the manifold of a built-in routing metric, else null
  bool route_conformal_ = false;     ///< route_ is that of d_EC (else d_E)
  std::size_t dim_ = 0;
  std::size_t stride0_ = 0;  ///< words of a node's links: the count, then M_max0 ids
  std::uint32_t count_ = 0;  ///< node ids given out: 0 .. count_ - 1
  /// The spans, one slot each (a slot stays where it is; its span may be out of memory).
  mutable std::vector<std::unique_ptr<Slot>> slots_;
  std::vector<Label> labels_;  ///< by node id: they stay in memory when a span goes
  SlotTable ids_;              ///< the node ids by their labels, the removed ones too
  // The router channels: channel g holds the entries of grade g, and channel 0 none; the entries of a loaded part have as many of
  // their own, behind those. Each has its router and its count of live entries.
  static constexpr std::size_t kChannels = 5;
  std::vector<std::size_t> clive_ = std::vector<std::size_t>(kChannels);
  std::size_t live_ = 0;
  std::size_t tombstones_ = 0;
  // Tags: the names in the order of first use; each node holds the ids of its own, sorted.
  NameTable tag_names_;
  /// The id of a tag, given one when it is new.
  std::uint32_t intern_tag(const std::string& tag);
  /// An edge as one end keeps it: the other end and the tag.
  struct EdgeRef {
    std::uint32_t other = 0;
    std::uint32_t tag = 0;
  };
  std::size_t edge_count_ = 0;
  /// The edges of each tag, by its id: the channel `every` and `ways` go along when they are given a tag. Made the first time it is
  /// asked for one and kept from then on; made again after the entries' ids have changed (compact, load).
  struct EdgeEnds {
    std::uint32_t from = 0;
    std::uint32_t to = 0;
    bool operator==(const EdgeEnds&) const = default;
  };
  std::vector<std::vector<EdgeEnds>> tag_edges_;
  bool tag_edges_known_ = false;
  void know_tag_edges(const std::vector<std::string>& asked);
  void forget_tag_edges();
  /// An edge made or removed, in the list of its tag, when the lists are known.
  void note_tag_edge(std::uint32_t from, std::uint32_t to, std::uint32_t tag, bool removed);
  /// An edge made or removed since the last save, in order: what the next save appends.
  struct EdgeOp {
    std::uint32_t from = 0;
    std::uint32_t to = 0;
    std::uint32_t tag = 0;
    bool removed = false;
  };
  std::vector<EdgeOp> edge_journal_;
  // With a memory limit, a log of edges longer than an eighth of it is let go: the next save
  // then writes every edge, after a mark that clears those the file holds.
  bool edges_whole_ = false;
  void journal_edge(const EdgeOp& op);
  /// Whether the edge `op` would add is there.
  bool has_edge(const EdgeOp& op) const;
  /// Adds or removes one edge between node ids (removing: every such edge; how many).
  std::size_t apply_edge(const EdgeOp& op);
  /// The edges of a node that goes, removed (and written down for the next save).
  void drop_edges(std::uint32_t id);
  std::vector<ShortList<std::uint32_t>> tag_members_;  ///< by tag id: the nodes with the tag
  void rebuild_tag_members();
  std::vector<std::uint32_t> circle_ids_;  ///< the circles, in the order made (some may be removed)
  // --- channels by grade: what each node is and what it meets ---
  struct MeetRef {
    std::uint32_t id = 0;
    Meet how = Meet::Inside;
    Grade grade = Grade::None;  ///< the grade of `id`; None: not known here (link_grade asks)
  };
  /// A pair or a circle: the points it was made from and its geometry. A pair keeps no
  /// coordinates of its own while its points are where they were when it was made: it reads
  /// their rows. Before one of them moves or goes it keeps a copy of both ends, so that it
  /// stays where it was made. A circle keeps the geometry of its plane.
  struct Shape {
    std::uint32_t through[3] = {kNone, kNone, kNone};  ///< the points (a pair: 2, a circle: 3)
    std::uint32_t points = 0;  ///< how many of `through` there are
    double radius = 0.0;       ///< geodesic: half the pair's arc, the circle's radius
    /// A pair: nothing, or its two ends (dim numbers each) once a point moved or went. A
    /// circle: an orthonormal basis u, v of its plane's directions, then the point of its
    /// plane nearest the origin (0 for a line), dim numbers each.
    Vec geo;
    const std::uint32_t* begin() const noexcept { return through; }
    const std::uint32_t* end() const noexcept { return through + points; }
  };
  /// Node ids with O(1) add, erase and membership (the place of each in `ids`).
  struct IdSet {
    std::vector<std::uint32_t> ids;
    std::vector<std::uint32_t> at;
    bool has(std::uint32_t id) const noexcept { return id < at.size() && at[id] != kNone; }
    void add(std::uint32_t id);
    void erase(std::uint32_t id);
    void clear() noexcept {
      ids.clear();
      at.clear();
    }
  };
  std::unordered_map<std::uint32_t, Shape> shapes_;  ///< the pairs and the circles
  IdSet roots_;  ///< live spheres that no sphere holds
  IdSet free_;   ///< live points, pairs and circles that no sphere holds
  inline int channel_of(std::uint32_t id) const;
  inline Grade grade_at(std::uint32_t id) const;
  /// The grade of what a link leads to, without a look at the entry when the link carries it.
  inline Grade link_grade(const MeetRef& link) const;
  inline const ShortList<MeetRef>& meet_list(std::uint32_t id) const;
  inline ShortList<MeetRef>& meet_list_w(std::uint32_t id);
  inline const ShortList<EdgeRef>& out_list(std::uint32_t id) const;
  inline const ShortList<EdgeRef>& in_list(std::uint32_t id) const;
  inline ShortList<EdgeRef>& out_list_w(std::uint32_t id);
  inline ShortList<EdgeRef>& in_list_w(std::uint32_t id);
  /// The node of a new entry of a channel (no links yet).
  std::uint32_t add_graded(Label label, const Vec& unit, Grade grade);
  /// Links a new node in its channel and records it as live (insert's second half).
  void link_new(std::uint32_t id, bool wait);
  /// Whether the closed ball of the sphere s holds the node x; *on: x is a point on its boundary.
  bool ball_holds(std::uint32_t s, std::uint32_t x, bool* on) const;
  /// Whether the closed ball about `centre` of radius r holds the node x (ball_holds for a
  /// sphere s, `older` whether s is older than x: of two equal balls the older holds the newer).
  bool holds_at(const double* centre, double r, std::uint32_t x, bool older, bool* on) const;
  /// Whether the sphere s holds the closed ball about c of radius r (a ball not yet put in).
  bool holds_ball(std::uint32_t s, const double* c, double r) const;
  /// What the walk that found a ball to fit learnt, so that putting it in asks nothing again:
  /// the smallest spheres that hold it (holders_of), and the spheres it meets that are not
  /// among them, with how far away their centres are.
  struct Fit {
    std::vector<std::uint32_t> holders;
    std::vector<Cand> met;
  };
  /// Whether the ball about c of radius r fits (fit_sphere): it lies in `first`, every smallest
  /// sphere that holds it is in `allowed` (sorted), and it holds no entry. What it learnt in
  /// *fit, when it fits. With no `first` (kNone) it is to lie in no sphere.
  /// Not `apart`: a point may go on the spot of another.
  bool ball_fits(const Vec& c, double r, std::uint32_t first, const std::vector<std::uint32_t>& allowed, Fit* fit, bool apart = true) const;
  /// The point deepest inside the spheres `in`, from `start`: where the least of r_s - d(x, c_s)
  /// is greatest, that least in *depth (0 or less: they have no lens).
  Vec deepest_point(const std::vector<std::uint32_t>& in, const Vec& start, double* depth) const;
  /// Where a ball of radius r0 (0: a point) fits, and which of the spheres it was to lie in hold it there, by label (none:
  /// it fits nowhere).
  struct Place {
    bool found = false;
    Vec at;
    double radius = 0.0;
    std::vector<Label> lies;
    Fit fit;
  };
  /// An entry taken out, to be put back elsewhere or as a sphere.
  struct Kept {
    Label label = 0;
    Grade grade = Grade::None;
    Vec at;
    double radius = 0.0;
    std::vector<Label> holders;
    std::vector<std::string> tags;
    std::vector<Edge> edges;
  };
  Kept take_out(std::uint32_t x);
  void put_back(const Kept& k);         ///< without its edges, as their other ends may be out too
  void put_edges(const Kept& k);
  /// Whether no sphere holds x where it is (it may be said to lie in one).
  bool at_top(std::uint32_t x) const;
  /// x lies in the sphere h because it was said.
  void say_inside(std::uint32_t x, std::uint32_t h);
  /// The links of a new entry to what it meets, and to those of `holders` that do not hold it where it is.
  void meet_holders(std::uint32_t x, const std::vector<Label>& holders);
  /// How wide a sphere about c in `holders` may be: it holds nothing and leaves what lies beside it as much room. 0: next
  /// to none, as something lies there or what holds it is as small.
  double room(const Vec& c, const std::vector<Label>& holders) const;
  /// The spheres and every one above them, sorted.
  std::vector<std::uint32_t> and_above(std::vector<std::uint32_t> spheres) const;
  /// The point becomes a sphere where it is.
  void widen(Label label);
  /// The entry that is out gets the radius there is room for where it is to go, or right beside it.
  void widen_near(Kept& k) const;
  /// Where the point `label` goes in `holders` (put).
  Vec place_for(Label label, const Vec& about, const std::vector<Label>& holders) const;
  /// The entry goes into `holders` as well, with what lies in it, there the way `about` lies; with `there` it goes exactly to
  /// `about`, out of what held it.
  void move_in(Label label, const std::vector<Label>& holders, const Vec& about, bool there = false);
  /// insert_sphere of a ball that was found to fit: nothing is asked again.
  void insert_sphere(Label label, const Vec& centre, double radius, const std::vector<std::string>& tags, const Fit* fit);
  /// The spheres of `within` a new entry is fitted in, each once; throws as fit_sphere does.
  std::vector<std::uint32_t> fit_within(Label label, const Vec& centre, const std::vector<Label>& within) const;
  /// fit_sphere's search for a place, which changes nothing.
  Place find_place(std::uint64_t seed, const Vec& centre, double r0, const std::vector<std::uint32_t>& in, bool apart = true) const;
  /// A ball that fits (ball_fits) in the lens of the spheres `in`: about the point deepest
  /// inside them, then about it in directions of the tangent space drawn from `seed` and along
  /// each axis, nearer and smaller in turn; what is known of it in *fit. False when none fits.
  bool fit_in(const std::vector<std::uint32_t>& in, const Vec& start, double radius, std::uint32_t first,
              const std::vector<std::uint32_t>& allowed, std::uint64_t seed, Vec* centre, double* r, Fit* fit, bool apart) const;
  /// Whether two spheres cross, their centres d apart: they share more than a point and neither
  /// holds the other.
  bool balls_cross(std::uint32_t s, std::uint32_t t, double d) const;
  /// The points and spheres one step of a walk asks about: how far each is from one centre is
  /// one pass of the fused kernels (measure), on whatever backend the space has. `reach` is as
  /// far as the walk needs to know: what is surely further comes out at +infinity.
  struct Step {
    static constexpr std::size_t kMost = 64;
    std::size_t n = 0;
    std::uint32_t ids[kMost];
    bool point[kMost];
    double radius[kMost];  ///< 0 for a point
    double reach[kMost];
    const double* rows[kMost];
    double d[kMost];
  };
  /// `id`, a point or a sphere, asked about in the step, as far as `reach` more than its own
  /// radius (a sphere that holds the whole space: however far).
  void step_add(Step& step, std::uint32_t id, double reach) const;
  /// The distance of each from `centre`, into step.d.
  void step_measure(Step& step, const double* centre) const;
  /// Whether the point p lies on the circle c.
  bool on_circle(std::uint32_t c, const double* p) const;
  /// The ends of the pair x into a and b: its copies, or the rows of its points (in an
  /// elliptic space the second on the first's side).
  void pair_ends(std::uint32_t x, Vec& a, Vec& b) const;
  /// The pairs made from the point p that read its row keep a copy of their ends: p is about
  /// to move or go.
  void keep_pair_ends(std::uint32_t p);
  /// The shape of a pair (2 points) or a circle (3) through `points` and the centre it is routed
  /// at, or why there is none: an error message, empty when the shape is made.
  std::string make_shape(const std::vector<Label>& points, Shape* shape, Vec* centre) const;
  /// Inserts the pair or circle made by make_shape: its top layer.
  void insert_shape(Label label, Shape shape, const Vec& centre, Grade grade, const std::vector<std::string>& tags);
  /// The smallest spheres that hold the node x (x left out): a walk down from the roots.
  std::vector<std::uint32_t> holders_of(std::uint32_t x) const;
  /// a meets b as `how`, and b meets a as its converse; both nodes are marked for the next save.
  void link_meet(std::uint32_t a, std::uint32_t b, Meet how);
  void unlink_meet(std::uint32_t a, std::uint32_t b);
  /// x inside (or on) each sphere of `holders`; x leaves roots_ / free_ when there are any.
  void put_inside(std::uint32_t x, const std::vector<std::uint32_t>& holders);
  /// The spheres x lies directly inside or on.
  std::vector<std::uint32_t> holders_linked(std::uint32_t x) const;
  /// What the new sphere s now holds directly, linked, and the links it makes indirect dropped;
  /// in `met` (when given), the spheres the walk passed through that s does not hold (they
  /// meet s) and how far from s each is, and in `start` the holder it started from (kNone: from
  /// the roots).
  void gather_inside(std::uint32_t s, const std::vector<std::uint32_t>& holders,
                     std::vector<Cand>* met = nullptr, std::uint32_t* start = nullptr);
  /// The spheres the new sphere s crosses, linked: those the walk of gather_inside passed
  /// through (`met`), and those that cross the holder it started from (a sphere that crosses
  /// s and is not inside that holder crosses the holder).
  void cross_new(std::uint32_t s, std::uint32_t start, std::vector<Cand> met);
  /// The spheres of `met` that s crosses, linked.
  void link_crossed(std::uint32_t s, const std::vector<Cand>& met);
  /// Everything the new node x meets, linked (the node is linked in its channel already).
  void meet_new(std::uint32_t x);
  /// What x meets, unlinked: what a sphere held goes to the spheres that held it. With
  /// `keep_ends`, a point keeps ending the pairs and circles made from it.
  void unmeet(std::uint32_t x, bool keep_ends = false);
  /// roots_ and free_ again from the links (after a load or compact).
  void rebuild_roots();
  // Persistence: what changed since the last save (each node's Dirty bits are in its span).
  inline std::uint8_t dirty_bits(std::uint32_t id) const;
  void clear_dirty();  ///< every node's Dirty bits off
  std::vector<std::uint32_t> dirty_list_;  ///< the nodes with bits set, each once
  std::size_t saved_nodes_ = 0;            ///< nodes_.size() at the last save
  std::size_t saved_tags_ = 0;             ///< tag_names_.size() at the last save
  bool renumbered_ = true;                 ///< nothing saved yet, or compact() renumbered
};

}  // namespace synaptic
