// The code layer (LANGUAGE.md): values, functions, pipelines and matches over the semantic layer; statements as data;
// a grammar's rules.
//   * one program however it is built: a pipeline, a composition, a query fed on, a bound operator -- the same
//     instructions, the same answers, and never the concept the program loaded (#15);
//   * bindings, functions (curried), match, if, is, lists, map and filter answer as the semantic layer's own reads;
//   * a quotation is data: shown, compiled, simplified (by laws: the same program) -- and written only when run;
//   * rules read sentences into writes and questions into reads; a typed capture takes the memory's name nearest the
//     word; an alternative tried and let go writes nothing; repetitions capture lists;
//   * the owner's rule: nothing of the code is kept -- the image of facts written through code is the image of the
//     same facts written plainly, byte for byte;
//   * bindings last from one run to the next (the repl); an error says its line.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "synaptic/synaptic.hpp"

static int fails = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++fails;                                                    \
    }                                                             \
  } while (0)

namespace {

const char* kMedicine = R"(
penicillin kill bacteria
bacteria cause infection
mould make penicillin
fleming discover penicillin
antibiotic kill bacteria
antibiotic kill! virus
virus cause flu
)";

std::string first(const std::string& said) { return said.substr(0, said.find_first_of(" ,")); }
std::string one(synaptic::Interpreter& in, const std::string& p) {
  const auto out = in.run(p);
  return out.empty() ? "" : out.back();
}
std::string bytes(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

}  // namespace

