// The interpreter's less travelled paths: run-time errors, values of the rarer kinds,
// files that fail, settings, and the engine used as a session of several chunks.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "conforma/engine.hpp"
#include "conforma/space_file.hpp"
#include "test_framework.hpp"

using namespace conforma;

namespace {

struct Outcome {
  bool ok = false;
  std::vector<std::string> lines;
  std::vector<Diagnostic> diagnostics;
  std::string text() const {
    std::string out;
    for (const std::string& line : lines) out += line + "\n";
    return out;
  }
  std::string errors() const {
    std::string out;
    for (const Diagnostic& d : diagnostics) out += d.code + " line " + std::to_string(d.span.line) + ": " + d.message + "\n";
    return out;
  }
};

/// Collects printed lines; the Console actor may call it from a pool thread.
struct Sink {
  SpinWord word;
  std::vector<std::string> lines;
  std::function<void(std::string_view)> fn() {
    return [this](std::string_view line) {
      const SpinHold hold(word);
      lines.emplace_back(line);
    };
  }
};

/// Runs each chunk in turn on one engine (as the REPL does); the outcome of the last.
Outcome run_chunks(const std::vector<std::string>& chunks, EngineOptions options = {}) {
  Sink sink;
  Outcome out;
  {
    options.out = sink.fn();
    Engine engine(std::move(options));
    for (const std::string& chunk : chunks) {
      out.diagnostics.clear();
      out.ok = engine.run(chunk, out.diagnostics);
    }
  }
  out.lines = sink.lines;
  return out;
}

Outcome run(const std::string& source, EngineOptions options = {}) { return run_chunks({source}, std::move(options)); }

/// Runs and expects these printed lines.
void expect_out(const std::string& source, const std::string& expected, EngineOptions options = {}) {
  const Outcome out = run(source, std::move(options));
  CHECK_MSG(out.ok, "the program failed:\n" << out.errors() << "source:\n" << source);
  CHECK_MSG(out.text() == expected, "printed:\n" << out.text() << "expected:\n" << expected << "source:\n" << source);
}

/// Expects `code` on `line` with `part` in its message (a run-time error is E0900).
void expect_error_chunks(const std::vector<std::string>& chunks, const std::string& code, int line, const std::string& part) {
  const Outcome out = run_chunks(chunks);
  bool found = false;
  for (const Diagnostic& d : out.diagnostics) {
    found = found || (d.code == code && d.span.line == line && d.message.find(part) != std::string::npos);
  }
  CHECK_MSG(!out.ok && found, "expected " << code << " on line " << line << " containing \"" << part << "\", found:\n"
                                          << out.errors() << "printed:\n" << out.text() << "source:\n" << chunks.back());
}
void expect_error(const std::string& source, const std::string& code, int line, const std::string& part) {
  expect_error_chunks({source}, code, line, part);
}
}  // namespace

TEST(cov_b_engine, settings_written_as_constant_expressions) {
  expect_out("system { seed: 1 + 2 * 3 - 4 / 2, sweep: 10ms }\nquantum { seed: -(-3), dt: 2ns }\nprint(1);\n", "1\n");
  expect_out("space S { dim: 3, model: elliptic, omega0: pi }\nspace T { dim: 3, model: elliptic, omega0: -(-2.0) * 2.0 / 1.0 - 1.0 + 1.0 }\nprint(1);\n", "1\n");
  expect_out("space S { dim: 3, model: elliptic, metric: path }\nput(S, \"a\", at: [1.0, 0.0, 0.0]);\nprint(size(S));\n", "1\n");
}

TEST(cov_b_engine, a_later_chunk_cannot_undo_what_an_earlier_one_set) {
  expect_error_chunks({"let q = qubit();\n", "quantum { seed: 3 }\nprint(1);\n"}, "E0900", 1,
               "the quantum settings cannot change while qubits are allocated");
  expect_error_chunks({"print(1);\n", "system { seed: 3 }\nprint(2);\n"}, "E0900", 1, "the actor system is already running");
  expect_error_chunks({"gate g(a) { h a; }\n", "gate g(a) { x a; }\nprint(2);\n"}, "E0900", 1, "gate 'g' is already defined");
  const Outcome calibrated = run_chunks({"defcal h [duration: 30ns];\n", "defcal h [duration: 40ns];\nprint(2);\n"});
  CHECK(calibrated.ok);
}

TEST(cov_b_engine, integers_of_128_bits_and_u64_in_min_max_and_operators) {
  expect_out("let a = i128(-7);\nlet b = i128(2);\n"
             "print(a / b, a % b, a >= b, u128(5) ^ u128(3), min(u128(4), u128(9)), max(i128(-1), i128(3)));\n"
             "let x: U64 = 4;\nlet y: U64 = 9;\nprint(min(x, y), max(x, y));\n",
             "-3 -1 false 6 4 3\n4 9\n");
}

TEST(cov_b_engine, values_of_the_rarer_kinds) {
  expect_out("space S { dim: 3, model: elliptic }\nlet p = point(S, [1.0, 0.0, 0.0]);\nprint(p.space);\n", "S\n");
  expect_out("var s = \"a\";\ns += \"b\";\nprint(s);\n", "ab\n");
  expect_out("let b: Bytes = [1];\nprint(push(b, 2));\nlet e: Bytes = [];\nprint(e, len(e), push(e, 1));\n", "[1, 2]\n[] 0 [1]\n");
  expect_out("def main() with io { print(stdout()); }\n", "<file stdout>\n");
  expect_out("let xs: List<Float> = [3.0, 4.0];\nprint(normalize(xs));\nprint(norm(xs));\nprint(dot(xs, xs));\n", "[0.6, 0.8]\n5\n25\n");
  expect_out("let v: Vec = [1.0];\nprint(matvec([], v));\n", "[]\n");
  expect_out("let quarter = ga_rotor(ga_outer(ga_blade(3, 1), ga_blade(3, 2)), 1.5707963267948966);\n"
             "print(len(ga_apply_all(quarter, [])), len(ga_gp_all(quarter, [])));\n",
             "0 0\n");
  expect_out("struct P { x: Int, y: Int }\nlet p = P(1, 2);\nprint(p.y);\n", "2\n");
  expect_out("let r: Result<Int, String> = unpack([]);\nprint(r);\n", "Err(cannot unpack: the data ends inside a number (it is 0 bytes long))\n");
}

