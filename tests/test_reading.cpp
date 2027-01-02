// Reading a text into a space (docs/language.md, "Reading a text"), and what it is made of: functions that take a space, and files
// imported for one file alone. tests/native/read_into.synaptic reads the same way compiled and in the interpreter.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "synaptic/ast.hpp"
#include "synaptic/engine.hpp"
#include "test_framework.hpp"

using namespace synaptic;

namespace {

struct Ran {
  bool ok = false;
  std::string printed;
  std::string errors;  ///< the code and the message of each
};

using Files = std::map<std::string, std::string>;

Ran run(const Files& disk) {
  const FileReader read = [&disk](const std::string& path, std::string& text) {
    const auto found = disk.find(path);
    if (found == disk.end()) return false;
    text = found->second;
    return true;
  };
  Ran out;
  SourceSet sources;
  std::vector<Diagnostic> diagnostics;
  SpinWord word;
  EngineOptions options;
  options.out = [&](std::string_view line) {
    const SpinHold hold(word);
    out.printed += std::string(line) + "\n";
  };
  auto program = load_program("main.synaptic", read, sources, diagnostics);
  if (diagnostics.empty()) {
    Engine engine(std::move(options));
    out.ok = engine.run(std::move(program), diagnostics);
  }
  for (const Diagnostic& d : diagnostics) out.errors += d.code + ": " + d.message + "\n";
  return out;
}

Ran run(const std::string& program) { return run(Files{{"main.synaptic", program}}); }

void prints(const Files& disk, const std::string& want) {
  const Ran ran = run(disk);
  CHECK_EQ(ran.errors, std::string());
  CHECK_EQ(ran.printed, want);
}

void prints(const std::string& program, const std::string& want) { prints(Files{{"main.synaptic", program}}, want); }

void refused(const Files& disk, const std::string& code, const std::string& says) {
  const Ran ran = run(disk);
  CHECK(!ran.ok);
  CHECK_MSG(ran.errors.find(code + ": ") != std::string::npos && ran.errors.find(says) != std::string::npos,
            "expected " << code << ": " << says << ", got " << ran.errors);
}

void refused(const std::string& program, const std::string& code, const std::string& says) {
  refused(Files{{"main.synaptic", program}}, code, says);
}

/// A file of `text`, gone with the test.
struct Text {
  std::filesystem::path path;
  Text(const std::string& name, const std::string& text) : path(std::filesystem::temp_directory_path() / ("synaptic_" + name)) {
    std::ofstream(path, std::ios::binary) << text;
  }
  ~Text() {
    std::error_code ec;
    std::filesystem::remove(path, ec);
  }
  Text(const Text&) = delete;
  Text& operator=(const Text&) = delete;
  std::string quoted() const { return "\"" + path.generic_string() + "\""; }
};

const std::string kNames = "def names(S: Space, hits: List<Hit<S>>) -> List<String> {\n  var out: List<String> = [];\n"
                           "  for h in hits {\n    out.append(h.name);\n  }\n  return out;\n}\n";

}  // namespace

// --- a function that takes a space ----------------------------------------------------------

TEST(space_functions, a_function_works_on_the_space_it_is_called_with) {
  prints("space Zoo;\nspace Shop { dim: 4 }\n" + kNames +
             "def fill(S: Space, things: List<String>, holder: String) -> Int with actor_io {\n  put(S, holder);\n"
             "  put(S, things, in: holder);\n  link(S, things[0], \"likes\", things[1]);\n  return size(S);\n}\n"
             "def liked(S: Space, a: String) -> List<List<List<String>>> with actor_io {\n  return match (a) -[\"likes\"]-> () in S;\n}\n"
             "def both(A: Space, B: Space) -> Int with actor_io {\n  return size(A) * 10 + size(B);\n}\n"
             "print(fill(Zoo, [\"dog\", \"cat\"], \"animal\"), fill(Shop, [\"cage\", \"lead\", \"bowl\"], \"for sale\"));\n"
             "print(names(Zoo, over(Zoo, \"dog\")), len(under(Shop, \"for sale\")));\n"
             "print(liked(Zoo, \"dog\"), liked(Shop, \"cage\"), both(Zoo, Shop), both(Shop, Zoo));\n",
         "3 4\n[animal] 3\n[[[dog, likes, cat, ->]]] [[[cage, likes, lead, ->]]] 34 43\n");
}

