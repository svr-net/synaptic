// Parts of a space, saved alone and loaded into another (docs/language.md, "Saving and loading"): what is refused, by the checker, by
// `load` and by `clear`, and bytes that say something else than a save wrote. What parts do when all is well is in
// tests/native/space_parts.synaptic and space_part_search.synaptic, compiled and in the interpreter.
#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "synaptic/engine.hpp"
#include "synaptic/geometry.hpp"
#include "synaptic/math.hpp"
#include "synaptic/space_file.hpp"
#include "test_framework.hpp"

using namespace synaptic;

namespace {

struct Ran {
  bool ok = false;
  std::string printed;
  std::string errors;  ///< the code and the message of each
};

Ran run(const std::string& program) {
  Ran out;
  SpinWord word;
  EngineOptions options;
  options.out = [&](std::string_view line) {
    const SpinHold hold(word);
    out.printed += std::string(line) + "\n";
  };
  std::vector<Diagnostic> diagnostics;
  {
    Engine engine(std::move(options));
    out.ok = engine.run(program, diagnostics);
  }
  for (const Diagnostic& d : diagnostics) out.errors += d.code + ": " + d.message + "\n";
  return out;
}

void prints(const std::string& program, const std::string& want) {
  const Ran ran = run(program);
  CHECK_EQ(ran.errors, std::string());
  CHECK_EQ(ran.printed, want);
}

void refused(const std::string& program, const std::string& code, const std::string& says) {
  const Ran ran = run(program);
  CHECK(!ran.ok);
  const bool said = ran.errors.rfind(code, 0) == 0 && ran.errors.find(says) != std::string::npos;
  if (!said) std::fprintf(stderr, "expected %s: %s, got %s\n", code.c_str(), says.c_str(), ran.errors.c_str());
  CHECK(said);
}

const std::string kZoo =
    "space Zoo { dim: 4, seed: 1 }\nput(Zoo, \"animals\", radius: 0.4);\nput(Zoo, [\"owl\", \"fox\"], in: \"animals\");\n"
    "put(Zoo, \"food\", at: [0.0, 1.0, 0.0, 0.0], radius: 0.4);\nput(Zoo, \"seeds\", in: \"food\");\nlink(Zoo, \"owl\", \"eats\", \"seeds\");\n";

using spacefile::PartEntry;

/// A part of a space of dim 3 as `save` writes one, but of whatever entries are given.
struct Made {
  std::vector<std::string> names;
  std::vector<std::string> outside;
  std::vector<std::string> tags;
  std::vector<PartEntry> entries;
  std::uint64_t links = 0;
  std::vector<std::uint8_t> behind;  ///< after all that belongs there

  std::vector<std::uint8_t> bytes() const {
    spacefile::Out settings;
    settings.u32(3);
    spacefile::Out part;
    for (const std::vector<std::string>* some : {&names, &outside, &tags}) {
      part.var(some->size());
      for (const std::string& text : *some) {
        part.var(text.size());
        for (const char c : text) part.u8(static_cast<std::uint8_t>(c));
      }
    }
    part.var(links);
    for (std::size_t i = 0; i < entries.size(); ++i) spacefile::write_entry(part, static_cast<std::uint32_t>(i), entries[i]);
    part.raw(behind);
    return recorded(settings.bytes(), part.bytes());
  }
  static std::vector<std::uint8_t> recorded(const std::vector<std::uint8_t>& settings, const std::vector<std::uint8_t>& part) {
    spacefile::Out first, second, commit;
    first.raw(settings);
    second.raw(part);
    commit.u64(7);
    spacefile::Writer w;
    w.open_memory(true);
    CHECK(w.record(spacefile::kSettings, first) && w.record(spacefile::kPart, second) && w.record(spacefile::kCommit, commit));
    return w.take();
  }
};

PartEntry sphere(const Vec& at, double radius) {
  PartEntry e;
  e.grade = 4;
  e.radius = radius;
  e.place = at;
  return e;
}

PartEntry::Meet holds(std::uint32_t with) { return PartEntry::Meet{with, static_cast<std::uint8_t>(Meet::Holds)}; }

/// A sphere with two points in it, the second placed by its name, and a link from it to the first.
Made small() {
  Made m;
  m.names = {"ball", "a", "b"};
  m.tags = {"near", "red"};
  m.entries.push_back(sphere({1.0, 0.0, 0.0}, 0.5));
  m.entries[0].meets = {holds(1), holds(2)};
  PartEntry a;
  a.grade = 1;
  a.place = {0.99, 0.1, 0.0};
  a.meets = {PartEntry::Meet{0, 1}};
  a.tags = {1};
  a.in = {PartEntry::Link{0, 2}};
  m.entries.push_back(a);
  PartEntry b;
  b.grade = 1;
  b.by_name = true;
  b.meets = {PartEntry::Meet{0, 1}};
  b.out = {PartEntry::Link{0, 1}};
  m.entries.push_back(b);
  m.links = 1;
  return m;
}

/// What read_part says is wrong with the bytes; "" for nothing.
std::string wrong_with(const std::vector<std::uint8_t>& bytes) {
  try {
    (void)spacefile::read_part(bytes);
  } catch (const std::runtime_error& e) {
    return e.what();
  }
  return "";
}

EcHnsw index_of(std::size_t dim) {
  Space s;
  s.manifold.dim = dim;
  s.manifold.model = Model::Spherical;
  return EcHnsw(s, HnswParams{});
}

}  // namespace

