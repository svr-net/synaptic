// Fused math kernels (synaptic/math.h, synaptic/math.hpp): the order of a sum, the CPU's two
// ways of running a kernel, the checks of a description, the registry of backends, the
// language's vector arithmetic, dot, norm, matvec, dots and distances on top of them, and the
// chains `gpu` and `qpu`: each level, the fallback from one to the next, and their digits.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "synaptic/common.hpp"
#include "synaptic/engine.hpp"
#include "synaptic/geometry.hpp"
#include "synaptic/math.hpp"
#include "synaptic/quantum.hpp"
#include "math_levels.hpp"
#include "test_framework.hpp"

using namespace synaptic;

namespace {

/// Numbers that make every order of a sum give different digits.
std::vector<double> numbers(std::size_t n, std::uint64_t seed) {
  std::vector<double> out(n);
  Rng rng(seed);
  for (double& x : out) x = (rng.uniform() - 0.5) * std::pow(10.0, static_cast<double>(rng.below(12)) - 6.0);
  return out;
}

bool same_bits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

/// The sum of math.h written out as the header says it, one item at a time.
double sum_as_written(const std::vector<double>& x) {
  double total = 0.0;
  for (std::size_t block = 0; block * SYNAPTIC_MATH_BLOCK < x.size(); ++block) {
    double lane[8] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    const std::size_t begin = block * SYNAPTIC_MATH_BLOCK;
    const std::size_t end = std::min(x.size(), begin + SYNAPTIC_MATH_BLOCK);
    for (std::size_t i = begin; i < end; ++i) lane[i % 8] += x[i];
    total += ((lane[0] + lane[1]) + (lane[2] + lane[3])) + ((lane[4] + lane[5]) + (lane[6] + lane[7]));
  }
  return total;
}

/// Runs ranges of the work in the reverse order: what a pool of threads may do.
struct Backwards {
  template <class Body>
  void operator()(std::size_t count, Body&& body) const {
    for (std::size_t at = count; at > 0; --at) body(at - 1, at);
  }
};

struct Sink {
  SpinWord word;
  std::vector<std::string> lines;
};

struct Run {
  bool ok = false;
  std::vector<std::string> lines;
  std::vector<Diagnostic> diagnostics;
  std::string last() const { return lines.empty() ? std::string("<nothing printed>") : lines.back(); }
  std::string errors() const {
    std::string out;
    for (const Diagnostic& d : diagnostics) out += d.code + " line " + std::to_string(d.span.line) + ": " + d.message + "\n";
    return out;
  }
};

Run run(const std::string& source) {
  Sink sink;
  Run out;
  {
    EngineOptions options;
    options.out = [&sink](std::string_view line) {
      const SpinHold hold(sink.word);
      sink.lines.emplace_back(line);
    };
    Engine engine(std::move(options));
    out.ok = engine.run(source, out.diagnostics);
  }
  out.lines = sink.lines;
  return out;
}

Run run_ok(const std::string& source) {
  Run out = run(source);
  CHECK_MSG(out.ok, "the program failed:\n" << out.errors());
  return out;
}

void expect_error(const std::string& source, const std::string& code, int line, const std::string& part) {
  const Run out = run(source);
  CHECK_MSG(!out.ok, "expected an error, the program printed its lines");
  bool found = false;
  for (const Diagnostic& d : out.diagnostics) {
    found = found || (d.code == code && d.span.line == line && d.message.find(part) != std::string::npos);
  }
  CHECK_MSG(found, "expected " << code << " on line " << line << " containing \"" << part << "\", found:\n" << out.errors());
}

/// A backend for the tests, registered through the C ABI: it counts what it is offered, runs
/// a map itself (each item negated, so that the test sees who ran it) and hands sums back.
struct Counted {
  std::atomic<int> offered{0};
  std::atomic<int> ran{0};
};
Counted counted;

int counted_run(void* user, const synaptic_math_kernel* k, double* out) {
  auto* c = static_cast<Counted*>(user);
  c->offered.fetch_add(1);
  if (k->shape != SYNAPTIC_MATH_MAP) return 0;
  if (synaptic_math_cpu(k, out) != 1) return 0;
  for (std::size_t i = 0; i < k->n; ++i) out[i] = -out[i];
  c->ran.fetch_add(1);
  return 1;
}

void register_counted() {
  static const bool done = [] {
    const synaptic_math_vtable vtable{&counted_run};
    return synaptic_register_math("counted_for_tests", &vtable, &counted) == 1;
  }();
  CHECK(done);
}

}  // namespace

// --- the order of a sum -----------------------------------------------------------------------

TEST(math, a_sum_takes_its_items_in_lanes_then_in_blocks) {
  for (const std::size_t n : {0u, 1u, 3u, 8u, 9u, 4095u, 4096u, 4097u, 20000u, 70001u}) {
    const std::vector<double> x = numbers(n, 7 + n);
    const double written = sum_as_written(x);
    const double one = math::sum(n, [&](std::size_t i) { return x[i]; }, math::OneThread{});
    const double backwards = math::sum(n, [&](std::size_t i) { return x[i]; }, Backwards{});
    CHECK_MSG(same_bits(one, written), "n = " << n << ": " << one << " against " << written);
    CHECK_MSG(same_bits(backwards, written), "n = " << n << ", ranges run backwards: " << backwards << " against " << written);
  }
}

TEST(math, the_dot_of_the_geometry_keeps_the_same_order) {
  const std::vector<double> a = numbers(1000, 3);
  const std::vector<double> b = numbers(1000, 4);
  std::vector<double> products(a.size());
  for (std::size_t i = 0; i < a.size(); ++i) products[i] = a[i] * b[i];
  CHECK(same_bits(kernels::dot(a.data(), b.data(), a.size()), sum_as_written(products)));
}

// --- the description and the compiled loops give the same digits ----------------------------

TEST(math, a_described_map_gives_the_digits_of_the_compiled_loop) {
  for (const std::size_t n : {0u, 1u, 5u, 256u, 257u, 4096u, 70000u}) {
    const std::vector<double> a = numbers(n, 11);
    const std::vector<double> b = numbers(n, 12);
    const double s[] = {2.5, -0.75};
    // (a + s0 * b) / s1 - -a
    const std::uint8_t code[] = {SYNAPTIC_MATH_INPUT,  0, SYNAPTIC_MATH_SCALAR, 0, SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_MUL,
                                 SYNAPTIC_MATH_ADD,    SYNAPTIC_MATH_SCALAR, 1, SYNAPTIC_MATH_DIV,   SYNAPTIC_MATH_INPUT, 0,
                                 SYNAPTIC_MATH_NEG,    SYNAPTIC_MATH_SUB};
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, a.data(), nullptr}, {SYNAPTIC_MATH_VECTOR, b.data(), nullptr}};
    const synaptic_math_kernel k{SYNAPTIC_MATH_MAP, code, sizeof code, in, 2, s, 2, n, 1, 1};
    CHECK_EQ(math::check(k), std::string());
    std::vector<double> described(n, 0.0);
    math::run_described(k, described.data());
    std::vector<double> compiled(n, 0.0);
    math::map(n, compiled.data(), [&](std::size_t i) { return ((a[i] + s[0] * b[i]) / s[1]) - (-a[i]); }, Backwards{});
    bool same = true;
    for (std::size_t i = 0; i < n; ++i) same = same && same_bits(described[i], compiled[i]);
    CHECK_MSG(same, "n = " << n);
  }
}

TEST(math, products_in_short_are_the_same_on_each_processor) {
  Rng rng(5);
  for (const std::size_t n : {std::size_t{16}, std::size_t{32}, std::size_t{384}}) {
    std::vector<std::vector<std::int16_t>> points;
    for (std::size_t p = 0; p < 9; ++p) {
      std::vector<std::int16_t> x(n, 0);
      if (p == 0) {
        x[3] = math::kShort;  // all of its length in one coordinate
      } else {
        for (auto& c : x) c = static_cast<std::int16_t>((rng.uniform() * 2.0 - 1.0) * math::kShort / std::sqrt(static_cast<double>(n)));
      }
      points.push_back(x);
    }
    std::vector<const std::int16_t*> rows;
    for (const auto& x : points) rows.push_back(x.data());
    std::vector<std::int32_t> want;
    for (const auto& x : points) {
      std::int32_t total = 0;
      for (std::size_t i = 0; i < n; ++i) total += std::int32_t{x[i]} * points[0][i];
      want.push_back(total);
    }
    CHECK_EQ(want[0], math::kShort * math::kShort);
    std::vector<std::int32_t> out(rows.size());
    math::dot_short(points[0].data(), n, rows.data(), rows.size(), out.data());
    CHECK(out == want);
    const math::ShortForms forms = math::short_forms();
    for (std::size_t f = 0; f < forms.count; ++f) {
      std::fill(out.begin(), out.end(), 0);
      forms.form[f](points[0].data(), n, rows.data(), rows.size(), out.data());
      CHECK(out == want);
    }
  }
}

