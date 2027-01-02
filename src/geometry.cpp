#include "synaptic/geometry.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <map>
#include <numeric>
#include <queue>
#include <stdexcept>
#include <thread>
#include <unordered_set>

#include <fcntl.h>
#include <unistd.h>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

#include "synaptic/interop.hpp"
#include "synaptic/kernel.hpp"
#include "synaptic/math.hpp"
#include "synaptic/space_file.hpp"
#include "link_all.hpp"
#include "router.hpp"

namespace synaptic {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

const char* model_name(Model model) noexcept { return model == Model::Elliptic ? "elliptic" : "spherical"; }

// ---------------------------------------------------------------------------
// kernels
// ---------------------------------------------------------------------------
namespace kernels {

// The sum in the order of synaptic/math.h: eight lanes, then blocks. The eight lanes do not
// depend on each other, so the compiler keeps them in vector registers; the digits are those
// of a `dot` in a program and of every math backend that keeps that order.
double dot(const double* a, const double* b, std::size_t n) noexcept {
  return math::sum(n, [a, b](std::size_t i) { return a[i] * b[i]; }, math::OneThread{});
}
#if defined(SYNAPTIC_SIMD_AVX2) && defined(__AVX2__)
const char* backend_name() noexcept { return "lanes-avx2"; }
#else
const char* backend_name() noexcept { return "lanes"; }
#endif

}  // namespace kernels

// ---------------------------------------------------------------------------
// vector helpers
// ---------------------------------------------------------------------------
double dot(const Vec& a, const Vec& b) noexcept {
  return kernels::dot(a.data(), b.data(), std::min(a.size(), b.size()));
}

double norm(const Vec& a) noexcept { return std::sqrt(kernels::dot(a.data(), a.data(), a.size())); }

double clip(double x, double lo, double hi) noexcept { return x < lo ? lo : (x > hi ? hi : x); }

Vec fallback_unit(std::size_t dim) {
  Vec e(dim, 0.0);
  if (dim > 0) e[0] = 1.0;
  return e;
}

Vec normalize(const Vec& v, bool* used_fallback) {
  const double n = norm(v);
  if (!(n > kNormEpsilon) || !std::isfinite(n)) {
    if (used_fallback != nullptr) *used_fallback = true;
    return fallback_unit(v.size());
  }
  if (used_fallback != nullptr) *used_fallback = false;
  Vec out(v.size());
  const double inv = 1.0 / n;
  for (std::size_t i = 0; i < v.size(); ++i) out[i] = v[i] * inv;
  return out;
}

Vec slerp(const Vec& a, const Vec& b, double t) {
  const double c = clip(dot(a, b), -1.0, 1.0);
  const double theta = std::acos(c);
  const double s = std::sin(theta);
  Vec out(a.size());
  if (s < 1e-9) {
    if (c > 0.0) {
      // Nearly identical points: linear interpolation is exact to rounding.
      for (std::size_t i = 0; i < a.size(); ++i) out[i] = (1.0 - t) * a[i] + t * b[i];
      return normalize(out);
    }
    // Antipodal points: every great circle through a is a geodesic. Choose
    // the one through the coordinate axis least aligned with a.
    std::size_t axis = 0;
    for (std::size_t i = 1; i < a.size(); ++i) {
      if (std::fabs(a[i]) < std::fabs(a[axis])) axis = i;
    }
    Vec p(a.size(), 0.0);
    if (!p.empty()) p[axis] = 1.0;
    const double proj = dot(p, a);
    for (std::size_t i = 0; i < a.size(); ++i) p[i] -= proj * a[i];
    p = normalize(p);
    for (std::size_t i = 0; i < a.size(); ++i) out[i] = std::cos(kPi * t) * a[i] + std::sin(kPi * t) * p[i];
    return normalize(out);
  }
  const double wa = std::sin((1.0 - t) * theta) / s;
  const double wb = std::sin(t * theta) / s;
  for (std::size_t i = 0; i < a.size(); ++i) out[i] = wa * a[i] + wb * b[i];
  return normalize(out);
}

// ---------------------------------------------------------------------------
// Manifold
// ---------------------------------------------------------------------------
double Manifold::radius() const noexcept { return 1.0 / std::sqrt(kappa); }

double Manifold::ip(const Vec& u, const Vec& v) const noexcept {
  const double d = dot(u, v);
  return model == Model::Elliptic ? std::fabs(d) : d;
}

namespace {

/// Above this cosine (an angle under about 2.6 degrees) acos loses half of its digits:
/// acos(1 - 1e-16) is 1.5e-8, not 0. Such angles are taken from the chord instead,
/// 2 asin(|u - s v| / 2), so that a point is at distance 0 from itself and, in an elliptic
/// space, from its antipode.
constexpr double kNearCos = 0.999;

/// Room for a few values on the stack, on the heap past that.
template <class T, std::size_t N = 32>
class Scratch {
 public:
  explicit Scratch(std::size_t n) {
    if (n > N) big_.resize(n);
    data_ = n > N ? big_.data() : small_;
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;
  T* data() noexcept { return data_; }
  T& operator[](std::size_t i) noexcept { return data_[i]; }

 private:
  T small_[N];  // written before it is read
  std::vector<T> big_;
  T* data_ = nullptr;
};

// Each kernel below is offered to the manifold's backend first (math::offer_map, offer_column,
// offer_sum); else the CPU runs the same item in the compiled loops of math.hpp.
template <class F>
void run_map(const math::Backend* backend, const synaptic_math_kernel& k, double* out, F&& f) {
  math::offer_map(backend, k, out, f);
}

template <class F>
void run_column(const math::Backend* backend, const synaptic_math_kernel& k, double* out, F&& f) {
  math::offer_column(backend, k, out, f);
}

template <class F>
double run_sum(const math::Backend* backend, const synaptic_math_kernel& k, F&& f) {
  return math::offer_sum(backend, k, f);
}

constexpr std::uint8_t kIn = SYNAPTIC_MATH_INPUT;
constexpr std::uint8_t kSc = SYNAPTIC_MATH_SCALAR;

/// The chords |u - s rows[r]| for r < count (s = +1 or -1), into out: one SUM_SQRT kernel.
void chords(const math::Backend* backend, const double* u, std::size_t n, const double* const* rows, std::size_t count,
            double s, double* out) {
  static constexpr std::uint8_t code[] = {kIn, 0, kSc, 0, kIn, 1, SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_SUB,
                                          kIn, 0, kSc, 0, kIn, 1, SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_SUB, SYNAPTIC_MATH_MUL};
  const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, u, nullptr}, {SYNAPTIC_MATH_BY_ROW, nullptr, rows}};
  const double sc[] = {s};
  const synaptic_math_kernel k{SYNAPTIC_MATH_SUM_SQRT, code, sizeof code, in, 2, sc, 1, n, count, 1};
  run_column(backend, k, out, [u, rows, s](std::size_t r, std::size_t, std::size_t i) {
    const double t = u[i] - s * rows[r][i];
    return t * t;
  });
}

/// scale * 2 asin(c[j] / 2), or scale * (pi - 2 asin(c[j] / 2)) when `opposite` (a spherical
/// pair next to the antipode), for j < count: one MAP kernel.
void chord_angles(const math::Backend* backend, const double* c, std::size_t count, double scale, bool opposite,
                  double* out) {
  static constexpr std::uint8_t near_code[] = {kSc, 0, kSc, 1, kSc, 2, kIn, 0, SYNAPTIC_MATH_MUL,
                                               SYNAPTIC_MATH_ASIN, SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_MUL};
  static constexpr std::uint8_t far_code[] = {kSc, 0, kSc, 3, kSc, 1, kSc, 2, kIn, 0, SYNAPTIC_MATH_MUL,
                                              SYNAPTIC_MATH_ASIN, SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_SUB, SYNAPTIC_MATH_MUL};
  const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, c, nullptr}};
  const double sc[] = {scale, 2.0, 0.5, kPi};
  const synaptic_math_kernel k{SYNAPTIC_MATH_MAP, opposite ? far_code : near_code,
                               opposite ? sizeof far_code : sizeof near_code, in, 1, sc, 4, count, 1, 1};
  if (opposite) {
    run_map(backend, k, out, [c, scale](std::size_t j) { return scale * (kPi - 2.0 * math::asin_clip(0.5 * c[j])); });
  } else {
    run_map(backend, k, out, [c, scale](std::size_t j) { return scale * (2.0 * math::asin_clip(0.5 * c[j])); });
  }
}

/// Hits by distance, then label.
bool hit_less(const Hit& a, const Hit& b) { return a.dist < b.dist || (a.dist == b.dist && a.label < b.label); }

/// What one thread's batches of distances keep between calls, so that a batch allocates
/// nothing once the buffers have grown to its size.
struct BatchScratch {
  std::vector<double> d;  // the dot products
  std::vector<std::size_t> which;
  std::vector<const double*> picked;
  std::vector<double> c;
  std::vector<double> angle;
  std::vector<double> omegas;
  std::vector<double> near_out;
  std::vector<double> bound;  // the lower bounds
  std::vector<std::size_t> keep;  // the rows whose distance is computed
  std::vector<double> gd;  // their dot products,
  std::vector<double> go;  // their Omega
  std::vector<double> gout;  // and their distances, gathered
  template <class T>
  static T* room(std::vector<T>& v, std::size_t n) {
    if (v.size() < n) v.resize(n);
    return v.data();
  }
};

BatchScratch& batch_scratch() {
  thread_local BatchScratch s;
  return s;
}

/// Squared lower bounds of the angle, of the geodesic distance and of the conformal distance, as
/// kernels. acos(c) = 2 asin(h) with h = sqrt((1 - c) / 2) for every c in [-1, 1], and the series
/// of asin has only positive terms, so 2 (h + h^3 / 6 + 3 h^5 / 40) <= acos(c): written with
/// U = h^2 and P = 1 + U (1/6 + U 3/40), its square is 4 U P^2, and the bound's square is
/// (t t) (U (4 (P P))) with t = scale, or t = (0.5 * (Omega(u) + Omega(v))) * scale. The gap is
/// under 0.1% for angles up to a radian, and no square root is taken.
/// The scalars: 0.5, Omega(u), scale, 4, 1, 1/6, 3/40.
struct BoundCode {
  std::uint8_t code[128] = {};
  std::size_t size = 0;
};
constexpr BoundCode bound_code(bool conformal, bool elliptic) {
  BoundCode b;
  const auto put = [&b](std::uint8_t x) { b.code[b.size++] = x; };
  const auto put_t = [&]() {  // t
    if (conformal) put(kSc), put(0), put(kSc), put(1), put(kIn), put(0), put(SYNAPTIC_MATH_ADD), put(SYNAPTIC_MATH_MUL);
    put(kSc), put(2);
    if (conformal) put(SYNAPTIC_MATH_MUL);
  };
  const auto put_u = [&]() {  // U = |1 - c| * 0.5, c = |d| (elliptic) or d
    put(kSc), put(4), put(kIn), put(1);
    if (elliptic) put(SYNAPTIC_MATH_ABS);
    put(SYNAPTIC_MATH_SUB), put(SYNAPTIC_MATH_ABS), put(kSc), put(0), put(SYNAPTIC_MATH_MUL);
  };
  const auto put_p = [&]() {  // P = 1 + U (1/6 + U 3/40)
    put(kSc), put(4);
    put_u();
    put(kSc), put(5);
    put_u();
    put(kSc), put(6), put(SYNAPTIC_MATH_MUL), put(SYNAPTIC_MATH_ADD), put(SYNAPTIC_MATH_MUL), put(SYNAPTIC_MATH_ADD);
  };
  put_t();
  put_t();
  put(SYNAPTIC_MATH_MUL);
  put_u();
  put(kSc), put(3);
  put_p();
  put_p();
  put(SYNAPTIC_MATH_MUL), put(SYNAPTIC_MATH_MUL), put(SYNAPTIC_MATH_MUL), put(SYNAPTIC_MATH_MUL);
  return b;
}
/// By [conformal][elliptic].
constexpr BoundCode kBound[2][2] = {{bound_code(false, false), bound_code(false, true)},
                                    {bound_code(true, false), bound_code(true, true)}};
constexpr double kSixth = 1.0 / 6.0;
constexpr double kThreeFortieths = 3.0 / 40.0;
/// A distance whose squared lower bound is at least (limit * kBoundMargin)^2 is more than the
/// limit: the bound's square and the distance each carry a relative error of a few units of
/// 2^-53 (about 1e-15), the margin is a thousand times that.
constexpr double kBoundMargin = 1.0 + 1e-12;

/// The squared bounds above on the CPU, for rows r < count (c = d[r]): one loop per kind, so that
/// each is a straight loop of products and sums.
template <bool kConformal, bool kElliptic>
void squared_bounds(const double* d, const double* omegas, double omega_u, double scale, std::size_t count,
                    double* out) {
  for (std::size_t r = 0; r < count; ++r) {
    const double c = kElliptic ? std::fabs(d[r]) : d[r];
    const double u = std::fabs(1.0 - c) * 0.5;
    const double p = 1.0 + u * (kSixth + u * kThreeFortieths);
    const double t = kConformal ? (0.5 * (omega_u + omegas[r])) * scale : scale;
    out[r] = (t * t) * (u * (4.0 * (p * p)));
  }
}

/// The angles (scale 1) or the geodesic distances (scale 1/sqrt(kappa)) from u to rows[r],
/// r < count, into out; with `omegas`, the conformal distances (Omega(u) + omegas[r]) / 2 times
/// those (omega_u = Omega(u)):
///  1. one SUM kernel over the rows: d[r] = <rows[r], u>, in the order of `dot`;
///  2. with a finite `limit`, one MAP kernel of the square of a lower bound of each distance
///     (above): a row whose squared bound is at least (limit * kBoundMargin)^2 is more than
///     `limit` away, and gets +infinity
///     instead of its distance (a caller that keeps only what is under the limit loses nothing,
///     and every distance it compares is exact); the pairs closer than kNearCos are kept. With
///     `limits`, each row has its own (a negative one: nothing is under it);
///  3. one MAP kernel over the rows kept: scale * acos(clip(|d[r]|)) (elliptic) or
///     scale * acos(clip(d[r])), and with `omegas` (0.5 * (omega_u + omegas[r])) * that, the
///     digits of the two maps one after the other;
///  4. for the pairs whose cosine is above kNearCos, the chord: per sign s, one SUM_SQRT
///     kernel of (u - s rows[r])^2, one MAP kernel of the chord's angle and, with `omegas`, one
///     MAP kernel of the conformal factor times it.
/// Each kernel is offered to the manifold's backend first; on the CPU the dot products are
/// math::dot_rows (the lanes in registers, the rows asked into the cache ahead) and each map is
/// one loop over the rows it is for.
void measure(const Manifold& m, const double* u, std::size_t n, const double* const* rows, std::size_t count,
             double scale, const double* omegas, double omega_u, double* out,
             double limit = std::numeric_limits<double>::infinity(), const double* limits = nullptr) {
  if (count == 0) return;
  const math::Backend* backend = m.backend;
  const bool elliptic = m.model == Model::Elliptic;
  BatchScratch& s = batch_scratch();
  double* d = BatchScratch::room(s.d, count);
  {
    static constexpr std::uint8_t code[] = {kIn, 0, kIn, 1, SYNAPTIC_MATH_MUL};
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_BY_ROW, nullptr, rows}, {SYNAPTIC_MATH_VECTOR, u, nullptr}};
    const synaptic_math_kernel k{SYNAPTIC_MATH_SUM, code, sizeof code, in, 2, nullptr, 0, n, count, 1};
    if (!math::offer(backend, k, d)) math::dot_rows(u, n, rows, count, d);
  }
  const auto near_pair = [d](std::size_t r) { return d[r] > kNearCos || d[r] < -kNearCos; };
  // The rows whose distance is computed: all of them, or those the bound keeps.
  std::size_t kept = count;
  std::size_t* keep = nullptr;
  std::size_t near = 0;  // the near pairs
  if (limit < std::numeric_limits<double>::infinity() || limits != nullptr) {
    double* bound = BatchScratch::room(s.bound, count);
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, omegas != nullptr ? omegas : d, nullptr},
                                      {SYNAPTIC_MATH_VECTOR, d, nullptr}};
    const double sc[] = {0.5, omega_u, scale, 4.0, 1.0, kSixth, kThreeFortieths};
    const BoundCode& code = kBound[omegas != nullptr ? 1 : 0][elliptic ? 1 : 0];
    const synaptic_math_kernel k{SYNAPTIC_MATH_MAP, code.code, code.size, in, 2, sc, 7, count, 1, 1};
    if (!math::offer(backend, k, bound)) {
      if (omegas != nullptr) {
        (elliptic ? squared_bounds<true, true> : squared_bounds<true, false>)(d, omegas, omega_u, scale, count, bound);
      } else {
        (elliptic ? squared_bounds<false, true> : squared_bounds<false, false>)(d, omegas, omega_u, scale, count, bound);
      }
    }
    const auto cut_at = [](double l) { return l < 0.0 ? -1.0 : (l * kBoundMargin) * (l * kBoundMargin); };
    double cut = cut_at(limit);
    keep = BatchScratch::room(s.keep, count);
    kept = 0;
    near = 0;
    for (std::size_t r = 0; r < count; ++r) {
      const bool is_near = near_pair(r);
      near += is_near ? 1 : 0;
      if (limits != nullptr) cut = cut_at(limits[r]);
      if (bound[r] >= cut && !is_near) {
        out[r] = std::numeric_limits<double>::infinity();
      } else {
        keep[kept++] = r;
      }
    }
  } else {
    for (std::size_t r = 0; r < count; ++r) near += near_pair(r) ? 1 : 0;
  }
  if (kept != 0) {
    // The exact distances of the rows kept, from their dot products (and Omega): one MAP kernel
    // over them, gathered when only some are kept.
    const double* dk = d;
    const double* ok = omegas;
    double* to = out;
    if (kept != count) {
      double* gd = BatchScratch::room(s.gd, kept);
      for (std::size_t j = 0; j < kept; ++j) gd[j] = d[keep[j]];
      dk = gd;
      if (omegas != nullptr) {
        double* go = BatchScratch::room(s.go, kept);
        for (std::size_t j = 0; j < kept; ++j) go[j] = omegas[keep[j]];
        ok = go;
      }
      to = BatchScratch::room(s.gout, kept);
    }
    if (omegas == nullptr) {
      static constexpr std::uint8_t elliptic_code[] = {kSc, 0, kIn, 0, SYNAPTIC_MATH_ABS, SYNAPTIC_MATH_ACOS, SYNAPTIC_MATH_MUL};
      static constexpr std::uint8_t spherical_code[] = {kSc, 0, kIn, 0, SYNAPTIC_MATH_ACOS, SYNAPTIC_MATH_MUL};
      const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, dk, nullptr}};
      const double sc[] = {scale};
      const synaptic_math_kernel k{SYNAPTIC_MATH_MAP, elliptic ? elliptic_code : spherical_code,
                                   elliptic ? sizeof elliptic_code : sizeof spherical_code, in, 1, sc, 1, kept, 1, 1};
      if (!math::offer(backend, k, to)) {
        if (elliptic) {
          for (std::size_t r = 0; r < kept; ++r) to[r] = scale * math::acos_clip(std::fabs(dk[r]));
        } else {
          for (std::size_t r = 0; r < kept; ++r) to[r] = scale * math::acos_clip(dk[r]);
        }
      }
    } else {
      static constexpr std::uint8_t elliptic_code[] = {kSc, 0, kSc, 1, kIn, 0, SYNAPTIC_MATH_ADD, SYNAPTIC_MATH_MUL,
                                                       kSc, 2, kIn, 1, SYNAPTIC_MATH_ABS, SYNAPTIC_MATH_ACOS,
                                                       SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_MUL};
      static constexpr std::uint8_t spherical_code[] = {kSc, 0, kSc, 1, kIn, 0, SYNAPTIC_MATH_ADD, SYNAPTIC_MATH_MUL,
                                                        kSc, 2, kIn, 1, SYNAPTIC_MATH_ACOS, SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_MUL};
      const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, ok, nullptr}, {SYNAPTIC_MATH_VECTOR, dk, nullptr}};
      const double sc[] = {0.5, omega_u, scale};
      const synaptic_math_kernel k{SYNAPTIC_MATH_MAP, elliptic ? elliptic_code : spherical_code,
                                   elliptic ? sizeof elliptic_code : sizeof spherical_code, in, 2, sc, 3, kept, 1, 1};
      if (!math::offer(backend, k, to)) {
        if (elliptic) {
          for (std::size_t r = 0; r < kept; ++r) to[r] = (0.5 * (omega_u + ok[r])) * (scale * math::acos_clip(std::fabs(dk[r])));
        } else {
          for (std::size_t r = 0; r < kept; ++r) to[r] = (0.5 * (omega_u + ok[r])) * (scale * math::acos_clip(dk[r]));
        }
      }
    }
    if (kept != count) {
      for (std::size_t j = 0; j < kept; ++j) out[keep[j]] = to[j];
    }
  }
  // The near pairs, by the sign of their cosine: s = +1, then s = -1.
  if (near == 0) return;
  std::size_t* which = BatchScratch::room(s.which, near);
  const double** picked = BatchScratch::room(s.picked, near);
  double* c = BatchScratch::room(s.c, near);
  double* angle = BatchScratch::room(s.angle, near);
  double* near_omegas = omegas != nullptr ? BatchScratch::room(s.omegas, near) : nullptr;
  double* near_out = omegas != nullptr ? BatchScratch::room(s.near_out, near) : nullptr;
  for (const double sign : {1.0, -1.0}) {
    std::size_t k = 0;
    for (std::size_t r = 0; r < count; ++r) {
      if (sign > 0.0 ? d[r] > kNearCos : d[r] < -kNearCos) {
        which[k] = r;
        picked[k++] = rows[r];
      }
    }
    if (k == 0) continue;
    chords(backend, u, n, picked, k, sign, c);
    chord_angles(backend, c, k, scale, !elliptic && sign < 0.0, angle);
    if (omegas == nullptr) {
      for (std::size_t j = 0; j < k; ++j) out[which[j]] = angle[j];
      continue;
    }
    // (Omega(u) + Omega(v)) / 2 times the chord's angle: one MAP kernel.
    for (std::size_t j = 0; j < k; ++j) near_omegas[j] = omegas[which[j]];
    static constexpr std::uint8_t code[] = {kSc, 0, kSc, 1, kIn, 0, SYNAPTIC_MATH_ADD, SYNAPTIC_MATH_MUL, kIn, 1, SYNAPTIC_MATH_MUL};
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, near_omegas, nullptr}, {SYNAPTIC_MATH_VECTOR, angle, nullptr}};
    const double sc[] = {0.5, omega_u};
    const synaptic_math_kernel kc{SYNAPTIC_MATH_MAP, code, sizeof code, in, 2, sc, 2, k, 1, 1};
    if (!math::offer(backend, kc, near_out)) {
      for (std::size_t j = 0; j < k; ++j) near_out[j] = (0.5 * (omega_u + near_omegas[j])) * angle[j];
    }
    for (std::size_t j = 0; j < k; ++j) out[which[j]] = near_out[j];
  }
}

/// The coordinates of each point, as a kernel's rows; the items each has (u's, or fewer
/// when a point has fewer).
std::size_t rows_of(const Vec& u, const Vec* const* vs, std::size_t count, const double** rows) {
  std::size_t n = u.size();
  for (std::size_t r = 0; r < count; ++r) {
    rows[r] = vs[r]->data();
    n = std::min(n, vs[r]->size());
  }
  return n;
}

/// exp(-(d^2) / (2 sigma^2)), the item of the field's anchors (postfix, without the weight).
#define SYNAPTIC_GAUSSIAN(d, s)                                                                      \
  kIn, d, kIn, d, SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_NEG, kSc, 0, kIn, s, SYNAPTIC_MATH_MUL, kIn, s, \
      SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_DIV, SYNAPTIC_MATH_EXP

}  // namespace

double Manifold::angle(const Vec& u, const Vec& v) const noexcept {
  const double* row = v.data();
  double out = 0.0;
  measure(*this, u.data(), std::min(u.size(), v.size()), &row, 1, 1.0, nullptr, 0.0, &out);
  return out;
}

double Manifold::geodesic(const Vec& u, const Vec& v) const noexcept {
  const double* row = v.data();
  double out = 0.0;
  measure(*this, u.data(), std::min(u.size(), v.size()), &row, 1, 1.0 / std::sqrt(kappa), nullptr, 0.0, &out);
  return out;
}

void Manifold::geodesics(const Vec& u, const Vec* const* vs, std::size_t count, double* out) const {
  Scratch<const double*> rows(count);
  measure(*this, u.data(), rows_of(u, vs, count, rows.data()), rows.data(), count, 1.0 / std::sqrt(kappa), nullptr, 0.0, out);
}

void Manifold::angles(const Vec& u, const Vec* const* vs, std::size_t count, double* out) const {
  Scratch<const double*> rows(count);
  measure(*this, u.data(), rows_of(u, vs, count, rows.data()), rows.data(), count, 1.0, nullptr, 0.0, out);
}

double Manifold::diameter() const noexcept {
  return (model == Model::Elliptic ? 0.5 * kPi : kPi) * radius();
}

Vec Manifold::representative(const Vec& u, const Vec& v) const {
  if (model == Model::Elliptic && dot(u, v) < 0.0) {
    Vec flipped(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) flipped[i] = -v[i];
    return flipped;
  }
  return v;
}

Vec Manifold::arc_point(const Vec& u, const Vec& v, double t) const {
  return slerp(u, representative(u, v), t);
}

double Manifold::vertex_angle(const Vec& a, const Vec& b, const Vec& c) const {
  const auto tangent = [&](const Vec& p, bool* degenerate) {
    const Vec rep = representative(b, p);
    const double proj = dot(rep, b);
    Vec tan(b.size());
    for (std::size_t i = 0; i < b.size(); ++i) tan[i] = rep[i] - proj * b[i];
    const double n = norm(tan);
    *degenerate = !(n > 1e-12);
    if (!*degenerate) {
      for (auto& x : tan) x /= n;
    }
    return tan;
  };
  bool da = false;
  bool dc = false;
  const Vec ta = tangent(a, &da);
  const Vec tc = tangent(c, &dc);
  if (da || dc) return 0.0;
  return std::acos(clip(dot(ta, tc), -1.0, 1.0));
}

bool Manifold::same_point(const Vec& u, const Vec& v) const noexcept {
  if (u.size() != v.size()) return false;
  if (u == v) return true;
  if (model != Model::Elliptic) return false;
  for (std::size_t i = 0; i < u.size(); ++i) {
    if (u[i] != -v[i]) return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// ConformalField
// ---------------------------------------------------------------------------
void ConformalField::set_omega0(double omega0) noexcept {
  omega0_ = omega0 > kOmegaFloor ? omega0 : kOmegaFloor;
  ++version_;
}

void ConformalField::set_zoom(double zoom) noexcept {
  zoom_ = (zoom > kOmegaFloor && std::isfinite(zoom)) ? zoom : kOmegaFloor;
  ++version_;
}

void ConformalField::restore(double omega0, double zoom, std::vector<Anchor> anchors) {
  omega0_ = omega0;
  zoom_ = zoom;
  anchors_ = std::move(anchors);
  ++version_;
}

std::size_t ConformalField::add_anchor(Anchor anchor) {
  if (!(anchor.sigma > 0.0) || !std::isfinite(anchor.sigma) || !std::isfinite(anchor.w)) {
    throw std::invalid_argument("anchor needs a finite weight and sigma > 0");
  }
  anchor.a = normalize(anchor.a);
  anchors_.push_back(std::move(anchor));
  ++version_;
  return anchors_.size() - 1;
}

bool ConformalField::update_anchor(std::size_t index, double w, double sigma) {
  if (index >= anchors_.size() || !(sigma > 0.0) || !std::isfinite(sigma) || !std::isfinite(w)) return false;
  anchors_[index].w = w;
  anchors_[index].sigma = sigma;
  ++version_;
  return true;
}

double ConformalField::omega(const Manifold& m, const Vec& u) const noexcept {
  double sum = omega0_;
  const std::size_t count = anchors_.size();
  if (count != 0) {
    // The anchors' distances in one batch, then one sum kernel of w_k exp(-d_k^2 / (2 sigma_k^2)),
    // in the order of math.h, added to Omega_0.
    Scratch<const Vec*> at(count);
    Scratch<double> d(count);
    Scratch<double> w(count);
    Scratch<double> sigma(count);
    for (std::size_t k = 0; k < count; ++k) {
      at[k] = &anchors_[k].a;
      w[k] = anchors_[k].w;
      sigma[k] = anchors_[k].sigma;
    }
    m.geodesics(u, at.data(), count, d.data());
    static constexpr std::uint8_t code[] = {kIn, 1, SYNAPTIC_GAUSSIAN(0, 2), SYNAPTIC_MATH_MUL};
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, d.data(), nullptr},
                                      {SYNAPTIC_MATH_VECTOR, w.data(), nullptr},
                                      {SYNAPTIC_MATH_VECTOR, sigma.data(), nullptr}};
    const double sc[] = {2.0};
    const synaptic_math_kernel k{SYNAPTIC_MATH_SUM, code, sizeof code, in, 3, sc, 1, count, 1, 1};
    const double* dd = d.data();
    const double* ww = w.data();
    const double* ss = sigma.data();
    sum = omega0_ + run_sum(m.backend, k, [dd, ww, ss](std::size_t i) {
            return ww[i] * std::exp(-(dd[i] * dd[i]) / (2.0 * ss[i] * ss[i]));
          });
  }
  sum *= zoom_;
  return sum > kOmegaFloor ? sum : kOmegaFloor;  // also maps NaN to the floor
}

#undef SYNAPTIC_GAUSSIAN

// ---------------------------------------------------------------------------
// batches of distances
// ---------------------------------------------------------------------------
void IDistanceMetric::distances_cached(const Vec& u, double omega_u, const Vec* const* vs, const double* omegas,
                                       std::size_t count, double* out) const {
  for (std::size_t r = 0; r < count; ++r) out[r] = distance_cached(u, omega_u, *vs[r], omegas[r]);
}

void GeodesicMetric::distances_cached(const Vec& u, double omega_u, const Vec* const* vs, const double* omegas,
                                      std::size_t count, double* out) const {
  (void)omega_u;
  (void)omegas;
  m_.geodesics(u, vs, count, out);
}

void MidpointConformalMetric::distances_cached(const Vec& u, double omega_u, const Vec* const* vs, const double* omegas,
                                               std::size_t count, double* out) const {
  if (count == 0) return;
  const Manifold& m = space_->manifold;
  Scratch<const double*> rows(count);
  // d_E and (Omega(u) + Omega(v_r)) / 2 * d_E(u, v_r) in one batch of kernels.
  measure(m, u.data(), rows_of(u, vs, count, rows.data()), rows.data(), count, 1.0 / std::sqrt(m.kappa), omegas, omega_u, out);
}

double Space::conformal(const Vec& u, const Vec& v) const noexcept {
  return 0.5 * (omega(u) + omega(v)) * manifold.geodesic(u, v);
}

// ---------------------------------------------------------------------------
// PathIntegralConformalMetric
// ---------------------------------------------------------------------------
PathIntegralConformalMetric::PathIntegralConformalMetric(const Space* space, std::size_t steps)
    : space_(space), steps_(steps == 0 ? 1 : steps) {
  if (steps_ > 1 && steps_ % 2 == 1) ++steps_;  // Simpson needs an even count
}

double PathIntegralConformalMetric::distance(const Vec& u, const Vec& v) const {
  const Manifold& m = space_->manifold;
  const double d = m.geodesic(u, v);
  if (!(d > 0.0)) return 0.0;
  const Vec end = m.representative(u, v);
  const auto omega_at = [&](double t) { return space_->omega(slerp(u, end, t)); };
  if (steps_ == 1) return 0.5 * (omega_at(0.0) + omega_at(1.0)) * d;
  const double h = 1.0 / static_cast<double>(steps_);
  double sum = omega_at(0.0) + omega_at(1.0);
  for (std::size_t i = 1; i < steps_; ++i) {
    sum += (i % 2 == 1 ? 4.0 : 2.0) * omega_at(static_cast<double>(i) * h);
  }
  return d * sum * h / 3.0;
}

// ---------------------------------------------------------------------------
// pruning
// ---------------------------------------------------------------------------
const char* meet_name(Meet how) noexcept {
  switch (how) {
    case Meet::Inside: return "inside";
    case Meet::Holds: return "holds";
    case Meet::On: return "on";
    case Meet::Through: return "through";
    case Meet::End: return "end";
    case Meet::Joins: return "joins";
    case Meet::Overlaps: return "overlaps";
  }
  return "inside";  // GCOVR_EXCL_LINE: every Meet is named above
}

bool meet_from_name(const std::string& name, Meet& out) noexcept {
  for (const Meet how : {Meet::Inside, Meet::Holds, Meet::On, Meet::Through, Meet::End, Meet::Joins, Meet::Overlaps}) {
    if (name == meet_name(how)) {
      out = how;
      return true;
    }
  }
  return false;
}

namespace {

/// The converse of a meet: Inside and Holds, On and Through, End and Joins; Overlaps is its own.
Meet converse(Meet how) noexcept {
  if (how == Meet::Overlaps) return how;
  const int n = static_cast<int>(how);
  return static_cast<Meet>(n % 2 == 1 ? n + 1 : n - 1);
}

}  // namespace

namespace {

/// A candidate of the pruning, as the rules read it.
struct PruneItem {
  std::uint32_t id = 0;
  double omega = 1.0;
  double dist = 0.0;
};

/// The rules of prune_neighbors over candidates c[0 .. count) sorted by (dist, id):
/// distances(e, kept, k, limit, out) gives d(c[e], c[kept[j]]) for j < k into out (one batch of
/// kernels; a distance surely at least `limit` may come out as +infinity, as only whether it is
/// under the limit counts), separation(e, r) the angle the rule of theta_min compares. Fills
/// `kept` with the positions kept (backfill included) and `pruned` with those the rules rejected.
/// Whether e is kept depends only on whether some kept r makes it redundant, not on which r is
/// looked at first.
template <class Distances, class Separation>
void prune_sorted(const PruneParams& params, double omega_q, const PruneItem* c, std::size_t count, std::size_t cap,
                  Distances&& distances, Separation&& separation, std::vector<std::uint32_t>& kept,
                  std::vector<std::uint32_t>& pruned) {
  kept.clear();
  pruned.clear();
  std::size_t previous = count;
  for (std::size_t at = 0; at < count; ++at) {
    const PruneItem& e = c[at];
    // The same id carries the same distance, so duplicates are adjacent.
    if (previous != count && c[previous].id == e.id) continue;
    previous = at;
    if (kept.size() >= cap) break;
    const double tau = params.gamma * (omega_q / e.omega);
    bool keep = true;
    // The distances from e to the kept, a tile of them at a time (one batch of kernels each):
    // the first kept that makes e redundant ends the walk, so few are computed for nothing.
    constexpr std::size_t kChunk = math::kGridTile;
    double d_er[kChunk];
    for (std::size_t j0 = 0; keep && j0 < kept.size(); j0 += kChunk) {
      const std::size_t chunk = std::min(kChunk, kept.size() - j0);
      const double limit = tau * e.dist;
      distances(at, kept.data() + j0, chunk, limit, d_er);
      for (std::size_t j = 0; j < chunk; ++j) {
        if (d_er[j] < limit) {
          keep = false;  // conformal diversity: e is redundant next to the kept one
          break;
        }
        if (params.theta_min > 0.0 && separation(at, kept[j0 + j]) < params.theta_min) {
          keep = false;  // angular redundancy
          break;
        }
      }
    }
    (keep ? kept : pruned).push_back(static_cast<std::uint32_t>(at));
  }
  if (params.backfill) {
    for (const std::uint32_t at : pruned) {
      if (kept.size() >= cap) break;
      kept.push_back(at);
    }
  }
}

}  // namespace

std::vector<std::uint32_t> prune_neighbors(const Manifold& m, const IDistanceMetric& metric,
                                           const PruneParams& params, const Vec& q, double omega_q,
                                           std::vector<PruneCandidate> candidates, std::size_t cap,
                                           std::vector<std::uint32_t>* pruned_out) {
  std::sort(candidates.begin(), candidates.end(), [](const PruneCandidate& a, const PruneCandidate& b) {
    return a.dist < b.dist || (a.dist == b.dist && a.id < b.id);
  });
  std::vector<PruneItem> items(candidates.size());
  for (std::size_t i = 0; i < candidates.size(); ++i) items[i] = PruneItem{candidates[i].id, candidates[i].omega, candidates[i].dist};
  std::vector<std::uint32_t> kept;
  std::vector<std::uint32_t> pruned;
  const auto distances = [&](std::size_t e, const std::uint32_t* to, std::size_t k, double, double* out) {
    const Vec* points[math::kGridTile];
    double omegas[math::kGridTile];
    for (std::size_t j = 0; j < k; ++j) {
      points[j] = candidates[to[j]].v;
      omegas[j] = candidates[to[j]].omega;
    }
    metric.distances_cached(*candidates[e].v, candidates[e].omega, points, omegas, k, out);
  };
  const auto separation = [&](std::size_t e, std::size_t r) {
    return params.mode == PruneAngleMode::PointSeparation ? m.angle(*candidates[e].v, *candidates[r].v)
                                                         : m.vertex_angle(*candidates[e].v, q, *candidates[r].v);
  };
  prune_sorted(params, omega_q, items.data(), items.size(), cap, distances, separation, kept, pruned);
  if (pruned_out != nullptr) {
    pruned_out->clear();
    for (const std::uint32_t at : pruned) pruned_out->push_back(candidates[at].id);
  }
  std::vector<std::uint32_t> out;
  out.reserve(kept.size());
  for (const std::uint32_t at : kept) out.push_back(candidates[at].id);
  return out;
}