TEST(space_functions, a_space_goes_with_other_parameters_and_on_to_another_function) {
  prints("space Zoo;\ndef put_all<T>(S: Space, xs: List<T>, inout done: Int, name: Fn(T) -> String) with actor_io {\n"
         "  for x in xs {\n    put(S, name(x));\n    done += 1;\n  }\n}\n"
         "def twice(S: Space, xs: List<Int>, inout done: Int) with actor_io {\n  put_all(S, xs, inout done, fn(x) => \"a\" + str(x));\n"
         "  put_all(S, xs, inout done, fn(x) => \"b\" + str(x));\n}\n"
         "var done = 0;\ntwice(Zoo, [1, 2, 3], inout done);\nprint(done, size(Zoo));\n",
         "6 6\n");
}

TEST(space_functions, a_function_of_types_named_as_a_call_of_a_space_leaves_that_call_alone) {
  prints("def remove<T>(xs: List<T>, i: Int) -> List<T> {\n  return xs;\n}\nspace Zoo;\nput(Zoo, [\"dog\", \"cat\"]);\nprint(remove([1, 2], 1), remove(Zoo, \"dog\"), size(Zoo));\n",
         "[1, 2] 1 1\n");
}

TEST(space_functions, what_is_no_space_is_refused) {
  const std::string start = "space Zoo;\ndef g(S: Space) with actor_io {\n  put(S, \"x\");\n}\n";
  refused(start + "let x = 3;\ng(x);\n", "E0302", "takes a space by its name");
  refused(start + "g(\"Zoo\");\n", "E0302", "takes a space by its name");
  refused(start + "let s: Space = Zoo;\n", "E0302", "a space is not a value");
  refused(start + "def h(xs: List<Space>) {\n}\n", "E0302", "a space is not a value");
  // The body is checked where it is written, called or not.
  refused("def f(S: Space, n: Int) with actor_io {\n  put(S, n);\n}\n", "E0302", "");
  // The names of the space's own calls are the space's, and the type's name is the language's.
  refused("def put(S: Space, n: Int) with actor_io {\n  clear(S);\n}\n", "E0305", "put");
  refused("struct Space {\n  n: Int,\n}\n", "E0305", "Space");
}

// --- a file imported for one file alone -------------------------------------------------------

TEST(private_imports, a_file_uses_what_the_file_that_imports_it_does_not_see) {
  const Files disk = {
      {"main.synaptic", "import \"area.synaptic\";\ndef half(x: Float) -> Float {\n  return x / 4.0;\n}\nprint(area(3.0), half(8.0));\n"},
      {"area.synaptic", "private import \"help.synaptic\";\ndef area(r: Float) -> Float {\n  let b = Box(half(r), half(r));\n  return b.size() * SCALE;\n}\n"},
      {"help.synaptic", "const SCALE = 100.0;\nstruct Box {\n  w: Float,\n  h: Float,\n}\ndef half(x: Float) -> Float {\n  return x / 2.0;\n}\n"
                        "def Box.size(b: Box) -> Float {\n  return b.w * b.h;\n}\n"},
  };
  prints(disk, "225 2\n");
  Files uses = disk;
  uses["main.synaptic"] = "import \"area.synaptic\";\nprint(SCALE);\n";
  refused(uses, "E0300", "SCALE");
  uses["main.synaptic"] = "import \"area.synaptic\";\nprint(Box(1.0, 2.0));\n";
  refused(uses, "E0300", "Box");
}