TEST(cov_b_engine, lists_of_numbers_and_bytes_change_in_place) {
  expect_out("var v = [1.0, 2.0];\nlet x = v.pop();\nprint(x);\nv.clear();\nprint(len(v));\n"
             "var b: Bytes = [1, 2];\nlet y = b.pop();\nprint(y);\nb.clear();\nprint(len(b));\n"
             "var xs: List<Int> = [1, 2];\nxs.clear();\nprint(len(xs));\n",
             "2\n0\n2\n0\n0\n");
  expect_out("def inc(inout x: Float) { x = x + 1.0; }\nvar v = [1.0, 2.0];\ninc(inout v[0]);\nprint(v);\n"
             "var b: Bytes = [1, 2];\ndef incb(inout x: U8) { x = x + 1; }\nincb(inout b[1]);\nprint(b);\n",
             "[2, 2]\n[1, 3]\n");
  expect_error("var e: Bytes = [];\nlet z = e.pop();\nprint(z);\n", "E0900", 2, "pop from an empty list");
  expect_error("var v: Vec = [];\nlet z = v.pop();\nprint(z);\n", "E0900", 2, "pop from an empty list");
}

TEST(cov_b_engine, things_put_in_and_removed_together) {
  // A removal of names the space does not hold leaves them out, and says how many went; no names, nothing done.
  expect_out("space S { dim: 3, seed: 1 }\n"
             "put(S, [\"animal\", \"dog\", \"rex\"], at: [[1.0, 0.0, 0.0], [1.0, 0.1, 0.0], [1.0, 0.11, 0.0]], radius: [0.8, 0.2, 0.0]);\n"
             "var names: List<String> = [];\n"
             "for h in over(S, \"rex\") {\n  names = push(names, h.name);\n}\n"
             "print(names, radius(S, \"dog\"), size(S));\n"
             "let none: List<String> = [];\n"
             "print(remove(S, [\"dog\", \"cat\", \"rex\"]), size(S), remove(S, none));\n"
             "put(S, none, at: [1.0, 0.0, 0.0], radius: 0.5);\nlink(S, none, \"road\", \"animal\");\nprint(size(S), size(S, \"links\"));\n",
             "[dog, animal] 0.2 3\n2 1 0\n1 0\n");
  // A single position, radius, holder or list of tags goes with each name.
  expect_out("space S { dim: 3, seed: 1 }\n"
             "put(S, [\"a\", \"b\"], at: [1.0, 0.0, 0.0], radius: [0.5, 0.2], tags: [\"x\", \"y\"]);\n"
             "put(S, [\"c\", \"d\"], in: [[\"b\"]], at: [1.0, 0.1, 0.0], tags: [[\"p\"], []]);\n"
             "print(tags(S, \"b\"), meets(S, \"b\", \"inside\"), meets(S, \"d\", \"inside\"), tags(S, \"c\"), tags(S, \"d\"));\n",
             "[x, y] [a] [b] [p] []\n");
  // A name twice in one call, and one that is there already: moved, and made a sphere, not put in again.
  expect_out("space S { dim: 3, seed: 1 }\n"
             "put(S, \"x\", at: [1.0, 0.0, 0.0]);\nput(S, [\"b\", \"x\", \"x\"], at: [0.0, 1.0, 0.0], radius: 0.3);\n"
             "print(size(S), grade(S, \"x\"), meets(S, \"x\", \"inside\"));\n",
             "2 4 [b]\n");
}

TEST(cov_b_engine, pairs_and_circles_put_in_together) {
  // Many pairs and circles in one call, with tags or without; the points of a pair in the order given. All is checked before
  // any of it is put in.
  const std::string points =
      "space S { dim: 3, seed: 1 }\n"
      "put(S, [\"e\", \"n\", \"w\", \"s\"], at: [[1.0, 0.0, 1.0], [0.0, 1.0, 1.0], [-1.0, 0.0, 1.0], [0.0, -1.0, 1.0]]);\n";
  expect_out(points +
                 "put(S, [\"e-n\", \"w-n\"], between: [[\"e\", \"n\"], [\"w\", \"n\"]], tags: [[\"road\"], []]);\n"
                 "put(S, \"ring\", between: [\"s\", \"n\", \"w\"]);\nprint(size(S));\n"
                 "print(meets(S, \"w-n\", \"joins\"), meets(S, \"ring\", \"joins\"), meets(S, \"e\", \"joins\"), tags(S, \"e-n\"), tags(S, \"w-n\"), meets(S, \"n\", \"end\"));\n"
                 "put(S, \"w-s\", between: [\"w\", \"s\"], tags: [\"path\"]);\nput(S, \"ring2\", between: [\"e\", \"w\", \"s\"], tags: [\"loop\"]);\n"
                 "print(tags(S, \"w-s\"), tags(S, \"ring2\"), grade(S, \"w-s\"), grade(S, \"ring2\"));\n"
                 "let none: List<String> = [];\nlet pairs: List<List<String>> = [];\nput(S, none, between: pairs);\nprint(size(S));\n"
                 "print(remove(S, \"w\"), meets(S, \"w-n\", \"joins\"));\n",
             "7\n[w, n] [] [] [road] [] [e-n, w-n]\n[path] [loop] 2 3\n9\n1 [n]\n");
  const auto refused = [&](const std::string& call, const std::string& why) {
    expect_error(points + call + "\n", "E0900", 3, why);
  };
  refused("put(S, \"x\", between: [\"e\", \"nobody\"]);", "the space `S` holds no entity named \"nobody\"");
  refused("put(S, [\"x\", \"y\"], between: [[\"e\", \"n\"], [\"n\", \"n\"]]);", "`y` cannot be put in: the two points of a pair are one point");
  refused("put(S, \"c\", between: [\"e\", \"n\", \"e\"]);", "`c` cannot be put in: two of the points of a circle are one point");
  refused("put(S, \"c\", between: [\"e\", \"n\", \"w\", \"s\"]);", "a pair is made from two points and a circle from three");
  refused("put(S, [\"x\", \"y\", \"z\"], between: [[\"e\", \"n\"], [\"n\", \"w\"]]);", "`put` needs one list of points for all or one for each: 3 names, 2 found");
  refused("put(S, \"x\", between: [\"e\", \"n\"], tags: [[\"a\"], [\"b\"]]);", "`put` needs one list of tags for all or one for each: 1 names, 2 found");
  refused("put(S, \"x\", between: [\"e\", \"n\"], in: \"e\");", "`between:` stands alone, or with `tags:`");
  refused("print(meets(S, \"nobody\", \"joins\"));", "the space `S` holds no entity named \"nobody\"");
}