// ---------------------------------------------------------------------------
// EcHnsw
// ---------------------------------------------------------------------------
// Storage. Nodes are kept in spans of kSpan ids (Span). What a search reads lies in arrays of
// the span, indexed by the node's place in it: the points, dim coordinates each, one after
// another from a cache line (coords); Omega at each point (omegas); a byte that marks a removed
// node (dead); the links to near neighbours, M_max0 + 1 words a node, the count and then the ids
// (links0). So a step of a search reads a node's links in one place and its neighbours' points
// from addresses it computes, and asks for them ahead. The rest of a node (label, radius,
// tags) is in its Node; what it meets and its edges in lists beside it.
struct EcHnsw::Node {
  double radius = 0.0;             // > 0: a cap of this geodesic radius
  ShortList<std::uint32_t> tags;   // tag ids, sorted
};

// The storage of kSpan node ids (the last span: those given out so far). Every array has room
// for the whole span from the start; the lists of what nodes meet and of their edges are made
// when the first node of the span has one.
struct EcHnsw::Span {
  std::vector<double, LineAllocator<double>> coords;  // dim_ coordinates of each node
  std::vector<double> omegas;                         // Omega at each node's point
  std::vector<std::uint8_t> dead;                     // 1 for a removed node (a tombstone)
  std::vector<std::uint32_t> links0;                  // stride0_ words of each node: its links on layer 0
  std::vector<Node> nodes;
  std::vector<std::uint8_t> grade;                    // each node's Grade
  std::vector<std::uint8_t> dirty;                    // each node's Dirty bits, for the next save
  std::vector<ShortList<MeetRef>> meets;              // what each node meets: none, or kSpan lists
  std::vector<ShortList<EdgeRef>> out;                // each node's edges out: none, or kSpan lists
  std::vector<ShortList<EdgeRef>> in;                 // and in

  Span(std::size_t dim, std::size_t stride0)
      : coords(kSpan * dim, 0.0), omegas(kSpan, 0.0), dead(kSpan, 0), links0(kSpan * stride0, 0u), nodes(kSpan),
        grade(kSpan, 0), dirty(kSpan, 0) {}
};

// Where a span is. In memory (span), or as saved in a part that was added (part, first), or written out to the index's file (at, length; `room`
// bytes are kept for it there, so that it is written over in place while it fits); and the
// flags of the clock: used since the last trim, changed since it was last written out, and
// whether `bytes` counts it as it is now. The slot stays in memory when its span goes.
struct EcHnsw::Slot {
  std::atomic<Span*> span{nullptr};
  std::atomic<std::uint8_t> used{1};
  std::atomic<std::uint8_t> changed{1};
  std::atomic<std::uint8_t> sized{0};
  std::atomic<std::uint8_t> listed{0};  // in resident_ or on the stack of arrivals
  std::uint32_t index = 0;              // its place among the slots
  // Of a part that was added and not opened here yet: the part, and the number in it of the first entry that belongs in the span.
  std::shared_ptr<const Added> part;
  std::uint32_t first = 0;
  std::uint64_t at = 0;
  std::uint64_t length = 0;
  std::uint64_t room = 0;
  std::size_t bytes = 0;
  Slot() = default;
  Slot(const Slot&) = delete;
  Slot& operator=(const Slot&) = delete;
  ~Slot() { delete span.load(std::memory_order_relaxed); }
};

std::size_t EcHnsw::span_bytes(const Span& s) {
  std::size_t bytes = sizeof(Span) + s.coords.capacity() * sizeof(double) + s.omegas.capacity() * sizeof(double) + s.dead.capacity() +
                      s.links0.capacity() * sizeof(std::uint32_t) + s.nodes.capacity() * sizeof(Node) + s.grade.capacity() +
                      s.dirty.capacity();
  for (const Node& n : s.nodes) bytes += n.tags.bytes();
  bytes += s.meets.capacity() * sizeof(ShortList<MeetRef>) + (s.out.capacity() + s.in.capacity()) * sizeof(ShortList<EdgeRef>);
  for (const auto& list : s.meets) bytes += list.bytes();
  for (const auto& list : s.out) bytes += list.bytes();
  for (const auto& list : s.in) bytes += list.bytes();
  return bytes;
}

EcHnsw::Span& EcHnsw::span_of(std::uint32_t id, bool write) const {
  Slot& slot = *slots_[id >> kSpanBits];
  Span* s = slot.span.load(std::memory_order_acquire);
  if (s == nullptr) s = bring_in(slot);
  // Each flag is written only when it changes, so that threads reading one span do not write
  // its cache line over and over.
  if (slot.used.load(std::memory_order_relaxed) == 0) slot.used.store(1, std::memory_order_relaxed);
  if (write) {
    if (slot.changed.load(std::memory_order_relaxed) == 0) slot.changed.store(1, std::memory_order_relaxed);
    if (slot.sized.load(std::memory_order_relaxed) != 0) slot.sized.store(0, std::memory_order_relaxed);
  }
  return *s;
}

namespace {
constexpr std::uint32_t kInSpan = (1u << 8) - 1;  // a node's place in its span: id & kInSpan
}  // namespace

inline const double* EcHnsw::row(std::uint32_t id) const { return span_of(id, false).coords.data() + (id & kInSpan) * dim_; }
inline double* EcHnsw::row(std::uint32_t id) { return span_of(id, true).coords.data() + (id & kInSpan) * dim_; }
inline bool EcHnsw::dead(std::uint32_t id) const { return span_of(id, false).dead[id & kInSpan] != 0; }
inline void EcHnsw::set_dead(std::uint32_t id, bool d) { span_of(id, true).dead[id & kInSpan] = d ? 1 : 0; }
inline double EcHnsw::omega_of(std::uint32_t id) const { return span_of(id, false).omegas[id & kInSpan]; }
inline void EcHnsw::set_omega(std::uint32_t id, double omega) { span_of(id, true).omegas[id & kInSpan] = omega; }
inline const EcHnsw::Node& EcHnsw::node(std::uint32_t id) const { return span_of(id, false).nodes[id & kInSpan]; }
inline EcHnsw::Node& EcHnsw::node_w(std::uint32_t id) { return span_of(id, true).nodes[id & kInSpan]; }
inline std::uint8_t EcHnsw::grade_byte(std::uint32_t id) const { return span_of(id, false).grade[id & kInSpan]; }
inline void EcHnsw::set_grade(std::uint32_t id, std::uint8_t grade) { span_of(id, true).grade[id & kInSpan] = grade; }
inline std::uint8_t EcHnsw::dirty_bits(std::uint32_t id) const { return span_of(id, false).dirty[id & kInSpan]; }
inline const std::uint32_t* EcHnsw::block0(std::uint32_t id) const {
  return span_of(id, false).links0.data() + (id & kInSpan) * stride0_;
}
inline std::uint32_t* EcHnsw::block0_w(std::uint32_t id) { return span_of(id, true).links0.data() + (id & kInSpan) * stride0_; }
inline const std::uint32_t* EcHnsw::links(std::uint32_t id, std::size_t* count) const {
  const std::uint32_t* block = block0(id);
  *count = block[0];
  return block + 1;
}
inline int EcHnsw::channel_of(std::uint32_t id) const { return static_cast<int>(group_of(id) * kChannels + grade_byte(id)); }
inline Grade EcHnsw::grade_at(std::uint32_t id) const { return static_cast<Grade>(grade_byte(id)); }
inline Grade EcHnsw::link_grade(const MeetRef& link) const { return link.grade != Grade::None ? link.grade : grade_at(link.id); }
inline const ShortList<EcHnsw::MeetRef>& EcHnsw::meet_list(std::uint32_t id) const {
  static const ShortList<MeetRef> none;
  const Span& s = span_of(id, false);
  return s.meets.empty() ? none : s.meets[id & kInSpan];
}
inline ShortList<EcHnsw::MeetRef>& EcHnsw::meet_list_w(std::uint32_t id) {
  Span& s = span_of(id, true);
  if (s.meets.empty()) s.meets.resize(kSpan);
  return s.meets[id & kInSpan];
}
inline const ShortList<EcHnsw::EdgeRef>& EcHnsw::out_list(std::uint32_t id) const {
  static const ShortList<EdgeRef> none;
  const Span& s = span_of(id, false);
  return s.out.empty() ? none : s.out[id & kInSpan];
}
inline const ShortList<EcHnsw::EdgeRef>& EcHnsw::in_list(std::uint32_t id) const {
  static const ShortList<EdgeRef> none;
  const Span& s = span_of(id, false);
  return s.in.empty() ? none : s.in[id & kInSpan];
}
inline ShortList<EcHnsw::EdgeRef>& EcHnsw::out_list_w(std::uint32_t id) {
  Span& s = span_of(id, true);
  if (s.out.empty()) {
    s.out.resize(kSpan);
    s.in.resize(kSpan);
  }
  return s.out[id & kInSpan];
}
inline ShortList<EcHnsw::EdgeRef>& EcHnsw::in_list_w(std::uint32_t id) {
  Span& s = span_of(id, true);
  if (s.out.empty()) {
    s.out.resize(kSpan);
    s.in.resize(kSpan);
  }
  return s.in[id & kInSpan];
}

// --- spans out of memory ---------------------------------------------------------------------
// A span is written out as its arrays as they lie in memory, then each node's lists, each with
// its length first. The file is the index's own, made when the first span goes out and gone
// with the index; a span read back is read with pread, which any thread may call at once.

namespace {
struct Bytes {
  std::vector<std::uint8_t> b;
  void raw(const void* p, std::size_t n) {
    const auto* q = static_cast<const std::uint8_t*>(p);
    b.insert(b.end(), q, q + n);
  }
  template <class T>
  void put(T x) {
    raw(&x, sizeof x);
  }
  template <class T>
  void list(const ShortList<T>& v) {
    put(static_cast<std::uint32_t>(v.size()));
    if (!v.empty()) raw(v.data(), v.size() * sizeof(T));
  }
};

struct Reading {
  const std::uint8_t* p;
  const std::uint8_t* end;
  void raw(void* out, std::size_t n) {
    if (static_cast<std::size_t>(end - p) < n) throw std::runtime_error("a span read back is shorter than it was written");
    std::copy(p, p + n, static_cast<std::uint8_t*>(out));
    p += n;
  }
  template <class T>
  T get() {
    T x{};
    raw(&x, sizeof x);
    return x;
  }
  template <class T>
  void list(ShortList<T>& v) {
    v.resize(get<std::uint32_t>());
    if (!v.empty()) raw(v.data(), v.size() * sizeof(T));
  }
};

void write_all(int fd, const std::uint8_t* p, std::size_t n, std::uint64_t at) {
  while (n > 0) {
    const ::ssize_t w = ::pwrite(fd, p, n, static_cast<::off_t>(at));
    if (w <= 0) throw std::runtime_error("the space could not write a span out to its file");
    p += w;
    n -= static_cast<std::size_t>(w);
    at += static_cast<std::uint64_t>(w);
  }
}

void read_all(int fd, std::uint8_t* p, std::size_t n, std::uint64_t at) {
  while (n > 0) {
    const ::ssize_t r = ::pread(fd, p, n, static_cast<::off_t>(at));
    if (r <= 0) throw std::runtime_error("the space could not read a span back from its file");
    p += r;
    n -= static_cast<std::size_t>(r);
    at += static_cast<std::uint64_t>(r);
  }
}
}  // namespace

std::vector<std::uint8_t> EcHnsw::encode_span(const Span& s) const {
  Bytes out;
  out.b.reserve(span_bytes(s));
  out.raw(s.coords.data(), s.coords.size() * sizeof(double));
  out.raw(s.omegas.data(), s.omegas.size() * sizeof(double));
  out.raw(s.dead.data(), s.dead.size());
  out.raw(s.grade.data(), s.grade.size());
  out.raw(s.dirty.data(), s.dirty.size());
  out.raw(s.links0.data(), s.links0.size() * sizeof(std::uint32_t));
  for (const Node& n : s.nodes) {
    out.put(n.radius);
    out.list(n.tags);
  }
  out.put(static_cast<std::uint8_t>(s.meets.empty() ? 0 : 1));
  for (const auto& list : s.meets) out.list(list);
  out.put(static_cast<std::uint8_t>(s.out.empty() ? 0 : 1));
  for (const auto& list : s.out) out.list(list);
  for (const auto& list : s.in) out.list(list);
  return std::move(out.b);
}

std::unique_ptr<EcHnsw::Span> EcHnsw::decode_span(const std::vector<std::uint8_t>& bytes) const {
  auto s = std::make_unique<Span>(dim_, stride0_);
  Reading in{bytes.data(), bytes.data() + bytes.size()};
  in.raw(s->coords.data(), s->coords.size() * sizeof(double));
  in.raw(s->omegas.data(), s->omegas.size() * sizeof(double));
  in.raw(s->dead.data(), s->dead.size());
  in.raw(s->grade.data(), s->grade.size());
  in.raw(s->dirty.data(), s->dirty.size());
  in.raw(s->links0.data(), s->links0.size() * sizeof(std::uint32_t));
  for (Node& n : s->nodes) {
    n.radius = in.get<double>();
    in.list(n.tags);
  }
  if (in.get<std::uint8_t>() != 0) {
    s->meets.resize(kSpan);
    for (auto& list : s->meets) in.list(list);
  }
  if (in.get<std::uint8_t>() != 0) {
    s->out.resize(kSpan);
    s->in.resize(kSpan);
    for (auto& list : s->out) in.list(list);
    for (auto& list : s->in) in.list(list);
  }
  if (in.p != in.end) throw std::runtime_error("a span read back is longer than it was written");
  return s;
}

EcHnsw::Span* EcHnsw::bring_in(Slot& slot) const {
  std::unique_ptr<Span> fresh;
  if (slot.length == 0) {
    fresh = std::make_unique<Span>(dim_, stride0_);
    open_entries(*slot.part, slot.first, *fresh);
  } else {
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(slot.length));
    read_all(spill_, bytes.data(), bytes.size(), slot.at);
    fresh = decode_span(bytes);
  }
  Span* seen = nullptr;
  if (!slot.span.compare_exchange_strong(seen, fresh.get(), std::memory_order_acq_rel, std::memory_order_acquire)) return seen;
  slot.sized.store(0, std::memory_order_relaxed);
  if (slot.length != 0) read_.fetch_add(1, std::memory_order_relaxed);
  if (params_.memory != 0 && slot.listed.exchange(1, std::memory_order_acq_rel) == 0) arrived(slot.index);
  return fresh.release();
}

void EcHnsw::arrived(std::uint32_t slot) const {
  auto* a = new Arrival{slot, arrivals_.load(std::memory_order_relaxed)};
  while (!arrivals_.compare_exchange_weak(a->next, a, std::memory_order_release, std::memory_order_relaxed)) {
  }
}

void EcHnsw::take_arrivals() {
  Arrival* a = arrivals_.exchange(nullptr, std::memory_order_acquire);
  while (a != nullptr) {
    resident_.push_back(a->slot);
    Arrival* next = a->next;
    delete a;
    a = next;
  }
}

void EcHnsw::write_out(Slot& slot, const Span& span) {
  if (spill_ < 0) {
    // A file of the index's own: made, opened and unlinked at once, so that it goes with the
    // index (or the process) and nothing else can open it.
    const char* dir = std::getenv("TMPDIR");
    std::string path = std::string(dir != nullptr && *dir != '\0' ? dir : "/tmp") + "/synaptic-space-XXXXXX";
    spill_ = ::mkstemp(path.data());
    if (spill_ < 0) throw std::runtime_error("the space could not make a file to write its spans out to");
    ::unlink(path.c_str());
  }
  const std::vector<std::uint8_t> bytes = encode_span(span);
  if (bytes.size() > slot.room) {
    // Room at the end of the file, twice what it needs, the next power of 2: a span that grows
    // is moved a few times only.
    std::uint64_t room = 4096;
    while (room < bytes.size()) room *= 2;
    slot.at = spill_end_;
    slot.room = room;
    spill_end_ += room;
  }
  write_all(spill_, bytes.data(), bytes.size(), slot.at);
  slot.length = bytes.size();
  slot.changed.store(0, std::memory_order_relaxed);
  ++written_;
}

void EcHnsw::trim() {
  since_trim_ = 0;
  if (params_.memory == 0 || slots_.empty()) return;
  take_arrivals();
  std::size_t total = 0;
  for (const std::uint32_t at : resident_) {
    Slot& slot = *slots_[at];
    const Span* s = slot.span.load(std::memory_order_relaxed);
    if (slot.sized.load(std::memory_order_relaxed) == 0) {
      slot.bytes = span_bytes(*s);
      slot.sized.store(1, std::memory_order_relaxed);
    }
    total += slot.bytes;
  }
  if (total <= params_.memory) return;
  // The clock, over the spans in memory: one used since the hand last passed it is passed once
  // more (its flag cleared); one not used is written out (if it changed since it last was) and
  // let go. Down to 7/8 of the limit, so that the next trims have room before they write
  // anything out.
  const std::size_t goal = params_.memory - params_.memory / 8;
  std::size_t gone = 0;
  const std::size_t round = resident_.size();
  for (std::size_t step = 0; step < 2 * round && total > goal && !resident_.empty(); ++step) {
    if (clock_ >= resident_.size()) clock_ = 0;
    Slot& slot = *slots_[resident_[clock_]];
    if (slot.used.exchange(0, std::memory_order_relaxed) != 0) {
      ++clock_;
      continue;
    }
    Span* s = slot.span.load(std::memory_order_relaxed);
    if (slot.changed.load(std::memory_order_relaxed) != 0) write_out(slot, *s);
    slot.span.store(nullptr, std::memory_order_release);
    slot.listed.store(0, std::memory_order_relaxed);
    total -= slot.bytes;
    gone += slot.bytes;
    delete s;
    // Out of the list: the last one takes its place, and the hand stays to look at it.
    resident_[clock_] = resident_.back();
    resident_.pop_back();
  }
#if defined(__GLIBC__)
  // The allocator keeps what was freed for itself; the pages of what went are given back, so
  // that the limit holds for the process, not only for what the index counts.
  if (gone > 0) ::malloc_trim(0);
#else
  (void)gone;
#endif
}

void EcHnsw::trim_now() {
  // Within the index's own runs: about once a span's worth of nodes added or changed.
  if (params_.memory == 0 || ++since_trim_ < kSpan) return;
  trim();
}

void EcHnsw::set_memory(std::size_t bytes) {
  settle();
  if (bytes != 0) {
    std::vector<std::unique_ptr<std::int16_t[]>>().swap(shorts_);
    shorts_whole_ = false;
  }
  if (params_.memory == 0 && bytes != 0) {
    // Spans made without a limit were not listed: all of them are in memory.
    for (std::size_t at = 0; at < slots_.size(); ++at) {
      if (slots_[at]->listed.exchange(1, std::memory_order_relaxed) == 0) resident_.push_back(static_cast<std::uint32_t>(at));
    }
  }
  params_.memory = bytes;
  trim();
}

EcHnsw::SpanStats EcHnsw::span_stats() const {
  SpanStats out;
  out.spans = slots_.size();
  for (const auto& slot : slots_) {
    if (slot->span.load(std::memory_order_acquire) != nullptr) ++out.in_memory;
  }

  out.written = written_;
  out.read = read_.load(std::memory_order_relaxed);
  return out;
}

struct EcHnsw::Cand {
  double dist = 0.0;
  std::uint32_t id = 0;
  bool operator<(const Cand& o) const noexcept { return dist < o.dist || (dist == o.dist && id < o.id); }
  bool operator>(const Cand& o) const noexcept { return o < *this; }
};

/// A sphere of a router a search has yet to open: the one with the least `key` first.
struct EcHnsw::Ahead {
  double key = 0.0;
  double least = 0.0;  ///< nothing in it is nearer
  std::uint32_t sphere = 0;
  bool operator<(const Ahead& o) const noexcept { return key != o.key ? key > o.key : sphere > o.sphere; }
};

struct EcHnsw::Counters {
  std::uint64_t hops = 0;
  std::uint64_t evals = 0;
};

// The search state of one thread. Each search starts a new mark, so a mark left by a search of
// another index (or an earlier one of this) never counts as visited; the marks are 16 bits, so
// they take half the cache, and are cleared once every 65535 searches.
struct EcHnsw::Scratch {
  std::vector<std::uint16_t> stamp;
  std::uint16_t mark = 0;
  std::vector<Ahead> ahead;         // a heap: the sphere to open next on top
  std::vector<Cand> open;           // a heap: the closest candidate on top
  std::vector<Cand> best;           // a heap: the farthest result on top
  std::vector<std::uint32_t> ids;   // the batch a search hands to the metric: the nodes,
  std::vector<double> dists;        // their distances,
  std::vector<const double*> rows;  // their points
  std::vector<double> omegas;       // and their Omega
  Vec query;                        // copies of the points for a metric that takes Vecs
  std::vector<Vec> views;
  std::vector<const Vec*> points;
  std::vector<std::int16_t> query_short;            // search_short: the query's point,
  std::vector<const std::int16_t*> short_rows;      // the nodes'
  std::vector<std::int32_t> products;               // and what they come to
  std::vector<Cand> pool;  // select: the candidates
  std::vector<std::uint32_t> kept;
  std::vector<std::uint32_t> pruned;
  std::vector<std::uint32_t> re_pool;  // reselect: the list and what joins it,
  std::vector<std::uint32_t> re_ids;   // those that can be linked,
  std::vector<double> re_dists;        // their distances
  std::vector<Cand> re_cands;
  void begin(std::size_t n) {
    if (stamp.size() < n) stamp.resize(n, 0u);
    if (++mark == 0) {
      std::fill(stamp.begin(), stamp.end(), static_cast<std::uint16_t>(0));
      mark = 1;
    }
  }
  bool visit(std::uint32_t id) {
    if (stamp[id] == mark) return false;
    stamp[id] = mark;
    return true;
  }
};

EcHnsw::Scratch& EcHnsw::scratch() {
  thread_local Scratch s;
  return s;
}

namespace {
constexpr double kDegToRad = kPi / 180.0;

/// The candidates of one thread's pruning, as the rules read them.
std::vector<PruneItem>& prune_items() {
  thread_local std::vector<PruneItem> items;
  return items;
}
}  // namespace

EcHnsw::EcHnsw(Space space, HnswParams params)
    : space_(std::move(space)), params_(params) {
  if (!(space_.manifold.kappa > 0.0)) throw std::invalid_argument("curvature kappa must be > 0");
  if (space_.manifold.dim == 0) throw std::invalid_argument("dimension must be > 0");
  if (params_.M < 2) params_.M = 2;
  if (params_.M_max0 < params_.M) params_.M_max0 = params_.M;
  if (params_.ef_construction < params_.M) params_.ef_construction = params_.M;
  if (params_.ef_search == 0) params_.ef_search = 1;
  if (params_.max_level < 0) params_.max_level = 0;
  prune_.gamma = params_.gamma;
  prune_.theta_min = params_.min_angle_deg * kDegToRad;
  prune_.mode = params_.prune_mode;
  prune_.backfill = params_.backfill;
  dim_ = space_.manifold.dim;
  stride0_ = params_.M_max0 + 1;
  if (params_.memory == 0) {
    // A limit for every index that sets none, in bytes: to see a program run with its spaces
    // mostly out of memory.
    const char* limit = std::getenv("SYNAPTIC_SPACE_MEMORY");
    if (limit != nullptr && *limit != '\0') params_.memory = static_cast<std::size_t>(std::strtoull(limit, nullptr, 10));
  }
  metric_ = std::make_shared<MidpointConformalMetric>(&space_);
  refresh_route();
  routers_.resize(kChannels);
}

EcHnsw::~EcHnsw() {
  take_arrivals();
  if (spill_ >= 0) ::close(spill_);
}

void EcHnsw::refresh_route() noexcept {
  route_ = nullptr;
  route_conformal_ = false;
  if (const auto* conformal = dynamic_cast<const MidpointConformalMetric*>(metric_.get())) {
    route_ = &conformal->space()->manifold;
    route_conformal_ = true;
  } else if (const auto* geodesic = dynamic_cast<const GeodesicMetric*>(metric_.get())) {
    route_ = &geodesic->manifold();
  }
}

void EcHnsw::set_field(const ConformalField& field) {
  settle();
  part_changed_ = true;
  space_.field = field;
  for (std::uint32_t id = 0; id < count_; ++id) {
    trim_now();
    set_omega(id, omega_at(id));
  }
  judge_all();
}

void EcHnsw::set_route_metric(std::shared_ptr<const IDistanceMetric> metric) {
  settle();
  metric_ = metric ? std::move(metric) : std::make_shared<MidpointConformalMetric>(&space_);
  refresh_route();
  judge_all();
}

void EcHnsw::judge_all() {
  for (std::size_t ch = 0; ch < routers_.size(); ++ch) {
    if (routers_[ch] != nullptr) judge(static_cast<int>(ch));
  }
}

// --- storage --------------------------------------------------------------------------------
std::vector<std::uint32_t> EcHnsw::links_of(std::uint32_t id) const {
  std::size_t count = 0;
  const std::uint32_t* list = links(id, &count);
  return std::vector<std::uint32_t>(list, list + count);
}

void EcHnsw::set_links(std::uint32_t id, const std::uint32_t* ids, std::size_t count) {
  if (count > params_.M_max0) throw std::length_error("more links than an entry has room for");
  std::uint32_t* block = block0_w(id);
  std::copy(ids, ids + count, block + 1);
  block[0] = static_cast<std::uint32_t>(count);
}

std::uint32_t EcHnsw::id_of(Label label) const {
  const std::size_t id = ids_.find(static_cast<std::size_t>(mix_key(label)), [&](std::size_t i) { return labels_[i] == label && !dead(static_cast<std::uint32_t>(i)); });
  return id == SlotTable::kNone ? kNone : static_cast<std::uint32_t>(id);
}

void EcHnsw::know_labels() {
  ids_.make(count_);
  for (std::size_t id = 0; id < count_; ++id) ids_.place(static_cast<std::size_t>(mix_key(labels_[id])), id);
}

std::uint32_t EcHnsw::add_node(Label label, const Vec& unit, double omega) {
  const std::uint32_t id = count_;
  if ((id & kInSpan) == 0) {
    slots_.push_back(std::make_unique<Slot>());
    slots_.back()->index = static_cast<std::uint32_t>(slots_.size() - 1);
    slots_.back()->span.store(new Span(dim_, stride0_), std::memory_order_release);
    if (params_.memory != 0) {
      slots_.back()->listed.store(1, std::memory_order_relaxed);
      resident_.push_back(static_cast<std::uint32_t>(slots_.size() - 1));
    }
  }
  ++count_;
  labels_.push_back(label);
  if (ids_.full(count_)) {
    know_labels();
  } else {
    ids_.place(static_cast<std::size_t>(mix_key(label)), id);
  }
  lies_in_.push_back(kNone);
  std::copy(unit.begin(), unit.end(), row(id));
  set_omega(id, omega);
  return id;
}

void EcHnsw::shrink_to(std::uint32_t kept) {
  // The ids past `kept` in its span hold nothing again, and the spans after it go.
  if ((kept & kInSpan) != 0) {
    Span& s = span_of(kept, true);
    for (std::uint32_t at = kept & kInSpan; at < kSpan; ++at) {
      s.nodes[at] = Node{};
      std::fill(s.coords.begin() + at * dim_, s.coords.begin() + (at + 1) * dim_, 0.0);
      std::fill(s.links0.begin() + at * stride0_, s.links0.begin() + (at + 1) * stride0_, 0u);
      s.omegas[at] = 0.0;
      s.dead[at] = 0;
      s.grade[at] = 0;
      s.dirty[at] = 0;
      if (!s.meets.empty()) s.meets[at].clear();
      if (!s.out.empty()) {
        s.out[at].clear();
        s.in[at].clear();
      }
    }
  }
  labels_.resize(kept);
  lies_in_.resize(kept);
  shorts_.resize(std::min<std::size_t>(shorts_.size(), (static_cast<std::size_t>(kept) + kSpan - 1) >> kSpanBits));
  slots_.resize((static_cast<std::size_t>(kept) + kSpan - 1) >> kSpanBits);
  take_arrivals();
  const std::size_t slots = slots_.size();
  resident_.erase(std::remove_if(resident_.begin(), resident_.end(), [slots](std::uint32_t s) { return s >= slots; }), resident_.end());
  clock_ = 0;
  count_ = kept;
}

double EcHnsw::omega_at(std::uint32_t id) const {
  thread_local Vec point;
  point.assign(row(id), row(id) + dim_);
  return space_.omega(point);
}

// --- distances ------------------------------------------------------------------------------
void EcHnsw::route_rows(const double* q, double omega_q, const double* const* rows, const double* omegas, std::size_t count,
                        double* out, double limit) const {
  if (count == 0) return;
  if (route_ != nullptr) {
    // What GeodesicMetric::distances_cached and MidpointConformalMetric::distances_cached
    // compute, on the rows themselves.
    measure(*route_, q, dim_, rows, count, 1.0 / std::sqrt(route_->kappa), route_conformal_ ? omegas : nullptr, omega_q, out,
            limit);
    return;
  }
  Scratch& s = scratch();
  s.query.assign(q, q + dim_);
  if (s.views.size() < count) s.views.resize(count);
  s.points.resize(count);
  for (std::size_t j = 0; j < count; ++j) {
    s.views[j].assign(rows[j], rows[j] + dim_);
    s.points[j] = &s.views[j];
  }
  metric_->distances_cached(s.query, omega_q, s.points.data(), omegas, count, out);
}

double EcHnsw::dist_query(const double* q, double omega_q, std::uint32_t id, Counters& c) const {
  if (route_ != nullptr) {  // a batch of one: the digits of distance_cached
    double out = 0.0;
    dist_batch(q, omega_q, &id, 1, &out, c);
    return out;
  }
  ++c.evals;
  Scratch& s = scratch();
  s.query.assign(q, q + dim_);
  if (s.views.empty()) s.views.resize(1);
  s.views[0].assign(row(id), row(id) + dim_);
  return metric_->distance_cached(s.query, omega_q, s.views[0], omega_of(id));
}

void EcHnsw::dist_batch(const double* q, double omega_q, const std::uint32_t* ids, std::size_t count, double* out,
                        Counters& c, double limit) const {
  c.evals += count;
  Scratch& s = scratch();
  s.rows.resize(count);
  s.omegas.resize(count);
  for (std::size_t j = 0; j < count; ++j) {
    s.rows[j] = row(ids[j]);
    s.omegas[j] = omega_of(ids[j]);
  }
  route_rows(q, omega_q, s.rows.data(), s.omegas.data(), count, out, limit);
}

// --- the ways of those with one tag ------------------------------------------------------------
struct EcHnsw::OwnWays {
  std::atomic<std::size_t> looks{0};  ///< searches that asked for the tag since they were last there
  std::atomic<bool> made{false};
  std::vector<std::uint32_t> ids;     ///< the entries
  SlotTable at;                       ///< their places in `ids`
  std::vector<std::uint32_t> lists;   ///< `room` links for each, and how many there are
  std::vector<std::uint32_t> counts;
  std::size_t room = 0;
  std::unique_ptr<Router> router;
  bool closes = false;                ///< a search is to go to the end by the spheres
  // What changed since: those that are no longer where they were, sorted, and those that came, which a search compares one by one.
  std::vector<std::uint32_t> gone;
  std::vector<std::uint32_t> came;

  bool has(std::uint32_t id) const { return gone.empty() || !std::binary_search(gone.begin(), gone.end(), id); }
  std::size_t place(std::uint32_t id) const {
    return at.find(mix_hash(id), [&](std::size_t k) { return ids[k] == id; });
  }
  const std::uint32_t* links(std::uint32_t id, std::size_t* count) const {
    const std::size_t k = place(id);
    *count = counts[k];
    return &lists[k * room];
  }
  std::size_t bytes() const {
    return sizeof(*this) + (ids.capacity() + lists.capacity() + counts.capacity() + gone.capacity() + came.capacity()) * sizeof(std::uint32_t) +
           at.bytes() + (router != nullptr ? router->bytes() : 0);
  }
  /// Nothing of them is left: they are to be made anew.
  void drop() {
    made.store(false, std::memory_order_relaxed);
    looks.store(0, std::memory_order_relaxed);
    std::vector<std::uint32_t>().swap(ids);
    std::vector<std::uint32_t>().swap(lists);
    std::vector<std::uint32_t>().swap(counts);
    gone.clear();
    came.clear();
    at.clear();
    router.reset();
  }
  /// Too much has changed for a search to look at it one by one.
  void drop_when_old() {
    if (gone.size() + came.size() > std::min<std::size_t>(kChanged, ids.size() / 16)) drop();
  }
  static constexpr std::size_t kChanged = 256;
  static std::size_t mix_hash(std::uint32_t id) { return static_cast<std::size_t>(Rng::mix(id, 0)); }
};

void EcHnsw::OwnWaysGone::operator()(OwnWays* own) const noexcept { delete own; }

const EcHnsw::OwnWays* EcHnsw::own_ways(std::size_t ch, std::uint32_t tag, bool alone) const {
  const auto found = own_ways_.find(own_key(ch, tag));
  if (found == own_ways_.end()) return nullptr;
  OwnWays& own = *found->second;
  if (own.made.load(std::memory_order_acquire)) return &own;
  // To make them takes as long as a search by the spheres and links of all saves in so many.
  if (own.looks.fetch_add(1, std::memory_order_relaxed) < tag_members_[tag].size() / 8 || !alone) return nullptr;
  bool others = false;
  if (!linking_.compare_exchange_strong(others, true, std::memory_order_acq_rel)) return nullptr;  // another thread makes links
  const struct Done {
    std::atomic<bool>& linking;
    ~Done() { linking.store(false, std::memory_order_release); }
  } done{linking_};
  if (!own.made.load(std::memory_order_acquire)) const_cast<EcHnsw*>(this)->make_own_ways(ch, tag, own);
  return own.made.load(std::memory_order_acquire) ? &own : nullptr;
}

void EcHnsw::make_own_ways(std::size_t ch, std::uint32_t tag, OwnWays& own) {
  own.drop();
  for (const std::uint32_t id : tag_members_[tag]) {
    if (lies_in_[id] != kNone && static_cast<std::size_t>(channel_of(id)) == ch) own.ids.push_back(id);
  }
  std::sort(own.ids.begin(), own.ids.end());
  own.at.make(own.ids.size());
  for (std::size_t k = 0; k < own.ids.size(); ++k) own.at.place(OwnWays::mix_hash(own.ids[k]), k);
  own.room = params_.M_max0;
  Router::Dividing all;
  all.entries = own.ids;
  const Router::At at = [this](std::uint32_t e) { return std::as_const(*this).row(e); };
  const unsigned threads = waiting_threads_ == 0 ? std::clamp(std::thread::hardware_concurrency(), 1u, 16u) : waiting_threads_;
  Steps steps = link_among(own.ids, Rng::mix(Rng::mix(params_.seed, ch), tag), own.lists, own.counts);
  (void)steps.go_on(std::numeric_limits<std::size_t>::max(),
                    [&](std::size_t n, const std::function<void(std::size_t)>& body) { parallel_for(n, threads, body); }, [] { return true; });
  for (std::size_t k = 0; k < own.ids.size(); ++k) {
    for (std::uint32_t j = 0; j < own.counts[k]; ++j) own.lists[k * own.room + j] = own.ids[own.lists[k * own.room + j]];
  }
  own.router = std::make_unique<Router>(new_router()->grow(all, at));
  own.closes = judge_router(*own.router);
  own.made.store(true, std::memory_order_release);
}

void EcHnsw::own_came(std::uint32_t id, std::uint32_t tag) {
  const auto found = own_ways_.find(own_key(static_cast<std::size_t>(channel_of(id)), tag));
  if (found == own_ways_.end() || !found->second->made.load(std::memory_order_relaxed)) return;
  found->second->came.push_back(id);
  found->second->drop_when_old();
}

void EcHnsw::own_gone(std::uint32_t id, std::uint32_t tag) {
  const auto found = own_ways_.find(own_key(static_cast<std::size_t>(channel_of(id)), tag));
  if (found == own_ways_.end() || !found->second->made.load(std::memory_order_relaxed)) return;
  OwnWays& own = *found->second;
  if (std::erase(own.came, id) != 0) return;
  const auto at = std::lower_bound(own.gone.begin(), own.gone.end(), id);
  if (at == own.gone.end() || *at != id) own.gone.insert(at, id);
  own.drop_when_old();
}

