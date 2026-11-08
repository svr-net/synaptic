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
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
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
    CHECK(one(in, "compile (sample (penicillin |> kill))") == "Load penicillin; Sample; Turn kill; Ask");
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

  if (fails) std::printf("code: %d checks failed\n", fails);
  else std::printf("code: all checks passed\n");
  return fails ? 1 : 0;
}
