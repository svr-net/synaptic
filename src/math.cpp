// Synaptic - fused math kernels: the description run on the CPU, the registry of backends,
// and the C ABI of math.h. See synaptic/math.hpp.
#include "synaptic/math.hpp"

#include "synaptic/common.hpp"
#include "math_levels.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace synaptic::math {

namespace {

constexpr std::size_t kMaxDepth = 64;

bool valid_name(const std::string& name) {
  if (name.empty() || name.size() > 64) return false;
  for (const char c : name) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    if (!ok) return false;
  }
  return !(name[0] >= '0' && name[0] <= '9');
}

/// Registered backends: a list that only grows at its head, by compare-exchange. An entry
/// is never removed, so what a lookup finds stays valid for the life of the process.
struct Entry {
  Backend backend;
  Entry* older = nullptr;
};
std::atomic<Entry*> newest{nullptr};

const Backend& described_backend() {
  static const Backend shared{"shared", synaptic_math_vtable{nullptr}, nullptr, true, {}, nullptr};
  return shared;
}

// dot_rows, its lanes one vector of the compiler's, which it keeps in the registers of the
// function it is part of: the same source is compiled for each width.
#if defined(__GNUC__) || defined(__clang__)
#define SYNAPTIC_ALWAYS_INLINE __attribute__((always_inline)) inline
// Aligned as a double is: rows start anywhere, and a lane vector kept on the stack (a build that
// is not optimised) must not need more, since GCC does not align one to 64 bytes under its
// address sanitizer.
typedef double RowItems __attribute__((vector_size(kLanes * sizeof(double)), aligned(sizeof(double)), may_alias));

SYNAPTIC_ALWAYS_INLINE void rows_of_lanes(const double* u, std::size_t n, const double* const* rows, std::size_t count, double* out) noexcept {
  constexpr std::size_t kAhead = 4;
  const std::size_t ahead_bytes = (n < 64 ? n : std::size_t{64}) * sizeof(double);
  for (std::size_t r = 0; r < count && r < kAhead; ++r) prefetch(rows[r], ahead_bytes);
  for (std::size_t r = 0; r < count; ++r) {
    if (r + kAhead < count) prefetch(rows[r + kAhead], ahead_bytes);
    const double* v = rows[r];
    double total = 0.0;
    for (std::size_t b = 0; b < n; b += kBlock) {
      const std::size_t end = b + kBlock < n ? b + kBlock : n;
      RowItems l = {};
      std::size_t i = b;
      for (; i + kLanes <= end; i += kLanes) l += *reinterpret_cast<const RowItems*>(v + i) * *reinterpret_cast<const RowItems*>(u + i);
      if (i < end) {  // the last items, as dot_block takes them: those past the end count as +0.0
        double t[kLanes] = {};
        for (std::size_t k = 0; i + k < end; ++k) t[k] = v[i + k] * u[i + k];
        l += *reinterpret_cast<const RowItems*>(t);
      }
      total += ((l[0] + l[1]) + (l[2] + l[3])) + ((l[4] + l[5]) + (l[6] + l[7]));
    }
    out[r] = total;
  }
}

// Points side by side: a vector holds one coordinate of eight points, so that what is a lane of dot_rows is a vector here, and
// the lanes are added in its order. They have a name each: an array of them would be kept in memory, not in registers.
SYNAPTIC_ALWAYS_INLINE void columns_of_lanes(const double* u, const double* columns, std::size_t n, std::size_t count, double* out) noexcept {
  for (std::size_t j = 0; j < count; j += kLanes) {
    const RowItems* v = reinterpret_cast<const RowItems*>(columns + j * n);
    RowItems total = {};
    for (std::size_t b = 0; b < n; b += kBlock) {
      const std::size_t end = b + kBlock < n ? b + kBlock : n;
      RowItems l0 = {}, l1 = {}, l2 = {}, l3 = {}, l4 = {}, l5 = {}, l6 = {}, l7 = {};
      std::size_t i = b;
      for (; i + kLanes <= end; i += kLanes) {
        l0 += v[i] * u[i];
        l1 += v[i + 1] * u[i + 1];
        l2 += v[i + 2] * u[i + 2];
        l3 += v[i + 3] * u[i + 3];
        l4 += v[i + 4] * u[i + 4];
        l5 += v[i + 5] * u[i + 5];
        l6 += v[i + 6] * u[i + 6];
        l7 += v[i + 7] * u[i + 7];
      }
      const std::size_t rest = end - i;
      if (rest > 0) l0 += v[i] * u[i];
      if (rest > 1) l1 += v[i + 1] * u[i + 1];
      if (rest > 2) l2 += v[i + 2] * u[i + 2];
      if (rest > 3) l3 += v[i + 3] * u[i + 3];
      if (rest > 4) l4 += v[i + 4] * u[i + 4];
      if (rest > 5) l5 += v[i + 5] * u[i + 5];
      if (rest > 6) l6 += v[i + 6] * u[i + 6];
      total += ((l0 + l1) + (l2 + l3)) + ((l4 + l5) + (l6 + l7));
    }
    *reinterpret_cast<RowItems*>(out + j) = total;
  }
}

typedef long long RowPlaces __attribute__((vector_size(kLanes * sizeof(double)), aligned(sizeof(double)), may_alias));

