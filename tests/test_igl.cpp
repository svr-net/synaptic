// IGL, the intermediate grammar language (library/igl.synaptic): what is written, what is refused, what the space holds of it, and
// that a grammar read from the space and the same compiled into Synaptic say the same of a line.
// tests/native/library_igl.synaptic reads by both in a compiled program.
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

/// A grammar's lines as an expression of the language.
std::string grammar(const std::vector<std::string>& lines) {
  std::string out = "\"";
  for (const std::string& line : lines) {
    for (const char c : line) out += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
    out += "\\n";
  }
  return out + "\"";
}

const std::vector<std::string> kLog = {
    "grammar log", "rule entry", "  take day to \" \"", "  is \" install \"", "  take thing word", "  is \" \"", "  take version rest",
    "  lies thing \"package\"", "  link thing \"installed on\" day", "  link thing \"has version\" version", "rule entry", "  take day word",
    "  is \" remove\"", "  many gone", "  link \"clean-up\" \"was on\" day", "rule entry", "  take n digits", "  is \"\\t\\\"\\\\\"", "  call name x", "  link n \"names\" x",
    "rule gone", "  is \" \"", "  take thing word", "  link thing \"removed\" \"system\"", "rule name", "  is \"the \"", "  take x word", "  give x",
    "rule name", "  take x word", "  call name y", "rule name", "  take x word"};

const std::string kLines =
    "for line in [\"2026-11-20 install bash 5.2\", \"2026-11-20 install bash \", \"d remove vim nano\", \"d remove\", \"d remove vim \","
    " \"12\\t\\\"\\\\the fox\", \"12\\t\\\"\\\\fox\", \"x\\t\\\"\\\\fox\", \"\", \"no such line\"] {\n  print(READ);\n}\n";

const std::string kRead =
    "Some([[bash, package], [bash, installed on, 2026-11-20], [bash, has version, 5.2]])\n"
    "Some([[bash, package], [bash, installed on, 2026-11-20], [bash, has version, ]])\n"
    "Some([[vim, removed, system], [nano, removed, system], [clean-up, was on, d]])\n"
    "Some([[clean-up, was on, d]])\nNone\nSome([[12, names, fox]])\nSome([[12, names, fox]])\nNone\nNone\nNone\n";

std::string reading(const std::string& call) {
  std::string out = kLines;
  return out.replace(out.find("READ"), 4, call);
}

/// What `igl_put` says of a grammar it refuses.
void refused(const std::vector<std::string>& lines, const std::string& why) {
  prints("import \"std:igl\";\nprint(igl_put(" + grammar(lines) + "), size(Grammars));\n", "Err(" + why + ") 0\n");
}

}  // namespace

TEST(igl, a_line_is_read_by_the_first_way_that_fits_all_of_it) {
  prints("import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" + grammar(kLog) + "))));\n" + reading("igl_read(r, line)"), kRead);
}

TEST(igl, compiled_into_synaptic_it_says_the_same) {
  const Ran made = run("import \"std:igl\";\nprint(unwrap(igl_synaptic(unwrap(igl_put(" + grammar(kLog) + ")))));\n");
  CHECK_EQ(made.errors, std::string());
  prints(Files{{"main.synaptic", "import \"log.synaptic\";\n" + reading("log_read(line)")}, {"log.synaptic", made.printed}}, kRead);
}

TEST(igl, a_grammar_is_a_part_of_the_space_and_is_written_as_it_was) {
  std::string text;
  for (const std::string& line : kLog) text += line + "\n";
  prints("import \"std:igl\";\nlet log = unwrap(igl_put(" + grammar(kLog) + "));\nlet part = save(Grammars, in: log);\nclear(Grammars);\n"
         "print(is_err(igl_text(log)), is_err(igl_reader(log)), is_err(igl_synaptic(log)));\n"
         "print(is_ok(load(Grammars, part)), igl_put(\"grammar two\\nrule a\\n  take x digits\\n\"));\nprint(unwrap(igl_text(log)));\nprint(unwrap(igl_text(\"two\")));\n"
         "print(match all (\"log\\\" install \\\"\") <-[]- () in Grammars, igl_put(\"grammar log\\nrule a\\n  take x digits\\n\"));\n",
         "true true true\ntrue Ok(two)\n" + text + "\ngrammar two\nrule a\n  take x digits\n\n[[log\" install \", is, log:0:1, <-]] Err(the space has a grammar log already)\n");
}

TEST(igl, what_a_line_says_goes_into_a_space_of_the_program) {
  prints("import \"std:igl\";\nspace World;\nigl_say(World, [[\"a\", \"b\"], [\"b\", \"a\"], [\"a\", \"a\"], [\"\", \"b\"], [\"a\", \"to\", \"c\"], [\"a\", \"to\", \"\"]]);\n"
         "for h in over(World, \"a\") {\n  print(h.name);\n}\nprint(match all () -[]-> () in World, size(World));\n",
         "b\n[[b, is, a, ->], [a, to, c, ->]] 3\n");
}

TEST(igl, order_does_not_say_who_does_it_where_a_word_does) {
  prints("import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" +
             grammar({"grammar german", "rule clause", "  call doer who", "  is \" jagt \"", "  call done whom", "  link who \"jagt\" whom", "rule clause", "  call done whom",
                      "  is \" jagt \"", "  call doer who", "  link who \"jagt\" whom", "rule doer", "  is \"der \"", "  take n word", "  give n", "rule done",
                      "  is \"die \"", "  take n word", "  give n"}) +
             "))));\nprint(igl_read(r, \"der Hund jagt die Katze\"), igl_read(r, \"die Katze jagt der Hund\"));\n",
         "Some([[Hund, jagt, Katze]]) Some([[Hund, jagt, Katze]])\n");
}

TEST(igl, rules_nest_so_deep_and_no_deeper) {
  const std::string program = "import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" +
                              grammar({"grammar g", "rule l", "  is \"(\"", "  call l", "  is \")\"", "rule l", "  is \"x\""}) +
                              "))));\nlet depths: List<Int> = [1, 63, 64];\nfor n in depths {\n  var s = \"x\";\n  for i in 0 .. n {\n    s = \"(\" + s + \")\";\n  }\n  print(is_some(igl_read(r, s)));\n}\n";
  prints(program, "true\ntrue\nfalse\n");
}

TEST(igl, what_is_wrong_is_said_with_its_line_or_its_rule) {
  refused({}, "a grammar has a name and a rule");
  refused({"grammar g"}, "a grammar has a name and a rule");
  refused({"rule a"}, "line 1: a grammar begins with one line `grammar NAME`");
  refused({"grammar g", "grammar h"}, "line 2: a grammar begins with one line `grammar NAME`");
  refused({"grammar 1g"}, "line 1: `grammar` takes a name: letters, digits and _");
  refused({"grammar g", "is \"x\""}, "line 2: a step stands in a rule");
  refused({"grammar g", "rule a", "  is \"x"}, "line 3: a text has no end");
  refused({"grammar g", "rule a", "  is \"\\x\""}, "line 3: a text may have \\n, \\t, \\\" and \\\\, and no other letter after a \\");
  for (const std::string step : {"is x", "is \"\"", "take x", "take x word word", "take x until", "take x to \"\"", "call \"x\"", "many", "give \"x\"", "lies a", "link a \"b\"", "go a-b"}) {
    refused({"grammar g", "rule a", "  " + step}, "line 3: no step is written so: " + step);
  }
  refused({"grammar g", "rule a", "  lies x \"b\""}, "rule a: nothing has filled the place x");
  refused({"grammar g", "rule a", "  take x word", "  take x rest"}, "rule a: the place x is filled twice");
  refused({"grammar g", "rule a", "  call b"}, "rule a: there is no rule b");
  refused({"grammar g", "rule a", "  many b", "rule b", "  take x rest"}, "rule a: b may take nothing, so there is no end to how many there are");
  refused({"grammar g", "rule a", "  take x rest", "  call b", "rule b", "  call c", "rule c", "  call a", "rule c", "  is \"x\""},
          "rule a: it calls itself before it has taken anything");
}