TEST(private_imports, a_file_may_give_functions_to_the_types_of_one_it_imports_for_itself) {
  prints(Files{{"main.synaptic", "import \"b.synaptic\";\nprint(grown(2));\n"},
               {"b.synaptic", "private import \"a.synaptic\";\ndef Box.twice(b: Box) -> Int {\n  return b.n * 2;\n}\n"
                              "def grown(n: Int) -> Int {\n  return Box(n).twice() + ONE;\n}\n"},
               {"a.synaptic", "const ONE = 1;\nstruct Box {\n  n: Int,\n}\n"}},
         "5\n");
}

TEST(private_imports, its_own_declaration_stands_and_two_files_that_offer_one_name_clash) {
  const std::string a = "def f() -> Int {\n  return 1;\n}\n", b = "def f() -> Int {\n  return 2;\n}\n";
  prints(Files{{"main.synaptic", "private import \"a.synaptic\";\ndef f() -> Int {\n  return 3;\n}\nprint(f());\n"}, {"a.synaptic", a}}, "3\n");
  refused(Files{{"main.synaptic", "private import \"a.synaptic\";\nprivate import \"b.synaptic\";\nprint(f());\n"}, {"a.synaptic", a}, {"b.synaptic", b}},
          "E0305", "`f` comes from two of the files imported here");
  // The same file twice, or by a name as well, is no clash.
  prints(Files{{"main.synaptic", "private import \"a.synaptic\";\nprivate import \"a.synaptic\";\nimport \"a.synaptic\" as a;\nprint(f(), a.f());\n"}, {"a.synaptic", a}},
         "1 1\n");
}

TEST(private_imports, a_module_given_a_space_by_a_module_that_was_given_one_keeps_things_there) {
  prints(Files{{"main.synaptic", "import \"outer.synaptic\" in Mine;\nspace Mine {\n  seed: 2,\n}\nkeep(\"cup\");\nput(Mine, \"box\");\nprint(size(Mine), held());\n"},
               {"outer.synaptic", "import \"inner.synaptic\" in Outer;\nspace Outer;\ndef keep(x: String) with actor_io {\n  store(x);\n}\n"
                                  "def held() -> Int with actor_io {\n  return size(Outer) + counted();\n}\n"},
               {"inner.synaptic", "space Inner;\ndef store(x: String) with actor_io {\n  put(Inner, x);\n}\n"
                                  "def counted() -> Int with actor_io {\n  return size(Inner);\n}\n"}},
         "2 4\n");
}

// --- reading a text ----------------------------------------------------------------------------

TEST(reading, what_a_text_says_is_things_and_links_of_the_space) {
  const Text text("reading.txt",
                  "A poodle is a dog. A dog is an animal. Paris is the capital of France. Neurons fire electrical signals. A neuron has an axon.\n"
                  "Aspirin was invented by Felix Hoffmann in 1897. Smoking can cause cancer. Whales are not fish. Some dogs chase cats.\n");
  prints("space World;\n" + kNames + "print(read_into(World, " + text.quoted() + "));\nprint(names(World, over(World, \"poodle\")));\n" +
             "for way in match all () -[]-> () in World {\n  print(way[0], \"-\" + way[1] + \"->\", way[2]);\n}\n",
         "Ok(12)\n[dog, animal]\ncapital -of-> France\nneuron -fire-> electrical signal\nneuron -have-> axon\n"
         "aspirin -be invented in-> 1897\nFelix Hoffmann -invent-> aspirin\nsmoking -can cause-> cancer\nwhale -not be-> fish\ndog -some chase-> cat\nParis -be capital of-> France\n");
}

