// synaptic -- English read by a compiled program (the owner, 2026-11-24: "the grammar rewritten as compiled qecga
// agent programs"): no rule search. The program runs once over a sentence, left to right, in three passes, each a
// fixed sequence of steps; every decision about a word is a cap test in the grammar's own memory (qecga/grammar.hpp:
// a word is of a class where its concept, turned by "be", lies in that class's cap -- Grammar::is), never a search over
// alternatives. Reading is linear in the sentence's length.
//
//   1  CLASS    each word's class, by cap test: determiner, preposition, copula, auxiliary, denial, conjunction,
//               pronoun, wh, adverb, particle, comma, verb (taught, or by its form), number, or a word of a concept
//   2  CHUNK    noun phrases (determiners, modifiers, head), preposition phrases, verb groups (auxiliaries, adverbs,
//               denial, verb, particle), lists ("A, B, and C"), asides ("X, a Y of Z, ...")
//   3  CLAUSE   each verb group with the subject before it and what follows it: its objects, its roles, a relative
//               clause ("that"/"which"), a purpose ("to" V), a second verb ("and" V), a subordinate clause ("when",
//               "because", "due to" ... : a role of the verb, its object the clause's subject) -- each a fact, an operator:
//               "s v o", "s v@p o", "s not v o"
//
// What it writes is what the rule grammar's sentence rules wrote (english_syn.hpp: np, pp, vp, clause, sentence).
#pragma once

#include <string>
#include <vector>

#include "synaptic/syntax.hpp"

namespace synaptic::english {

class Grammar;   // english.hpp

namespace reading {

enum class Cls { Word, Number, Determiner, Possessive, Preposition, Copula, Auxiliary, Denial, And, Or, That, Which, To,
                 Comma, Pronoun, Wh, Adverb, Particle, Verb, Other };

struct NP {
  Concept c;
  bool ok = false;
};
struct PP {
  std::string prep;
  std::vector<Concept> objs;   // one, or a list
};
struct VG {
  std::string verb;            // the verb as said ("be" for a copula alone)
  bool copula = false, denied = false, passive = false;
};
// A chunk: what pass 2 makes of a run of words.
struct Chunk {
  enum Kind { Noun, Prep, Verb, Comma, And, Or, That, Which, To, Sub, Other } kind = Other;   // Sub: "when", "because" ...
  std::vector<Concept> nps;    // Noun: one concept, or a list's
  PP pp;
  VG vg;
  std::vector<std::pair<Concept, Concept>> names;   // "tissues called tendons": each name, and what it names
};

}  // namespace reading
}  // namespace synaptic::english