// The smallest is known with its place at the end of the pass that takes the others out: no second look for it.
SYNAPTIC_ALWAYS_INLINE std::size_t next_of_lanes(double* left, const double* row, const double* limits, std::size_t count) noexcept {
  const RowItems out = RowItems{} + std::numeric_limits<double>::infinity();
  RowItems low = out;
  RowPlaces here = {0, 1, 2, 3, 4, 5, 6, 7};
  RowPlaces place = here;
  for (std::size_t j = 0; j < count; j += kLanes) {
    RowItems* at = reinterpret_cast<RowItems*>(left + j);
    const RowItems x = *reinterpret_cast<const RowItems*>(row + j) < *reinterpret_cast<const RowItems*>(limits + j) ? out : *at;
    *at = x;
    const RowPlaces lower = x < low;
    low = lower ? x : low;
    place = lower ? here : place;
    here += static_cast<long long>(kLanes);
  }
  std::size_t best = 0;
  for (std::size_t k = 1; k < kLanes; ++k) {
    if (low[k] < low[best] || (low[k] == low[best] && place[k] < place[best])) best = k;
  }
  return static_cast<std::size_t>(place[best]);
}

// Four vectors of the row stay in registers while all the other rows are taken off them.
SYNAPTIC_ALWAYS_INLINE void off_of_lanes(double* row, const double* const* rows, const double* l, std::size_t many, std::size_t count) noexcept {
  std::size_t j = 0;
  for (; j + 4 * kLanes <= count; j += 4 * kLanes) {
    RowItems* at = reinterpret_cast<RowItems*>(row + j);
    RowItems a = at[0], b = at[1], c = at[2], d = at[3];
    for (std::size_t p = 0; p < many; ++p) {
      const RowItems* v = reinterpret_cast<const RowItems*>(rows[p] + j);
      a -= v[0] * l[p];
      b -= v[1] * l[p];
      c -= v[2] * l[p];
      d -= v[3] * l[p];
    }
    at[0] = a;
    at[1] = b;
    at[2] = c;
    at[3] = d;
  }
  for (; j < count; ++j) {
    double x = row[j];
    for (std::size_t p = 0; p < many; ++p) x -= rows[p][j] * l[p];
    row[j] = x;
  }
}

void rows_as_built(const double* u, std::size_t n, const double* const* rows, std::size_t count, double* out) noexcept {
  rows_of_lanes(u, n, rows, count, out);
}

void columns_as_built(const double* u, const double* columns, std::size_t n, std::size_t count, double* out) noexcept {
  columns_of_lanes(u, columns, n, count, out);
}

std::size_t next_as_built(double* left, const double* row, const double* limits, std::size_t count) noexcept {
  return next_of_lanes(left, row, limits, count);
}

void off_as_built(double* row, const double* const* rows, const double* l, std::size_t many, std::size_t count) noexcept {
  off_of_lanes(row, rows, l, many, count);
}

#if defined(__x86_64__)
__attribute__((target("avx2"))) void rows_avx2(const double* u, std::size_t n, const double* const* rows, std::size_t count,
                                               double* out) noexcept {
  rows_of_lanes(u, n, rows, count, out);
}

__attribute__((target("avx512f"))) void rows_avx512(const double* u, std::size_t n, const double* const* rows, std::size_t count,
                                                    double* out) noexcept {
  rows_of_lanes(u, n, rows, count, out);
}

__attribute__((target("avx2"))) void columns_avx2(const double* u, const double* columns, std::size_t n, std::size_t count, double* out) noexcept {
  columns_of_lanes(u, columns, n, count, out);
}

__attribute__((target("avx512f"))) void columns_avx512(const double* u, const double* columns, std::size_t n, std::size_t count, double* out) noexcept {
  columns_of_lanes(u, columns, n, count, out);
}

__attribute__((target("avx2"))) std::size_t next_avx2(double* left, const double* row, const double* limits, std::size_t count) noexcept {
  return next_of_lanes(left, row, limits, count);
}

__attribute__((target("avx512f"))) std::size_t next_avx512(double* left, const double* row, const double* limits, std::size_t count) noexcept {
  return next_of_lanes(left, row, limits, count);
}

__attribute__((target("avx2"))) void off_avx2(double* row, const double* const* rows, const double* l, std::size_t many, std::size_t count) noexcept {
  off_of_lanes(row, rows, l, many, count);
}

__attribute__((target("avx512f"))) void off_avx512(double* row, const double* const* rows, const double* l, std::size_t many, std::size_t count) noexcept {
  off_of_lanes(row, rows, l, many, count);
}
#endif
#else
void rows_as_built(const double* u, std::size_t n, const double* const* rows, std::size_t count, double* out) noexcept {
  for (std::size_t r = 0; r < count; ++r) {
    double total = 0.0;
    for (std::size_t b = 0; b < n; b += kBlock) total += dot_block(rows[r] + b, u + b, n - b < kBlock ? n - b : kBlock);
    out[r] = total;
  }
}

void columns_as_built(const double* u, const double* columns, std::size_t n, std::size_t count, double* out) noexcept {
  for (std::size_t j = 0; j < (count + kLanes - 1) / kLanes * kLanes; ++j) {
    const double* v = columns + j / kLanes * kLanes * n + j % kLanes;
    out[j] = sum(n, [&](std::size_t i) { return v[i * kLanes] * u[i]; }, OneThread{});
  }
}

std::size_t next_as_built(double* left, const double* row, const double* limits, std::size_t count) noexcept {
  std::size_t best = 0;
  for (std::size_t j = 0; j < (count + kLanes - 1) / kLanes * kLanes; ++j) {
    if (row[j] < limits[j]) left[j] = std::numeric_limits<double>::infinity();
    if (left[j] < left[best]) best = j;
  }
  return best;
}