TEST(parts, what_a_program_may_not_ask_is_refused) {
  refused(kZoo + "print(save(Zoo, in: \"owl\"));\n", "E0900", "`owl` is no part of its own: it lies in something itself");
  refused(kZoo + "print(save(Zoo, in: \"dodo\"));\n", "E0900", "holds no entity named \"dodo\"");
  refused(kZoo + "print(save(Zoo, in: 5));\n", "E0302", "the thing whose part is saved");
  refused(kZoo + "clear(Zoo, keep: \"food\");\n", "E0900", "`clear` keeps parts that were loaded, and one of those named was not");
  refused(kZoo + "clear(Zoo, keep: 3);\n", "E0302", "the parts that stay");
  refused(kZoo + "let food = save(Zoo, in: \"food\");\nlet animals = save(Zoo, in: \"animals\");\nclear(Zoo);\nprint(load(Zoo, food), load(Zoo, animals));\n"
                 "clear(Zoo, keep: \"animals\");\n",
          "E0900", "`clear` cannot keep `animals` alone: a link of it leads to `seeds`");
  prints(kZoo + "space Flat { dim: 3 }\nspace Full { dim: 4, seed: 1 }\nlet food = save(Zoo, in: \"food\");\n"
                "print(load(Flat, food));\nprint(load(Zoo, food));\nprint(load(Full, save(Zoo, in: \"animals\")));\n"
                "put(Full, \"stone\", at: [0.0, 1.0, 0.0, 0.0], radius: 0.1);\nprint(load(Full, food), size(Full));\n"
                "remove(Full, \"stone\");\nprint(load(Full, food), size(Full));\n",
         "Err(the part holds a space of dim 4, model spherical, kappa 1, metric midpoint; `Flat` is declared with dim 3, model spherical, kappa 1, metric midpoint)\nErr(the part holds `food`, and so does `Zoo` already)\n"
         "Err(a link of the part leads to `seeds`, which `Full` does not hold)\n"
         "Err(there is no room for `food` where it lay: something is there already) 1\nOk(2) 2\n");
  // `fixed S` is asked for what a part says of a thing by its name, and no more.
  refused("space S;\ndef f() -> Int { return size(fixed S); }\n", "E0300", "of `fixed S` only `grade`, `tags` and the links of entries named are asked");
  refused("space S;\ndef f() -> List<List<String>> { return match all (in \"a\") -[]-> () in fixed S; }\n", "E0300", "of `fixed S` only");
  refused("space S;\ndef f() -> List<List<String>> { return match all () -[]-> () in fixed S; }\n", "E0300", "of `fixed S` only");
}