namespace {

/// What `igl_build` makes of lines, and what the grammar says of one more line, or of the last of them.
void builds(const std::string& make, const std::string& line, const std::string& want) {
  prints("import \"std:igl\";\nvar s = \"\";\n" + make + "let g = unwrap(igl_build(\"g\", bytes(s)));\nprint(g);\nprint(igl_read(unwrap(igl_reader(unwrap(igl_put(g)))), \"" + line + "\"));\n",
         want);
}

}  // namespace

TEST(igl, a_grammar_is_found_for_a_table_that_names_its_columns) {
  builds("s = \"name  age town\\n\";\nfor i in 0 .. 12 {\n  s += \"n\" + [\"a\", \"b\", \"c\", \"d\"][i % 4] + [\"x\", \"y\", \"z\"][i % 3] + \"   \" + str(20 + i) + [\" oslo\", \" rome\"][i % 2] + \"\\n\";\n}\n",
         "kim 7 lima",
         "grammar g\nrule line\n  is \"name  age town\"\nrule line\n  take p1 to \" \"\n  is \" \"\n  many blank\n  take p2 digits\n  is \" \"\n  many blank\n"
         "  take p3 rest\n  link p1 \"age\" p2\n  link p1 \"town\" p3\nrule blank\n  is \" \"\n\nSome([[kim, age, 7], [kim, town, lima]])\n");
}

TEST(igl, a_grammar_is_found_with_names_marks_around_values_and_empty_fields) {
  // more lines than are looked at, which take turns
  builds("for i in 0 .. 4100 {\n  s += \"id=\" + str(i) + \" who=[\" + [\"ann\", \"bob\", \"eve\"][i % 3] + \"] at=\\\"\" + [\"oslo\", \"rome\"][i % 2] + \"\\\"\\n\";\n}\n",
         "id=9999 who=[kim] at=\\\"lima\\\"",
         "grammar g\nrule line\n  is \"id=\"\n  take p1 digits\n  is \" who=[\"\n  take p2 to \"] \"\n  is \"] at=\\\"\"\n  take p3 to \"\\\"\"\n  is \"\\\"\"\n"
         "  link p2 \"id\" p1\n  link p2 \"at\" p3\n\nSome([[kim, id, 9999], [kim, at, lima]])\n");
  builds("for i in 0 .. 40 {\n  s += [\"ann\", \"bob\", \"eve\", \"dan\"][i % 4] + \";\" + [\"\", \"oslo\", \"rome\"][i % 3] + \";\" + [\"up:\", \"down:\"][i / 4 % 2] + \"\\n\";\n}\n",
         "kim;;up:",
         "grammar g\nrule line\n  take p1 to \";\"\n  is \";\"\n  call maybe p2\n  is \";\"\n  take p3 to \":\"\n  is \":\"\n  link p1 \"2\" p2\n  link p1 \"3\" p3\n"
         "rule maybe\n  take x to \";\"\nrule maybe\n\nSome([[kim, 2, ], [kim, 3, up]])\n");
}

TEST(igl, no_grammar_is_found_where_lines_share_no_form) {
  prints("import \"std:igl\";\nfor s in [\"\", \"one\\n\", \"The cat sat on the mat.\\nNobody saw it there, not even the dog.\\nLater it rained.\\nWe went home.\\n\"] {\n"
         "  print(igl_build(\"g\", bytes(s)));\n}\nprint(igl_build(\"1g\", bytes(\"a b\")));\n",
         "Err(these lines have no form that enough of them share)\nErr(these lines have no form that enough of them share)\n"
         "Err(these lines have no form that enough of them share)\nErr(a grammar's name is letters, digits and _)\n");
}

TEST(igl, what_a_place_holds_is_read_by_a_rule) {
  const std::vector<std::string> pairs = {"grammar pairs", "rule line", "  take a to \" \"", "  is \" \"", "  take b rest", "  read a name", "  link a \"to\" b",
                                          "rule name", "  whole all", "  take x to \":\"", "  is \":\"", "  take y rest", "  link all \"of\" y"};
  const std::string lines = "for l in [\"m:n b:c\", \"mn b:c\", \":n b\"] {\n  print(READ);\n}\n";
  const std::string want = "Some([[m:n, of, n], [m:n, to, b:c]])\nNone\nNone\n";
  const auto with = [&](const std::string& call) { return std::string(lines).replace(lines.find("READ"), 4, call); };
  prints("import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" + grammar(pairs) + "))));\n" + with("igl_read(r, l)") +
             "print(igl_text(\"pairs\") == Ok(" + grammar(pairs) + "));\n",
         want + "true\n");
  const Ran made = run("import \"std:igl\";\nprint(unwrap(igl_synaptic(unwrap(igl_put(" + grammar(pairs) + ")))));\n");
  CHECK_EQ(made.errors, std::string());
  prints(Files{{"main.synaptic", "import \"pairs.synaptic\";\n" + with("pairs_read(l)")}, {"pairs.synaptic", made.printed}}, want);
}

TEST(igl, a_rule_reads_by_itself_only_what_is_shorter) {
  refused({"grammar g", "rule a", "  take x rest", "  read x a"}, "rule a: it calls itself before it has taken anything");
  refused({"grammar g", "rule a", "  whole x", "  read x a"}, "rule a: it calls itself before it has taken anything");
  refused({"grammar g", "rule a", "  read x a"}, "rule a: nothing has filled the place x");
  refused({"grammar g", "rule a", "  take x rest", "  read x b"}, "rule a: there is no rule b");
  for (const std::string step : {"read x", "read x \"b\"", "whole", "whole \"x\""}) {
    refused({"grammar g", "rule a", "  " + step}, "line 3: no step is written so: " + step);
  }
  const std::string deep = "import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" +
                           grammar({"grammar g", "rule a", "  is \"(\"", "  take x rest", "  read x a", "rule a", "  is \".\""}) +
                           "))));\nlet depths: List<Int> = [2, 63, 64];\nfor n in depths {\n  var s = \".\";\n  for i in 0 .. n {\n    s = \"(\" + s;\n  }\n  print(is_some(igl_read(r, s)));\n}\n";
  prints(deep, "true\ntrue\nfalse\n");
}

TEST(igl, what_fixes_more_words_is_tried_first) {
  // the lines with "status of" are the fewer, and the rule of the others would take them too
  builds("for i in 0 .. 200 {\n  s += [\"ann\", \"bob\", \"eve\", \"dan\", \"kim\", \"lea\", \"tom\"][i % 7] + \" \" + [\"status of\", \"status of\", \"cut ax\", \"saw by\","
         " \"hid cy\", \"met du\", \"ate ev\"][i * 3 % 7] + \" \" + [\"ink\", \"oak\", \"tin\", \"zip\", \"ash\"][i % 5] + \"\\n\";\n}\n",
         "una status of elm",
         "grammar g\nrule line\n  take p1 to \" \"\n  is \" status of \"\n  take p4 rest\n  link p4 \"status 1\" p1\nrule line\n  take p1 to \" \"\n  is \" \"\n"
         "  take p2 to \" \"\n  is \" \"\n  take p3 to \" \"\n  is \" \"\n  take p4 rest\n  link p1 \"2\" p2\n  link p1 \"3\" p3\n  link p1 \"4\" p4\n\n"
         "Some([[elm, status 1, una]])\n");
}

/// What a line is said of by the grammar found in 200 lines, each `line` with the number `i`.
std::string about(const std::string& line, const std::string& read) {
  const Ran ran = run("import \"std:igl\";\nvar s = \"\";\nfor i in 0 .. 200 {\n  let name = [\"ink\", \"oak\", \"tin\", \"zip\", \"ash\", \"elm\", \"fir\"][i * 5 % 7];\n"
                      "  let time = str(10 + i / 60) + \":\" + str(10 + i % 60);\n  let does = [\"add\", \"add\", \"cut\"][i * 11 % 3];\n  s += " + line +
                      " + \"\\n\";\n}\nlet r = unwrap(igl_reader(unwrap(igl_put(unwrap(igl_build(\"g\", bytes(s)))))));\nprint(unwrap(igl_read(r, \"" + read + "\"))[0][0]);\n");
  return ran.errors + ran.printed;
}

