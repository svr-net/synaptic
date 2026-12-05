// The decoder (the owner's: programs talk elliptic CGA, English only at the edges): a fact said by the English
// program's say rules, walked forwards through their automata's memory -- the verb in its present form, a denial with
// "does not", a copula with "is", a role's preposition before its object.
#include <cstdio>
#include <set>
#include <string>

#include "synaptic/english.hpp"

static int fails = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++fails;                                                    \
    }                                                             \
  } while (0)

int main() {
  const auto said = [](const char* fact) {
    const std::string out = synaptic::english::sayFact(synaptic::read(fact).front(), [](const std::string& n) { return n; });
    std::printf("  %s -> %s\n", fact, out.c_str());
    return out;
  };
  CHECK(said("penicillin kill bacteria") == "Penicillin kills bacteria");
  CHECK(said("antibiotics kill! viruses") == "Antibiotics do not kill viruses");   // the verb agreeing with a subject of many
  CHECK(said("penicillin discover@in 1928") == "Penicillin discovers in 1928");
  CHECK(said("humidity be amount") == "Humidity is amount");
  CHECK(said("plants+green use sunlight") == "Green plants use sunlight");
  CHECK(said("virus cause disease") == "Virus causes disease");               // "us": not a plural's spelling
  CHECK(said("panthers beat seahawks") == "Panthers beat seahawks");          // a verb the program does not teach: as written
  CHECK(said("dog be@in house") == "Dog is in house");                        // a copula's role, its preposition said
  CHECK(said("crack be@quality widening") == "Crack is widening");            // a role of no preposition let go
  CHECK(said("spider have leg") == "Spider has leg");                         // "have" agreeing with one ("with-one")
  CHECK(said("cells have! wall") == "Cells do not have wall");
  CHECK(said("planets be! stars") == "Planets are not stars");
  CHECK(said("florey direct@in 1926") == "Florey directs in 1926");           // a verb known by its forms alone
  // an answer said in the question's words, by the program's "filled" forms: the answer in the place of the concept the
  // gap asks of where it names that concept itself; several standing first, the verb after them agreeing with many
  {
    using synaptic::english::Said;
    const auto filled = [](const Said& s, const std::vector<std::string>& answers) {
      const std::string out = synaptic::english::sayFilled(s, answers, "", "");
      std::printf("  %s -> %s\n", answers.front().c_str(), out.c_str());
      return out;
    };
    CHECK(filled(Said{{"qgap", "system", "controls", "balance"}, {}, 1}, {"vestibular system"}) == "The vestibular system controls balance.");
    CHECK(filled(Said{{"qgap", "building", "was", "demolished"}, {}, 1}, {"Old Hall"}) == "The building Old Hall was demolished.");
    CHECK(filled(Said{{"qgap", "kills", "bacteria"}, {}, 0}, {"Penicillin", "Ampicillin", "Streptomycin"}) ==
          "Penicillin, Ampicillin and Streptomycin kill bacteria.");
    CHECK(filled(Said{{"qgap", "kill", "bacteria"}, {}, 0}, {"Penicillin", "Streptomycin"}) == "Penicillin and Streptomycin kill bacteria.");
    CHECK(filled(Said{{"the", "Hmong", "do", "live", "in", "qgap"}, {}, 0}, {"Laos"}) == "The Hmong live in Laos.");
    CHECK(synaptic::english::sayFilled(Said{{"the", "funfair", "is", "held", "in", "qgap"}, {}, 0}, {"the Town Moor"}, "in", "on") ==
          "The funfair is held on the Town Moor.");   // the closing fact's own role, where the read asked another
  }
  // a word the English program holds as an operator, not a concept ("tense": kills tense present), read in a text:
  // its base form is the word itself, nothing thrown (the 13 MB harness corpus once aborted on one)
  {
    bool threw = false;
    try {
      synaptic::english::factsOf("Word vectors capture properties such as gender tense plurality and capital city of");
    } catch (...) {
      threw = true;
    }
    CHECK(!threw);
  }
  // a subordinate clause opens a role of the verb before it, its object the clause's subject (each of a list); the
  // clause read as its own, of its own subject -- in a text, and in the question that asks it
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("Nitrogen oxides form when nitrogen and oxygen combine at high temperatures. "
                                                    "Cancer is a disease that occurs when the cell cycle is no longer regulated."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("oxide+nitrogen form@when nitrogen") && got.count("oxide+nitrogen form@when oxygen"));
    CHECK(got.count("nitrogen combine@at temperature+high") && got.count("oxygen combine@at temperature+high"));
    CHECK(got.count("cancer be disease") && got.count("cancer occur@when cycle+cell"));
    CHECK(!got.count("oxide+nitrogen combine@at temperature+high"));   // the clause is never said of the main subject
    bool asked = false;
    for (const auto& a : synaptic::english::asksOf("What disease occurs when the cell cycle is no longer regulated?"))
      asked = asked || synaptic::source(a.read) == "? occur@when cycle+cell";
    CHECK(asked);
  }
  // naming (a clause of type SVOC): a naming verb in the passive, or "is known as", says what its subject is; a
  // question for a name asks what the named thing is; an adverb between a verb and its role keeps the role
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("The cavity of the intestine is called the lumen. A copy is known as a clone. "
                                                    "Nerve cells are found mainly in the skin."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("cavity+intestine be lumen") && got.count("copy be clone") && got.count("cell+nerve find@in skin"));
    bool asked = false;
    for (const auto& a : synaptic::english::asksOf("What is another name for the vertebral column?"))
      asked = asked || synaptic::source(a.read) == "column+vertebral be ?";
    CHECK(asked);
    CHECK(synaptic::english::Grammar::here().base("known") == "know");   // an irregular participle taught
  }
  // a list after a colon, with no verb of its own: each item one of what the clause before counted (the concept a
  // number modifies), else of its last concept
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("Plants need three things: water, light, and carbon dioxide. "
                                                    "Eight states had never reached the final: Alaska, Colorado, and Utah."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("water be thing") && got.count("light be thing") && got.count("dioxide+carbon be thing"));
    CHECK(got.count("alaska be state") && got.count("utah be state") && !got.count("alaska be final"));
  }
  // misreadings the site showed (2026-11-30): a colon's list is of the concept right before the colon, never the last
  // fact's object, and a word cut at a hyphen is no item; "is able to" is no property; a verb's form after a
  // preposition with nothing after it is a noun, never the sentence's verb
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf(
             "The comet assay was used to assess DNA damage in leukocytes at selected time points: pre-, mid-, and 2 h postrace. "
             "The virus was able to transmit from person to person. The patient was unable to walk to the door. "
             "The prevalence of problems with sleep and energy was high. "
             "There is a focus on nuclear power as a solution to climate change. "
             "Recipes contained more energy, protein, fat, and saturated fat, and less fibre."))
      got.insert(synaptic::source(f.fact));
    CHECK(!got.count("mid be dna") && !got.count("pre be dna") && !got.count("mid be point+time+selected"));
    CHECK(got.count("postrace+h+2 be point+time+selected") && !got.count("postrace+h+2 be dna"));
    CHECK(!got.count("virus be able") && got.count("virus transmit@from person"));
    CHECK(!got.count("patient be unable") && !got.count("patient walk@to door"));
    CHECK(!got.count("energy be high") && got.count("prevalence+problems be@quality high") && got.count("prevalence+problems be@with energy"));
    CHECK(!got.count("focus+unrealistic be@to climate") && !got.count("focus be@to climate"));
    CHECK(!got.count("energy be protein"));   // a list, not an aside
  }
  // a noun phrase, then "called" and a name: the name stands for the phrase, and is what it names
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("Skeletal muscles are attached to the skeleton by tough connective tissues "
                                                    "called tendons. Cells called neurons carry signals."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("muscle+skeletal attach@by tendon") && got.count("tendon be tissue+connective+tough"));
    CHECK(got.count("neuron be cell") && got.count("neuron carry signal"));
  }
  // the shapes the golden set's answers were lost in (2026-12-01): a pronoun stands for what the text was last about;
  // "there is" says where; an aside between commas, a participle's or any other, keeps the subject's verb; adverbs
  // before a role keep it; a word after a determiner is a noun; an untaught verb after an adverb; a name given in the
  // passive; a list of objects, each an object; a list of names, no aside of each other
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf(
             "The song is a hit. It was written by Goulding. There are pubs around the market. "
             "Narrow alleys or chares, most of which can only be traversed by foot, still exist in abundance. "
             "Newcastle Mela, held on the bank holiday weekend, is an annual event. The fair is held here annually in June. "
             "The Broncos took the lead in the game. A steam turbine often exhausts into a surface condenser. "
             "Von Miller was named MVP. Apollo 13 launched Lovell, Jack Swigert, and Fred Haise. "
             "A fine tribute can be found in the museum. The film starred Tommy Lee Jones, Melanie Griffith, Sean Bean and Sting."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("song write@by goulding") && !got.count("it write@by goulding"));
    CHECK(got.count("pub be@around market"));
    CHECK(got.count("alley+narrow exist@in abundance") && got.count("chare exist@in abundance"));
    CHECK(got.count("newcastle mela be event+annual") && got.count("newcastle mela hold@on weekend+holiday+bank"));
    CHECK(got.count("fair hold@in june"));
    CHECK(got.count("bronco take lead") && got.count("bronco take@in game"));
    CHECK(got.count("turbine+steam exhaust@into condenser+surface"));
    CHECK(got.count("von miller be mvp"));
    CHECK(got.count("13+apollo launch lovell") && got.count("13+apollo launch jack swigert") && got.count("13+apollo launch fred haise"));
    CHECK(got.count("tribute+fine find@in museum"));
    CHECK(!got.count("lee jones be melanie griffith"));
  }
  // the shapes the golden questions were lost in (2026-12-01): a copula and roles alone; a passive's purpose; a
  // purpose's list; a verb alone at a subordinate clause's end; "due to"; a list's roles; never a loose aside
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf(
             "The museum is in Warsaw. An analytical balance is used to make sensitive measurements. "
             "Microcontinents come together to create continents and supercontinents. Childbirth starts when the sac breaks. "
             "Variation arises due to mutation. Indiana Jones and the Temple of Doom is a film. "
             "Absorption, distribution, metabolism and excretion are studied."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("museum be@in warsaw"));
    CHECK(got.count("balance+analytical make measurement+sensitive"));
    CHECK(got.count("microcontinent create continent") && got.count("microcontinent create supercontinent"));
    CHECK(got.count("childbirth start@when sac"));
    CHECK(got.count("variation arise@due mutation"));
    CHECK(got.count("temple of doom be film") && !got.count("temple be@of doom"));
    CHECK(!got.count("absorption be distribution"));
  }
  // a quality is no identity (2026-12-01): a single plain word after "is" or "was" is "be@quality"; a determiner's
  // phrase or a name stays what the subject is
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("DNA is elusive. DNA is the carrier of genetic information. The capital of Poland is Warsaw. "
                                                    "The structure remains elusive. The traps are interferogenic. Enzymes are proteins."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("dna be@quality elusive") && !got.count("dna be elusive"));
    CHECK(got.count("dna be carrier+information+genetic") && got.count("capital+poland be warsaw"));
    CHECK(got.count("structure be@quality elusive") && got.count("trap be@quality interferogenic") && !got.count("trap be interferogenic"));
    CHECK(got.count("enzyme be protein") && !got.count("enzyme be@quality protein"));
  }
  // a quality after an auxiliary or a degree, and each of a list of qualities; a determiner's phrase stays an identity
  {
    std::set<std::string> got;
    for (const auto& f : synaptic::english::factsOf("Such an economy would be much more sustainable. Hemp is strong and edible. "
                                                    "The idea was controversial, mainstream and popular. The basic unit is a commune."))
      got.insert(synaptic::source(f.fact));
    CHECK(got.count("economy be@quality sustainable") && got.count("hemp be@quality strong") && got.count("hemp be@quality edible"));
    CHECK(got.count("idea be@quality controversial") && got.count("idea be@quality mainstream") && !got.count("idea be controversial"));
    CHECK(got.count("unit+basic be commune"));
    CHECK(synaptic::english::Grammar::here().is("done", "verb"));   // "harm could be done": a passive, no quality
  }
  // a word's ending, as the English program teaches it: the class it marks, the stem it leaves -- a verb's base where
  // the stem is a base, a plural's singular; a word of three letters before "-ed" at least ("Fred" is no verb)
  {
    auto& g = synaptic::english::Grammar::here();
    CHECK(g.is("neutralizes", "verb") && g.base("neutralizes") == "neutralize" && g.base("exhausts") == "exhaust");
    CHECK(g.is("correlated", "verb") && !g.is("fred", "verb") && !g.is("speed", "verb") && g.is("genetically", "adverb"));
    CHECK(g.singular("flies") == "fly" && g.singular("classes") == "class" && g.singular("lives") == "life" &&
          g.singular("boss") == "boss" && g.singular("species") == "species" && g.singular("gas") == "gas");
  }
  // "what type of X", "which part of X": no read of something said to be of X
  {
    bool of = false, caused = false;
    for (const auto& a : synaptic::english::asksOf("What type of drug sometimes causes blood glucose levels to be too high?")) {
      of = of || synaptic::source(a.read) == "? be@of drug";
      caused = caused || synaptic::source(a.read) == "? cause level+glucose+blood";
    }
    CHECK(!of && caused);
  }
  // a definition asked reads forward only: "What is DNA?" asks what DNA is, never what is DNA
  {
    namespace en = synaptic::english;
    CHECK(en::definitionAsked("What is DNA?") && en::definitionAsked("What is a cell?") && en::definitionAsked("What are enzymes?"));
    CHECK(!en::definitionAsked("What is the most abundant metal of the earth's crust?"));
    CHECK(!en::definitionAsked("What is a fiber that is found only in mammals?"));
    bool back = false, fwd = false;
    for (const auto& a : en::asksOf("What is DNA?")) (a.back ? back : fwd) = true;
    CHECK(fwd && !back);
  }
  if (fails) std::printf("say: %d checks failed\n", fails);
  else std::printf("say: all checks passed\n");
  return fails ? 1 : 0;
}
