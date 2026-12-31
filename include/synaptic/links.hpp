// Synaptic - link grammars: the text of a grammar written as rules, read into tables.
//
// A link grammar ("Parsing English with a Link Grammar", 1991) is a dictionary: each word with a
// formula of connectors, the links it can make to the words on its left (-) and on its right (+). A sentence is read
// when each word takes one way of satisfying its formula (a disjunct), every connector of it is joined to a matching
// connector of another word, and the links neither cross nor leave a word apart. What the links are, and so what kinds of
// relation a text holds, is the dictionary's: nothing in this file knows a language.
//
// The dictionary is read in the format of the Link Grammar project's dictionaries (https://github.com/opencog/link-grammar,
// data/<language>/4.0.dict and the files beside it): entries `words: formula;` with `&` (and), `or`, `{}` (optional),
// `[]` (a cost of 1, or of the number or dialect name after it), `@` (a connector that joins one or more links),
// connectors whose name is upper-case letters and then a subscript of lower-case letters and `*`, `h` and `d` marking
// the head and the dependent, `<macros>`, word files (`/en/words/...`), idioms (`kind_of`), `#define`,
// `UNLIMITED-CONNECTORS` and `LENGTH-LIMIT-n`; the affix file (punctuation and suffixes split from words, quotation
// marks and bullets), the regex file (the classes of words the dictionary does not list: numbers, capitalized words,
// words ending in -ing), the dialect file (the costs of the named brackets) and the knowledge file (the checks of a
// whole linkage: links that start a domain, and rules on the links a domain must hold, may not hold, must close in a
// cycle or may not reach past).
//
// The patterns file, `4.0.patterns`, is this repository's own addition: most words of a language are forms of a stem, made by a few
// endings, so that a dictionary need not list them. "ending past: e>ed ?Cy>ied >ed;" says how a form is made, by how the stem
// ends; and "pattern v1 past .v-d: <walked>;" that the stems of the pattern v1 have such a form, with this subscript and formula
// ("-" for the ending: the stem itself). It names no stem: the words are a text of their own, "v1: walk use take(past: took);", each
// stem once, a form no ending makes written after it. Nothing here knows an ending of a language.
//
// This is done once, when a grammar is made. std:links, a program in Synaptic, puts the tables into a space, compiles each
// formula there, and reads text from that space alone.
#pragma once

#include <map>
#include <string>

namespace synaptic::links {

/// The tables of a grammar, packed for `unpack` into `Dict` of std:links: `files` maps each file's path ("en/4.0.dict",
/// "en/words/words.n.1") to its text, and `language` names the directory of the dictionary ("en"). Its 4.0.dict is required;
/// 4.0.patterns, 4.0.affix, 4.0.regex, 4.0.dialect and 4.0.knowledge are read when present. Throws std::invalid_argument saying what
/// is wrong and where.
std::string read_grammar(const std::map<std::string, std::string>& files, const std::string& language);

/// The stems of a text ("noun: dog leaf(many: leaves); adverb: at_home;"), packed for `unpack` into `List<DStem>` of std:links, in the
/// order they are written. Throws std::invalid_argument saying what is wrong and where.
std::string read_words(const std::string& text);

}  // namespace synaptic::links