TEST(igl, a_line_is_said_of_the_thing_and_not_of_what_is_done_to_it) {
  CHECK_EQ(about("time + \" \" + does + \" \" + name + \" \" + str(i * 37 % 101)", "12:30 add yew 7"), std::string("yew\n"));
  // as many names as are in the place after it: the first
  CHECK_EQ(about("time + \" \" + name + \" \" + [\"a\", \"b\", \"c\", \"d\", \"e\", \"f\", \"g\"][i % 7]", "12:30 yew h"), std::string("yew\n"));
  // a name with a number of its own in each line is a number
  CHECK_EQ(about("time + \" run[\" + str(i * 7919 % 1000) + \"] \" + does + \" \" + name", "12:30 run[17] add yew"), std::string("yew\n"));
  // numbers that have each one name, and come again
  CHECK_EQ(about("time + \" \" + str(1000 + i % 70) + \" \" + does + \" \" + [\"ink\", \"oak\", \"tin\", \"zip\", \"ash\"][i % 5]", "12:30 1099 add yew"), std::string("1099\n"));
  // and where there are but a few words
  CHECK_EQ(about("time + \" \" + str(1000 + i * 3 % 70) + \" \" + does", "12:30 1099 cut"), std::string("1099\n"));
  // a text tells more than a few words
  CHECK_EQ(about("time + \",\" + does + \",\" + [\"no\", \"lost the\", \"gave up on\"][i % 3] + \" \" + name + \",\" + str(i)", "12:30,cut,lost the yew,5"), std::string("lost the yew\n"));
  // a number in hexadecimal is a number, whatever it begins with
  CHECK_EQ(about("[\"a\", \"b\", \"c\", \"d\"][i % 4] + str(i * 7919 + 1000000) + \" \" + name + \" \" + does", "b1234567 yew add"), std::string("yew\n"));
}

TEST(igl, a_text_is_divided_into_records) {
  const std::vector<std::string> rules = {"rule record", "  many each", "rule each", "  take l to \"\\n\"", "  is \"\\n\"", "  read l field",
                                          "rule each", "  is \"\\n\"", "rule field", "  is \"P:\"", "  take p rest", "  about p", "rule field", "  take k to \":\"", "  is \":\"",
                                          "  take v rest", "  link it k v", "  lies v it", "rule field", "  take x rest", "rule mark", "  is \"P:\"", "  take x rest",
                                          "rule mark"};
  const std::string text = "\"V:1\\nP:a\\n\\nV:2\\nP:b\\nV:3\"";
  const std::map<std::string, std::string> want = {
      {"from", "[V:1\n, P:a\n\nV:2\n, P:b\nV:3\n]\nSome([])\nSome([[a, V, 2], [2, a]])\nSome([[b, V, 3], [3, b]])\n"},
      {"on", "[V:1\nP:a\n\n, V:2\nP:b\n, V:3\n]\nSome([[a, V, 1], [1, a]])\nSome([[b, V, 2], [2, b]])\nSome([])\n"},
      {"between", "[V:1\n, V:2\n, V:3\n]\nSome([])\nSome([])\nSome([])\n"}};
  for (const auto& [how, out] : want) {
    std::vector<std::string> g = {"grammar parts", "records " + how + " mark"};
    // an empty line begins no record
    g.insert(g.end(), rules.begin(), rules.end() - (how == "from" ? 1 : 0));
    prints("import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" + grammar(g) + "))));\nlet all = igl_records(r, " + text +
               ");\nprint(all);\nfor x in all {\n  print(igl_read(r, x));\n}\nprint(igl_text(\"parts\") == Ok(" + grammar(g) + "));\n",
           out + "true\n");
    const Ran made = run("import \"std:igl\";\nprint(unwrap(igl_synaptic(unwrap(igl_put(" + grammar(g) + ")))));\n");
    CHECK_EQ(made.errors, std::string());
    prints(Files{{"main.synaptic", "import \"parts.synaptic\";\nlet all = parts_records(" + text + ");\nprint(all);\nfor x in all {\n  print(parts_read(x));\n}\n"},
                 {"parts.synaptic", made.printed}},
           out);
  }
}

TEST(igl, what_divides_records_is_a_rule_of_the_grammar) {
  refused({"grammar g", "records from b", "rule a", "  take x rest"}, "records from: there is no rule b");
  for (const std::string line : {"records", "records upon a", "records from", "records from \"a\"", "records from a b"}) {
    refused({"grammar g", line, "rule a", "  take x rest"}, "line 2: records are divided `from`, `on` or `between` lines that fit a rule");
  }
  refused({"grammar g", "records on a", "records on a", "rule a"}, "line 3: how records are divided is said once, after the grammar's name");
  refused({"grammar g", "rule a", "records on a"}, "line 3: how records are divided is said once, after the grammar's name");
  refused({"grammar g", "rule a", "  take it rest"}, "rule a: no step fills `it`, which is what `about` names");
  refused({"grammar g", "rule a", "  about x"}, "rule a: nothing has filled the place x");
  refused({"grammar g", "rule a", "  about"}, "line 3: no step is written so: about");
}

TEST(igl, a_line_without_records_may_say_it_too) {
  prints("import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" +
             grammar({"grammar g", "rule a", "  take x word", "  link it \"by\" x", "  is \" \"", "  about \"all\"", "  take y rest", "  lies y it"}) +
             "))));\nprint(igl_records(r, \"m n\\no p\"));\nprint(igl_read(r, \"m n\"));\n",
         "[m n, o p]\nSome([[all, by, m], [n, all]])\n");
}

/// Builds a grammar of the first records, prints how it divides them, and what it says of the last text.
void divides(const std::string& make, const std::string& text, const std::string& want) {
  prints("import \"std:igl\";\nimport \"std:text\";\nvar s = \"\";\n" + make + "let g = unwrap(igl_build(\"g\", bytes(s)));\nprint(lines(g)[1]);\nlet r = unwrap(igl_reader(unwrap(igl_put(g))));\n" +
             "for x in igl_records(r, " + text + ") {\n  print(igl_read(r, x));\n}\n",
         want);
}

TEST(igl, records_are_found_by_what_divides_them) {
  // a name that begins each; the lines that stand further in are not said, and the name with digits alone is not what it is about
  divides("for i in 0 .. 12 {\n  s += \"id: \" + str(i) + \"\\nname: n\" + str(i) + \"\\n  more: of it\\nkind = \" + str(i % 2) + \"\\nsort: \" + str(i % 3) + \"\\nsize: \" + str(i % 4) + \"\\n\";\n}\n",
          "\"id: 40\\nname: kim\\n  more: x\\nsort: 2\\nid: 41\\nsort: 1\\nname: lea\\n\"",
          "records from start\nSome([[kim, id, 40], [kim, sort, 2]])\nSome([[lea, id, 41], [lea, sort, 1]])\n");
  // a first line, and lines further in, of which there are several
  divides("for i in 0 .. 12 {\n  s += \"job \" + str(100 + i) + \" on m\" + str(i % 5) + \"\\n\";\n  for k in 0 .. i % 4 {\n    s += \"  step s\" + str(i * 7 + k) + \" took \" + str(k * 5 + i) + \"\\n\";\n  }\n}\n",
          "\"job 300 on m9\\n  step boil took 7\\n  step cool took 9\\n\"",
          "records on more\nSome([[300, 4, m9], [boil, 300], [boil, 5, 7], [cool, 300], [cool, 5, 9]])\n");
  // a first line under an empty one: files lie in their folder, what is there once is linked from it, and a word that is the same in
  // every folder is still the thing its line speaks of
  divides("for i in 0 .. 14 {\n  s += \"/f\" + str(i) + \":\\ntotal \" + str(i * 3) + \"\\n\";\n  for k in 0 .. 2 + i % 3 {\n    s += \"rw file \" + str(i * 9 + k) + \" a\" + str(i) + \"x\" + str(k) + \"\\n\";\n  }\n"
          "  s += \"rw tree \" + str(i + 50) + \" cache\\n\\n\";\n}\n",
          "\"/home:\\ntotal 5\\nrw file 8 letter\\nrw file 9 poem\\nrw tree 70 cache\\n\"",
          "records between gap\nSome([[/home, total 2, 5], [letter, /home], [letter, rw 3, 8], [letter, rw 2, file], [poem, /home], [poem, rw 3, 9], [poem, rw 2, file], [cache, /home], [cache, rw 3, 70], [cache, rw 2, tree]])\n");
}