TEST(parts, a_kept_function_does_nothing_else_and_is_asked_by_plain_values) {
  refused("kept def f(x: Int) -> Int with io { print(x); return x; }\n", "E0331", "a `kept def` gives what its arguments say and does nothing else, and `f` has the effect io");
  refused("kept def f(x: Float) -> Float { return x; }\n", "E0331", "a `kept def` is asked by strings, whole numbers and Bools, and `x` is Float");
  refused("kept def f(inout x: Int) -> Int { return x; }\n", "E0331", "and `x` is `inout`");
  refused("kept def f(xs: List<Int>) -> Int { return len(xs); }\n", "E0331", "and `xs` is List<Int>");
  refused("kept def f<T>(x: T) -> T { return x; }\n", "E0331", "a `kept def` takes no type parameters, no spaces and no functions");
  refused("kept def f(x: Int) -> Int { print(x); return x; }\n", "E0331", "and `f` prints");
  refused("def g(x: Int) -> Int { print(x); return x; }\nkept def f(x: Int) -> Int { return g(x); }\n", "E0331", "and `f` prints (in `g`, which it calls)");
  prints("kept def f(x: Int, s: String, b: Bool) -> String { return s + str(x) + str(b); }\nprint(f(1, \"a\", true), f(1, \"a\", true));\n", "a1true a1true\n");
}

TEST(parts, bytes_that_say_something_impossible_are_refused) {
  CHECK_EQ(wrong_with(small().bytes()), std::string());
  const auto says = [](const Made& m, const std::string& why) { CHECK_EQ(wrong_with(m.bytes()), "the part does not fit: " + why); };
  Made m = small();
  m.names[2] = "a";
  says(m, "a name it holds twice");
  m = small();
  m.links = 2;
  says(m, "a record that says another number of entries or links than it has");
  m = small();
  m.behind = {1};
  says(m, "a record that says another number of entries or links than it has");
  says(Made{}, "it holds nothing");
  m = small();
  m.entries[1].grade = 5;
  says(m, "a grade out of range");
  m = small();
  m.entries[0].radius = std::numeric_limits<double>::infinity();
  says(m, "a number that is not finite");
  m = small();
  m.entries[1].tags = {2};
  says(m, "a tag it does not name");
  m = small();
  m.entries[2].out[0].tag = 9;
  says(m, "a label it does not name");
  m = small();
  m.entries[2].out[0].end = 3;
  says(m, "it names an entry it does not hold");
  m = small();
  m.entries[1].meets[0].how = 9;
  says(m, "a meet out of range");
  m = small();
  m.entries[2].meets[0] = PartEntry::Meet{2, 1};
  says(m, "an entry without a place");
  m = small();
  m.entries[1].grade = 2;
  m.entries[1].through = {0, 2};
  m.entries[1].shape = {1.0};
  says(m, "a shape without its geometry");
}

TEST(parts, a_part_that_was_changed_is_refused_or_does_no_harm) {
  // Every byte of a part in turn is another, with the checksum that goes with it: read_part or load_part refuses it, and the index
  // holds nothing, or it holds what the part says now, and is searched.
  const std::vector<std::uint8_t> whole = small().bytes();
  spacefile::Reader in;
  std::string why;
  CHECK(in.open_memory(whole.data(), whole.size(), why));
  std::uint8_t type = 0;
  std::vector<std::uint8_t> settings, part;
  CHECK(in.next(type, settings) == spacefile::Reader::Next::Record && in.next(type, part) == spacefile::Reader::Next::Record);
  std::size_t taken = 0;
  std::size_t not_taken = 0;
  for (std::size_t at = 0; at < part.size(); ++at) {
    for (const int by : {1, 2, 64, 128, 255}) {
      std::vector<std::uint8_t> other = part;
      other[at] = static_cast<std::uint8_t>(other[at] ^ by);
      EcHnsw index = index_of(3);
      try {
        const std::shared_ptr<const spacefile::Part> read = spacefile::read_part(Made::recorded(settings, other));
        if (!read->outside.empty()) continue;  // the engine finds these by their names
        index.load_part(read, 0, {});
        ++taken;
      } catch (const std::exception&) {
        ++not_taken;
        CHECK_EQ(index.size(), std::size_t{0});
        continue;
      }
      for (std::uint32_t i = 0; i < 3; ++i) (void)index.nearest(static_cast<Label>(i), EcHnsw::Wanted{.k = 2});
    }
  }
  CHECK(taken > 0);
  CHECK(not_taken > 0);
  // Cut anywhere, it is no save.
  for (std::size_t n = 0; n < whole.size(); ++n) CHECK(!wrong_with({whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(n)}).empty());
  // It is saved once, so nothing may follow it: a byte, or what would be a save after it.
  std::vector<std::uint8_t> longer = whole;
  longer.push_back(120);
  CHECK_EQ(wrong_with(longer), std::string("the part is damaged: something follows its end"));
  longer.pop_back();
  longer.insert(longer.end(), whole.begin() + spacefile::kHeaderBytes, whole.end());
  CHECK_EQ(wrong_with(longer), std::string("the part is damaged: something follows its end"));
}