TEST(cov_b_engine, links_made_asked_for_saved_and_removed) {
  // Links with a label between entries, found from either end, kept when the space is saved into bytes and loaded.
  const std::string towns =
      "space S { dim: 3, seed: 1 }\nspace T { dim: 3, seed: 1 }\n"
      "put(S, [\"a\", \"b\", \"c\"], at: [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]]);\n";
  expect_out(towns +
                 "link(S, [\"a\", \"a\", \"b\"], [\"road\", \"ferry\", \"road\"], [\"b\", \"c\", \"c\"]);\nprint(size(S, \"links\"));\n"
                 "print(match all (\"a\") -[]- () in S);\nprint(match all (\"c\") -[]- () in S);\n"
                 "print(match all (\"a\") -[\"road\"]-> () in S, match all (\"c\") <-[\"road\"]- () in S, match all (\"c\") <-[\"bridge\"]- () in S);\n"
                 "let bytes = save(S);\nprint(load(T, bytes), size(T, \"links\"), match all () -[]-> () in T == match all () -[]-> () in S);\n"
                 "print(remove(S, [\"a\", \"a\", \"nobody\"], \"road\", [\"b\", \"b\", \"c\"]), size(S, \"links\"));\n"
                 "print(remove(S, \"c\"), size(S, \"links\"), match all (\"a\") -[]- () in S);\n",
             "3\n[[a, road, b, ->], [a, ferry, c, ->]]\n[[c, ferry, a, <-], [c, road, b, <-]]\n[[a, road, b, ->]] [[c, road, b, <-]] []\nOk(3) 3 true\n1 2\n"
             "1 0 []\n");
  expect_error(towns + "link(S, [\"a\", \"b\", \"c\"], \"road\", [\"b\", \"c\"]);\n", "E0900", 4,
               "`link` goes along its lists in step: 3 that links come from, 1 labels, 2 that links go to");
  // With no grade said a search finds things of every grade.
  expect_out("space G { dim: 3 }\nput(G, \"ball\", at: [1.0, 0.0, 0.0], radius: 0.2);\nput(G, \"p\", at: [0.0, 1.0, 0.0]);\n"
             "for h in nearest(G, [1.0, 0.1, 0.0], 5) { print(h.name); }\nprint(len(nearest(G, [1.0, 0.1, 0.0], 5, grade: 1)));\n",
             "ball\np\n1\n");
  // `in ""` stands for any, as no thing is named so; without `in` it is the name of nothing.
  expect_out(towns + "link(S, \"a\", \"road\", \"b\");\nlet open = \"\";\nprint(len(match all (in open) -[in open]-> (in open) in S), "
                     "len(match all (\"a\") -[in open]-> (in \"b\") in S), len(match all () -[!in \"road\"]-> (in open) in S));\n",
             "1 1 0\n");
  expect_error(towns + "print(match all (\"\") -[]-> () in S);\n", "E0900", 4, "holds no entity named");
  // What has room in one of its two holders alone lies in the other because it was said; sizes may be a list.
  const std::string apart = "import \"std:list\";\nspace S { dim: 3, seed: 1 }\n"
                            "put(S, [\"left\", \"right\"], at: [[1.0, 0.0, 0.0], [-1.0, 0.0, 0.0]], radius: 0.4);\n";
  expect_out(apart + "put(S, [\"p\", \"q\"], in: [\"left\", \"right\"], at: [1.0, 0.1, 0.0]);\n"
                     "put(S, \"ball\", in: [\"left\", \"right\"], at: [1.0, 0.0, 0.1], radius: 0.05);\n"
                     "print(collect(over(S, \"p\"), fn(h: Hit<S>) => h.name), collect(under(S, \"right\"), fn(h: Hit<S>) => h.name));\n"
                     "print(collect(over(S, \"ball\"), fn(h: Hit<S>) => h.name), radius(S, \"ball\"), meets(S, \"p\", \"inside\"));\n",
             "[left, right] [p, ball, q]\n[left, right] 0.05 [left, right]\n");
  expect_out(apart + "put(S, [\"one\", \"two\"], at: [[0.0, 1.0, 0.0], [0.0, 0.0, 1.0]], radius: collect([\"a\", \"bb\"], fn(s: String) => 0.01 * float(len(s))));\n"
                     "print(radius(S, \"one\"), radius(S, \"two\"));\n",
             "0.01 0.02\n");
  // One the space holds may be put in a new one of the same call, but not in one that comes to lie in it.
  expect_out(towns + "put(S, [\"d\", \"a\"], in: [[\"b\"], [\"d\"]]);\nfor h in over(S, \"a\") { print(h.name); }\n", "d\nb\n");
  expect_error(towns + "put(S, \"b\", in: \"a\");\nput(S, [\"d\", \"a\"], in: [[\"b\"], [\"d\"]]);\n", "E0900", 5, "`a` cannot be put in `d`: it lies in that itself");
  // A link may have no label; a name is never empty.
  expect_out(towns + "link(S, \"a\", \"\", \"b\");\nprint(match all (\"a\") -[]-> () in S, remove(S, \"a\", \"\", \"b\"), size(S, \"links\"));\n", "[[a, , b, ->]] 1 0\n");
  expect_error(towns + "put(S, [\"d\", \"\"]);\n", "E0900", 4, "a name in a space is not empty");
  expect_error(towns + "link(S, \"a\", \"road\", \"nobody\");\n", "E0900", 4, "the space `S` holds no entity named \"nobody\"");
  // An entry may be linked to itself: once along the arrow and once against it, and once where either will do.
  const std::string calls = towns + "link(S, [\"a\", \"b\", \"b\"], \"calls\", [\"b\", \"b\", \"c\"]);\n";
  expect_out(calls + "print(match all (\"b\") -[]-> () in S, match all (\"b\") <-[]- () in S);\nprint(match all (\"b\") -[]- () in S);\n"
                     "print(match all () -[\"calls\"]- (\"b\") in S);\nprint(match all () -[\"calls\"]- () in S);\nprint(size(S, \"links\"));\n",
             "[[b, calls, b, ->], [b, calls, c, ->]] [[b, calls, a, <-], [b, calls, b, <-]]\n"
             "[[b, calls, b, ->], [b, calls, c, ->], [b, calls, a, <-]]\n"
             "[[a, calls, b, ->], [b, calls, b, ->], [c, calls, b, <-]]\n"
             "[[a, calls, b, ->], [b, calls, a, <-], [b, calls, b, ->], [b, calls, c, ->], [c, calls, b, <-]]\n3\n");
  expect_out(calls + "print(match (\"b\") -[\"calls\"]-> (\"b\") in S, match (\"a\") -[\"calls\"]->{3} (\"c\") in S);\n"
                     "put(S, \"b\", in: \"c\");\nprint(match all (\"b\") -[]-> () in S, size(S, \"links\"));\n"
                     "print(remove(S, \"b\", \"calls\", \"b\"), match all (\"b\") -[]- () in S);\nlink(S, \"b\", \"calls\", \"b\");\nremove(S, \"b\");\nprint(size(S, \"links\"));\n",
             "[[[b, calls, b, ->]]] [[[a, calls, b, ->], [b, calls, b, ->], [b, calls, c, ->]]]\n[[b, calls, b, ->], [b, calls, c, ->]] 3\n"
             "1 [[b, calls, c, ->], [b, calls, a, <-]]\n0\n");
  expect_error(towns + "print(match all (\"nobody\") -[]- () in S);\n", "E0900", 4, "the space `S` holds no entity named \"nobody\"");
  expect_error(towns + "print(size(S, \"words\"));\n", "E0900", 4, "`size` counts \"links\" or \"bytes\", or with nothing said the entries, not \"words\"");
}