TEST(igl, prose_in_paragraphs_is_no_record) {
  prints("import \"std:igl\";\nprint(igl_build(\"g\", bytes(\"The cat sat on the mat.\\nNobody saw it: not even the dog.\\n\\nLater it rained.\\nWe went home.\\n\\n"
         "It was late: too late.\\n  So we slept.\\n\\nIn the morning the sun\\nshone on us all.\\n\")));\n",
         "Err(these lines have no form that enough of them share)\n");
}

TEST(igl, what_a_line_in_a_record_speaks_of_does_not_come_again_in_it) {
  // each folder has one file of each name, so no name alone shows that there are several; the month tells more, and comes again
  divides("for i in 0 .. 20 {\n  s += \"/f\" + str(i) + \":\\n\";\n  for n in [\"notes\", \"terms\"] {\n    s += \"rw me \" + str(i * 17 % 90 + len(s) % 7) + \" \" + [\"May\", \"Jun\"][i % 2] + \" \" + n + \"\\n\";\n  }\n  s += \"\\n\";\n}\n",
          "\"/home:\\nrw me 8 May notes\\nrw me 9 May terms\\n\"",
          "records between gap\nSome([[notes, /home], [notes, 3, 8], [notes, 4, May], [terms, /home], [terms, 3, 9], [terms, 4, May]])\n");
  // no value of the first lines is another one in each: they stand for the records as a whole
  divides("for i in 0 .. 24 {\n  s += \"on m\" + str(i % 5) + \" by u\" + str(i / 5) + \"\\n\";\n  for k in 0 .. 1 + i % 4 {\n    s += \"  step s\" + str(i * 7 + k) + \" took \" + str(k * 5 + i) + \"\\n\";\n  }\n}\n",
          "\"on m9 by u7\\n  step boil took 7\\n\"",
          "records on more\nSome([[on m9 by u7, 2, m9], [on m9 by u7, 4, u7], [boil, on m9 by u7], [boil, 5, 7]])\n");
}

TEST(igl, a_place_is_divided_into_records) {
  const std::string text = "\"a\\n b\\n  c=1\\n  d=2\\n e\\nf\\n b\\n  c=3\\n\"";
  const auto rules = [](const std::string& how, const std::string& mark) {
    return std::vector<std::string>{"grammar sites", "records on in", "rule record", "  take l to \"\\n\"", "  is \"\\n\"", "  about l", "  take x rest", "  read x part " + how + " " + mark,
                                    "rule in", "  is \" \"", "  take x rest", "rule part", "  is \" \"", "  take r to \"\\n\"", "  is \"\\n\"", "  about up r", "  lies it up",
                                    "  many leaf", "rule leaf", "  is \"  \"", "  take k to \"=\"", "  is \"=\"", "  take v to \"\\n\"", "  is \"\\n\"", "  lies k it",
                                    "  link up it \"has\" k v", "rule deep", "  is \"  \"", "  take x rest", "rule flat", "  is \" \"", "  take x to \"\\n\"", "rule flat", "  is \" b\"", "rule flat", "  is \" e\""};
  };
  const std::string want = "Some([[a b, a], [c, a b], [a, a b has c, 1], [d, a b], [a, a b has d, 2], [a e, a]])\nSome([[f b, f], [c, f b], [f, f b has c, 3]])\n";
  for (const auto& g : {rules("on", "deep"), rules("from", "flat")}) {
    prints("import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" + grammar(g) + "))));\nfor x in igl_records(r, " + text +
               ") {\n  print(igl_read(r, x));\n}\nprint(igl_text(\"sites\") == Ok(" + grammar(g) + "));\n",
           want + "true\n");
    const Ran made = run("import \"std:igl\";\nprint(unwrap(igl_synaptic(unwrap(igl_put(" + grammar(g) + ")))));\n");
    CHECK_EQ(made.errors, std::string());
    prints(Files{{"main.synaptic", "import \"sites.synaptic\";\nfor x in sites_records(" + text + ") {\n  print(sites_read(x));\n}\n"}, {"sites.synaptic", made.printed}}, want);
  }
}

TEST(igl, a_record_says_what_the_one_around_it_is_about) {
  // `between`, `above`, and what is left out where nothing says what `it` or `up` is
  const std::vector<std::string> g = {"grammar g", "rule a", "  take x rest", "  read x b between gap", "  link it \"n\" \"m\"", "rule gap", "rule b", "  take k to \"\\n\"", "  is \"\\n\"", "  above k",
                                      "  take v rest", "  link up \"first\" v", "  link it \"no\" v", "rule b", "  take v rest", "  link up \"one\" v"};
  const std::string text = "\"x\\ny\\n\\nz\\nw\\n\"";
  const std::string want = "Some([[x, first, y\n], [x, first, w\n], [x, n, m]])\n";
  prints("import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" + grammar(g) + "))));\nprint(igl_read(r, " + text + "));\n", want);
  const Ran made = run("import \"std:igl\";\nprint(unwrap(igl_synaptic(unwrap(igl_put(" + grammar(g) + ")))));\n");
  prints(Files{{"main.synaptic", "import \"g.synaptic\";\nprint(g_read(" + text + "));\n"}, {"g.synaptic", made.printed}}, want);
  // no record around: nothing for `up`; a record that does not fit: nothing at all
  prints("import \"std:igl\";\nlet r = unwrap(igl_reader(unwrap(igl_put(" +
             grammar({"grammar g", "rule a", "  take x rest", "  about up x", "  link up \"l\" x", "  link it \"l\" x", "  lies x \"in\""}) + "))));\nprint(igl_read(r, \"m\"));\n" +
             "let s = unwrap(igl_reader(unwrap(igl_put(" + grammar({"grammar h", "rule a", "  take x rest", "  read x b from m", "rule m", "  is \"k\"", "rule b", "  is \"k\\nl\\n\""}) +
             "))));\nfor x in [\"k\\nl\\nk\\nl\", \"k\\nm\", \"\"] {\n  print(igl_read(s, x));\n}\n",
         "Some([[m, in]])\nSome([])\nNone\nSome([])\n");
}

TEST(igl, what_divides_a_place_is_checked_too) {
  for (const std::string step : {"read x a on", "read x a upon a", "read x a on \"a\"", "read x a on a a", "about it up", "about up", "about up up", "about up x x", "above", "above x x", "link x"}) {
    refused({"grammar g", "rule a", "  " + step}, "line 3: no step is written so: " + step);
  }
  refused({"grammar g", "rule a", "  take x rest", "  read x a on b"}, "rule a: there is no rule b");
  refused({"grammar g", "rule a", "  take x rest", "  read x a on b", "rule b"}, "rule a: it calls itself before it has taken anything");
  refused({"grammar g", "rule a", "  take up rest"}, "rule a: no step fills `up`, which is what `about` names");
  refused({"grammar g", "rule a", "  above it"}, "rule a: nothing has filled the place it");
}