TEST(parts, a_file_that_cannot_be_written_or_holds_no_part_is_said) {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / "synaptic_parts_folder";
  std::filesystem::create_directories(folder / "taken");
  CHECK_EQ(spacefile::write_file((folder / "x").string(), {1, 2, 3}), std::string());
  CHECK(spacefile::part_in((folder / "x").string()).empty());
  CHECK(spacefile::part_in((folder / "none").string()).empty());
  CHECK(spacefile::write_file((folder / "none" / "x").string(), {1}).find("cannot write ") == 0);
  std::filesystem::create_directories(folder / "taken" / "in");
  CHECK(spacefile::write_file((folder / "taken").string(), {1}).find("cannot rename ") == 0);
  std::filesystem::remove_all(folder);
}

TEST(parts, a_part_among_entries_with_a_limit_on_memory_or_a_metric_of_the_program) {
  // Where links cannot be made for many at once, each entry of a part is linked as it comes.
  const std::shared_ptr<const spacefile::Part> part = spacefile::read_part(small().bytes());
  EcHnsw index = index_of(3);
  index.set_memory(1 << 20);
  (void)index.insert_point(9, {0.0, 0.0, 1.0});
  index.load_part(part, 0, {});
  std::string why;
  CHECK(index.check_invariants(&why));
  CHECK_EQ(why, std::string());
  CHECK_EQ(index.size(), std::size_t{4});
  EcHnsw flat = index_of(4);
  CHECK_THROWS(flat.load_part(part, 0, {}));
  CHECK_EQ(index.nearest(Vec{1.0, 0.1, 0.0}, EcHnsw::Wanted{.k = 1, .grade = Grade::Point})[0].label, Label{1});
}