void EcHnsw::drop_own_ways(const std::function<bool(std::size_t, std::uint32_t)>& which, bool for_good) {
  for (auto at = own_ways_.begin(); at != own_ways_.end();) {
    const bool it = which(static_cast<std::size_t>(at->first >> 32), static_cast<std::uint32_t>(at->first));
    if (it) at->second->drop();
    at = it && for_good ? own_ways_.erase(at) : std::next(at);
  }
}

void EcHnsw::search_own(const double* q, double omega_q, std::size_t k, std::size_t width, double within, const OwnWays& own, bool shorts, Counters& c,
                        Counters& by_spheres, bool* all, std::vector<Cand>& out) const {
  const std::size_t most = own.closes ? std::max(kThrough, kEachWanted * k) : std::min(kThrough, own.ids.size() / 4);
  const bool closed = through_spheres(q, omega_q, *own.router, k, within, kNone, most, c, out, !own.closes);
  by_spheres = c;
  *all = closed && own.gone.empty();
  if (!*all && !(shorts && search_short(q, omega_q, out, width + width / 2, c, out, &own))) {
    search_layer(q, omega_q, out, width + width / 2, c, kNone, out, &own);
  }
  std::erase_if(out, [&](const Cand& one) { return !own.has(one.id); });  // the nearest seen is given where there is none
  if (own.came.empty()) return;
  std::vector<double> dists(own.came.size());
  dist_batch(q, omega_q, own.came.data(), own.came.size(), dists.data(), c);
  for (std::size_t j = 0; j < dists.size(); ++j) out.push_back(Cand{dists[j], own.came[j]});
  std::sort(out.begin(), out.end());
  if (out.size() > std::max(k, width)) out.resize(std::max(k, width));
}

// --- the search of one layer, the choice of links -------------------------------------------
namespace {
constexpr std::size_t kScanChunk = 4096;  // nodes per batch of distance kernels in a scan
}  // namespace

void EcHnsw::search_layer(const double* q, double omega_q, const std::vector<Cand>& entries, std::size_t ef, Counters& c,
                          std::uint32_t exclude, std::vector<Cand>& out, const OwnWays* own) const {
  Scratch& s = scratch();
  s.begin(count_);
  std::vector<Cand>& open = s.open;  // closest first
  std::vector<Cand>& best = s.best;  // farthest live result on top
  open.clear();
  best.clear();
  const std::greater<Cand> closer;
  Cand fallback{std::numeric_limits<double>::infinity(), kNone};
  const auto offer = [&](const Cand& cand) {
    open.push_back(cand);
    std::push_heap(open.begin(), open.end(), closer);
    if (cand < fallback) fallback = cand;
    if (own != nullptr ? own->has(cand.id) : !dead(cand.id) && cand.id != exclude) {
      best.push_back(cand);
      std::push_heap(best.begin(), best.end());
      if (best.size() > ef) {
        std::pop_heap(best.begin(), best.end());
        best.pop_back();
      }
    }
  };
  for (const Cand& e : entries) {
    if (s.visit(e.id)) offer(e);
  }
  const std::size_t point_bytes = dim_ * sizeof(double);
  while (!open.empty()) {
    const Cand cur = open.front();
    if (best.size() >= ef && cur.dist > best.front().dist) break;
    std::pop_heap(open.begin(), open.end(), closer);
    open.pop_back();
    ++c.hops;
    // The neighbours not seen yet, their points asked into the cache as they are found, their
    // distances in one batch, then offered in order.
    std::size_t count = 0;
    const std::uint32_t* list = own != nullptr ? own->links(cur.id, &count) : links(cur.id, &count);
    if (s.ids.size() < count) s.ids.resize(count);
    std::uint32_t* fresh = s.ids.data();
    std::uint16_t* stamp = s.stamp.data();
    const std::uint16_t mark = s.mark;
    std::size_t found = 0;
    for (std::size_t j = 0; j < count; ++j) {
      const std::uint32_t n = list[j];
      if (stamp[n] != mark) {
        stamp[n] = mark;
        fresh[found++] = n;
        math::prefetch(row(n), point_bytes);
      }
    }
    if (found == 0) continue;
    if (s.dists.size() < found) s.dists.resize(found);
    // With the results full, only what comes under the farthest of them is offered.
    const double limit = best.size() >= ef ? best.front().dist : std::numeric_limits<double>::infinity();
    dist_batch(q, omega_q, fresh, found, s.dists.data(), c, limit);
    for (std::size_t j = 0; j < found; ++j) {
      const double d = s.dists[j];
      if (best.size() < ef || d < best.front().dist) offer(Cand{d, fresh[j]});
    }
  }
  // Ascending, the order of the heap's pops; written after `entries` was read (it may be out).
  std::sort_heap(best.begin(), best.end());
  out.assign(best.begin(), best.end());
  // Nothing live was reachable: hand back the closest node seen so that a
  // descent can continue through tombstones.
  if (out.empty() && fallback.id != kNone) out.push_back(fallback);
}

void EcHnsw::shorten(std::uint32_t id) {
  if (static_cast<std::size_t>(channel_of(id)) >= kChannels) return;  // the entries of a loaded part stay closed
  if (params_.memory != 0) {
    shorts_whole_ = false;
    return;
  }
  const std::size_t span = id >> kSpanBits;
  if (shorts_.size() <= span) shorts_.resize(span + 1);
  const std::size_t n = short_dim();
  if (shorts_[span] == nullptr) shorts_[span] = std::make_unique<std::int16_t[]>(kSpan * n);
  const double* at = std::as_const(*this).row(id);
  std::int16_t* to = &shorts_[span][(id & (kSpan - 1)) * n];
  for (std::size_t i = 0; i < dim_; ++i) to[i] = static_cast<std::int16_t>(std::lround(at[i] * math::kShort));
}

bool EcHnsw::by_shorts(std::size_t ch) const {
  return shorts_whole_ && params_.memory == 0 && ch < kChannels && route_ != nullptr && route_->backend == nullptr &&
         (!route_conformal_ || space_.field.anchors().empty());
}

bool EcHnsw::search_short(const double* q, double omega_q, const std::vector<Cand>& entries, std::size_t ef, Counters& c, std::vector<Cand>& out,
                          const OwnWays* own) const {
  Scratch& s = scratch();
  s.begin(count_);
  const std::size_t n = short_dim();
  s.query_short.assign(n, 0);
  for (std::size_t i = 0; i < dim_; ++i) s.query_short[i] = static_cast<std::int16_t>(std::lround(q[i] * math::kShort));
  const bool elliptic = route_->model == Model::Elliptic;
  // The farther, the more: less the product, which for a point and its opposite is one where they are one.
  const auto measure_short = [&](const std::uint32_t* ids, std::size_t count) {
    if (s.short_rows.size() < count) {
      s.short_rows.resize(count);
      s.products.resize(count);
    }
    for (std::size_t j = 0; j < count; ++j) s.short_rows[j] = short_row(ids[j]);
    math::dot_short(s.query_short.data(), n, s.short_rows.data(), count, s.products.data());
    if (s.dists.size() < count) s.dists.resize(count);
    for (std::size_t j = 0; j < count; ++j) s.dists[j] = -static_cast<double>(elliptic ? std::abs(s.products[j]) : s.products[j]);
    c.evals += count;
  };
  std::vector<Cand>& open = s.open;  // closest first
  std::vector<Cand>& best = s.best;  // farthest live result on top
  open.clear();
  best.clear();
  const std::greater<Cand> closer;
  const auto offer = [&](const Cand& cand) {
    open.push_back(cand);
    std::push_heap(open.begin(), open.end(), closer);
    if (own != nullptr ? !own->has(cand.id) : dead(cand.id)) return;
    best.push_back(cand);
    std::push_heap(best.begin(), best.end());
    if (best.size() > ef) {
      std::pop_heap(best.begin(), best.end());
      best.pop_back();
    }
  };
  std::vector<std::uint32_t>& ids = s.ids;
  ids.clear();
  for (const Cand& e : entries) {
    if (s.visit(e.id)) ids.push_back(e.id);
  }
  measure_short(ids.data(), ids.size());
  for (std::size_t j = 0; j < ids.size(); ++j) offer(Cand{s.dists[j], ids[j]});
  while (!open.empty()) {
    const Cand cur = open.front();
    if (best.size() >= ef && cur.dist > best.front().dist) break;
    std::pop_heap(open.begin(), open.end(), closer);
    open.pop_back();
    ++c.hops;
    std::size_t count = 0;
    const std::uint32_t* list = own != nullptr ? own->links(cur.id, &count) : links(cur.id, &count);
    if (ids.size() < count) ids.resize(count);
    std::size_t found = 0;
    for (std::size_t j = 0; j < count; ++j) {
      if (!s.visit(list[j])) continue;
      ids[found++] = list[j];
      math::prefetch(short_row(list[j]), n * sizeof(std::int16_t));
    }
    if (found == 0) continue;
    measure_short(ids.data(), found);
    for (std::size_t j = 0; j < found; ++j) {
      const double d = s.dists[j];
      if (best.size() < ef || d < best.front().dist) offer(Cand{d, ids[j]});
    }
  }
  if (best.empty()) return false;
  // Within about a fiftieth of a radian the last digit of a product in short tells no more which of two is nearer.
  constexpr double kClose = 0.9998 * math::kShort * math::kShort;
  const bool apart = best.size() < ef || -best.front().dist < kClose;
  ids.clear();
  for (const Cand& one : best) ids.push_back(one.id);
  if (s.dists.size() < ids.size()) s.dists.resize(ids.size());
  dist_batch(q, omega_q, ids.data(), ids.size(), s.dists.data(), c);
  for (std::size_t j = 0; j < ids.size(); ++j) best[j].dist = s.dists[j];
  std::sort(best.begin(), best.end());
  out.assign(best.begin(), best.end());
  return apart;
}

std::vector<std::uint32_t> EcHnsw::select(std::uint32_t self, const double* q, double omega_q,
                                          const std::vector<Cand>& candidates) const {
  Scratch& s = scratch();
  std::vector<Cand>& pool = s.pool;
  pool.clear();
  for (const Cand& cand : candidates) {
    if (cand.id == self || dead(cand.id)) continue;
    pool.push_back(cand);
  }
  // prune_neighbors' rules, on the nodes' rows: by distance (then id), the conformal
  // diversity and the angle of each against those kept, then the backfill. The results of a
  // search come in that order already.
  if (!std::is_sorted(pool.begin(), pool.end())) std::sort(pool.begin(), pool.end());
  std::vector<PruneItem>& items = prune_items();
  items.resize(pool.size());
  for (std::size_t i = 0; i < pool.size(); ++i) items[i] = PruneItem{pool[i].id, omega_of(pool[i].id), pool[i].dist};
  const auto distances = [&](std::size_t e, const std::uint32_t* to, std::size_t k, double limit, double* out) {
    const double* rows[math::kGridTile];
    double omegas[math::kGridTile];
    for (std::size_t j = 0; j < k; ++j) {
      rows[j] = row(items[to[j]].id);
      omegas[j] = items[to[j]].omega;
    }
    route_rows(row(items[e].id), items[e].omega, rows, omegas, k, out, limit);
  };
  const auto separation = [&](std::size_t e, std::size_t r) {
    const double* u = row(items[e].id);
    const double* v = row(items[r].id);
    if (prune_.mode == PruneAngleMode::PointSeparation) {
      double angle = 0.0;
      measure(space_.manifold, u, dim_, &v, 1, 1.0, nullptr, 0.0, &angle);  // Manifold::angle
      return angle;
    }
    return space_.manifold.vertex_angle(Vec(u, u + dim_), Vec(q, q + dim_), Vec(v, v + dim_));
  };
  prune_sorted(prune_, omega_q, items.data(), items.size(), params_.M_max0, distances, separation, s.kept, s.pruned);
  std::vector<std::uint32_t> out(s.kept.size());
  for (std::size_t i = 0; i < s.kept.size(); ++i) out[i] = items[s.kept[i]].id;
  return out;
}

void EcHnsw::choose_again(std::uint32_t id, const std::uint32_t* extra, std::size_t extra_count) {
  Scratch& s = scratch();
  std::size_t count = 0;
  const std::uint32_t* list = links(id, &count);
  std::vector<std::uint32_t>& pool = s.re_pool;
  pool.assign(list, list + count);
  pool.insert(pool.end(), extra, extra + extra_count);
  std::sort(pool.begin(), pool.end());
  pool.erase(std::unique(pool.begin(), pool.end()), pool.end());
  std::vector<std::uint32_t>& ids = s.re_ids;
  ids.clear();
  for (const std::uint32_t other : pool) {
    if (other == id || dead(other)) continue;
    ids.push_back(other);
  }
  std::vector<double>& dists = s.re_dists;
  dists.resize(ids.size());
  Counters unused;
  dist_batch(row(id), omega_of(id), ids.data(), ids.size(), dists.data(), unused);
  std::vector<Cand>& candidates = s.re_cands;
  candidates.clear();
  for (std::size_t j = 0; j < ids.size(); ++j) candidates.push_back(Cand{dists[j], ids[j]});
  const std::vector<std::uint32_t> chosen = select(id, row(id), omega_of(id), candidates);
  set_links(id, chosen.data(), chosen.size());
}

void EcHnsw::reselect(std::uint32_t id, const std::uint32_t* extra, std::size_t extra_count) {
  choose_again(id, extra, extra_count);
  touch(id, kDirtyLinks);
}

bool EcHnsw::link_back(std::uint32_t other, std::uint32_t id) {
  std::size_t count = 0;
  const std::uint32_t* list = links(other, &count);
  if (std::find(list, list + count, id) != list + count) return false;
  if (count < params_.M_max0) {
    std::uint32_t* block = block0_w(other);
    block[1 + count] = id;
    block[0] = static_cast<std::uint32_t>(count + 1);
  } else {
    // A full list: chosen again from itself and the new node.
    choose_again(other, &id, 1);
  }
  return true;
}

void EcHnsw::link(std::uint32_t id, const std::vector<std::uint32_t>& selected) {
  set_links(id, selected.data(), selected.size());
  touch(id, kDirtyLinks);
  for (const std::uint32_t other : selected) {
    if (link_back(other, id)) touch(other, kDirtyLinks);
  }
}

void EcHnsw::connect(std::uint32_t id) {
  const double* q = row(id);  // coords_ does not grow while the node is linked
  const double omega_q = omega_of(id);
  Counters c;
  std::vector<Cand> near;
  (void)through_spheres(q, omega_q, *routers_[static_cast<std::size_t>(channel_of(id))], kSeeds, std::numeric_limits<double>::infinity(), kNone, kFirst, c, near);
  std::vector<Cand> found;
  search_layer(q, omega_q, near, params_.ef_construction, c, id, found);
  link(id, select(id, q, omega_q, found));
}

void EcHnsw::connect_new(std::uint32_t id) {
  const auto& router = routers_[static_cast<std::size_t>(channel_of(id))];
  if (router != nullptr && !router->empty()) connect(id);
  route(id);
}

void EcHnsw::link_new(std::uint32_t id, bool wait) {
  ++live_;
  ++clive_[static_cast<std::size_t>(channel_of(id))];
  if (wait) {
    waiting_.push_back(id);
    own_links_.making.reset();  // begun without it
    if (own_links_.state.load(std::memory_order_relaxed) != kSome) own_links_.state.store(kWaiting, std::memory_order_release);
  } else {
    settle(group_of(id));  // of an index that was loaded
    connect_new(id);
  }
}

// --- the routers ------------------------------------------------------------------------------
std::unique_ptr<Router> EcHnsw::new_router() const { return std::make_unique<Router>(dim_, space_.manifold.model == Model::Elliptic, params_.max_level); }

void EcHnsw::route(std::uint32_t id) {
  if (lies_in_[id] != kNone) return;
  const int ch = channel_of(id);
  auto& router = routers_[static_cast<std::size_t>(ch)];
  if (router == nullptr) router = new_router();
  shorten(id);
  router->add(
      id, [this](std::uint32_t e) { return std::as_const(*this).row(e); },
      [this](std::uint32_t e, const std::function<void(std::uint32_t)>& tell) {
        for (const std::uint32_t t : node(e).tags) tell(t);
      },
      lies_in_);
  if (!own_ways_.empty()) {
    for (const std::uint32_t t : node(id).tags) own_came(id, t);
  }
  if (router->spheres()[0].size >= 2 * router->judged(kNone).at) judge(ch);
}

void EcHnsw::unroute(std::uint32_t id) {
  const auto& router = routers_[static_cast<std::size_t>(channel_of(id))];
  if (!own_ways_.empty() && lies_in_[id] != kNone) {
    for (const std::uint32_t t : node(id).tags) own_gone(id, t);
  }
  if (router != nullptr) router->remove(id, lies_in_);
}

void EcHnsw::route_tag(std::uint32_t tag) {
  for (const auto& router : routers_) {
    if (router != nullptr) router->know(tag);
  }
  for (const std::uint32_t id : tag_members_[tag]) {
    if (lies_in_[id] != kNone) routers_[static_cast<std::size_t>(channel_of(id))]->mark(tag, lies_in_[id]);
  }
  for (std::size_t ch = 0; ch < routers_.size(); ++ch) {
    if (routers_[ch] != nullptr) judge(static_cast<int>(ch), tag);
  }
}

std::size_t EcHnsw::most_through(std::uint32_t tag) const {
  // All that have a tag may be compared instead, each in half the time; and few of what a sphere holds may have it.
  return tag == kNone ? kThrough : std::min(kThrough / 2, tag_members_[tag].size() / 2);
}

bool EcHnsw::judge_router(const Router& router) const {
  constexpr std::size_t kAsked = 16;
  constexpr std::size_t kNearest = 10;
  const auto& spheres = router.spheres();
  std::size_t closed = 0;
  std::vector<Cand> near;
  for (std::size_t k = 0; k < kAsked; ++k) {
    // Down to one of its entries, by how many each sphere holds, so that all are asked alike.
    std::uint64_t left = (2 * k + 1) * std::uint64_t{spheres[0].size} / (2 * kAsked);
    std::uint32_t s = 0;
    while (spheres[s].divided) {
      std::size_t part = 0;
      while (left >= spheres[spheres[s].in[part]].size) left -= spheres[spheres[s].in[part++]].size;
      s = spheres[s].in[part];
    }
    const std::uint32_t id = spheres[s].in[static_cast<std::size_t>(left)];
    Counters c;
    if (through_spheres(row(id), omega_of(id), router, kNearest, std::numeric_limits<double>::infinity(), kNone, kThrough, c, near)) ++closed;
  }
  return 2 * closed >= kAsked;
}

void EcHnsw::judge(int ch, std::uint32_t tag) {
  Router& router = *routers_[static_cast<std::size_t>(ch)];
  Router::Judged& judged = router.judged(tag);
  judged.at = tag == kNone ? router.spheres()[0].size : tag_members_[tag].size();
  judged.closes = false;
  // With a memory limit what a search opens may have to be read back: along the links it is less.
  if (router.empty() || params_.memory != 0 || least_stretch(1.0) == 0.0) return;
  if (tag == kNone) {
    judged.closes = judge_router(router);
    for (const std::uint32_t t : router.known_tags()) judge(ch, t);
    return;
  }
  constexpr std::size_t kAsked = 16;
  constexpr std::size_t kNearest = 10;
  std::size_t asked = 0;
  std::size_t closed = 0;
  std::vector<Cand> near;
  for (std::size_t k = 0; k < kAsked; ++k) {
    const std::uint32_t id = tag_members_[tag][(2 * k + 1) * tag_members_[tag].size() / (2 * kAsked)];
    if (lies_in_[id] == kNone || channel_of(id) != ch) continue;
    Counters c;
    ++asked;
    if (through_spheres(row(id), omega_of(id), router, kNearest, std::numeric_limits<double>::infinity(), tag, most_through(tag), c,
                        near)) {
      ++closed;
    }
  }
  judged.closes = asked > 0 && 2 * closed >= asked;
  const std::uint64_t key = own_key(static_cast<std::size_t>(ch), tag);
  // Where most have it, the ways of all do as well.
  if (judged.closes || asked == 0 || prune_.theta_min > 0.0 || 4 * judged.at > 3 * clive_[static_cast<std::size_t>(ch)]) {
    own_ways_.erase(key);
  } else if (own_ways_.count(key) == 0) {
    own_ways_.emplace(key, new OwnWays);
  }
}

void EcHnsw::know_tags(int ch) {
  Router& its = *routers_[static_cast<std::size_t>(ch)];
  for (std::uint32_t t = 0; t < tag_members_.size(); ++t) {
    if (tag_members_[t].size() < Router::kCommon) continue;
    its.know(t);
    for (const std::uint32_t id : tag_members_[t]) {
      if (lies_in_[id] != kNone && channel_of(id) == ch) its.mark(t, lies_in_[id]);
    }
  }
}

Steps EcHnsw::arrange(int ch, const std::vector<std::uint32_t>& but) {
  auto router = new_router();
  const Router::At at = [this](std::uint32_t e) { return std::as_const(*this).row(e); };
  Router::Dividing all;
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (channel_of(id) != ch) continue;
    shorten(id);  // of one removed too, as links may lead past it
    if (!dead(id) && !std::binary_search(but.begin(), but.end(), id)) all.entries.push_back(id);
  }
  std::vector<Router::Dividing> large;
  std::vector<Router::Dividing> small;
  (all.entries.size() > Router::kLarge && params_.max_level > 0 ? large : small).push_back(std::move(all));
  constexpr std::size_t kMany = 1024;
  while (!large.empty()) {
    const std::function<void(std::size_t)> begin = [&](std::size_t k) { router->begin(large[k], at); };
    co_await Pieces{large.size(), begin};
    std::vector<std::pair<std::size_t, std::size_t>> runs;
    for (std::size_t k = 0; k < large.size(); ++k) {
      for (std::size_t from = 0; from < large[k].entries.size(); from += kMany) runs.emplace_back(k, from);
    }
    const std::function<void(std::size_t)> place = [&](std::size_t r) {
      Router::Dividing& d = large[runs[r].first];
      router->place(d, runs[r].second, std::min(d.entries.size(), runs[r].second + kMany), at);
    };
    co_await Pieces{runs.size(), place};
    std::vector<Router::Dividing> more;
    for (Router::Dividing& d : large) router->finish(d, more, small);
    large = std::move(more);
  }
  std::vector<std::unique_ptr<Router>> grown(small.size());
  const std::function<void(std::size_t)> grow = [&](std::size_t k) { grown[k] = std::make_unique<Router>(router->grow(small[k], at)); };
  co_await Pieces{small.size(), grow};
  for (std::size_t k = 0; k < small.size(); ++k) router->put_in(small[k], std::move(*grown[k]));
  router->each_leaf([&](std::uint32_t s, const std::vector<std::uint32_t>& in) {
    for (const std::uint32_t id : in) lies_in_[id] = s;
  });
  routers_[static_cast<std::size_t>(ch)] = std::move(router);
  drop_own_ways([ch](std::size_t its, std::uint32_t) { return its == static_cast<std::size_t>(ch); }, false);
  know_tags(ch);
  const std::function<void(std::size_t)> ask = [&](std::size_t) { judge(ch); };
  co_await Pieces{1, ask};
}

double EcHnsw::least_stretch(double omega_q) const {
  if (route_ == nullptr) return 0.0;  // a metric of the program's own may put anything anywhere
  // d_EC is d_E times the mean of the two Omegas; a little less, for what rounding takes away.
  double least_omega = space_.field.omega0();
  for (const Anchor& a : space_.field.anchors()) least_omega += std::min(a.w, 0.0);
  least_omega = std::max(least_omega * space_.field.zoom(), 0.0);
  return (1.0 - 1e-9) * (route_conformal_ ? 0.5 * (omega_q + least_omega) : 1.0);
}

bool EcHnsw::through_spheres(const double* q, double omega_q, const Router& router, std::size_t k, double within, std::uint32_t tag, std::size_t most,
                             Counters& c, std::vector<Cand>& out, bool unsure) const {
  const std::vector<Router::Sphere>& spheres = router.spheres();
  const std::uint8_t* with = tag == kNone ? nullptr : router.with(tag);
  // How near anything in a sphere can be: the way to its centre less its radius; a little less, as near 0 an angle has half the
  // digits of its cosine.
  const double stretch = least_stretch(omega_q) / std::sqrt(space_.manifold.kappa);
  Scratch& s = scratch();
  std::vector<Ahead>& ahead = s.ahead;  // a heap: the one to open next on top
  std::vector<Cand>& best = s.best;     // a heap: the farthest on top
  ahead.assign(1, Ahead{0.0, 0.0, 0});
  best.clear();
  const std::uint64_t before = c.evals;
  const auto farthest = [&] { return best.size() < k ? within : std::min(within, best.front().dist); };
  double away[Router::kParts];
  bool all = true;
  std::size_t look = kFirst;
  while (!ahead.empty()) {
    const Ahead next = ahead.front();
    if (next.least > farthest()) {  // those behind it may be worth a look yet, as they are not in the order of what they can hold
      std::pop_heap(ahead.begin(), ahead.end());
      ahead.pop_back();
      continue;
    }
    if (unsure && c.evals - before >= look && best.size() == k) {
      // How much is left to look at, by what was found so far; of a sphere that is divided a part.
      constexpr std::size_t kLooked = 16;
      look *= 2;
      std::size_t left = 0;
      const double bound = farthest();
      for (const Ahead& a : ahead) {
        if (a.least > bound) continue;
        const std::size_t size = spheres[a.sphere].size;
        left += spheres[a.sphere].divided ? Router::kParts + size / kLooked : size;
      }
      if (left > most - std::min<std::size_t>(most, c.evals - before)) {
        all = false;
        break;
      }
    }
    if (c.evals - before >= most && !best.empty()) {
      all = false;
      break;
    }
    std::pop_heap(ahead.begin(), ahead.end());
    ahead.pop_back();
    ++c.hops;
    const Router::Sphere& sphere = spheres[next.sphere];
    if (sphere.divided) {
      router.angles(q, sphere, away);
      c.evals += sphere.in.size();
      const double bound = farthest();
      for (std::size_t i = 0; i < sphere.in.size(); ++i) {
        const std::uint32_t in = sphere.in[i];
        if (spheres[in].size == 0 || (with != nullptr && with[in] == 0)) continue;
        const double least = std::max(0.0, away[i] - spheres[in].radius - 1e-7);
        if (least * stretch > bound) continue;
        // First what is nearest, by its middle and by its edge alike.
        ahead.push_back(Ahead{away[i] + least, least * stretch, in});
        std::push_heap(ahead.begin(), ahead.end());
      }
      continue;
    }
    std::size_t count = 0;
    if (s.ids.size() < sphere.in.size()) s.ids.resize(sphere.in.size());
    for (const std::uint32_t id : sphere.in) {
      if (tag != kNone && !has_tag(id, tag)) continue;
      s.ids[count++] = id;
      math::prefetch(row(id), dim_ * sizeof(double));
    }
    if (s.dists.size() < count) s.dists.resize(count);
    const double limit = best.size() < k ? std::numeric_limits<double>::infinity()
                                         : std::nextafter(best.front().dist, std::numeric_limits<double>::infinity());
    dist_batch(q, omega_q, s.ids.data(), count, s.dists.data(), c, limit);
    for (std::size_t j = 0; j < count; ++j) {
      const Cand cand{s.dists[j], s.ids[j]};
      if (best.size() == k) {
        if (!(cand < best.front())) continue;
        std::pop_heap(best.begin(), best.end());
        best.pop_back();
      }
      best.push_back(cand);
      std::push_heap(best.begin(), best.end());
    }
  }
  std::sort_heap(best.begin(), best.end());
  out.assign(best.begin(), best.end());
  return all;
}

// --- many entries linked together -------------------------------------------------------------
bool EcHnsw::expect(unsigned threads) {
  if (waiting_.empty()) {
    // Not with a memory limit, as all points are read; nor by a metric or a rule of links that link_all does not know.
    if (params_.memory != 0 || route_ == nullptr || prune_.theta_min > 0.0) return false;
  }
  waiting_threads_ = threads;
  return true;
}

struct EcHnsw::Making {
  Steps steps;
};

void EcHnsw::MakingGone::operator()(Making* making) const noexcept { delete making; }

bool EcHnsw::make_links(std::size_t group, unsigned threads, const std::function<bool()>& more) {
  auto& making = links_of_group(group).making;
  if (making == nullptr) making.reset(new Making{group == 0 ? link_those(waiting_) : link_part(group)});
  if (threads == 0) threads = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
  const auto run = [&](std::size_t n, const std::function<void(std::size_t)>& body) { parallel_for(n, threads, body); };
  try {
    // As much at a time as keeps the threads busy, but no more than that between two looks at `more`.
    if (!making->steps.go_on(more ? (threads > 1 ? 4 * std::size_t{threads} : 1) : std::numeric_limits<std::size_t>::max(), run,
                             [&] { return !more || more(); })) {
      return false;
    }
  } catch (...) {
    making.reset();
    throw;
  }
  making.reset();
  if (group == 0) std::vector<std::uint32_t>().swap(waiting_);
  return true;
}

bool EcHnsw::link_some(unsigned threads, const std::function<bool()>& more) {
  bool all = true;
  for (std::size_t group = 0; group <= parts_.size(); ++group) {
    auto& state = links_of_group(group).state;
    if (state.load(std::memory_order_acquire) == kLinked) continue;
    state.store(kSome, std::memory_order_release);  // of all of them, before the first is linked
    all = false;
  }
  for (std::size_t group = 0; !all && group <= parts_.size(); ++group) {
    auto& state = links_of_group(group).state;
    if (state.load(std::memory_order_acquire) == kLinked) continue;
    if (!more() || !make_links(group, threads, more)) return false;
    state.store(kLinked, std::memory_order_release);
  }
  return true;
}

void EcHnsw::link_waiting(std::size_t group) const {
  auto& state = links_of_group(group).state;
  Backoff backoff;
  for (bool others = false; !linking_.compare_exchange_strong(others, true, std::memory_order_acq_rel); others = false) {
    if (state.load(std::memory_order_acquire) == kLinked) return;
    backoff.pause();  // another thread makes links
  }
  const struct Done {
    std::atomic<bool>& linking;
    ~Done() { linking.store(false, std::memory_order_release); }
  } done{linking_};
  if (state.load(std::memory_order_acquire) == kLinked) return;
  (void)const_cast<EcHnsw*>(this)->make_links(group, waiting_threads_, nullptr);
  state.store(kLinked, std::memory_order_release);
}

Steps EcHnsw::link_part(std::size_t group) {
  for (std::size_t ch = group * kChannels; ch < (group + 1) * kChannels; ++ch) {
    if (clive_[ch] > 0) co_await link_channel(static_cast<int>(ch));
  }
}

Steps EcHnsw::link_those(std::vector<std::uint32_t> ids) {
  for (std::size_t ch = 0; ch < kChannels; ++ch) {
    std::vector<std::uint32_t> of;
    for (const std::uint32_t id : ids) {
      if (static_cast<std::size_t>(channel_of(id)) == ch) of.push_back(id);
    }
    // An index that was loaded has its links and no routers.
    if (routers_[ch] == nullptr && clive_[ch] > of.size() && of.size() * kWorthAll < clive_[ch]) co_await arrange(static_cast<int>(ch), of);
    if (of.empty()) continue;
    // Measured, the search that links one entry takes as long as linking some 150 together.
    if (of.size() * kWorthAll >= clive_[ch]) {
      co_await link_channel(static_cast<int>(ch));
    } else {
      for (const std::uint32_t id : of) {
        const std::function<void(std::size_t)> one = [&](std::size_t) { connect_new(id); };
        co_await Pieces{1, one};
      }
    }
  }
}

Steps EcHnsw::link_channel(int ch) {
  std::vector<std::uint32_t> on;
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (!dead(id) && channel_of(id) == ch) on.push_back(id);
  }
  std::vector<std::uint32_t> lists;
  std::vector<std::uint32_t> counts;
  co_await link_among(on, Rng::mix(params_.seed, static_cast<std::uint64_t>(ch)), lists, counts);
  constexpr std::size_t kMany = 1024;
  const std::function<void(std::size_t)> write = [&](std::size_t some) {
    for (std::size_t i = some * kMany; i < std::min(on.size(), (some + 1) * kMany); ++i) {
      std::uint32_t* list = &lists[i * params_.M_max0];
      for (std::uint32_t k = 0; k < counts[i]; ++k) list[k] = on[list[k]];
      set_links(on[i], list, counts[i]);
    }
  };
  co_await Pieces{(on.size() + kMany - 1) / kMany, write};
  // Every entry of the channel has new links, and those removed lead nowhere: nothing leads to them.
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (channel_of(id) != ch) continue;
    if (dead(id)) set_links(id, nullptr, 0);
    touch(id, kDirtyLinks);
  }
  const std::vector<std::uint32_t> none;
  co_await arrange(ch, none);
}

Steps EcHnsw::link_among(const std::vector<std::uint32_t>& on, std::uint64_t seed, std::vector<std::uint32_t>& lists, std::vector<std::uint32_t>& counts) {
  bool even = true;  // Omega is the same everywhere
  for (const std::uint32_t id : on) even = even && omega_of(id) == omega_of(on.front());
  // What the products of the points put in order is put in the same order by d_E, and by d_EC where Omega is even.
  const bool plain = prune_.gamma == 1.0 && (even || !route_conformal_);
  std::vector<const double*> points;
  LinkAll how;
  how.dim = dim_;
  how.elliptic = route_->model == Model::Elliptic;
  // How widely an entry looks: once over the groups for each hundred of ef_construction, twice at least, as one grouping parts
  // some near ones.
  how.passes = std::clamp<std::size_t>((params_.ef_construction + 50) / 100, 2, 8);
  how.fill = prune_.backfill;
  how.gamma = prune_.gamma;
  how.backend = route_->backend;
  if (!plain) {
    how.measure = [&](std::uint32_t i, const std::uint32_t* to, std::size_t n, double* distances, double* limits) {
      thread_local std::vector<const double*> rows;
      thread_local std::vector<double> omegas;
      rows.resize(n);
      omegas.resize(n);
      for (std::size_t j = 0; j < n; ++j) {
        rows[j] = points[to[j]];
        omegas[j] = omega_of(on[to[j]]);
      }
      const double omega = omega_of(on[i]);
      route_rows(points[i], omega, rows.data(), omegas.data(), n, distances);
      for (std::size_t j = 0; j < n; ++j) limits[j] = omega / omegas[j] * distances[j];
    };
  }
  points.resize(on.size());
  for (std::size_t i = 0; i < on.size(); ++i) points[i] = row(on[i]);
  how.count = on.size();
  how.points = points.data();
  how.room = params_.M_max0;
  how.seed = seed;
  co_await link_all(how, lists, counts);
}

bool EcHnsw::update_vec(Label label, const Vec& v) {
  const std::uint32_t id = id_of(label);
  if (id == kNone) return false;
  settle(group_of(id));
  if (v.size() != space_.manifold.dim) throw std::invalid_argument("vector dimension does not match the space");
  const Grade grade = grade_at(id);
  if (grade == Grade::Pair || grade == Grade::Circle) {
    throw std::invalid_argument("a pair or a circle is where its points were: remove it and insert it again");
  }
  if (!under(label).empty()) {
    move_in(label, {}, v, true);
    return true;
  }
  // The pairs made from a point stay where they were made, and it still ends them.
  keep_pair_ends(id);
  unmeet(id, true);
  const std::vector<std::uint32_t> former = links_of(id);
  unroute(id);
  const Vec unit = normalize(v);
  std::copy(unit.begin(), unit.end(), row(id));
  set_omega(id, space_.omega(unit));
  moved_in_part(id);
  touch(id, kDirtyNode);
  // 1. Former neighbours re-evaluate their lists (the moved node competes at
  //    its new position; its other former neighbours are offered as bridges).
  for (const std::uint32_t other : former) {
    if (!dead(other)) reselect(other, former.data(), former.size());
  }
  // 2. The node itself is linked again, from where the spheres lead.
  connect_new(id);
  meet_new(id);
  return true;
}

bool EcHnsw::remove(Label label) {
  const std::uint32_t id = id_of(label);
  if (id == kNone) return false;
  if (!wait_no_more(id)) settle(group_of(id));  // one that waits for its links has none to mend
  keep_pair_ends(id);  // the pairs made from it stay where they were made
  unmeet(id);
  drop_edges(id);
  set_dead(id, 1);
  touch(id, kDirtyMeta);
  --live_;
  ++tombstones_;
  --clive_[static_cast<std::size_t>(channel_of(id))];
  unroute(id);
  return true;
}