TEST(igl, lines_that_stand_further_in_are_found_as_they_nest) {
  // plain names: one that comes again elsewhere and has others under it takes the name of what it is in
  divides("for i in 0 .. 12 {\n  s += \"t\" + str(i) + \"\\n\";\n  for k in 0 .. 1 + i % 3 {\n    s += \"\\ta\" + str(k) + \"\\n\\t\\tb\" + str(i * 5 + k) + \"\\n\\n\";\n  }\n}\n", "\"home\\n\\tbook\\n\\t\\tpage\\n\\tcup\\n\"",
          "records on more\nSome([[home book, home], [home book page, home book], [home cup, home]])\n");
  // names and values: what stands under a name without a value lies in it, else in the value
  divides("for i in 0 .. 12 {\n  s += \"p\" + str(i) + \"\\n  Needs: q\" + str(i % 4) + \"\\n  Needs: r\" + str(i) + \"\\n    s\" + str(i % 3) + \"\\n  Files:\\n    f\" + str(i) + \"\\n\";\n}\n",
          "\"vim\\n  Needs: libc\\n    musl\\n  Files:\\n    rc\\n\"",
          "records on more\nSome([[vim, Needs, libc], [musl, libc], [rc, vim Files]])\n");
}

TEST(igl, sections_are_found_where_the_first_comes_again) {
  divides("s = \"\\n\";\nfor i in 0 .. 12 {\n  s += \"<Top>\\nkind: \" + str(i % 2) + \"\\nname: n\" + str(i) + \"\\n\\n<Low>\\nkind: \" + str(i % 3) + \"\\nkind: 7\\n\";\n}\n",
          "\"<Top>\\nname: ash\\nkind: 1\\n<Other>\\n\\nkind: 5\\nsize: 4\\n\"",
          "records from start\nSome([[ash, Top kind, 1], [ash, Other kind, 5], [ash, Other size, 4]])\n");
  // nothing tells the records apart, so there is no such grammar
  prints("import \"std:igl\";\nvar s = \"\";\nfor i in 0 .. 12 {\n  s += \"[A]\\nkind=1\\n[B]\\nsort=\" + str(i % 2) + \"\\n\";\n}\n"
         "let g = igl_build(\"g\", bytes(s));\nprint(is_err(g) || !starts_with(unwrap(g), \"grammar g\\nrecords from\"));\nimport \"std:text\";\n",
         "true\n");
}

// A text given to a stream in pieces of `size` bytes, and what it says of them.
std::string streamed(const std::string& make, int size) {
  return "import \"std:igl\";\nvar text = \"\";\n" + make + "let b = bytes(text);\nvar s = unwrap(IglStream.start(\"g\"));\nvar facts: List<List<String>> = [];\nvar at = 0;\n"
         "while (at < len(b)) {\n  let read = s.add(slice(b, at, min(len(b), at + " + std::to_string(size) + ")));\n  let said = unwrap(read);\n  for f in said {\n    facts.append(f);\n  }\n  at += " +
         std::to_string(size) + ";\n}\nlet rest_read = s.finish();\nlet rest = unwrap(rest_read);\nfor f in rest {\n  facts.append(f);\n}\n";
}

TEST(igl, a_grammar_grows_with_the_stream) {
  // a second kind of line comes after the grammar is found: what it says is all said, once, and the first rule stays as it was
  const std::string make = "for i in 0 .. 3400 {\n  text += \"user u\" + str(i % 91) + \" at \" + str(i) + \"\\n\";\n  if (i >= 1200 && i % 2 == 0) {\n    text += \"disk d\" + str(i % 89) + \" has \" + str(i) + \" free\\n\";\n  }\n}\n";
  const std::string check = "import \"std:text\";\nprint(s.grown, s.unread, len(facts));\nvar right = 0;\nvar seen: Map<List<String>, Bool> = map();\nfor f in facts {\n  let i = unwrap(parse_int(f[2]));\n"
                            "  if (f == [\"u\" + str(i % 91), \"4\", str(i)] || f == [\"d\" + str(i % 89), \"4\", str(i)]) {\n    right += 1;\n  }\n  seen[f] = true;\n}\nprint(right, len(seen));\n"
                            "print(igl_text(\"g\"));\n";
  const Ran whole = run(streamed(make, 1000000) + check);
  CHECK_EQ(whole.errors, std::string());
  CHECK_EQ(whole.printed.substr(0, whole.printed.find("Ok(")), std::string("2 0 4500\n4500 4500\n"));
  CHECK(whole.printed.find("rule line\n  is \"user \"") < whole.printed.find("rule line\n  is \"disk \""));
  // a piece may end anywhere, and changes nothing
  CHECK_EQ(run(streamed(make, 777) + check).printed, whole.printed);
}

TEST(igl, a_stream_tells_where_each_fact_stands) {
  // a fact's place is where its line begins, for a line understood later too, and with other line ends; whatever the pieces are
  for (const char* end : {"\\n", "\\r\\n"}) {
    const std::string make = std::string("for i in 0 .. 3400 {\n  text += \"user u\" + str(i % 91) + \" at \" + str(i) + \"") + end +
                             "\";\n  if (i >= 1200 && i % 2 == 0) {\n    text += \"disk d\" + str(i % 89) + \" has \" + str(i) + \" free" + end + "\";\n  }\n}\n";
    for (const int size : {777, 1000000}) {
      std::string program = streamed(make, size);
      const auto after = [&](const std::string& what, const std::string& more) { program.insert(program.find(what) + what.size(), more); };
      after("  let said = unwrap(read);\n", "  for p in s.places {\n    places.append(p);\n  }\n");
      after("let rest = unwrap(rest_read);\n", "for p in s.places {\n  places.append(p);\n}\n");
      after("var at = 0;\n", "var places: List<Int> = [];\n");
      prints(program + "import \"std:text\";\nvar right = 0;\nvar back = 0;\nfor i in 0 .. len(facts) {\n  let line = lines(text(slice(b, places[i], min(len(b), places[i] + 60))))[0];\n"
                       "  let f = facts[i];\n  if (line == \"user \" + f[0] + \" at \" + f[2] || line == \"disk \" + f[0] + \" has \" + f[2] + \" free\") {\n    right += 1;\n  }\n"
                       "  if (i > 0 && places[i] < places[i - 1]) {\n    back += 1;\n  }\n}\nprint(len(facts), len(places), right, back > 0);\n",
             "4500 4500 4500 true\n");
    }
  }
  // of a record it is where that begins
  prints("import \"std:igl\";\nlet g = unwrap(igl_put(" + grammar({"grammar g", "records between gap", "rule record", "  take k to \"\\n\"", "  is \"\\n\"", "  take v rest", "  link k \"has\" v", "rule gap"}) +
             "));\nvar s = unwrap(IglStream.start(\"g\"));\nlet one = s.add(bytes(\"a\\n1\\n\\n\\nb\\n2\\n\"));\nprint(len(unwrap(one)), s.places);\nlet two = s.finish();\nprint(len(unwrap(two)), s.places);\nlet three = s.add(bytes(\"c\"));\nprint(s.places);\n",
         "1 [0]\n1 [6]\n[]\n");
}

TEST(igl, a_short_stream_is_read_at_its_end) {
  prints(streamed("for i in 0 .. 9 {\n  text += \"job j\" + str(i) + \" took \" + str(i * 3) + \" ms\\n\";\n}\ntext += \"job last took 7 ms\";\n", 10) +
             "print(s.grown, s.unread, len(facts), facts[9]);\n",
         "1 0 10 [last, 4, 7]\n");
  // where no form is, all lines are let go; and nothing at all is no error
  prints(streamed("text = \"The cat sat on the mat.\\nNobody saw it there.\\nIt rained.\\n\";\n", 7) + "print(s.grown, s.unread, facts, is_err(igl_text(\"g\")));\n", "0 3 [] true\n");
  prints(streamed("", 7) + "print(s.grown, s.unread, facts);\n", "0 0 []\n");
  prints("import \"std:igl\";\nprint(is_err(IglStream.start(\"a b\")));\n", "true\n");
}