namespace {

/// A sphere of many points with links and tags among them, saved as a part. Its labels run from `first`.
std::shared_ptr<const spacefile::Part> ball_of(const std::string& name, const Vec& centre, std::size_t points, Label first, std::uint64_t seed) {
  EcHnsw index = index_of(centre.size());
  Rng rng(seed);
  std::vector<std::string> names = {name};
  (void)index.insert_sphere(first, centre, 0.5, {"holder"});
  for (Label i = 1; i <= points; ++i) {
    names.push_back(name + std::to_string(i));
    Vec at = centre;
    for (double& x : at) x += 0.2 * rng.uniform() - 0.1;
    index.put(first + i, at, {first}, {i % 3 == 0 ? "third" : "other", "of " + name});
  }
  for (Label i = 1; i < points; ++i) index.insert_edge(first + i, first + 1 + (i * 7) % points, i % 2 == 0 ? "even" : "odd");
  std::vector<std::string_view> views(names.begin(), names.end());
  spacefile::Out settings, part;
  settings.u32(static_cast<std::uint32_t>(centre.size()));
  index.save_part(index.part_of(first), views, {}, part);
  return spacefile::read_part(Made::recorded(settings.bytes(), part.bytes()));
}

/// Things of a program beside two parts whose labels end at `last`: spheres, points in them and in the parts' spheres, links to one
/// another and to what is in the parts, tags of its own and tags the parts have, and some of it removed again.
void put_more(EcHnsw& index, Label last, std::uint64_t seed) {
  Rng rng(seed);
  const auto some = [&](Label below) { return 1 + static_cast<Label>(rng.uniform() * static_cast<double>(below)) % below; };
  const auto anywhere = [&] {
    Vec v(8);
    for (double& x : v) x = rng.normal();
    return v;
  };
  Label next = last + 1;
  std::vector<Label> held = {1};
  for (int k = 0; k < 6; ++k) {
    Vec at(8);
    at[4 + static_cast<std::size_t>(k) % 4] = k < 4 ? 1.0 : -1.0;
    (void)index.insert_sphere(next, at, 0.3, {"world"});
    held.push_back(next++);
  }
  std::vector<Label> made;
  for (int k = 0; k < 200; ++k) {
    index.put(next, anywhere(), {held[some(held.size()) - 1]}, {k % 5 == 0 ? "third" : "its own", "n" + std::to_string(k % 17)});
    made.push_back(next++);
  }
  for (int k = 0; k < 300; ++k) {
    const Label from = made[some(made.size()) - 1];
    const Label to = k % 3 == 0 ? some(last) : made[some(made.size()) - 1];
    const std::string tag = k % 4 == 0 ? "even" : "says " + std::to_string(k % 11);
    if (k % 2 == 0) index.insert_edge(from, to, tag);
    if (k % 2 != 0) index.insert_edge(to, from, tag);
  }
  (void)index.insert_pair(next, made[0], made[1], {"pair"});
  ++next;
  (void)index.insert_circle(next, made[2], made[3], made[4], {"ring"});
  ++next;
  for (int k = 0; k < 20; ++k) (void)index.remove(made[some(made.size()) - 1]);
}

/// All an index says of its entries and of what is near some places, as text.
std::string all_of(EcHnsw& index, Label last) {
  std::string out = std::to_string(index.size()) + " " + std::to_string(index.edge_count()) + "\n";
  const auto hits = [&](const std::vector<Hit>& found) {
    for (const Hit& h : found) out += " " + std::to_string(h.label) + "@" + std::to_string(h.dist);
    out += "\n";
  };
  for (Label label = 1; label <= last; ++label) {
    if (!index.contains(label)) continue;
    Vec at;
    (void)index.point_of(label, at);
    out += std::to_string(label) + ":";
    for (const double x : at) out += " " + std::to_string(x);
    std::vector<std::string> tags = index.tags_of(label);
    std::sort(tags.begin(), tags.end());
    for (const std::string& tag : tags) out += " " + tag;
    out += " " + std::to_string(index.radius_of(label));
    hits(index.over(label));
    if (label % 50 == 1) hits(index.under(label));
  }
  EcHnsw::Stop any;
  for (const std::string tag : {"", "even", "odd", "says 3"}) {
    EcHnsw::Arrow arrow;
    if (!tag.empty()) arrow.any = false;
    if (!tag.empty()) arrow.tags = {tag};
    std::vector<std::string> lines;
    for (const EcHnsw::Walked& w : index.every(any, {arrow}, any)) {
      lines.push_back(std::to_string(w.edge.from) + " " + std::string(index.tag_name(w.edge.tag)) + " " + std::to_string(w.edge.to));
    }
    std::sort(lines.begin(), lines.end());
    out += tag + ":";
    for (const std::string& line : lines) out += " " + line + ";";
    out += "\n";
  }
  Rng rng(5);
  for (int k = 0; k < 40; ++k) {
    Vec q(8);
    for (double& x : q) x = rng.normal();
    hits(index.nearest(q, EcHnsw::Wanted{.k = 5, .exact = k % 2 == 0}));
    hits(index.nearest(q, EcHnsw::Wanted{.k = 5, .tag = "third"}));
  }
  return out;
}

}  // namespace