TEST(reading, a_kind_of_relation_says_whether_it_is_told_in_the_past) {
  const std::string grammar = (std::filesystem::path(SYNAPTIC_DOCS_DIR) / ".." / "grammar").string();
  prints("import \"std:files\";\nimport \"std:links\";\nimport \"std:reading.facts\";\nimport \"std:reading.language\";\n"
         "def main() -> Result<Unit, String> with actor_io, io {\n"
         "  try know(try read_file(\"" + grammar + "/en.grammar\"), try read_file(\"" + grammar + "/en.words\"));\n"
         "  for f in read_facts(try links_reader(), \"Mary won the prize. Mary wins the prize. Mary was born in Rome. Mary did not eat fish. Mary had won the race. The dog ate meat.\") {\n"
         "    print(f.kind.path + \":\", f.kind.words, f.kind.is_past(), f.kind.links());\n  }\n  return Ok();\n}\n",
         "S PAST O: win true [S, O]\nS O: win false [S, O]\nS PAST P MV J: be born in true [S, P, MV, J]\nS PAST I O: eat true [S, I, O]\n"
         "S PAST PP O: win true [S, PP, O]\nD S PAST O: eat true [S, O]\n");
}

TEST(reading, texts_are_read_into_one_space_from_anywhere_in_a_program) {
  const Text one("reading_one.txt", "Aspirin is a drug. It relieves pain. A drug is a substance.\n");
  const Text two("reading_two.txt", "Ibuprofen is a drug. Ibuprofen relieves fever.\n");
  const Text none("reading_none.txt", "");
  prints(Files{{"main.synaptic", "import \"library.synaptic\";\nspace World;\n" + kNames +
                                     "actor Librarian {\n  on Read(path: String) -> Result<Int, String> with actor_io, io {\n    return taken(World, path);\n  }\n}\n"
                                     "print(await Librarian(\"a\") ? Read(" + one.quoted() + "), await Librarian(\"b\") ? Read(" + two.quoted() + "), read_into(World, " + none.quoted() + "));\n"
                                     "print(names(World, over(World, \"ibuprofen\")), match all () -[\"relieve\"]-> () in World);\n"},
               {"library.synaptic", "def taken(S: Space, path: String) -> Result<Int, String> with actor_io, io {\n  return read_into(S, path);\n}\n"}},
         "Ok(3) Ok(2) Ok(0)\n[drug, substance] [[aspirin, relieve, pain, ->], [ibuprofen, relieve, fever, ->]]\n");
}

TEST(reading, what_the_language_does_itself_takes_as_long_as_it_takes) {
  // `ask_timeout` limits an `await`; a call of a space and the reading of a text answer when they are done.
  const Text text("reading_slow.txt", "A poodle is a dog.\n");
  for (const std::string threads : {"0", "2"}) {
    prints("system { threads: " + threads + ", ask_timeout: 1us }\nspace World;\nput(World, [\"a\", \"b\"]);\nprint(read_into(World, " + text.quoted() + "), size(World));\n",
           "Ok(1) 4\n");
  }
}

TEST(reading, a_text_that_goes_in_a_circle_is_read) {
  const Text text("reading_circle.txt", "A car is a vehicle. A vehicle is a machine. A machine is a car.\n");
  prints("space World;\n" + kNames + "print(read_into(World, " + text.quoted() + "));\nprint(names(World, over(World, \"car\")), match all () -[\"be\"]-> () in World);\n",
         "Ok(3)\n[vehicle, machine] [[machine, be, car, ->]]\n");
}

TEST(reading, what_may_not_lie_in_a_thing_is_linked_to_it) {
  const Text text("reading_road.txt", "A street is a road.\n");
  prints("space World;\nput(World, [\"a\", \"b\"]);\nput(World, \"road\", between: [\"a\", \"b\"]);\nprint(read_into(World, " + text.quoted() + "));\n"
         "for way in match all () -[]-> () in World {\n  print(way[0], way[1], way[2]);\n}\n",
         "Ok(1)\nstreet be road\n");
}