TEST(igl, a_stream_goes_on_with_the_grammar_there_is) {
  prints("import \"std:igl\";\nlet g = unwrap(igl_put(" + grammar({"grammar g", "rule line", "  is \"a \"", "  take x rest", "  lies x \"a\""}) +
             "));\nvar s = unwrap(IglStream.start(\"g\"));\nlet one_read = s.add(bytes(\"a 1\\na 2\\na\"));\nlet one = unwrap(one_read);\nprint(one);\nlet two_read = s.add(bytes(\" 3\\n\"));\nlet two = unwrap(two_read);\nprint(two);\n"
             "var more = \"\";\nfor i in 0 .. 8 {\n  more += \"box b\" + str(i) + \" by m\" + str(i % 3) + \"\\n\";\n}\nlet three_read = s.add(bytes(more + \"what\\n\\na 4\\n\"));\nlet three = unwrap(three_read);\nprint(three);\n"
             "let four_read = s.finish();\nlet four = unwrap(four_read);\nprint(len(four), four[7], s.grown, s.unread);\n",
         "[[1, a], [2, a]]\n[[3, a]]\n[[4, a]]\n8 [b7, 4, m1] 1 1\n");
}

TEST(igl, records_of_a_stream_grow_too) {
  // racks in sites, and later a new kind of line in them; a record is read when the next begins
  const std::string make = "for i in 0 .. 500 {\n  text += \"site s\" + str(i) + \"\\n\";\n  for k in 0 .. 1 + i % 2 {\n    text += \"  rack r\" + str(i * 7 % 23 + k) + \"\\n\";\n    for h in 0 .. 2 + i % 3 {\n"
                           "      text += \"    host h\" + str(i * 9 + 4 * k + h) + \" \" + str(i % 50) + \"\\n\";\n      if (i >= 250) {\n        text += \"    fan f\" + str(i * 9 + 4 * k + h) + \" runs \" + str(i % 70) + \"\\n\";\n      }\n    }\n  }\n}\n";
  const std::string check = "import \"std:text\";\nprint(s.grown, s.unread, len(facts));\nvar fans = 0;\nvar seen: Map<List<String>, Bool> = map();\nfor f in facts {\n  seen[f] = true;\n  if (starts_with(f[0], \"f\") && len(f) == 2) {\n    fans += 1;\n  }\n}\n"
                            "print(fans, len(seen), has(seen, [\"f2250\", \"s250 r2\"]), has(seen, [\"h4497\", \"s499 r21\"]));\n";
  const Ran whole = run(streamed(make, 1000000) + check);
  CHECK_EQ(whole.errors, std::string());
  CHECK_EQ(whole.printed, std::string("2 0 7500\n1126 7500 true true\n"));
  CHECK_EQ(run(streamed(make, 4096) + check).printed, whole.printed);
}

TEST(igl, a_line_between_two_records_ends_the_first) {
  prints("import \"std:igl\";\nlet g = unwrap(igl_put(" + grammar({"grammar g", "records between gap", "rule record", "  take k to \"\\n\"", "  is \"\\n\"", "  take v rest", "  link k \"has\" v", "rule gap"}) +
             "));\nvar s = unwrap(IglStream.start(\"g\"));\nfor piece in [\"a\\n1\\n\", \"2\\n\\n\", \"b\\n\", \"3\\n\"] {\n  let said_read = s.add(bytes(piece));\nlet said = unwrap(said_read);\n  print(said);\n}\nlet end_read = s.finish();\nlet end = unwrap(end_read);\nprint(end);\n",
         "[]\n[[a, has, 1\n2\n]]\n[]\n[]\n[[b, has, 3\n]]\n");
}

namespace {

/// What the grammar found in lines says of some others. The lines stand in the program as they are, between its own quotes.
std::string nesting(const std::string& make, const std::vector<std::string>& lines) {
  std::string out = "import \"std:igl\";\nvar s = \"\";\n" + make + "let g = unwrap(igl_build(\"g\", bytes(s)));\nlet r = unwrap(igl_reader(unwrap(igl_put(g))));\nfor l in [";
  for (const std::string& line : lines) {
    const std::string written = grammar({line});
    out += written.substr(0, written.size() - 3) + "\", ";
  }
  return out + "\"\"] {\n  if (l != \"\") {\n    print(igl_read(r, l));\n  }\n}\n";
}

const std::string kJson =
    "for i in 0 .. 40 {\n  s += \"{\\\"id\\\":\" + str(i) + \",\\\"who\\\":\\\"\" + [\"ann\", \"bob\", \"eve\"][i % 3] + \"\\\",\\\"at\\\":{\\\"x\\\":\" + str(i * 7 % 10) + \",\\\"tags\\\":[\" + "
    "[\"\", \"\\\"new, old\\\"\", \"1,2\"][i % 3] + \"]}}\\n\";\n}\n";
const std::vector<std::string> kJsonLines = {"{\"id\":70,\"who\":\"kim\",\"at\":{\"x\":1,\"y\":{\"z\":[{\"u\":\"a {b\"},[3]]}}}", "{\"id\":71,\"who\":\"kim\",\"at\":{}}", "{\"id\":72,\"who\":{\"x\":1}"};
const std::string kJsonSaid =
    "Some([[70, who, kim], [70, at, 70 at], [70 at, x, 1], [70 at, y, 70 at y], [70 at y, z, 70 at y z], [{\"u\":\"a {b\"}, 70 at y z], [{\"u\":\"a {b\"}, u, a {b], [[3], 70 at y z], [3, [3]]])\n"
    "Some([[71, who, kim], [71, at, 71 at]])\n"
    "None\n";

}  // namespace

TEST(igl, pairs_within_pairs_are_found_with_rules_that_call_themselves) {
  prints(nesting(kJson, kJsonLines), kJsonSaid);
  // texts with marks in them, and blanks between all that stands there
  prints(nesting("for i in 0 .. 40 {\n  s += \"{ \\\"n\\\": \" + str(i) + \", \\\"say\\\": \\\"he: \\\\\\\"no, \" + str(i) + \"\\\\\\\" {x\\\", \\\"geo\\\": { \\\"at\\\": [\" + str(i) + \", \" + str(i % 7) + \"] } }\\n\";\n}\n",
                 {"{ \"n\": 50, \"say\": \"oh \\\"{\\\"\", \"geo\": { \"at\": [1, [2]] } }"}),
         "Some([[50, say, oh \\\"{\\\"], [50, geo, 50 geo], [50 geo, at, 50 geo at], [1, 50 geo at], [[2], 50 geo at], [2, [2]]])\n");
  // a word before the pair, and no name for what is in it
  prints(nesting("for i in 0 .. 40 {\n  s += \"sum(mul(\" + str(i) + \", x\" + str(i % 4) + \"), neg(y\" + str(i % 7) + \"))\\n\";\n}\n", {"sum(mul(1, neg(neg(z))), 4)"}), "Some([[sum(mul(1, neg(neg(z))), 4), sum], [mul(1, neg(neg(z))), sum(mul(1, neg(neg(z))), 4)], [mul(1, neg(neg(z))), mul], [1, mul(1, neg(neg(z)))], [neg(neg(z)), mul(1, neg(neg(z)))], [neg(neg(z)), neg], [neg(z), neg(neg(z))], [neg(z), neg], [z, neg(z)], [4, sum(mul(1, neg(neg(z))), 4)]])\n");
  // each of two marks stands in the texts of the other, and a pair in a text has no word before it
  prints(nesting("for i in 0 .. 40 {\n  s += \"Say(it=\" + [\"'he () is'\", \"\\\"it's \", \"'a \\\"(b'\"][i % 3] + [\"\", str(i) + \"\\\"\", \"\"][i % 3] + \", to=Who(id=\" + str(i) + \", at=[\" + str(i % 9) + \", 2]))\\n\";\n}\n",
                 {"Say(it='go() now', to=Who(id=50, at=[]))", "Say(it=\"isn't (\", to=Who(id=51, at=[4]))"}),
         "Some([[Say(it='go() now', to=Who(id=50, at=[])), Say], [Say(it='go() now', to=Who(id=50, at=[])), it, go() now], [Say(it='go() now', to=Who(id=50, at=[])), to, Say(it='go() now', to=Who(id=50, at=[])) to], [Say(it='go() now', to=Who(id=50, at=[])) to, Who], [Say(it='go() now', to=Who(id=50, at=[])) to, id, 50], [Say(it='go() now', to=Who(id=50, at=[])) to, at, Say(it='go() now', to=Who(id=50, at=[])) to at]])\nSome([[Say(it=\"isn't (\", to=Who(id=51, at=[4])), Say], [Say(it=\"isn't (\", to=Who(id=51, at=[4])), it, isn't (], [Say(it=\"isn't (\", to=Who(id=51, at=[4])), to, Say(it=\"isn't (\", to=Who(id=51, at=[4])) to], [Say(it=\"isn't (\", to=Who(id=51, at=[4])) to, Who], [Say(it=\"isn't (\", to=Who(id=51, at=[4])) to, id, 51], [Say(it=\"isn't (\", to=Who(id=51, at=[4])) to, at, Say(it=\"isn't (\", to=Who(id=51, at=[4])) to at], [4, Say(it=\"isn't (\", to=Who(id=51, at=[4])) to at]])\n");
  // signs that no format has, and what divides them stands after the last too
  prints(nesting("for i in 0 .. 40 {\n  s += \"<a\" + str(i) + \"=\" + str(i % 9) + \"!b=<c=\" + str(i * 7 % 11) + \"!d=<>!>!>\\n\";\n}\n", {"<a5=7!b=<c=8!d=<e=9!>!>!>"}), "Some([[<a5=7!b=<c=8!d=<e=9!>!>!>, a5, 7], [<a5=7!b=<c=8!d=<e=9!>!>!>, b, <a5=7!b=<c=8!d=<e=9!>!>!> b], [<a5=7!b=<c=8!d=<e=9!>!>!> b, c, 8], [<a5=7!b=<c=8!d=<e=9!>!>!> b, d, <a5=7!b=<c=8!d=<e=9!>!>!> b d], [<a5=7!b=<c=8!d=<e=9!>!>!> b d, e, 9]])\n");
}