TEST(parts, an_index_that_keeps_its_parts_is_as_one_that_loads_them_again) {
  const std::shared_ptr<const spacefile::Part> a = ball_of("a", {1, 0, 0, 0, 0, 0, 0, 0}, 700, 1, 3);
  const std::shared_ptr<const spacefile::Part> b = ball_of("b", {0, 1, 0, 0, 0, 0, 0, 0}, 300, 1, 4);
  const Label last = 1002;  // of the parts
  const auto loaded = [&] {
    Space s;
    s.manifold.dim = 8;
    s.manifold.model = Model::Spherical;
    auto index = std::make_unique<EcHnsw>(s, HnswParams{});
    index->load_part(a, 1, {});
    index->load_part(b, 702, {});
    return index;
  };
  const std::unique_ptr<EcHnsw> kept = loaded();
  CHECK_EQ(kept->last_label(), last);
  for (std::uint64_t round = 0; round < 6; ++round) {
    CHECK(kept->keep_parts(2));  // also when there is nothing more
    put_more(*kept, last, 10 + round);
    if (round % 2 == 0) (void)all_of(*kept, last + 300);  // the lists that asking makes, and the links between near neighbours
    if (round == 3) {  // links that are half made are gone on with
      int steps = 0;
      CHECK(!kept->link_some(2, [&steps] { return ++steps < 4; }));
    }
    CHECK(kept->keep_parts(2));
    std::string why;
    CHECK(kept->check_invariants(&why));
    CHECK_EQ(why, std::string());
    CHECK_EQ(kept->last_label(), last);
    CHECK_EQ(kept->size(), std::size_t{1002});
    const std::unique_ptr<EcHnsw> fresh = loaded();
    if (round % 2 == 1) {  // empty but for the parts, else with things of the next program
      put_more(*kept, last, 50 + round);
      put_more(*fresh, last, 50 + round);
    }
    CHECK(kept->link_some(2, [] { return true; }));
    CHECK(fresh->link_some(2, [] { return true; }));
    CHECK(all_of(*kept, last + 300) == all_of(*fresh, last + 300));
  }
  // What was changed in a part itself is not undone: such an index is to be made anew.
  const auto changed = [&](const std::function<void(EcHnsw&)>& change) {
    const std::unique_ptr<EcHnsw> index = loaded();
    change(*index);
    CHECK(!index->keep_parts(2));
    CHECK(index->check_invariants());
  };
  changed([](EcHnsw& x) { (void)x.add_tag(5, "new"); });
  changed([](EcHnsw& x) { CHECK(x.remove_tag(4, "third")); });
  changed([](EcHnsw& x) { (void)x.remove(9); });
  changed([](EcHnsw& x) { x.insert_edge(5, 9, "new"); });
  changed([](EcHnsw& x) { (void)x.insert_edges({5, 6}, {9, 10}, {"new", "new"}, 1); });
  changed([](EcHnsw& x) { CHECK_EQ(x.remove_edge(2, 9, "odd"), std::size_t{1}); });
  changed([](EcHnsw& x) { (void)x.insert_sphere(2000, {1, 0, 0, 0, 0, 0, 0, 0}, 0.4); });  // holds points of a part
  changed([](EcHnsw& x) { x.set_field(ConformalField(2.0)); });
  changed([](EcHnsw& x) { x.put(5, {0, 1, 0, 0, 0, 0, 0, 0}, {702}); });  // a point of one part, in the other as well
  // Nor is it one that holds other parts than said, had something before them, or none.
  CHECK(!loaded()->keep_parts(1));
  CHECK(!index_of(8).keep_parts(0));
  EcHnsw after = index_of(8);
  (void)after.insert_point(5000, {0, 0, 0, 0, 1, 0, 0, 0});
  after.load_part(a, 5001, {});
  CHECK(!after.keep_parts(1));
}