void EcHnsw::repair() {
  constexpr std::size_t kMaxBridged = 64;  // bound on tombstones walked per list
  std::vector<std::uint32_t> pending;
  std::vector<std::uint32_t> bridges;
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (dead(id)) continue;
    std::size_t count = 0;
    const std::uint32_t* list = links(id, &count);
    pending.clear();
    for (std::size_t j = 0; j < count; ++j) {
      if (dead(list[j])) pending.push_back(list[j]);
    }
    if (pending.empty()) continue;
    Scratch& s = scratch();
    s.begin(count_);
    s.visit(id);
    for (const std::uint32_t gone : pending) s.visit(gone);
    bridges.clear();
    std::size_t walked = 0;
    while (!pending.empty() && walked < kMaxBridged) {
      const std::uint32_t gone = pending.back();
      pending.pop_back();
      ++walked;
      std::size_t gone_count = 0;
      const std::uint32_t* gone_list = links(gone, &gone_count);
      for (std::size_t j = 0; j < gone_count; ++j) {
        const std::uint32_t x = gone_list[j];
        if (!s.visit(x)) continue;
        (dead(x) ? pending : bridges).push_back(x);
      }
    }
    reselect(id, bridges.data(), bridges.size());
  }
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (!dead(id)) continue;
    std::uint32_t* block = block0_w(id);
    if (block[0] != 0) touch(id, kDirtyLinks);
    block[0] = 0;
  }
}

std::size_t EcHnsw::compact() {
  if (tombstones_ == 0) return 0;
  settle(0);
  for (LoadedPart& part : parts_) part.links.making.reset();  // begun with the ids of before
  repair();
  forget_tag_edges();
  const std::size_t n = count_;
  std::vector<std::uint32_t> remap(n, kNone);
  std::uint32_t kept = 0;
  for (std::uint32_t i = 0; i < n; ++i) {
    if (!dead(i)) remap[i] = kept++;
  }
  for (LoadedPart& part : parts_) {
    const auto now = [&](std::uint32_t id) { return static_cast<std::uint32_t>(id - std::count(remap.begin(), remap.begin() + id, kNone)); };
    part.first = now(part.first);
    part.past = now(part.past);
  }
  // In place, in order: node i moves to remap[i] <= i, its links renumbered (links to removed
  // nodes dropped). A list is read before it is written over, in the same order.
  for (std::uint32_t i = 0; i < n; ++i) {
    trim_now();
    const std::uint32_t k = remap[i];
    if (k == kNone) continue;
    const auto renumber = [&remap](const std::uint32_t* from, std::uint32_t* to) {
      const std::uint32_t count = from[0];
      std::uint32_t m = 0;
      for (std::uint32_t j = 0; j < count; ++j) {
        const std::uint32_t mapped = remap[from[1 + j]];
        if (mapped != kNone) to[1 + m++] = mapped;
      }
      to[0] = m;
    };
    renumber(block0(i), block0_w(k));
    // A live node meets live nodes only (unmeet unlinked the removed ones).
    for (MeetRef& m : meet_list_w(i)) m.id = remap[m.id];
    // A live node's edges join live nodes only (drop_edges removed the others').
    const bool edges = !out_list(i).empty() || !in_list(i).empty() || !out_list(k).empty() || !in_list(k).empty();
    if (edges) {
      for (EdgeRef& e : out_list_w(i)) e.other = remap[e.other];
      for (EdgeRef& e : in_list_w(i)) e.other = remap[e.other];
    }
    if (k != i) {
      std::copy(row(i), row(i) + dim_, row(k));
      set_omega(k, omega_of(i));
      set_dead(k, false);
      node_w(k) = std::move(node_w(i));
      labels_[k] = labels_[i];
      lies_in_[k] = lies_in_[i];
      set_grade(k, grade_byte(i));
      shorten(k);
      meet_list_w(k) = std::move(meet_list_w(i));
      meet_list_w(i).clear();
      if (edges) {
        out_list_w(k) = std::move(out_list_w(i));
        in_list_w(k) = std::move(in_list_w(i));
        out_list_w(i).clear();
        in_list_w(i).clear();
      }
    }
  }
  const std::size_t removed = n - kept;
  for (const std::uint32_t id : dirty_list_) span_of(id, true).dirty[id & kInSpan] = 0;
  dirty_list_.clear();
  shrink_to(kept);
  // A shape keeps the points it was made from that are still there.
  std::unordered_map<std::uint32_t, Shape> shapes;
  for (auto& [id, shape] : shapes_) {
    if (remap[id] == kNone) continue;
    std::uint32_t kept_points = 0;
    for (std::uint32_t k = 0; k < shape.points; ++k) {
      const std::uint32_t p = shape.through[k];
      if (p != kNone && remap[p] != kNone) shape.through[kept_points++] = remap[p];
    }
    for (std::uint32_t k = kept_points; k < 3; ++k) shape.through[k] = kNone;
    shape.points = kept_points;
    shapes.emplace(remap[id], std::move(shape));
  }
  shapes_ = std::move(shapes);
  circle_ids_.clear();
  for (std::uint32_t i = 0; i < kept; ++i) {
    if (grade_byte(i) == static_cast<std::uint8_t>(Grade::Circle)) circle_ids_.push_back(i);
  }
  for (const auto& router : routers_) {
    if (router == nullptr) continue;
    router->each_leaf([&](std::uint32_t, std::vector<std::uint32_t>& in) {
      for (std::uint32_t& id : in) id = remap[id];
    });
  }
  drop_own_ways([](std::size_t, std::uint32_t) { return true; }, false);  // the ids changed
  know_labels();
  rebuild_tag_members();
  rebuild_roots();
  tombstones_ = 0;
  edge_journal_.clear();
  // The ids changed: the next save writes everything.
  renumbered_ = true;
  return removed;
}

bool EcHnsw::contains(Label label) const { return id_of(label) != kNone; }

bool EcHnsw::point_of(Label label, Vec& out) const {
  const std::uint32_t entry = id_of(label);
  if (entry == kNone) return false;
  out.assign(row(entry), row(entry) + dim_);
  return true;
}

std::vector<Label> EcHnsw::neighbors(Label label) const {
  settle();
  std::vector<Label> out;
  const std::uint32_t entry = id_of(label);
  if (entry == kNone) return out;
  std::size_t count = 0;
  const std::uint32_t* list = links(entry, &count);
  for (std::size_t j = 0; j < count; ++j) {
    if (!dead(list[j])) out.push_back(labels_[list[j]]);
  }
  return out;
}

GraphStats EcHnsw::graph_stats() const {
  settle();
  GraphStats s;
  s.nodes = count_;
  s.live = live_;
  s.tombstones = tombstones_;
  for (const auto& router : routers_) {
    if (router == nullptr) continue;
    s.spheres += router->spheres().size();
    s.levels = std::max(s.levels, router->levels());
  }
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (!dead(id)) s.links += block0(id)[0];
  }
  return s;
}

bool EcHnsw::check_invariants(std::string* why) const {
  settle();
  return check_graph(why) && check_spheres(why);
}

bool EcHnsw::check_spheres(std::string* why) const {
  const auto fail = [why](std::string message) {
    if (why != nullptr) *why = std::move(message);
    return false;
  };
  for (std::size_t ch = 0; ch < clive_.size(); ++ch) {
    if (clive_[ch] != (routers_[ch] == nullptr ? 0 : routers_[ch]->spheres()[0].size)) return fail("a router does not hold its channel");
  }
  // The spheres: each entry in one, which holds it, as do those around it, and which knows its tags.
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (dead(id)) continue;
    const Router& router = *routers_[static_cast<std::size_t>(channel_of(id))];
    if (lies_in_[id] == kNone) return fail("an entry in no sphere");
    const auto& in = router.spheres()[lies_in_[id]].in;
    if (std::find(in.begin(), in.end(), id) == in.end()) return fail("an entry in another sphere");
    for (std::uint32_t s = lies_in_[id]; router.spheres()[s].up != kNone; s = router.spheres()[s].up) {
      const Router::Sphere& up = router.spheres()[router.spheres()[s].up];
      const auto at = static_cast<std::size_t>(std::find(up.in.begin(), up.in.end(), s) - up.in.begin());
      double away[Router::kParts];
      router.angles(row(id), up, away);
      if (away[at] > router.spheres()[s].radius + 1e-7) return fail("an entry outside its sphere");
    }
    for (const std::uint32_t t : node(id).tags) {
      if (const std::uint8_t* with = router.with(t); with != nullptr && with[lies_in_[id]] == 0) return fail("a sphere that does not know a tag in it");
    }
  }
  return true;
}

bool EcHnsw::check_graph(std::string* why) const {
  const auto fail = [why](std::string message) {
    if (why != nullptr) *why = std::move(message);
    return false;
  };
  std::size_t live = 0;
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (dead(id)) continue;
    ++live;
    const std::uint32_t entry = id_of(labels_[id]);
    if (entry == kNone || entry != id) return fail("label map does not point at the node");
    std::size_t count = 0;
    const std::uint32_t* list = links(id, &count);
    if (count > params_.M_max0) return fail("degree cap exceeded");
    for (std::size_t i = 0; i < count; ++i) {
      const std::uint32_t other = list[i];
      if (other >= count_) return fail("neighbour id out of range");
      if (other == id) return fail("self loop");
      if (channel_of(other) != channel_of(id)) return fail("a link across channels");
      if (std::find(list + i + 1, list + count, other) != list + count) return fail("duplicate neighbour");
    }
  }
  if (live != live_) return fail("live counter out of sync");
  if (live_ + tombstones_ != count_) return fail("tombstone counter out of sync");
  std::vector<std::size_t> counted(clive_.size());
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (!dead(id)) ++counted[static_cast<std::size_t>(channel_of(id))];
  }
  for (std::size_t ch = 0; ch < clive_.size(); ++ch) {
    if (counted[ch] != clive_[ch]) return fail("channel counter out of sync");
  }
  // Edges: between live entries, with tags that exist, each kept at both of its ends.
  std::size_t edges_out = 0;
  std::size_t edges_in = 0;
  for (std::uint32_t id = 0; id < count_; ++id) {
    for (const auto* list : {&out_list(id), &in_list(id)}) {
      for (const EdgeRef& e : *list) {
        if (dead(id) || e.other >= count_ || dead(e.other)) return fail("an edge with no live entry");
        if (e.tag >= tag_names_.size()) return fail("an edge with a tag that does not exist");
      }
    }
    edges_out += out_list(id).size();
    edges_in += in_list(id).size();
  }
  if (edges_out != edge_count_ || edges_in != edge_count_) return fail("edge counter out of sync");
  if (tag_edges_known_) {
    // The edges of each tag are those the entries keep.
    std::vector<std::vector<EdgeEnds>> kept(tag_names_.size());
    for (std::uint32_t id = 0; id < count_; ++id) {
      if (std::any_of(parts_.begin(), parts_.end(), [&](const LoadedPart& p) { return !p.known && p.holds(id); })) continue;
      for (const EdgeRef& e : out_list(id)) kept[e.tag].push_back(EdgeEnds{id, e.other});
    }
    const auto less = [](const EdgeEnds& a, const EdgeEnds& b) { return a.from != b.from ? a.from < b.from : a.to < b.to; };
    for (std::size_t t = 0; t < kept.size(); ++t) {
      std::vector<EdgeEnds> known = t < tag_edges_.size() ? tag_edges_[t] : std::vector<EdgeEnds>{};
      std::sort(known.begin(), known.end(), less);
      std::sort(kept[t].begin(), kept[t].end(), less);
      if (known != kept[t]) return fail("the edges of a tag out of sync");
    }
  }
  // Channels: each node a grade, each pair and circle its shape, each link across the channels
  // between live nodes and kept both ways (the second as the first's converse).
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (dead(id)) {
      if (!meet_list(id).empty()) return fail("a removed entry meets another");
      continue;
    }
    const Grade g = grade_at(id);
    if (g == Grade::None || static_cast<int>(g) > 4) return fail("a grade out of range");
    if ((g == Grade::Pair || g == Grade::Circle) != (shapes_.count(id) != 0)) return fail("a pair or a circle without its shape");
    if (g == Grade::Pair && shapes_.at(id).geo.empty()) {
      // A pair that reads its points' rows: both are live points.
      const Shape& sh = shapes_.at(id);
      if (sh.points != 2) return fail("a pair reads the row of a point that went");
      for (const std::uint32_t p : sh) {
        if (dead(p) || grade_at(p) != Grade::Point) return fail("a pair reads the row of an entry that is no point");
      }
    }
    for (const MeetRef& m : meet_list(id)) {
      if (m.id >= count_ || dead(m.id) || m.id == id) return fail("a meet with no live entry");
      const Meet back = converse(m.how);
      const auto& theirs = meet_list(m.id);
      if (std::none_of(theirs.begin(), theirs.end(), [&](const MeetRef& t) { return t.id == id && t.how == back; })) {
        return fail("a meet kept one way");
      }
    }
  }
  return true;
}

// ---------------------------------------------------------------------------
// EcHnsw: entries with tags and a scope, the filter inside the beam, the graph,
// batches on threads, and the records of a saved index
// ---------------------------------------------------------------------------
void EcHnsw::clear_dirty() {
  for (const std::uint32_t id : dirty_list_) {
    if (id < count_) span_of(id, true).dirty[id & kInSpan] = 0;
  }
  dirty_list_.clear();
}

void EcHnsw::touch(std::uint32_t id, std::uint8_t what) {
  if (id < past_parts() && (what & (kDirtyNode | kDirtyMeta)) != 0) part_changed_ = true;
  if (renumbered_ || id >= saved_nodes_) return;  // written whole by the next save anyway
  std::uint8_t& bits = span_of(id, true).dirty[id & kInSpan];
  if (bits == 0) dirty_list_.push_back(id);
  bits = static_cast<std::uint8_t>(bits | what);
}

std::uint32_t EcHnsw::node_of(Label label) const {
  const std::uint32_t entry = id_of(label);
  if (entry == kNone) throw std::invalid_argument("label not present in the index");
  return entry;
}

double EcHnsw::clamp_radius(double radius) const {
  if (!(radius >= 0.0) || !std::isfinite(radius)) throw std::invalid_argument("a radius must be a finite number of 0 or more");
  return std::min(radius, space_.manifold.diameter());
}

std::uint32_t EcHnsw::tag_id(const std::string& tag) const noexcept {
  const std::size_t at = tag_names_.find(tag);
  return at == NameTable::kNone ? kNone : static_cast<std::uint32_t>(at);
}

bool EcHnsw::has_tag(std::uint32_t id, std::uint32_t tag) const noexcept {
  const auto& tags = node(id).tags;
  return std::binary_search(tags.begin(), tags.end(), tag);
}

std::uint32_t EcHnsw::intern_tag(const std::string& tag) {
  const std::uint32_t t = tag_id(tag);
  return t != kNone ? t : static_cast<std::uint32_t>(tag_names_.add(tag, tag_names_.size()));
}

bool EcHnsw::has_edge(const EdgeOp& op) const {
  // In the shorter of the two lists it would be in: an entry that many lead to, or that leads to many, has a long one.
  const auto& out = out_list(op.from);
  const auto& in = in_list(op.to);
  if (out.size() <= in.size()) return std::any_of(out.begin(), out.end(), [&](const EdgeRef& e) { return e.other == op.to && e.tag == op.tag; });
  return std::any_of(in.begin(), in.end(), [&](const EdgeRef& e) { return e.other == op.from && e.tag == op.tag; });
}

void EcHnsw::insert_edge(Label from, Label to, const std::string& tag) {
  const std::uint32_t a = id_of(from);
  const std::uint32_t b = id_of(to);
  if (a == kNone || b == kNone) throw std::invalid_argument("label not present in the index");
  const EdgeOp op{a, b, intern_tag(tag), false};
  if (!has_edge(op)) {
    apply_edge(op);
    journal_edge(op);
  }
  trim_now();
}

std::size_t EcHnsw::insert_edges(const std::vector<Label>& froms, const std::vector<Label>& tos, const std::vector<std::string>& tags,
                                 unsigned threads) {
  if (froms.size() != tos.size() || froms.size() != tags.size()) {
    throw std::invalid_argument("insert_edges needs one entry it goes to and one tag for each entry it comes from");
  }
  const std::size_t n = froms.size();
  std::vector<EdgeOp> ops(n);
  for (std::size_t i = 0; i < n; ++i) {
    const std::uint32_t a = id_of(froms[i]);
    const std::uint32_t b = id_of(tos[i]);
    if (a == kNone || b == kNone) throw std::invalid_argument("label not present in the index");
    ops[i].from = a;
    ops[i].to = b;
  }
  for (std::size_t i = 0; i < n; ++i) ops[i].tag = intern_tag(tags[i]);
  // The lists out of each entry, in the order of the entries they come from; then the lists into
  // each, by the spans of the entries they go to. Sorted stably, so that each list gets its edges
  // in the order given. An edge that is there, or was given before, is passed over. It is found in
  // the list out of its entry, by a table of that list when many of the edges leave the entry; when
  // the entry had far more than those, the ones it had are not all looked at: has_edge.
  constexpr std::size_t kFew = 8;
  constexpr std::size_t kLong = 64;
  std::vector<bool> is_new(n, true);
  std::size_t added = n;
  std::unordered_set<std::uint64_t> there;
  const auto key = [](std::uint32_t other, std::uint32_t tag) { return (std::uint64_t{other} << 32) | tag; };
  constexpr std::size_t kAhead = 64;  // spans a step reads ahead and fills
  std::vector<std::uint32_t> order(n);
  for (int side = 0; side < 2; ++side) {
    const auto end_of = [&](std::uint32_t i) { return side == 0 ? ops[i].from : ops[i].to; };
    for (std::uint32_t i = 0; i < n; ++i) order[i] = i;
    const unsigned shift = side == 0 ? 0U : kSpanBits;
    std::stable_sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return (end_of(a) >> shift) < (end_of(b) >> shift); });
    std::size_t i = 0;
    std::vector<std::uint32_t> spans;
    while (i < n) {
      spans.clear();
      std::size_t j = i;
      for (; j < n; ++j) {
        const std::uint32_t s = end_of(order[j]) >> kSpanBits;
        if (spans.empty() || spans.back() != s) {
          if (spans.size() == kAhead) break;
          spans.push_back(s);
        }
      }
      if (params_.memory != 0) {
        std::vector<std::uint32_t> out_of_memory;
        for (const std::uint32_t s : spans) {
          if (slots_[s]->span.load(std::memory_order_acquire) == nullptr) out_of_memory.push_back(s);
        }
        parallel_for(out_of_memory.size(), threads, [&](std::size_t k) { bring_in(*slots_[out_of_memory[k]]); });
      }
      if (side == 0) {
        for (std::size_t k = i, end = i; k < j; k = end) {
          const std::uint32_t from = ops[order[k]].from;
          while (end < j && ops[order[end]].from == from) ++end;
          auto& out = out_list_w(from);
          const std::size_t had = out.size();
          const bool many = end - k > kFew;
          const bool far_more = had > std::max(kLong, 4 * (end - k));
          const auto looked_at = [&] { return out.begin() + static_cast<std::ptrdiff_t>(far_more ? had : 0); };
          there.clear();
          if (many) std::for_each(looked_at(), out.end(), [&](const EdgeRef& e) { there.insert(key(e.other, e.tag)); });
          for (std::size_t at = k; at < end; ++at) {
            const EdgeOp& op = ops[order[at]];
            const bool given = many ? !there.insert(key(op.to, op.tag)).second
                                    : std::any_of(looked_at(), out.end(), [&](const EdgeRef& e) { return e.other == op.to && e.tag == op.tag; });
            if (given || (far_more && has_edge(op))) {
              is_new[order[at]] = false;
              --added;
            } else {
              out.push_back(EdgeRef{op.to, op.tag});
            }
          }
        }
      } else {
        for (std::size_t k = i; k < j; ++k) {
          const EdgeOp& op = ops[order[k]];
          if (is_new[order[k]]) in_list_w(op.to).push_back(EdgeRef{op.from, op.tag});
        }
      }
      trim();
      i = j;
    }
  }
  edge_count_ += added;
  for (std::size_t i = 0; i < n; ++i) {
    if (!is_new[i]) continue;
    note_tag_edge(ops[i].from, ops[i].to, ops[i].tag, false);
    journal_edge(ops[i]);
  }
  return added;
}

void EcHnsw::journal_edge(const EdgeOp& op) {
  if (renumbered_ || edges_whole_) return;  // the next save writes every edge
  edge_journal_.push_back(op);
  if (params_.memory != 0 && edge_journal_.size() * sizeof(EdgeOp) > params_.memory / 8) {
    std::vector<EdgeOp>().swap(edge_journal_);
    edges_whole_ = true;
  }
}

std::size_t EcHnsw::remove_edge(Label from, Label to, const std::string& tag) {
  const std::uint32_t a = id_of(from);
  const std::uint32_t b = id_of(to);
  const std::uint32_t t = tag_id(tag);
  if (a == kNone || b == kNone || t == kNone) return 0;
  const EdgeOp op{a, b, t, true};
  const std::size_t removed = apply_edge(op);
  if (removed > 0) journal_edge(op);
  trim_now();
  return removed;
}

std::size_t EcHnsw::apply_edge(const EdgeOp& op) {
  const auto same = [&](std::uint32_t other) { return [&, other](const EdgeRef& e) { return e.other == other && e.tag == op.tag; }; };
  if (!op.removed) {
    out_list_w(op.from).push_back(EdgeRef{op.to, op.tag});
    in_list_w(op.to).push_back(EdgeRef{op.from, op.tag});
    note_tag_edge(op.from, op.to, op.tag, false);
    ++edge_count_;
    return 1;
  }
  if (out_list(op.from).empty() || in_list(op.to).empty()) return 0;
  auto& out = out_list_w(op.from);
  auto& in = in_list_w(op.to);
  const std::size_t before = out.size();
  out.erase(std::remove_if(out.begin(), out.end(), same(op.to)), out.end());
  in.erase(std::remove_if(in.begin(), in.end(), same(op.from)), in.end());
  const std::size_t removed = before - out.size();
  if (removed > 0) note_tag_edge(op.from, op.to, op.tag, true);
  edge_count_ -= removed;
  return removed;
}

void EcHnsw::know_tag_edges(const std::vector<std::string>& asked) {
  for (LoadedPart& part : parts_) {
    if (part.known) continue;
    part.known = std::any_of(asked.begin(), asked.end(), [&](const std::string& tag) {
      const std::uint32_t t = tag_id(tag);
      return t < part.has.size() && part.has[t] != 0;
    });
    if (part.known) tag_edges_known_ = false;
  }
  if (tag_edges_known_) return;
  tag_edges_.assign(tag_names_.size(), {});
  auto part = parts_.begin();
  for (std::uint32_t id = 0; id < count_; ++id) {
    while (part != parts_.end() && id == part->first) {
      if (!part->known) id = part->past;
      ++part;
    }
    if (id >= count_) break;
    trim_now();
    for (const EdgeRef& e : out_list(id)) tag_edges_[e.tag].push_back(EdgeEnds{id, e.other});
  }
  tag_edges_known_ = true;
}

void EcHnsw::forget_tag_edges() {
  std::vector<std::vector<EdgeEnds>>().swap(tag_edges_);
  tag_edges_known_ = false;
}

void EcHnsw::note_tag_edge(std::uint32_t from, std::uint32_t to, std::uint32_t tag, bool removed) {
  if (std::max(from, to) < past_parts()) part_changed_ = true;
  for (LoadedPart& part : parts_) {
    if (part.known || !part.holds(from)) continue;
    if (part.has.size() <= tag) part.has.resize(tag + std::size_t{1});
    part.has[tag] = 1;
    return;
  }
  if (!tag_edges_known_) return;
  if (tag_edges_.size() < tag_names_.size()) tag_edges_.resize(tag_names_.size());
  if (removed) {
    std::erase(tag_edges_[tag], EdgeEnds{from, to});
  } else {
    tag_edges_[tag].push_back(EdgeEnds{from, to});
  }
}

void EcHnsw::drop_edges(std::uint32_t id) {
  if (out_list(id).empty() && in_list(id).empty()) return;
  // Each edge once: those out of it, then those into it (one to itself is both, and gone by then).
  std::vector<EdgeOp> gone;
  for (const EdgeRef& e : out_list(id)) gone.push_back(EdgeOp{id, e.other, e.tag, true});
  for (const EdgeRef& e : in_list(id)) gone.push_back(EdgeOp{e.other, id, e.tag, true});
  for (const EdgeOp& op : gone) {
    if (apply_edge(op) > 0) journal_edge(op);
  }
}

namespace {

/// The places a way has been, by the entry and by how far along the pattern it is: an open table that grows, as most questions
/// see a small part of a space.
class Reached {
 public:
  struct Place {
    std::uint64_t key = 0;
    std::uint32_t first = 0;  ///< 1 + the arrival that goes on from here; 0: none yet
    std::size_t made = 0;     ///< how many edges of the stretch it has made
    std::size_t back = std::numeric_limits<std::size_t>::max();  ///< the fewest an arrival by another edge has made
  };
  Reached() : places_(256) {}
  Place& at(std::uint64_t key) {
    if (2 * used_ >= places_.size()) grow();
    Place& p = slot(key);
    if (p.first == 0) {
      p.key = key;
      ++used_;
    }
    return p;  // filled by who asks: `first` is never 0 after that
  }
  /// The place, null when no way has been there.
  const Place* find(std::uint64_t key) {
    const Place& p = slot(key);
    return p.first != 0 ? &p : nullptr;
  }

 private:
  Place& slot(std::uint64_t key) {
    const std::size_t mask = places_.size() - 1;
    std::size_t i = static_cast<std::size_t>(Rng::mix(key, 0)) & mask;
    while (places_[i].first != 0 && places_[i].key != key) i = (i + 1) & mask;
    return places_[i];
  }
  void grow() {
    std::vector<Place> old(2 * places_.size());
    old.swap(places_);
    for (const Place& p : old) {
      if (p.first != 0) slot(p.key) = p;
    }
  }
  std::vector<Place> places_;
  std::size_t used_ = 0;
};

}  // namespace

std::vector<EcHnsw::Walked> EcHnsw::every(const Stop& from, const std::vector<Arrow>& arrows, const Stop& to, std::size_t limit) {
  // Which entries (tags) an end (an arrow) names, marked by their ids; an empty list of marks: any.
  struct Known {
    std::vector<std::uint32_t> ids;  // in the order named, each followed by what lies in it, when that counts too
    std::vector<std::uint8_t> named;
    bool but = false;
    bool holds(std::uint32_t id) const { return named.empty() || (named[id] != 0) != but; }
    bool listed() const { return !named.empty() && !but; }
  };
  const auto know = [&](const Stop& stop) {
    Known out;
    if (stop.any) return out;
    out.but = stop.but;
    out.named.assign(std::size_t{count_} + 1, 0);
    const auto add = [&](std::uint32_t id) {
      if (std::exchange(out.named[id], std::uint8_t{1}) == 0) out.ids.push_back(id);
    };
    for (const Label label : stop.names) {
      add(node_of(label));
      if (!stop.within) continue;
      for (const Hit& h : under(label)) add(node_of(h.label));
    }
    return out;
  };
  struct Go {
    Arrow::Along along;
    Known tag;
  };
  std::vector<Go> all;
  std::size_t tagged = 0;  // how many edges the tags have, when every arrow names some
  for (const Arrow& a : arrows) {
    Go& go = all.emplace_back(Go{a.along, {}});
    if (a.any || a.but) tagged = kNoEnd;
    if (a.any) continue;
    go.tag.but = a.but;
    go.tag.named.assign(tag_names_.size() + 1, 0);
    if (!a.but) know_tag_edges(a.tags);
    for (const std::string& tag : a.tags) {
      const std::uint32_t t = tag_id(tag);
      if (t == kNone || go.tag.named[t] != 0) continue;
      go.tag.named[t] = 1;
      go.tag.ids.push_back(t);
      if (tagged != kNoEnd && t < tag_edges_.size()) tagged += tag_edges_[t].size();
    }
  }
  const Known first = know(from);
  const Known last = know(to);
  struct Ids {
    std::uint32_t from, to, tag;
    bool forward;
  };
  std::vector<Ids> found;
  const auto fits = [&](std::uint32_t tag, bool forward) {
    return std::any_of(all.begin(), all.end(), [&](const Go& go) {
      return (go.along == Arrow::Along::Either || (go.along == Arrow::Along::Out) == forward) && go.tag.holds(tag);
    });
  };
  // Along the lists of the entries `one` gives: from the first end, or (turned) from the last.
  const auto along = [&](std::uint32_t id, bool turned) {
    trim_now();
    for (const bool forward : {true, false}) {
      for (const EdgeRef& e : forward != turned ? out_list(id) : in_list(id)) {
        if (!(turned ? first : last).holds(e.other) || !fits(e.tag, forward)) continue;
        if (!forward && e.other == id && fits(e.tag, true)) continue;  // an edge to itself, met from its other end
        found.push_back(turned ? Ids{e.other, id, e.tag, forward} : Ids{id, e.other, e.tag, forward});
      }
    }
  };
  const bool in_order = first.listed() && !from.within;
  if (in_order) {
    for (const std::uint32_t id : first.ids) along(id, false);
  } else {
    // Along whichever is least: the edges of the tags, or the lists of the end with fewer entries.
    const std::size_t froms = first.listed() ? first.ids.size() : kNoEnd;
    const std::size_t tos = last.listed() ? last.ids.size() : kNoEnd;
    if (tagged != kNoEnd && tagged <= std::min(froms, tos)) {
      std::vector<std::uint8_t> done(tag_names_.size() + 1, 0);
      for (const Go& go : all) {
        for (const std::uint32_t t : go.tag.ids) {
          if (std::exchange(done[t], std::uint8_t{1}) != 0 || t >= tag_edges_.size()) continue;
          for (const EdgeEnds& e : tag_edges_[t]) {
            if (first.holds(e.from) && last.holds(e.to) && fits(t, true)) found.push_back(Ids{e.from, e.to, t, true});
            if (e.from == e.to && fits(t, true)) continue;
            if (first.holds(e.to) && last.holds(e.from) && fits(t, false)) found.push_back(Ids{e.to, e.from, t, false});
          }
        }
      }
    } else if (froms == kNoEnd && tos == kNoEnd) {
      for (std::uint32_t id = 0; id < count_; ++id) {
        if (first.holds(id)) along(id, false);
      }
    } else if (froms <= tos) {
      for (const std::uint32_t id : first.ids) along(id, false);
    } else {
      for (const std::uint32_t id : last.ids) along(id, true);
    }
    std::sort(found.begin(), found.end(), [](const Ids& a, const Ids& b) {
      return std::tie(a.from, a.to, a.tag, b.forward) < std::tie(b.from, b.to, b.tag, a.forward);
    });
  }
  if (found.size() > limit) found.resize(limit);
  std::vector<Walked> out;
  out.reserve(found.size());
  for (const Ids& e : found) {
    trim_now();
    const Label a = labels_[e.from];
    const Label b = labels_[e.to];
    out.push_back(Walked{e.forward ? Edge{a, e.tag, b} : Edge{b, e.tag, a}, e.forward});
  }
  return out;
}

std::vector<std::vector<EcHnsw::Walked>> EcHnsw::ways(const Stop& from, const std::vector<Stretch>& pattern, std::size_t limit, bool last) {
  if (from.any || from.but) throw std::invalid_argument("a way starts from entries that are named");
  if (pattern.empty()) throw std::invalid_argument("a way goes along one edge or more");
  // The entries a stop names, in the order given, each followed by what lies in it, in the order they were put in.
  const auto named = [&](const Stop& stop) {
    std::vector<std::uint32_t> ids;
    for (const Label label : stop.names) {
      ids.push_back(node_of(label));
      if (!stop.within) continue;
      const std::size_t first = ids.size();
      for (const Hit& h : under(label)) ids.push_back(node_of(h.label));
      std::sort(ids.begin() + static_cast<std::ptrdiff_t>(first), ids.end());
    }
    return ids;
  };
  // Whether an entry (a tag) fits, by its id: the ones named, marked.
  struct Known {
    std::vector<std::uint8_t> named;  // empty: any fits
    bool but = false;
    bool holds(std::uint32_t id) const { return named.empty() || (named[id] != 0) != but; }
  };
  struct Go {
    Arrow::Along along;
    Known tag;
  };
  struct Part {
    std::vector<Go> go;
    std::size_t least, most;
    std::uint64_t place;  // the places of this stretch start here: one for each number of edges made, up to `least`
    Known to, each;
  };
  std::vector<Part> parts;
  std::uint64_t place = 0;
  std::size_t ends_left = kNoEnd;  // how many entries the pattern can end at, where it names them
  std::vector<std::uint32_t> ends;
  for (const Stretch& s : pattern) {
    if (s.arrows.empty() || s.least > s.most || s.most == 0) throw std::invalid_argument("a stretch of a way needs an arrow, and room for an edge");
    Part& part = parts.emplace_back(Part{{}, s.least, s.most, place, {}, {}});
    place += static_cast<std::uint64_t>(s.least) + 1;
    if (s.least > 0xf0000000u || place > 0xf0000000u) throw std::invalid_argument("a way of at least so many edges is too long to look for");
    for (const Arrow& a : s.arrows) {
      Go& go = part.go.emplace_back(Go{a.along, {}});
      if (a.any) continue;
      go.tag.but = a.but;
      go.tag.named.assign(tag_names_.size() + 1, 0);
      for (const std::string& tag : a.tags) {
        const std::uint32_t t = tag_id(tag);
        if (t != kNone) go.tag.named[t] = 1;
      }
    }
    const auto know = [&](const Stop& stop, Known& known) {  // the entries it names, each once
      std::vector<std::uint32_t> once;
      known.but = stop.but;
      known.named.assign(std::size_t{count_} + 1, 0);
      for (const std::uint32_t id : named(stop)) {
        if (known.named[id] == 0) once.push_back(id);
        known.named[id] = 1;
      }
      return once;
    };
    if (!s.each.any) know(s.each, part.each);
    if (s.to.any) continue;
    ends = know(s.to, part.to);
    if (&s == &pattern.back() && !s.to.but) ends_left = ends.size();
  }
  const std::vector<std::uint32_t> starts = named(from);
  const auto along = [](const Go& go, bool forward) { return go.along == Arrow::Along::Either || (go.along == Arrow::Along::Out) == forward; };

  // One way between entries named at both ends, along one stretch: how many edges it has is found from both ends at once, a
  // step at a time from the end that has fewer entries to go on from. The walk then leaves out what is too far from an end to
  // lie on a way that short, and finds the way it would have found.
  struct Side {
    std::vector<std::uint32_t> front;
    Reached seen;  // by the entry; `made` is how far it is
    std::size_t far = 0;
  };
  Side sides[2];
  std::size_t length = kNoEnd;
  const bool apart = std::none_of(starts.begin(), starts.end(), [&](std::uint32_t id) { return parts.back().to.holds(id); });
  if (parts.size() == 1 && parts[0].least <= 1 && std::min(limit, ends_left) == 1 && ends_left != kNoEnd && apart) {
    const auto see = [](Side& side, std::uint32_t id, std::size_t far) {
      Reached::Place& p = side.seen.at(id);
      if (p.first != 0) return false;
      p.first = 1;
      p.made = far;
      side.front.push_back(id);
      return true;
    };
    for (const std::uint32_t id : starts) see(sides[0], id, 0);
    for (const std::uint32_t id : ends) see(sides[1], id, 0);
    for (bool met = false; !met;) {
      const bool from_start = sides[0].front.size() <= sides[1].front.size();
      Side& side = sides[from_start ? 0 : 1];
      Side& other = sides[from_start ? 1 : 0];
      if (side.front.empty() || side.far + other.far >= parts[0].most) return {};
      std::vector<std::uint32_t> front;
      front.swap(side.front);
      ++side.far;
      for (const std::uint32_t id : front) {
        if (!from_start && !parts[0].each.holds(id)) continue;  // no edge leads to it
        trim_now();
        for (const Go& go : parts[0].go) {
          for (const bool forward : {true, false}) {
            if (!along(go, forward)) continue;
            for (const EdgeRef& e : forward == from_start ? out_list(id) : in_list(id)) {
              if (!go.tag.holds(e.tag) || (from_start && !parts[0].each.holds(e.other))) continue;
              if (see(side, e.other, side.far)) met = met || other.seen.find(e.other) != nullptr;
            }
          }
        }
      }
    }
    length = sides[0].far + sides[1].far;
  }
  const auto too_far = [&](const std::uint32_t id, std::size_t made) {
    const Reached::Place* p = sides[1].seen.find(id);
    return made + (p != nullptr ? p->made : sides[1].far + 1) > length;
  };

  // An arrival at an entry, `made` edges into a stretch, and the edge it came by from the arrival before it.
  struct Arrival {
    std::uint32_t id;
    std::uint32_t before;  // 1 + the arrival before; 0: a start
    std::uint32_t tag;
    std::uint32_t only;    // 1 + the arrival whose edge is all that is left to go along from here; 0: every edge
    std::uint32_t part;
    bool forward;
    std::size_t made;
  };
  std::vector<Arrival> arrivals;
  Reached reached;
  std::vector<std::vector<Walked>> out;
  const auto same_edge = [&](const Arrival& a, const Arrival& b) {  // two arrivals at one entry
    return a.before != 0 && b.before != 0 && a.tag == b.tag && a.forward == b.forward && arrivals[a.before - 1].id == arrivals[b.before - 1].id;
  };
  const auto written = [&](const Arrival& end) {
    std::vector<Walked> way;
    for (const Arrival* a = &end; a->before != 0; a = &arrivals[a->before - 1]) {
      const Label here = labels_[a->id];
      const Label there = labels_[arrivals[a->before - 1].id];
      way.push_back(Walked{a->forward ? Edge{there, a->tag, here} : Edge{here, a->tag, there}, a->forward});
      if (last) break;
    }
    std::reverse(way.begin(), way.end());
    return way;
  };
  // Takes an arrival in, and on into the stretches after its own where its own may end there. Of the arrivals at one place,
  // the first goes on along every edge but the one it came by; that one is left to the next that came by another. One that
  // has made more edges of its stretch than those before it can do nothing they cannot.
  const auto arrive = [&](Arrival a) {
    if (length != kNoEnd && too_far(a.id, a.made)) return;
    for (;; ++a.part, a.made = 0) {
      if (a.part == parts.size()) {
        if (a.before == 0) return;
        Reached::Place& end = reached.at((std::uint64_t{a.id} << 32) | place);
        if (end.first != 0) return;
        end.first = 1;
        out.push_back(written(a));
        --ends_left;
        return;
      }
      const Part& part = parts[a.part];
      if (part.most == kNoEnd && length == kNoEnd) a.made = std::min(a.made, part.least);  // no count to keep to after that
      // A start that has gone nowhere yet has a place of its own: it is no end, which one that comes back there may be.
      Reached::Place& p = reached.at((std::uint64_t{a.id} << 32) | (a.before == 0 ? place + 1 + a.part : part.place + std::min(a.made, part.least)));
      a.only = 0;
      if (p.first == 0 || a.made < p.made) {
        if (p.first != 0) p.back = same_edge(a, arrivals[p.first - 1]) ? p.back : p.made;
        p.made = a.made;
        p.first = static_cast<std::uint32_t>(arrivals.size() + 1);
      } else {
        const Arrival& first = arrivals[p.first - 1];
        if (a.before == 0 || a.made >= p.back || same_edge(a, first)) return;
        p.back = a.made;
        a.only = p.first;
      }
      if (arrivals.size() >= 0xfffffffeu) throw std::runtime_error("the ways through the edges are too many to look at");
      arrivals.push_back(a);
      if (a.made < part.least || !part.to.holds(a.id)) return;
    }
  };
  for (const std::uint32_t id : starts) arrive(Arrival{id, 0, 0, 0, 0, true, 0});
  for (std::size_t i = 0; i < arrivals.size() && out.size() < limit && ends_left > 0; ++i) {
    const Arrival a = arrivals[i];  // a copy: arrivals grows
    const Part& part = parts[a.part];
    if (a.made == part.most) continue;
    const auto step = [&](std::uint32_t to, std::uint32_t tag, bool forward) {
      if (out.size() < limit && ends_left > 0 && part.each.holds(to)) {
        arrive(Arrival{to, static_cast<std::uint32_t>(i + 1), tag, 0, a.part, forward, a.made + 1});
      }
    };
    if (a.only != 0) {
      const Arrival first = arrivals[a.only - 1];
      for (const Go& go : part.go) {
        if (along(go, !first.forward) && go.tag.holds(first.tag)) {
          step(arrivals[first.before - 1].id, first.tag, !first.forward);
          break;
        }
      }
      continue;
    }
    trim_now();
    const std::uint32_t came = a.before == 0 ? kNone : arrivals[a.before - 1].id;
    for (const Go& go : part.go) {
      for (const bool forward : {true, false}) {
        if (!along(go, forward)) continue;
        for (const EdgeRef& e : forward ? out_list(a.id) : in_list(a.id)) {
          if (go.tag.holds(e.tag) && !(e.other == came && e.tag == a.tag && forward != a.forward)) step(e.other, e.tag, forward);
        }
      }
    }
  }
  return out;
}