int main() {
  synaptic::Interpreter in(11);
  in.run(kMedicine);

  // ---- one program, however it is built
  {
    in.run("let p = penicillin\nlet causes = kill >> cause");
    const std::vector<std::string> ways = {"penicillin kill . cause ?", "(penicillin kill ?) cause ?", "p |> kill |> cause", "p |> causes",
                                           "penicillin |> (kill >> cause)", "p kill . cause ?", "p causes ?"};
    const std::string program = in.compile(ways[0]).back(), answer = one(in, ways[0]);
    std::printf("  %s -> %s\n", program.c_str(), answer.c_str());
    for (const auto& w : ways) {
      const std::string c = in.compile(w).back(), a = one(in, w);
      std::printf("  %-32s %s\n", w.c_str(), a.c_str());
      CHECK(c == program);
      CHECK(a == answer);
      CHECK(a.find("penicillin") == std::string::npos);   // never the concept it loaded (#15)
    }
    CHECK(first(answer) == "infection");
    const std::string fed = one(in, "? make (? discover^ fleming)");
    CHECK(first(fed) == "mould" && fed.find("fleming") == std::string::npos);
  }

  // ---- bindings, functions, match, if, is, lists
  {
    in.run("let killers = fun x -> ? kill x\nlet test s v o = s v o?");
    CHECK(one(in, "killers bacteria") == one(in, "? kill bacteria"));
    CHECK(one(in, "bacteria |> killers") == one(in, "? kill bacteria"));
    CHECK(one(in, "test antibiotic kill virus") == "no");          // curried: three arguments, one at a time
    CHECK(one(in, "let t = test antibiotic\nt kill bacteria") == "yes");
    CHECK(one(in, "penicillin |> kill |> is bacteria") == "yes");
    CHECK(one(in, "? kill bacteria |> is penicillin") == "yes");
    CHECK(one(in, "match penicillin |> kill with\n| bacteria -> \"an antibiotic\"\n| _ -> \"something else\"") == "an antibiotic");
    CHECK(one(in, "match antibiotic kill virus? with | yes -> \"kills\" | no -> \"spares\" | _ -> \"?\"") == "spares");
    CHECK(one(in, "if antibiotic kill bacteria? then \"kills\" else \"spares\"") == "kills");
    CHECK(one(in, "top (penicillin |> kill)") == "bacteria");
    CHECK(one(in, "map top (map (fun x -> x |> kill) [penicillin; antibiotic])") == "[bacteria; bacteria]");
    CHECK(one(in, "filter (fun x -> x kill virus?) [penicillin; antibiotic; mould]").find("antibiotic") == std::string::npos);
    CHECK(one(in, "[fleming; \"text\"; kill >> cause]") == "[fleming; text; kill . cause]");
    CHECK(one(in, "show (killers bacteria)") == "? kill bacteria");
  }

  // ---- statements as data
  {
    in.run("let teach = <@ aspirin kill bacteria @>");
    CHECK(one(in, "teach") == "<@ aspirin kill bacteria @>");
    CHECK(one(in, "aspirin kill ?").rfind("unknown", 0) == 0);    // quoted: not written
    in.run("run teach");
    CHECK(first(one(in, "aspirin kill ?")) == "bacteria");          // run: written, and learned
    const std::string q = "<@ penicillin (kill . (cause . kill)^)^ ? @>";
    CHECK(one(in, "show (simplify " + q + ")") == "penicillin cause . kill . kill^ ?");
    CHECK(one(in, "compile (simplify " + q + ")") == one(in, "compile " + q));   // a law: the same program
    CHECK(one(in, "inverse (kill >> cause)") == "cause^ . kill^");
  }

  // ---- a grammar's rules
  {
    in.run(R"(
rule np =
  | "the" n -> n
  | n -> n
rule sentence =
  | s:np "kills" o:np           -> s kill o
  | s:np "does not kill" o:np   -> s kill! o
  | s:np "is made by" o:np      -> o make s
rule question =
  | "what does" s:concept "kill" "?"       -> s kill ?
  | "who discovered" o:concept "?"        -> ? discover o
  | "does" s:concept "kill" o:concept "?" -> s kill o?
  | "what" v:operator "the"? o:concept "?" -> ? v o
)");
    in.run("parse sentence \"Streptomycin kills the bacteria.\"\nparse sentence \"Streptomycin is made by soil.\"");
    CHECK(first(one(in, "streptomycin kill ?")) == "bacteria");
    CHECK(one(in, "parse question \"What does streptomycin kill?\"") == one(in, "streptomycin kill ?"));
    CHECK(first(one(in, "parse question \"Who discovered Penicillin?\"")) == "fleming");   // case aside
    CHECK(first(one(in, "parse question \"What does penicilin kill?\"")) == "bacteria");   // the name nearest it
    CHECK(first(one(in, "parse question \"What makes the streptomycin?\"")) == "soil");    // makes: make, nearest
    CHECK(one(in, "parse question \"Does antibiotic kill virus?\"") == "no");
    CHECK(one(in, "parse question \"Why is the sky blue?\"") == "no parse");
    CHECK(one(in, "show (parse question \"Who discovered penicillin?\")") == "? discover penicillin");
    // an alternative tried and let go writes nothing: its rule's action runs only for the match that wins
    in.run("rule writes = | x -> x harm bacteria\nrule tried = | a:writes \"zzz\" -> a | b -> b");
    CHECK(one(in, "parse tried \"ghost\"") == "ghost");
    CHECK(one(in, "ghost harm ?").rfind("unknown", 0) == 0);
    in.run("rule items = | xs* \"and\" y -> [xs; y]");
    CHECK(one(in, "parse items \"a b c and d\"") == "[[a; b; c]; d]");
    CHECK(one(in, "parse items \"and d\"") == "[[]; d]");
    CHECK(one(in, "words \"Does it, then?\"") == "[Does; it; then; ?]");
  }

  // ---- the owner's rule: nothing of the code is kept
  {
    synaptic::Interpreter plain(5), coded(5);
    plain.run(kMedicine);
    plain.run("aspirin kill bacteria\ncure := kill . cause");
    coded.run(R"(
let p = penicillin
let k = kill
p k bacteria
bacteria cause infection
let made = fun a b -> b make a
made penicillin mould
rule says = | s "discovered" o -> s discover o
parse says "fleming discovered penicillin"
antibiotic kill bacteria
antibiotic kill! virus
let note = "a string the program holds, and no image keeps"
virus cause flu
let unrun = <@ ghost haunt house @>
let teach = fun s -> s kill bacteria
teach aspirin
cure := k . cause
)");
    const auto dir = std::filesystem::temp_directory_path();
    const std::string a = (dir / "synaptic-code-plain.syni").string(), b = (dir / "synaptic-code-coded.syni").string();
    CHECK(plain.save(a) && coded.save(b));
    const std::string ba = bytes(a), bb = bytes(b);
    CHECK(!ba.empty() && ba == bb);
    CHECK(bb.find("string the program") == std::string::npos && bb.find("ghost") == std::string::npos);
    std::filesystem::remove(a), std::filesystem::remove(b);
  }

  // ---- bindings last from run to run; an error says its line
  {
    synaptic::Interpreter r(3);
    r.run(kMedicine);
    r.run("let who = fleming");
    CHECK(first(one(r, "who discover ?")) == "penicillin");
    bool said = false;
    try {
      r.run("fleming discover penicillin\n\nmatch \"x\" with | \"y\" -> 1");
    } catch (const synaptic::SyntaxError& e) {
      said = e.line == 3 && e.message.find("no pattern") != std::string::npos;
    }
    CHECK(said);
    bool typed = false;
    try {
      r.run("let n = \"text\"\nn kill ?");
    } catch (const synaptic::SyntaxError& e) {
      typed = e.line == 2 && e.message.find("not a concept") != std::string::npos;
    }
    CHECK(typed);
  }

  // ---- what must not happen: a program that would never end, or run the stack out, is refused with its line
  {
    synaptic::Interpreter r(3);
    r.run("a hit b");
    const auto refused = [&](const std::string& p, const std::string& why) {
      try {
        r.run(p);
      } catch (const synaptic::SyntaxError& e) {
        return e.message.find(why) != std::string::npos;
      }
      return false;
    };
    CHECK(refused("let f = fun g -> g g\nf f", "deep"));                     // a function given itself
    CHECK(refused(std::string(1000, '(') + "a hit ?" + std::string(1000, ')'), "deep"));   // brackets in brackets
    CHECK(refused("let x = " + std::string(1000, '[') + std::string(1000, ']'), "deep"));
    CHECK(refused("let n = (" + std::string(1000, '(') + "1" + std::string(1001, ')'), "deep"));
    // a rule as elliptic CGA is an automaton (code.hpp): a rule that names itself is read within itself at most three
    // deep, so it ends at once, and what it would read deeper is no parse; repetitions are steps of the automaton,
    // however many words they read
    const auto t0 = std::chrono::steady_clock::now();
    r.run("rule np = | x:np y:np -> [x; y] | w -> w");
    CHECK(one(r, "parse np \"a b\"") == "[a; b]");
    CHECK(one(r, "parse np \"a b c d\"") == "[[a; b]; [c; d]]");
    CHECK(one(r, "parse np \"a b c d e f g h i j k l m n o p q r s t\"") == "no parse");   // deeper than three
    r.run("rule left = | x:left \"z\" -> x | w -> w");
    CHECK(one(r, "parse left \"a z z z\"") == "no parse" || one(r, "parse left \"a z z z\"") == "a");
    CHECK(one(r, "parse left \"a\"") == "a");
    r.run("rule stars = | a* b* c* d* e* f* \"zz\" -> a");
    {
      std::string w;
      for (int i = 0; i < 120; ++i) w += "w ";
      CHECK(one(r, "parse stars \"" + w + "\"") == "no parse");
      CHECK(one(r, "parse stars \"" + w + "zz\"") != "no parse");   // read, however many words (which star takes them: a tie)
    }
    CHECK(refused("parse np \"" + [] {
            std::string w;
            for (int i = 0; i < 300; ++i) w += "w ";
            return w;
          }() + "\"",
                  "words at most"));
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  the rules' cases in %.2f s\n", took);
    CHECK(took < 20.0);
  }

  // ---- fuzzed: random programs of the language's own words and marks either run or say what is wrong -- never a
  // crash, a hang or any other error -- and the memory they leave is still kept and read back whole
  {
    static const char* const vocab[] = {"a", "b", "c", "hit", "kill", "let", "fun", "match", "with", "if", "then", "else", "rule",
                                        "show", "compile", "run", "parse", "map", "filter", "top", "answers", "is",
                                        "simplify", "inverse", "words", "learn", "space", "x", "y", "_", "1", "|>", ">>", "->",
                                        "=", "|", "(", ")", "[", "]", ";", "<@", "@>", "?", "??", ":=", "!", "@", "^", "+", ".",
                                        "~", ":", "*", "\"a b\"", "\"\"", "\n", "#", "x:concept", "y:np"};
    synaptic::Interpreter f(9);
    f.run("a hit b\nb hit c\nc kill a\nrule np = | w -> w");
    std::mt19937_64 rng(2026);
    int ran = 0, said = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 3000; ++i) {
      std::string p;
      const int n = 1 + int(rng() % 24);
      for (int k = 0; k < n; ++k) p += std::string(vocab[rng() % (sizeof vocab / sizeof *vocab)]) + (rng() % 4 ? " " : "");
      try {
        f.run(p);
        ++ran;
      } catch (const synaptic::SyntaxError&) {
        ++said;
      } catch (const std::exception& e) {
        std::printf("FAIL fuzzed program threw %s: %s\n", e.what(), p.c_str());
        ++fails;
      }
    }
    double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  fuzzed, words at random: 3000 programs, %d ran, %d refused, in %.1f s\n", ran, said, took);
    CHECK(ran > 50 && said > 1000);
    // ... and programs made by the grammar, at random: every construct, within and around every other
    const auto pick = [&](std::initializer_list<const char*> l) { return std::string(*(l.begin() + rng() % l.size())); };
    std::function<std::string(int)> expr = [&](int d) -> std::string {
      const std::string n = pick({"a", "b", "c", "x", "y", "ghost"}), v = pick({"hit", "kill", "x", "make"});
      switch (d <= 0 ? rng() % 4 : rng() % 15) {
        case 0: return n;
        case 1: return "\"" + n + " " + v + "\"";
        case 2: return n + " " + v + " ?";
        case 3: return "? " + v + " " + n;
        case 4: return "(" + expr(d - 1) + ") |> " + v;
        case 5: return v + " >> " + pick({"hit", "kill", "x"});
        case 6: return "(fun x -> " + expr(d - 1) + ")";
        case 7: return "[" + expr(d - 1) + "; " + expr(d - 1) + "]";
        case 8: return "<@ " + n + " " + v + (rng() % 2 ? " ?" : " " + pick({"a", "b"})) + " @>";
        case 9: return "(match " + expr(d - 1) + " with | a -> " + expr(d - 1) + " | _ -> " + expr(d - 1) + ")";
        case 10: return "(if " + n + " " + v + " " + pick({"a", "b", "c"}) + "? then " + expr(d - 1) + " else " + expr(d - 1) + ")";
        case 11: return pick({"show", "compile", "run", "answers", "top", "simplify", "inverse", "words"}) + " (" + expr(d - 1) + ")";
        case 12: return "map (fun x -> " + expr(d - 1) + ") [a; b; " + n + "]";
        case 13: return "parse np \"" + n + " " + pick({"a", "b"}) + "\"";
        default: return "(" + expr(d - 1) + ") " + expr(d - 1);
      }
    };
    ran = said = 0;
    const auto t1 = std::chrono::steady_clock::now();
    const int many = std::getenv("SYNAPTIC_FUZZ") ? std::atoi(std::getenv("SYNAPTIC_FUZZ")) : 1500;   // more, by hand
    for (int i = 0; i < many; ++i) {
      std::string p;
      for (int k = 1 + int(rng() % 4); k-- > 0;) {
        switch (rng() % 5) {
          case 0: p += "let " + pick({"x", "y", "z"}) + " = " + expr(3); break;
          case 1: p += pick({"a", "b", "c"}) + " " + pick({"hit", "kill"}) + " " + pick({"a", "b", "c", "d"}); break;
          case 2: p += "rule np = | \"the\" w -> w | w:np -> w | w -> " + expr(2); break;
          default: p += expr(4);
        }
        p += rng() % 2 ? "\n" : "; ";
      }
      try {
        f.run(p);
        ++ran;
      } catch (const synaptic::SyntaxError&) {
        ++said;
      } catch (const std::exception& e) {
        std::printf("FAIL fuzzed program threw %s: %s\n", e.what(), p.c_str());
        ++fails;
      }
    }
    took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
    std::printf("  fuzzed, by the grammar: %d programs, %d ran, %d refused, in %.1f s\n", many, ran, said, took);
    CHECK(ran > many / 5);
    const std::string img = (std::filesystem::temp_directory_path() / "synaptic-code-fuzz.syni").string();
    CHECK(f.save(img));
    synaptic::Interpreter back(9);
    CHECK(back.load(img));
    CHECK(back.facts() == f.facts());
    std::filesystem::remove(img);
  }

  if (fails) std::printf("code: %d checks failed\n", fails);
  else std::printf("code: all checks passed\n");
  return fails ? 1 : 0;
}