TEST(cov_b_engine, links_found_by_what_their_ends_lie_in_and_by_their_label) {
  // Two regions with a town or two in each, and a region of the kinds of way.
  const std::string regions =
      "space R { dim: 3, seed: 1 }\n"
      "put(R, [\"north\", \"south\", \"by land\"], at: [[0.0, 0.0, 1.0], [0.0, 0.0, -1.0], [1.0, 0.0, 0.0]], radius: 0.5);\n"
      "put(R, [\"a\", \"b\", \"c\", \"road\", \"rail\"], at: [[0.1, 0.0, 1.0], [0.0, 0.1, 1.0], [0.0, 0.0, -1.0], [1.0, 0.1, 0.0], [1.0, 0.0, 0.1]]);\n"
      "link(R, [\"a\", \"b\", \"c\", \"a\"], [\"road\", \"ferry\", \"rail\", \"road\"], [\"c\", \"c\", \"a\", \"b\"]);\n";
  expect_out(regions +
                 "print(match all (in \"north\") -[]-> (in \"south\") in R);\nprint(match all () -[in \"by land\"]-> () in R);\n"
                 "print(match all (in \"north\") -[in \"by land\"]-> (in \"south\") in R, match all () -[\"ferry\"]-> () in R);\n"
                 "print(match all () -[\"canal\"]-> () in R, match all (\"a\") -[]-> (in \"north\") in R, len(match all () -[]-> () in R));\n"
                 "print(match all (\"a\", \"b\") -[!\"ferry\"]-> (!\"b\") in R, match all () -[]-> () in R limit 1);\n",
             "[[a, road, c, ->], [b, ferry, c, ->]]\n[[a, road, b, ->], [a, road, c, ->], [c, rail, a, ->]]\n[[a, road, c, ->]] [[b, ferry, c, ->]]\n"
             "[] [[a, road, b, ->]] 4\n[[a, road, c, ->]] [[a, road, b, ->]]\n");
  expect_error(regions + "print(match all (in \"nobody\") -[]-> () in R);\n", "E0900", 5, "the space `R` holds no entity named \"nobody\"");
}

TEST(cov_b_engine, ways_through_the_edges_that_fit_a_pattern) {
  const std::string towns =
      "space S { dim: 3, model: spherical, seed: 1 }\n"
      "put(S, [\"north\", \"land\", \"a\", \"b\", \"c\", \"d\", \"road\", \"rail\"], at: [[0.0, 0.0, 1.0], [1.0, 0.0, 0.0], [0.1, 0.0, 1.0], [0.0, 0.1, 1.0], [0.0, 0.0, -1.0], [0.0, 0.1, -1.0], [1.0, 0.1, 0.0], [1.0, 0.0, 0.1]], radius: [0.5, 0.5, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]);\n"
      "link(S, [\"a\", \"a\", \"b\", \"c\"], [\"road\", \"ferry\", \"rail\", \"road\"], [\"b\", \"d\", \"c\", \"d\"]);\n";
  expect_out(towns +
                 "let both = [\"a\", \"b\"];\nlet n = 2;\n"
                 "print(match (\"a\") -[]-> () in S);\nprint(match (both, \"c\") -[\"rail\", [\"road\"]]->{n} () in S);\n"
                 "print(match (\"a\") -[in \"land\"]->{1, n + 1} (!in \"north\") in S limit 1);\n"
                 "print(match (in \"north\") -[!in \"land\"]->{0, 1} () <-[\"road\"]- (\"c\") in S);\n"
                 "print(match last (\"d\") <-[]-{1,} () in S);\n"
                 "print(match (\"d\") (<-[\"ferry\"]- | -[\"ferry\"]-){1} (\"a\") in S);\n"
                 "print(match (\"d\") (-[]- (!\"a\")){1,} (\"b\") in S);\n"
                 "print(match (\"a\") -[in \"canal\"]-> () in S, match last (\"a\") -[]-> () in S limit 0);\n"
                 "for w in match (\"b\") -[]->{1,} (\"d\") in S {\n  print(len(w));\n}\n",
             "[[[a, road, b, ->]], [[a, ferry, d, ->]]]\n"
             "[[[a, road, b, ->], [b, rail, c, ->]], [[b, rail, c, ->], [c, road, d, ->]]]\n"
             "[[[a, road, b, ->], [b, rail, c, ->]]]\n"
             "[[[a, ferry, d, ->], [d, road, c, <-]]]\n"
             "[[d, ferry, a, <-], [d, road, c, <-], [c, rail, b, <-]]\n"
             "[[[d, ferry, a, <-]]]\n"
             "[[[d, road, c, <-], [c, rail, b, <-]]]\n"
             "[] []\n2\n");
  // A match of a value is what it was, with parentheses and signs in it.
  expect_out("let x = 3;\nlet s = match (-(x)) { -3 => \"three\", _ => \"none\", };\nmatch (!(x == 3)) {\n  true => { print(\"no\"); }\n  _ => { print(s); }\n}\n", "three\n");
  expect_error(towns + "print(match (\"nobody\") -[]-> () in S);\n", "E0900", 4, "the space `S` holds no entity named \"nobody\"");
  expect_error(towns + "print(match (\"a\") -[]-> (\"nobody\") in S);\n", "E0900", 4, "the space `S` holds no entity named \"nobody\"");
  expect_error(towns + "let n = 0;\nprint(match (\"a\") -[]->{n - 1, 2} () in S);\n", "E0900", 5, "how many edges must be 0 or more, found -1");
  expect_error(towns + "print(match (\"a\") -[]->{2, 1} () in S);\n", "E0900", 4, "how many edges at most must be 2 or more, found 1");
  expect_error(towns + "print(match (\"a\") -[]->{0} () in S);\n", "E0900", 4, "an arrow of `match` must have room for an edge");
  expect_error(towns + "print(match (\"a\", 3) -[]-> () in S);\n", "E0302", 4, "the entry a way starts from needs a String or a List<String>, found Int");
  expect_error(towns + "print(match (\"a\") -[true]-> () in S);\n", "E0302", 4, "the label of a link needs a String or a List<String>, found Bool");
  expect_error(towns + "print(match (\"a\") -[]-> (!2) in S);\n", "E0302", 4, "the entry an arrow leads to needs a String or a List<String>, found Int");
  expect_error(towns + "print(match (\"a\") -[]->{1, \"b\"} () in S);\n", "E0302", 4, "how many links at most needs Int, found String");
  expect_error(towns + "print(match (\"a\") -[]-> () in T);\n", "E0300", 4, "`T` is not declared");
  expect_error(towns + "def f() -> Int {\n  return len(match (\"a\") -[]-> () in S);\n}\n", "E0401", 5, "`match` in a space");
  expect_error(towns + "print(match (\"a\") -[]-> () in S limit -1);\n", "E0900", 4, "the limit of `match` must be 0 or more, found -1");
}