void off_as_built(double* row, const double* const* rows, const double* l, std::size_t many, std::size_t count) noexcept {
  for (std::size_t j = 0; j < count; ++j) {
    double x = row[j];
    for (std::size_t p = 0; p < many; ++p) x -= rows[p][j] * l[p];
    row[j] = x;
  }
}
#endif

/// One value on the stack of a description: kTile items, or one scalar.
struct Slot {
  const double* items = nullptr;
  double scalar = 0.0;
  bool is_scalar = false;
};

/// d[j] = op(j) for j < m, four at a time.
template <class Op>
inline void each(double* d, std::size_t m, Op&& op) {
  std::size_t j = 0;
  for (; j + 4 <= m; j += 4) {
    d[j] = op(j);
    d[j + 1] = op(j + 1);
    d[j + 2] = op(j + 2);
    d[j + 3] = op(j + 3);
  }
  for (; j < m; ++j) d[j] = op(j);
}

template <class F>
inline void binary(Slot& a, const Slot& b, double* d, std::size_t m, F&& f) {
  if (a.is_scalar && b.is_scalar) {
    a.scalar = f(a.scalar, b.scalar);
    return;
  }
  if (a.is_scalar) {
    const double x = a.scalar;
    const double* y = b.items;
    each(d, m, [&](std::size_t j) { return f(x, y[j]); });
  } else if (b.is_scalar) {
    const double* x = a.items;
    const double y = b.scalar;
    each(d, m, [&](std::size_t j) { return f(x[j], y); });
  } else {
    const double* x = a.items;
    const double* y = b.items;
    each(d, m, [&](std::size_t j) { return f(x[j], y[j]); });
  }
  a = Slot{d, 0.0, false};
}

/// An operation on one value: a scalar stays a scalar, items go to d.
template <class F>
inline void one(Slot& a, double* d, std::size_t m, F&& f) {
  if (a.is_scalar) {
    a.scalar = f(a.scalar);
    return;
  }
  const double* x = a.items;
  each(d, m, [&](std::size_t j) { return f(x[j]); });
  a = Slot{d, 0.0, false};
}

/// Runs a description over the items [i0, i0 + m) at (r, c); m <= kTile. The result is
/// the items it points to, or a scalar.
class Machine {
 public:
  /// Room for the deepest stack of the description, each place a tile of `tile` items: on
  /// the stack of the thread when it is small (a few short vectors), else on the heap.
  Machine(const synaptic_math_kernel& k, std::size_t depth, std::size_t tile) : k_(k), tile_(tile) {
    if (depth * tile > small_.size()) {
      big_.resize(depth * tile);
      scratch_ = big_.data();
    } else {
      scratch_ = small_.data();
    }
  }

  /// Runs the first `size` operations of the description (all of them by default).
  Slot run(std::size_t r, std::size_t c, std::size_t i0, std::size_t m, std::size_t size = SIZE_MAX) {
    std::size_t sp = 0;
    const std::size_t end = std::min(size, k_.code_size);
    for (std::size_t pc = 0; pc < end; ++pc) {
      switch (k_.code[pc]) {
        case SYNAPTIC_MATH_INPUT: {
          const synaptic_math_input& in = k_.inputs[k_.code[++pc]];
          const double* base = in.axis == SYNAPTIC_MATH_VECTOR ? in.data : in.axis == SYNAPTIC_MATH_BY_ROW ? in.rows[r] : in.rows[c];
          stack_[sp++] = Slot{base + i0, 0.0, false};
          break;
        }
        case SYNAPTIC_MATH_SCALAR: stack_[sp++] = Slot{nullptr, k_.scalars[k_.code[++pc]], true}; break;
        case SYNAPTIC_MATH_ADD:
          --sp;
          binary(stack_[sp - 1], stack_[sp], place(sp - 1), m, [](double x, double y) { return x + y; });
          break;
        case SYNAPTIC_MATH_SUB:
          --sp;
          binary(stack_[sp - 1], stack_[sp], place(sp - 1), m, [](double x, double y) { return x - y; });
          break;
        case SYNAPTIC_MATH_MUL:
          --sp;
          binary(stack_[sp - 1], stack_[sp], place(sp - 1), m, [](double x, double y) { return x * y; });
          break;
        case SYNAPTIC_MATH_DIV:
          --sp;
          binary(stack_[sp - 1], stack_[sp], place(sp - 1), m, [](double x, double y) { return x / y; });
          break;
        case SYNAPTIC_MATH_NEG: one(stack_[sp - 1], place(sp - 1), m, [](double x) { return -x; }); break;
        case SYNAPTIC_MATH_ABS: one(stack_[sp - 1], place(sp - 1), m, [](double x) { return std::fabs(x); }); break;
        case SYNAPTIC_MATH_SQRT: one(stack_[sp - 1], place(sp - 1), m, [](double x) { return std::sqrt(x); }); break;
        case SYNAPTIC_MATH_EXP: one(stack_[sp - 1], place(sp - 1), m, [](double x) { return std::exp(x); }); break;
        case SYNAPTIC_MATH_ACOS: one(stack_[sp - 1], place(sp - 1), m, [](double x) { return acos_clip(x); }); break;
        // SYNAPTIC_MATH_ASIN: check() has refused anything else.
        default: one(stack_[sp - 1], place(sp - 1), m, [](double x) { return asin_clip(x); }); break;
      }
    }
    return stack_[0];
  }
  /// The second value on the stack after a run that left two (an accurate sum's product).
  const Slot& second() const noexcept { return stack_[1]; }