TEST(igl, pairs_within_pairs_compiled_say_the_same) {
  std::string make = nesting(kJson, {});
  const Ran made = run(make.substr(0, make.find("let r = ")) + "print(unwrap(igl_synaptic(unwrap(igl_put(g)))));\n");
  CHECK_EQ(made.errors, std::string());
  std::string program = "import \"g.synaptic\";\n";
  for (const std::string& line : kJsonLines) {
    const std::string written = grammar({line});
    program += "print(g_read(" + written.substr(0, written.size() - 3) + "\"));\n";
  }
  prints(Files{{"main.synaptic", program}, {"g.synaptic", made.printed}}, kJsonSaid);
}

TEST(igl, pairs_within_pairs_are_found_after_other_fields) {
  prints(nesting("for i in 0 .. 40 {\n  s += str(10 + i % 9) + \":\" + str(10 + i) + \" \" + [\"ann\", \"bob\", \"eve\", \"dan\"][i % 4] + str(i) + \" sent {\\\"a\\\": \" + str(i * 7 % 10) + \", \\\"b\\\": {\\\"c\\\": [\" + str(i % 7) + \", \" + str(i) + \"]}}\\n\";\n}\n",
                 {"11:59 kim sent {\"a\": 1, \"b\": {\"c\": [2, [3]]}}"}),
         "Some([[{\"a\": 1, \"b\": {\"c\": [2, [3]]}}, a, 1], [{\"a\": 1, \"b\": {\"c\": [2, [3]]}}, b, {\"a\": 1, \"b\": {\"c\": [2, [3]]}} b], [{\"a\": 1, \"b\": {\"c\": [2, [3]]}} b, c, {\"a\": 1, \"b\": {\"c\": [2, [3]]}} b c], [2, {\"a\": 1, \"b\": {\"c\": [2, [3]]}} b c], [[3], {\"a\": 1, \"b\": {\"c\": [2, [3]]}} b c], [3, [3]], [kim, 1, 11:59], [kim, 4, {\"a\": 1, \"b\": {\"c\": [2, [3]]}}]])\n");
  // the lines that do not nest have a form of their own
  prints(nesting("for i in 0 .. 40 {\n  s += \"(a\" + str(i) + \" (b \" + str(i * 7 % 10) + \" (c)))\\n\";\n  if (i % 3 == 0) {\n    s += \"user u\" + str(i) + \" left at \" + str(i * 3) + \"\\n\";\n  }\n}\n", {"(a1 (b (b 2)))", "user kim left at 9"}), "Some([[a1, (a1 (b (b 2)))], [(b (b 2)), (a1 (b (b 2)))], [b, (b (b 2))], [(b 2), (b (b 2))], [b, (b 2)], [2, (b 2)]])\nSome([[kim, 5, 9]])\n");
}

TEST(igl, pairs_with_nothing_in_them_are_no_nest) {
  prints("import \"std:igl\";\nimport \"std:text\";\nvar s = \"\";\nfor i in 0 .. 40 {\n  s += \"f\" + str(i * 7 % 40) + \" | \" + str(i) + \" \";\n  for k in 0 .. 2 + i % 5 {\n    s += \"+\";\n  }\n  for k in 0 .. 2 + i % 5 {\n    s += \"-\";\n  }\n  s += \"\\n\";\n}\n"
         "print(contains_text(unwrap(igl_build(\"g\", bytes(s))), \"_pair\"));\n",
         "false\n");
}

/// Items as JSON prints them over several lines, one after another, with what `between` says.
std::string laid_out(const std::string& between) {
  return "for i in 0 .. 40 {\n  let at = \"\\n      \" + str(i) + \",\\n      \" + str(i % 7);\n"
         "  s += \"  {\\n    \\\"n\\\": \" + str(i + 10) + \",\\n    \\\"say\\\": \\\"a {b\" + [\"\", \"\\\\\\\"\"][i % 9 / 8] + \", \" + str(i % 5) + \"\\\",\\n"
         "    \\\"at\\\": [\" + at + \"\\n    ],\\n    \\\"by\\\": {\\n      \\\"who\\\": \\\"kim\\\"\\n    }\\n  }\" + [\"" + between + "\", \"\"][i / 39] + \"\\n\";\n}\n";
}

const char* const kReadAll = "let all = igl_records(r, s);\nprint(len(all), list.count(all, fn(x: String) => is_some(igl_read(r, x))));\n";

/// A text read by the grammar found in it: how many records it has, how many of them fit, and what those at `which` say.
std::string laid(const std::string& make, const std::string& which) {
  return "import \"std:list\" as list;\n" + nesting(make, {}) + kReadAll + "for i in " + which + " {\n  print(igl_read(r, all[i]));\n}\n";
}

TEST(igl, pairs_over_several_lines_are_records) {
  const std::string said = "Some([[18, say, a {b\\\", 3], [18, at, 18 at], [8, 18 at], [1, 18 at], [18, by, 18 by], [18 by, who, kim]])\n";
  // one after another, the items of a list, and those of a list with a name among other things: what stands before it is no item
  prints(laid("s = \"\";\n" + laid_out(""), "8 .. 9"), "40 40\n" + said);
  prints(laid("s = \"[\\n\";\n" + laid_out(",") + "s += \"]\\n\";\n", "9 .. 10"), "41 41\n" + said);
  prints(laid("s = \"{\\n  \\\"count\\\": 40,\\n  \\\"all\\\": [\\n\";\n" + laid_out(",") + "s += \"  ]\\n}\\n\";\n", "9 .. 10"), "41 40\n" + said);
}