bool EcHnsw::add_tag(Label label, const std::string& tag) {
  const std::uint32_t entry = id_of(label);
  if (entry == kNone) return false;
  const std::uint32_t t = intern_tag(tag);
  auto& tags = node_w(entry).tags;
  const auto at = std::lower_bound(tags.begin(), tags.end(), t);
  if (at != tags.end() && *at == t) return false;
  tags.insert(at, t);
  if (tag_members_.size() <= t) tag_members_.resize(t + 1);
  tag_members_[t].push_back(entry);
  if (lies_in_[entry] != kNone && !own_ways_.empty()) own_came(entry, t);
  if (tag_members_[t].size() == Router::kCommon) route_tag(t);
  if (tag_members_[t].size() > Router::kCommon && lies_in_[entry] != kNone) {
    Router& router = *routers_[static_cast<std::size_t>(channel_of(entry))];
    if (router.knows(t)) {
      router.mark(t, lies_in_[entry]);
      if (tag_members_[t].size() >= 2 * router.judged(t).at) judge(channel_of(entry), t);
    }
  }
  touch(entry, kDirtyMeta);
  return true;
}

void EcHnsw::rebuild_tag_members() {
  tag_members_.assign(tag_names_.size(), {});
  for (std::uint32_t i = 0; i < count_; ++i) {
    trim_now();
    for (const std::uint32_t t : node(i).tags) tag_members_[t].push_back(i);
  }
}

bool EcHnsw::remove_tag(Label label, const std::string& tag) {
  const std::uint32_t entry = id_of(label);
  const std::uint32_t t = tag_id(tag);
  if (entry == kNone || t == kNone) return false;
  auto& tags = node_w(entry).tags;
  const auto at = std::lower_bound(tags.begin(), tags.end(), t);
  if (at == tags.end() || *at != t) return false;
  tags.erase(at, at + 1);
  if (lies_in_[entry] != kNone && !own_ways_.empty()) own_gone(entry, t);
  auto& members = tag_members_[t];
  const auto member = std::find(members.begin(), members.end(), entry);
  members.erase(member, member + 1);
  touch(entry, kDirtyMeta);
  return true;
}

std::vector<std::string> EcHnsw::tags_of(Label label) const {
  std::vector<std::string> out;
  const std::uint32_t entry = id_of(label);
  if (entry == kNone) return out;
  for (const std::uint32_t t : node(entry).tags) out.emplace_back(tag_names_.name_at(t));
  return out;
}

void EcHnsw::search_layer_tagged(const double* q, double omega_q, const std::vector<Cand>& entries, std::size_t ef, Counters& c,
                                 std::uint32_t tag, std::vector<Cand>& out) const {
  Scratch& s = scratch();
  s.begin(count_);
  std::vector<Cand>& open = s.open;  // closest first: every node routes
  std::vector<Cand>& best = s.best;  // farthest match on top: only matches
  open.clear();
  best.clear();
  const std::greater<Cand> closer;
  const auto offer = [&](const Cand& cand) {
    open.push_back(cand);
    std::push_heap(open.begin(), open.end(), closer);
    if (!dead(cand.id) && has_tag(cand.id, tag)) {
      best.push_back(cand);
      std::push_heap(best.begin(), best.end());
      if (best.size() > ef) {
        std::pop_heap(best.begin(), best.end());
        best.pop_back();
      }
    }
  };
  for (const Cand& e : entries) {
    if (s.visit(e.id)) offer(e);
  }
  const std::size_t point_bytes = dim_ * sizeof(double);
  while (!open.empty()) {
    const Cand cur = open.front();
    if (best.size() >= ef && cur.dist > best.front().dist) break;
    std::pop_heap(open.begin(), open.end(), closer);
    open.pop_back();
    ++c.hops;
    std::size_t count = 0;
    const std::uint32_t* list = links(cur.id, &count);
    s.ids.clear();
    for (std::size_t j = 0; j < count; ++j) {
      if (s.visit(list[j])) {
        s.ids.push_back(list[j]);
        math::prefetch(row(list[j]), point_bytes);
      }
    }
    if (s.ids.empty()) continue;
    s.dists.resize(s.ids.size());
    // With the results full, only what comes under the farthest of them is offered.
    const double limit = best.size() >= ef ? best.front().dist : std::numeric_limits<double>::infinity();
    dist_batch(q, omega_q, s.ids.data(), s.ids.size(), s.dists.data(), c, limit);
    for (std::size_t j = 0; j < s.ids.size(); ++j) {
      const double d = s.dists[j];
      if (best.size() < ef || d < best.front().dist) offer(Cand{d, s.ids[j]});
    }
  }
  std::sort_heap(best.begin(), best.end());
  out.assign(best.begin(), best.end());
}

// --- caps --------------------------------------------------------------------------------
bool EcHnsw::set_radius(Label label, double radius) {
  const std::uint32_t id = id_of(label);
  if (id == kNone) return false;
  const double r = clamp_radius(radius);
  const Grade grade = grade_at(id);
  if (grade == Grade::Pair || grade == Grade::Circle) throw std::invalid_argument("a pair or a circle is as large as its points make it");
  if (node(id).radius == r) return true;
  if (grade == Grade::Sphere && r > 0.0) {
    unmeet(id);
    node_w(id).radius = r;
    touch(id, kDirtyMeta);
    meet_new(id);
    return true;
  }
  // A point that becomes a sphere, or a sphere a point, goes into the other's graph.
  Kept k = take_out(id);
  k.grade = r > 0.0 ? Grade::Sphere : Grade::Point;
  k.radius = r;
  k.holders.clear();
  put_back(k);
  put_edges(k);
  return true;
}

double EcHnsw::radius_of(Label label) const {
  const std::uint32_t entry = id_of(label);
  return entry == kNone ? -1.0 : node(entry).radius;
}

void EcHnsw::geodesic_batch(const double* from, const std::vector<std::uint32_t>& ids, std::vector<double>& out) const {
  out.resize(ids.size());
  std::vector<const double*> rows(std::min(kScanChunk, ids.size()));
  const Manifold& m = space_.manifold;
  for (std::size_t at = 0; at < ids.size(); at += kScanChunk) {
    const std::size_t n = std::min(kScanChunk, ids.size() - at);
    for (std::size_t j = 0; j < n; ++j) rows[j] = row(ids[at + j]);
    measure(m, from, dim_, rows.data(), n, 1.0 / std::sqrt(m.kappa), nullptr, 0.0, out.data() + at);  // Manifold::geodesics
  }
}

// --- the graph ---------------------------------------------------------------------------

// --- batches on threads -----------------------------------------------------------------
void EcHnsw::parallel_for(std::size_t n, unsigned threads, const std::function<void(std::size_t)>& body) const {
  if (n == 0) return;
  if (threads == 0) {
    const unsigned cores = std::thread::hardware_concurrency();
    threads = cores == 0 ? 1u : std::min(cores, 16u);
  }
  constexpr std::size_t kRun = 4;  // items a thread claims at a time
  if (loops_ != nullptr) {
    // The program's own threads, which spin for work anyway: a batch starts none that would share the processors with
    // them, and each thread keeps the marks of its searches (Scratch, WalkMarks) from one batch to the next.
    const bool shared_out = threads > 1 && n > kRun && loops_->run(n, kRun, [&](unsigned, std::size_t begin, std::size_t end) {
      for (std::size_t i = begin; i < end; ++i) body(i);
    });
    if (!shared_out) {
      for (std::size_t i = 0; i < n; ++i) body(i);
    }
    return;
  }
  const std::size_t runs = (n + kRun - 1) / kRun;
  const std::size_t helpers = std::min<std::size_t>(threads - 1, runs > 0 ? runs - 1 : 0);
  std::atomic<std::size_t> next{0};
  std::atomic<bool> stop{false};
  std::vector<std::exception_ptr> thrown(helpers + 1);
  const auto work = [&](std::size_t slot) {
    try {
      while (!stop.load(std::memory_order_relaxed)) {
        const std::size_t first = next.fetch_add(kRun, std::memory_order_relaxed);
        if (first >= n) return;
        const std::size_t last = std::min(n, first + kRun);
        for (std::size_t i = first; i < last; ++i) body(i);
      }
    } catch (...) {
      thrown[slot] = std::current_exception();
      stop.store(true, std::memory_order_relaxed);
    }
  };
  std::atomic<std::size_t> out{0};  // helpers that have finished
  std::size_t started = 0;
  for (; started < helpers; ++started) {
    try {
      std::thread([&work, &out, slot = started + 1] {
        work(slot);
        out.fetch_add(1, std::memory_order_release);
      }).detach();
    } catch (const std::exception&) {  // GCOVR_EXCL_LINE: reached only when the system refuses a thread
      break;  // GCOVR_EXCL_LINE: no more threads: the ones there are, and this one, do the rest
    }
  }
  work(0);
  Backoff backoff;
  while (out.load(std::memory_order_acquire) != started) backoff.pause();
  for (const std::exception_ptr& e : thrown) {
    if (e) std::rethrow_exception(e);
  }
}

std::size_t EcHnsw::insert_batch(const std::vector<Label>& labels, const std::vector<Vec>& vs,
                                 unsigned threads) {
  return insert_batch(labels, vs, nullptr, threads);
}

std::size_t EcHnsw::insert_batch(const std::vector<Label>& labels, const std::vector<Vec>& vs,
                                 const std::vector<std::vector<std::uint32_t>>* held_by, unsigned threads) {
  if (labels.size() != vs.size()) throw std::invalid_argument("a batch needs one vector for each label");
  {
    std::unordered_set<Label> seen;
    seen.reserve(labels.size());
    for (std::size_t i = 0; i < labels.size(); ++i) {
      if (vs[i].size() != space_.manifold.dim) throw std::invalid_argument("vector dimension does not match the space");
      if (id_of(labels[i]) != kNone || !seen.insert(labels[i]).second) {
        throw std::invalid_argument("label already present in the index");
      }
    }
  }
  if (count_ + labels.size() >= kNone - 1) throw std::length_error("index is full");
  if (!metric_->concurrent()) threads = 1;
  // Room for the slots of the whole batch at once.
  slots_.reserve((count_ + labels.size() + kSpan - 1) >> kSpanBits);
  const bool wait = expect(threads);
  constexpr std::size_t kPart = 256;
  std::vector<std::uint32_t> part;
  for (std::size_t first = 0; first < labels.size(); first += kPart) {
    const std::size_t count = std::min(kPart, labels.size() - first);
    part.clear();
    for (std::size_t i = first; i < first + count; ++i) {
      const Vec unit = normalize(vs[i]);
      std::uint32_t id = 0;
      id = add_graded(labels[i], unit, Grade::Point);
      link_new(id, wait);
      part.push_back(id);
    }
    // What each point meets: found on the threads (the spheres that hold it, walked down
    // from the roots; the circles it lies on, a scan), which reads only what a point does
    // not change; then linked one after the other, in the order of the entries.
    std::vector<std::vector<std::uint32_t>> holders(count);
    std::vector<std::vector<std::uint32_t>> circles(count);
    std::vector<std::uint32_t> all_circles;
    for (const auto& [id, shape] : shapes_) {
      if (!dead(id) && grade_at(id) == Grade::Circle) all_circles.push_back(id);
    }
    std::sort(all_circles.begin(), all_circles.end());
    parallel_for(count, threads, [&](std::size_t i) {
      holders[i] = held_by != nullptr ? (*held_by)[first + i] : holders_of(part[i]);
      for (const std::uint32_t c : all_circles) {
        if (on_circle(c, row(part[i]))) circles[i].push_back(c);
      }
    });
    for (std::size_t i = 0; i < count; ++i) {
      put_inside(part[i], holders[i]);
      for (const std::uint32_t c : circles[i]) link_meet(part[i], c, Meet::On);
    }
    trim();  // nothing of the part is held from here on
  }
  return labels.size();
}

// --- router channels by grade ----------------------------------------------------------

void EcHnsw::IdSet::add(std::uint32_t id) {
  if (has(id)) return;
  if (at.size() <= id) at.resize(static_cast<std::size_t>(id) + 1, kNone);
  at[id] = static_cast<std::uint32_t>(ids.size());
  ids.push_back(id);
}

void EcHnsw::IdSet::erase(std::uint32_t id) {
  if (!has(id)) return;
  const std::uint32_t pos = at[id];
  const std::uint32_t last = ids.back();
  ids[pos] = last;
  at[last] = pos;
  ids.pop_back();
  at[id] = kNone;
}

std::uint32_t EcHnsw::add_graded(Label label, const Vec& unit, Grade grade) {
  if (unit.size() != space_.manifold.dim) throw std::invalid_argument("vector dimension does not match the space");
  if (id_of(label) != kNone) throw std::invalid_argument("label already present in the index");
  if (count_ >= kNone - 1) throw std::length_error("index is full");  // GCOVR_EXCL_LINE: 4 billion entries
  const double omega = space_.omega(unit);
  const std::uint32_t id = add_node(label, unit, omega);
  set_grade(id, static_cast<std::uint8_t>(grade));
  return id;
}

void EcHnsw::insert_point(Label label, const Vec& v, const std::vector<std::string>& tags) {
  const std::uint32_t id = add_graded(label, normalize(v), Grade::Point);
  link_new(id, expect(waiting_threads_));
  for (const std::string& tag : tags) add_tag(label, tag);
  meet_new(id);
}

void EcHnsw::insert_sphere(Label label, const Vec& centre, double radius, const std::vector<std::string>& tags) {
  return insert_sphere(label, centre, radius, tags, nullptr);
}

void EcHnsw::insert_sphere(Label label, const Vec& centre, double radius, const std::vector<std::string>& tags,
                          const Fit* fit) {
  const double r = clamp_radius(radius);
  if (r <= 0.0) throw std::invalid_argument("a sphere's radius must be greater than 0");
  const std::uint32_t id = add_graded(label, normalize(centre), Grade::Sphere);
  node_w(id).radius = r;
  link_new(id, expect(waiting_threads_));
  for (const std::string& tag : tags) add_tag(label, tag);
  if (fit != nullptr) {  // it holds nothing
    put_inside(id, fit->holders);
    link_crossed(id, fit->met);
  } else {
    meet_new(id);
  }
}

std::string EcHnsw::make_shape(const std::vector<Label>& points, Shape* shape, Vec* centre) const {
  const bool pair = points.size() == 2;
  std::uint32_t ids[3] = {kNone, kNone, kNone};
  for (std::size_t k = 0; k < points.size(); ++k) {
    const std::uint32_t entry = id_of(points[k]);
    if (entry == kNone) return "label not present in the index";
    if (grade_byte(entry) != static_cast<std::uint8_t>(Grade::Point)) return "a pair or a circle is made from points";
    ids[k] = entry;
  }
  const Manifold& m = space_.manifold;
  const Vec va(row(ids[0]), row(ids[0]) + dim_);
  const Vec vb = m.representative(va, Vec(row(ids[1]), row(ids[1]) + dim_));
  if (pair) {
    if (m.same_point(va, vb)) return "the two points of a pair are one point";
    Vec middle(dim_);
    double norm = 0.0;
    for (std::size_t i = 0; i < dim_; ++i) {
      middle[i] = va[i] + vb[i];
      norm += middle[i] * middle[i];
    }
    if (norm < 1e-24) return "the points of a pair are antipodal: no one arc joins them";
    shape->through[0] = ids[0];
    shape->through[1] = ids[1];
    shape->points = 2;
    shape->radius = m.geodesic(va, vb) / 2.0;
    *centre = normalize(middle);
    return {};
  }
  const Vec vc = m.representative(va, Vec(row(ids[2]), row(ids[2]) + dim_));
  if (m.same_point(va, vb) || m.same_point(va, vc) || m.same_point(vb, vc)) return "two of the points of a circle are one point";
  // An orthonormal basis u, v of the directions of the plane through the three points (three
  // points of a sphere are never on one line), then the plane's point nearest the origin.
  Vec u(dim_), v(dim_), foot(dim_);
  for (std::size_t i = 0; i < dim_; ++i) {
    u[i] = vb[i] - va[i];
    v[i] = vc[i] - va[i];
  }
  const double nu = std::sqrt(dot(u, u));
  for (double& x : u) x /= nu;
  const double vu = dot(v, u);
  for (std::size_t i = 0; i < dim_; ++i) v[i] -= vu * u[i];
  const double nv = std::sqrt(dot(v, v));
  if (!(nv > 1e-12)) return "the points of a circle are too close to one line";
  for (double& x : v) x /= nv;
  const double au = dot(va, u);
  const double av = dot(va, v);
  for (std::size_t i = 0; i < dim_; ++i) foot[i] = va[i] - au * u[i] - av * v[i];
  const double nf = std::sqrt(dot(foot, foot));
  std::copy(ids, ids + 3, shape->through);
  shape->points = 3;
  *centre = va;  // a line (a great circle) is routed at its first point
  if (nf < 1e-12) {
    std::fill(foot.begin(), foot.end(), 0.0);
    shape->radius = (std::acos(0.0)) / std::sqrt(m.kappa);
  } else {
    for (std::size_t i = 0; i < dim_; ++i) (*centre)[i] = foot[i] / nf;
    shape->radius = std::acos(std::min(1.0, nf)) / std::sqrt(m.kappa);
  }
  shape->geo.reserve(3 * dim_);
  shape->geo.insert(shape->geo.end(), u.begin(), u.end());
  shape->geo.insert(shape->geo.end(), v.begin(), v.end());
  shape->geo.insert(shape->geo.end(), foot.begin(), foot.end());
  *centre = normalize(*centre);
  return {};
}

std::string EcHnsw::shape_error(const std::vector<Label>& points) const {
  if (points.size() != 2 && points.size() != 3) return "a pair is made from two points and a circle from three";
  Shape shape;
  Vec centre;
  return make_shape(points, &shape, &centre);
}

void EcHnsw::insert_shape(Label label, Shape shape, const Vec& centre, Grade grade, const std::vector<std::string>& tags) {
  const std::uint32_t id = add_graded(label, centre, grade);
  if (grade == Grade::Circle) circle_ids_.push_back(id);
  shapes_.emplace(id, std::move(shape));
  link_new(id, expect(waiting_threads_));
  for (const std::string& tag : tags) add_tag(label, tag);
  meet_new(id);
}

void EcHnsw::insert_pair(Label label, Label a, Label b, const std::vector<std::string>& tags) {
  Shape shape;
  Vec centre;
  const std::string why = make_shape({a, b}, &shape, &centre);
  if (!why.empty()) throw std::invalid_argument(why);
  return insert_shape(label, std::move(shape), centre, Grade::Pair, tags);
}

void EcHnsw::insert_circle(Label label, Label a, Label b, Label c, const std::vector<std::string>& tags) {
  Shape shape;
  Vec centre;
  const std::string why = make_shape({a, b, c}, &shape, &centre);
  if (!why.empty()) throw std::invalid_argument(why);
  return insert_shape(label, std::move(shape), centre, Grade::Circle, tags);
}

void EcHnsw::pair_ends(std::uint32_t x, Vec& a, Vec& b) const {
  const Shape& sh = shapes_.at(x);
  if (!sh.geo.empty()) {
    a.assign(sh.geo.begin(), sh.geo.begin() + static_cast<std::ptrdiff_t>(dim_));
    b.assign(sh.geo.begin() + static_cast<std::ptrdiff_t>(dim_), sh.geo.end());
    return;
  }
  a.assign(row(sh.through[0]), row(sh.through[0]) + dim_);
  b.assign(row(sh.through[1]), row(sh.through[1]) + dim_);
  if (space_.manifold.model == Model::Elliptic) b = space_.manifold.representative(a, b);
}

void EcHnsw::keep_pair_ends(std::uint32_t p) {
  if (grade_at(p) != Grade::Point) return;
  Vec a, b;
  for (const MeetRef& m : meet_list(p)) {
    if (m.how != Meet::End || grade_at(m.id) != Grade::Pair) continue;
    Shape& sh = shapes_.at(m.id);
    if (!sh.geo.empty()) continue;
    pair_ends(m.id, a, b);
    sh.geo.reserve(2 * dim_);
    sh.geo.insert(sh.geo.end(), a.begin(), a.end());
    sh.geo.insert(sh.geo.end(), b.begin(), b.end());
    touch(m.id, kDirtyMeets);
  }
}

namespace {

/// d_E between two points given by their coordinates; +infinity when it is surely more than `limit`.
double between(const Manifold& m, const double* a, const double* b, std::size_t n,
               double limit = std::numeric_limits<double>::infinity()) {
  double out = 0.0;
  measure(m, a, n, &b, 1, 1.0 / std::sqrt(m.kappa), nullptr, 0.0, &out, limit);
  return out;
}

/// Whether a closed ball of radius r holds a point (`point`), or the closed ball of radius rx,
/// whose centre is d from its own; of two equal balls the older holds the newer.
bool covers(double diameter, double r, double d, double rx, bool point, bool older) {
  const double eps = 1e-9 * diameter;
  if (r < diameter && !(d + rx <= r + eps)) return false;
  return point || !(rx >= diameter || d + r <= rx + eps) || older;
}

/// How far a walk needs to know the distance of a centre to tell whether a ball of radius r
/// holds it (covers): all the way for one that holds the whole space.
double cover_reach(double diameter, double r) { return r >= diameter ? std::numeric_limits<double>::infinity() : r + 1e-9 * diameter; }

/// Marks on the nodes for one walk of the links, left from one walk to the next instead of
/// cleared: a mark counts only when it carries the number of the walk under way. Each thread
/// has its own, so walks run on many threads at once (the points of a batch), without locks.
struct WalkMarks {
  std::vector<std::uint32_t> walk;  // the walk that marked each node
  std::vector<std::uint8_t> bits;   // what that walk marked it with
  std::uint32_t now = 0;

  void start(std::size_t nodes) {
    if (walk.size() < nodes) {
      walk.resize(nodes, 0);
      bits.resize(nodes, 0);
    }
    if (++now == 0) {  // the count went round: every old mark is cleared once
      std::fill(walk.begin(), walk.end(), 0);
      now = 1;
    }
  }
  std::uint8_t get(std::uint32_t id) const { return walk[id] == now ? bits[id] : 0; }
  void set(std::uint32_t id, std::uint8_t bit) {
    if (walk[id] != now) {
      walk[id] = now;
      bits[id] = 0;
    }
    bits[id] = static_cast<std::uint8_t>(bits[id] | bit);
  }
};

WalkMarks& walk_marks() {
  thread_local WalkMarks marks;
  return marks;
}

constexpr std::uint8_t kTested = 1;  // holders_of: whether the sphere holds x is known
constexpr std::uint8_t kHolds = 2;   // holders_of: and it does
constexpr std::uint8_t kWalked = 4;  // its links were walked (holders_of, over), or it was reached (gather_inside, under)
constexpr std::uint8_t kReached = 8;  // ball_fits: the second walk was there
constexpr std::uint8_t kNear = 16;    // ball_fits: the first walk found it to meet the ball, and kept how far off it is

}  // namespace

bool EcHnsw::ball_holds(std::uint32_t s, std::uint32_t x, bool* on) const { return holds_at(row(s), node(s).radius, x, s < x, on); }

bool EcHnsw::holds_at(const double* centre, double r, std::uint32_t x, bool older, bool* on) const {
  if (on != nullptr) *on = false;
  const Manifold& m = space_.manifold;
  const double diameter = m.diameter();
  const double eps = 1e-9 * diameter;
  const bool whole = r >= diameter;
  const auto holds_point = [&](const double* p, bool* boundary) {
    if (whole) return true;
    const double d = between(m, centre, p, dim_, r + eps);
    if (boundary != nullptr) *boundary = std::abs(d - r) <= eps;
    return d <= r + eps;
  };
  switch (grade_at(x)) {
    case Grade::Point:
      return holds_point(row(x), on);
    case Grade::Pair: {
      thread_local Vec a, b;
      pair_ends(x, a, b);
      return holds_point(a.data(), nullptr) && holds_point(b.data(), nullptr);
    }
    case Grade::Circle: {
      if (whole) return true;
      // <p, centre> over the circle's points p = foot + rho w (w a unit vector of the plane's
      // directions) runs over [<foot, c> - rho s, <foot, c> + rho s], s = |the projection of c|.
      const double* u = shapes_.at(x).geo.data();
      const double* v = u + dim_;
      const double* foot = v + dim_;
      const double oc = kernels::dot(foot, centre, dim_);
      const double uc = kernels::dot(u, centre, dim_);
      const double vc = kernels::dot(v, centre, dim_);
      const double rho = std::sqrt(std::max(0.0, 1.0 - kernels::dot(foot, foot, dim_)));
      const double spread = rho * std::sqrt(uc * uc + vc * vc);
      const double least = std::cos(r * std::sqrt(m.kappa)) - eps * std::sqrt(m.kappa);
      if (oc - spread >= least) return true;
      return m.model == Model::Elliptic && -(oc + spread) >= least;
    }
    default: {  // a sphere: d + r_x <= r, and of two equal balls the older holds the newer
      const double rx = node(x).radius;
      return covers(diameter, r, between(m, centre, row(x), dim_, cover_reach(diameter, r) - rx), rx, false, older);
    }
  }
}

void EcHnsw::step_add(Step& step, std::uint32_t id, double reach) const {
  const Span& span = span_of(id, false);
  const std::uint32_t k = id & kInSpan;
  const std::size_t at = step.n++;
  const bool point = static_cast<Grade>(span.grade[k]) != Grade::Sphere;
  const double r = point ? 0.0 : span.nodes[k].radius;
  step.ids[at] = id;
  step.point[at] = point;
  step.radius[at] = r;
  step.reach[at] = r >= space_.manifold.diameter() ? std::numeric_limits<double>::infinity() : r + reach;
  step.rows[at] = span.coords.data() + k * dim_;
  math::prefetch(step.rows[at], dim_ * sizeof(double));
}

void EcHnsw::step_measure(Step& step, const double* centre) const {
  measure(space_.manifold, centre, dim_, step.rows, step.n, 1.0 / std::sqrt(space_.manifold.kappa), nullptr, 0.0, step.d,
          std::numeric_limits<double>::infinity(), step.reach);
}

bool EcHnsw::balls_cross(std::uint32_t s, std::uint32_t t, double d) const {
  // More than a point in common (beyond the 1e-9 of the diameter that "on" allows), and
  // neither holds the other.
  const double diameter = space_.manifold.diameter();
  const double rs = node(s).radius;
  const double rt = node(t).radius;
  return d < rs + rt - 1e-9 * diameter && !covers(diameter, rs, d, rt, false, s < t) && !covers(diameter, rt, d, rs, false, t < s);
}

bool EcHnsw::on_circle(std::uint32_t c, const double* p) const {
  // The distance from p (and, elliptic, -p) to the plane of the circle: p is on the sphere.
  const double* u = shapes_.at(c).geo.data();
  const double* v = u + dim_;
  const double* foot = v + dim_;
  const double pu = kernels::dot(p, u, dim_);
  const double pv = kernels::dot(p, v, dim_);
  double plus = 0.0;
  double minus = 0.0;
  for (std::size_t i = 0; i < dim_; ++i) {
    const double along = pu * u[i] + pv * v[i];
    const double e = p[i] - foot[i] - along;
    const double f = -p[i] - foot[i] + along;
    plus += e * e;
    minus += f * f;
  }
  const double tol = 1e-9 * space_.manifold.diameter() * std::sqrt(space_.manifold.kappa);
  if (std::sqrt(plus) <= tol) return true;
  return space_.manifold.model == Model::Elliptic && std::sqrt(minus) <= tol;
}

std::vector<std::uint32_t> EcHnsw::holders_of(std::uint32_t x) const {
  // A sphere that holds x and has no sphere directly inside it that holds x is a smallest one:
  // whatever sphere inside it held x would be reached down the links through spheres holding x.
  WalkMarks& marks = walk_marks();
  marks.start(count_);
  const Grade grade = grade_at(x);
  const bool ball = grade == Grade::Point || grade == Grade::Sphere;
  const double rx = grade == Grade::Sphere ? node(x).radius : 0.0;
  const double diameter = space_.manifold.diameter();
  std::vector<std::uint32_t> out;
  std::vector<std::uint32_t> stack;
  bool deeper = false;
  const auto known = [&](std::uint32_t s, bool holds) {
    marks.set(s, holds ? kTested | kHolds : kTested);
    if (!holds) return;
    deeper = true;
    stack.push_back(s);
  };
  Step step;
  const auto run = [&] {
    step_measure(step, row(x));
    for (std::size_t j = 0; j < step.n; ++j) {
      known(step.ids[j], covers(diameter, step.radius[j], step.d[j], rx, grade == Grade::Point, step.ids[j] < x));
    }
    step.n = 0;
  };
  const auto ask = [&](std::uint32_t s) {
    const std::uint8_t b = marks.get(s);
    if ((b & kTested) != 0) {
      if ((b & kHolds) != 0) known(s, true);
    } else if (s == x || !ball) {
      known(s, s != x && ball_holds(s, x, nullptr));
    } else {
      if (step.n == Step::kMost) run();
      step_add(step, s, 1e-9 * diameter - rx);
    }
  };
  for (const std::uint32_t r : roots_.ids) ask(r);
  run();
  while (!stack.empty()) {
    const std::uint32_t s = stack.back();
    stack.pop_back();
    if ((marks.get(s) & kWalked) != 0) continue;
    marks.set(s, kWalked);
    deeper = false;
    for (const MeetRef& m : meet_list(s)) {
      if (m.how == Meet::Holds && link_grade(m) == Grade::Sphere) ask(m.id);
    }
    run();
    if (!deeper) out.push_back(s);
  }
  std::sort(out.begin(), out.end());
  return out;
}

void EcHnsw::link_meet(std::uint32_t a, std::uint32_t b, Meet how) {
  if (std::any_of(meet_list(a).begin(), meet_list(a).end(), [&](const MeetRef& m) { return m.id == b; })) return;
  // What came with a part may hold or cross another entry and be as it was once that is gone; of any other meeting more is left behind.
  const std::uint32_t past = past_parts();
  if (std::min(a, b) < past && (std::max(a, b) < past || (how != Meet::Overlaps && how != (a < past ? Meet::Holds : Meet::Inside)))) part_changed_ = true;
  meet_list_w(a).push_back(MeetRef{b, how, grade_at(b)});
  meet_list_w(b).push_back(MeetRef{a, converse(how), grade_at(a)});
  touch(a, kDirtyMeets);
  touch(b, kDirtyMeets);
}

void EcHnsw::unlink_meet(std::uint32_t a, std::uint32_t b) {
  const auto drop = [](ShortList<MeetRef>& list, std::uint32_t other) {
    list.erase(std::remove_if(list.begin(), list.end(), [&](const MeetRef& m) { return m.id == other; }), list.end());
  };
  if (std::max(a, b) < past_parts()) part_changed_ = true;
  drop(meet_list_w(a), b);
  drop(meet_list_w(b), a);
  touch(a, kDirtyMeets);
  touch(b, kDirtyMeets);
}

void EcHnsw::put_inside(std::uint32_t x, const std::vector<std::uint32_t>& holders) {
  IdSet& top = grade_at(x) == Grade::Sphere ? roots_ : free_;
  if (holders.empty()) {
    top.add(x);
    return;
  }
  top.erase(x);
  for (const std::uint32_t s : holders) {
    bool on = false;
    ball_holds(s, x, &on);
    link_meet(x, s, on ? Meet::On : Meet::Inside);
  }
}

std::vector<std::uint32_t> EcHnsw::holders_linked(std::uint32_t x) const {
  std::vector<std::uint32_t> out;
  for (const MeetRef& m : meet_list(x)) {
    if ((m.how == Meet::Inside || m.how == Meet::On) && link_grade(m) == Grade::Sphere) out.push_back(m.id);
  }
  return out;
}

void EcHnsw::gather_inside(std::uint32_t s, const std::vector<std::uint32_t>& holders, std::vector<Cand>* met,
                           std::uint32_t* start) {
  // Every entry s holds whose smallest holders do not include a sphere s holds: reached down
  // the links through the spheres that meet s (each holder of such an entry meets s, and so
  // does every sphere above it). What s holds lies in every sphere that holds s, so when one
  // does the walk starts there, the one with the fewest links, and not at the top: in a space
  // of nested spheres it then passes over s's siblings only, not those of every sphere above.
  WalkMarks& marks = walk_marks();
  marks.start(count_);
  std::vector<std::uint32_t> stack;
  std::vector<std::uint32_t> held;
  const double diameter = space_.manifold.diameter();
  const double rs = node(s).radius;
  // As far as a sphere that meets s, and all the way when s holds the whole space.
  const double reach = cover_reach(diameter, rs);
  Step step;
  const auto run = [&] {
    step_measure(step, row(s));
    for (std::size_t j = 0; j < step.n; ++j) {
      const std::uint32_t y = step.ids[j];
      if (covers(diameter, rs, step.d[j], step.radius[j], step.point[j], s < y)) {
        held.push_back(y);
      } else if (!step.point[j] && step.d[j] <= rs + step.radius[j] + 1e-9 * diameter) {
        stack.push_back(y);
        if (met != nullptr) met->push_back(Cand{step.d[j], y});
      }
    }
    step.n = 0;
  };
  const auto offer = [&](std::uint32_t y, Grade grade) {
    if (y == s || (marks.get(y) & kWalked) != 0) return;
    marks.set(y, kWalked);
    if (grade != Grade::Sphere && grade != Grade::Point) {
      if (ball_holds(s, y, nullptr)) held.push_back(y);
      return;
    }
    if (step.n == Step::kMost) run();
    step_add(step, y, reach);
  };
  if (holders.empty()) {
    for (const std::uint32_t r : roots_.ids) offer(r, Grade::Sphere);
    // An entry no sphere holds can be inside s only when no sphere holds s either.
    for (const std::uint32_t f : free_.ids) offer(f, grade_at(f));
    run();
  } else {
    std::uint32_t from = holders[0];
    for (const std::uint32_t h : holders) {
      if (meet_list(h).size() < meet_list(from).size()) from = h;
    }
    marks.set(from, kWalked);
    stack.push_back(from);
    if (start != nullptr) *start = from;
  }
  while (!stack.empty()) {
    const std::uint32_t t = stack.back();
    stack.pop_back();
    for (const MeetRef& m : meet_list(t)) {
      if (m.how == Meet::Holds || m.how == Meet::Through) offer(m.id, link_grade(m));
    }
    run();
  }
  std::sort(held.begin(), held.end());
  for (const std::uint32_t y : held) {
    const std::vector<std::uint32_t> direct = holders_linked(y);
    if (std::any_of(direct.begin(), direct.end(), [&](std::uint32_t d) { return ball_holds(s, d, nullptr); })) continue;
    for (const std::uint32_t d : direct) {
      if (ball_holds(d, s, nullptr)) unlink_meet(y, d);
    }
    put_inside(y, {s});
  }
}