 private:
  double* place(std::size_t at) noexcept { return scratch_ + at * tile_; }

  const synaptic_math_kernel& k_;
  std::size_t tile_;
  std::array<Slot, kMaxDepth> stack_{};
  std::array<double, 512> small_;  // written before it is read
  std::vector<double> big_;
  double* scratch_ = nullptr;
};

/// The deepest the stack of a well-formed description goes.
std::size_t depth_of(const synaptic_math_kernel& k) {
  std::size_t depth = 0;
  std::size_t deepest = 1;
  for (std::size_t pc = 0; pc < k.code_size; ++pc) {
    const std::uint8_t op = k.code[pc];
    if (op == SYNAPTIC_MATH_INPUT || op == SYNAPTIC_MATH_SCALAR) {
      ++pc;
      deepest = std::max(deepest, ++depth);
    } else if (!one_value(op)) {
      --depth;
    }
  }
  return deepest;
}

}  // namespace

namespace {

// --- the chains `gpu` and `qpu` (math.h) ------------------------------------------------------

/// A device a host put at the head of a chain; one per kind, set once by compare-exchange.
struct HostDevice {
  synaptic_math_device device{};
  void* user = nullptr;
};
std::atomic<HostDevice*> host_gpu{nullptr};
std::atomic<HostDevice*> host_qpu{nullptr};

bool host_available(const std::atomic<HostDevice*>& slot) {
  const HostDevice* d = slot.load(std::memory_order_acquire);
  return d != nullptr && d->device.available(d->user) == 1;
}

/// The engine's Vulkan GPU: started at the first program that names `gpu` or `qpu` (an
/// instance and a device take time to make), by one thread; the others spin until it is
/// done. 0 not tried, 1 being started, 2 ready, 3 not available.
std::atomic<std::uint32_t> vulkan_state{0};
std::atomic<bool> vulkan_allowed{true};

bool vulkan_ready() {
  std::uint32_t expected = 0;
  if (vulkan_state.compare_exchange_strong(expected, 1, std::memory_order_acq_rel)) {
    std::string why;
    vulkan_state.store(vulkan_start(&why) ? 2 : 3, std::memory_order_release);
  }
  while (vulkan_state.load(std::memory_order_acquire) == 1) (void)spin_while(vulkan_state, 1);
  return vulkan_state.load(std::memory_order_acquire) == 2;
}

bool host_gpu_run(const synaptic_math_kernel& k, double* out) {
  const HostDevice* d = host_gpu.load(std::memory_order_acquire);
  return d != nullptr && d->device.run(d->user, &k, out) == 1;
}

/// The levels the QPU's simulation runs its kernels on: a kernel a level hands back (one too
/// big for the device) is run by the next one down, with the same digits.
bool gpu_on_host(const synaptic_math_kernel& k, double* out) { return host_gpu_run(k, out) || simulated_gpu_run(k, out); }
bool gpu_on_vulkan(const synaptic_math_kernel& k, double* out) { return vulkan_run(k, out) || simulated_gpu_run(k, out); }  // GCOVR_EXCL_LINE: Vulkan only (SYNAPTIC_GPU; the gpu target runs it)
bool gpu_on_webgpu(const synaptic_math_kernel& k, double* out) { return webgpu_run(k, out) || simulated_gpu_run(k, out); }  // GCOVR_EXCL_LINE: WebGPU only (a browser; the browser target runs it)

int run_gpu_host(void*, const synaptic_math_kernel* k, double* out) { return host_gpu_run(*k, out) ? 1 : 0; }
int run_gpu_vulkan(void*, const synaptic_math_kernel* k, double* out) { return vulkan_run(*k, out) ? 1 : 0; }  // GCOVR_EXCL_LINE: Vulkan only (SYNAPTIC_GPU; the gpu target runs it)
int run_gpu_webgpu(void*, const synaptic_math_kernel* k, double* out) { return webgpu_run(*k, out) ? 1 : 0; }  // GCOVR_EXCL_LINE: WebGPU only (a browser; the browser target runs it)
int run_gpu_simulated(void*, const synaptic_math_kernel* k, double* out) { return simulated_gpu_run(*k, out) ? 1 : 0; }
int run_qpu_host(void*, const synaptic_math_kernel* k, double* out) {
  const HostDevice* d = host_qpu.load(std::memory_order_acquire);
  return d != nullptr && d->device.run(d->user, k, out) == 1 ? 1 : 0;
}
int run_qpu_on_host_gpu(void*, const synaptic_math_kernel* k, double* out) { return qpu_simulated_run(*k, out, &gpu_on_host) ? 1 : 0; }
int run_qpu_on_vulkan(void*, const synaptic_math_kernel* k, double* out) { return qpu_simulated_run(*k, out, &gpu_on_vulkan) ? 1 : 0; }  // GCOVR_EXCL_LINE: Vulkan only (SYNAPTIC_GPU; the gpu target runs it)
int run_qpu_on_webgpu(void*, const synaptic_math_kernel* k, double* out) { return qpu_simulated_run(*k, out, &gpu_on_webgpu) ? 1 : 0; }  // GCOVR_EXCL_LINE: WebGPU only (a browser; the browser target runs it)
int run_qpu_on_simulated(void*, const synaptic_math_kernel* k, double* out) {
  return qpu_simulated_run(*k, out, &simulated_gpu_run) ? 1 : 0;
}

/// Each level of the chains: a backend of its own, with what it counted.
struct Level {
  Counts counts;
  Backend backend;
  Level(const char* name, const char* level, int (*run)(void*, const synaptic_math_kernel*, double*))
      : backend{name, synaptic_math_vtable{run}, nullptr, false, level, nullptr} {
    backend.counts = &counts;
  }
};
Level gpu_host_level("gpu", "gpu (the host's device)", &run_gpu_host);
Level gpu_vulkan_level("gpu", "gpu (Vulkan)", &run_gpu_vulkan);
Level gpu_webgpu_level("gpu", "gpu (WebGPU)", &run_gpu_webgpu);
Level gpu_simulated_level("gpu", "gpu simulated on the CPU", &run_gpu_simulated);
Level qpu_host_level("qpu", "qpu (the host's device)", &run_qpu_host);
Level qpu_on_host_gpu_level("qpu", "qpu simulated on the gpu (the host's device)", &run_qpu_on_host_gpu);
Level qpu_on_vulkan_level("qpu", "qpu simulated on the gpu (Vulkan)", &run_qpu_on_vulkan);
Level qpu_on_webgpu_level("qpu", "qpu simulated on the gpu (WebGPU)", &run_qpu_on_webgpu);
Level qpu_on_simulated_level("qpu", "qpu simulated on the gpu simulated on the CPU", &run_qpu_on_simulated);

const Backend* resolve_gpu() {
  if (host_available(host_gpu)) return &gpu_host_level.backend;
  if (vulkan_allowed.load(std::memory_order_acquire) && vulkan_ready()) return &gpu_vulkan_level.backend;
  if (webgpu_ready()) return &gpu_webgpu_level.backend;  // GCOVR_EXCL_LINE: WebGPU only (a browser; the browser target runs it)
  return &gpu_simulated_level.backend;
}

const Backend* resolve_qpu() {
  if (host_available(host_qpu)) return &qpu_host_level.backend;
  const Backend* gpu = resolve_gpu();
  if (gpu == &gpu_host_level.backend) return &qpu_on_host_gpu_level.backend;
  if (gpu == &gpu_vulkan_level.backend) return &qpu_on_vulkan_level.backend;
  if (gpu == &gpu_webgpu_level.backend) return &qpu_on_webgpu_level.backend;  // GCOVR_EXCL_LINE: WebGPU only (a browser; the browser target runs it)
  return &qpu_on_simulated_level.backend;
}

bool built_in(const std::string& name) { return name == "cpu" || name == "shared" || name == "gpu" || name == "qpu"; }

}  // namespace