TEST(math, dot_rows_gives_the_digits_of_the_described_dot_products) {
  // The dot products of rows with u as a search computes them (lanes in registers, the rows
  // asked into the cache ahead): the digits of the SUM kernel's description, for lengths
  // that are not a multiple of the lanes and that cross blocks.
  for (const std::size_t n : {std::size_t{1}, std::size_t{7}, std::size_t{8}, std::size_t{9}, std::size_t{31},
                              std::size_t{32}, std::size_t{33}, std::size_t{4095}, std::size_t{4096}, std::size_t{4097},
                              std::size_t{9001}}) {
    const std::size_t rows = 11;
    std::vector<std::vector<double>> m;
    std::vector<const double*> pm;
    for (std::size_t r = 0; r < rows; ++r) m.push_back(numbers(n, 300 + r));
    for (const auto& row : m) pm.push_back(row.data());
    const std::vector<double> u = numbers(n, 299);
    const std::uint8_t code[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_MUL};
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_BY_ROW, nullptr, pm.data()}, {SYNAPTIC_MATH_VECTOR, u.data(), nullptr}};
    const synaptic_math_kernel k{SYNAPTIC_MATH_SUM, code, sizeof code, in, 2, nullptr, 0, n, rows, 1};
    std::vector<double> described(rows, 0.0);
    math::run_described(k, described.data());
    std::vector<double> fast(rows, 0.0);
    math::dot_rows(u.data(), n, pm.data(), rows, fast.data());
    bool same = true;
    for (std::size_t r = 0; r < rows; ++r) same = same && same_bits(described[r], fast[r]);
    CHECK_MSG(same, "n = " << n);
    // Each width of registers the processor has gives them, the one dot_rows takes among them.
    const math::RowForms forms = math::row_forms();
    CHECK(forms.count >= 1);
    for (std::size_t f = 0; f < forms.count; ++f) {
      std::fill(fast.begin(), fast.end(), 0.0);
      forms.form[f](u.data(), n, pm.data(), rows, fast.data());
      same = true;
      for (std::size_t r = 0; r < rows; ++r) same = same && same_bits(described[r], fast[r]);
      CHECK_MSG(same, "n = " << n << ", form " << f);
    }
  }
}

TEST(math, many_rows_taken_off_at_once_give_the_digits_of_one_after_the_other) {
  for (const std::size_t count : {0, 1, 7, 8, 31, 32, 33, 64, 201}) {
    for (const std::size_t many : {0, 1, 5, 32}) {
      std::vector<std::vector<double>> rows;
      std::vector<const double*> at;
      for (std::size_t p = 0; p < many; ++p) rows.push_back(numbers(count, 500 + p));
      for (const auto& row : rows) at.push_back(row.data());
      const std::vector<double> l = numbers(many, 499);
      const std::vector<double> row = numbers(count, 498);
      std::vector<double> want = row;
      for (std::size_t p = 0; p < many; ++p) {
        for (std::size_t j = 0; j < count; ++j) want[j] -= l[p] * rows[p][j];
      }
      const auto same = [&](const std::vector<double>& got) {
        bool all = true;
        for (std::size_t j = 0; j < count; ++j) all = all && same_bits(want[j], got[j]);
        return all;
      };
      const math::ColumnForms forms = math::column_forms();
      for (std::size_t f = 0; f < forms.count; ++f) {
        std::vector<double> got = row;
        forms.off[f](got.data(), at.data(), l.data(), many, count);
        CHECK_MSG(same(got), many << " rows of " << count << ", form " << f);
      }
      std::vector<double> got = row;
      math::take_off(got.data(), at.data(), l.data(), many, count);
      CHECK_MSG(same(got), many << " rows of " << count);
    }
  }
}

TEST(math, a_described_grid_gives_the_digits_of_the_tiled_loop) {
  // distances from each row of m to q: rows and columns not a multiple of a tile, items
  // across blocks.
  const std::size_t rows = 7;
  const std::size_t n = 5000;
  std::vector<std::vector<double>> m;
  std::vector<const double*> pm;
  for (std::size_t r = 0; r < rows; ++r) m.push_back(numbers(n, 100 + r));
  for (const auto& row : m) pm.push_back(row.data());
  const std::vector<double> q = numbers(n, 99);
  const std::uint8_t code[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_SUB, SYNAPTIC_MATH_INPUT, 0,
                               SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_SUB,   SYNAPTIC_MATH_MUL};
  const synaptic_math_input in[] = {{SYNAPTIC_MATH_BY_ROW, nullptr, pm.data()}, {SYNAPTIC_MATH_VECTOR, q.data(), nullptr}};
  const synaptic_math_kernel k{SYNAPTIC_MATH_SUM_SQRT, code, sizeof code, in, 2, nullptr, 0, n, rows, 1};
  CHECK_EQ(math::check(k), std::string());
  std::vector<double> described(rows, 0.0);
  math::run_described(k, described.data());
  std::vector<double> tiled(rows, 0.0);
  const auto square = [&](std::size_t r, std::size_t, std::size_t i) { return (pm[r][i] - q[i]) * (pm[r][i] - q[i]); };
  const auto root = [](double t) { return std::sqrt(t); };
  math::grid(rows, 1, n, tiled.data(), square, root, Backwards{});
  // Two columns of the same distances, by the loop of tiles of rows and columns (items
  // enough for the split): each column the digits of one.
  std::vector<double> two(rows * 2, 0.0);
  math::grid(rows, 2, n, two.data(), square, root, Backwards{});
  for (std::size_t r = 0; r < rows; ++r) {
    CHECK_MSG(same_bits(two[r * 2], tiled[r]) && same_bits(two[r * 2 + 1], tiled[r]), "row " << r << ", two columns");
  }
  for (std::size_t r = 0; r < rows; ++r) {
    std::vector<double> squares(n);
    for (std::size_t i = 0; i < n; ++i) squares[i] = (m[r][i] - q[i]) * (m[r][i] - q[i]);
    const double written = std::sqrt(sum_as_written(squares));
    CHECK_MSG(same_bits(described[r], written), "row " << r << ", described");
    CHECK_MSG(same_bits(tiled[r], written), "row " << r << ", tiled");
  }
}

TEST(math, the_cpu_refuses_a_description_that_is_not_well_formed) {
  const double x[] = {1.0, 2.0};
  const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, x, nullptr}};
  const auto refused = [&](std::vector<std::uint8_t> code, std::uint32_t shape, std::size_t rows, const std::string& part) {
    const synaptic_math_kernel k{shape, code.data(), code.size(), in, 1, nullptr, 0, 2, rows, 1};
    const std::string why = math::check(k);
    CHECK_MSG(why.find(part) != std::string::npos, "expected \"" << part << "\", found \"" << why << "\"");
    double out[4] = {};
    CHECK_EQ(synaptic_math_cpu(&k, out), 0);
  };
  refused({SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_ADD}, SYNAPTIC_MATH_MAP, 1, "fewer");
  refused({SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 0}, SYNAPTIC_MATH_MAP, 1, "leaves 2 values");
  refused({SYNAPTIC_MATH_INPUT, 1}, SYNAPTIC_MATH_MAP, 1, "input 1 is not there");
  refused({SYNAPTIC_MATH_SCALAR, 0}, SYNAPTIC_MATH_MAP, 1, "scalar 0 is not there");
  refused({SYNAPTIC_MATH_INPUT, 0, 42}, SYNAPTIC_MATH_MAP, 1, "operation 42");
  refused({SYNAPTIC_MATH_INPUT}, SYNAPTIC_MATH_MAP, 1, "lacks its index");
  refused({SYNAPTIC_MATH_INPUT, 0}, 9, 1, "shape");
  refused({SYNAPTIC_MATH_INPUT, 0}, SYNAPTIC_MATH_MAP, 2, "one row");
  std::vector<std::uint8_t> deep;
  for (int i = 0; i < 65; ++i) deep.insert(deep.end(), {SYNAPTIC_MATH_INPUT, 0});
  for (int i = 0; i < 64; ++i) deep.push_back(SYNAPTIC_MATH_ADD);
  refused(deep, SYNAPTIC_MATH_MAP, 1, "64 places");
}

// --- backends --------------------------------------------------------------------------------