TEST(cov_b_engine, things_put_near_a_place_and_in_what_holds_them) {
  // a, and q1 and q2 that cross it: z lies in all three, by its place; w is said to lie in a alone, so it goes where a is and
  // the two others are not.
  const std::string three =
      "space C { dim: 3, seed: 1 }\n"
      "put(C, \"a\", at: [0.0, 0.0, 1.0], radius: 0.5);\n"
      "put(C, [\"q1\", \"q2\"], at: [[0.4, 0.0, 1.0], [-0.4, 0.0, 1.0]], radius: 0.45);\n";
  expect_out(three +
                 "put(C, [\"z\", \"w\"], in: [[\"a\", \"q1\", \"q2\"], [\"a\"]], at: [0.0, 0.0, 1.0], radius: [0.02, 0.01], tags: [[\"arc\"], [\"arc\", \"lens\"]]);\n"
                 "print(meets(C, \"z\", \"inside\"), meets(C, \"w\", \"inside\"), tags(C, \"w\"), grade(C, \"z\"));\n"
                 "put(C, \"p\", in: \"w\", at: [0.0, 0.0, 1.0]);\nprint(grade(C, \"p\"), meets(C, \"p\", \"inside\"), size(C));\n",
             "[a, q1, q2] [a] [arc, lens] 4\n1 [w] 6\n");
  // On a circle, where q1 and q2 between them cover a, nothing in a can keep out of both: it lies in what was said all the same.
  expect_out("space C { dim: 2, seed: 1 }\nput(C, \"a\", at: [1.0, 0.0], radius: 0.5);\n"
             "put(C, [\"q1\", \"q2\"], at: [[0.9800665778412416, -0.19866933079506122], [0.9800665778412416, 0.19866933079506122]], radius: 0.6);\n"
             "put(C, \"x\", in: \"a\", at: [1.0, 0.0], radius: 0.25);\nprint(meets(C, \"x\", \"inside\"), radius(C, \"x\"));\n",
             "[a] 0.25\n");
  expect_error(three + "put(C, \"x\", in: \"a\", at: [0.0, 0.0, 1.0], radius: -0.1);\n", "E0900", 4, "a radius must be a finite number of 0 or more");
  expect_error(three + "put(C, \"x\", in: \"nobody\", at: [0.0, 0.0, 1.0]);\n", "E0900", 4, "the space `C` holds no entity named \"nobody\"");
  expect_error(three + "put(C, [\"x\", \"y\"], in: [[\"a\"], [\"a\"], [\"a\"]]);\n", "E0900", 4, "`put` needs one list of what it lies in for all or one for each: 2 names, 3 found");
  expect_error(three + "put(C, \"a\", in: \"a\");\n", "E0900", 4, "`a` cannot be put in `a`");
}

TEST(cov_b_engine, run_time_errors_of_numbers_spaces_and_observables) {
  expect_error("print(floor(1e300));\n", "E0900", 1, "the number 1e+300 has no integer value");
  expect_error("print(int(1e300));\n", "E0900", 1, "has no integer value");
  expect_error("space S { dim: 2, model: elliptic }\nlet n: List<String> = [\"a\", \"b\", \"c\"];\nlet p: List<Vec> = [[1.0, 0.0], [0.0, 1.0]];\nprint(put(S, n, at: p));\n",
               "E0900", 4, "`put` needs one position for all or one for each: 3 names, 2 found");
  expect_error("space S { dim: 2, model: elliptic }\nlet n: List<String> = [\"a\", \"b\", \"c\"];\nlet c: Vec = [1.0, 0.0];\n"
               "let r: List<Float> = [0.5, 0.1];\nprint(put(S, n, at: c, radius: r));\n",
               "E0900", 5, "`put` needs one radius for all or one for each: 3 names, 2 found");
  expect_error("space S { dim: 2, model: elliptic }\nlet n: List<String> = [\"a\"];\nlet c: List<Vec> = [[1.0, 0.0]];\nlet r: List<Float> = [-1.0];\n"
               "print(put(S, n, at: c, radius: r));\n",
               "E0900", 5, "a radius must be a finite number of 0 or more");
  expect_error("space S { dim: 3, model: elliptic }\nlet v: Vec = [1.0, 0.0];\nput(S, \"a\", at: v);\n", "E0900", 3,
               "the vector has 2 coordinates, but the space `S` has dim 3");
  expect_error("let o = \"Z\";\nlet r = qreg(2);\nprint(expect(o, r));\n", "E0900", 3, "the observable \"Z\" has 1 letters for 2 qubit(s)");
  expect_error("let o = \"AB\";\nlet r = qreg(2);\nprint(expect(o, r));\n", "E0900", 3, "an observable is a string of the letters I, X, Y and Z");
}