const Backend* find_backend(const std::string& name, bool* known) {
  if (known != nullptr) *known = true;
  if (name == "cpu") return nullptr;
  if (name == "shared") return &described_backend();
  if (name == "gpu") return resolve_gpu();
  if (name == "qpu") return resolve_qpu();
  const Backend* found = nullptr;
  for (const Entry* e = newest.load(std::memory_order_acquire); e != nullptr; e = e->older) {
    if (e->backend.name == name) found = &e->backend;  // the oldest entry of the name
  }
  if (found == nullptr && known != nullptr) *known = false;
  return found;
}

std::string level_of(const Backend* backend) {
  if (backend == nullptr) return "cpu";
  if (backend->level.empty()) return backend->name;
  if (backend == &gpu_vulkan_level.backend || backend == &qpu_on_vulkan_level.backend) {
    // GCOVR_EXCL_START: a Vulkan level, started only in a build with SYNAPTIC_GPU (the gpu target runs it)
    const std::string text = backend->level;
    return text.substr(0, text.size() - 1) + ": " + vulkan_device() + ")";
    // GCOVR_EXCL_STOP
  }
  if (backend == &gpu_webgpu_level.backend || backend == &qpu_on_webgpu_level.backend) {
    // GCOVR_EXCL_START: a WebGPU level, started only in a browser (the browser target runs it)
    const std::string text = backend->level;
    return text.substr(0, text.size() - 1) + ": " + webgpu_device() + ")";
    // GCOVR_EXCL_STOP
  }
  return backend->level;
}

bool register_backend(const std::string& name, const synaptic_math_vtable& vtable, void* user) {
  if (!valid_name(name) || built_in(name) || vtable.run == nullptr) return false;
  auto* entry = new Entry{Backend{name, vtable, user, false, {}, nullptr}, nullptr};
  entry->older = newest.load(std::memory_order_acquire);
  while (!newest.compare_exchange_weak(entry->older, entry, std::memory_order_release, std::memory_order_relaxed)) {
  }
  // Of two entries of one name, the older one is the backend; the newer stays unused.
  for (const Entry* e = entry->older; e != nullptr; e = e->older) {
    if (e->backend.name == name) return false;
  }
  return true;
}