TEST(math, a_backend_needs_a_free_name) {
  const synaptic_math_vtable vtable{&counted_run};
  const synaptic_math_vtable none{nullptr};
  CHECK_EQ(synaptic_register_math("cpu", &vtable, nullptr), 0);
  CHECK_EQ(synaptic_register_math("shared", &vtable, nullptr), 0);
  CHECK_EQ(synaptic_register_math("gpu", &vtable, nullptr), 0);  // the chains are the engine's
  CHECK_EQ(synaptic_register_math("qpu", &vtable, nullptr), 0);
  CHECK_EQ(synaptic_register_math("", &vtable, nullptr), 0);
  CHECK_EQ(synaptic_register_math("2fast", &vtable, nullptr), 0);
  CHECK_EQ(synaptic_register_math("has space", &vtable, nullptr), 0);
  CHECK_EQ(synaptic_register_math("no_run", &none, nullptr), 0);
  CHECK_EQ(synaptic_register_math(nullptr, &vtable, nullptr), 0);
  CHECK_EQ(synaptic_register_math("twice_for_tests", &vtable, nullptr), 1);
  CHECK_EQ(synaptic_register_math("twice_for_tests", &vtable, nullptr), 0);
  bool known = true;
  CHECK(math::find_backend("not_registered", &known) == nullptr);
  CHECK(!known);
  CHECK(math::find_backend("cpu", &known) == nullptr);
  CHECK(known);
  CHECK(math::find_backend("shared", &known) != nullptr);
  CHECK(math::find_backend("gpu", &known) != nullptr);
  CHECK(known);
  CHECK(math::find_backend("qpu", &known) != nullptr);
  CHECK(known);
}

TEST(math, a_program_offers_every_kernel_to_the_backend_it_names) {
  register_counted();
  const int offered = counted.offered.load();
  const int ran = counted.ran.load();
  // The map is run by the backend (it negates each item, so its hand shows); the dot is
  // handed back and run on the CPU.
  const Run out = run_ok("math { backend: counted_for_tests }\n"
                         "let a = [1.0, 2.0, 3.0];\n"
                         "let b = [4.0, 5.0, 6.0];\n"
                         "print(a + b * 2.0);\n"
                         "print(dot(a, b));\n");
  CHECK_EQ(out.lines.size(), 2u);
  if (out.lines.size() == 2) {
    CHECK_EQ(out.lines[0], std::string("[-9, -12, -15]"));
    CHECK_EQ(out.lines[1], std::string("32"));
  }
  CHECK_EQ(counted.offered.load() - offered, 2);
  CHECK_EQ(counted.ran.load() - ran, 1);
}

TEST(math, the_shared_backend_runs_the_description) {
  const Run out = run_ok("math { backend: shared }\n"
                         "def a(x: Float) -> Vec { return [x, x] * 3.0 - [x, 0.0]; }\n"
                         "let m = [[1.0, 2.0], [3.0, 4.0]];\n"
                         "print(matvec(m, [1.0, 1.0]), dots(m, m), a(1.0));\n");
  CHECK_EQ(out.last(), std::string("[3, 7] [[5, 11], [11, 25]] [2, 3]"));
}

TEST(math, a_backend_that_is_not_registered_is_a_run_time_error) {
  expect_error("print(1);\nmath { backend: nowhere }\n", "E0900", 2, "no math backend named `nowhere` is registered");
}

TEST(math, the_math_settings_are_checked) {
  expect_error("math { backend: \"cpu\" }\n", "E0306", 1, "needs a name");
  expect_error("math { lanes: 4 }\n", "E0306", 1, "is not a setting of `math`");
}

// --- the language -------------------------------------------------------------------------------

TEST(math, arithmetic_on_vectors_is_one_kernel) {
  const Run out = run_ok("let a = [1.0, 2.0, 3.0];\n"
                         "let b = [4.0, 5.0, 6.0];\n"
                         "let k = 2;\n"
                         "print(a + b * 2.0 - -a / 2.0, k * a, (a - b) * 0.5);\n"
                         "var v = a;\n"
                         "v += b;\n"
                         "v /= 2.0;\n"
                         "print(v);\n");
  CHECK_EQ(out.lines.size(), 2u);
  if (out.lines.size() != 2) return;
  CHECK_EQ(out.lines[0], std::string("[9.5, 13, 16.5] [2, 4, 6] [-1.5, -1.5, -1.5]"));
  CHECK_EQ(out.lines[1], std::string("[2.5, 3.5, 4.5]"));
}

TEST(math, a_vector_divided_by_a_number_divides_each_item) {
  // Each item divided (not multiplied by 1 / s, which can differ in the last digit).
  const Run out = run_ok("let x = [0.1, 0.7, 1.0, 3.0, 1e300];\n"
                         "let s = 3.0;\n"
                         "let y = x / s;\n"
                         "var same = true;\n"
                         "for i in 0 .. 5 { same = same && y[i] == x[i] / s; }\n"
                         "var w = x;\n"
                         "w /= s;\n"
                         "for i in 0 .. 5 { same = same && w[i] == x[i] / s; }\n"
                         "print(same);\n");
  CHECK_EQ(out.last(), std::string("true"));
}

TEST(math, a_size_error_is_reported_at_its_own_operation) {
  expect_error("let a = [1.0, 2.0];\nlet b = [1.0];\nprint(a * 2.0 +\n  (b - a));\n", "E0900", 4, "the two vectors have different sizes");
  expect_error("let a = [1.0, 2.0];\nprint(dot(a,\n  [1.0]));\n", "E0900", 2, "the two vectors have different sizes");
  expect_error("let m = [[1.0, 2.0], [3.0]];\nprint(matvec(m, [1.0, 1.0]));\n", "E0900", 2,
               "row 1 of the matrix has 1 items, the vector 2");
  expect_error("let m = [[1.0, 2.0]];\nprint(distances(m, [1.0]));\n", "E0900", 2, "row 0 of the matrix has 2 items, the point 1");
  expect_error("print(dots([[1.0, 2.0]], [[1.0]]));\n", "E0900", 1, "row 0 of the second matrix has 1 items, not 2");
}

TEST(math, matvec_dots_and_distances) {
  const Run out = run_ok("let m = [[1.0, 2.0], [3.0, 4.0], [5.0, 6.0]];\n"
                         "print(matvec(m, [1.0, -1.0]));\n"
                         "print(dots(m, [[1.0, 0.0], [0.0, 1.0]]));\n"
                         "print(distances(m, [1.0, 2.0]) == [0.0, sqrt(8.0), sqrt(32.0)]);\n"
                         "print(matvec([], [1.0]), dots([], m), dots(m, []));\n"
                         "print(norm([3.0, 4.0] * 2.0), dot([1.0, 2.0] + [1.0, 1.0], [2.0, 2.0]));\n");
  CHECK_EQ(out.lines.size(), 5u);
  if (out.lines.size() != 5) return;
  CHECK_EQ(out.lines[0], std::string("[-1, -1, -1]"));
  CHECK_EQ(out.lines[1], std::string("[[1, 2], [3, 4], [5, 6]]"));
  CHECK_EQ(out.lines[2], std::string("true"));
  CHECK_EQ(out.lines[3], std::string("[] [] [[], [], []]"));
  CHECK_EQ(out.lines[4], std::string("10 10"));
}

TEST(math, dot_and_norm_sum_in_the_order_of_the_kernels) {
  const std::vector<double> a = numbers(37, 5);
  const std::vector<double> b = numbers(37, 6);
  std::string va = "[";
  std::string vb = "[";
  for (std::size_t i = 0; i < a.size(); ++i) {
    va += (i == 0 ? "" : ", ") + float_text(a[i], 17);
    vb += (i == 0 ? "" : ", ") + float_text(b[i], 17);
  }
  va += "]";
  vb += "]";
  const Run out = run_ok("let a = " + va + ";\nlet b = " + vb + ";\nprint(str(dot(a, b), 17), str(norm(a), 17));\n");
  std::vector<double> products(a.size());
  std::vector<double> squares(a.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    products[i] = a[i] * b[i];
    squares[i] = a[i] * a[i];
  }
  CHECK_EQ(out.last(), float_text(sum_as_written(products), 17) + " " + float_text(std::sqrt(sum_as_written(squares)), 17));
}

// --- the chains `gpu` and `qpu` (math.h) ------------------------------------------------------