void EcHnsw::cross_new(std::uint32_t s, std::uint32_t start, std::vector<Cand> met) {
  // A sphere t that crosses s meets s, and so does every sphere that holds t: t is reached
  // down the links from a sphere that holds s or from a root, through spheres that meet s
  // (`met`). With a holder h of s, a t that is not inside h meets h (s is in h), does not hold
  // it (it would hold s) and is not inside it, so it crosses h: it is one of h's own crossings.
  if (start != kNone) {
    Step step;
    const auto run = [&] {
      step_measure(step, row(s));
      for (std::size_t j = 0; j < step.n; ++j) met.push_back(Cand{step.d[j], step.ids[j]});
      step.n = 0;
    };
    for (const MeetRef& m : meet_list(start)) {
      if (m.how != Meet::Overlaps) continue;
      if (step.n == Step::kMost) run();
      step_add(step, m.id, node(s).radius);
    }
    run();
  }
  link_crossed(s, met);
}

void EcHnsw::link_crossed(std::uint32_t s, const std::vector<Cand>& met) {
  std::vector<std::uint32_t> cross;
  for (const Cand& t : met) {
    if (balls_cross(s, t.id, t.dist)) cross.push_back(t.id);
  }
  std::sort(cross.begin(), cross.end());
  cross.erase(std::unique(cross.begin(), cross.end()), cross.end());
  for (const std::uint32_t t : cross) link_meet(s, t, Meet::Overlaps);
}

bool EcHnsw::holds_ball(std::uint32_t s, const double* c, double r) const {
  // As ball_holds holds a sphere newer than s: of two equal balls the older holds the newer.
  const Manifold& m = space_.manifold;
  const double diameter = m.diameter();
  const double rs = node(s).radius;
  return covers(diameter, rs, between(m, row(s), c, dim_, cover_reach(diameter, rs) - r), r, false, true);
}

bool EcHnsw::ball_fits(const Vec& c, double r, std::uint32_t first, const std::vector<std::uint32_t>& allowed, Fit* fit, bool apart) const {
  if (first != kNone && !holds_ball(first, c.data(), r)) return false;
  const Manifold& m = space_.manifold;
  const double diameter = m.diameter();
  const double eps = 1e-9 * diameter;
  WalkMarks& marks = walk_marks();
  // The smallest spheres that hold it: each must be allowed. `allowed` holds every sphere above
  // one of its own, and each sphere that holds the ball holds a smallest one, through the links,
  // so then every sphere that holds it is. The ball lies in `first`, so a sphere that holds it
  // and does not hold `first` lies in `first` or crosses it (every crossing is linked,
  // cross_new): the walk goes down the links from `first` and from the spheres that cross it.
  // The spheres it asks about that meet the ball are kept with their distances: the second walk
  // asks about the same ones first.
  marks.start(count_);
  std::vector<std::uint32_t> smallest;
  std::vector<std::uint32_t> stack;
  struct Near {
    std::uint32_t id;
    double d;
    double radius;
  };
  std::vector<Near> near;
  bool deeper = false;
  Step step;
  const auto run = [&] {
    step_measure(step, c.data());
    for (std::size_t j = 0; j < step.n; ++j) {
      const std::uint32_t s = step.ids[j];
      const bool holds = covers(diameter, step.radius[j], step.d[j], r, false, true);
      marks.set(s, holds ? kTested | kHolds : kTested);
      if (r > 0.0 && step.d[j] <= step.radius[j] + r + eps) {
        marks.set(s, kNear);
        near.push_back(Near{s, step.d[j], step.radius[j]});
      }
      if (holds) {
        deeper = true;
        stack.push_back(s);
      }
    }
    step.n = 0;
  };
  // As far as a sphere that holds the ball, or, when it is one, as far as one that meets it.
  const double as_far = r > 0.0 ? r + eps : eps;
  const auto ask = [&](std::uint32_t s) {
    const std::uint8_t b = marks.get(s);
    if ((b & kTested) != 0) {
      if ((b & kHolds) != 0) {
        deeper = true;
        stack.push_back(s);
      }
      return;
    }
    if (step.n == Step::kMost) run();
    step_add(step, s, as_far);
  };
  if (first == kNone) {  // it is to lie in none: every sphere that would hold it lies in one at the top, or is one
    for (const std::uint32_t s : roots_.ids) ask(s);
  } else {
    marks.set(first, kTested | kHolds);
    stack.push_back(first);
    for (const MeetRef& link : meet_list(first)) {
      if (link.how == Meet::Overlaps) ask(link.id);
    }
  }
  run();
  if (first == kNone && !stack.empty()) return false;
  while (!stack.empty()) {
    const std::uint32_t s = stack.back();
    stack.pop_back();
    if ((marks.get(s) & kWalked) != 0) continue;
    marks.set(s, kWalked);
    deeper = false;
    for (const MeetRef& link : meet_list(s)) {
      if (link.how == Meet::Holds && link_grade(link) == Grade::Sphere) ask(link.id);
    }
    run();
    if (deeper) continue;
    if (!std::binary_search(allowed.begin(), allowed.end(), s)) return false;
    smallest.push_back(s);
  }
  std::sort(smallest.begin(), smallest.end());
  std::uint32_t from = smallest.empty() ? kNone : smallest.front();
  for (const std::uint32_t h : smallest) {
    if (meet_list(h).size() < meet_list(from).size()) from = h;
  }
  // A point holds nothing and crosses nothing, but it goes on no entry: a point on its spot would
  // lie in the same spheres, so it is linked to each of those directly. Two points no further
  // apart than eps are no further apart along any one axis, so one coordinate rules out nearly all.
  if (r == 0.0) {
    const double off = 1.5 * eps * std::sqrt(m.kappa);
    const auto on_it = [&](std::uint32_t p) {
      const double* y = row(p);
      if (std::abs(y[0] - c[0]) > off && (m.model != Model::Elliptic || std::abs(y[0] + c[0]) > off)) return false;
      return holds_at(c.data(), 0.0, p, false, nullptr);
    };
    if (apart && from != kNone) {
      for (const MeetRef& link : meet_list(from)) {
        if (link.how == Meet::Holds && link_grade(link) == Grade::Point && on_it(link.id)) return false;
      }
    }
    fit->holders = std::move(smallest);
    fit->met.clear();
    return true;
  }
  // What it would hold lies in each of those: down the links from the one with the fewest,
  // through the spheres that meet the ball (gather_inside's walk).
  std::vector<Cand> met;
  stack.clear();
  if (from != kNone) {
    marks.set(from, kReached);
    stack.push_back(from);
  }
  // Whether y, at d, is not in the way: held by the ball, or a sphere the ball would cross too
  // deep. A sphere it would cross, neither holding the other, it crosses no deeper than to the
  // other's centre: neither holds the centre of the other. Else a sphere crossed more deeply
  // would lie almost all in another, with no room left in it for what it is to hold.
  const auto clear = [&](std::uint32_t y, double d, double ry, bool point, bool below) {
    if (below && covers(diameter, r, d, ry, point, false)) return false;
    if (point || d > ry + r + eps) return true;  // not a sphere it meets
    if (!covers(diameter, ry, d, r, false, true) && (d < r - eps || d < ry - eps)) return false;
    met.push_back(Cand{d, y});
    if (below) stack.push_back(y);
    return true;
  };
  const auto all_clear = [&](bool below) {
    step_measure(step, c.data());
    const std::size_t n = step.n;
    step.n = 0;
    for (std::size_t j = 0; j < n; ++j) {
      if (!clear(step.ids[j], step.d[j], step.radius[j], step.point[j], below)) return false;
    }
    return true;
  };
  const auto look = [&](std::uint32_t y, bool below) {
    const std::uint8_t b = marks.get(y);
    if ((b & kReached) != 0) return true;
    marks.set(y, kReached);
    if ((b & kNear) != 0) {
      const auto known = std::find_if(near.begin(), near.end(), [y](const Near& e) { return e.id == y; });
      return clear(y, known->d, known->radius, false, below);
    }
    if ((b & kTested) != 0 && (b & kHolds) == 0) return true;  // too far off to meet it
    if (step.n == Step::kMost && !all_clear(below)) return false;
    step_add(step, y, as_far);
    return true;
  };
  const auto free_of = [&](std::uint32_t y, Grade grade) {
    if (grade == Grade::Sphere || grade == Grade::Point) return look(y, true);
    return !holds_at(c.data(), r, y, false, nullptr);
  };
  if (from == kNone) {
    for (const IdSet* top : {&roots_, &free_}) {
      for (const std::uint32_t y : top->ids) {
        if (!free_of(y, grade_at(y))) return false;
      }
    }
    if (!all_clear(true)) return false;
  }
  while (!stack.empty()) {
    const std::uint32_t t = stack.back();
    stack.pop_back();
    for (const MeetRef& link : meet_list(t)) {
      if ((link.how == Meet::Holds || link.how == Meet::Through) && !free_of(link.id, link_grade(link))) return false;
    }
    if (!all_clear(true)) return false;
  }
  // A sphere it would cross that is not inside `from` meets `from` and crosses it (the ball
  // lies in `from`), so it is one of the crossings linked to `from`.
  if (from != kNone) {
    for (const MeetRef& link : meet_list(from)) {
      if (link.how == Meet::Overlaps && !look(link.id, false)) return false;
    }
  }
  if (!all_clear(false)) return false;
  fit->holders = std::move(smallest);
  fit->met = std::move(met);
  return true;
}

Vec EcHnsw::deepest_point(const std::vector<std::uint32_t>& in, const Vec& start, double* depth) const {
  const Manifold& m = space_.manifold;
  if (in.empty()) {
    *depth = 0.5 * m.diameter();
    return normalize(start);
  }
  std::vector<double> away;
  const auto least = [&](const Vec& x, std::uint32_t* worst) {
    geodesic_batch(x.data(), in, away);
    double v = std::numeric_limits<double>::infinity();
    for (std::size_t j = 0; j < in.size(); ++j) {
      const double slack = node(in[j]).radius - away[j];
      if (slack < v) {
        v = slack;
        *worst = in[j];
      }
    }
    return v;
  };
  const auto centre = [&](std::uint32_t s) { return Vec(row(s), row(s) + dim_); };
  std::uint32_t worst = in.front();
  if (in.size() == 1) {
    *depth = node(in.front()).radius;
    return centre(in.front());
  }
  // Two spheres: on the arc between their centres, where they are as deep as each other.
  const Vec a = centre(in[0]);
  const Vec b = centre(in[1]);
  const double d = between(m, a.data(), b.data(), dim_);
  const double t = d > 0.0 ? std::clamp((d + node(in[0]).radius - node(in[1]).radius) / (2.0 * d), 0.0, 1.0) : 0.0;
  Vec best = m.arc_point(a, b, t);
  double most = least(best, &worst);
  if (in.size() == 2) {
    *depth = most;
    return best;
  }
  // More: from the best of that, `start` and the centres, steps toward the centre of the
  // sphere the point is least deep in, each shorter (as Badoiu and Clarkson find the
  // smallest ball about balls).
  const auto offer = [&](const Vec& x) {
    std::uint32_t w = worst;
    const double v = least(x, &w);
    if (v > most) {
      most = v;
      best = x;
    }
  };
  offer(normalize(start));
  for (const std::uint32_t s : in) offer(centre(s));
  Vec x = best;
  for (int k = 0; k < 128; ++k) {
    (void)least(x, &worst);
    x = m.arc_point(x, centre(worst), 1.0 / (k + 2.0));
    offer(x);
  }
  *depth = most;
  return best;
}

bool EcHnsw::fit_in(const std::vector<std::uint32_t>& in, const Vec& start, double radius, std::uint32_t first,
                    const std::vector<std::uint32_t>& allowed, std::uint64_t seed, Vec* centre, double* r, Fit* fit, bool apart) const {
  const Manifold& m = space_.manifold;
  double depth = 0.0;
  const Vec x = deepest_point(in, start, &depth);
  if (!(depth > 1e-9 * m.diameter())) return false;
  // The tangent space at x: the axes, the least aligned with x first, less what lies along x
  // and along those before (Gram-Schmidt). Its directions: 48 drawn from `seed` (splitmix64),
  // which fall between the axes and their diagonals, where a program that places siblings along
  // those has put them; then +-b_k.
  std::vector<std::size_t> axes(dim_);
  for (std::size_t k = 0; k < dim_; ++k) axes[k] = k;
  std::stable_sort(axes.begin(), axes.end(), [&](std::size_t p, std::size_t q) { return std::fabs(x[p]) < std::fabs(x[q]); });
  std::vector<Vec> basis;
  for (const std::size_t k : axes) {
    if (basis.size() + 1 == dim_) break;
    Vec v(dim_, 0.0);
    v[k] = 1.0;
    const double along = dot(v, x);
    for (std::size_t i = 0; i < dim_; ++i) v[i] -= along * x[i];
    for (const Vec& b : basis) {
      const double on = dot(v, b);
      for (std::size_t i = 0; i < dim_; ++i) v[i] -= on * b[i];
    }
    const double n = norm(v);
    if (n > 1e-6) {
      for (double& e : v) e /= n;
      basis.push_back(std::move(v));
    }
  }
  std::vector<Vec> dirs;
  std::uint64_t z = seed;
  const auto next = [&z] {
    z += 0x9E3779B97F4A7C15ULL;
    std::uint64_t v = z;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ULL;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBULL;
    return v ^ (v >> 31);
  };
  for (int k = 0; k < 48; ++k) {
    Vec v(dim_, 0.0);
    for (const Vec& b : basis) {
      const double a = static_cast<double>(next() >> 11) * 0x1.0p-52 - 1.0;  // in [-1, 1)
      for (std::size_t i = 0; i < dim_; ++i) v[i] += a * b[i];
    }
    const double n = norm(v);
    if (n > 1e-9) {
      for (double& e : v) e /= n;
      dirs.push_back(std::move(v));
    }
  }
  for (const Vec& b : basis) {
    dirs.push_back(b);
    Vec neg = b;
    for (double& e : neg) e = -e;
    dirs.push_back(std::move(neg));
  }
  // About x, then about it in each direction, out to nine tenths of the room the ball leaves
  // and then half as far: a point delta from x lies at least depth - delta inside each sphere,
  // so a ball of radius rr there lies in all of them while delta <= depth - rr. Then smaller.
  double rr = std::min(radius, 0.5 * depth);
  for (int smaller = 0; smaller < 3; ++smaller, rr *= 0.5) {
    if (smaller > 0 && rr == 0.0) break;  // a point is no smaller the second time
    if (ball_fits(x, rr, first, allowed, fit, apart)) {
      *centre = x;
      *r = rr;
      return true;
    }
    for (const double part : {0.9, 0.45}) {
      const double angle = (depth - rr) * part * std::sqrt(m.kappa);
      for (const Vec& u : dirs) {
        Vec y(dim_);
        for (std::size_t i = 0; i < dim_; ++i) y[i] = x[i] * std::cos(angle) + u[i] * std::sin(angle);
        y = normalize(y);
        if (ball_fits(y, rr, first, allowed, fit, apart)) {
          *centre = std::move(y);
          *r = rr;
          return true;
        }
      }
    }
  }
  return false;
}

std::vector<std::uint32_t> EcHnsw::fit_within(Label label, const Vec& centre, const std::vector<Label>& within) const {
  if (centre.size() != dim_) throw std::invalid_argument("vector dimension does not match the space");
  if (id_of(label) != kNone) throw std::invalid_argument("label already present in the index");
  if (within.empty()) throw std::invalid_argument("a sphere is fitted within one sphere at least");
  std::vector<std::uint32_t> in;
  for (const Label w : within) {
    const std::uint32_t id = node_of(w);
    if (grade_at(id) != Grade::Sphere) throw std::invalid_argument("a sphere is fitted within spheres");
    if (std::find(in.begin(), in.end(), id) == in.end()) in.push_back(id);
  }
  return in;
}

EcHnsw::Place EcHnsw::find_place(std::uint64_t seed, const Vec& centre, double r0, const std::vector<std::uint32_t>& in, bool apart) const {
  // What it may lie in: those spheres and every sphere above them.
  const std::vector<std::uint32_t> allowed = and_above(in);
  const Manifold& m = space_.manifold;
  const auto held = [&](const Vec& c, double r) {
    std::vector<std::uint32_t> out;
    for (const std::uint32_t s : in) {
      if (holds_ball(s, c.data(), r)) out.push_back(s);
    }
    return out;
  };
  // The sphere of a set a ball in all of them is checked from: the smallest (it holds the least below it).
  const auto smallest = [&](const std::vector<std::uint32_t>& set) {
    std::uint32_t best = set.front();
    for (const std::uint32_t s : set) {
      if (node(s).radius < node(best).radius || (node(s).radius == node(best).radius && s < best)) best = s;
    }
    return best;
  };
  const Vec c0 = normalize(centre);
  Vec at;
  double r = 0.0;
  std::vector<std::uint32_t> lies;  // the spheres of `in` the ball lies in
  Fit fit, now_fit;
  // Where it is proposed, when it fits there: in the spheres of `in` that hold it.
  bool alone = false;  // in no sphere, as none was given
  if (in.empty()) {
    alone = true;
    if (ball_fits(c0, r0, kNone, allowed, &fit, apart)) {
      at = c0;
      r = r0;
    } else {
      alone = fit_in(in, c0, r0, kNone, allowed, seed, &at, &r, &fit, apart);
    }
  } else {
    const std::vector<std::uint32_t> holding = held(c0, r0);
    if (!holding.empty() && ball_fits(c0, r0, smallest(holding), allowed, &fit, apart)) {
      at = c0;
      r = r0;
      lies = holding;
    }
  }
  // Else, or when it does not lie in them all: in the lens of all of them when it fits there, else of all but one, and so
  // on, as long as that is more of them than the proposal lies in. The one left out: of those that meet the fewest of the
  // rest, the one that misses them by most; when each meets every other, the one the point deepest in them lies furthest
  // out of; then the smallest; then the one put in last. Which spheres it lies in is decided by where they are, not by
  // the order they are given in.
  if (lies.size() < in.size()) {
    const std::size_t k = in.size();
    const double eps = 1e-9 * m.diameter();
    std::vector<double> d(k * k, 0.0);
    std::vector<double> from_one;
    for (std::size_t i = 0; i < k; ++i) {
      geodesic_batch(row(in[i]), in, from_one);
      std::copy(from_one.begin(), from_one.end(), d.begin() + static_cast<std::ptrdiff_t>(i * k));
    }
    std::vector<std::size_t> set(k);
    for (std::size_t i = 0; i < k; ++i) set[i] = i;
    const auto ids = [&] {
      std::vector<std::uint32_t> out;
      for (const std::size_t i : set) out.push_back(in[i]);
      return out;
    };
    // Of candidates as good by the measure before, the smallest, then the one put in last.
    const auto later = [&](std::size_t a, std::size_t b) {
      const double ra = node(in[a]).radius;
      const double rb = node(in[b]).radius;
      return ra < rb || (ra == rb && in[a] > in[b]);
    };
    while (set.size() > lies.size()) {
      bool all_meet = true;
      std::vector<std::size_t> met(set.size(), 0);
      std::vector<double> miss(set.size(), 0.0);
      for (std::size_t a = 0; a < set.size(); ++a) {
        for (std::size_t b = 0; b < set.size(); ++b) {
          if (a == b) continue;
          const double gap = d[set[a] * k + set[b]] - node(in[set[a]]).radius - node(in[set[b]]).radius;
          if (gap <= eps) {
            ++met[a];
          } else {
            miss[a] += gap;
            all_meet = false;
          }
        }
      }
      if (all_meet) {
        const std::vector<std::uint32_t> spheres = ids();
        Vec c;
        double rc = 0.0;
        if (fit_in(spheres, c0, r0, smallest(spheres), allowed, seed, &c, &rc, &now_fit, apart)) {
          std::vector<std::uint32_t> now = held(c, rc);
          if (now.size() > lies.size()) {
            at = std::move(c);
            r = rc;
            lies = std::move(now);
            fit = std::move(now_fit);
          }
          break;
        }
      }
      if (set.size() == 1) break;
      std::size_t out = 0;
      if (!all_meet) {
        for (std::size_t a = 1; a < set.size(); ++a) {
          const bool fewer = met[a] < met[out];
          const bool same = met[a] == met[out];
          if (fewer || (same && (miss[a] > miss[out] + eps || (miss[a] >= miss[out] - eps && later(set[a], set[out]))))) out = a;
        }
      } else {
        double depth = 0.0;
        const std::vector<std::uint32_t> all = ids();
        const Vec x = deepest_point(all, c0, &depth);
        std::vector<double> slack;
        geodesic_batch(x.data(), all, slack);
        for (std::size_t a = 0; a < set.size(); ++a) slack[a] = node(all[a]).radius - slack[a];
        for (std::size_t a = 1; a < set.size(); ++a) {
          if (slack[a] < slack[out] - eps || (slack[a] <= slack[out] + eps && later(set[a], set[out]))) out = a;
        }
      }
      set.erase(set.begin() + static_cast<std::ptrdiff_t>(out));
    }
    // None of them together: in one alone, the widest first.
    if (lies.empty()) {
      std::vector<std::size_t> order(k);
      for (std::size_t i = 0; i < k; ++i) order[i] = i;
      std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return later(b, a); });
      for (const std::size_t i : order) {
        Vec c;
        double rc = 0.0;
        if (fit_in({in[i]}, c0, r0, in[i], allowed, seed, &c, &rc, &fit, apart)) {
          at = std::move(c);
          r = rc;
          lies = held(at, r);
          break;
        }
      }
    }
  }
  // In the order of `in`.
  Place place;
  for (const std::uint32_t s : in) {
    if (std::find(lies.begin(), lies.end(), s) != lies.end()) place.lies.push_back(labels_[s]);
  }
  place.found = alone || !place.lies.empty();
  place.at = std::move(at);
  place.radius = r;
  place.fit = std::move(fit);
  return place;
}

std::vector<std::vector<Label>> EcHnsw::fit_spheres(const std::vector<Label>& labels, const std::vector<Vec>& centres,
                                                    const std::vector<double>& radii, const std::vector<std::vector<Label>>& withins,
                                                    const std::vector<std::vector<std::string>>& tags, unsigned threads) {
  const std::size_t n = labels.size();
  if (centres.size() != n || radii.size() != n || withins.size() != n || (!tags.empty() && tags.size() != n)) {
    throw std::invalid_argument("fit_spheres needs one centre, one radius and one list of spheres for each label");
  }
  std::vector<std::vector<std::uint32_t>> in(n);
  std::vector<double> r(n);
  {
    std::unordered_set<Label> seen;
    seen.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
      in[i] = fit_within(labels[i], centres[i], withins[i]);
      r[i] = clamp_radius(radii[i]);
      if (r[i] <= 0.0) throw std::invalid_argument("a sphere's radius must be greater than 0");
      if (!seen.insert(labels[i]).second) throw std::invalid_argument("label already present in the index");
    }
  }
  if (!metric_->concurrent()) threads = 1;
  waiting_threads_ = threads;
  std::vector<std::vector<Label>> out(n);
  // Each part's spheres look for their places on the threads, by what is in before the part, and go in one after the other.
  // One put in before another of its part holds none of the spheres that other may lie in, so it only takes places away: where
  // it does not meet the place the other found, that is the one the other would find with it in, and where it does, the other
  // looks again.
  constexpr std::size_t kPart = 64;
  const double eps = 1e-9 * space_.manifold.diameter();
  const std::vector<std::string> none;
  std::vector<Place> places;
  std::vector<std::uint32_t> fresh;
  for (std::size_t first = 0; first < n; first += kPart) {
    const std::size_t count = std::min(kPart, n - first);
    places.assign(count, Place{});
    parallel_for(count, threads, [&](std::size_t i) { places[i] = find_place(labels[first + i], centres[first + i], r[first + i], in[first + i]); });
    fresh.clear();
    for (std::size_t i = 0; i < count; ++i) {
      const std::size_t at = first + i;
      Place& place = places[i];
      if (place.lies.empty()) continue;  // no room for it before, and there is less now
      const bool met = std::any_of(fresh.begin(), fresh.end(), [&](std::uint32_t s) {
        return between(space_.manifold, row(s), place.at.data(), dim_) <= node(s).radius + place.radius + eps;
      });
      if (met) place = find_place(labels[at], centres[at], r[at], in[at]);
      if (place.lies.empty()) continue;
      (void)insert_sphere(labels[at], place.at, place.radius, tags.empty() ? none : tags[at], &place.fit);
      fresh.push_back(id_of(labels[at]));
      out[at] = std::move(place.lies);
    }
  }
  return out;
}

std::vector<std::vector<Label>> EcHnsw::fit_points(const std::vector<Label>& labels, const std::vector<Vec>& centres,
                                                   const std::vector<std::vector<Label>>& withins,
                                                   const std::vector<std::vector<std::string>>& tags, unsigned threads) {
  const std::size_t n = labels.size();
  if (centres.size() != n || withins.size() != n || (!tags.empty() && tags.size() != n)) {
    throw std::invalid_argument("fit_points needs one centre and one list of spheres for each label");
  }
  std::vector<std::vector<std::uint32_t>> in(n);
  {
    std::unordered_set<Label> seen;
    seen.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
      in[i] = fit_within(labels[i], centres[i], withins[i]);
      if (!seen.insert(labels[i]).second) throw std::invalid_argument("label already present in the index");
    }
  }
  if (!metric_->concurrent()) threads = 1;
  std::vector<std::vector<Label>> out(n);
  // A point lies where the spheres are and holds nothing, so where one goes does not depend on the others, but for two that
  // would go on one spot: each part's points look for their places on the threads, and one that found the spot of a point of
  // its part before it looks again once that is in.
  constexpr std::size_t kPart = 256;
  const double eps = 1e-9 * space_.manifold.diameter();
  std::vector<Place> places;
  std::vector<std::size_t> order;
  std::vector<std::uint8_t> taken;
  for (std::size_t first = 0; first < n; first += kPart) {
    const std::size_t count = std::min(kPart, n - first);
    places.assign(count, Place{});
    parallel_for(count, threads, [&](std::size_t i) { places[i] = find_place(labels[first + i], centres[first + i], 0.0, in[first + i]); });
    // By their first number, two on one spot are near each other.
    order.clear();
    for (std::size_t i = 0; i < count; ++i) {
      if (!places[i].lies.empty()) order.push_back(i);
    }
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
      return places[a].at[0] < places[b].at[0] || (places[a].at[0] == places[b].at[0] && a < b);
    });
    taken.assign(count, 0);
    for (std::size_t a = 0; a < order.size(); ++a) {
      for (std::size_t b = a + 1; b < order.size() && places[order[b]].at[0] - places[order[a]].at[0] <= eps; ++b) {
        if (between(space_.manifold, places[order[a]].at.data(), places[order[b]].at.data(), dim_) <= eps) {
          taken[std::max(order[a], order[b])] = 1;
        }
      }
    }
    std::vector<Label> new_labels;
    std::vector<Vec> new_places;
    std::vector<std::vector<std::uint32_t>> new_holders;
    for (std::size_t i = 0; i < count; ++i) {
      if (places[i].lies.empty() || taken[i] != 0) continue;
      out[first + i] = std::move(places[i].lies);
      new_labels.push_back(labels[first + i]);
      new_places.push_back(std::move(places[i].at));
      new_holders.push_back(std::move(places[i].fit.holders));
    }
    if (!new_labels.empty()) (void)insert_batch(new_labels, new_places, &new_holders, threads);
    if (!tags.empty()) {
      for (std::size_t i = 0; i < count; ++i) {
        if (out[first + i].empty()) continue;
        for (const std::string& tag : tags[first + i]) add_tag(labels[first + i], tag);
      }
    }
    for (std::size_t i = 0; i < count; ++i) {
      if (taken[i] == 0) continue;
      const std::size_t at = first + i;
      Place place = find_place(labels[at], centres[at], 0.0, in[at]);
      if (place.lies.empty()) continue;
      (void)insert_point(labels[at], place.at, tags.empty() ? std::vector<std::string>{} : tags[at]);
      out[at] = std::move(place.lies);
    }
  }
  return out;
}

void EcHnsw::meet_new(std::uint32_t x) {
  const Grade grade = grade_at(x);
  const std::vector<std::uint32_t> holders = holders_of(x);
  put_inside(x, holders);
  switch (grade) {
    case Grade::Point: {
      // The circles it lies on, in the order they were made.
      for (const std::uint32_t c : circle_ids_) {
        if (!dead(c) && on_circle(c, row(x))) link_meet(x, c, Meet::On);
      }
      break;
    }
    case Grade::Pair: {
      const Shape& sh = shapes_.at(x);
      for (const std::uint32_t p : sh) link_meet(p, x, Meet::End);
      // The circles both ends lie on: those the first end is on that hold the second.
      Vec a, b;
      pair_ends(x, a, b);
      for (const MeetRef& m : ShortList<MeetRef>(meet_list(sh.through[0]))) {
        if (m.how != Meet::On || grade_at(m.id) != Grade::Circle) continue;
        if (on_circle(m.id, a.data()) && on_circle(m.id, b.data())) link_meet(x, m.id, Meet::On);
      }
      break;
    }
    case Grade::Circle: {
      std::vector<std::uint32_t> on;
      for (std::uint32_t p = 0; p < count_; ++p) {
        if (!dead(p) && grade_at(p) == Grade::Point && on_circle(x, row(p))) on.push_back(p);
      }
      for (const std::uint32_t p : on) link_meet(p, x, Meet::On);
      // The pairs whose ends are both on it.
      Vec a, b;
      for (const std::uint32_t p : on) {
        for (const MeetRef& m : ShortList<MeetRef>(meet_list(p))) {
          if (m.how != Meet::End || grade_at(m.id) != Grade::Pair) continue;
          pair_ends(m.id, a, b);
          if (on_circle(x, a.data()) && on_circle(x, b.data())) link_meet(m.id, x, Meet::On);
        }
      }
      break;
    }
    default: {
      std::vector<Cand> met;
      std::uint32_t start = kNone;
      gather_inside(x, holders, &met, &start);
      cross_new(x, start, std::move(met));
      break;
    }
  }
}

void EcHnsw::unmeet(std::uint32_t x, bool keep_ends) {
  if (grade_at(x) == Grade::Sphere) {
    // What x held directly goes to the spheres that held x, unless it lies in a sphere inside them.
    const std::vector<std::uint32_t> above = holders_linked(x);
    std::vector<std::uint32_t> below;
    for (const MeetRef& m : meet_list(x)) {
      if (m.how == Meet::Holds || m.how == Meet::Through) below.push_back(m.id);
    }
    for (const std::uint32_t y : below) {
      unlink_meet(y, x);
      const std::vector<std::uint32_t> rest = holders_linked(y);
      std::vector<std::uint32_t> add;
      for (const std::uint32_t h : above) {
        if (std::any_of(rest.begin(), rest.end(), [&](std::uint32_t d) { return ball_holds(h, d, nullptr); })) continue;
        if (ball_holds(h, y, nullptr)) {
          add.push_back(h);
        } else {
          say_inside(y, h);
        }
      }
      if (!add.empty()) {
        put_inside(y, add);
      } else if (at_top(y)) {
        put_inside(y, {});  // held by nothing now: back at the top
      }
    }
  }
  for (const MeetRef& m : ShortList<MeetRef>(meet_list(x))) {
    if (!keep_ends || m.how != Meet::End) unlink_meet(x, m.id);
  }
  roots_.erase(x);
  free_.erase(x);
}

void EcHnsw::rebuild_roots() {
  roots_.clear();
  free_.clear();
  for (std::uint32_t id = 0; id < count_; ++id) {
    trim_now();
    if (dead(id) || !at_top(id)) continue;
    (grade_at(id) == Grade::Sphere ? roots_ : free_).add(id);
  }
}

Grade EcHnsw::grade_of(Label label) const {
  const std::uint32_t entry = id_of(label);
  return entry == kNone ? Grade::None : grade_at(entry);
}

std::vector<Label> EcHnsw::meets(Label label, Meet how) const {
  const std::uint32_t id = node_of(label);
  std::vector<Label> out;
  if (how == Meet::Joins) {
    if (grade_at(id) != Grade::Pair) return out;
    for (const std::uint32_t p : shapes_.at(id)) {
      if (!dead(p)) out.push_back(labels_[p]);
    }
    return out;
  }
  for (const MeetRef& m : meet_list(id)) {
    if (m.how == how) out.push_back(labels_[m.id]);
  }
  std::sort(out.begin(), out.end());
  return out;
}

// --- things put in by what they lie in: their places worked out ---------------------------------

bool EcHnsw::at_top(std::uint32_t x) const {
  const std::vector<std::uint32_t> holders = holders_linked(x);
  return std::none_of(holders.begin(), holders.end(), [&](std::uint32_t h) { return ball_holds(h, x, nullptr); });
}

bool EcHnsw::waits(std::uint32_t id) const {
  const std::size_t group = group_of(id);
  return group == 0 ? std::binary_search(waiting_.begin(), waiting_.end(), id) : links_of_group(group).state.load(std::memory_order_acquire) != kLinked;
}

bool EcHnsw::wait_no_more(std::uint32_t id) {
  if (!waits(id)) return false;
  const std::size_t group = group_of(id);
  links_of_group(group).making.reset();  // begun with it
  if (group != 0) return true;
  waiting_.erase(std::lower_bound(waiting_.begin(), waiting_.end(), id));
  return true;
}

void EcHnsw::say_inside(std::uint32_t x, std::uint32_t h) {
  unlink_meet(x, h);  // spheres that cross
  link_meet(x, h, Meet::Inside);
}

void EcHnsw::meet_holders(std::uint32_t x, const std::vector<Label>& holders) {
  meet_new(x);
  for (const Label h : holders) {
    const std::vector<Hit> all = over(labels_[x]);
    if (std::none_of(all.begin(), all.end(), [h](const Hit& hit) { return hit.label == h; })) say_inside(x, id_of(h));
  }
}

EcHnsw::Kept EcHnsw::take_out(std::uint32_t x) {
  Kept k;
  k.label = labels_[x];
  k.grade = grade_at(x);
  k.at.assign(row(x), row(x) + dim_);
  k.radius = node(x).radius;
  for (const std::uint32_t h : holders_linked(x)) k.holders.push_back(labels_[h]);
  k.tags = tags_of(k.label);
  for (const EdgeRef& e : out_list(x)) k.edges.push_back(Edge{k.label, e.tag, labels_[e.other]});
  for (const EdgeRef& e : in_list(x)) {
    if (e.other != x) k.edges.push_back(Edge{labels_[e.other], e.tag, k.label});
  }
  (void)remove(k.label);
  return k;
}

void EcHnsw::put_back(const Kept& k) {
  const Vec unit = normalize(k.at);
  const std::uint32_t id = add_node(k.label, unit, space_.omega(unit));
  set_grade(id, static_cast<std::uint8_t>(k.grade));
  node_w(id).radius = k.radius;
  link_new(id, expect(waiting_threads_));
  for (const std::string& tag : k.tags) add_tag(k.label, tag);
  meet_holders(id, k.holders);
}

/// The least radius of a sphere that things are put in, of the diameter: smaller, it would be full soon.
constexpr double kLeastRoom = 1e-4;