std::string check(const synaptic_math_kernel& k) {
  if (k.shape > SYNAPTIC_MATH_SUM_ACCURATE_SQRT) return "the shape is not map, sum, accurate sum, or one of those then a square root";
  if (k.code == nullptr || k.code_size == 0) return "the description has no operation";
  if (k.n_inputs > 256 || k.n_scalars > 256) return "more than 256 inputs or scalars";
  if (k.n_inputs != 0 && k.inputs == nullptr) return "the inputs are missing";
  if (k.n_scalars != 0 && k.scalars == nullptr) return "the scalars are missing";
  if (k.shape == SYNAPTIC_MATH_MAP && (k.rows != 1 || k.cols != 1)) return "a map has one row and one column";
  for (std::size_t i = 0; i < k.n_inputs; ++i) {
    const synaptic_math_input& in = k.inputs[i];
    if (in.axis == SYNAPTIC_MATH_VECTOR) {
      if (in.data == nullptr && k.n != 0) return "input " + std::to_string(i) + " has no items";
    } else if (in.axis == SYNAPTIC_MATH_BY_ROW || in.axis == SYNAPTIC_MATH_BY_COL) {
      if (k.shape == SYNAPTIC_MATH_MAP) return "a map takes no matrix";
      const std::size_t count = in.axis == SYNAPTIC_MATH_BY_ROW ? k.rows : k.cols;
      if (in.rows == nullptr && count != 0) return "input " + std::to_string(i) + " has no rows";
      for (std::size_t r = 0; r < count; ++r) {
        if (in.rows[r] == nullptr && k.n != 0) return "row " + std::to_string(r) + " of input " + std::to_string(i) + " has no items";
      }
    } else {
      return "input " + std::to_string(i) + " follows no index";
    }
  }
  std::size_t depth = 0;
  for (std::size_t pc = 0; pc < k.code_size; ++pc) {
    const std::uint8_t op = k.code[pc];
    if (op == SYNAPTIC_MATH_INPUT || op == SYNAPTIC_MATH_SCALAR) {
      if (pc + 1 >= k.code_size) return "an operation lacks its index";
      const std::size_t at = k.code[++pc];
      if (at >= (op == SYNAPTIC_MATH_INPUT ? k.n_inputs : k.n_scalars)) {
        return std::string(op == SYNAPTIC_MATH_INPUT ? "input " : "scalar ") + std::to_string(at) + " is not there";
      }
      if (++depth > kMaxDepth) return "the description needs more than 64 places";
    } else if (op >= SYNAPTIC_MATH_ADD && op <= SYNAPTIC_MATH_DIV) {
      if (depth < 2) return "an operation takes two values where there are fewer";
      --depth;
    } else if (op == SYNAPTIC_MATH_NEG) {
      if (depth < 1) return "a negation takes a value where there is none";
    } else if (one_value(op)) {
      if (depth < 1) return "operation " + std::to_string(op) + " takes a value where there is none";
    } else {
      return "operation " + std::to_string(op) + " is not one of math.h";
    }
  }
  if (depth != 1) return "the description leaves " + std::to_string(depth) + " values, not one";
  return {};
}

namespace {

/// An accurate sum over the grid (math.h), tiled as math::accurate_grid is. When the
/// description ends with MUL, it is run without it, and the two values it leaves are the
/// product taken exactly; otherwise the item is its value times 1.0.
void run_accurate(const synaptic_math_kernel& k, Machine& machine, double* out) {
  const bool product = k.code[k.code_size - 1] == SYNAPTIC_MATH_MUL;
  const std::size_t size = product ? k.code_size - 1 : k.code_size;
  const bool root = rooted(k.shape);
  const std::size_t blocks = blocks_of(k.n);
  for (std::size_t r0 = 0; r0 < k.rows; r0 += kGridTile) {
    for (std::size_t c0 = 0; c0 < k.cols; c0 += kGridTile) {
      const std::size_t r1 = std::min(k.rows, r0 + kGridTile);
      const std::size_t c1 = std::min(k.cols, c0 + kGridTile);
      Pair total[kGridTile][kGridTile] = {};
      for (std::size_t b = 0; b < blocks; ++b) {
        const std::size_t b_end = std::min(k.n, (b + 1) * kBlock);
        AccurateLanes lanes[kGridTile][kGridTile] = {};
        for (std::size_t i0 = b * kBlock; i0 < b_end; i0 += kTile) {
          const std::size_t m = std::min(b_end, i0 + kTile) - i0;
          for (std::size_t r = r0; r < r1; ++r) {
            for (std::size_t c = c0; c < c1; ++c) {
              const Slot x = machine.run(r, c, i0, m, size);
              const Slot y = product ? machine.second() : Slot{nullptr, 1.0, true};
              const auto at = [i0](const Slot& v, std::size_t i) { return v.is_scalar ? v.scalar : v.items[i - i0]; };
              lanes[r - r0][c - c0].add(i0, i0 + m, [&](std::size_t i) { return Two{at(x, i), at(y, i)}; });
            }
          }
        }
        for (std::size_t r = r0; r < r1; ++r) {
          for (std::size_t c = c0; c < c1; ++c) total[r - r0][c - c0] = join(total[r - r0][c - c0], lanes[r - r0][c - c0].total());
        }
      }
      for (std::size_t r = r0; r < r1; ++r) {
        for (std::size_t c = c0; c < c1; ++c) {
          const double t = value_of(total[r - r0][c - c0]);
          out[r * k.cols + c] = root ? std::sqrt(t) : t;
        }
      }
    }
  }
}

}  // namespace