namespace {

/// A device of the host for the tests, put at the head of a chain through the C ABI: it is
/// available while `up` is 1, runs every kernel on the CPU (the CPU's digits) and counts it.
struct TestDevice {
  std::atomic<int> up{0};
  std::atomic<int> ran{0};
};
TestDevice test_gpu;
TestDevice test_qpu;

int test_device_available(void* user) { return static_cast<TestDevice*>(user)->up.load(); }

int test_device_run(void* user, const synaptic_math_kernel* k, double* out) {
  if (synaptic_math_cpu(k, out) != 1) return 0;
  static_cast<TestDevice*>(user)->ran.fetch_add(1);
  return 1;
}

void register_test_devices() {
  static const bool done = [] {
    const synaptic_math_device device{&test_device_available, &test_device_run};
    return synaptic_register_math_device("gpu", &device, &test_gpu) == 1 &&
           synaptic_register_math_device("qpu", &device, &test_qpu) == 1;
  }();
  CHECK(done);
}

/// The chains as the tests leave them: no device of the host, Vulkan allowed again.
struct ChainsAsBefore {
  ~ChainsAsBefore() {
    test_gpu.up.store(0);
    test_qpu.up.store(0);
    (void)synaptic_math_use_vulkan(1);
  }
};

std::string level(const char* name) {
  bool known = false;
  return math::level_of(math::find_backend(name, &known));
}

bool starts_with(const std::string& text, const std::string& head) { return text.rfind(head, 0) == 0; }

/// Runs a program and gives its lines and the engine's report (`synaptic run --verbose`).
std::pair<std::vector<std::string>, std::string> run_reported(const std::string& source) {
  Sink sink;
  std::string report;
  {
    EngineOptions options;
    options.out = [&sink](std::string_view line) {
      const SpinHold hold(sink.word);
      sink.lines.emplace_back(line);
    };
    Engine engine(std::move(options));
    std::vector<Diagnostic> diagnostics;
    const bool ok = engine.run(source, diagnostics);
    CHECK_MSG(ok, "the program failed");
    report = engine.math_report();
  }
  return {sink.lines, report};
}

/// The kernels every level is compared on: maps, sums across blocks, grids of rows and of
/// columns, a division, numbers below the normal range and infinities.
struct Kernels {
  std::vector<std::vector<double>> vectors;
  std::vector<std::vector<const double*>> rows;
  std::vector<std::vector<synaptic_math_input>> inputs;
  std::vector<std::vector<std::uint8_t>> codes;
  std::vector<synaptic_math_kernel> all;
  std::vector<std::string> names;
  std::vector<double> scalars{2.5, -0.75, 0.0};
  const double* vec(std::vector<double> v) {
    vectors.push_back(std::move(v));
    return vectors.back().data();
  }
  void add(const std::string& name, std::uint32_t shape, std::vector<std::uint8_t> code, std::vector<synaptic_math_input> in,
           std::size_t n, std::size_t r, std::size_t c) {
    codes.push_back(std::move(code));
    inputs.push_back(std::move(in));
    all.push_back(synaptic_math_kernel{shape, codes.back().data(), codes.back().size(), inputs.back().data(), inputs.back().size(),
                                       scalars.data(), scalars.size(), n, r, c});
    names.push_back(name);
  }
  Kernels() {
    vectors.reserve(64);
    rows.reserve(8);
    inputs.reserve(64);
    codes.reserve(64);
    using V = std::vector<std::uint8_t>;
    const std::uint8_t I = SYNAPTIC_MATH_INPUT;
    const std::uint8_t S = SYNAPTIC_MATH_SCALAR;
    const V map_code = {I, 0, S, 0, I, 1, SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_ADD, S, 1, SYNAPTIC_MATH_DIV, I, 0, SYNAPTIC_MATH_NEG,
                        SYNAPTIC_MATH_SUB};
    const V product = {I, 0, I, 1, SYNAPTIC_MATH_MUL};
    const V square = {I, 0, I, 0, SYNAPTIC_MATH_MUL};
    const V distance = {I, 0, I, 1, SYNAPTIC_MATH_SUB, I, 0, I, 1, SYNAPTIC_MATH_SUB, SYNAPTIC_MATH_MUL};
    for (const std::size_t n : {std::size_t{0}, std::size_t{1}, std::size_t{5}, std::size_t{4096}, std::size_t{4097},
                                std::size_t{70000}}) {
      const double* a = vec(numbers(n, 21 + n));
      const double* b = vec(numbers(n, 22 + n));
      const synaptic_math_input va{SYNAPTIC_MATH_VECTOR, a, nullptr};
      const synaptic_math_input vb{SYNAPTIC_MATH_VECTOR, b, nullptr};
      add("map n=" + std::to_string(n), SYNAPTIC_MATH_MAP, map_code, {va, vb}, n, 1, 1);
      add("dot n=" + std::to_string(n), SYNAPTIC_MATH_SUM, product, {va, vb}, n, 1, 1);
      add("norm n=" + std::to_string(n), SYNAPTIC_MATH_SUM_SQRT, square, {va}, n, 1, 1);
    }
    // Rows of a matrix (matvec, distances) and rows by columns (dots), not a multiple of a
    // tile, items across blocks.
    const std::size_t n = 5000;
    std::vector<const double*> m;
    for (std::size_t r = 0; r < 7; ++r) m.push_back(vec(numbers(n, 300 + r)));
    std::vector<const double*> t;
    for (std::size_t c = 0; c < 3; ++c) t.push_back(vec(numbers(n, 400 + c)));
    rows.push_back(m);
    rows.push_back(t);
    const double* q = vec(numbers(n, 399));
    const synaptic_math_input by_row{SYNAPTIC_MATH_BY_ROW, nullptr, rows[0].data()};
    const synaptic_math_input by_col{SYNAPTIC_MATH_BY_COL, nullptr, rows[1].data()};
    const synaptic_math_input vq{SYNAPTIC_MATH_VECTOR, q, nullptr};
    add("matvec 7x5000", SYNAPTIC_MATH_SUM, product, {by_row, vq}, n, 7, 1);
    add("distances 7x5000", SYNAPTIC_MATH_SUM_SQRT, distance, {by_row, vq}, n, 7, 1);
    add("dots 7x3x5000", SYNAPTIC_MATH_SUM, product, {by_row, by_col}, n, 7, 3);
    // Below the normal range, a division by zero and infinities (no NaN: its bits are not
    // the same from one machine to the next).
    const double tiny = 4.9406564584124654e-324;
    const double* d = vec({tiny, 3 * tiny, -tiny, 2.2250738585072009e-308, 1e-310, 7.0, -0.0, 1e300});
    const double* e = vec({0.5, 0.25, 3.0, 0.5, 1e-10, 0.0, 2.0, 1e10});
    const synaptic_math_input vd{SYNAPTIC_MATH_VECTOR, d, nullptr};
    const synaptic_math_input ve{SYNAPTIC_MATH_VECTOR, e, nullptr};
    add("map subnormal", SYNAPTIC_MATH_MAP, {I, 0, I, 1, SYNAPTIC_MATH_MUL}, {vd, ve}, 8, 1, 1);
    add("map division by zero", SYNAPTIC_MATH_MAP, {I, 0, I, 1, SYNAPTIC_MATH_DIV}, {vd, ve}, 8, 1, 1);
    add("dot subnormal", SYNAPTIC_MATH_SUM, {I, 0, I, 1, SYNAPTIC_MATH_MUL}, {vd, vd}, 5, 1, 1);
    add("sum to infinity", SYNAPTIC_MATH_SUM, {I, 0, I, 1, SYNAPTIC_MATH_MUL}, {vd, ve}, 8, 1, 1);
  }
  std::size_t results(std::size_t at) const {
    const synaptic_math_kernel& k = all[at];
    return k.shape == SYNAPTIC_MATH_MAP ? k.n : k.rows * k.cols;
  }
};

/// Runs every kernel on `backend` and on the CPU: how many results differ in their bits
/// (none, for a level of `gpu`), and that the level ran each one itself.
std::size_t differing_bits(const math::Backend* backend, const Kernels& kernels, const std::string& level_name) {
  std::size_t differ = 0;
  for (std::size_t at = 0; at < kernels.all.size(); ++at) {
    const std::size_t count = kernels.results(at);
    std::vector<double> cpu(count + 1, 0.0);
    std::vector<double> got(count + 1, 0.0);
    CHECK_EQ(synaptic_math_cpu(&kernels.all[at], cpu.data()), 1);
    const bool ran = math::offer(backend, kernels.all[at], got.data());
    CHECK_MSG(ran, level_name << " handed back " << kernels.names[at]);
    for (std::size_t i = 0; ran && i < count; ++i) {
      if (!same_bits(cpu[i], got[i])) {
        if (differ == 0) {
          CHECK_MSG(false, level_name << ", " << kernels.names[at] << ", result " << i << ": " << float_text(got[i], 17)
                                      << " against the CPU's " << float_text(cpu[i], 17));
        }
        ++differ;
      }
    }
  }
  return differ;
}

/// How far a result is from the CPU's, in units of the last place of the larger.
double ulps(double a, double b) {
  if (same_bits(a, b)) return 0.0;
  const double scale = std::max(std::fabs(a), std::fabs(b));
  return std::fabs(a - b) / (std::nextafter(scale, INFINITY) - scale);
}

}  // namespace

TEST(math, the_chains_take_devices_of_the_host_one_of_each_kind) {
  register_test_devices();
  const synaptic_math_device device{&test_device_available, &test_device_run};
  const synaptic_math_device no_run{&test_device_available, nullptr};
  const synaptic_math_device no_available{nullptr, &test_device_run};
  CHECK_EQ(synaptic_register_math_device("gpu", &device, &test_gpu), 0);  // taken
  CHECK_EQ(synaptic_register_math_device("qpu", &device, &test_qpu), 0);
  CHECK_EQ(synaptic_register_math_device("tpu", &device, nullptr), 0);
  CHECK_EQ(synaptic_register_math_device(nullptr, &device, nullptr), 0);
  CHECK_EQ(synaptic_register_math_device("gpu", nullptr, nullptr), 0);
  CHECK_EQ(synaptic_register_math_device("gpu", &no_run, nullptr), 0);
  CHECK_EQ(synaptic_register_math_device("qpu", &no_available, nullptr), 0);
}