double EcHnsw::room(const Vec& c, const std::vector<Label>& holders) const {
  const Manifold& m = space_.manifold;
  double r = 0.25 * m.diameter();
  std::vector<std::uint32_t> in;  // the first above it that hold it where it is
  std::vector<std::uint32_t> beside;
  std::vector<std::uint32_t> up;
  for (const Label label : holders) up.push_back(id_of(label));
  for (std::size_t i = 0; i < up.size(); ++i) {
    const std::uint32_t h = up[i];
    if (std::find(up.begin(), up.begin() + static_cast<std::ptrdiff_t>(i), h) != up.begin() + static_cast<std::ptrdiff_t>(i)) continue;
    const double inside = node(h).radius - between(m, row(h), c.data(), dim_);
    if (inside <= 0.0) {
      for (const std::uint32_t a : holders_linked(h)) up.push_back(a);
      continue;
    }
    in.push_back(h);
    r = std::min(r, 0.9 * inside);
    for (const MeetRef& link : meet_list(h)) {
      if (link.how == Meet::Holds || link.how == Meet::Through) beside.push_back(link.id);
    }
  }
  if (in.empty()) {
    beside = roots_.ids;
    beside.insert(beside.end(), free_.ids.begin(), free_.ids.end());
  }
  // As far as half of the way to what lies nearest beside it, so that this has as much room when something is put in it.
  std::vector<double> away;
  geodesic_batch(c.data(), beside, away);
  for (std::size_t i = 0; i < beside.size(); ++i) {
    const double gap = away[i] - node(beside[i]).radius;
    if (gap > 0.0) r = std::min(r, 0.5 * gap);
  }
  // And no further than where it holds nothing and lies in the same spheres.
  const std::vector<std::uint32_t> allowed = and_above(in);
  std::uint32_t first = kNone;
  for (const std::uint32_t h : in) {
    if (first == kNone || node(h).radius < node(first).radius) first = h;
  }
  Fit fit;
  while (r > kLeastRoom * m.diameter()) {
    if (ball_fits(c, r, first, allowed, &fit)) return r;
    r *= 0.5;
  }
  return 0.0;
}

std::vector<std::uint32_t> EcHnsw::and_above(std::vector<std::uint32_t> spheres) const {
  WalkMarks& marks = walk_marks();
  marks.start(count_);
  std::vector<std::uint32_t> out;
  while (!spheres.empty()) {
    const std::uint32_t s = spheres.back();
    spheres.pop_back();
    if ((marks.get(s) & kWalked) != 0) continue;
    marks.set(s, kWalked);
    out.push_back(s);
    for (const std::uint32_t h : holders_linked(s)) spheres.push_back(h);
  }
  std::sort(out.begin(), out.end());
  return out;
}

void EcHnsw::widen(Label label) {
  const std::uint32_t x = id_of(label);
  std::vector<Label> holders;
  for (const std::uint32_t h : holders_linked(x)) holders.push_back(labels_[h]);
  if (waits(x)) {  // it has no links yet: it goes over to the spheres where it is
    keep_pair_ends(x);
    unmeet(x);
    const double r = room(Vec(row(x), row(x) + dim_), holders);
    if (r > 0.0) {
      links_of_group(group_of(x)).making.reset();
      unroute(x);
      --clive_[static_cast<std::size_t>(channel_of(x))];
      set_grade(x, static_cast<std::uint8_t>(Grade::Sphere));
      ++clive_[static_cast<std::size_t>(channel_of(x))];
      node_w(x).radius = r;
      touch(x, kDirtyNode);
      meet_holders(x, holders);
      return;
    }
  }
  Kept k = take_out(x);
  k.holders = std::move(holders);
  widen_near(k);
  put_back(k);
  put_edges(k);
}

void EcHnsw::widen_near(Kept& k) const {
  k.grade = Grade::Sphere;
  k.radius = room(k.at, k.holders);
  if (k.radius > 0.0) return;
  // Something lies on its very spot: it goes a little beside it. Where there is no room it goes another way from the middle of
  // what holds it, then in a sphere above that, twice as wide each time, and at last at the top.
  std::vector<std::uint32_t> above;
  for (const Label h : k.holders) above.push_back(id_of(h));
  above = and_above(std::move(above));
  std::sort(above.begin(), above.end(), [&](std::uint32_t a, std::uint32_t b) { return node(a).radius < node(b).radius; });
  std::vector<Label> in = k.holders;
  Rng rng(k.label);
  const Vec about = normalize(k.at);
  double wide = 8.0 * kLeastRoom * space_.manifold.diameter();
  for (int turn = 1; k.radius == 0.0; ++turn) {
    if (turn == 400) throw std::runtime_error("the space has no room left");  // GCOVR_EXCL_LINE: a free spot at the top, any way
    if (turn % 4 == 0) {
      const auto next = std::find_if(above.begin(), above.end(), [&](std::uint32_t s) { return node(s).radius >= wide; });
      in.clear();
      if (next != above.end()) {
        in.push_back(labels_[*next]);
        wide = 2.0 * node(*next).radius;
      }
    }
    Vec at = about;
    for (double& e : at) e += (turn < 4 ? kLeastRoom : 1.0) * (2.0 * rng.uniform() - 1.0);
    k.at = place_for(k.label, at, in);
    k.radius = room(k.at, in);
  }
}

void EcHnsw::put_edges(const Kept& k) {
  for (const Edge& e : k.edges) {
    if (id_of(e.from) != kNone && id_of(e.to) != kNone) insert_edge(e.from, e.to, std::string(tag_name(e.tag)));
  }
}

Vec EcHnsw::place_for(Label label, const Vec& about, const std::vector<Label>& holders) const {
  const Manifold& m = space_.manifold;
  std::vector<std::uint32_t> in;
  for (const Label h : holders) {
    const std::uint32_t id = id_of(h);
    if (std::find(in.begin(), in.end(), id) == in.end()) in.push_back(id);
  }
  // Where nothing fits in what is to hold it, as deep in many spheres, it goes in what holds that.
  for (;;) {
    Vec start = normalize(about);
    const bool there = std::all_of(in.begin(), in.end(), [&](std::uint32_t h) { return holds_ball(h, start.data(), 0.0); });
    if (!there) {
      // From the middle of what holds it, the way `about` lies.
      double depth = 0.0;
      Vec middle = deepest_point(in, start, &depth);
      if (depth <= 0.0) {
        const std::uint32_t widest = *std::max_element(in.begin(), in.end(), [&](std::uint32_t a, std::uint32_t b) { return node(a).radius < node(b).radius; });
        middle.assign(row(widest), row(widest) + dim_);
        depth = node(widest).radius;
      }
      const double way = m.geodesic(middle, start);
      if (way > 0.0) start = m.arc_point(middle, start, std::min(1.0, 0.6 * depth / way));
    }
    const Place place = find_place(label, start, 0.0, in, false);
    if (place.found) return place.at;
    std::vector<std::uint32_t> above;
    for (const std::uint32_t h : in) {
      for (const std::uint32_t a : holders_linked(h)) above.push_back(a);
    }
    if (in.empty()) throw std::runtime_error("the space has no room left");  // GCOVR_EXCL_LINE: a point on each of some hundred places
    std::sort(above.begin(), above.end());
    above.erase(std::unique(above.begin(), above.end()), above.end());
    in = std::move(above);
  }
}

const char* EcHnsw::why_not_in(Label label, Label holder) const {
  if (holder == label) return "nothing lies in itself";
  const Grade grade = grade_of(holder);
  if (grade == Grade::None) return "it is not there";
  if (grade != Grade::Point && grade != Grade::Sphere) return "nothing lies in a pair or a circle";
  const std::vector<Hit> above = over(holder);
  return std::any_of(above.begin(), above.end(), [label](const Hit& hit) { return hit.label == label; }) ? "it lies in that itself" : nullptr;
}

void EcHnsw::put(Label label, const Vec& about, const std::vector<Label>& within, const std::vector<std::string>& tags,
                 bool there) {
  if (about.size() != dim_) throw std::invalid_argument("vector dimension does not match the space");
  for (const Label h : within) {
    if (const char* why = why_not_in(label, h)) throw std::invalid_argument(why);
  }
  std::vector<Label> holders;
  for (const Label h : within) {
    if (std::find(holders.begin(), holders.end(), h) == holders.end()) holders.push_back(h);
  }
  const auto widen_them = [&] {
    for (const Label h : holders) {
      if (grade_of(h) == Grade::Point) widen(h);
    }
  };
  if (id_of(label) == kNone) {
    widen_them();
    const Vec at = place_for(label, about, holders);
    const std::uint32_t id = add_graded(label, at, Grade::Point);
    link_new(id, expect(waiting_threads_));
    for (const std::string& tag : tags) add_tag(label, tag);
    meet_holders(id, holders);
    return;
  }
  for (const std::string& tag : tags) add_tag(label, tag);
  const std::vector<Hit> known = over(label);
  std::erase_if(holders, [&](Label h) { return std::any_of(known.begin(), known.end(), [h](const Hit& hit) { return hit.label == h; }); });
  if (holders.empty() && !there) return;
  widen_them();
  move_in(label, holders, there ? about : Vec(row(id_of(label)), row(id_of(label)) + dim_));
}

void EcHnsw::move_in(Label label, const std::vector<Label>& holders, const Vec& about, bool there) {
  const Manifold& m = space_.manifold;
  // The entry and what lies in it, each after what holds it; pairs and circles stay where they were made.
  std::vector<std::pair<std::size_t, Label>> order{{0, label}};
  for (const Hit& hit : under(label)) {
    const Grade grade = grade_of(hit.label);
    if (grade == Grade::Point || grade == Grade::Sphere) order.emplace_back(over(hit.label).size() + 1, hit.label);
  }
  std::sort(order.begin() + 1, order.end());
  std::vector<Kept> all;
  for (const auto& [depth, one] : order) {
    Kept k;
    for (const std::uint32_t h : holders_linked(id_of(one))) k.holders.push_back(labels_[h]);
    all.push_back(std::move(k));
  }
  for (std::size_t i = all.size(); i-- > 0;) {  // what is held first: a sphere that goes hands on nothing
    std::vector<Label> its = std::move(all[i].holders);
    all[i] = take_out(id_of(order[i].second));
    all[i].holders = std::move(its);
  }
  Kept& top = all.front();
  top.holders.insert(top.holders.end(), holders.begin(), holders.end());
  const Vec from = normalize(top.at);
  const double wide = top.radius;
  if (there) {
    top.holders.clear();
    top.at = normalize(about);
  } else {
    top.at = place_for(label, about, top.holders);
  }
  if (wide > 0.0 && !there) {
    widen_near(top);
    top.radius = std::min(wide, top.radius);
  }
  const Vec to = m.representative(from, top.at);
  const double scale = wide > 0.0 ? top.radius / wide : 1.0;
  put_back(top);
  // What lies in it goes along by the one conformal map: the motion that takes its centre there, nearer to it as it is smaller.
  const double turn = 1.0 + dot(from, to);
  for (std::size_t i = 1; i < all.size(); ++i) {
    Kept& k = all[i];
    const Vec p = m.representative(from, normalize(k.at));
    const double c = std::clamp(dot(p, from), -1.0, 1.0);
    Vec u(dim_);
    for (std::size_t j = 0; j < dim_; ++j) u[j] = p[j] - c * from[j];
    const double n = norm(u);
    if (n > 0.0 && turn > 1e-9) {
      for (double& e : u) e /= n;
      const double along = dot(u, to) / turn;
      const double angle = scale * std::atan2(n, c);
      for (std::size_t j = 0; j < dim_; ++j) k.at[j] = std::cos(angle) * to[j] + std::sin(angle) * (u[j] - along * (from[j] + to[j]));
    } else {
      k.at = to;
    }
    k.at = place_for(k.label, k.at, k.holders);
    if (k.radius > 0.0) {
      const double small = scale * k.radius;
      widen_near(k);
      k.radius = std::min(small, k.radius);
    }
    put_back(k);
  }
  for (const Kept& k : all) put_edges(k);
}

// Entries of one batch that do not depend on each other go in together, on the threads.
void EcHnsw::put(const std::vector<Thing>& things, unsigned threads) {
  for (std::size_t i = 0; i < things.size();) {
    const Thing& t = things[i];
    if (id_of(t.label) != kNone) {
      put_again(t);
      ++i;
    } else if (t.in.empty() && (t.there || t.radius > 0.0)) {
      i = put_where(things, i, threads);
    } else if (!t.in.empty() && (t.there || t.radius > 0.0) &&
               std::all_of(t.in.begin(), t.in.end(), [&](Label h) { return grade_of(h) == Grade::Sphere; })) {
      i = put_fitting(things, i, threads);
    } else {
      put_new(t);
      ++i;
    }
  }
}

/// New entries that lie where the program says: the points from `first` on, or one sphere. Gives the first after them.
std::size_t EcHnsw::put_where(const std::vector<Thing>& things, std::size_t first, unsigned threads) {
  static const std::vector<std::string> none;
  const auto tags_of_it = [](const Thing& t) -> const std::vector<std::string>& { return t.tags == nullptr ? none : *t.tags; };
  const Thing& t = things[first];
  if (t.radius > 0.0) {
    (void)insert_sphere(t.label, *t.about, t.radius, tags_of_it(t));
    return first + 1;
  }
  std::vector<Label> labels;
  std::vector<Vec> places;
  std::unordered_set<Label> seen;
  std::size_t i = first;
  for (; i < things.size(); ++i) {
    const Thing& one = things[i];
    if (!one.in.empty() || !one.there || one.radius > 0.0 || id_of(one.label) != kNone || !seen.insert(one.label).second) break;
    labels.push_back(one.label);
    places.push_back(*one.about);
  }
  (void)insert_batch(labels, places, threads);
  for (std::size_t k = first; k < i; ++k) {
    for (const std::string& tag : tags_of_it(things[k])) add_tag(things[k].label, tag);
  }
  return i;
}

/// New entries fitted in spheres: the points from `first` on, or the spheres none of which lies in another of them. One that
/// finds no place in a sphere it is to lie in lies there because it was said; one that finds none at all goes where there is
/// room for it, as put_new does.
std::size_t EcHnsw::put_fitting(const std::vector<Thing>& things, std::size_t first, unsigned threads) {
  static const std::vector<std::string> none;
  const bool points = things[first].radius <= 0.0;
  std::vector<Label> labels;
  std::vector<Vec> centres;
  std::vector<double> radii;
  std::vector<std::vector<Label>> in;
  std::vector<std::vector<std::string>> tags;
  std::unordered_set<Label> together;
  std::size_t i = first;
  for (; i < things.size(); ++i) {
    const Thing& t = things[i];
    if (t.in.empty() || (!t.there && t.radius <= 0.0) || (t.radius <= 0.0) != points || id_of(t.label) != kNone) break;
    if (std::any_of(t.in.begin(), t.in.end(), [&](Label h) { return grade_of(h) != Grade::Sphere || together.count(h) != 0; })) break;
    if (!together.insert(t.label).second) break;
    labels.push_back(t.label);
    centres.push_back(*t.about);
    radii.push_back(t.radius);
    in.push_back(t.in);
    tags.push_back(t.tags == nullptr ? none : *t.tags);
  }
  const std::vector<std::vector<Label>> lies =
      points ? fit_points(labels, centres, in, tags, threads) : fit_spheres(labels, centres, radii, in, tags, threads);
  for (std::size_t k = 0; k < lies.size(); ++k) {
    if (lies[k].empty()) {
      put_new(things[first + k]);
    } else if (lies[k].size() < in[k].size()) {
      const std::vector<Hit> above = over(labels[k]);
      for (const Label h : in[k]) {
        if (std::none_of(above.begin(), above.end(), [h](const Hit& hit) { return hit.label == h; })) say_inside(id_of(labels[k]), id_of(h));
      }
    }
  }
  return i;
}

/// One new entry that goes where there is room for it.
void EcHnsw::put_new(const Thing& t) {
  put(t.label, *t.about, t.in, t.tags == nullptr ? std::vector<std::string>{} : *t.tags, t.there);
  if (t.radius <= 0.0) return;
  widen(t.label);
  const std::uint32_t id = id_of(t.label);
  if (node(id).radius <= t.radius) return;
  node_w(id).radius = clamp_radius(t.radius);  // it holds nothing yet, so what it meets is what it met, or less
  const std::vector<Label> holders = t.in;
  unmeet(id);
  meet_holders(id, holders);
  touch(id, kDirtyMeta);
}

/// One the index holds: tagged, put in more, moved, resized.
void EcHnsw::put_again(const Thing& t) {
  if (!t.in.empty()) {
    put(t.label, *t.about, t.in, t.tags == nullptr ? std::vector<std::string>{} : *t.tags, t.there);
  } else {
    if (t.tags != nullptr) {
      for (const std::string& tag : *t.tags) add_tag(t.label, tag);
    }
    if (t.there) (void)update_vec(t.label, *t.about);
  }
  if (t.radius >= 0.0) (void)set_radius(t.label, t.radius);
}

/// The hits of one grade, the nearest first.
std::vector<Hit> EcHnsw::search_in(const Vec& q_raw, std::size_t ch, std::size_t k, std::size_t width, double within, std::uint32_t tag, bool whole,
                                   bool alone, SearchStats* stats, bool* all) const {
  const Vec q = normalize(q_raw);
  const double omega_q = space_.omega(q);
  const Router& router = *routers_[ch];
  const bool known = tag != kNone && router.knows(tag);
  Counters c;
  std::vector<Cand> cur;
  // To the end by the spheres where that is mostly soon reached; else only as far as the links between near neighbours go on well from.
  const bool close = (tag == kNone || known) && router.closes(tag);
  *all = false;
  const OwnWays* own = known && !close && params_.memory == 0 ? own_ways(ch, tag, alone) : nullptr;
  if (whole && !close && own == nullptr) return {};
  Counters by_spheres;
  if (own != nullptr) {
    search_own(q.data(), omega_q, k, width, within, *own, by_shorts(ch), c, by_spheres, all, cur);
  } else {
    const bool unsure = !close && tag == kNone && params_.memory == 0;
    const std::size_t most = close ? std::max(most_through(tag), kEachWanted * k) : unsure ? kThrough : kFirst;
    *all = through_spheres(q.data(), omega_q, router, k, within, known ? tag : kNone, most, c, cur, unsure);
    if (tag != kNone && !known) *all = false;  // it looked at all alike
    by_spheres = c;
    if (!*all && !whole) {
      if (tag != kNone) {
        search_layer_tagged(q.data(), omega_q, cur, width, c, tag, cur);
      } else if (!by_shorts(ch) || !search_short(q.data(), omega_q, cur, width, c, cur, nullptr)) {
        search_layer(q.data(), omega_q, cur, width, c, kNone, cur);
      }
    }
  }
  if (stats != nullptr) {
    stats->hops += c.hops;
    stats->dist_evals += c.evals;
    const auto count = [](std::uint64_t n) { return static_cast<std::uint32_t>(n); };
    stats->channels.push_back(ChannelTrace{static_cast<Grade>(ch % kChannels), count((own != nullptr ? *own->router : router).spheres().size()),
                                           count(by_spheres.hops), count(by_spheres.evals), *all, count(c.hops - by_spheres.hops),
                                           count(c.evals - by_spheres.evals), own != nullptr, cur.empty() ? 0.0 : cur.front().dist});
  }
  if (whole && !*all && own == nullptr) return {};
  std::vector<Hit> hits;
  hits.reserve(cur.size());
  for (const Cand& one : cur) {
    if (!dead(one.id)) hits.push_back(Hit{labels_[one.id], one.dist});
  }
  return hits;
}

/// Every entry that fits compared with the query.
std::vector<Hit> EcHnsw::scan(const Vec& q_raw, const Wanted& wanted, SearchStats* stats, const std::unordered_set<Label>& without,
                              bool things, std::size_t group) const {
  const Vec q = normalize(q_raw);
  const double omega_q = space_.omega(q);
  const auto fits = [&](std::uint32_t id) {
    if (dead(id)) return false;
    const Grade grade = grade_at(id);
    if (wanted.grade != Grade::None ? grade != wanted.grade : things && grade != Grade::Point && grade != Grade::Sphere) return false;
    return without.empty() || without.count(labels_[id]) == 0;
  };
  const std::size_t k = std::min(wanted.k, live_);
  Counters c;
  std::vector<Hit> nearest;  // the k so far, the farthest at the front
  std::vector<std::uint32_t> ids;
  ids.reserve(kScanChunk);
  std::vector<double> dists(kScanChunk);
  const auto measure = [&] {
    // One that is farther than all k need not be measured to the last digit.
    const double limit = nearest.size() < k ? wanted.within : std::min(wanted.within, nearest.front().dist);
    dist_batch(q.data(), omega_q, ids.data(), ids.size(), dists.data(), c, std::nextafter(limit, std::numeric_limits<double>::infinity()));
    for (std::size_t j = 0; j < ids.size(); ++j) {
      const Hit hit{labels_[ids[j]], dists[j]};
      if (hit.dist > wanted.within) continue;
      if (nearest.size() == k) {
        if (!hit_less(hit, nearest.front())) continue;
        std::pop_heap(nearest.begin(), nearest.end(), hit_less);
        nearest.pop_back();
      }
      nearest.push_back(hit);
      std::push_heap(nearest.begin(), nearest.end(), hit_less);
    }
    ids.clear();
  };
  const auto offer = [&](std::uint32_t id) {
    if (!fits(id)) return;
    ids.push_back(id);
    if (ids.size() == kScanChunk) measure();
  };
  // Those of no part first; then a part, unless nothing in there can be as near as what was found.
  for (std::size_t g = 0; k != 0 && g <= parts_.size(); ++g) {
    if (group != kEvery && g != group) continue;
    const double farthest = nearest.size() < k ? wanted.within : std::min(wanted.within, nearest.front().dist);
    if (g > 0 && least_to(parts_[g - 1], q, omega_q) > farthest) continue;
    const std::uint32_t first = g > 0 ? parts_[g - 1].first : 0;
    const std::uint32_t past = g > 0 ? parts_[g - 1].past : count_;
    if (wanted.tag.empty()) {
      auto part = parts_.begin();
      for (std::uint32_t id = first; id < past; ++id) {
        while (g == 0 && part != parts_.end() && id == part->first) id = (part++)->past;
        if (id < past) offer(id);
      }
    } else {
      for (const std::uint32_t id : tag_members_[tag_id(wanted.tag)]) {
        if (id >= first && id < past && (g > 0 || group_of(id) == 0)) offer(id);
      }
    }
    measure();
  }
  std::sort_heap(nearest.begin(), nearest.end(), hit_less);
  if (stats != nullptr) stats->dist_evals += c.evals;
  return nearest;
}

std::vector<Hit> EcHnsw::nearest(const Vec& q, const Wanted& wanted, SearchStats* stats, const std::unordered_set<Label>& without,
                                 bool things, bool alone) const {
  if (q.size() != dim_) throw std::invalid_argument("query dimension does not match the space");
  const std::uint32_t tag = wanted.tag.empty() ? kNone : tag_id(wanted.tag);
  if (live_ == 0 || wanted.k == 0 || (!wanted.tag.empty() && tag == kNone)) return {};
  if (tag != kNone && tombstones_ == 0 && tag_members_[tag].size() == live_ && !wanted.exact) {  // all have it
    Wanted any = wanted;
    any.tag.clear();
    return nearest(q, any, stats, without, things, alone);
  }
  bool scanned = wanted.exact;
  if (!scanned && tag != kNone) {
    // Where few have the tag, comparing them all takes less than a beam that looks for them.
    const auto m = static_cast<double>(tag_members_[tag].size());
    const auto width = static_cast<double>(std::max(params_.ef_search, std::min(wanted.k, live_)));
    scanned = m * m <= width * static_cast<double>(params_.M_max0) * static_cast<double>(live_);
  }
  // Of many that have it the spheres know it: they may say at once which are nearest.
  const bool whole = scanned && !wanted.exact && tag_members_[tag].size() >= Router::kCommon;
  if (scanned && !whole) return scan(q, wanted, stats, without, things, kEvery);
  std::vector<Hit> found;
  for (std::size_t group = 0; group <= parts_.size(); ++group) {
    // A part is looked into when something in there may be nearer than what was found.
    const double farthest = found.size() < wanted.k ? wanted.within : std::min(wanted.within, found.back().dist);
    if (group > 0 && least_to(parts_[group - 1], normalize(q), space_.omega(normalize(q))) > farthest) continue;
    const bool linked = whole ? links_of_group(group).state.load(std::memory_order_acquire) == kLinked : along_links(group, alone);
    if (!linked || !search_group(q, wanted, stats, without, things, group, tag, whole, alone, found)) {
      const std::vector<Hit> hits = scan(q, wanted, stats, without, things, group);
      found.insert(found.end(), hits.begin(), hits.end());
    }
    std::sort(found.begin(), found.end(), hit_less);
    if (found.size() > wanted.k) found.resize(wanted.k);
  }
  return found;
}

/// The hits of one group, behind those found already. False, and nothing is added: with `whole`, when the spheres alone do not tell.
bool EcHnsw::search_group(const Vec& q, const Wanted& wanted, SearchStats* stats, const std::unordered_set<Label>& without, bool things,
                          std::size_t group, std::uint32_t tag, bool whole, bool alone, std::vector<Hit>& found) const {
  const std::size_t before = found.size();
  for (std::size_t ch = group * kChannels + 1; ch < (group + 1) * kChannels; ++ch) {
    const auto grade = static_cast<Grade>(ch % kChannels);
    const std::size_t live = clive_[ch];
    if (live == 0 || (wanted.grade != Grade::None ? grade != wanted.grade : things && grade != Grade::Point && grade != Grade::Sphere)) continue;
    // More than k, for those left out, and more again until there are k others, or some too far.
    const std::size_t k = wanted.k;
    std::size_t want = k + std::min<std::size_t>(without.size(), 16);
    if (k == std::numeric_limits<std::size_t>::max()) want = params_.ef_search;
    for (;; want *= 4) {
      const std::size_t ask = std::min(want, live);
      bool all = false;
      std::vector<Hit> hits = search_in(q, ch, ask, std::max(params_.ef_search, ask), wanted.within, tag, whole, alone, stats, &all);
      if (whole && !all && hits.empty()) {
        found.resize(before);
        return false;
      }
      const bool few = all && hits.size() < ask;  // there are no more
      const std::size_t met = hits.size();
      std::erase_if(hits, [&](const Hit& hit) { return hit.dist > wanted.within; });
      const bool beyond = hits.size() < met;
      if (!without.empty()) std::erase_if(hits, [&](const Hit& hit) { return without.count(hit.label) != 0; });
      if (hits.size() >= k || beyond || few || ask >= live) {
        found.insert(found.end(), hits.begin(), hits.end());
        break;
      }
    }
  }
  return true;
}

std::vector<Hit> EcHnsw::nearest(const Vec& q, const Wanted& wanted, SearchStats* stats) const { return nearest(q, wanted, stats, {}, false, true); }

std::vector<std::vector<Hit>> EcHnsw::nearest(const std::vector<Vec>& queries, const Wanted& wanted, unsigned threads) const {
  for (const Vec& q : queries) {
    if (q.size() != dim_) throw std::invalid_argument("query dimension does not match the space");
  }
  // Before the threads ask: the links of the entries of no part, and of each part that was looked into often enough.
  (void)along_links(0, true);
  for (std::size_t group = 1; group <= parts_.size(); ++group) {
    if (links_of_group(group).looks.load(std::memory_order_relaxed) >= kFirstLooks) (void)along_links(group, true);
  }
  std::vector<std::vector<Hit>> out(queries.size());
  parallel_for(queries.size(), metric_->concurrent() ? threads : 1, [&](std::size_t i) { out[i] = nearest(queries[i], wanted, nullptr, {}, false, false); });
  return out;
}

std::vector<Hit> EcHnsw::nearest(Label label, const Wanted& wanted, SearchStats* stats) const {
  std::unordered_set<Label> without{label};
  for (const Hit& hit : over(label)) without.insert(hit.label);
  for (const Hit& hit : under(label)) without.insert(hit.label);
  Vec at;
  (void)point_of(label, at);
  return nearest(at, wanted, stats, without, true, true);
}

std::vector<Hit> EcHnsw::over(const Vec& q_raw) const {
  if (q_raw.size() != dim_) throw std::invalid_argument("query dimension does not match the space");
  const Vec q = normalize(q_raw);
  // A sphere that holds it lies in spheres that hold it too: down from those that lie in none.
  std::vector<Hit> out;
  WalkMarks& marks = walk_marks();
  marks.start(count_);
  std::vector<std::uint32_t> layer = roots_.ids;
  std::vector<double> away;
  const double diameter = space_.manifold.diameter();
  while (!layer.empty()) {
    geodesic_batch(q.data(), layer, away);
    std::vector<std::uint32_t> next;
    for (std::size_t i = 0; i < layer.size(); ++i) {
      const std::uint32_t s = layer[i];
      const double r = node(s).radius;
      if (r < diameter && away[i] > r) continue;
      out.push_back(Hit{labels_[s], r});
      for (const MeetRef& m : meet_list(s)) {
        if (m.how != Meet::Holds || grade_at(m.id) != Grade::Sphere || (marks.get(m.id) & kWalked) != 0) continue;
        marks.set(m.id, kWalked);
        next.push_back(m.id);
      }
    }
    layer = std::move(next);
  }
  std::sort(out.begin(), out.end(), hit_less);
  return out;
}

std::vector<Hit> EcHnsw::over(Label label) const {
  std::vector<Hit> out;
  WalkMarks& marks = walk_marks();
  marks.start(count_);
  std::vector<std::uint32_t> stack = holders_linked(node_of(label));
  while (!stack.empty()) {
    const std::uint32_t s = stack.back();
    stack.pop_back();
    if ((marks.get(s) & kWalked) != 0) continue;
    marks.set(s, kWalked);
    out.push_back(Hit{labels_[s], node(s).radius});
    for (const std::uint32_t h : holders_linked(s)) stack.push_back(h);
  }
  std::sort(out.begin(), out.end(), hit_less);
  return out;
}

std::vector<Hit> EcHnsw::under(Label label) const {
  const std::uint32_t s = node_of(label);
  std::vector<Hit> out;
  if (grade_at(s) != Grade::Sphere) return out;
  std::vector<std::uint32_t> found;
  WalkMarks& marks = walk_marks();
  marks.start(count_);
  marks.set(s, kWalked);
  std::vector<std::uint32_t> stack{s};
  while (!stack.empty()) {
    const std::uint32_t t = stack.back();
    stack.pop_back();
    for (const MeetRef& m : meet_list(t)) {
      if ((m.how != Meet::Holds && m.how != Meet::Through) || (marks.get(m.id) & kWalked) != 0) continue;
      marks.set(m.id, kWalked);
      found.push_back(m.id);
      if (grade_at(m.id) == Grade::Sphere) stack.push_back(m.id);
    }
  }
  std::vector<double> d;
  geodesic_batch(row(s), found, d);
  out.reserve(found.size());
  for (std::size_t i = 0; i < found.size(); ++i) out.push_back(Hit{labels_[found[i]], d[i]});
  std::sort(out.begin(), out.end(), hit_less);
  return out;
}

namespace {

}  // namespace

// --- the records of a saved index --------------------------------------------------------
namespace {

void put_tags(spacefile::Out& p, const ShortList<std::uint32_t>& tags) {
  p.u32(static_cast<std::uint32_t>(tags.size()));
  for (const std::uint32_t t : tags) p.u32(t);
}

[[noreturn]] void bad_record(const std::string& what) { throw std::runtime_error("the saved index does not fit: " + what); }

}  // namespace

bool EcHnsw::save_records(spacefile::Writer& out, bool full) {
  dissolve_parts();
  settle();
  full = full || renumbered_;
  spacefile::Out p;
  // A node's grade, its shape (a pair, a circle) and what it meets.
  const auto grade_record = [&](std::uint32_t id) {
    spacefile::Out g;
    g.u32(id);
    g.u8(grade_byte(id));
    const auto shape = shapes_.find(id);
    g.u8(shape == shapes_.end() ? 0 : 1);
    if (shape != shapes_.end()) {
      const Shape& sh = shape->second;
      g.u32(sh.points);
      for (const std::uint32_t t : sh) g.u32(t);
      // Three vectors: a pair's two ends (none while it reads its points' rows) and nothing;
      // a circle's u, v and foot.
      const std::size_t parts = sh.geo.size() / dim_;
      for (std::size_t k = 0; k < 3; ++k) {
        g.u32(k < parts ? static_cast<std::uint32_t>(dim_) : 0);
        for (std::size_t i = 0; k < parts && i < dim_; ++i) g.f64(sh.geo[k * dim_ + i]);
      }
      g.f64(sh.radius);
    }
    g.u32(static_cast<std::uint32_t>(meet_list(id).size()));
    for (const MeetRef& m : meet_list(id)) {
      g.u32(m.id);
      g.u8(static_cast<std::uint8_t>(m.how));
    }
    return out.record(spacefile::kGrade, g);
  };
  // Its links. Before 15.0 there were layers of them: how many, then each one's length and ids.
  const auto put_lists = [&](std::uint32_t id) {
    std::size_t count = 0;
    const std::uint32_t* list = links(id, &count);
    p.u32(1);
    p.u32(static_cast<std::uint32_t>(count));
    for (std::size_t j = 0; j < count; ++j) p.u32(list[j]);
  };
  const auto node_record = [&](std::uint32_t id) {
    const Node& n = node(id);
    p.clear();
    p.u32(id);
    p.u64(labels_[id]);
    p.i32(0);  // its level, up to 14.6
    p.u8(dead(id) ? 1 : 0);
    p.f64(n.radius);
    put_tags(p, n.tags);
    p.u32(static_cast<std::uint32_t>(dim_));
    const double* point = row(id);
    for (std::size_t i = 0; i < dim_; ++i) p.f64(point[i]);
    put_lists(id);
    return out.record(spacefile::kNode, p) && grade_record(id);
  };
  bool ok = true;
  // Tag names first: the nodes after them refer to their ids. A record holds at most 4096
  // of them or about 1 MiB, so that a load holds little more than one record at a time.
  for (std::size_t from = full ? 0 : saved_tags_; ok && from < tag_names_.size();) {
    std::size_t to = from;
    std::size_t bytes = 0;
    while (to < tag_names_.size() && to - from < 4096 && bytes < (1u << 20)) bytes += 4 + tag_names_.name_at(to++).size();
    p.clear();
    p.u32(static_cast<std::uint32_t>(from));
    p.u32(static_cast<std::uint32_t>(to - from));
    for (std::size_t t = from; t < to; ++t) p.str(tag_names_.name_at(t));
    ok = out.record(spacefile::kTags, p);
    from = to;
  }
  const auto meta_record = [&](std::uint32_t id) {
    const Node& n = node(id);
    p.clear();
    p.u32(id);
    p.u8(dead(id) ? 1 : 0);
    p.f64(n.radius);
    put_tags(p, n.tags);
    return out.record(spacefile::kMeta, p);
  };
  const std::size_t nodes_from = full ? 0 : saved_nodes_;
  if (!full) {  // those that went, before the new ones: one of these may have the label of one that went
    for (const std::uint32_t id : dirty_list_) {
      if (ok && id < nodes_from && dead(id)) ok = meta_record(id);
    }
  }
  for (std::size_t id = nodes_from; ok && id < count_; ++id) {
    trim_now();
    ok = node_record(static_cast<std::uint32_t>(id));
  }
  if (!full) {
    std::vector<std::uint32_t> changed = dirty_list_;
    std::sort(changed.begin(), changed.end());
    for (std::size_t i = 0; ok && i < changed.size(); ++i) {
      trim_now();
      const std::uint32_t id = changed[i];
      const std::uint8_t what = dirty_bits(id);
      if ((what & kDirtyNode) != 0) {
        ok = node_record(id);
        continue;
      }
      if ((what & kDirtyLinks) != 0) {
        p.clear();
        p.u32(id);
        put_lists(id);
        ok = out.record(spacefile::kLinks, p);
      }
      if (ok && (what & kDirtyMeta) != 0 && !dead(id)) ok = meta_record(id);
      if (ok && (what & kDirtyMeets) != 0) ok = grade_record(id);
    }
  }
  // The edges: those made and removed since the last save, in order; or all of them (after a
  // mark that clears the edges the file holds, when the file keeps its older records). At most
  // 65,536 to a record, written as they are gathered.
  std::vector<EdgeOp> part;
  const auto flush = [&] {
    if (!ok || part.empty()) return;
    p.clear();
    p.u32(static_cast<std::uint32_t>(part.size()));
    for (const EdgeOp& op : part) {
      p.u32(op.from);
      p.u32(op.to);
      p.u32(op.tag);
      p.u8(op.removed ? 1 : 0);
    }
    ok = out.record(spacefile::kEdges, p);
    part.clear();
  };
  const auto add = [&](const EdgeOp& op) {
    part.push_back(op);
    if (part.size() == 65536) flush();
  };
  if (full || edges_whole_) {
    if (!full) {
      // The clearing mark: no edge, flag 2.
      p.clear();
      p.u32(1);
      p.u32(0);
      p.u32(0);
      p.u32(0);
      p.u8(2);
      ok = ok && out.record(spacefile::kEdges, p);
    }
    // Every edge, in an order that keeps each entry's edges out and its edges in as they were
    // made, so that a load gives both back in that order: an edge is written once it is the
    // first left of its start's edges out and the first left of its end's edges in. The order
    // the edges were made is one such order, so one of them always is.
    // An entry is on `ready` once for each time its first edge left out becomes the first left
    // into its end as well: when the entry's own edge before it is written, or when the edge
    // before it into its end is; so it is never on it twice.
    std::vector<std::uint32_t> out_at(count_, 0);
    std::vector<std::uint32_t> in_at(count_, 0);
    std::vector<std::uint32_t> ready;
    // Whether the first edge left out of `from` goes to `to` with `tag`.
    const auto first_out = [&](std::uint32_t from, std::uint32_t to, std::uint32_t tag) {
      const auto& outs = out_list(from);
      return out_at[from] < outs.size() && outs[out_at[from]].other == to && outs[out_at[from]].tag == tag;
    };
    // Whether the first edge left into `to` comes from `from` with `tag`.
    const auto first_in = [&](std::uint32_t to, std::uint32_t from, std::uint32_t tag) {
      const auto& ins = in_list(to);
      return in_at[to] < ins.size() && ins[in_at[to]].other == from && ins[in_at[to]].tag == tag;
    };
    for (std::uint32_t id = 0; id < count_; ++id) {
      trim_now();
      const auto& outs = out_list(id);
      if (!outs.empty() && first_in(outs[0].other, id, outs[0].tag)) ready.push_back(id);
    }
    while (ok && !ready.empty()) {
      trim_now();
      const std::uint32_t from = ready.back();
      ready.pop_back();
      const EdgeRef e = out_list(from)[out_at[from]];
      add(EdgeOp{from, e.other, e.tag, false});
      ++out_at[from];
      ++in_at[e.other];
      // The next edge out of `from`, if it is first into its end too.
      const auto& outs = out_list(from);
      const bool next_out = out_at[from] < outs.size() && first_in(outs[out_at[from]].other, from, outs[out_at[from]].tag);
      if (next_out) ready.push_back(from);
      // The next edge into the end, if it is first out of its start too (and not the edge just
      // put on `ready` as the next out of `from`).
      const auto& ins = in_list(e.other);
      if (in_at[e.other] < ins.size()) {
        const EdgeRef& g = ins[in_at[e.other]];
        const bool same = next_out && g.other == from && outs[out_at[from]].other == e.other && outs[out_at[from]].tag == g.tag;
        if (!same && first_out(g.other, e.other, g.tag)) ready.push_back(g.other);
      }
    }
  } else {
    for (const EdgeOp& op : edge_journal_) add(op);
  }
  flush();
  if (ok) {
    p.clear();
    p.u32(static_cast<std::uint32_t>(count_));
    p.u32(kNone);
    p.i32(live_ > 0 ? 0 : -1);  // the highest level, up to 14.6
    p.u64(live_);
    p.u64(tombstones_);
    for (const std::uint64_t word : Rng(params_.seed).state()) p.u64(word);  // releases before 5.0 drew levels from it
    p.u32(static_cast<std::uint32_t>(tag_names_.size()));
    ok = out.record(spacefile::kState, p);
  }
  if (ok) {
    p.clear();
    for (std::size_t ch = 0; ch < kChannels; ++ch) {
      // Where releases up to 14.6 begin a search.
      p.u32(routers_[ch] == nullptr ? kNone : routers_[ch]->any());
      p.i32(clive_[ch] > 0 ? 0 : -1);
    }
    ok = out.record(spacefile::kChannels, p);
  }
  // One record of them at least where entries were written, as they are read only when they come after those.
  bool needed = full || !dirty_list_.empty() || saved_nodes_ < count_;
  for (std::size_t ch = 1; ok && ch < kChannels; ++ch) {
    if (routers_[ch] == nullptr && !(needed && ch + 1 == kChannels)) continue;
    if (routers_[ch] == nullptr) routers_[ch] = new_router();
    if (!full && !needed && !routers_[ch]->has_changed()) continue;
    needed = false;
    ok = routers_[ch]->save(static_cast<std::uint32_t>(ch), full, [&](const spacefile::Out& spheres) { return out.record(spacefile::kSpheres, spheres); });
  }
  clear_dirty();
  edge_journal_.clear();
  edges_whole_ = false;
  saved_nodes_ = count_;
  saved_tags_ = tag_names_.size();
  renumbered_ = !ok;  // after a failed write the file is not what the index knows: write it whole next time
  return ok;
}