TEST(cov_b_engine, calls_nested_too_deep_through_walks_and_function_values) {
  // A walk calls its function without the check of a call: the 198th nested call walks, and
  // the walk inside the function of that walk goes one deeper than any call may.
  expect_error("def deep(n: Int, s: ParSet<Int>) -> Bool {\n  if (n > 0) { return deep(n - 1, s); }\n"
               "  s.walk(fn(x: Int) -> Bool { s.walk(fn(y: Int) -> Bool { return false; }); return false; });\n  return true;\n}\n"
               "let s: ParSet<Int> = par_set();\ns.add(1);\nprint(deep(198, s));\n",
               "E0900", 0, "calls are nested too deeply");
  expect_out("def deep(n: Int, s: ParSet<Int>) -> Bool {\n  if (n > 0) { return deep(n - 1, s); }\n"
             "  s.walk(fn(x: Int) -> Bool { s.walk(fn(y: Int) -> Bool { return false; }); return false; });\n  return true;\n}\n"
             "let s: ParSet<Int> = par_set();\ns.add(1);\nprint(deep(197, s));\n",
             "true\n");
}

TEST(cov_b_engine, actors_supervisors_and_qubits_in_functions) {
  expect_out("actor A [on_failure: escalate] {\n on Hi() { print(1); } }\nA(\"x\") ! Hi();\n", "1\n");
  expect_out("actor Boss {\n on failure(child, error) { return \"escalate\"; }\n on Go() { }\n}\n"
             "actor W [supervisor: Boss(\"b\")] {\n on Go() { assert(false, \"no\"); }\n}\nW(\"w\") ! Go();\nprint(1);\n",
             "1\n");
  expect_out("def f() with quantum_stochastic { let q = qubit(); h q; let r = q; let m = measure r; print(len(str(m))); }\nf();\n", "1\n");
  expect_out("space S { dim: 2, model: elliptic }\nput(S, \"a\", at: [1.0, 0.0]);\nput(S, \"b\", at: [0.0, 1.0]);\n"
             "let q: List<Vec> = [[1.0, 0.0], [0.0, 1.0]];\nlet all = nearest(S, q, 1);\nprint(all[0][0].name, all[1][0].name);\n",
             "a b\n");
}

TEST(cov_b_engine, saving_and_loading_a_space_with_a_removal) {
  const std::string path = (std::filesystem::temp_directory_path() / "cov_b_remove_save_load.space").string();
  expect_out("space S { dim: 2, model: elliptic }\nspace T { dim: 2, model: elliptic }\ndef main() -> Result<Unit, String> with io, actor_io, approx_route {\n"
             "  put(S, \"a\", at: [1.0, 0.0]);\n  put(S, \"b\", at: [0.0, 1.0]);\n  let p = \"" + path + "\";\n  print(try save(S, p) > 0);\n"
             "  remove(S, \"a\");\n  print(try save(S, p) > 0);\n  print(try load(T, p), size(T));\n  print(load(T, p));\n  return remove_file(p);\n}\n",
             "true\ntrue\n1 1\nErr(`load` needs an empty space: `T` holds 1 entries)\n");
  expect_out("space S { dim: 2, model: elliptic }\ndef main() with io, actor_io { put(S, \"a\", at: [1.0, 0.0]);\n print(save(S, \"/no/such/dir/x.space\")); }\n",
             "Err(cannot create /no/such/dir/x.space.part: No such file or directory)\n");
}

namespace {

/// Copies the space file `from` to `to` record by record, the checksums made anew: with
/// the field's omega0 made negative, or with the first record of names written twice.
void copy_space_file(const std::string& from, const std::string& to, bool bad_field, bool names_twice) {
  spacefile::Reader in;
  std::string why;
  if (!in.open(from, why)) throw std::runtime_error(why);
  spacefile::Writer out;
  if (!out.open(to, true)) throw std::runtime_error(out.why());
  std::uint8_t type = 0;
  std::vector<std::uint8_t> payload;
  bool doubled = false;
  while (in.next(type, payload) == spacefile::Reader::Next::Record) {
    spacefile::Out record;
    std::size_t at = 0;
    if (bad_field && type == spacefile::kField) {
      record.f64(-1.0);
      at = 8;
    }
    for (; at < payload.size(); ++at) record.u8(payload[at]);
    (void)out.record(type, record);
    if (names_twice && type == spacefile::kNames && !doubled) {
      (void)out.record(type, record);
      doubled = true;
    }
  }
  if (!out.close(false)) throw std::runtime_error(out.why());
}

}  // namespace

TEST(cov_b_engine, a_saved_space_that_does_not_fit) {
  const std::string saved = (std::filesystem::temp_directory_path() / "cov_b_fit.space").string();
  const std::string tampered = saved + ".bad";
  expect_out("space S { dim: 2, model: elliptic }\ndef main() with io, actor_io {\n"
             "  put(S, \"a\", at: [1.0, 0.0]);\n  put(S, \"b\", at: [0.0, 1.0]);\n  print(is_ok(save(S, \"" + saved + "\")));\n}\n",
             "true\n");
  const std::string load = "space T { dim: 2, model: elliptic }\ndef main() with io, actor_io, approx_route {\n  print(load(T, \"" + tampered + "\"));\n}\n";
  copy_space_file(saved, tampered, true, false);
  const Outcome field = run(load);
  CHECK_MSG(field.text().find("the saved field does not fit: omega0 and zoom must be positive") != std::string::npos, field.text() << field.errors());
  copy_space_file(saved, tampered, false, true);
  const Outcome names = run(load);
  CHECK_MSG(names.text().find("does not fit: a name or a label used twice") != std::string::npos, names.text() << names.errors());
  std::filesystem::remove(saved);
  std::filesystem::remove(tampered);
}