// Each of two texts says of 400 pairs of things what the other says the other way round: whichever is first, the other is a link.
TEST(reading, texts_that_contradict_each_other_are_read_at_once) {
  std::string there, back;
  const auto word = [](int n) {
    std::string out;
    for (int i = 0; i < 4; ++i, n /= 8) out += std::string(1, "bdfgklmp"[n % 8]) + "aeio"[(n + i) % 4];
    return out;
  };
  for (int i = 0; i < 400; ++i) {
    there += "A " + word(2 * i) + " is a " + word(2 * i + 1) + ".\n";
    back += "A " + word(2 * i + 1) + " is a " + word(2 * i) + ".\n";
  }
  const Text one("reading_there.txt", there), other("reading_back.txt", back);
  // The ask waits as long as a build where nothing is optimised takes (the target `coverage`), more than the usual 5 s.
  prints("system {\n  threads: 4,\n  ask_timeout: 60s,\n}\nspace World;\nactor Lib {\n  on Read(path: String) -> Bool with actor_io, io {\n    return is_ok(read_into(World, path));\n  }\n}\n"
         "let a = Lib(\"a\") ? Read(" + one.quoted() + ");\nlet b = Lib(\"b\") ? Read(" + other.quoted() + ");\nprint(await a, await b, size(World) > 700);\n",
         "true true true\n");
}

TEST(reading, a_program_with_a_store_reads_its_texts_at_every_run) {
  const Text text("reading_kept.txt", "A poodle is a dog.\n");
  const std::filesystem::path store = std::filesystem::temp_directory_path() / "synaptic_reading_store";
  std::filesystem::remove_all(store);
  for (int i = 0; i < 2; ++i) {
    prints("system {\n  store: \"" + store.string() + "\",\n}\nspace World;\nprint(read_into(World, " + text.quoted() + "), size(World));\n", "Ok(1) 2\n");
  }
  bool of_reader = false;
  for (const auto& file : std::filesystem::directory_iterator(store)) of_reader = of_reader || file.path().filename().string().rfind("Reading", 0) == 0;
  CHECK(!of_reader);
  std::filesystem::remove_all(store);
}

TEST(reading, what_cannot_be_read_is_said_and_nothing_is_put_in) {
  prints("space World;\nprint(read_into(World, \"/nowhere/a.txt\"), size(World));\n", "Err(cannot open /nowhere/a.txt: No such file or directory) 0\n");
  refused("print(read_into(\"a.txt\"));\n", "E0303", "`read_into` takes 2");
  refused("space World;\nprint(read_into(World, 3));\n", "E0302", "");
  refused("space Flat {\n  dim: 2,\n}\nprint(read_into(Flat, \"a.txt\"));\n", "E0306", "3 dimensions or more");
}

TEST(reading, a_function_of_that_name_that_a_program_declares_is_the_one_it_calls) {
  prints("def read_into(n: Int) -> Int {\n  return n + 1;\n}\nprint(read_into(3));\n", "4\n");
  prints(Files{{"main.synaptic", "import \"mine.synaptic\";\nprint(read_into(3));\n"}, {"mine.synaptic", "def read_into(n: Int) -> Int {\n  return n * 2;\n}\n"}}, "6\n");
  prints(Files{{"main.synaptic", "private import \"mine.synaptic\";\nprint(read_into(3));\n"}, {"mine.synaptic", "def read_into(n: Int) -> Int {\n  return n * 2;\n}\n"}}, "6\n");
}

TEST(reading, a_program_may_have_types_and_functions_named_as_the_readers_are) {
  const Text text("reading_names.txt", "A poodle is a dog.\n");
  prints("space World;\nstruct Kind {\n  n: Int,\n}\nstruct TextParts {\n  kind: Kind,\n}\ndef whole(k: Kind) -> Int {\n  return k.n;\n}\n"
         "print(read_into(World, " + text.quoted() + "), whole(TextParts(Kind(5)).kind));\n",
         "Ok(1) 5\n");
  // Nor do the names inside `read_into` itself, or those of the library's lists, stand in a program's way.
  prints("struct T {\n  n: Int,\n}\nactor A {\n  on Hi() -> Int {\n    return 1;\n  }\n}\nspace facts;\nspace i;\nspace path;\n"
         "print(read_into(facts, " + text.quoted() + "), read_into(i, " + text.quoted() + "), read_into(path, " + text.quoted() + "), T(5), await A(\"a\") ? Hi());\n",
         "Ok(1) Ok(1) Ok(1) T(n: 5) 1\n");
  // Its space and its actors are the program's as well, so there a name is taken; a program that reads no text has them for itself.
  refused("space ReaderLanguage;\nprint(read_into(ReaderLanguage, " + text.quoted() + "));\n", "E0305", "a name of the reader of texts");
  refused("space World;\nactor ReadingText {\n}\nprint(read_into(World, " + text.quoted() + "));\n", "E0305", "a name of the reader of texts");
  prints("space ReaderLanguage;\nput(ReaderLanguage, \"a\");\nprint(size(ReaderLanguage));\n", "1\n");
}