TEST(math, qpu_falls_back_to_the_gpu_and_the_gpu_to_the_cpu) {
  register_test_devices();
  const ChainsAsBefore restore;
  const std::string program = "math { backend: qpu }\nprint(math_backend());\nprint(dot([1.0, 2.0, 3.0], [4.0, 5.0, 6.0]));\n";
  // 1. The host's QPU, available: it runs the dot itself.
  test_qpu.up.store(1);
  test_gpu.up.store(1);
  CHECK_EQ(level("qpu"), std::string("qpu (the host's device)"));
  int ran = test_qpu.ran.load();
  auto [lines, report] = run_reported(program);
  CHECK_EQ(lines.size(), 2u);
  if (lines.size() == 2) {
    CHECK_EQ(lines[0], std::string("qpu (the host's device)"));
    CHECK_EQ(lines[1], std::string("32"));
  }
  CHECK_EQ(test_qpu.ran.load() - ran, 1);
  CHECK(starts_with(report, "math backend: qpu (the host's device) ("));
  // 2. The host's QPU not available: the QPU's circuit is simulated on the gpu, here the
  //    host's GPU, which runs every gate and every sum of the circuit.
  test_qpu.up.store(0);
  CHECK_EQ(level("qpu"), std::string("qpu simulated on the gpu (the host's device)"));
  CHECK_EQ(level("gpu"), std::string("gpu (the host's device)"));
  ran = test_gpu.ran.load();
  const int qpu_ran = test_qpu.ran.load();
  std::tie(lines, report) = run_reported(program);
  CHECK_EQ(lines.size(), 2u);
  if (lines.size() == 2) {
    CHECK_EQ(lines[0], std::string("qpu simulated on the gpu (the host's device)"));
    CHECK_EQ(lines[1], std::string("32"));
  }
  CHECK(test_gpu.ran.load() - ran > 4);  // the items, the squares, the gates, the probability
  CHECK_EQ(test_qpu.ran.load(), qpu_ran);
  // 3. No GPU of the host either: the engine's Vulkan GPU, when this build and this machine
  //    have one.
  test_gpu.up.store(0);
  const bool vulkan = synaptic_math_use_vulkan(1) == 1;
  std::printf("  measured: this build and this machine %s a Vulkan GPU for the chains: gpu is \"%s\"\n",
              vulkan ? "have" : "do not have", level("gpu").c_str());
  if (vulkan) {
    CHECK(starts_with(level("gpu"), "gpu (Vulkan: "));
    CHECK(starts_with(level("qpu"), "qpu simulated on the gpu (Vulkan: "));
  } else {
    CHECK_EQ(level("gpu"), std::string("gpu simulated on the CPU"));
  }
  // 4. No GPU at all (Vulkan kept out): the GPU's shader work is simulated on the CPU.
  (void)synaptic_math_use_vulkan(0);
  CHECK_EQ(level("gpu"), std::string("gpu simulated on the CPU"));
  CHECK_EQ(level("qpu"), std::string("qpu simulated on the gpu simulated on the CPU"));
  ran = test_gpu.ran.load();
  std::tie(lines, report) = run_reported(program);
  CHECK_EQ(lines.size(), 2u);
  if (lines.size() == 2) {
    CHECK_EQ(lines[0], std::string("qpu simulated on the gpu simulated on the CPU"));
    CHECK_EQ(lines[1], std::string("32"));
  }
  CHECK_EQ(test_gpu.ran.load(), ran);
  CHECK(starts_with(report, "math backend: qpu simulated on the gpu simulated on the CPU (1 kernel ran there, ") ||
        starts_with(report, "math backend: qpu simulated on the gpu simulated on the CPU ("));
  std::printf("  measured: %s\n", report.c_str());
  // The chain `gpu` on its own: the host's GPU, then the GPU simulated on the CPU.
  test_gpu.up.store(1);
  CHECK_EQ(level("gpu"), std::string("gpu (the host's device)"));
  test_gpu.up.store(0);
  CHECK_EQ(level("gpu"), std::string("gpu simulated on the CPU"));
}

TEST(math, the_hosts_gpu_runs_a_kernel_offered_to_the_chain_gpu) {
  register_test_devices();
  const ChainsAsBefore restore;
  test_gpu.up.store(1);
  bool known = false;
  const math::Backend* gpu = math::find_backend("gpu", &known);
  CHECK(known);
  CHECK_EQ(math::level_of(gpu), std::string("gpu (the host's device)"));
  const std::vector<double> a = {1.0, 2.0, 3.0};
  const std::vector<double> b = {4.0, 5.0, 6.0};
  static constexpr std::uint8_t code[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_MUL};
  const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, a.data(), nullptr}, {SYNAPTIC_MATH_VECTOR, b.data(), nullptr}};
  const synaptic_math_kernel k{SYNAPTIC_MATH_SUM, code, sizeof code, in, 2, nullptr, 0, a.size(), 1, 1};
  const int ran = test_gpu.ran.load();
  double out = 0.0;
  CHECK(math::offer(gpu, k, &out));
  CHECK_EQ(out, 32.0);
  CHECK_EQ(test_gpu.ran.load() - ran, 1);
}

TEST(math, a_program_and_the_report_say_which_level_ran) {
  register_counted();
  const ChainsAsBefore restore;
  (void)synaptic_math_use_vulkan(0);
  CHECK_EQ(run_ok("print(math_backend());\n").last(), std::string("cpu"));
  CHECK_EQ(run_ok("math { backend: cpu }\nprint(math_backend());\n").last(), std::string("cpu"));
  CHECK_EQ(run_ok("math { backend: shared }\nprint(math_backend());\n").last(), std::string("shared"));
  CHECK_EQ(run_ok("math { backend: counted_for_tests }\nprint(math_backend());\n").last(), std::string("counted_for_tests"));
  CHECK_EQ(run_ok("math { backend: gpu }\nprint(math_backend());\n").last(), std::string("gpu simulated on the CPU"));
  // A kernel a level does not take is handed back to the CPU, and counted as such: the
  // circuit of the QPU computes no map.
  auto [lines, report] = run_reported("math { backend: qpu }\nprint([1.0, 2.0] + [3.0, 4.0]);\n");
  CHECK_EQ(lines.size(), 1u);
  if (!lines.empty()) CHECK_EQ(lines[0], std::string("[4, 6]"));
  CHECK_MSG(report.find(" handed back to the CPU)") != std::string::npos && report.find(", 0 handed back") == std::string::npos,
            report);
  std::tie(lines, report) = run_reported("print(1);\n");
  CHECK_EQ(report, std::string("math backend: cpu"));
}

// The host's choice (math.h: synaptic_math_choose, else the environment's SYNAPTIC_MATH)
// comes before the backend a program names, and every program it starts takes it.
TEST(math, the_host_chooses_the_backend_of_the_programs_it_starts) {
  register_counted();
  const ChainsAsBefore restore;
  (void)synaptic_math_use_vulkan(0);
  ::unsetenv("SYNAPTIC_MATH");
  CHECK_EQ(synaptic_math_choose("shared"), 1);
  CHECK_EQ(run_ok("print(math_backend());\n").last(), std::string("shared"));
  CHECK_EQ(run_ok("math { backend: cpu }\nprint(math_backend(), dot([1.0, 2.0], [3.0, 4.0]));\n").last(), std::string("shared 11"));
  CHECK_EQ(synaptic_math_choose("qpu"), 1);
  CHECK_EQ(run_ok("print(math_backend(), norm([3.0, 4.0]));\n").last(), std::string("qpu simulated on the gpu simulated on the CPU 5"));
  CHECK_EQ(synaptic_math_choose("counted_for_tests"), 1);
  CHECK_EQ(run_ok("math { backend: shared }\nprint(math_backend());\n").last(), std::string("counted_for_tests"));
  // A name that is none of the backends changes nothing.
  CHECK_EQ(synaptic_math_choose("nowhere"), 0);
  CHECK_EQ(synaptic_math_choose("not a name"), 0);
  CHECK_EQ(run_ok("print(math_backend());\n").last(), std::string("counted_for_tests"));
  // Withdrawn, the choice is the environment's; without that, the program's.
  CHECK_EQ(synaptic_math_choose(nullptr), 1);
  ::setenv("SYNAPTIC_MATH", "gpu", 1);
  CHECK_EQ(run_ok("math { backend: shared }\nprint(math_backend());\n").last(), std::string("gpu simulated on the CPU"));
  CHECK_EQ(synaptic_math_choose("cpu"), 1);  // the host's own choice comes before the environment
  CHECK_EQ(run_ok("math { backend: shared }\nprint(math_backend());\n").last(), std::string("cpu"));
  CHECK_EQ(synaptic_math_choose(""), 1);
  ::setenv("SYNAPTIC_MATH", "nowhere", 1);
  expect_error("print(1);\n", "E0900", 0, "no math backend named `nowhere` is registered (the host's choice, SYNAPTIC_MATH)");
  ::setenv("SYNAPTIC_MATH", "", 1);
  CHECK_EQ(run_ok("math { backend: shared }\nprint(math_backend());\n").last(), std::string("shared"));
  ::unsetenv("SYNAPTIC_MATH");
  CHECK_EQ(run_ok("print(math_backend());\n").last(), std::string("cpu"));
}