TEST(cov_b_engine, a_space_saved_into_bytes_loads_from_them) {
  const std::string path = (std::filesystem::temp_directory_path() / "cov_b_bytes.space").string();
  // The same space gives the same bytes; another space loads them and saves the same bytes;
  // the bytes are a space file, and a space file's bytes load.
  expect_out("space S { dim: 2, model: elliptic }\nspace T { dim: 2, model: elliptic }\nspace U { dim: 2, model: elliptic }\nspace V { dim: 2, model: elliptic }\n"
             "def main() -> Result<Unit, String> with io, actor_io, approx_route {\n"
             "  put(S, \"a\", at: [1.0, 0.0]);\n  put(S, \"b\", at: [0.0, 1.0]);\n  remove(S, \"b\");\n  put(S, \"c\", at: [0.6, 0.8]);\n"
             "  let b = save(S);\n  print(len(b) > 0, save(S) == b);\n"
             "  print(try load(T, b), size(T), nearest(T, [0.0, 1.0], 1)[0].name, save(T) == b);\n"
             "  print(load(T, b));\n"
             "  let p = \"" + path + "\";\n  let out = try create(p);\n  try write(out, b);\n  try close(out);\n"
             "  print(try load(U, p), size(U));\n  print(try save(U, p) > 0);\n"
             "  let f = try open(p);\n  let data = try read(f, 1 << 20);\n  try close(f);\n  print(try load(V, data), size(V));\n"
             "  return remove_file(p);\n}\n",
             "true true\n2 2 c true\nErr(`load` needs an empty space: `T` holds 2 entries)\n2 2\ntrue\n2 2\n");
}

TEST(cov_b_engine, bytes_that_are_not_a_whole_saved_space_do_not_load) {
  expect_out("space S { dim: 2, model: elliptic }\nspace T { dim: 2, model: elliptic }\n"
             "def main() with io, actor_io, approx_route {\n"
             "  let none: List<U8> = [];\n  print(load(T, none));\n"
             "  let v2: List<U8> = [67, 70, 83, 80, 65, 67, 69, 0, 2, 0, 0, 0, 0, 0, 0, 0];\n  print(load(T, v2));\n"
             "  let empty: List<U8> = [67, 70, 83, 80, 65, 67, 69, 0, 1, 0, 0, 0, 0, 0, 0, 0];\n  print(load(T, empty));\n"
             "  put(S, \"a\", at: [1.0, 0.0]);\n  var b = save(S);\n"
             "  print(load(T, slice(b, 0, len(b) - 1)));\n"
             "  if (b[30] == 7) { b[30] = 8; } else { b[30] = 7; }\n  print(load(T, b));\n  print(size(T));\n  print(load(S, none));\n}\n",
             "Err(the data is not a saved space)\n"
             "Err(the data is a saved space of version 2; this build reads version 1)\n"
             "Err(the data holds no complete save)\n"
             "Err(the data holds no complete save)\n"
             "Err(the data is damaged: the record at byte 16 does not match its checksum)\n"
             "0\n"
             "Err(the data is not a saved space)\n");
}

TEST(cov_b_engine, bytes_whose_names_do_not_fit_load_nothing) {
  // The bytes are a space file: written out, their names doubled, they are refused whole, and
  // the space loads the good bytes after.
  const std::string saved = (std::filesystem::temp_directory_path() / "cov_b_bytes_fit.space").string();
  const std::string tampered = saved + ".bad";
  expect_out("space S { dim: 2, model: elliptic }\ndef main() -> Result<Unit, String> with io, actor_io {\n"
             "  put(S, \"a\", at: [1.0, 0.0]);\n  put(S, \"b\", at: [0.0, 1.0]);\n  let out = try create(\"" + saved + "\");\n"
             "  try write(out, save(S));\n  return close(out);\n}\n",
             "");
  copy_space_file(saved, tampered, false, true);
  expect_out("space T { dim: 2, model: elliptic }\n"
             "def all(path: String) -> Result<Bytes, String> with io {\n  let f = try open(path);\n  let data = try read(f, 1 << 20);\n"
             "  try close(f);\n  return Ok(data);\n}\n"
             "def main() -> Result<Unit, String> with io, actor_io, approx_route {\n"
             "  print(load(T, try all(\"" + tampered + "\")));\n  print(size(T));\n"
             "  print(load(T, try all(\"" + saved + "\")));\n  print(size(T));\n  return Ok();\n}\n",
             "Err(the data does not fit: a name or a label used twice)\n0\nOk(2)\n2\n");
  std::filesystem::remove(saved);
  std::filesystem::remove(tampered);
}

TEST(cov_b_engine, a_save_to_a_file_after_a_save_into_bytes_is_whole) {
  // Without it the next save would append only what changed since the bytes, and the file
  // would lack what changed between the file's last save and the bytes.
  const std::string path = (std::filesystem::temp_directory_path() / "cov_b_bytes_then_file.space").string();
  expect_out("space S { dim: 2, model: elliptic }\nspace T { dim: 2, model: elliptic }\n"
             "def main() -> Result<Unit, String> with io, actor_io, approx_route {\n"
             "  let p = \"" + path + "\";\n"
             "  put(S, \"a\", at: [1.0, 0.0]);\n  print(try save(S, p) > 0);\n"
             "  put(S, \"b\", at: [0.0, 1.0]);\n  print(len(save(S)) > 0);\n"
             "  print(try save(S, p) > 0);\n  print(try load(T, p), size(T));\n  return remove_file(p);\n}\n",
             "true\ntrue\ntrue\n2 2\n");
}

TEST(cov_b_engine, a_cleared_space_is_as_declared) {
  // Emptied by removals, the labels and what it was go on; cleared, the same
  // steps give the same bytes. An entity woken before is forgotten.
  expect_out("space S { dim: 2, model: elliptic, seed: 3 }\n"
             "def build() -> Bytes with actor_io {\n  put(S, \"a\", at: [1.0, 0.0]);\n  put(S, \"b\", at: [0.0, 1.0]);\n"
             "  return save(S);\n}\n"
             "def main() with actor_io, approx_route {\n  let first = build();\n"
             "  let e = nearest(S, [1.0, 0.0], 1)[0].entity;\n  e ! Set(\"k\", 1);\n  print(await e ? Get(\"k\"));\n"
             "  remove(S, \"a\");\n  remove(S, \"b\");\n  print(size(S), build() == first);\n"
             "  clear(S);\n  print(size(S));\n  print(build() == first);\n  clear(S);\n  clear(S);\n  print(size(S));\n}\n",
             "1\n0 false\n0\ntrue\n0\n");
}

TEST(cov_b_engine, files_the_operating_system_refuses) {
  // A directory opens for reading and refuses to be read; /dev/full takes no bytes.
  expect_out(
      "def main() -> Result<Unit, String> with io {\n"
      "  let dir = try open(\"/tmp\");\n"
      "  print(is_err(read(dir, 16)), is_err(read_line(dir)));\n"
      "  let full = try open_append(\"/dev/full\");\n"
      "  print(is_ok(write(full, \"x\")), is_err(flush(full)));\n"
      "  var big = \"x\";\n"
      "  for i in 0 .. 17 {\n"
      "    big = big + big;\n"
      "  }\n"
      "  print(is_err(write(full, big)));\n"
      "  let ns: List<U8> = [104, 105, 10];\n"
      "  print(is_ok(write(stderr(), ns)));\n"
      "  return flush(stderr());\n"
      "}\n",
      "true true\ntrue true\ntrue\ntrue\n");
}