void run_described(const synaptic_math_kernel& k, double* out) {
  // One machine per call, sized for this description: its stack and tiles are this call's own.
  const std::size_t tile = std::max<std::size_t>(1, std::min(kTile, k.n));
  Machine machine(k, depth_of(k), tile);
  if (k.shape == SYNAPTIC_MATH_MAP) {
    for (std::size_t i0 = 0; i0 < k.n; i0 += kTile) {
      const std::size_t m = std::min(kTile, k.n - i0);
      const Slot result = machine.run(0, 0, i0, m);
      if (result.is_scalar) {
        each(out + i0, m, [&](std::size_t) { return result.scalar; });
      } else {
        each(out + i0, m, [&](std::size_t j) { return result.items[j]; });
      }
    }
    return;
  }
  if (accurate(k.shape)) {
    run_accurate(k, machine, out);
    return;
  }
  // A sum over the grid, tiled as math::grid is: the description is run over one tile of
  // items for each result of a tile of results, and each result keeps its own lanes.
  const bool root = k.shape == SYNAPTIC_MATH_SUM_SQRT;
  const std::size_t blocks = blocks_of(k.n);
  for (std::size_t r0 = 0; r0 < k.rows; r0 += kGridTile) {
    for (std::size_t c0 = 0; c0 < k.cols; c0 += kGridTile) {
      const std::size_t r1 = std::min(k.rows, r0 + kGridTile);
      const std::size_t c1 = std::min(k.cols, c0 + kGridTile);
      double total[kGridTile][kGridTile] = {};
      for (std::size_t b = 0; b < blocks; ++b) {
        const std::size_t b_end = std::min(k.n, (b + 1) * kBlock);
        Lanes lanes[kGridTile][kGridTile];
        for (std::size_t i0 = b * kBlock; i0 < b_end; i0 += kTile) {
          const std::size_t m = std::min(b_end, i0 + kTile) - i0;
          for (std::size_t r = r0; r < r1; ++r) {
            for (std::size_t c = c0; c < c1; ++c) {
              const Slot result = machine.run(r, c, i0, m);
              if (result.is_scalar) {
                const double x = result.scalar;
                lanes[r - r0][c - c0].add(i0, i0 + m, [&](std::size_t) { return x; });
              } else {
                const double* items = result.items - i0;
                lanes[r - r0][c - c0].add(i0, i0 + m, [&](std::size_t i) { return items[i]; });
              }
            }
          }
        }
        for (std::size_t r = r0; r < r1; ++r) {
          for (std::size_t c = c0; c < c1; ++c) total[r - r0][c - c0] += lanes[r - r0][c - c0].total();
        }
      }
      for (std::size_t r = r0; r < r1; ++r) {
        for (std::size_t c = c0; c < c1; ++c) {
          const double t = total[r - r0][c - c0];
          out[r * k.cols + c] = root ? std::sqrt(t) : t;
        }
      }
    }
  }
}

namespace {
void short_as_built(const std::int16_t* u, std::size_t n, const std::int16_t* const* rows, std::size_t count, std::int32_t* out) noexcept {
  for (std::size_t r = 0; r < count; ++r) {
    std::int32_t total = 0;
    for (std::size_t i = 0; i < n; ++i) total += std::int32_t{rows[r][i]} * u[i];
    out[r] = total;
  }
}
#if defined(SYNAPTIC_ALWAYS_INLINE) && defined(__x86_64__)
typedef short ShortItems __attribute__((vector_size(32), aligned(2), may_alias));
typedef int ShortSums __attribute__((vector_size(32)));
__attribute__((target("avx2"))) void short_avx2(const std::int16_t* u, std::size_t n, const std::int16_t* const* rows, std::size_t count,
                                                std::int32_t* out) noexcept {
  for (std::size_t r = 0; r < count; ++r) {
    ShortSums l = {};
    for (std::size_t i = 0; i < n; i += kShortStep) {
      l += (ShortSums)__builtin_ia32_pmaddwd256(*reinterpret_cast<const ShortItems*>(rows[r] + i), *reinterpret_cast<const ShortItems*>(u + i));
    }
    out[r] = ((l[0] + l[1]) + (l[2] + l[3])) + ((l[4] + l[5]) + (l[6] + l[7]));
  }
}
#endif
}  // namespace

ShortForms short_forms() noexcept {
  ShortForms forms{{short_as_built, nullptr}, 1};
#if defined(SYNAPTIC_ALWAYS_INLINE) && defined(__x86_64__)
  __builtin_cpu_init();
  if (__builtin_cpu_supports("avx2")) forms.form[forms.count++] = short_avx2;
#endif
  return forms;
}

void dot_short(const std::int16_t* u, std::size_t n, const std::int16_t* const* rows, std::size_t count, std::int32_t* out) noexcept {
  static std::atomic<ShortFn> chosen{nullptr};
  ShortFn run = chosen.load(std::memory_order_relaxed);
  if (run == nullptr) {
    const ShortForms forms = short_forms();
    run = forms.form[forms.count - 1];
    chosen.store(run, std::memory_order_relaxed);
  }
  run(u, n, rows, count, out);
}

RowForms row_forms() noexcept {
  RowForms forms{{rows_as_built, nullptr, nullptr}, 1};
#if defined(SYNAPTIC_ALWAYS_INLINE) && defined(__x86_64__)
  __builtin_cpu_init();
  if (__builtin_cpu_supports("avx2")) forms.form[forms.count++] = rows_avx2;
  if (__builtin_cpu_supports("avx512f")) forms.form[forms.count++] = rows_avx512;
#endif
  return forms;
}

void dot_rows(const double* u, std::size_t n, const double* const* rows, std::size_t count, double* out) noexcept {
  // Chosen once: threads that ask at the same time choose the same.
  static std::atomic<RowsFn> chosen{nullptr};
  RowsFn run = chosen.load(std::memory_order_relaxed);
  if (run == nullptr) {
    const RowForms forms = row_forms();
    run = forms.form[forms.count - 1];
    chosen.store(run, std::memory_order_relaxed);
  }
  run(u, n, rows, count, out);
}