TEST(math, every_level_of_gpu_gives_the_digits_of_the_cpu) {
  register_test_devices();
  const ChainsAsBefore restore;
  const Kernels kernels;
  bool known = false;
  // The GPU simulated on the CPU.
  (void)synaptic_math_use_vulkan(0);
  const math::Backend* simulated = math::find_backend("gpu", &known);
  CHECK_EQ(math::level_of(simulated), std::string("gpu simulated on the CPU"));
  CHECK_EQ(differing_bits(simulated, kernels, "gpu simulated on the CPU"), 0u);
  // The engine's Vulkan GPU, when there is one.
  if (synaptic_math_use_vulkan(1) == 1) {
    const math::Backend* vulkan = math::find_backend("gpu", &known);
    const std::string name = math::level_of(vulkan);
    CHECK(starts_with(name, "gpu (Vulkan: "));
    CHECK_EQ(differing_bits(vulkan, kernels, name), 0u);
    std::printf("  measured: %s gave the CPU's digits on %zu kernels\n", name.c_str(), kernels.all.size());
  } else {
    std::printf("  not verified here: no Vulkan GPU in this build or on this machine\n");
  }
}

namespace {

/// What the GPU levels' shaders (src/math_gpu.comp and math::webgpu_shader()) do, read from
/// the layout alone: each invocation's item worked out from the code, meta, data and scalars
/// the layout gives, and a sum's lanes as the shaders add them.
std::vector<double> shaders_of(const math::GpuLayout& l, const std::vector<double>& data, const double* scalars, std::size_t n,
                               std::size_t cols) {
  const auto item = [&](std::size_t r, std::size_t c, std::size_t i) {
    double stack[64];
    std::size_t sp = 0;
    for (std::size_t p = 0; p < l.code.size(); ++p) {
      const std::uint32_t op = l.code[p];
      if (op == SYNAPTIC_MATH_INPUT) {
        const std::uint32_t k = l.code[++p];
        const std::uint32_t axis = l.meta[2 * k];
        const std::uint32_t at = l.meta[2 * k + 1];
        const std::uint32_t base = axis == SYNAPTIC_MATH_VECTOR ? at : l.meta[at + (axis == SYNAPTIC_MATH_BY_ROW ? r : c)];
        stack[sp++] = data[base + i];
      } else if (op == SYNAPTIC_MATH_SCALAR) {
        stack[sp++] = scalars[l.code[++p]];
      } else if (op == SYNAPTIC_MATH_NEG) {
        stack[sp - 1] = -stack[sp - 1];
      } else if (op == SYNAPTIC_MATH_ABS) {
        stack[sp - 1] = std::fabs(stack[sp - 1]);
      } else {
        --sp;
        const double a = stack[sp - 1];
        const double b = stack[sp];
        stack[sp - 1] = op == SYNAPTIC_MATH_ADD ? a + b : op == SYNAPTIC_MATH_SUB ? a - b : op == SYNAPTIC_MATH_MUL ? a * b : a / b;
      }
    }
    return stack[0];
  };
  std::vector<double> out(static_cast<std::size_t>(l.work));
  for (std::size_t w = 0; w < out.size(); ++w) {
    if (l.map) {
      out[w] = item(0, 0, w);
      continue;
    }
    const std::size_t blocks = static_cast<std::size_t>(l.blocks);
    const std::size_t b = (w / math::kLanes) % blocks;
    const std::size_t rc = w / math::kLanes / blocks;
    const std::size_t end = std::min(n, (b + 1) * math::kBlock);
    double sum = 0.0;
    for (std::size_t i = b * math::kBlock + w % math::kLanes; i < end; i += math::kLanes) sum += item(rc / cols, rc % cols, i);
    out[w] = sum;
  }
  return out;
}

}  // namespace

TEST(math, a_kernel_laid_out_for_a_gpu_shader_gives_the_digits_of_its_description) {
  // Inputs of every axis, a scalar, NEG and ABS, a map and sums across blocks: the layout
  // the Vulkan and WebGPU levels give their shaders, run as the shaders run it and finished
  // (the lanes joined, the square root taken), gives the CPU's digits.
  for (const std::size_t n : {std::size_t{1}, std::size_t{9}, std::size_t{4096}, std::size_t{9001}}) {
    const std::size_t rows = 3;
    const std::size_t cols = 2;
    std::vector<std::vector<double>> by_row;
    std::vector<std::vector<double>> by_col;
    std::vector<const double*> prow;
    std::vector<const double*> pcol;
    for (std::size_t r = 0; r < rows; ++r) by_row.push_back(numbers(n, 500 + r));
    for (std::size_t c = 0; c < cols; ++c) by_col.push_back(numbers(n, 600 + c));
    for (const auto& v : by_row) prow.push_back(v.data());
    for (const auto& v : by_col) pcol.push_back(v.data());
    const std::vector<double> u = numbers(n, 700);
    const double scalars[] = {0.75, -3.5};
    // |row - col| * u / s0, negated
    const std::uint8_t code[] = {SYNAPTIC_MATH_INPUT,  0, SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_SUB,    SYNAPTIC_MATH_ABS,
                                 SYNAPTIC_MATH_INPUT,  2, SYNAPTIC_MATH_MUL,   SYNAPTIC_MATH_SCALAR, 0, SYNAPTIC_MATH_DIV,
                                 SYNAPTIC_MATH_NEG};
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_BY_ROW, nullptr, prow.data()},
                                      {SYNAPTIC_MATH_BY_COL, nullptr, pcol.data()},
                                      {SYNAPTIC_MATH_VECTOR, u.data(), nullptr}};
    for (const std::uint32_t shape : {std::uint32_t{SYNAPTIC_MATH_SUM}, std::uint32_t{SYNAPTIC_MATH_SUM_SQRT}}) {
      const synaptic_math_kernel k{shape, code, sizeof code, in, 3, scalars, 2, n, rows, cols};
      math::GpuLayout l;
      CHECK(math::gpu_layout(k, l));
      CHECK(!l.map);
      CHECK_EQ(l.results, std::uint64_t{rows * cols});
      CHECK_EQ(l.items, std::uint64_t{(rows + cols + 1) * n});
      CHECK_EQ(l.meta.size(), std::size_t{2 * 3 + rows + cols});
      std::vector<double> data(static_cast<std::size_t>(l.items));
      math::gpu_fill(k, l, data.data());
      std::vector<double> out(rows * cols);
      math::gpu_finish(k, l, shaders_of(l, data, scalars, n, cols).data(), out.data());
      std::vector<double> described(rows * cols);
      math::run_described(k, described.data());
      bool same = true;
      for (std::size_t j = 0; j < out.size(); ++j) same = same && same_bits(out[j], described[j]);
      CHECK_MSG(same, "n = " << n << ", shape " << shape);
    }
    // A map: u * s1 - u, its items the results.
    const std::uint8_t map_code[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_SCALAR, 1, SYNAPTIC_MATH_MUL, SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_SUB};
    const synaptic_math_input map_in[] = {{SYNAPTIC_MATH_VECTOR, u.data(), nullptr}};
    const synaptic_math_kernel map{SYNAPTIC_MATH_MAP, map_code, sizeof map_code, map_in, 1, scalars, 2, n, 1, 1};
    math::GpuLayout l;
    CHECK(math::gpu_layout(map, l));
    CHECK(l.map);
    CHECK_EQ(l.work, std::uint64_t{n});
    std::vector<double> data(static_cast<std::size_t>(l.items));
    math::gpu_fill(map, l, data.data());
    std::vector<double> out(n);
    math::gpu_finish(map, l, shaders_of(l, data, scalars, n, 1).data(), out.data());
    std::vector<double> described(n);
    math::run_described(map, described.data());
    bool same = true;
    for (std::size_t i = 0; i < n; ++i) same = same && same_bits(out[i], described[i]);
    CHECK_MSG(same, "n = " << n << ", a map");
  }
}