TEST(parts, a_tag_with_spheres_of_its_own_goes_on_without_what_came_after_the_parts) {
  Vec centre(24);
  centre[0] = 1;
  const std::shared_ptr<const spacefile::Part> a = ball_of("a", centre, 7000, 1, 3);
  const auto loaded = [&] {
    Space s;
    s.manifold.dim = 24;
    s.manifold.model = Model::Spherical;
    auto index = std::make_unique<EcHnsw>(s, HnswParams{});
    index->load_part(a, 1, {});
    return index;
  };
  const auto added = [](EcHnsw& index) {  // beside the part, with a tag of the part and one of its own
    Rng rng(8);
    for (Label i = 0; i < 6000; ++i) {
      Vec at(24);
      for (double& x : at) x = rng.normal();
      index.put(10000 + i, at, {}, i % 2 == 0 ? std::vector<std::string>{"third", "mine"} : std::vector<std::string>{"rest"});
    }
  };
  const auto ask = [](EcHnsw& index, const std::string& tag, int times) {
    std::size_t own = 0;
    std::size_t right = 0;
    Rng rng(9);
    for (int k = 0; k < times; ++k) {
      Vec q(24);
      for (double& x : q) x = rng.normal();
      SearchStats stats;
      const auto found = index.nearest(q, {.k = 5, .tag = tag}, &stats);
      own += std::any_of(stats.channels.begin(), stats.channels.end(), [](const auto& c) { return c.of_tag; }) ? 1 : 0;
      const auto truly = index.nearest(q, {.k = 5, .tag = tag, .exact = true});
      for (const Hit& h : found) right += std::any_of(truly.begin(), truly.end(), [&](const Hit& t) { return t.label == h.label; }) ? 1 : 0;
      CHECK_EQ(found.size(), truly.size());
    }
    CHECK(right * 100 >= static_cast<std::size_t>(times) * 5 * 97);
    return own;
  };
  const std::unique_ptr<EcHnsw> index = loaded();
  CHECK(index->keep_parts(1));
  added(*index);
  (void)ask(*index, "third", 800);
  (void)ask(*index, "mine", 500);
  CHECK(ask(*index, "mine", 50) > 0);
  CHECK(ask(*index, "third", 50) > 0);
  CHECK(index->keep_parts(1));
  CHECK_EQ(index->size(), std::size_t{7001});
  CHECK(index->nearest(centre, {.k = 5, .tag = "mine"}).empty());
  (void)ask(*index, "third", 50);
  // And when it is saved whole, the part is a part no more.
  added(*index);
  (void)ask(*index, "third", 800);
  spacefile::Writer writer;
  writer.open_memory(true);
  CHECK(index->save_records(writer, true));
  (void)ask(*index, "third", 50);
  std::string why;
  CHECK(index->check_invariants(&why));
  CHECK_EQ(why, std::string());
}

TEST(parts, what_is_placed_by_its_name_is_placed_a_block_at_a_time) {
  // A distance asked of a GPU alone takes as long as thousands together.
  Made many;
  many.names = {"ball"};
  many.entries.push_back(sphere({1.0, 0.0, 0.0}, 0.5));
  constexpr std::uint32_t kMany = 3000;
  for (std::uint32_t i = 1; i <= kMany; ++i) {
    many.names.push_back("n" + std::to_string(i));
    many.entries[0].meets.push_back(holds(i));
    PartEntry e;
    e.grade = 1;
    e.by_name = i % 3 != 0;
    if (!e.by_name) e.place = {0.99, 0.1, 0.0};
    e.meets = {PartEntry::Meet{0, 1}};
    many.entries.push_back(e);
  }
  const std::shared_ptr<const spacefile::Part> part = spacefile::read_part(many.bytes());
  static std::atomic<std::size_t> asked{0};
  synaptic_math_vtable declines{};
  declines.run = [](void*, const synaptic_math_kernel*, double*) {
    ++asked;
    return 0;
  };
  CHECK_EQ(synaptic_register_math("counts_for_parts", &declines, nullptr), 1);
  Space s;
  s.manifold.dim = 3;
  s.manifold.model = Model::Spherical;
  s.manifold.backend = math::find_backend("counts_for_parts", nullptr);
  EcHnsw counted(s, HnswParams{});
  counted.load_part(part, 0, {});
  EcHnsw plain = index_of(3);
  plain.load_part(part, 0, {});
  std::size_t alike = 0;
  for (Label label = 0; label <= kMany; ++label) {
    Vec here;
    Vec there;
    CHECK(counted.point_of(label, here) && plain.point_of(label, there));
    alike += here == there ? 1 : 0;
  }
  CHECK_EQ(alike, std::size_t{kMany} + 1);
  CHECK(asked.load() > 0);
  CHECK(asked.load() < kMany / 20);
}