ColumnForms column_forms() noexcept {
  ColumnForms forms{{columns_as_built, nullptr, nullptr}, {next_as_built, nullptr, nullptr}, {off_as_built, nullptr, nullptr}, 1};
#if defined(SYNAPTIC_ALWAYS_INLINE) && defined(__x86_64__)
  __builtin_cpu_init();
  if (__builtin_cpu_supports("avx2")) {
    forms.dots[forms.count] = columns_avx2;
    forms.off[forms.count] = off_avx2;
    forms.next[forms.count++] = next_avx2;
  }
  if (__builtin_cpu_supports("avx512f")) {
    forms.dots[forms.count] = columns_avx512;
    forms.off[forms.count] = off_avx512;
    forms.next[forms.count++] = next_avx512;
  }
#endif
  return forms;
}

void dot_columns(const double* u, const double* columns, std::size_t n, std::size_t count, double* out) noexcept {
  static std::atomic<void (*)(const double*, const double*, std::size_t, std::size_t, double*) noexcept> chosen{nullptr};
  auto run = chosen.load(std::memory_order_relaxed);
  if (run == nullptr) {
    const ColumnForms forms = column_forms();
    run = forms.dots[forms.count - 1];
    chosen.store(run, std::memory_order_relaxed);
  }
  run(u, columns, n, count, out);
}

std::size_t next_left(double* left, const double* row, const double* limits, std::size_t count) noexcept {
  static std::atomic<std::size_t (*)(double*, const double*, const double*, std::size_t) noexcept> chosen{nullptr};
  auto run = chosen.load(std::memory_order_relaxed);
  if (run == nullptr) {
    const ColumnForms forms = column_forms();
    run = forms.next[forms.count - 1];
    chosen.store(run, std::memory_order_relaxed);
  }
  return run(left, row, limits, count);
}

void take_off(double* row, const double* const* rows, const double* l, std::size_t many, std::size_t count) noexcept {
  static std::atomic<void (*)(double*, const double* const*, const double*, std::size_t, std::size_t) noexcept> chosen{nullptr};
  auto run = chosen.load(std::memory_order_relaxed);
  if (run == nullptr) {
    const ColumnForms forms = column_forms();
    run = forms.off[forms.count - 1];
    chosen.store(run, std::memory_order_relaxed);
  }
  run(row, rows, l, many, count);
}

bool offer(const Backend* backend, const synaptic_math_kernel& k, double* out) {
  if (backend == nullptr) return false;
  if (backend->described) {
    run_described(k, out);
    return true;
  }
  const bool ran = backend->vtable.run(backend->user, &k, out) != 0;
  if (backend->counts != nullptr) (ran ? backend->counts->ran : backend->counts->handed_back).fetch_add(1, std::memory_order_relaxed);
  return ran;
}

namespace {

/// The host's choices, the newest first. A choice is added by compare-exchange and never
/// freed: a program may be reading the one before, and a host chooses a few times at most.
struct Choice {
  std::string name;
  const Choice* older = nullptr;
};
std::atomic<const Choice*> newest_choice{nullptr};

}  // namespace

bool choose_backend(const std::string& name) {
  if (!name.empty()) {
    bool known = built_in(name);
    for (const Entry* e = newest.load(std::memory_order_acquire); e != nullptr && !known; e = e->older) {
      known = e->backend.name == name;
    }
    if (!known) return false;
  }
  auto* choice = new Choice{name, newest_choice.load(std::memory_order_acquire)};
  while (!newest_choice.compare_exchange_weak(choice->older, choice, std::memory_order_release, std::memory_order_relaxed)) {
  }
  return true;
}

std::string chosen_backend() {
  if (const Choice* choice = newest_choice.load(std::memory_order_acquire); choice != nullptr && !choice->name.empty()) {
    return choice->name;
  }
  const char* from_environment = std::getenv("SYNAPTIC_MATH");
  return from_environment == nullptr ? std::string() : std::string(from_environment);
}

bool register_device(const std::string& kind, const synaptic_math_device& device, void* user) {
  if ((kind != "gpu" && kind != "qpu") || device.available == nullptr || device.run == nullptr) return false;
  auto* d = new HostDevice{device, user};
  HostDevice* expected = nullptr;
  if ((kind == "gpu" ? host_gpu : host_qpu).compare_exchange_strong(expected, d, std::memory_order_acq_rel)) return true;
  delete d;
  return false;
}

bool use_vulkan(bool use) {
  vulkan_allowed.store(use, std::memory_order_release);
  return vulkan_ready();
}


}  // namespace synaptic::math

extern "C" int synaptic_register_math(const char* name, const synaptic_math_vtable* vtable, void* user) {
  if (name == nullptr || vtable == nullptr) return 0;
  return synaptic::math::register_backend(name, *vtable, user) ? 1 : 0;
}

extern "C" int synaptic_register_math_device(const char* kind, const synaptic_math_device* device, void* user) {
  if (kind == nullptr || device == nullptr) return 0;
  return synaptic::math::register_device(kind, *device, user) ? 1 : 0;
}

extern "C" int synaptic_math_choose(const char* name) {
  return synaptic::math::choose_backend(name == nullptr ? std::string() : std::string(name)) ? 1 : 0;
}

extern "C" int synaptic_math_use_vulkan(int use) { return synaptic::math::use_vulkan(use != 0) ? 1 : 0; }

extern "C" int synaptic_math_cpu(const synaptic_math_kernel* kernel, double* out) {
  if (kernel == nullptr || !synaptic::math::check(*kernel).empty()) return 0;
  if (out == nullptr && (kernel->shape == SYNAPTIC_MATH_MAP ? kernel->n : kernel->rows * kernel->cols) != 0) return 0;
  synaptic::math::run_described(*kernel, out);
  return 1;
}