TEST(igl, pairs_over_several_lines_are_called_by_the_name_before_them) {
  // in a pair of their own, some of them in a line; as blocks with a word before each
  prints(laid("s = \"{\\n\";\nfor i in 0 .. 30 {\n  s += \"  \\\"k\" + str(i) + \"\\\": \" + [\"{\\\"a\\\": \" + str(i % 4) + \", \\\"b\\\": {\\\"c\\\": true}}\", \"{\\n    \\\"a\\\": \" + str(i % 4) + "
              "\",\\n    \\\"b\\\": {\\n      \\\"c\\\": false\\n    }\\n  }\"][i % 2] + [\",\", \"\"][i / 29] + \"\\n\";\n}\ns += \"}\\n\";\n", "1 .. 3"),
         "31 31\nSome([[k0, a, 0], [k0, b, k0 b], [k0 b, c, true]])\nSome([[k1, a, 1], [k1, b, k1 b], [k1 b, c, false]])\n");
  prints(laid("for i in 0 .. 20 {\n  s += \"zone\" + str(i) + \" {\\n  kind = first\\n  by {\\n    name = n\" + str(i) + \"\\n  }\\n}\\n\";\n}\n", "3 .. 4"),
         "20 20\nSome([[zone3, kind, first], [zone3 n3, zone3], [zone3 n3, by]])\n");
}

TEST(igl, a_text_that_is_one_pair_is_called_by_a_name_in_it) {
  prints(laid("s = \"{\\n  \\\"name\\\": \\\"tool\\\",\\n  \\\"runs\\\": {\\n    \\\"test\\\": \\\"run it\\\",\\n    \\\"lint\\\": \\\"x\\\"\\n  },\\n  \\\"files\\\": [\\n    \\\"a\\\",\\n    \\\"b\\\"\\n  ],\\n  \\\"needs\\\": {\\n    \\\"p\\\": \\\"1\\\"\\n  }\\n}\\n\";\n", "0 .. 1"),
         "1 1\nSome([[tool, runs, tool runs], [tool runs, test, run it], [tool runs, lint, x], [tool, files, tool files], [a, tool files], [b, tool files], [tool, needs, tool needs], [tool needs, p, 1]])\n");
}

TEST(igl, pairs_over_several_lines_have_signs_of_any_kind) {
  // calls whose last item has the sign that divides after it, and pairs that end where their last line does
  prints(laid("for i in 0 .. 20 {\n  s += \"Order(\\n    id=\" + str(i) + \",\\n    buyer=Who(\\n        name='n\" + str(i) + \"',\\n        at=[1, \" + str(i % 3) + \"],\\n    ),\\n)\\n\";\n}\n", "4 .. 5"),
         "20 20\nSome([[4, Order], [4, buyer, 4 buyer], [4 buyer, Who], [4 buyer, name, n4], [4 buyer, at, 4 buyer at], [1, 4 buyer at], [1, 4 buyer at]])\n");
  prints(laid("for i in 0 .. 20 {\n  s += \"(item n\" + str(i) + \"\\n  (size\\n    (wide \" + str(i) + \")\\n    (high \" + str(i % 3) + \")))\\n\";\n}\n", "4 .. 5"), "20 20\nSome([[item, (item n4\n  (size\n    (wide 4)\n    (high 1)))], [n4, (item n4\n  (size\n    (wide 4)\n    (high 1)))], [(size\n    (wide 4)\n    (high 1)), (item n4\n  (size\n    (wide 4)\n    (high 1)))], "
         "[size, (size\n    (wide 4)\n    (high 1))], [(wide 4), (size\n    (wide 4)\n    (high 1))], [wide, (wide 4)], [4, (wide 4)], [(high 1), (size\n    (wide 4)\n    (high 1))], [high, (high 1)], [1, (high 1)]])\n");
}

TEST(igl, items_in_a_line_each_end_with_what_divides_them) {
  const std::string item = "{\\\"n\\\": \" + str(i + 10) + \", \\\"at\\\": {\\\"x\\\": [\" + str(i * 7 % 50) + \", \" + str(i * 3 % 20) + \"]}}\" + [\",\", \"\"][i / 29] + \"\\n\";\n}\n";
  prints(laid("s = \"[\\n\";\nfor i in 0 .. 30 {\n  s += \"" + item + "s += \"]\\n\";\n", "1 .. 2"), "32 30\nSome([[10, at, 10 at], [10 at, x, 10 at x], [0, 10 at x], [0, 10 at x]])\n");
  prints(laid("s = \"{\\n\";\nfor i in 0 .. 30 {\n  s += \"\\\"k\" + str(i) + \"\\\": " + item + "s += \"}\\n\";\n", "1 .. 2"),
         "31 30\nSome([[k0, n, 10], [k0, at, k0 at], [k0 at, x, k0 at x], [0, k0 at x], [0, k0 at x]])\n");
}

TEST(igl, pairs_over_several_lines_compiled_say_the_same) {
  const std::string make = nesting("s = \"[\\n\";\n" + laid_out(",") + "s += \"]\\n\";\n", {});
  const Ran made = run(make.substr(0, make.find("let r = ")) + "print(unwrap(igl_synaptic(unwrap(igl_put(g)))));\n");
  CHECK_EQ(made.errors, std::string());
  const Ran read = run(make + "for x in igl_records(r, s) {\n  print(igl_read(r, x));\n}\n");
  CHECK_EQ(read.errors, std::string());
  prints(Files{{"main.synaptic", "import \"g.synaptic\";\nvar s = \"[\\n\";\n" + laid_out(",") + "s += \"]\\n\";\nfor x in g_records(s) {\n  print(g_read(x));\n}\n"}, {"g.synaptic", made.printed}}, read.printed);
}

TEST(igl, a_stream_reads_pairs_over_several_lines_in_any_pieces) {
  // what lets a mark stand in a text comes after the grammar is found
  const std::string make = "text = \"[\\n\";\nfor i in 0 .. 400 {\n  text += \"  {\\n    \\\"n\\\": \" + str(i + 10) + \",\\n    \\\"by\\\": {\\n      \\\"who\\\": \\\"k\" + [\"\", \"\\\\\\\"}\"][i / 350] + \"m\\\"\\n    }\\n  }\" + [\",\", \"\"][i / 399] + \"\\n\";\n}\ntext += \"]\\n\";\n";
  const std::string check = "print(len(facts), s.unread, facts[0], facts[799], text == \"\" || len(facts) == 800);\nprint(facts);\n";
  const Ran whole = run(streamed(make, 1000000) + check);
  CHECK_EQ(whole.errors, std::string());
  CHECK_EQ(whole.printed.substr(0, whole.printed.find('\n')), std::string("800 0 [10, by, 10 by] [409 by, who, k\\\"}m] true"));
  CHECK_EQ(run(streamed(make, 313) + check).printed, whole.printed);
  CHECK_EQ(run(streamed(make, 5000) + check).printed, whole.printed);
}

TEST(igl, a_place_ends_at_the_text_that_stands_first) {
  // a module that igl_synaptic made before 14.8 asks for one text by this name
  prints("import \"std:igl.run\" as run;\nprint(run.before_text(bytes(\"ab; c\"), 0, bytes(\"; \")), run.before_text(bytes(\"ab\"), 0, bytes(\";\")));\n", "2 -1\n");
  const std::vector<std::string> lines = {"grammar g", "rule l", "  take a to \"; \" \"\\\"\" \"=\"", "  take b rest", "  link a \"then\" b"};
  prints("import \"std:igl\";\nlet g = unwrap(igl_put(" + grammar(lines) + "));\nlet r = unwrap(igl_reader(g));\nfor l in [\"a=b; c\", \"a;b; c=\", \"=\", \"ab;c\"] {\n  print(igl_read(r, l));\n}\nprint(contains_text(unwrap(igl_text(g)), \"to \\\"; \\\" \\\"\\\\\\\"\\\" \\\"=\\\"\"));\nimport \"std:text\";\n",
         "Some([[a, then, =b; c]])\nSome([[a;b, then, ; c=]])\nNone\nNone\ntrue\n");
  refused({"grammar g", "rule a", "  take x to \"a\" \"\""}, "line 3: no step is written so: take x to \"a\" \"\"");
}