void EcHnsw::load_record(std::uint8_t type, spacefile::In& in) {
  trim_now();
  // A release up to 14.6 that added to the file knew nothing of the spheres in it.
  if (type == spacefile::kNode || type == spacefile::kLinks || type == spacefile::kMeta || type == spacefile::kGrade) spheres_read_ = false;
  const auto read_tags = [&](ShortList<std::uint32_t>& tags) {
    const std::uint32_t n = in.u32();
    if (n > in.left() / 4) bad_record("a tag list runs past its record");
    tags.resize(n);
    for (std::uint32_t i = 0; i < n; ++i) {
      tags[i] = in.u32();
      if (tags[i] >= tag_names_.size()) bad_record("a tag id out of range");
      if (i > 0 && tags[i] <= tags[i - 1]) bad_record("tag ids out of order");
    }
  };
  // An entry's links into `first`; those of the layers that were above them up to 14.6 are read past.
  std::vector<std::uint32_t> first;
  const auto read_lists = [&] {
    const std::uint32_t layers = in.u32();
    if (layers < 1 || layers > 1 + static_cast<std::uint32_t>(params_.max_level)) bad_record("a level out of range");
    for (std::uint32_t l = 0; l < layers; ++l) {
      const std::uint32_t n = in.u32();
      if (n > in.left() / 4) bad_record("a list of links runs past its record");
      if (l == 0 && n > params_.M_max0) bad_record("degree cap exceeded");
      if (l == 0) first.resize(n);
      for (std::uint32_t i = 0; i < n; ++i) {
        const std::uint32_t other = in.u32();
        if (l == 0) first[i] = other;
      }
    }
  };
  const auto read_radius = [&]() {
    const double r = in.f64();
    if (!(r >= 0.0) || !std::isfinite(r) || r > space_.manifold.diameter()) bad_record("a radius out of range");
    return r;
  };
  const auto existing = [&]() {
    const std::uint32_t id = in.u32();
    if (id >= count_) bad_record("a change to an entry that does not exist");
    return id;
  };
  switch (type) {
    case spacefile::kEdges: {
      const std::uint32_t n = in.u32();
      if (n > in.left() / 13) bad_record("a list of edges runs past its record");
      for (std::uint32_t i = 0; i < n; ++i) {
        EdgeOp op;
        op.from = in.u32();
        op.to = in.u32();
        op.tag = in.u32();
        const std::uint8_t removed = in.u8();
        if (removed == 2 && op.from == 0 && op.to == 0 && op.tag == 0) {
          // The mark that clears every edge loaded so far: the whole list follows.
          for (std::uint32_t id = 0; id < count_; ++id) {
            trim_now();
            if (!out_list(id).empty()) out_list_w(id).clear();
            if (!in_list(id).empty()) in_list_w(id).clear();
          }
          edge_count_ = 0;
          forget_tag_edges();
          continue;
        }
        if (op.from >= count_ || op.to >= count_) bad_record("an edge between entries that do not exist");
        if (op.tag >= tag_names_.size()) bad_record("an edge with a tag that does not exist");
        if (removed > 1) bad_record("a flag out of range");
        op.removed = removed == 1;
        apply_edge(op);
      }
      break;
    }
    case spacefile::kTags: {
      const std::uint32_t first = in.u32();
      const std::uint32_t count = in.u32();
      if (first != tag_names_.size()) bad_record("tag ids out of order");
      for (std::uint32_t i = 0; i < count; ++i) {
        std::string name = in.str();
        if (tag_id(name) != kNone) bad_record("a tag named twice");
        (void)intern_tag(name);
      }
      break;
    }
    case spacefile::kNode: {
      const std::uint32_t id = in.u32();
      if (id > count_ || id >= kNone - 1) bad_record("an entry out of order");
      const Label label = in.u64();
      Node fresh;
      (void)in.i32();  // its level, up to 14.6
      const std::uint8_t deleted = in.u8();
      if (deleted > 1) bad_record("a flag out of range");
      fresh.radius = read_radius();
      read_tags(fresh.tags);
      const std::uint32_t dim = in.u32();
      if (dim != space_.manifold.dim) bad_record("a vector of the wrong dimension");
      Vec point(dim);
      for (double& x : point) {
        x = in.f64();
        if (!std::isfinite(x)) bad_record("a coordinate that is not finite");
      }
      read_lists();
      if (id < count_) {  // a later version of the entry
        if (labels_[id] != label) bad_record("an entry changed its label");
        if (dead(id) && deleted == 0) bad_record("a removed entry came back");
        node_w(id) = std::move(fresh);
        std::copy(point.begin(), point.end(), row(id));
        set_omega(id, 1.0);
      } else {
        if (deleted == 0 && id_of(label) != kNone) bad_record("a label used twice");
        (void)add_node(label, point, 1.0);
        node_w(id) = std::move(fresh);
      }
      set_dead(id, deleted);
      set_links(id, first.data(), first.size());
      break;
    }
    case spacefile::kLinks: {
      const std::uint32_t id = existing();
      read_lists();
      set_links(id, first.data(), first.size());
      break;
    }
    case spacefile::kMeta: {
      const std::uint32_t id = existing();
      const std::uint8_t deleted = in.u8();
      if (deleted > 1) bad_record("a flag out of range");
      Node& nd = node_w(id);
      if (dead(id) && deleted == 0) bad_record("a removed entry came back");
      set_dead(id, deleted);
      nd.radius = read_radius();
      read_tags(nd.tags);
      break;
    }
    case spacefile::kState: {
      if (in.u32() != count_) bad_record("the state counts another number of entries");
      (void)in.u32();
      (void)in.i32();
      live_ = static_cast<std::size_t>(in.u64());
      tombstones_ = static_cast<std::size_t>(in.u64());
      for (int word = 0; word < 4; ++word) (void)in.u64();  // what releases before 5.0 drew levels from
      if (in.u32() != tag_names_.size()) bad_record("the state counts another number of tags");
      break;
    }
    case spacefile::kGrade: {
      const std::uint32_t id = existing();
      const std::uint8_t g = in.u8();
      if (g < 1 || g > 4) bad_record("a grade out of range");
      set_grade(id, g);
      const std::uint8_t has_shape = in.u8();
      if (has_shape > 1) bad_record("a flag out of range");
      shapes_.erase(id);
      if (has_shape == 1) {
        Shape sh;
        const std::uint32_t n = in.u32();
        if (n > 3) bad_record("a shape made from more than three points");
        for (std::uint32_t i = 0; i < n; ++i) {
          const std::uint32_t t = in.u32();
          if (t >= count_) bad_record("a shape made from an entry that does not exist");
          sh.through[sh.points++] = t;
        }
        std::size_t parts = 0;
        for (std::size_t k = 0; k < 3; ++k) {
          const std::uint32_t d = in.u32();
          if (d != dim_ && d != 0) bad_record("a vector of the wrong dimension");
          if (d != 0 && parts != k) bad_record("a shape's vectors out of order");
          if (d != 0) ++parts;
          for (std::uint32_t i = 0; i < d; ++i) {
            const double x = in.f64();
            if (!std::isfinite(x)) bad_record("a coordinate that is not finite");
            sh.geo.push_back(x);
          }
        }
        if (g == static_cast<std::uint8_t>(Grade::Pair) ? parts != 0 && parts != 2 : parts != 3) {
          bad_record("a shape without its geometry");
        }
        sh.radius = in.f64();
        if (!(sh.radius >= 0.0) || !std::isfinite(sh.radius)) bad_record("a radius out of range");
        shapes_.emplace(id, std::move(sh));
      }
      const std::uint32_t n = in.u32();
      if (n > in.left() / 5) bad_record("a list of meets runs past its record");
      ShortList<MeetRef> meets;
      meets.resize(n);
      for (MeetRef& m : meets) {
        m.id = in.u32();
        const std::uint8_t how = in.u8();
        if (how < 1 || how > 7) bad_record("a meet out of range");
        m.how = static_cast<Meet>(how);
      }
      meet_list_w(id) = std::move(meets);
      break;
    }
    case spacefile::kChannels: {
      for (std::size_t ch = 0; ch < kChannels; ++ch) {
        (void)in.u32();  // where a search began, up to 14.6
        (void)in.i32();
      }
      break;
    }
    case spacefile::kSpheres: {
      const std::uint32_t ch = in.u32();
      if (ch < 1 || ch >= kChannels) bad_record("spheres of no channel");
      if (routers_[ch] == nullptr) routers_[ch] = new_router();
      try {
        routers_[ch]->load(in);
      } catch (const std::runtime_error& e) {
        bad_record(e.what());
      }
      spheres_read_ = true;
      return;
    }
    default:
      return;  // the records of the field and the directory are read by their owners
  }
  if (!in.done()) bad_record("a record longer than its contents");
}

void EcHnsw::finish_load() {
  for (std::uint32_t id = 0; id < count_; ++id) {
    trim_now();
    std::size_t count = 0;
    const std::uint32_t* list = links(id, &count);
    for (std::size_t j = 0; j < count; ++j) {
      if (list[j] >= count_) bad_record("a link to an entry that does not exist");
    }
  }
  std::fill(clive_.begin(), clive_.end(), 0);
  for (std::uint32_t id = 0; id < count_; ++id) {
    trim_now();
    if (dead(id)) continue;
    if (grade_byte(id) == 0) bad_record("an entry without its grade");
    ++clive_[static_cast<std::size_t>(channel_of(id))];
  }
  for (std::uint32_t id = 0; id < count_; ++id) {
    for (const MeetRef& m : meet_list(id)) {
      if (m.id >= count_) bad_record("a meet with an entry that does not exist");
    }
  }
  std::string why;
  if (!check_graph(&why)) bad_record(why);
  rebuild_roots();
  for (std::uint32_t id = 0; id < count_; ++id) set_omega(id, omega_at(id));
  circle_ids_.clear();
  for (std::uint32_t i = 0; i < count_; ++i) {
    if (grade_byte(i) == static_cast<std::uint8_t>(Grade::Circle)) circle_ids_.push_back(i);
  }
  rebuild_tag_members();
  clear_dirty();
  saved_nodes_ = count_;
  saved_tags_ = tag_names_.size();
  renumbered_ = false;
  // The spheres as they were; where the file has none that fit, they are made when a search first needs them.
  bool fit = spheres_read_;
  for (std::size_t ch = 1; fit && ch < kChannels; ++ch) {
    if (routers_[ch] == nullptr) {
      fit = clive_[ch] == 0;
    } else {
      fit = routers_[ch]->loaded(
          clive_[ch], [&](std::uint32_t id) { return !dead(id) && static_cast<std::size_t>(channel_of(id)) == ch; }, lies_in_);
    }
  }
  if (!fit) {
    for (auto& router : routers_) router.reset();
    std::fill(lies_in_.begin(), lies_in_.end(), kNone);
    waiting_threads_ = 0;
    own_links_.state.store(kWaiting, std::memory_order_relaxed);
    return;
  }
  for (std::uint32_t id = 0; id < count_; ++id) shorten(id);
  for (std::size_t ch = 1; ch < kChannels; ++ch) {
    if (routers_[ch] == nullptr) continue;
    know_tags(static_cast<int>(ch));
    for (const std::uint32_t t : routers_[ch]->known_tags()) judge(static_cast<int>(ch), t);
    if (params_.memory != 0) routers_[ch]->judged(kNone).closes = false;
  }
}

// --- a part of an index -----------------------------------------------------------------------------------------------
struct EcHnsw::Added {
  std::shared_ptr<const spacefile::Part> part;
  std::uint32_t base = 0;
  std::vector<std::uint32_t> tags;     // the index's number of each tag of the part
  std::vector<std::uint32_t> outside;  // the nodes its links lead to outside it
  std::uint32_t node(std::uint32_t number) const {
    const auto n = static_cast<std::uint32_t>(part->names.size());
    return number < n ? base + number : outside[number - n];
  }
};

void EcHnsw::place_by_names(const std::vector<std::string_view>& names, const double* centre, double radius, double* out) const {
  const Manifold& m = space_.manifold;
  std::vector<Vec> about(names.size());
  std::vector<const Vec*> all(names.size());
  for (std::size_t k = 0; k < names.size(); ++k) {
    about[k] = normalize(normalize(interop::hash_embedding(names[k], dim_)));
    all[k] = &about[k];
  }
  const Vec middle(centre, centre + dim_);
  std::vector<double> way(names.size());
  m.geodesics(middle, all.data(), all.size(), way.data());  // in one kernel: a GPU is not asked for one name at a time
  for (std::size_t k = 0; k < names.size(); ++k) {
    const Vec at = way[k] <= radius ? about[k] : m.arc_point(middle, about[k], std::min(1.0, 0.6 * radius / way[k]));
    const Vec there = normalize(at);  // each as often as `put` does it, for the same digits
    std::copy(there.begin(), there.end(), out + k * dim_);
  }
}

EcHnsw::PartLabels EcHnsw::part_of(Label top) const {
  const std::uint32_t first = node_of(top);
  if (!holders_linked(first).empty()) throw std::invalid_argument("it lies in something itself");
  std::vector<std::uint32_t> ids;
  for (const Hit& hit : under(top)) ids.push_back(id_of(hit.label));
  std::sort(ids.begin(), ids.end());
  ids.insert(ids.begin(), first);
  std::unordered_set<std::uint32_t> inside(ids.begin(), ids.end());
  PartLabels out;
  for (const std::uint32_t id : ids) {
    out.all.push_back(labels_[id]);
    for (const MeetRef& m : meet_list(id)) {
      if ((m.how == Meet::Inside || m.how == Meet::On) && inside.count(m.id) == 0) throw std::invalid_argument("something in it lies in something else too");
    }
  }
  for (const std::uint32_t id : ids) {
    for (const EdgeRef& e : out_list(id)) {
      if (inside.insert(e.other).second) out.outside.push_back(labels_[e.other]);
    }
  }
  return out;
}

void EcHnsw::save_part(const PartLabels& labels, const std::vector<std::string_view>& names, const std::vector<std::string_view>& outside,
                       spacefile::Out& out) const {
  std::unordered_map<std::uint32_t, std::uint32_t> number;  // of the part's entries, then of the things outside
  number.reserve(labels.all.size() + labels.outside.size());
  for (const std::vector<Label>* some : {&labels.all, &labels.outside}) {
    for (const Label label : *some) number.emplace(node_of(label), static_cast<std::uint32_t>(number.size()));
  }
  const auto n = static_cast<std::uint32_t>(labels.all.size());
  const auto inside = [&](std::uint32_t id) {
    const auto at = number.find(id);
    return at != number.end() && at->second < n;
  };
  std::unordered_map<std::uint32_t, std::uint32_t> tag_number;
  std::vector<std::uint32_t> tags;
  const auto tag_of = [&](std::uint32_t tag) {
    const auto [at, fresh] = tag_number.emplace(tag, static_cast<std::uint32_t>(tags.size()));
    if (fresh) tags.push_back(tag);
    return at->second;
  };
  std::uint64_t links = 0;
  spacefile::Out entries;
  for (std::uint32_t i = 0; i < n; ++i) {
    const std::uint32_t id = node_of(labels.all[i]);
    const double* const place = row(id);
    spacefile::PartEntry e;
    e.grade = static_cast<std::uint8_t>(grade_at(id));
    e.radius = node(id).radius;
    if (const auto shape = shapes_.find(id); shape != shapes_.end()) {
      for (const std::uint32_t t : shape->second) e.through.push_back(number.at(t));
      e.round = shape->second.radius;
      e.shape.assign(shape->second.geo.begin(), shape->second.geo.end());
    }
    std::size_t holders = 0;
    std::uint32_t holder = n;
    for (const MeetRef& m : meet_list(id)) {
      if (!inside(m.id)) continue;
      const std::uint32_t with = number.at(m.id);
      e.meets.push_back(spacefile::PartEntry::Meet{with, static_cast<std::uint8_t>(m.how)});
      if (m.how == Meet::Inside && holders++ == 0) holder = with;
    }
    if (e.grade == static_cast<std::uint8_t>(Grade::Point) && holders == 1 && holder < i) {
      const std::uint32_t h = node_of(labels.all[holder]);
      Vec there(dim_);
      place_by_names({names[i]}, row(h), node(h).radius, there.data());
      e.by_name = std::equal(there.begin(), there.end(), place);
    }
    if (!e.by_name) e.place.assign(place, place + dim_);
    for (const std::uint32_t t : node(id).tags) e.tags.push_back(tag_of(t));
    std::sort(e.tags.begin(), e.tags.end());  // as a space that loads them has them, so that it saves the same
    for (const EdgeRef& link : out_list(id)) e.out.push_back(spacefile::PartEntry::Link{tag_of(link.tag), number.at(link.other)});
    for (const EdgeRef& link : in_list(id)) {
      if (inside(link.other)) e.in.push_back(spacefile::PartEntry::Link{tag_of(link.tag), number.at(link.other)});
    }
    links += e.out.size();
    spacefile::write_entry(entries, i, e);
  }
  const auto text = [&out](std::string_view s) {
    out.var(s.size());
    for (const char c : s) out.u8(static_cast<std::uint8_t>(c));
  };
  for (const std::vector<std::string_view>* some : {&names, &outside}) {
    out.var(some->size());
    for (const std::string_view name : *some) text(name);
  }
  out.var(tags.size());
  for (const std::uint32_t t : tags) text(tag_name(t));
  out.var(links);
  out.raw(entries.bytes());
}

void EcHnsw::open_entries(const Added& added, std::uint32_t from, Span& span) const {
  const spacefile::Part& part = *added.part;
  const std::uint32_t here = (added.base + from) >> kSpanBits;
  // An entry's place, and what is told by it.
  const auto settle = [&](std::uint32_t i, const double* place) {
    const std::uint32_t at = (added.base + i) & kInSpan;
    std::copy(place, place + dim_, span.coords.begin() + static_cast<std::ptrdiff_t>(at * dim_));
    span.omegas[at] = space_.omega(Vec(place, place + dim_));
  };
  std::map<std::uint32_t, std::vector<std::uint32_t>> by_name;  // the entries placed by their names, by what holds them
  spacefile::PartEntry e;
  for (std::uint32_t i = from; i < part.names.size() && (added.base + i) >> kSpanBits == here; ++i) {
    part.entry(i, e);
    const std::uint32_t at = (added.base + i) & kInSpan;
    if (e.by_name) {
      by_name[added.base + std::find_if(e.meets.begin(), e.meets.end(), [](const auto& m) { return m.how == static_cast<std::uint8_t>(Meet::Inside); })->with].push_back(i);
    } else {
      settle(i, e.place.data());
    }
    span.grade[at] = e.grade;
    Node& node = span.nodes[at];
    node.radius = e.radius;
    node.tags.resize(e.tags.size());
    std::transform(e.tags.begin(), e.tags.end(), node.tags.begin(), [&](std::uint32_t t) { return added.tags[t]; });
    std::sort(node.tags.begin(), node.tags.end());
    if (!e.meets.empty()) {
      if (span.meets.empty()) span.meets.resize(kSpan);
      span.meets[at].resize(e.meets.size());
      std::transform(e.meets.begin(), e.meets.end(), span.meets[at].begin(),
                     [&](const auto& m) { return MeetRef{added.base + m.with, static_cast<Meet>(m.how), Grade::None}; });
    }
    if (!e.out.empty() || !e.in.empty()) {
      if (span.out.empty()) {
        span.out.resize(kSpan);
        span.in.resize(kSpan);
      }
      const auto links = [&](ShortList<EdgeRef>& to, const std::vector<spacefile::PartEntry::Link>& from_part) {
        to.resize(from_part.size());
        std::transform(from_part.begin(), from_part.end(), to.begin(), [&](const auto& link) { return EdgeRef{added.node(link.end), added.tags[link.tag]}; });
      };
      links(span.out[at], e.out);
      links(span.in[at], e.in);
    }
  }
  std::vector<std::string_view> names;
  std::vector<double> places;
  for (const auto& [h, its] : by_name) {
    const bool same = h >> kSpanBits == here;  // what holds something is no point, so its own place is there already
    names.clear();
    for (const std::uint32_t i : its) names.push_back(part.names[i]);
    places.resize(its.size() * dim_);
    place_by_names(names, same ? span.coords.data() + (h & kInSpan) * dim_ : row(h), same ? span.nodes[h & kInSpan].radius : node(h).radius, places.data());
    for (std::size_t k = 0; k < its.size(); ++k) settle(its[k], places.data() + k * dim_);
  }
}

void EcHnsw::load_part(std::shared_ptr<const spacefile::Part> part, Label first, const std::vector<Label>& outside) {
  const auto n = static_cast<std::uint32_t>(part->names.size());
  if (count_ + part->names.size() >= kNone - 1) throw std::length_error("index is full");  // GCOVR_EXCL_LINE: 4 billion entries
  if (part->dim != dim_) throw std::invalid_argument("the part is of a space of dim " + std::to_string(part->dim) + ", and this one has dim " + std::to_string(dim_));
  spacefile::PartEntry e;
  part->entry(0, e);
  const Manifold& m = space_.manifold;
  for (const IdSet* top : {&roots_, &free_}) {
    for (const std::uint32_t y : top->ids) {
      if (between(m, row(y), e.place.data(), dim_) <= node(y).radius + e.radius + 1e-9 * m.diameter()) {
        throw std::invalid_argument("there is no room for `" + std::string(part->names[0]) + "` where it lay: something is there already");
      }
    }
  }
  auto added = std::make_shared<Added>();
  added->part = part;
  added->base = count_;
  for (const Label label : outside) added->outside.push_back(node_of(label));
  for (const std::string_view tag : part->tags) added->tags.push_back(intern_tag(std::string(tag)));
  // Its nodes, without their spans: but for the first ones, which stand in a span that is there.
  labels_.reserve(count_ + n);
  for (std::uint32_t i = 0; i < n; ++i) labels_.push_back(first + i);
  const std::uint32_t base = added->base;
  count_ += n;
  if (ids_.full(count_)) {
    know_labels();
  } else {
    for (std::uint32_t id = base; id < count_; ++id) ids_.place(static_cast<std::size_t>(mix_key(labels_[id])), id);
  }
  for (std::uint32_t id = base; id < count_; id = (id | kInSpan) + 1) {
    if ((id & kInSpan) != 0) {
      open_entries(*added, 0, span_of(id, true));
      continue;
    }
    slots_.push_back(std::make_unique<Slot>());
    Slot& slot = *slots_.back();
    slot.index = static_cast<std::uint32_t>(slots_.size() - 1);
    slot.part = added;
    slot.first = id - base;
    slot.changed.store(0, std::memory_order_relaxed);
  }
  // What is kept of an entry beside it: its shape, its tags, and its links to things outside.
  std::array<std::size_t, kChannels> grades{};
  LoadedPart& its = parts_.emplace_back();
  its.first = base;
  its.past = count_;
  its.has.resize(tag_names_.size());
  tag_members_.resize(std::max<std::size_t>(tag_members_.size(), tag_names_.size()));
  std::vector<Vec> places;  // of the entries that have their own, to be measured together
  const auto reach = [&] {
    std::vector<const Vec*> all;
    for (const Vec& place : places) all.push_back(&place);
    std::vector<double> way(all.size());
    m.geodesics(its.centre, all.data(), all.size(), way.data());
    for (const double w : way) its.reach = std::max(its.reach, w);
    places.clear();
  };
  for (std::uint32_t i = 0; i < n; ++i) {
    part->entry(i, e);
    ++grades[e.grade];
    if (i == 0) {  // what is placed by its name lies in the first, which holds all
      its.centre = e.place;
      its.reach = e.radius;
    } else if (!e.by_name) {
      places.push_back(e.place);
      if (places.size() == kScanChunk) reach();
    }
    if (!e.through.empty()) {
      Shape shape;
      shape.points = static_cast<std::uint32_t>(e.through.size());
      for (std::size_t k = 0; k < e.through.size(); ++k) shape.through[k] = base + e.through[k];
      shape.radius = e.round;
      shape.geo.assign(e.shape.begin(), e.shape.end());
      if (shape.points == 3) circle_ids_.push_back(base + i);
      shapes_.emplace(base + i, std::move(shape));
    }
    for (const std::uint32_t t : e.tags) tag_members_[added->tags[t]].push_back(base + i);
    for (const spacefile::PartEntry::Link& link : e.out) {
      its.has[added->tags[link.tag]] = 1;
      if (link.end >= n) in_list_w(added->node(link.end)).push_back(EdgeRef{base + i, added->tags[link.tag]});
    }
  }
  reach();
  edge_count_ += static_cast<std::size_t>(part->links);
  std::vector<EdgeOp>().swap(edge_journal_);
  edges_whole_ = !renumbered_;  // the next save writes every link
  (grade_at(base) == Grade::Sphere ? roots_ : free_).add(base);
  // Its entries wait for their links as any new ones do, but for links among themselves alone.
  clive_.resize(clive_.size() + kChannels);
  routers_.resize(clive_.size());
  lies_in_.resize(count_, kNone);
  if (params_.memory != 0 || route_ == nullptr || prune_.theta_min > 0.0) {  // as expect()
    for (std::uint32_t id = base; id < count_; ++id) {
      trim_now();
      link_new(id, false);
    }
    return;
  }
  live_ += n;
  std::copy(grades.begin(), grades.end(), clive_.end() - kChannels);
  its.links.state.store(kWaiting, std::memory_order_relaxed);
  part_tags_ = tag_names_.size();
}

bool EcHnsw::keep_parts(std::size_t n) {
  std::uint32_t past = 0;
  for (const LoadedPart& part : parts_) {
    if (part.first != past) return false;
    past = part.past;
  }
  if (n == 0 || parts_.size() != n || part_changed_ || params_.memory != 0) return false;
  // The entries of the parts that others are linked to or meet, the tags those have, and the edges that go.
  std::vector<std::uint32_t> linked;
  std::vector<std::uint32_t> met;
  std::vector<std::uint8_t> tagged(tag_names_.size());
  std::vector<std::uint8_t> joined(tag_names_.size());
  for (std::uint32_t id = past; id < count_; ++id) {
    for (const std::uint32_t t : node(id).tags) tagged[t] = 1;
    for (const EdgeRef& e : out_list(id)) {
      joined[e.tag] = 1;
      --edge_count_;
      if (e.other < past) linked.push_back(e.other);
    }
    for (const EdgeRef& e : in_list(id)) {
      if (e.other >= past) continue;
      joined[e.tag] = 1;
      --edge_count_;
      linked.push_back(e.other);
    }
    for (const MeetRef& m : meet_list(id)) {
      if (m.id < past) met.push_back(m.id);
    }
  }
  const auto take_out = [](auto& list, const auto& other) { list.erase(std::remove_if(list.begin(), list.end(), other), list.end()); };
  const auto once = [](std::vector<std::uint32_t>& ids) {
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
  };
  once(linked);
  once(met);
  for (const std::uint32_t id : linked) {
    take_out(out_list_w(id), [past](const EdgeRef& e) { return e.other >= past; });
    take_out(in_list_w(id), [past](const EdgeRef& e) { return e.other >= past; });
  }
  for (const std::uint32_t id : met) take_out(meet_list_w(id), [past](const MeetRef& m) { return m.id >= past; });
  for (std::size_t t = 0; t < part_tags_; ++t) {
    if (tagged[t] != 0) take_out(tag_members_[t], [past](std::uint32_t id) { return id >= past; });
    if (joined[t] != 0 && t < tag_edges_.size()) take_out(tag_edges_[t], [past](const EdgeEnds& e) { return std::max(e.from, e.to) >= past; });
  }
  if (tag_names_.size() > part_tags_) {
    NameTable first;
    for (std::size_t t = 0; t < part_tags_; ++t) first.add(tag_names_.name_at(t), t);
    tag_names_ = std::move(first);
    tag_members_.resize(part_tags_);
    tag_edges_.resize(std::min(tag_edges_.size(), part_tags_));
    for (LoadedPart& part : parts_) part.has.resize(std::min(part.has.size(), part_tags_));
  }
  std::erase_if(shapes_, [past](const auto& shape) { return shape.first >= past; });
  take_out(circle_ids_, [past](std::uint32_t id) { return id >= past; });
  clear_dirty();
  for (std::uint32_t id = count_; id > past; --id) ids_.take_last(static_cast<std::size_t>(mix_key(labels_[id - 1])), id - 1);
  shrink_to(past);
  roots_.clear();
  free_.clear();
  for (const LoadedPart& part : parts_) {
    if (holders_linked(part.first).empty()) (grade_at(part.first) == Grade::Sphere ? roots_ : free_).add(part.first);
  }
  own_links_.making.reset();
  own_links_.state.store(kLinked, std::memory_order_relaxed);
  waiting_.clear();
  for (std::size_t ch = 0; ch < kChannels; ++ch) routers_[ch].reset();
  drop_own_ways([this](std::size_t ch, std::uint32_t tag) { return ch < kChannels || tag >= part_tags_; }, true);
  for (const auto& router : routers_) {
    if (router != nullptr) router->forget_from(static_cast<std::uint32_t>(part_tags_));
  }
  std::fill(clive_.begin(), clive_.begin() + kChannels, std::size_t{0});
  live_ = past;
  tombstones_ = 0;
  // Nothing of it is in a file.
  saved_nodes_ = 0;
  saved_tags_ = 0;
  renumbered_ = true;
  edges_whole_ = false;
  std::vector<EdgeOp>().swap(edge_journal_);
  return true;
}

void EcHnsw::moved_in_part(std::uint32_t id) {
  const std::size_t group = group_of(id);
  if (group == 0) return;
  LoadedPart& part = parts_[group - 1];
  part.reach = std::max(part.reach, between(space_.manifold, part.centre.data(), row(id), dim_));
}

double EcHnsw::least_to(const LoadedPart& part, const Vec& q, double omega_q) const {
  if (route_ == nullptr) return 0.0;  // a metric of the program's own may put anything anywhere
  const double away = between(space_.manifold, q.data(), part.centre.data(), dim_) - part.reach;
  if (away <= 0.0) return 0.0;
  return away * least_stretch(omega_q);
}

void EcHnsw::dissolve_parts() {
  if (parts_.empty()) return;
  std::vector<std::uint32_t> all;
  for (const LoadedPart& part : parts_) {
    const bool linked = part.links.state.load(std::memory_order_relaxed) == kLinked;
    for (std::uint32_t id = part.first; id < part.past; ++id) {
      trim_now();
      if (linked) set_links(id, nullptr, 0);
      lies_in_[id] = kNone;
      if (dead(id)) continue;
      all.push_back(id);
    }
  }
  own_links_.making.reset();
  parts_.clear();
  for (std::size_t ch = kChannels; ch < clive_.size(); ++ch) clive_[ch % kChannels] += clive_[ch];
  clive_.resize(kChannels);
  routers_.resize(kChannels);
  drop_own_ways([](std::size_t, std::uint32_t) { return true; }, true);
  std::vector<std::uint32_t> before = std::exchange(waiting_, {});
  waiting_.resize(before.size() + all.size());
  std::merge(before.begin(), before.end(), all.begin(), all.end(), waiting_.begin());
  if (own_links_.state.load(std::memory_order_relaxed) != kSome) own_links_.state.store(kWaiting, std::memory_order_release);
}

std::uint64_t EcHnsw::label_digest() const {
  std::uint64_t sum = 0;
  for (std::uint32_t id = 0; id < count_; ++id) {
    if (!dead(id)) sum += Rng::mix(labels_[id], 0);
  }
  return sum;
}

std::uint64_t EcHnsw::memory_bytes() const {
  // The spans in memory, and a slot for each span.
  std::uint64_t bytes = sizeof(*this) + slots_.capacity() * sizeof(std::unique_ptr<Slot>) + slots_.size() * sizeof(Slot);
  for (const auto& slot : slots_) {
    const Span* s = slot->span.load(std::memory_order_acquire);
    if (s != nullptr) bytes += span_bytes(*s);
  }
  bytes += labels_.capacity() * sizeof(Label) + ids_.bytes() + lies_in_.capacity() * sizeof(std::uint32_t);
  bytes += shorts_.capacity() * sizeof(shorts_[0]);
  for (const auto& some : shorts_) bytes += some != nullptr ? kSpan * short_dim() * sizeof(std::int16_t) : 0;
  for (const auto& router : routers_) bytes += sizeof(router) + (router != nullptr ? router->bytes() : 0);
  bytes += tag_names_.bytes();
  for (const auto& [key, own] : own_ways_) bytes += sizeof(key) + sizeof(own) + 2 * sizeof(void*) + own->bytes();
  bytes += circle_ids_.capacity() * sizeof(std::uint32_t) + dirty_list_.capacity() * sizeof(std::uint32_t);
  bytes += tag_members_.capacity() * sizeof(ShortList<std::uint32_t>);
  for (const auto& members : tag_members_) bytes += members.bytes();
  bytes += shapes_.bucket_count() * sizeof(void*);
  for (const auto& [id, shape] : shapes_) {
    bytes += sizeof(void*) + sizeof(std::pair<const std::uint32_t, Shape>) + shape.geo.capacity() * sizeof(double);
  }
  bytes += (roots_.ids.capacity() + roots_.at.capacity() + free_.ids.capacity() + free_.at.capacity()) * sizeof(std::uint32_t);
  bytes += edge_journal_.capacity() * sizeof(EdgeOp);
  bytes += tag_edges_.capacity() * sizeof(std::vector<EdgeEnds>);
  for (const auto& edges : tag_edges_) bytes += edges.capacity() * sizeof(EdgeEnds);
  return bytes;
}

}  // namespace synaptic