TEST(math, a_gpu_level_hands_back_what_its_shader_does_not_promise) {
  const double x[] = {1.0, 4.0};
  const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, x, nullptr}};
  math::GpuLayout l;
  // An accurate sum: no GPU promises a correctly rounded fma of doubles.
  const std::uint8_t product[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_MUL};
  const synaptic_math_kernel accurate{SYNAPTIC_MATH_SUM_ACCURATE, product, sizeof product, in, 1, nullptr, 0, 2, 1, 1};
  CHECK(!math::gpu_layout(accurate, l));
  // SQRT, EXP, ACOS, ASIN: a GPU's doubles do not promise the CPU's digits for them.
  for (const std::uint8_t op : {std::uint8_t{SYNAPTIC_MATH_SQRT}, std::uint8_t{SYNAPTIC_MATH_EXP}, std::uint8_t{SYNAPTIC_MATH_ACOS},
                                std::uint8_t{SYNAPTIC_MATH_ASIN}}) {
    const std::uint8_t code[] = {SYNAPTIC_MATH_INPUT, 0, op};
    const synaptic_math_kernel k{SYNAPTIC_MATH_MAP, code, sizeof code, in, 1, nullptr, 0, 2, 1, 1};
    CHECK_MSG(!math::gpu_layout(k, l), "operation " << int{op});
  }
  // No results: laid out, with nothing to run.
  const synaptic_math_kernel none{SYNAPTIC_MATH_SUM, product, sizeof product, in, 1, nullptr, 0, 2, 0, 1};
  math::GpuLayout empty;
  CHECK(math::gpu_layout(none, empty));
  CHECK_EQ(empty.results, std::uint64_t{0});
  CHECK_EQ(empty.work, std::uint64_t{0});
  // Natively there is no browser: no WebGPU device, and the level hands every kernel back.
  // The shader it would compile is there all the same, for the WebAssembly loader.
  CHECK(!math::webgpu_ready());
  CHECK_EQ(math::webgpu_device(), std::string());
  double out[2] = {};
  const std::uint8_t twice[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_ADD};
  const synaptic_math_kernel map{SYNAPTIC_MATH_MAP, twice, sizeof twice, in, 1, nullptr, 0, 2, 1, 1};
  CHECK(!math::webgpu_run(map, out));
  const std::string_view shader = math::webgpu_shader();
  CHECK(shader.find("@compute @workgroup_size(64)") != std::string_view::npos);
  CHECK(shader.find("fn f64_div(a: vec2<u32>, b: vec2<u32>) -> vec2<u32>") != std::string_view::npos);
}

TEST(math, every_simulated_level_of_qpu_gives_the_same_digits) {
  register_test_devices();
  const ChainsAsBefore restore;
  const Kernels kernels;
  bool known = false;
  // The levels the simulated QPU can run on.
  std::vector<std::pair<std::string, const math::Backend*>> levels;
  (void)synaptic_math_use_vulkan(0);
  levels.emplace_back(level("qpu"), math::find_backend("qpu", &known));
  test_gpu.up.store(1);
  levels.emplace_back(level("qpu"), math::find_backend("qpu", &known));
  test_gpu.up.store(0);
  if (synaptic_math_use_vulkan(1) == 1) levels.emplace_back(level("qpu"), math::find_backend("qpu", &known));
  CHECK_EQ(levels[0].first, std::string("qpu simulated on the gpu simulated on the CPU"));
  CHECK_EQ(levels[1].first, std::string("qpu simulated on the gpu (the host's device)"));
  double worst = 0.0;  // units of 2^-52 of |u| |v|: the error of an inner product read off a state
  double worst_ulps = 0.0;  // units in the last place of the result itself
  std::string worst_at;
  for (std::size_t at = 0; at < kernels.all.size(); ++at) {
    const synaptic_math_kernel& k = kernels.all[at];
    const std::size_t count = kernels.results(at);
    std::vector<double> cpu(count + 1, 0.0);
    CHECK_EQ(synaptic_math_cpu(&k, cpu.data()), 1);
    std::vector<std::vector<double>> got;
    std::vector<bool> ran;
    for (const auto& [name, backend] : levels) {
      got.emplace_back(count + 1, 0.0);
      ran.push_back(math::offer(backend, k, got.back().data()));
    }
    // The circuit takes sums of products of up to 2^16 items with finite squares.
    const bool takes =
        k.shape != SYNAPTIC_MATH_MAP && k.n > 0 && k.n <= 65536 && kernels.names[at].find("infinity") == std::string::npos;
    for (std::size_t l = 0; l < levels.size(); ++l) {
      CHECK_MSG(ran[l] == takes, levels[l].first << (takes ? " handed back " : " ran ") << kernels.names[at]);
    }
    if (!takes || !ran[0]) continue;
    for (std::size_t l = 1; l < levels.size(); ++l) {
      bool same = true;
      for (std::size_t i = 0; i < count; ++i) same = same && same_bits(got[0][i], got[l][i]);
      CHECK_MSG(same, levels[l].first << " and " << levels[0].first << " differ on " << kernels.names[at]);
    }
    const bool one_description = k.code_size == 5 ? k.code[1] == k.code[3] : k.code_size == 11;  // X * X
    // |u|^2 and |v|^2 of each result, on the CPU: the scale of the circuit's error.
    std::vector<double> uu(count + 1, 0.0);
    std::vector<double> vv(count + 1, 0.0);
    if (!one_description) {
      const std::uint8_t square[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_MUL};
      synaptic_math_kernel side = k;
      side.code = square;
      side.code_size = sizeof square;
      side.n_inputs = 1;
      side.inputs = &k.inputs[0];
      CHECK_EQ(synaptic_math_cpu(&side, uu.data()), 1);
      side.inputs = &k.inputs[1];
      CHECK_EQ(synaptic_math_cpu(&side, vv.data()), 1);
    }
    for (std::size_t i = 0; i < count; ++i) {
      if (one_description) {
        CHECK_MSG(same_bits(got[0][i], cpu[i]), kernels.names[at] << ": X * X gives the CPU's digits, result " << i);
        continue;
      }
      const double scale = std::sqrt(uu[i]) * std::sqrt(vv[i]);
      const double off = scale > 0.0 ? std::fabs(got[0][i] - cpu[i]) / (scale * 0x1p-52) : 0.0;
      if (off > worst) {
        worst = off;
        worst_at = kernels.names[at];
      }
      worst_ulps = std::max(worst_ulps, ulps(got[0][i], cpu[i]));
    }
  }
  std::printf("  measured: simulated QPU against the CPU, at most %.1f x 2^-52 of |u| |v| (%s); %.0f units in the last place "
              "of a result\n",
              worst, worst_at.c_str(), worst_ulps);
  CHECK_MSG(worst < 1024.0, "the circuit's digits are " << worst << " x 2^-52 of |u| |v| from the CPU's");
}

TEST(math, the_levels_run_the_operations_on_one_value) {
  register_test_devices();
  const ChainsAsBefore restore;
  bool known = false;
  // a: numbers of every size, across blocks; b: around [-1, 1], with -1, 1, -0.0 and values
  // outside it, which ACOS and ASIN clip.
  const std::size_t n = 4097;
  const std::vector<double> a = numbers(n, 77);
  std::vector<double> b(n);
  for (std::size_t i = 0; i < n; ++i) b[i] = std::sin(static_cast<double>(i) * 0.37) * 1.25;
  b[0] = -1.0;
  b[1] = 1.0;
  b[2] = -0.0;
  b[3] = 1.0000000000000002;
  const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, a.data(), nullptr}, {SYNAPTIC_MATH_VECTOR, b.data(), nullptr}};
  const std::uint8_t I = SYNAPTIC_MATH_INPUT;
  struct One {
    const char* name;
    std::uint32_t shape;
    std::vector<std::uint8_t> code;
  };
  const std::vector<One> ones = {
      {"abs", SYNAPTIC_MATH_MAP, {I, 0, SYNAPTIC_MATH_ABS, I, 1, SYNAPTIC_MATH_MUL}},
      {"sqrt", SYNAPTIC_MATH_MAP, {I, 0, SYNAPTIC_MATH_ABS, SYNAPTIC_MATH_SQRT}},
      {"exp", SYNAPTIC_MATH_MAP, {I, 1, SYNAPTIC_MATH_EXP}},
      {"acos", SYNAPTIC_MATH_MAP, {I, 1, SYNAPTIC_MATH_ACOS}},
      {"asin", SYNAPTIC_MATH_MAP, {I, 1, SYNAPTIC_MATH_ASIN}},
      {"sum of sqrt |a| exp b", SYNAPTIC_MATH_SUM, {I, 0, SYNAPTIC_MATH_ABS, SYNAPTIC_MATH_SQRT, I, 1, SYNAPTIC_MATH_EXP, SYNAPTIC_MATH_MUL}},
      {"norm of acos b", SYNAPTIC_MATH_SUM_SQRT, {I, 1, SYNAPTIC_MATH_ACOS, I, 1, SYNAPTIC_MATH_ACOS, SYNAPTIC_MATH_MUL}},
  };
  const auto kernel = [&](const One& one) {
    return synaptic_math_kernel{one.shape, one.code.data(), one.code.size(), in, 2, nullptr, 0, n, 1, 1};
  };
  const auto results = [&](const One& one) { return one.shape == SYNAPTIC_MATH_MAP ? n : std::size_t{1}; };
  // Runs `one` on `backend`: whether the level ran it, and whether it gave the CPU's bits.
  const auto offered = [&](const math::Backend* backend, const One& one, bool* same) {
    const synaptic_math_kernel k = kernel(one);
    std::vector<double> cpu(results(one), 0.0);
    std::vector<double> got(results(one), 0.0);
    CHECK_EQ(synaptic_math_cpu(&k, cpu.data()), 1);
    const bool ran = math::offer(backend, k, got.data());
    *same = true;
    for (std::size_t i = 0; ran && i < cpu.size(); ++i) *same = *same && same_bits(cpu[i], got[i]);
    return ran;
  };
  // The GPU simulated on the CPU runs each of them, with the CPU's digits.
  (void)synaptic_math_use_vulkan(0);
  const math::Backend* simulated = math::find_backend("gpu", &known);
  for (const One& one : ones) {
    bool same = false;
    CHECK_MSG(offered(simulated, one, &same), "the simulated GPU handed back " << one.name);
    CHECK_MSG(same, "the simulated GPU gave other digits than the CPU's for " << one.name);
  }
  // The QPU's circuit takes the sums of products and hands back the maps; X * X with X =
  // acos(b) gives the CPU's digits.
  const math::Backend* qpu = math::find_backend("qpu", &known);
  for (const One& one : ones) {
    bool same = false;
    const bool ran = offered(qpu, one, &same);
    CHECK_MSG(ran == (one.shape != SYNAPTIC_MATH_MAP), "the simulated QPU " << (ran ? "ran " : "handed back ") << one.name);
    if (one.shape == SYNAPTIC_MATH_SUM_SQRT) CHECK_MSG(same, "the simulated QPU gave other digits for " << one.name);
  }
  // The engine's Vulkan GPU runs ABS and hands back SQRT, EXP, ACOS and ASIN, which the CPU
  // runs with its digits; the QPU on Vulkan runs its acos items on the simulated GPU.
  if (synaptic_math_use_vulkan(1) == 1) {
    const math::Backend* vulkan = math::find_backend("gpu", &known);
    for (const One& one : ones) {
      bool same = false;
      const bool ran = offered(vulkan, one, &same);
      const bool runs = std::string(one.name) == "abs";
      CHECK_MSG(ran == runs, math::level_of(vulkan) << (ran ? " ran " : " handed back ") << one.name);
      if (ran) CHECK_MSG(same, math::level_of(vulkan) << " gave other digits than the CPU's for " << one.name);
    }
    bool same = false;
    CHECK(offered(math::find_backend("qpu", &known), ones.back(), &same));
    CHECK_MSG(same, "the QPU on Vulkan gave other digits for " << ones.back().name);
    std::printf("  measured: %s ran ABS and handed back SQRT, EXP, ACOS and ASIN\n", math::level_of(vulkan).c_str());
  }
}