TEST(cov_b_engine, flushing_stdout_keeps_what_was_printed_and_written_in_order) {
  // A host that takes the lines (each write one of them) has nothing to hand over: flush answers ok, and what was
  // printed and written before it comes before what comes after.
  expect_out(
      "def main() -> Result<Unit, String> with io {\n"
      "  print(\"one\");\n"
      "  try write(stdout(), \"two\");\n"
      "  print(is_ok(flush(stdout())));\n"
      "  print(\"three\");\n"
      "  try write(stdout(), \"four\");\n"
      "  return flush(stdout());\n"
      "}\n",
      "one\ntwo\ntrue\nthree\nfour\n");
}

TEST(cov_b_engine, calls_through_a_function_value_nested_too_deep) {
  const std::string down = "def down(n: Int) -> Int {\n  let g: Fn(Int) -> Int = down;\n  if (n == 0) {\n    return 0;\n  }\n  return g(n - 1) + 1;\n}\n";
  expect_out(down + "print(down(150));\n", "150\n");
  expect_error(down + "print(down(400));\n", "E0900", 6, "calls are nested more than 200 deep");
}

TEST(cov_b_engine, a_restart_without_the_snapshot_forgets_the_stored_state) {
  // With a store, `restore: false` makes a restart begin from the initial state: the
  // stored snapshot is erased.
  const std::string dir = (std::filesystem::temp_directory_path() / "cov_b_erase_store").string();
  std::filesystem::remove_all(dir);
  expect_out("system { store: \"" + dir + "\" }\n"
             "actor C [restore: false] {\n  state n: Int = 0;\n"
             "  on Work(k: Int) -> Int {\n    assert(k >= 0, \"negative\");\n    n = n + k;\n    checkpoint();\n    return n;\n  }\n}\n"
             "let c = C(\"c\");\nprint(await c ? Work(5));\nc ! Work(-1);\nsettle();\nprint(await c ? Work(1));\n",
             "5\n1\n");
  std::filesystem::remove_all(dir);
}

TEST(cov_b_engine, a_stopped_actor_refuses_a_message) {
  expect_error("actor A [on_failure: stop] {\n  on Boom() {\n    fail(\"no\");\n  }\n  on M() { }\n}\n"
               "let a = A(\"a\");\na ! Boom();\nsettle();\na ! M();\n",
               "E0900", 10, "was not accepted");
}

TEST(cov_b_engine, declarations_the_runtime_refuses) {
  // An embedding nobody registered; a gate defined again in a later chunk; a log of
  // messages that cannot be written.
  const Outcome embedding = run("space S { dim: 2, model: elliptic, embedding: nobody }\nprint(1);\n");
  CHECK_MSG(embedding.errors().find("no embedding named `nobody` is registered") != std::string::npos, embedding.errors());
  const Outcome gate = run_chunks({"gate g(a) {\n  h a;\n}\n", "gate g(a) {\n  x a;\n}\n"});
  CHECK_MSG(gate.errors().find("already defined") != std::string::npos, gate.errors());
  EngineOptions wal;
  wal.wal_path = "/dev/null/cov_b.wal";
  const Outcome log = run("print(1);\n", wal);
  CHECK_MSG(!log.ok, log.errors());
}

TEST(cov_b_engine, a_space_of_many_names_saves_them_in_parts) {
  // More than 4096 names: the record of names is written in more than one part.
  const std::string path = (std::filesystem::temp_directory_path() / "cov_b_many.space").string();
  expect_out("space S { dim: 2, model: elliptic }\nspace T { dim: 2, model: elliptic }\ndef main() with io, actor_io, approx_route {\n"
             "  for i in 0 .. 4100 {\n    put(S, \"e\" + str(i), at: [1.0, float(i)]);\n  }\n"
             "  print(is_ok(save(S, \"" + path + "\")));\n  print(load(T, \"" + path + "\"), size(T));\n}\n",
             "true\nOk(4100) 4100\n");
  std::filesystem::remove(path);
}

TEST(cov_b_engine, keys_of_every_kind_keep_the_order_of_their_values) {
  // A parallel map orders its keys by bytes made from each value (par::order_key): a Bool, a
  // list of numbers (a shorter list first where it is the start of a longer), bytes, integers
  // of 128 bits signed and unsigned, and a point of unsigned words in Z order.
  expect_out(R"(struct At {
  x: U64,
  y: U64,
}

let flags: ParMap<Bool, String> = par_map();
flags.put(true, "yes");
flags.put(false, "no");
print(flags);

let lists: ParMap<List<Float>, Int> = par_map();
lists.put([1.0, 2.0], 1);
lists.put([1.0], 2);
lists.put([-0.5, 9.0], 3);
lists.put([], 4);
print(lists.keys_from([], 10));

let raw: ParMap<Bytes, Int> = par_map();
raw.put(bytes("b"), 1);
raw.put(bytes("ab"), 2);
raw.put(bytes("a"), 3);
print(raw.values_from(bytes(""), 10));

let wide: ParMap<I128, Int> = par_map();
wide.put(i128(-5), 1);
wide.put(i128(7), 2);
wide.put(i128(0), 3);
print(wide.values_from(i128(-100), 10));

let uwide: ParMap<U128, Int> = par_map();
uwide.put(u128(9), 1);
uwide.put(u128(1) << 100, 2);
uwide.put(u128(3), 3);
print(uwide.values_from(u128(0), 10));

let words: ParMap<U64, String> = par_map();
let by_point = words.index_z(fn(s) => At(u64(len(s)), u64(len(s)) * u64(2)));
words.put(u64(3), "ccc");
words.put(u64(1), "a");
words.put(u64(2), "bb");
by_point.within(At(u64(1), u64(0)), At(u64(2), u64(9)), fn(k, v) {
  print(k, v);
  return true;
});
print(by_point.keys_from(At(u64(2), u64(0)), 10));
)",
             R"(ParMap{false: no, true: yes}
[[], [-0.5, 9], [1], [1, 2]]
[3, 2, 1]
[1, 3, 2]
[3, 1, 2]
1 a
2 bb
[2, 3]
)");
}