TEST(reading, a_program_may_read_into_a_space_and_write_facts_as_sentences) {
  const Text text("reading_written.txt", "A poodle is a dog.\n");
  const std::string grammar = (std::filesystem::path(SYNAPTIC_DOCS_DIR) / ".." / "grammar").string();
  prints("import \"std:files\";\nimport \"std:links\";\nimport \"std:reading.facts\";\nimport \"std:reading.language\";\nimport \"std:writing\";\nspace World;\n"
         "def main() -> Result<Unit, String> with actor_io, io {\n"
         "  print(read_into(World, " + text.quoted() + "));\n"
         "  try know(try read_file(\"" + grammar + "/en.grammar\"), try read_file(\"" + grammar + "/en.words\"));\n"
         "  let said = write_facts(try links_reader(), [Read(Name(over(World, \"poodle\")[0].name, true), Kind(\"S O\", \"chase\"), Name(\"fox\", true), false, false, u32(0))]);\n"
         "  print(said.sentences[0].text, said.left);\n  return Ok();\n}\n",
         "Ok(1)\nDogs chase foxes. []\n");
}

TEST(reading, what_no_text_says_is_concluded_from_the_space_as_meaning_does) {
  // the texts of meaning/tests/cli.sh, of which `meaning think` comes to the same two
  const Text anna("reading_anna.txt",
                  "Ida is the mother of Clara. Clara is the mother of Anna. Ida is the grandmother of Anna. Prague is a city in Czechia. Anna lives in Prague. "
                  "Anna lives in Czechia. Czechia is a country.\n");
  const Text hugo("reading_hugo.txt",
                  "Olga is the mother of Vera. Vera is the mother of Hugo. Olga is the grandmother of Hugo. Lisbon is a city in Portugal. Hugo lives in Lisbon. "
                  "Hugo lives in Portugal. Portugal is a country.\n");
  const Text peter("reading_peter.txt",
                   "Emma is the mother of Nina. Nina is the mother of Peter. Oslo is a city in Norway. Norway is a country. Peter lives in Oslo. Emma lives in Rome.\n");
  prints("import \"std:chains\" as chains;\nspace World;\n"
         "print(is_ok(read_into(World, " + anna.quoted() + ")), is_ok(read_into(World, " + hugo.quoted() + ")), is_ok(read_into(World, " + peter.quoted() + ")));\n"
         "for c in chains.all_concluded(World, \"not \", 10) {\n"
         "  print(c.from, c.asked.label, c.asked.forward, c.to[0].to, len(c.rule.so_with), c.rule.tried);\n}\n",
         "true true true\nNorway live in false Peter 2 2\nEmma be grandmother of true Peter 2 2\n");
}

TEST(reading, what_the_reader_is_made_of_is_the_librarys_own) {
  CHECK_EQ(run("print(reading_open(\"a.txt\"));\n").errors.substr(0, 5), std::string("E0300"));
  std::size_t parts = 0;
  for (const LibraryModule& m : library_modules()) parts += is_part(m.name) ? 1 : 0;
  CHECK(parts >= 5);
  CHECK(!is_part("std:reading") && !is_part("std:links") && is_part("std:reading.facts"));
}