TEST(math, the_simulated_qpu_is_the_hadamard_test_of_the_quantum_machine) {
  const ChainsAsBefore restore;
  (void)synaptic_math_use_vulkan(0);
  bool known = false;
  const math::Backend* qpu = math::find_backend("qpu", &known);
  quantum::QuantumMachine machine;
  for (const std::size_t n : {std::size_t{1}, std::size_t{3}, std::size_t{8}, std::size_t{37}, std::size_t{200}}) {
    const std::vector<double> u = numbers(n, 700 + n);
    const std::vector<double> v = numbers(n, 800 + n);
    const std::uint8_t code[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_MUL};
    const synaptic_math_input in[] = {{SYNAPTIC_MATH_VECTOR, u.data(), nullptr}, {SYNAPTIC_MATH_VECTOR, v.data(), nullptr}};
    const synaptic_math_kernel k{SYNAPTIC_MATH_SUM, code, sizeof code, in, 2, nullptr, 0, n, 1, 1};
    double dot = 0.0;
    CHECK(math::offer(qpu, k, &dot));
    double uu = 0.0;
    double vv = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
      uu += u[i] * u[i];
      vv += v[i] * v[i];
    }
    const double cosine = machine.hadamard_kernel(u, v);
    CHECK_NEAR(dot / (std::sqrt(uu) * std::sqrt(vv)), cosine, 1e-12);
    double exact = 0.0;
    for (std::size_t i = 0; i < n; ++i) exact += u[i] * v[i];
    CHECK_NEAR(cosine, exact / (std::sqrt(uu) * std::sqrt(vv)), 1e-12);
  }
}

// --- how long each level takes (test_synaptic --bench --filter=math_levels) -------------------

BENCH(math_levels) {
  register_test_devices();
  const ChainsAsBefore restore;
  const auto timed = [](const char* level_name, const math::Backend* backend, const synaptic_math_kernel& k, std::size_t results,
                        const char* what) {
    std::vector<double> out(results + 1, 0.0);
    std::vector<double> cpu(results + 1, 0.0);
    (void)synaptic_math_cpu(&k, cpu.data());
    const auto t0 = std::chrono::steady_clock::now();
    bool ran = true;
    int times = 0;
    double seconds = 0.0;
    do {
      ran = backend == nullptr ? synaptic_math_cpu(&k, out.data()) == 1 : math::offer(backend, k, out.data());
      ++times;
      seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    } while (ran && seconds < 0.5 && times < 50);
    bool same = ran;
    for (std::size_t i = 0; same && i < results; ++i) same = same_bits(out[i], cpu[i]);
    std::printf("    %-52s %-26s %10.3f ms%s\n", level_name, what, 1000.0 * seconds / times,
                !ran ? "  (handed back)" : same ? "  (the CPU's digits)" : "  (the circuit's digits)");
  };
  // A dot of 2^20 items, a matvec of 256 rows of 4096 and, for the QPU (at most 2^16 items
  // and 256 results), a dot of 2^16 items and a matvec of 16 rows of 4096.
  const std::uint8_t product[] = {SYNAPTIC_MATH_INPUT, 0, SYNAPTIC_MATH_INPUT, 1, SYNAPTIC_MATH_MUL};
  const std::vector<double> a = numbers(std::size_t{1} << 20, 1);
  const std::vector<double> b = numbers(std::size_t{1} << 20, 2);
  std::vector<std::vector<double>> m;
  std::vector<const double*> pm;
  for (std::size_t r = 0; r < 256; ++r) m.push_back(numbers(4096, 10 + r));
  for (const auto& row : m) pm.push_back(row.data());
  const synaptic_math_input vab[] = {{SYNAPTIC_MATH_VECTOR, a.data(), nullptr}, {SYNAPTIC_MATH_VECTOR, b.data(), nullptr}};
  const synaptic_math_input mv[] = {{SYNAPTIC_MATH_BY_ROW, nullptr, pm.data()}, {SYNAPTIC_MATH_VECTOR, a.data(), nullptr}};
  const synaptic_math_kernel dot_big{SYNAPTIC_MATH_SUM, product, sizeof product, vab, 2, nullptr, 0, std::size_t{1} << 20, 1, 1};
  const synaptic_math_kernel matvec_big{SYNAPTIC_MATH_SUM, product, sizeof product, mv, 2, nullptr, 0, 4096, 256, 1};
  const synaptic_math_kernel dot_small{SYNAPTIC_MATH_SUM, product, sizeof product, vab, 2, nullptr, 0, std::size_t{1} << 16, 1, 1};
  const synaptic_math_kernel matvec_small{SYNAPTIC_MATH_SUM, product, sizeof product, mv, 2, nullptr, 0, 4096, 16, 1};
  bool known = false;
  timed("cpu (synaptic_math_cpu)", nullptr, dot_big, 1, "dot 2^20");
  timed("cpu (synaptic_math_cpu)", nullptr, matvec_big, 256, "matvec 256x4096");
  (void)synaptic_math_use_vulkan(0);
  const math::Backend* gpu_simulated = math::find_backend("gpu", &known);
  const math::Backend* qpu_simulated = math::find_backend("qpu", &known);
  timed(math::level_of(gpu_simulated).c_str(), gpu_simulated, dot_big, 1, "dot 2^20");
  timed(math::level_of(gpu_simulated).c_str(), gpu_simulated, matvec_big, 256, "matvec 256x4096");
  timed(math::level_of(qpu_simulated).c_str(), qpu_simulated, dot_small, 1, "dot 2^16");
  timed(math::level_of(qpu_simulated).c_str(), qpu_simulated, matvec_small, 16, "matvec 16x4096");
  if (synaptic_math_use_vulkan(1) == 1) {
    const math::Backend* gpu_vulkan = math::find_backend("gpu", &known);
    const math::Backend* qpu_vulkan = math::find_backend("qpu", &known);
    timed(math::level_of(gpu_vulkan).c_str(), gpu_vulkan, dot_big, 1, "dot 2^20");
    timed(math::level_of(gpu_vulkan).c_str(), gpu_vulkan, matvec_big, 256, "matvec 256x4096");
    timed(math::level_of(qpu_vulkan).c_str(), qpu_vulkan, dot_small, 1, "dot 2^16");
    timed(math::level_of(qpu_vulkan).c_str(), qpu_vulkan, matvec_small, 16, "matvec 16x4096");
  } else {
    std::printf("    no Vulkan GPU in this build or on this machine\n");
  }
}
