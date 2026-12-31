// The module std:reading, a text read into a space, and the parts it is made of: a part of the library (src/stdlib.cpp) in a file of its
// own. Only what `std:reading` declares is offered to programs; its parts are what it and Meaning (meaning/) are made of.
#include "stdlib_reading.hpp"

#include <string>

namespace synaptic {

namespace {

const char kReading[] = R"synaptic(// std:reading - a text read into a space: `read_into(World, "neurons.txt")`.
//
// Each name the text says something of becomes a thing of the space, a noun by its base form ("neuron" for "Neurons"), a name as it is
// written. What it says a thing is, the thing lies in, as `put` says it: "A poodle is a dog", "dogs such as poodles". All else it says
// is a link between the two, labelled with what is done: `neuron -[fire]-> electrical signal`. The space is then asked as any other is.
//
// The language is Synaptic's grammar of English with its words (the folder grammar: en.grammar, en.words). Nothing is learned from a
// text and no word is counted. The reader comes compiled with the language (src/reading.synaptic), and a program that calls `read_into`
// needs no import for it.
//
/// What the text in a file says, put into a space; the number of facts it says. The file is read a stretch at a time and nothing of it
/// is kept but what it says, so that it may be larger than memory; the space it is read into holds what it says.
def read_into(S: Space, path: String) -> Result<Int, String> with actor_io, io {
  let number = try reading_open(path);
  var facts = 0;
  var stretch = try reading_next(number);
  while (len(stretch) > 0) {
    facts += put_stretch(S, stretch);
    stretch = try reading_next(number);
  }
  return Ok(facts);
}

// What a stretch says, as the reader gives it (ReadingText, Next). Where a thing may not lie in what it is said to be, that is a link: two
// sentences may say each of two things to be the other, of which what is said first holds, and nothing lies in a pair or a circle.
private def put_stretch(S: Space, stretch: List<List<String>>) -> Int with actor_io {
  put(S, stretch[0]);
  var holders: List<List<String>> = [];
  for other in stretch[2] {
    holders.append([other]);
  }
  for i in reading_put(S, stretch[1], in: holders) {
    link(S, stretch[1][i], stretch[6][0], stretch[2][i]);
  }
  link(S, stretch[3], stretch[4], stretch[5]);
  return len(stretch[1]) + len(stretch[3]);
}
)synaptic";

const char kReadingLanguage[] = R"synaptic(// std:reading.language - the language a text is read in, as a space holds it: the thing "grammar", what is the same whatever is read
// (the templates of the links, the endings and the patterns that words fill, the suffixes that make a word of another, the closed
// classes, every list of words the reader goes by, and which word a phrase belongs to); and the thing "words", the stems that fill the
// patterns, WordNet's words and first names, each with the pattern it fills and what it says of the phrases beside it.
//
// Both are parts of a space, made once and loaded as they are (grammar/en.grammar, grammar/en.words). Everything in them is an entry of
// the one index:
//
//   "w:not"        a word the grammar names itself             "s:dog"    a stem, or a form of one that no ending makes
//   "=modal"       a list, with a link to each of its members  "-ing"     what a word may end in (in the sphere "suffixes")
//   "y:food"       a type of things
//
// The code here and in the reader names a list, and no word that is in it: is_in(word, "modal"), the("word it goes by"). A program that
// keeps things of its own beside the language gives its space: `import "std:reading.language" in Mine;`.
private import "std:links" in ReadingLanguage;
private import "std:hash";
private import "std:list" as list;
private import "std:text";

space ReadingLanguage {
  seed: 1,
}

const GRAMMAR = "grammar";
const WORDS = "words";

// The two sections loaded, those that are not there yet.
def know(grammar: Bytes, words: Bytes) -> Result<Unit, String> with actor_io {
  if (!knows(GRAMMAR)) {
    try load(ReadingLanguage, grammar);
  }
  if (!knows(WORDS)) {
    try load(ReadingLanguage, words);
  }
  return Ok();
}

// Whether the words loaded are made for this grammar.
def goes_with(grammar: Bytes) -> Result<Unit, String> {
  let its = hex(sha256(grammar));
  if (grammar_of_words() != its) {
    return Err("these words are not the grammar's: they fill the patterns of " + grammar_of_words() + ", and this one is " + its);
  }
  return Ok();
}

// Whether a section is loaded.
def knows(section: String) -> Bool {
  return grade(fixed ReadingLanguage, section) > 0;
}

// The SHA-256 of the grammar whose patterns the loaded words fill, in hexadecimal.
def grammar_of_words() -> String {
  return tagged(tags(fixed ReadingLanguage, WORDS), "grammar:");
}

// WordNet's license, which every copy of what is made from it carries.
def notice() -> String {
  return tagged(tags(fixed ReadingLanguage, WORDS), "notice:");
}

private def tagged(tags: List<String>, of: String) -> String {
  for t in tags {
    if (starts_with(t, of)) {
      return slice(t, len(of), len(t));
    }
  }
  return "";
}

// An entry as it is written: "not" of "w:not", "-ness" of itself.
private def written(entry: String) -> String {
  return match (len(entry) > 2 && slice(entry, 1, 2) == ":") {
    true => slice(entry, 2, len(entry)),
    false => entry,
  };
}

// The members of a list, in its order.
kept def members(of: String) -> List<String> {
  return list.collect(match all ("=" + of) -["has"]-> () in fixed ReadingLanguage, fn(l: List<String>) => written(l[2]));
}

// The endings in a list, as they are written at a word's end: "al" for "-al" of "of-a-kind".
kept def endings_in(of: String) -> List<String> {
  return list.collect(members(of), fn(e: String) => slice(e, 1, len(e)));
}

// The lists a word is in.
kept def lists_of(word: String) -> List<String> {
  return lists_with("w:" + word);
}

def lists_with(entry: String) -> List<String> {
  return list.collect(match all (entry) <-["has"]- () in fixed ReadingLanguage, fn(l: List<String>) => slice(l[2], 1, len(l[2])));
}

// Whether a word is in a list: is_in(w, "modal").
def is_in(word: String, of: String) -> Bool {
  return list.contains(lists_of(word), of);
}

// The word that goes by what it stands for: the("not") the one that denies, the("suffix-being") "-ness".
kept def the(role: String) -> String {
  let its = members("word:" + role);
  assert(len(its) == 1, "the grammar has no word for " + role);
  return its[0];
}

// An ending that goes by what it does, as it is written at a word's end: "ing" for the("doing-ending").
kept def ending(role: String) -> String {
  let its = the(role);
  return slice(its, 1, len(its));
}

// What the grammar links a word of its own to: what a table tells it as (">of-helpers"), and what it is made of ("-th").
kept def links_of(word: String) -> List<List<String>> {
  return match all ("w:" + word) -[]-> () in fixed ReadingLanguage;
}

// What a word is told as by a table: "be" for "is" by "of-helpers". None for one that is not in it.
def told_as(word: String, table: String) -> Option<String> {
  for l in links_of(word) {
    if (l[1] == ">" + table) {
      return Some(written(l[2]));
    }
  }
  return match (is_in(word, table)) {
    true => Some(word),
    false => None,
  };
}

// The rules by which an ending becomes another, in the order they are tried: ["??ied", "y"].
kept def changes(of: String) -> List<List<String>> {
  return list.collect(match all ("=" + of) -[]-> () in fixed ReadingLanguage, fn(l: List<String>) => split(l[1], ">"));
}

// The rule of a suffix: what a word ends in, what stood there in the word it is made of, the suffix's entry, and what else is said.
struct Making {
  ending: String,
  was: String,
  suffix: String,
  of: String,
}

// The rules of a list of suffixes that a word with these last two letters may be made by, in the order they are tried.
kept def makings(of: String, last: String) -> List<Making> {
  return list.keep(all_makings(of), fn(m: Making) => slice(m.ending, max(0, len(m.ending) - 2), len(m.ending)) == last);
}

kept def all_makings(of: String) -> List<Making> {
  return list.collect(match all ("=" + of) -[]-> () in fixed ReadingLanguage, fn(l: List<String>) -> Making {
    let words = split(l[1], " ");
    let rule = split(words[len(words) - 1], ">");
    return Making(rule[0], rule[1], l[2], match (len(words) > 1) {
      true => words[0],
      false => "",
    });
  });
}

// The word that a word is made of in a way no rule says, and by which suffix: "long" of "length", by "-th".
def made_otherwise(word: String) -> Option<Making> {
  for l in links_of(word) {
    if (starts_with(l[1], "-")) {
      return Some(Making(word, written(l[2]), l[1], "a"));
    }
  }
  return None;
}

// What a word says of the phrases beside it and of what it is, by the tags of its stem: "noun:with", "is:food" (std:reading.phrases).
kept def says_of(word: String) -> List<String> {
  return match (grade(fixed ReadingLanguage, "s:" + word) > 0) {
    true => tags(fixed ReadingLanguage, "s:" + word),
    false => match (grade(fixed ReadingLanguage, "w:" + word) > 0) {
      true => tags(fixed ReadingLanguage, "w:" + word),
      false => [],
    },
  };
}

// Two types beside a preposition that tell where its phrase belongs: the noun's or the verb's, and its object's.
struct Pair {
  noun: Bool,
  preposition: String,
  of: String,
  object: String,
}

kept def pairs() -> List<Pair> {
  return list.collect(match all ("=phrase:pair") -[]-> () in fixed ReadingLanguage, fn(l: List<String>) -> Pair {
    let says = split(l[1], " ");
    return Pair(says[0] == "noun", says[1], says[2], written(l[2]));
  });
}
)synaptic";

const char kReadingEnglish[] = R"synaptic(// std:reading.english - the words the reader and the questions go by, and what a word is made of. No word stands here: which lists there are, what a word becomes
// and which words there are is asked of the space (std:reading.language), and the code names a list by what it is for: "women" is "woman" with
// the ending for many. A word the space does not have is read by the rules of the endings. What a word is in a sentence, and what it is
// joined to, is the linkage's to say (std:reading.facts).
private import "std:links";
private import "std:list" as list;
private import "std:set";
private import "std:text";
private import "std:reading.language";

// The stems a word is a form of by any of these endings, itself where a form is the stem ("cut").
def stems_by(w: String, endings: List<String>) -> List<String> {
  var out: List<String> = [];
  for f in links_forms(w) {
    if (list.contains(endings, f.ending) && !list.contains(out, f.stem)) {
      out.append(f.stem);
    }
  }
  return out;
}

// Whether a word is one of the verbs the grammar was given.
def is_known_verb(w: String) -> Bool {
  return len(links_forms_by(w, the("ending-past"))) > 0;
}

// What a rule of endings makes of a word, "" where it does not fit: ["?Cy", "ied"] puts "ied" in the place of a "y" that has a letter and
// one that is no vowel before it.
def changed(w: String, rule: List<String>) -> String {
  let left = bytes(rule[0]);
  var k = 0;
  while (k < len(left) && (left[k] == 63 || left[k] == 67)) {
    k += 1;
  }
  let ending = slice(rule[0], k, len(left));
  let n = len(w) - len(ending);
  if (n < k || n < 1 || !ends_with(w, ending)) {
    return "";
  }
  for i in 0 .. k {
    if (left[i] == 67 && list.contains(members("vowel"), slice(w, n - k + i, n - k + i + 1))) {
      return "";
    }
  }
  return slice(w, 0, n) + rule[1];
}

// What a word may be, as the entries the grammar and its words have for it say after it: ".n" of "dog.n".
def classes(w: String) -> List<String> {
  return list.collect(links_forms(w), fn(f: LinkForm) => slice(f.entry, len(w), len(f.entry)));
}

// Whether a word is listed as a common noun.
def noun_class(w: String) -> Bool {
  return list.any(classes(w), fn(c: String) => starts_with(c, ".n-") || list.contains([".n", ".s", ".t", ".i", ".p"], c));
}

// Whether it is listed at all.
def listed(w: String) -> Bool {
  return len(classes(w)) > 0;
}

// Whether it is listed as a noun for one of its kind, or for what is not counted.
def is_one(w: String) -> Bool {
  return list.any(classes(w), fn(c: String) => c == ".n" || starts_with(c, ".n-"));
}

// A noun's base form, by the forms that are no rule's, the rules of endings and the words there are: "feet" is "foot", "poodles" is "poodle",
// "species" itself.
def singular(w: String) -> String {
  if (is_in(w, "one-and-many")) {
    return w;
  }
  match (told_as(w, "one-of")) {
    Some(one) => {
      return one;
    }
    None => {
    }
  }
  // the noun the rules make of it, unless the words have it as the many of others: "bases" is of "base", "feet" of "foot"
  let of = list.keep(stems_by(w, [the("ending-many")]), fn(one: String) => one != w);
  for rule in changes("one-of-many") {
    let one = changed(w, rule);
    if (one != "" && is_one(one)) {
      return match (len(of) == 0 || one == w || list.contains(of, one)) {
        true => one,
        false => of[0],
      };
    }
  }
  if (len(of) > 0 && !is_one(w)) {
    return of[0];
  }
  // a word that is not listed: "robustnesses", "thermometries"
  if (!listed(w)) {
    for rule in changes("one-of-unknown") {
      let one = changed(w, rule);
      if (one != "") {
        return one;
      }
    }
  }
  return w;
}

// What a name may be called for one of what it is asked by for many ("bacteria": "bacterium"; "blood vessels": "blood vessel"), by its last
// word's own form or by the rules: which of them it is, the program's names tell.
def ones_of(name: String) -> List<String> {
  let words = split(lower(name), " ");
  let w = words[len(words) - 1];
  let before = slice(lower(name), 0, len(name) - len(w));
  var out: List<String> = [];
  for one in list.concat(match (told_as(w, "one-of")) {
    Some(one) => [one],
    None => [],
  }, stems_by(w, [the("ending-many")])) {
    out.append(before + one);
  }
  for rule in changes("one-of-many") {
    let one = changed(w, rule);
    if (one != "") {
      out.append(before + one);
    }
  }
  return out;
}

// A verb's base form. `past` and `doing`: whether the word may be a past form or a participle, and an "-ing" form, which how it is linked
// tells: "found" is of "find", but the "found" of "they found cities" is itself.
def verb_told(form: String, past: Bool, doing: Bool) -> String {
  let w = without_not(form);
  match (told_as(w, "of-helpers")) {
    Some(of) => {
      return of;
    }
    None => {
    }
  }
  if (past) {
    match (verb_of_past(w)) {
      Some(of) => {
        return of;
      }
      None => {
      }
    }
  }
  // "stopping", "quizzes": a form that the rules make no verb of, or another
  let of = stems_by(w, [the("ending-doing"), the("ending-one")]);
  if (len(of) > 0 && !list.contains(of, by_rules(w, match (ends_with(w, ending("many-ending"))) {
    true => changes("verb-of-one"),
    false => changes("verb-of-doing"),
  }))) {
    return of[0];
  }
  for tried in [Endings(past, changes("verb-of-past")), Endings(doing, changes("verb-of-doing")), Endings(true, changes("verb-of-one"))] {
    if (tried.may) {
      for rule in tried.rules {
        let of = changed(w, rule);
        if (of != "" && is_base(of)) {
          return of;
        }
      }
    }
  }
  return w;
}

// Whether a word is listed as a verb's base form: "range", and not "rang".
def is_base(w: String) -> Bool {
  return list.any(classes(w), fn(c: String) => ends_with(c, ".v"));
}

// The verb whose past or participle a word is: of several, one it is no regular form of ("found" is of "find"), else the one the rules make
// of it ("hoped" is of "hope").
def verb_of_past(w: String) -> Option<String> {
  let of = stems_by(w, [the("ending-past"), the("ending-done")]);
  if (len(of) == 0) {
    return None;
  }
  for verb in of {
    if (verb != w && regular(verb) != w) {
      return Some(verb);
    }
  }
  let by = by_rules(w, changes("verb-of-past"));
  return Some(match (list.contains(of, by)) {
    true => by,
    false => of[0],
  });
}

// The first verb that rules of endings make of a form, "" where they make none.
def by_rules(w: String, rules: List<List<String>>) -> String {
  for rule in rules {
    let of = changed(w, rule);
    if (of != "" && is_base(of)) {
      return of;
    }
  }
  return "";
}

struct Endings {
  may: Bool,
  rules: List<List<String>>,
}

def verb_base(form: String) -> String {
  return verb_told(form, true, true);
}

// A verb without the "not" written into it: "does" of "doesn't".
def without_not(w: String) -> String {
  if (ends_with(w, ending("not-in-a-verb")) && len(w) > len(ending("not-in-a-verb"))) {
    return slice(w, 0, len(w) - len(ending("not-in-a-verb")));
  }
  return match (told_as(w, "without-not")) {
    Some(verb) => verb,
    None => w,
  };
}

// Whether a word that says what a thing is like can be a participle by its form: "trained", "known".
def participle_form(form: String) -> Bool {
  let w = lower(form);
  return ends_with(w, ending("past-ending")) || is_some(told_as(w, "of-helpers")) || len(stems_by(w, [the("ending-past"), the("ending-done")])) > 0;
}

// The participle of a verb that bids, lets or helps someone do something, from its base: "tell" -> "told", "permit" ->
// "permitted", "require" -> "required"; whoever is had to do something is made to. Of several the verb's own form, where it is one: "cost".
def participle(base: String) -> String {
  match (told_as(base, "participle-said-as")) {
    Some(w) => {
      return w;
    }
    None => {
    }
  }
  let its = links_forms_by(base, the("ending-done"));
  if (list.contains(its, base)) {
    return base;
  }
  return match (len(its) > 0) {
    true => its[len(its) - 1],
    false => regular(base),
  };
}

// The forms a question may give a verb in, as the verb's base: "causes" -> "cause", "found" -> "find" or "found". Of a word that is no
// verb's form, what the rules make of it: "googles" -> "google" or "googl"; what is no verb stands for nothing, so it does no harm.
def asked_verbs(form: String) -> List<String> {
  let w = without_not(lower(form));
  let of = match (told_as(w, "of-helpers")) {
    Some(verb) => [verb],
    None => stems_by(w, [the("ending-past"), the("ending-done"), the("ending-doing"), the("ending-one")]),
  };
  if (len(of) > 0) {
    return list.dedup(list.concat(list.keep(of, fn(v: String) => v != w), [w]));
  }
  var out = [w];
  for rule in changes("verb-of-one") {
    out.append(changed(w, rule));
  }
  // "hoped" is of "hope", whose past it is, and not of "hop"
  for rule in changes("verb-of-past") {
    let of = changed(w, rule);
    if (of != "" && regular(of) == w) {
      out.append(of);
    }
  }
  return list.keep(list.dedup(out), fn(v: String) => v != "");
}

// The past form a verb would have were it regular: "caused", "carried", "maked".
def regular(base: String) -> String {
  for rule in changes("past-of-verb") {
    let past = changed(base, rule);
    if (past != "") {
      return past;
    }
  }
  return base;
}

// The word a verb is known by, so that "cause" and "caused", "make" and "made" are seen to be one: the verb itself, or, of one the
// grammar was not given ("google"), its regular past, which its participle can be told by too. `done`: the word stands where a participle
// does ("caused" in "is caused by"); "" when it is none.
def verb_mark(w: String, done: Bool) -> String {
  if (!done) {
    return mark_of(w);
  }
  match (match (told_as(w, "of-helpers")) {
    Some(of) => Some(of),
    None => verb_of_past(w),
  }) {
    Some(of) => {
      return mark_of(of);
    }
    None => {
    }
  }
  return match (ends_with(w, ending("past-ending"))) {
    true => w,
    false => "",
  };
}

// Both marks of a word (verb_mark), so that of the many kinds of link of a program each word is looked up once (compiled.synaptic, Words).
struct Marks {
  verb: String,
  done: String,
}

def marked(marks: Map<String, Marks>, w: String, done: Bool) -> String {
  return match (get(marks, w)) {
    Some(m) => match (done) {
      true => m.done,
      false => m.verb,
    },
    None => verb_mark(w, done),
  };
}

def mark_of(base: String) -> String {
  return match (is_known_verb(base)) {
    true => base,
    false => regular(base),
  };
}

// The mark of the verb that a suffix left this of, as it is before the verb's own endings: "plann" of "planner" ("planning"), "carri" of
// "carrier" ("carried"), "bak" of "baker".
def mark_of_left(left: String) -> String {
  let doing = stems_by(left + ending("doing-ending"), [the("ending-doing")]);
  return match (len(doing) > 0) {
    true => doing[0],
    false => verb_mark(left + ending("past-ending"), true),
  };
}

// ---------------------------------------------------------------- nouns made of other words
// "Production" and "producer" are other words of "produce", "toxicity" of "toxic", "leadership" of "leader": a suffix makes a
// noun of a verb (the doing, or who does it), of an adjective (being so) or of another noun. The suffixes are entries of the
// space, with the rules that make a word by them. Which verbs, adjectives and nouns there are is asked of whoever has them: those a program says facts by.
struct Made {
  of: String,
  stem: String,
  suffix: String,
}

// The rules of the suffixes are three lists, each asked for by a word's last two letters, so that one look tells of most words that they are
// made of nothing: "of-verb" what a verb takes; "of-adjective" the endings that are made of an adjective whatever the program has, and
// tell which; "of-word" those that may be made of an adjective ("a") or a noun ("n") the program has, in the order they are tried:
// "colonist" of "colony" before "colon".
// The suffixes, each once.
def suffixes() -> List<String> {
  let all = list.concat(list.concat(all_makings("of-verb"), all_makings("of-adjective")), all_makings("of-word"));
  return set_of(list.concat(list.collect(all, fn(m: Making) => m.suffix), [the("suffix-of-measure")])).values();
}

// What such a noun is made of, as one key: the entry it has in the space (world.synaptic), but for a noun, which has its name's.
def Made.key(m: Made) -> String {
  return m.of + " " + m.stem;
}

// Whether such a noun is who does it ("producer"), not the doing.
def Made.is_doer(m: Made) -> Bool {
  return m.of == "v" && list.contains(lists_with(m.suffix), "suffix-doer");
}

// The end of its stem's doing that a word joins such a noun (`noun`) to: 1 to whom or what it is done to, "production of oil",
// "producer of oil", "the city's founder"; -1 to who does it, "production by farmers", "the farmers' production", or, by a noun
// made of an adjective, to what is so, "the toxicity of mercury", "mercury's toxicity"; 0 to neither, as by one made of a noun.
// "Of" may give the doer too ("the arrival of the ship"), which the words alone do not tell apart: what is found by it is shown
// as the noun says it.
def Made.joins(m: Made, noun: String, word: String) -> Int {
  let of = word == the("of");
  let owned = word == the("owned-by");
  if (m.of == "v") {
    return match (m.is_doer()) {
      true => match (of || owned) {
        true => 1,
        false => 0,
      },
      false => match (of) {
        true => 1,
        false => match (owned || word == the("by")) {
          true => -1,
          false => 0,
        },
      },
    };
  }
  if (m.of != "a" || list.contains(lists_with(m.suffix), "suffix-teaching") || is_in(noun, "how-much")) {
    return 0;
  }
  return match (owned || of && !is_in(noun, "of-its-object")) {
    true => -1,
    false => 0,
  };
}

// Whether a word after "be" says what its subject is or how: "toxic" of "be toxic to", "part" of "be part of". Not one that says
// where it is, or which way ("in", "up"), nor one that measures it against another thing ("more toxic than lead" need not be toxic).
def says_what(w: String) -> Bool {
  return !is_in(w, "says-no-quality");
}

// The word that a suffix makes this noun of, and the suffix: a verb where there is one, else an adjective or a noun. `used`: whether
// a stem ("v" and a verb's mark, "a", "n") is one.
def made_of(word: String, used: Fn(String, String) -> Bool) -> Made {
  let ending = slice(word, max(0, len(word) - 2), len(word));
  let otherwise = made_otherwise(word);
  if (is_none(otherwise) && list.all(["of-verb", "of-adjective", "of-word"], fn(of: String) => len(makings(of, ending)) == 0)) {
    return Made("", "", "");
  }
  // two words written as one say nothing ("toxicity/mobility"); of "better-quality" it is the last part that tells
  for mark in ["/", ",", "=", ".", "_"] {
    if (contains_text(word, mark)) {
      return Made("", "", "");
    }
  }
  let parts = split(word, "-");
  let last = parts[len(parts) - 1];
  if (!is_in(last, "not-of-verb")) {
    for m in makings("of-verb", ending) {
      let n = len(word) - len(m.ending);
      if (n < 1 || !ends_with(word, m.ending)) {
        continue;
      }
      let stem = slice(word, 0, n) + m.was;
      // a verb drops its -e before a vowel: "career" is of no "care", but "seeing" of "see"
      let vowel = m.was == "" && list.contains(members("vowel"), slice(m.ending, 0, 1));
      if (len(stem) < 2 || vowel && is_in(slice(stem, len(stem) - 1, len(stem)), "dropped") && !list.any(endings_in("not-dropped"), fn(e: String) => ends_with(stem, e))) {
        continue;
      }
      // what is left takes the verb's -ing or -ed as it took the suffix: "planner", "planning"; "carrier", "carried"; "baker", "baked"
      let as_left = mark_of_left(match (is_in(slice(stem, len(stem) - 1, len(stem)), "dropped")) {
        true => slice(stem, 0, len(stem) - 1),
        false => stem,
      });
      for mark in match (vowel) {
        true => [as_left],
        false => [as_left, verb_mark(stem, false)],
      } {
        if (used("v", mark)) {
          return Made("v", mark, m.suffix);
        }
      }
    }
  }
  match (otherwise) {
    Some(m) => {
      return Made(m.of, m.was, m.suffix);
    }
    None => {
    }
  }
  if (last != "" && !is_in(last, "not-of-word")) {
    for m in makings("of-adjective", ending) {
      let n = len(word) - len(m.ending);
      // "self-awareness" is being self-aware, but "high-density" is no being "high-dense"
      if (n > 0 && last != m.ending && ends_with(word, m.ending) && (n > 1 || m.was != "") && (len(parts) == 1 || m.suffix == the("suffix-being"))) {
        return Made("a", slice(word, 0, n) + m.was, m.suffix);
      }
    }
    for m in makings("of-word", ending) {
      let n = len(word) - len(m.ending);
      if (n < 3 || !ends_with(word, m.ending)) {
        continue;
      }
      let stem = slice(word, 0, n) + m.was;
      for of in ["n", "a"] {
        if (contains_text(m.of, of) && used(of, stem)) {
          return Made(of, stem, m.suffix);
        }
      }
    }
  }
  return Made("", "", "");
}

// Whether a verb says what its subject is or has, which is never said from the other side: nothing "is become by" a thing.
def has_no_passive(base: String) -> Bool {
  return is_in(base, "no-passive");
}

def is_modal(w: String) -> Bool {
  return is_in(w, "modal");
}

// Whether "not" is written into a verb: "aren't".
def has_not(w: String) -> Bool {
  return ends_with(w, ending("not-in-a-verb")) && len(w) > len(ending("not-in-a-verb"));
}

// The words that deny what they stand with.
def is_not(w: String) -> Bool {
  return is_in(w, "not") || has_not(w);
}

// The words that are listed as nouns that name nothing by themselves: pronouns, and a few prepositions.
def names_nothing(w: String) -> Bool {
  return is_in(w, "names-nothing");
}

// The words of quantity and sort: with "of" they stand for what they are of ("a number of animals", "one of the scholars").
def is_quantity(w: String) -> Bool {
  return is_in(w, "quantity");
}

// Whether a word is listed as the plural of a common noun.
def is_plural_noun(w: String) -> Bool {
  return list.contains(classes(w), ".n") && singular(w) != w && noun_class(singular(w));
}

def is_long_dash(w: String) -> Bool {
  let b = bytes(w);
  return len(b) == 3 && b[0] == u8(226) && b[1] == u8(128) && (b[2] == u8(147) || b[2] == u8(148));
}

// The number of the month a word names, 0 for none.
def month_number(w: String) -> Int {
  let as_written = lower(replace(w, ".", ""));
  let l = unwrap_or(told_as(as_written, "month-other"), as_written);
  for names in [members("month"), members("month-short")] {
    for k in 0 .. len(names) {
      if (l == names[k]) {
        return k + 1;
      }
    }
  }
  return 0;
}

// The whole number a word writes, -1 for none.
def whole_of(w: String) -> Int {
  if (len(w) == 0 || len(w) > 4) {
    return -1;
  }
  var v = 0;
  for b in bytes(w) {
    if (b < 48 || b > 57) {
      return -1;
    }
    v = v * 10 + int(b) - 48;
  }
  return v;
}

// ---------------------------------------------------------------- what a name says
// The noun a kind's name ends in: "production" of "crop production"; "" for a name with a preposition in it, whose noun stands
// before the preposition ("barrier to trade").
def head_word(name: String) -> String {
  return match (contains_text(name, " ")) {
    true => head_of(split(name, " ")),
    false => name,
  };
}

def head_of(words: List<String>) -> String {
  for i in 0 .. len(words) - 1 {
    if (is_in(words[i], "ends-a-kind")) {
      return "";
    }
  }
  return words[len(words) - 1];
}

// The kinds a kind's own name says it is, the narrowest first: an English noun stands after the words that narrow it, so "low
// air quality" is "air quality", and that is "quality". No more than that is said by a name with a preposition in it, whose
// noun stands before the preposition ("barrier to trade"), nor past a word that unmakes what follows it ("former president").
def wider_names(name: String) -> List<String> {
  let words = split(name, " ");
  if (head_of(words) == "") {
    return [];
  }
  var out: List<String> = [];
  var at = 0;
  for i in 1 .. len(words) {
    if (is_in(lower(words[i - 1]), "unmakes")) {
      return out;
    }
    at += len(words[i - 1]) + 1;
    out.append(slice(name, at, len(name)));
  }
  return out;
}

// ---------------------------------------------------------------- persons and things
// What a common noun is marked with, for each way it is listed: "h" for a person ("actor.n-h"), "m" for a man, "f" for a
// woman, "u" for what is not counted, "" for no mark. Nothing for a word it does not list.
def noun_marks(w: String) -> List<String> {
  var out: List<String> = [];
  for c in classes(w) {
    if (starts_with(c, ".n-")) {
      out.append(slice(c, 3, len(c)));
    } else if (list.contains([".n", ".s", ".t", ".i"], c)) {
      out.append("");
    }
  }
  return out;
}

// Whose given name a word is: "m" a man's, "f" a woman's, "b" either's; "" for a word that is none, or a place's too ("Paris").
def given_name(w: String) -> String {
  var out = "";
  for c in classes(w) {
    if (c == ".l") {
      return "";
    }
    if (list.contains([".m", ".f", ".b"], c)) {
      let mark = slice(c, 1, 2);
      out = match (out == "" || out == mark) {
        true => mark,
        false => "b",
      };
    }
  }
  return out;
}

// Whether a name is listed as a place's: "Uganda".
def is_place(name: String) -> Bool {
  return list.any(classes(replace(name, " ", "_")), fn(c: String) => ends_with(c, ".l"));
}

// Whose title a word before a name is: "m" a man's, "f" a woman's, "b" either's; "" for none. "President" and "King" are nouns for
// persons before a name.
def title_of(w: String) -> String {
  let t = replace(w, ".", "");
  if (is_in(t, "title-man")) {
    return "m";
  }
  if (is_in(t, "title-woman")) {
    return "f";
  }
  if (is_in(t, "title-either")) {
    return "b";
  }
  let marks = noun_marks(lower(w));
  if (list.contains(marks, "h")) {
    return "b";
  }
  return match (list.contains(marks, "m")) {
    true => "m",
    false => match (list.contains(marks, "f")) {
      true => "f",
      false => "",
    },
  };
}

// Whether a word is written in capitals alone: "NASA".
def is_all_capitals(w: String) -> Bool {
  let b = bytes(w);
  return len(b) > 1 && !list.any(b, fn(c: U8) => c < 65 || c > 90);
}

// Whether a noun names a time, which nothing said after it is said of: "In recent years companies grew. They ...".
def is_time(w: String) -> Bool {
  return is_in(singular(w), "time");
}
)synaptic";

const char kReadingPhrases[] = R"synaptic(// std:reading.phrases - which word a phrase belongs to, where the grammar lets it hang from the noun before it and from the verb: "ate the cake with a
// fork", "ate the cake with cherries". What tells them apart are lists and links of the grammar's section, in this order, and what each
// word says by them and by WordNet's types is said by the tags of its stem in the words' section (std:reading.language):
//
//   "noun:with"   as a noun, or an -ing form, it takes a phrase with it      "near:on"   as a noun, it lies in a type that does
//   "verb:with"   as a verb, it does beside an object                        "how:with"  after it, it says how the verb is done
//   "is:food"     the types it is of                                         "may:food"  and those it is of by any of its senses
private import "std:list" as list;
private import "std:text";
private import "std:reading.language";

enum Side {
  Either,
  OfNoun,
  OfVerb,
}

// A word beside a phrase: the base form of what it names, and of the verb it is a form of ("" for none), and whether it is a year,
// or a time.
struct Beside {
  name: String,
  verb: String,
  year: Bool,
  time: Bool,
}

// Whether a word says this of itself: says("fork", "is:tool").
def says(word: String, what: String) -> Bool {
  return list.contains(says_of(word), what);
}

// Whether a noun takes a phrase with a preposition: by itself, or as an -ing form of a verb that takes it.
def takes(n: Beside, preposition: String) -> Bool {
  return says(n.name, "noun:" + preposition) || n.verb != "" && (says(n.verb, "noun:" + preposition) || says(n.verb, "verb:" + preposition));
}

// Which side the phrase of `preposition` belongs to, between what hangs before it: the verbs it may be said of, the nouns (each a
// list's items, or one), and what the preposition holds.
def side(preposition: String, verbs: List<Beside>, nouns: List<Beside>, objects: List<Beside>) -> Side {
  if (len(objects) == 0) {
    return Either;
  }
  if (list.all(nouns, fn(n: Beside) => n.year || is_in(n.name, "phrase:empty"))) {
    return OfVerb;
  }
  if (says(objects[0].name, "how:" + preposition)) {
    return OfVerb;
  }
  let listed = list.any(nouns, fn(n: Beside) => takes(n, preposition));
  if (!listed && is_in(preposition, "phrase:when") && list.all(objects, fn(o: Beside) => o.year || o.time || says(o.name, "is:time"))) {
    return OfVerb;
  }
  if (listed) {
    return OfNoun;
  }
  if (list.any(verbs, fn(v: Beside) => says(v.verb, "verb:" + preposition))) {
    return OfVerb;
  }
  for x in pairs() {
    if (x.preposition == preposition && list.any(objects, fn(o: Beside) => says(o.name, "may:" + x.object))) {
      if (x.noun && list.any(nouns, fn(n: Beside) => says(n.name, "is:" + x.of))) {
        return OfNoun;
      }
      if (!x.noun && list.any(verbs, fn(v: Beside) => says(v.verb, "is:" + x.of))) {
        return OfVerb;
      }
    }
  }
  if (list.any(nouns, fn(n: Beside) => says(n.name, "near:" + preposition))) {
    return OfNoun;
  }
  if (is_in(preposition, "phrase:of-verb")) {
    return OfVerb;
  }
  if (is_in(preposition, "phrase:of-noun")) {
    return OfNoun;
  }
  return Either;
}

// How many of the kinds of things ("kind-food") both of two nouns are of.
def alike(a: String, b: String) -> Int {
  return len(list.keep(says_of(a), fn(t: String) => starts_with(t, "is:kind-") && says(b, t)));
}

// How a noun stands in a list before a compound noun: "cough" in "cough and cold medicine".
struct Listed {
  bare: Bool,
  own: Bool,
  several: Bool,
}

// Whether what stands first in a list says of what kind the last word is, as the word right before that does: "cough and cold
// medicine" names two medicines, "durability and water resistance" does not.
def shares_with(first: String, middle: String, head: String, as: Listed) -> Bool {
  if (first == middle) {
    return false;
  }
  let near = alike(first, middle);
  let far = alike(first, head);
  let general = says(head, "is:general");
  if (as.own) {
    return near > far + 1;
  }
  if (as.several) {
    return as.bare && far <= near || general && near > far;
  }
  return general && far <= near + 1 || as.bare && far <= near || near > far;
}
)synaptic";

const char kReadingPronouns[] = R"synaptic(// std:reading.pronouns - what a pronoun stands for: "It relieves pain" after "Aspirin is a drug" says it of aspirin. The reader (std:reading.facts) gives
// for each sentence what it names and its pronouns, with how each is linked; here fixed rules say, in the order of the text, which
// of the names a pronoun stands for, and the reader then reads the sentence with that name in its place.
//
// The rules, for a pronoun and the names that fit it, by number and by what the dictionary says they are, persons or things:
//   1  In its own sentence, what stands before it: a possessive ("its") is of who does what its verb says; any other stands for no
//      other name of its own clause, but for the subject of another clause there, or, when no subject fits, its one object that does.
//   2  Else the subject of the sentence before, in the same paragraph; when that does not fit, the one subject of another clause there,
//      or what someone there has, that does; and for "he" and "she", the one other person.
//   3  What stands before the subject of its sentence may be of that subject: "Despite its price, copper sells well". So when nothing
//      before it fits, it stands for that, and for none when what fits before is another.
//   4  When two names fit alike it stands for none, and what is said of it is no fact: the text does not say which is meant.
// "It" that the grammar reads as a filler ("it rains", "it is clear that ...", "it was Anna who ...") stands for nothing.
private import "std:list" as list;
private import "std:text";
private import "std:reading.english";
private import "std:reading.language";

// The pronouns, one bit each: those that may stand for a name, or the one a word is.
const HE = 1;
const SHE = 2;
const IT = 4;
const THEY = 8;
// How a name or a pronoun stands in its clause: the subject of a main clause, the subject of another, an object, or neither.
const MAIN = 3;
const CLAUSE = 2;
const OBJECT = 1;
const OTHER = 0;

// A name as a pronoun takes it over: whether it is of a kind, and then whether it is said of the whole kind.
struct Who {
  name: String,
  kind: Bool,
  whole: Bool,
}

// Something a sentence names. `who`: its name; for a list as a whole, each of its names; none for what has no name to give
// ("this", "one of them", a pronoun that stands for none), which another pronoun may well mean.
struct Mention {
  at: Int,
  who: List<Who>,
  by: Int,
  sure: Bool,
  rank: Int,
}

// A pronoun of a sentence.
struct Pronoun {
  at: Int,
  by: Int,
  own: Bool,
  rank: Int,
  verb: Int,
  doers: List<Int>,
  apart: List<Int>,
  of: List<Int>,
}

def stands(w: String, which: String, by: Int) -> Int {
  return match (is_in(w, which)) {
    true => by,
    false => 0,
  };
}

// What the pronoun of a word is, 0 for a word that is none.
def pronoun_of(w: String) -> Int {
  return stands(w, "he", HE) | stands(w, "she", SHE) | stands(w, "it", IT) | stands(w, "they", THEY);
}

// What may stand for a name, and whether that is known.
struct Sort {
  by: Int,
  sure: Bool,
}

// The sort of a common noun, by the dictionary's marks: "actor.n-h" a person, "aunt.n-f" a woman, "uncle.n-m" a man, "owner.n-e" a
// person or a thing; else a thing.
def sort_of_noun(w: String) -> Sort {
  let marks = noun_marks(w);
  if (len(marks) == 0) {
    return Sort(IT, false);
  }
  if (list.contains(marks, "e")) {
    return Sort(HE | SHE | IT, false);
  }
  if (list.contains(marks, "h")) {
    return Sort(HE | SHE, true);
  }
  if (list.contains(marks, "m")) {
    return Sort(HE, true);
  }
  if (list.contains(marks, "f")) {
    return Sort(SHE, true);
  }
  return Sort(IT, true);
}

// The sort of a name, by its words: a title or a given name begins a person's; a place the dictionary lists, a word all in capitals
// ("NASA") and a name that ends in a noun for a thing ("Tennessee River") are things'. What the words do not tell is not known.
def sort_of_name(name: String, kind: Bool) -> Sort {
  if (kind) {
    return sort_of_noun(head_word(name));
  }
  var ws = split(name, " ");
  let first = ws[0];
  // "Figure 3"
  if (len(ws) == 2 && whole_of(ws[1]) >= 0) {
    let one = sort_of_noun(lower(first));
    if (one.sure) {
      return one;
    }
  }
  let last = ws[len(ws) - 1];
  let title = title_of(first);
  if (title != "" && len(ws) > 1) {
    return Sort(match (title) {
      "m" => HE,
      "f" => SHE,
      _ => HE | SHE,
    }, true);
  }
  let end = sort_of_noun(lower(last));
  let given = given_name(first);
  if (given != "") {
    // "James River" is no person, "John Brown" is one; what "John Deere Tractor" is, the words do not tell
    if (len(ws) > 1 && is_in(lower(last), "ends-names")) {
      return Sort(IT, true);
    }
    if (len(ws) > 2 && end.sure && end.by == IT && given_name(last) == "") {
      return Sort(HE | SHE | IT, false);
    }
    return Sort(match (given) {
      "m" => HE,
      "f" => SHE,
      _ => HE | SHE,
    }, true);
  }
  if (is_place(name) || is_place(last) || len(ws) == 1 && is_all_capitals(name)) {
    return Sort(IT, true);
  }
  // "Tennessee River"; "Standard Examiner" is a newspaper
  if (end.sure && end.by == IT && len(ws) > 1) {
    return end;
  }
  return Sort(HE | SHE | IT, false);
}

// The one name some that fit pronoun `by` stand for, or none: when they differ, or one of them has no name to give. For "he" and "she"
// those known to be persons come before those that are not; "it" is no name of its bearer that may be a person's ("Weiner").
def only(some: List<Mention>, by: Int) -> List<Who> {
  let known = list.keep(some, fn(n: Mention) => n.sure && by & (HE | SHE) != 0);
  let all = match (len(known) > 0) {
    true => known,
    false => some,
  };
  if (len(all) == 0 || list.any(all, fn(n: Mention) => n.who != all[0].who || by == IT && !n.sure && len(n.who) == 1 && !n.who[0].kind)) {
    return [];
  }
  return all[0].who;
}

// The subject a pronoun stands for among those of `all` that fit it; `others`: the other names that fit. A subject that is not
// known to be a person or a thing gives way to neither when another name is.
def by_subject(subjects: List<Mention>, others: List<Mention>, by: Int) -> List<Who> {
  if (!list.any(subjects, fn(n: Mention) => n.sure) && list.any(others, fn(n: Mention) => n.sure && n.who != subjects[0].who)) {
    return [];
  }
  return only(subjects, by);
}

// Whether some of `told` that pronoun `by` may stand for name the same: the same thing, or another of its kind.
def Who.is_named_in(w: Who, told: List<Mention>, by: Int) -> Bool {
  return list.any(told, fn(m: Mention) => m.by & by != 0 && len(m.who) == 1 && m.who[0].kind == w.kind && match (w.kind) {
    true => head_word(m.who[0].name) == head_word(w.name),
    false => m.who[0].name == w.name,
  });
}

// What pronoun `p` stands for, by the names of its sentence (`here`), those of the pronouns before it among them, and by those of the
// sentence before (rules 1 to 4 above). What its sentence calls by its name after the pronoun is not meant by it: "It increases the
// soil's capacity" is not said of soil.
def Pronoun.stands_for(p: Pronoun, here: List<Mention>, before: List<Mention>) -> List<Who> {
  let some = list.keep(here, fn(n: Mention) => !list.contains(p.of, n.at));
  let next = list.keep(some, fn(n: Mention) => n.rank == MAIN && n.at > p.at && n.by & p.by != 0);
  var who = p.fitting(some, before);
  if (p.rank < MAIN && len(next) > 0 && !list.any(here, fn(n: Mention) => n.rank == MAIN && n.at < p.at)) {
    let fits = list.any(some, fn(n: Mention) => n.at < p.at && n.by & p.by != 0) || list.any(before, fn(n: Mention) => n.by & p.by != 0);
    if (!fits) {
      return only([next[0]], p.by);
    }
    if (who != next[0].who) {
      return [];
    }
  }
  let told = list.keep(here, fn(n: Mention) => n.at > p.at);
  // nor does an object stand for the subject of its clause, whatever that is called: "They threatened them"
  let same = p.rank <= OBJECT && list.any(here, fn(n: Mention) => n.who == who && list.contains(p.doers, n.at));
  return match (!p.own && (same || len(who) == 1 && who[0].is_named_in(told, p.by))) {
    true => [],
    false => who,
  };
}

def Pronoun.fitting(p: Pronoun, here: List<Mention>, before: List<Mention>) -> List<Who> {
  let fit = list.keep(here, fn(n: Mention) => n.at < p.at && n.by & p.by != 0);
  if (p.own) {
    // whose: who does what its verb says, but for a name that fits as well between the two: "teachers tell parents of their child"
    let mine = list.keep(fit, fn(n: Mention) => list.contains(p.doers, n.at));
    if (len(mine) > 0) {
      return only(list.concat(mine, list.keep(fit, fn(n: Mention) => n.at > p.verb && list.contains(p.apart, n.at))), p.by);
    }
    if (len(fit) > 0) {
      return p.by_rank(fit, CLAUSE);
    }
    return p.from_before(before);
  }
  let near = list.keep(fit, fn(n: Mention) => !list.contains(p.apart, n.at) && n.rank > OTHER);
  if (len(near) > 0) {
    return match (p.rank > OBJECT) {
      true => p.by_rank(near, CLAUSE),
      false => only(near, p.by),
    };
  }
  return p.from_before(before);
}

// What a pronoun stands for among names of its sentence that fit it: the subject, of rank `least` or above, else the one other name.
def Pronoun.by_rank(p: Pronoun, some: List<Mention>, least: Int) -> List<Who> {
  let subjects = list.keep(some, fn(n: Mention) => n.rank >= least);
  if (len(subjects) == 0) {
    return only(some, p.by);
  }
  return by_subject(subjects, list.keep(some, fn(n: Mention) => n.rank < least), p.by);
}

// What a pronoun stands for in the sentence before: the subject of its main clause; when that does not fit, the one subject of
// another clause that does, and for "he" and "she" the one other person.
def Pronoun.from_before(p: Pronoun, before: List<Mention>) -> List<Who> {
  let fit = list.keep(before, fn(n: Mention) => n.by & p.by != 0);
  if (list.any(fit, fn(n: Mention) => n.rank == MAIN)) {
    return p.by_rank(fit, MAIN);
  }
  return only(list.keep(fit, fn(n: Mention) => n.rank == CLAUSE || p.by & (HE | SHE) != 0 && (n.sure || len(n.who) == 1 && n.who[0].kind)), p.by);
}

// The names a sentence gives and its pronouns, `next`: whether it is of the paragraph of the one before.
struct Mentions {
  named: List<Mention>,
  pronouns: List<Pronoun>,
  next: Bool,
}

// What each pronoun of the sentences of a text stands for: per sentence, by the pronoun's word, one name or those of a list.
def meant(told: List<Mentions>) -> List<Map<Int, List<Who>>> {
  var out: List<Map<Int, List<Who>>> = [];
  var before: List<Mention> = [];
  for s in told {
    if (!s.next) {
      before = [];
    }
    var here = s.named;
    var means: Map<Int, List<Who>> = map();
    for p in s.pronouns {
      let who = p.stands_for(here, before);
      if (len(who) > 0) {
        means[p.at] = who;
      }
      here.append(Mention(p.at, who, p.by, true, p.rank));
    }
    out.append(means);
    before = here;
  }
  return out;
}
)synaptic";

const char kReadingFacts0[] = R"synaptic(// std:reading.facts - what a text states between the things it names, read by Synaptic's grammar of English (std:links, grammar/), in
// which every word is a placeholder of the links its definitions may make (grammar/README.md). Synaptic reads each sentence into
// every linkage of the least cost that keeps the grammar's rules, and a fact is two names those links
// join. The kinds of relation are the grammar's: a kind is the path of link types between the two names and the base forms of
// the words on it that are no name ("be", "die in", "be capital of", "such as"); this file holds no list of relations.
//
// A name is a noun or a proper noun with the words linked to it as parts of one name (G, AN, A, NM and the dictionary's
// idioms): a proper noun as written, one individual; a noun by its base form, a kind of thing. The links a fact is read from,
// by their type (grammar/README.md):
//   S, O     X invented Y       the subject and the object of a verb; an auxiliary (P, PP, I) gives way to the verb it helps
//   MV, J    X died in Y        a preposition of a verb, and its object; "is the capital of Z" by the noun's (M, OF)
//   M, OF    Y such as X        a preposition of a noun, and its object
//   B, R     the book X wrote   a clause a noun opens: "who", "which" and "that" stand for the noun
//   M, MX    X created by Y     a participle after a noun; and MX between names "X, a Y"
//   GN, SJ   astronauts X, Y    a sort before a name, and the items of a list, each of which stands for the list
// A word linked to "not", "never" or their like denies the fact; a modal ("may") only says it may hold, and is a word of its
// kind. A number can be the object, and a figure is a number a name is said to be ("the population of Paris is 2,100,000":
// Paris, population of be, 2100000). A name with its life in brackets, "Edward Doheny (August 10, 1856 - September 8, 1935)",
// gives the day it was born and the day it died.
//
// Where linkages overlap, which one holds has an order: the least cost by the grammar; then the shortest links, so that a word
// hangs from the nearest word it can hang from; and of those that are still equal (the readings of a phrase, std:links) only
// what every one of them says is a fact, since the text does not say which is meant. Each reading is walked by itself.
//
// The walk goes in every direction the links do, as deep as they go: left and right along a list; down from a verb to the verb
// it helps, its objects, their prepositions and participles; up from a participle to what does it, through the noun it is said
// of or the verb it hangs from ("The city, known for its port, grew, drawing traders": the city draws them); and between levels.
//
// A text is read as its levels: the sentences and the items of its lists, with quotation marks left out, which join nothing; and
// below them what their brackets and pairs of dashes hold, each read by itself, a bracket said of the name before it.
private import "std:links";
private import "std:list" as list;
private import "std:text";
private import "std:reading.english";
private import "std:reading.language";
private import "std:reading.phrases";
private import "std:reading.pronouns";

enum End {
  Nothing,
  Name(String, Bool),
  Value(Float, U8, U8),
  Day(I32, U8, U8),
}

// A kind of relation: the link types between the two names, and the words on the way.
struct Kind {
  path: String,
  words: String,
}

// Whether a kind says it of only some of what its subject names, one or a few, or of only some of what its object names: its links
// begin, or end, with their determiner's (Sent.tell: "some cats eat fish", "dogs do not eat food that is spoiled").
def Kind.of_few(k: Kind) -> Bool {
  return starts_with(k.path, "D ");
}

def Kind.to_few(k: Kind) -> Bool {
  return ends_with(k.path, " D");
}

// The links between the two names, without those marks.
def Kind.links(k: Kind) -> List<String> {
  let all = split(k.path, " ");
  return slice(all, match (k.of_few()) {
    true => 1,
    false => 0,
  }, len(all) - match (k.to_few()) {
    true => 1,
    false => 0,
  });
}

// A fact as the reader gives it: the subject, the kind, the object (a name, or a value: the number, then 0 and 0), whether it
// is denied or only said to be possible, and `at`, the offset of its sentence in the text the reader was given.
struct Read {
  s: End,
  kind: Kind,
  o: End,
  neg: Bool,
  hedged: Bool,
  at: U32,
}

// ---------------------------------------------------------------- the words of a sentence
// What a word can be, by the entries of the dictionary its linkages read it as.
const NOUN = 1;
const PROPER = 2;
const VERB = 4;
const PAST = 8;
const ING = 16;
const NUMBER = 32;
const MONTH = 64;
const ADJ = 128;

// Where the subscript of a dictionary's entry begins ("dog.n"), -1 for none.
def last_dot(e: String) -> Int {
  let b = bytes(e);
  var i = len(b) - 1;
  while (i > 0) {
    if (b[i] == 46) {
      return i;
    }
    i -= 1;
  }
  return -1;
}

def is_capital(w: String) -> Bool {
  let b = bytes(w);
  return len(b) > 0 && b[0] >= 65 && b[0] <= 90;
}

// What an entry reads a word as, by its subscript or, for a word the dictionary does not list, by the class of its form.
def class_of(form: String, entry: String) -> Int {
  // the dictionary lists the numbers a day or a page may have by themselves: "25"
  if (len(form) > 0 && whole_of(form) >= 0) {
    return NUMBER;
  }
  let k = last_dot(entry);
  let sub = match (k > 0 && k + 1 < len(entry)) {
    true => slice(entry, k + 1, len(entry)),
    false => "",
  };
  if (starts_with(entry, "<")) {
    if (starts_with(entry, "<NUMBERS>") || starts_with(entry, "<YEAR-DATE>")) {
      return NUMBER;
    }
    if (sub == "" || sub == "n" || sub == "y") {
      if (is_capital(form)) {
        return PROPER;
      }
      return match (sub == "n" || starts_with(entry, "<LATIN")) {
        true => NOUN,
        false => 0,
      };
    }
  }
  if (sub == "l" || sub == "b" || sub == "m" || sub == "f") {
    return PROPER;
  }
  // the names the dictionary lists without a subscript: "United States", "Sri Lanka"
  if (sub == "" && is_capital(entry) && !names_nothing(lower(form))) {
    return PROPER;
  }
  // a degree or a rank after a name: "MA", "Jr."
  if (sub == "y" && is_capital(entry)) {
    return PROPER;
  }
  // what someone is said to be before a name: "President Lincoln"
  if (sub == "t") {
    return NOUN;
  }
  if (list.contains(["n", "s", "p", "i", "c", "o"], sub) || starts_with(sub, "n-")) {
    return match (is_capital(entry)) {
      true => PROPER,
      false => NOUN,
    };
  }
  if (starts_with(sub, "v") || starts_with(sub, "q") || starts_with(sub, "w")) {
    return match (ends_with(sub, "-d")) {
      true => VERB | PAST,
      false => VERB,
    };
  }
  if (sub == "g") {
    return VERB | ING;
  }
  if (starts_with(sub, "a")) {
    return ADJ;
  }
  return 0;
}

def is_plural_word(w: String) -> Bool {
  return singular(lower(w)) != lower(w);
}

// Whether the dictionary does not list a word and took it for what its form looks like: "<LATIN-ADJ-WORDS>.a" for "lupus".
def is_guess(w: LinkedWord) -> Bool {
  return len(w.entries) > 0 && starts_with(w.entries[0], "<") && !is_capital(w.form) && !names_nothing(lower(w.form)) && whole_of(slice(w.form, 0, 1)) < 0;
}

// A sentence as the reader walks it: one reading of it (std:links), and what each word of it is joined to.
struct Sent {
  s: Linkage,
  up: List<String>,
  sub: List<String>,
  lefts: List<List<Int>>,
  rights: List<List<Int>>,
  can: List<Int>,
  means: Map<Int, Who>,
}

// Whether the word right before `word` is a participle or an adjective that something is said by, "are associated", "is bad", or the verb
// of a relative clause: "coins and statues that came from Rome".
def follows(links: List<Link>, word: Int) -> Bool {
  for l in links {
    if (l.right == word - 1 && (starts_with(l.label, "Pv") || starts_with(l.label, "Pa") || starts_with(l.label, "Pg") || starts_with(l.label, "PP") || starts_with(l.label, "Mv") || starts_with(l.label, "Mg") || link_type(l.label) == "B")) {
      return true;
    }
  }
  return false;
}

// The links of a sentence, with each of two clauses that one word opens held by it: "if dust blocks the valve or water reaches the motor".
def held_apart(links: List<Link>) -> List<Link> {
  var out = links;
  for l in links {
    if (link_type(l.label) == "CJ") {
      for i in 0 .. len(out) {
        if (out[i].left == l.right && link_type(out[i].label) == "CV") {
          out[i].left = l.left;
        }
      }
    }
  }
  return list.keep(out, fn(l: Link) => link_type(l.label) != "CJ");
}

// The links of a sentence, with what follows a noun's participle hung from the participle: "a program created by them" is
// created by them, though the dictionary lets "by" hang from "program", and from a verb before it.
def hung(read: List<Link>) -> List<Link> {
  let links = held_apart(read);
  var out = links;
  var gone: List<Bool> = [];
  for l in links {
    gone.append(false);
  }
  for i in 0 .. len(links) {
    if (!starts_with(links[i].label, "Mp")) {
      continue;
    }
    let noun = links[i].left;
    let word = links[i].right;
    var by = -1;
    for l in links {
      if (l.left == noun && l.right < word && l.right > by && (starts_with(l.label, "Mv") || starts_with(l.label, "Mg"))) {
        by = l.right;
      }
    }
    if (by < 0) {
      continue;
    }
    out[i].left = by;
    out[i].label = "MVp";
    for k in 0 .. len(links) {
      if (k != i && links[k].right == word && starts_with(links[k].label, "MV") && (links[k].left < noun || links[k].left == by)) {
        gone[k] = true;
      }
    }
  }
  // what comes right after one of these is said of it: "birds that are associated with water"
  for i in 0 .. len(out) {
    let word = out[i].right;
    if (gone[i] || !(starts_with(out[i].label, "Mp") || starts_with(out[i].label, "MVp")) || !follows(links, word)) {
      continue;
    }
    var first = true;
    for k in 0 .. i {
      first = first && (gone[k] || out[k].right != word || out[k].left != word - 1 || !starts_with(out[k].label, "MVp"));
    }
    if (first) {
      out[i].left = word - 1;
      out[i].label = "MVp";
    } else {
      gone[i] = true;
    }
  }
  var kept: List<Link> = [];
  for i in 0 .. len(out) {
    if (!gone[i]) {
      kept.append(out[i]);
    }
  }
  return kept;
}

// The letters a link's label begins with: its type.
def link_type(label: String) -> String {
  let b = bytes(label);
  var n = 0;
  while (n < len(b) && (b[n] >= 65 && b[n] <= 90 || b[n] == 95)) {
    n += 1;
  }
  return slice(label, 0, n);
}

// Whether a word is a noun as every definition its links leave it has it: "cough.n", and not "cold.a"; counted, "heart.n" but not
// "water.n-u".
def is_counted(w: LinkedWord) -> Bool {
  return len(w.entries) > 0 && list.all(w.entries, fn(e: String) => !ends_with(e, ".n-u") && !ends_with(e, ".s")) && list.any(w.entries, fn(e: String) => ends_with(e, ".n"));
}

def is_quality(w: LinkedWord) -> Bool {
  return list.any(w.entries, fn(e: String) => class_of(w.form, e) == ADJ);
}

// Whether an adjective says of what kind a thing is, as a noun before it does: "microbial species", not "small species".
def is_of_kind(w: String) -> Bool {
  return list.any(endings_in("of-a-kind"), fn(e: String) => ends_with(w, e));
}

// Whether a word is linked as a noun.
def is_noun(w: LinkedWord) -> Bool {
  return !is_guess(w) && list.any(w.entries, fn(e: String) => class_of(w.form, e) & NOUN != 0);
}

// The links of a sentence, with a list before a compound noun in one form: "cough and cold medicine" and "durability and water
// resistance" are linked as a list of a first word and the last, which has the second before it, or as a list of the first two before
// the last. Either becomes the first, and what the first word shares the last of (shares_with) is linked to it (HD): "cough
// medicine".
def headed(links: List<Link>, words: List<LinkedWord>) -> List<Link> {
  var out = links;
  for j in 2 .. len(words) - 2 {
    if (!is_in(lower(words[j].form), "joins")) {
      continue;
    }
    let middle = j + 1;
    let head = j + 2;
    // the two forms: "and" holds the last word as an item, or as what the list says the kind of
    var item = false;
    var joined = false;
    var by = "";
    var before: List<Int> = [];
    // (words that stand before a noun may be linked to each other as qualities are, AJ: "mountain and forest regions")
    let shared = list.any(out, fn(l: Link) => l.left == j && l.right == head && link_type(l.label) == "AN");
    for i in 0 .. len(out) {
      let l = out[i];
      if (shared && link_type(l.label) == "AJ" && (l.right == j && is_noun(words[l.left]) || l.left == j && l.right == middle && is_noun(words[middle]))) {
        out[i].label = "S" + slice(l.label, 1, len(l.label));
      }
    }
    for l in out {
      let u = link_type(l.label);
      if (u == "SJ" && l.left == j && l.right == head) {
        item = true;
      }
      if (u == "AN" && l.left == j && l.right == head) {
        joined = true;
      }
      if (l.left == middle && l.right == head && (u == "AN" || u == "A")) {
        by = u;
      }
      if (u == "SJ" && l.right == j && starts_with(l.label, "SJl") && !list.contains(before, l.left)) {
        before.append(l.left);
      }
    }
    if (!(joined || item && by != "") || len(before) != 1) {
      continue;
    }
    // what stands before the "and": one word, or those of a list with commas
    var k = 0;
    while (k < len(before)) {
      let comma = before[k];
      if (words[comma].form == ",") {
        for l in out {
          if (link_type(l.label) == "SJ" && (l.left == comma && l.right < j || l.right == comma)) {
            let x = match (l.left == comma) {
              true => l.right,
              false => l.left,
            };
            if (!list.contains(before, x)) {
              before.append(x);
            }
          }
        }
      }
      k += 1;
    }
    let firsts = list.keep(before, fn(x: Int) => words[x].form != ",");
    let several = len(firsts) > 1;
    var shares = true;
    for x in firsts {
      let w = lower(words[x].form);
      var determined = false;
      var own = false;
      var said = false;
      for l in out {
        let u = link_type(l.label);
        if (l.right == x) {
          determined = determined || list.contains(["D", "YS", "YP"], u);
          own = own || list.contains(["AN", "GN", "G"], u);
          said = said || u == "A";
        }
        // what is said of the first word alone makes it a thing of its own: "risk of floods and storm damage"
        shares = shares && !(l.left == x && l.right < j && !list.contains(["SJ", "X"], u));
      }
      let noun = noun_class(w) && !is_guess(words[x]) && !is_capital(words[x].form) && singular(w) == w && x + 1 < len(words);
      let as = Listed(is_counted(words[x]) && !determined, own, several);
      let m = singular(lower(words[middle].form));
      let h = singular(lower(words[head].form));
      if (by == "A") {
        // before a quality only what is one thing, or a quality as well: "plant and microbial species", "primary and secondary goods"
        shares = shares && noun && !own && !said && (is_quality(words[x]) && (!determined || is_of_kind(m)) || as.bare && (is_of_kind(m) || alike(w, m) > 0)) && shares_with(w, m, h, Listed(true, false, several));
      } else {
        shares = shares && noun && shares_with(w, m, h, as);
      }
    }
    if (joined) {
      // from "(the durability and water) resistance" to "the durability and (water resistance)"
      var first = firsts[0];
      for x in firsts {
        first = min(first, x);
      }
      for i in 0 .. len(out) {
        let u = link_type(out[i].label);
        if (u == "SJ" && out[i].left == j && out[i].right == middle) {
          out[i].right = head;
        } else if (u == "AN" && out[i].left == j && out[i].right == head) {
          out[i].left = middle;
        } else if (out[i].right == head && out[i].left < first) {
          out[i].right = match (list.contains(["D", "A", "AN", "YS", "YP", "EA"], u)) {
            true => first,
            false => j,
          };
        } else if (out[i].left == head && u != "X" && u != "RW") {
          out[i].left = j;
        }
      }
    }
    if (shares) {
      for x in firsts {
        var to = out[0];
        to.left = x;
        to.right = head;
        to.label = "HD";
        out.append(to);
      }
    }
  }
  return out;
}

// The degrees written after a name.
// Whether the dictionary lists a word as a given name: "Brett".
def is_given(w: LinkedWord) -> Bool {
  return list.any(w.entries, fn(e: String) => ends_with(e, ".b") || ends_with(e, ".m") || ends_with(e, ".f"));
}

def is_named(w: LinkedWord) -> Bool {
  return is_capital(w.form) && list.any(w.entries, fn(e: String) => class_of(w.form, e) == PROPER);
}

// Whether a word names a person by what the person is: "representative".
def is_person(w: LinkedWord) -> Bool {
  let x = lower(w.form);
  return noun_class(x) && singular(x) == x && says(x, "is:kind-person");
}

// The links of a sentence, with what a person is told apart from the person's name: "media representative Gaye Hill" is linked as one
// name, and becomes "Gaye Hill" with "media representative" before it, as in "company president John Smith" (GN).
def titled(read: Linkage) -> Linkage {
  var s = read;
  for y in 2 .. len(s.words) {
    if (!is_named(s.words[y])) {
      continue;
    }
    // the words of the name right before its last, and the word before them
    var w = y - 1;
    while (w > 1 && is_named(s.words[w]) && !(w == 1 && is_person(s.words[w]))) {
      w -= 1;
    }
    if (w == y - 1 || w < 1 || !is_person(s.words[w]) || is_capital(s.words[w].form) && (w > 1 || !is_given(s.words[w + 1]))) {
      continue;
    }
    var at = -1;
    for i in 0 .. len(s.links) {
      if (s.links[i].left == w && s.links[i].right > w && s.links[i].right <= y && list.contains(["A", "AN", "G"], link_type(s.links[i].label))) {
        at = i;
      }
    }
    if (at < 0) {
      continue;
    }
    s.links[at].right = y;
    s.links[at].label = "GN";
    s.words[w].form = lower(s.words[w].form);
    s.words[w].entries = [s.words[w].form + ".n"];
    for i in 0 .. len(s.links) {
      if (s.links[i].right == y && s.links[i].left < w && list.contains(["A", "AN", "D"], link_type(s.links[i].label))) {
        s.links[i].right = w;
      }
    }
  }
  return s;
}

def Sent.of(read: Linkage, means: Map<Int, Who>) -> Sent {
  // the two ways to write an apostrophe are one: "dog’s", "aren’t"
  var s = read;
  s.links = headed(hung(read.links), read.words);
  s = titled(s);
  for i in 0 .. len(s.words) {
    s.words[i].form = replace(s.words[i].form, "’", "'");
  }
  var up: List<String> = [];
  var sub: List<String> = [];
  var lefts: List<List<Int>> = [];
  var rights: List<List<Int>> = [];
  var can: List<Int> = [];
  for w in s.words {
    lefts.append([]);
    rights.append([]);
    var c = 0;
    for e in w.entries {
      c = c | class_of(w.form, e);
    }
    if (names_nothing(lower(w.form))) {
      c = c & (VERB | PAST | ING | ADJ);
    }
    if (is_capital(w.form) && month_number(w.form) > 0 && c & VERB == 0) {
      c = MONTH;
    }
    // "37 B.C.", "A.D. 79": a year
    let i = len(can);
    if (is_in(w.form, "era")) {
      let before = match (i > 0) {
        true => s.words[i - 1].form,
        false => "",
      };
      let after = match (i + 1 < len(s.words)) {
        true => s.words[i + 1].form,
        false => "",
      };
      if (whole_of(before) > 0 || whole_of(after) > 0) {
        c = MONTH;
      } else if (whole_of(slice(before, 0, min(1, len(before)))) >= 0) {
        c = 0;
      }
    }
    can.append(c);
  }
  for i in 0 .. len(s.links) {
    let l = s.links[i];
    let u = link_type(l.label);
    // "than" holds what is compared as a clause cut short or as a preposition does; a title is an object ("became president", "was
    // director of the fund", "served as editor")
    let than = is_in(lower(s.words[l.left].form), "compares");
    up.append(match (u) {
      "O" | "TI" => match (than) {
        true => "J",
        false => "O",
      },
      _ => u,
    });
    sub.append(slice(l.label, len(u), len(l.label)));
    rights[l.left].append(i);
    lefts[l.right].append(i);
  }
  // a pronoun is what it stands for; "its" is not, but says whose something is
  for i in keys(means) {
    if (!list.any(rights[i], fn(l: Int) => up[l] == "D")) {
      can[i] = match (means[i].kind) {
        true => NOUN,
        false => PROPER,
      };
    }
  }
  // a word that opens a sentence is written with a capital whatever it is: "Trilliums are" names a kind
  if (len(can) > 1 && can[1] == PROPER && is_plural_word(s.words[1].form) && !listed(lower(s.words[1].form))) {
    for l in rights[1] {
      if (up[l] == "S" && starts_with(sub[l], "p") || up[l] == "SJ" && starts_with(sub[l], "lp")) {
        can[1] = NOUN;
      }
    }
  }
  // a word the dictionary does not list is a noun where it is linked as one, whatever its form was taken for: "has lupus"
  for i in 0 .. len(s.links) {
    let l = s.links[i];
    if (up[i] == "S" && is_guess(s.words[l.left]) && (can[l.left] == 0 || can[l.left] == ADJ)) {
      can[l.left] = can[l.left] | NOUN;
    }
    if ((list.contains(["O", "J", "MX"], up[i]) || up[i] == "D" && !starts_with(sub[i], "D") || up[i] == "W" && starts_with(sub[i], "a")) && is_guess(s.words[l.right]) && (can[l.right] == 0 || can[l.right] == ADJ)) {
      can[l.right] = can[l.right] | NOUN;
    }
  }
  // an activity in a list of names is one: "nausea and vomiting"
  for i in 0 .. len(s.links) {
    if (up[i] == "SJ") {
      let ends: List<Int> = [s.links[i].left, s.links[i].right];
      for w in ends {
        if (can[w] & ING != 0) {
          can[w] = can[w] | NOUN;
        }
      }
    }
  }
  // what a list of -ing forms holds is one: "Hunting whales and eating seals fed the village"
  for i in 0 .. len(s.links) {
    if (up[i] == "VJ" && (starts_with(sub[i], "lg") || starts_with(sub[i], "rg"))) {
      let w = match (starts_with(sub[i], "l")) {
        true => s.links[i].left,
        false => s.links[i].right,
      };
      if (can[w] & VERB != 0) {
        can[w] = can[w] | ING;
      }
    }
  }
  var t = Sent(s, up, sub, lefts, rights, can, means);
  // what is named by an activity ("need watering")
  for i in 0 .. len(s.links) {
    let w = match (up[i] == "S") {
      true => s.links[i].left,
      false => s.links[i].right,
    };
    if ((up[i] == "S" || up[i] == "O" || up[i] == "J") && t.can[w] & (NOUN | PROPER) == 0 && (up[i] == "S" && t.done_to(w) >= 0 || t.is_activity(w) && (up[i] != "O" || t.verb(s.links[i].left) != the("be")))) {
      t.can[w] = t.can[w] | NOUN;
    }
  }
  return t;
}

// Whether a word names an activity: an "-ing" that has nothing a verb has, no object and no preposition of its own but "of".
def Sent.is_activity(t: Sent, w: Int) -> Bool {
  if (t.can[w] & ING == 0) {
    return false;
  }
  for l in t.rights[w] {
    if (!list.contains(["M", "OF", "SJ", "S", "X", "RW", "MX", "AN"], t.up[l]) || t.up[l] == "M" && lower(t.form(t.s.links[l].right)) != the("of")) {
      return false;
    }
  }
  return true;
}

// What joins the -ing form `w` to others, up to the top of their list; `w` itself when it stands alone.
def Sent.joined_by(t: Sent, w: Int) -> Int {
  var top = w;
  for i in 0 .. len(t.s.words) {
    let now = top;
    for l in t.rights[now] {
      if (t.up[l] == "VJ" && starts_with(t.sub[l], "lg")) {
        top = t.s.links[l].right;
      }
    }
    for l in t.lefts[now] {
      if (t.up[l] == "VJ" && starts_with(t.sub[l], "rg")) {
        top = t.s.links[l].left;
      }
    }
    if (top == now) {
      break;
    }
  }
  return top;
}

// The one thing an activity that is a clause's subject is done to: "function" in "Restoring joint function slows the process";
// -1 for none.
def Sent.done_to(t: Sent, w: Int) -> Int {
  if (t.can[w] & ING == 0) {
    return -1;
  }
  let top = t.joined_by(w);
  let does = list.any(t.rights[top], fn(l: Int) => t.up[l] == "S" && starts_with(t.sub[l], "s*g"));
  var one = -1;
  for l in t.rights[w] {
    let y = t.s.links[l].right;
    if (t.up[l] == "O") {
      if (one >= 0 && one != y) {
        return -1;
      }
      one = y;
    }
  }
  return match (does && one >= 0 && t.is_name(one)) {
    true => one,
    false => -1,
  };
}

// Whether a word says what sorts the noun before it has: "such as", "including", a colon before a list.
def Sent.is_sorts(t: Sent, i: Int) -> Bool {
  let w = lower(t.form(i));
  if (w == ":") {
    for l in t.lefts[i] {
      if (t.up[l] == "M" && starts_with(t.sub[l], "z")) {
        return t.is_plural(t.s.links[l].left);
      }
    }
    return false;
  }
  return w == the("including") || t.prep_words(i) == the("such as");
}

// Words say what sorts there are as "such as" does: "for example" (L_GIVES_EXAMPLES). Those that say of whom or what it holds most of all,
// "especially" (L_MOST_OF_ALL), need not say it of all of its kind.
// The word that names what sort of thing word `i` names: itself, or the last word it shares with others (HD), "medicine" for "cough"
// in "cough and cold medicine".
def Sent.head(t: Sent, i: Int) -> Int {
  for l in t.rights[i] {
    if (t.up[l] == "HD") {
      return t.s.links[l].right;
    }
  }
  return i;
}

// Whether a word is a noun in its plural form, or joins a list that holds one.
def Sent.is_plural(t: Sent, i: Int) -> Bool {
  var ks: List<Int> = [i];
  if (!t.is_name(i)) {
    ks = t.items(i);
  }
  for one in ks {
    let k = t.head(one);
    let w = lower(t.form(k));
    if (is_in(w, "they")) {
      return true;
    }
    if (t.can[k] & NOUN != 0 && singular(w) != w) {
      return true;
    }
  }
  return false;
}

// Whether a word is a noun of what is not counted, whatever it ends in: "statistics".
def Sent.is_mass(t: Sent, i: Int) -> Bool {
  var mass = false;
  for e in t.s.words[i].entries {
    if (class_of(t.form(i), e) & NOUN != 0) {
      if (!ends_with(e, ".n-u")) {
        return false;
      }
      mass = true;
    }
  }
  return mass;
}

def Sent.form(t: Sent, i: Int) -> String {
  return t.s.words[i].form;
}

// The base form of the noun a word is linked as: "physics" where it is one of what is not counted, else what "many" is made of.
def Sent.one(t: Sent, i: Int) -> String {
  let w = t.s.words[i];
  if (len(w.entries) > 0 && list.all(w.entries, fn(e: String) => !starts_with(e, "<") && (class_of(w.form, e) & NOUN == 0 || ends_with(e, ".n") || contains_text(e, ".n-"))) && t.can[i] & NOUN != 0) {
    return lower(w.form);
  }
  return singular(lower(w.form));
}

// The base form of the verb a word is linked as: "found" where nothing past is meant, else "find".
def Sent.verb(t: Sent, i: Int) -> String {
  let can = t.can[i];
  let told = can & VERB != 0;
  return verb_told(lower(t.form(i)), !told || can & PAST != 0, !told || can & ING != 0);
}

def Sent.is_name(t: Sent, i: Int) -> Bool {
  return t.can[i] & (NOUN | PROPER) != 0;
}

// The items a word stands for: those of a list for the word that joins it (links SJ), else the word itself.
def Sent.items(t: Sent, i: Int) -> List<Int> {
  var out: List<Int> = [];
  var seen: List<Int> = [];
  t.items_in(i, inout seen, inout out);
  return out;
}

// The two numbers a word joins: "1802 and 1805", "10 to 20"; else none.
def Sent.ends(t: Sent, i: Int) -> List<Int> {
  var out: List<Int> = [];
  for l in t.lefts[i] {
    if (t.up[l] == "NI" && starts_with(t.sub[l], "f") && len(out) == 0) {
      out.append(t.s.links[l].left);
    }
  }
  for l in t.rights[i] {
    if (t.up[l] == "NI" && starts_with(t.sub[l], "t") && len(out) == 1) {
      out.append(t.s.links[l].right);
    }
  }
  return match (len(out) == 2) {
    true => out,
    false => [],
  };
}

def Sent.items_in(t: Sent, i: Int, inout seen: List<Int>, inout out: List<Int>) {
  if (list.contains(seen, i)) {
    return;
  }
  seen.append(i);
  // "between 1802 and 1805", "in the years 1802 and 1805"
  var years = t.ends(i);
  if (is_in(lower(t.form(i)), "year")) {
    for l in t.rights[i] {
      if (t.up[l] == "NM") {
        years = t.ends(t.s.links[l].right);
      }
    }
  }
  if (len(years) > 0) {
    out = list.concat(out, years);
    return;
  }
  // "sepsis, a systemic response": another name of the one before
  let twice = t.named_twice(i);
  if (len(twice) > 0) {
    t.items_in(twice[0], inout seen, inout out);
    return;
  }
  let one = t.no_list(i);
  if (one >= 0) {
    t.items_in(one, inout seen, inout out);
    return;
  }
  var joins = false;
  for l in t.lefts[i] {
    if (t.up[l] == "SJ" && starts_with(t.sub[l], "l") || t.up[l] == "VJ" && starts_with(t.sub[l], "lg")) {
      joins = true;
      t.items_in(t.s.links[l].left, inout seen, inout out);
    }
  }
  for l in t.rights[i] {
    if (t.up[l] == "SJ" && starts_with(t.sub[l], "r") || t.up[l] == "VJ" && starts_with(t.sub[l], "rg")) {
      joins = true;
      t.items_in(t.s.links[l].right, inout seen, inout out);
    }
  }
  if (joins) {
    return;
  }
  // "other pieces of the game" are pieces, and "other kinds of cheese" cheese
  let other = list.any(t.lefts[i], fn(l: Int) => t.up[l] == "D" && lower(t.form(t.s.links[l].left)) == the("other"));
  let itself = other && i + 1 < len(t.s.words) && list.any(t.rights[i + 1], fn(l: Int) => t.up[l] == "J" && t.determined(t.s.links[l].right));
  if (is_quantity(lower(t.form(i))) && !itself) {
    for l in t.rights[i] {
      let of = t.s.links[l].right;
      if ((t.up[l] == "M" || t.up[l] == "OF") && of == i + 1 && lower(t.form(of)) == the("of")) {
        for k in t.rights[of] {
          if (t.up[k] == "J") {
            joins = true;
            t.items_in(t.s.links[k].right, inout seen, inout out);
          }
        }
      }
    }
  }
  if (!joins && (t.is_name(i) || t.can[i] & (NUMBER | MONTH) != 0)) {
    out.append(i);
  }
}

// The first of the two names a comma alone joins after a preposition, or -1: two things take an "and", so what stands after the comma
// is no other thing the phrase is about, "in a speech to parliament, minister Smith said", "at Ann Arbor, Michigan".
def Sent.no_list(t: Sent, i: Int) -> Int {
  if (t.form(i) != "," || !t.is_top(i) || !list.any(t.lefts[i], fn(l: Int) => t.up[l] == "J")) {
    return -1;
  }
  var before = -1;
  var after = -1;
  for l in t.lefts[i] {
    let x = t.s.links[l].left;
    if (t.up[l] == "SJ") {
      if (before >= 0 && before != x || t.form(x) == ",") {
        return -1;
      }
      before = x;
    }
  }
  for l in t.rights[i] {
    let x = t.s.links[l].right;
    if (t.up[l] == "EB" || t.up[l] == "SJ" && (after >= 0 && after != x || t.form(x) == ",")) {
      return -1;
    }
    if (t.up[l] == "SJ") {
      after = x;
    }
  }
  return match (after >= 0) {
    true => before,
    false => -1,
  };
}

// The two names a comma joins with no "and", the second with a determiner and the first with none, or else nothing: one thing
// named twice, "of sepsis, a systemic response to infection".
def Sent.named_twice(t: Sent, i: Int) -> List<Int> {
  if (t.form(i) != "," || !t.is_top(i)) {
    return [];
  }
  var before = -1;
  var after = -1;
  for l in t.lefts[i] {
    if (t.up[l] == "SJ") {
      if (before >= 0 && before != t.s.links[l].left) {
        return [];
      }
      before = t.s.links[l].left;
    }
  }
  for l in t.rights[i] {
    if (t.up[l] == "SJ") {
      if (after >= 0 && after != t.s.links[l].right) {
        return [];
      }
      after = t.s.links[l].right;
    }
  }
  if (before < 0 || after < 0 || !t.is_name(before) || !t.is_name(after) || t.determined(before) || !t.determined(after)) {
    return [];
  }
  return [before, after];
}

// The items a word stands for, and after each proper name those that follow it by a comma, which hold it: "born in Milan,
// Italy" is born in both.
def Sent.places(t: Sent, i: Int) -> List<Int> {
  var out = t.items(i);
  var k = 0;
  while (k < len(out)) {
    for l in t.rights[out[k]] {
      let y = t.s.links[l].right;
      if (t.up[l] == "MX" && t.is_proper(out[k]) && t.is_proper(y) && !t.determined(y) && !t.bracketed(y) && !list.contains(out, y)) {
        out.append(y);
      }
    }
    k += 1;
  }
  return out;
}

def Sent.is_proper(t: Sent, i: Int) -> Bool {
  return t.can[i] & PROPER != 0 && t.can[i] & NOUN == 0;
}

def Sent.is_given(t: Sent, i: Int) -> Bool {
  return is_given(t.s.words[i]);
}

// Whether a name after another is no other name of it, though it is linked as one: "in Rome; feast day March 15", "Venus, not
// the moon", "banks, other lenders".
def Sent.is_apart(t: Sent, y: Int) -> Bool {
  if (t.has_other(y)) {
    return true;
  }
  // "(Smith 1992)", "(Exodus 30:17)": where to look it up
  if (t.bracketed(y) && t.can[y] == PROPER && y + 1 < len(t.can) && whole_of(slice(t.form(y + 1), 0, 1)) >= 0) {
    return true;
  }
  for l in t.lefts[y] {
    if (t.up[l] == "X") {
      let mark = t.s.links[l].left;
      if (t.form(mark) == ";") {
        return true;
      }
      for k in t.rights[mark] {
        if (t.up[k] == "EB" && lower(t.form(t.s.links[k].right)) == the("not")) {
          return true;
        }
      }
    }
  }
  return false;
}

// Whether a clause with subject `s` and predicate `p` is one that a name is taken out of: "the clues that Tolkien gives", and
// without "that" only where its subject comes right after a common noun that is no part of it ("the steps industry takes", not
// "Arab culture dominates" nor "sense data, because our language uses ..."). "What he is" says nothing of a name.
def Sent.is_taken(t: Sent, w: Int, s: Int, p: Pred) -> Bool {
  if (p.words[len(p.words) - 1] == the("be")) {
    return false;
  }
  if (t.is_which(w)) {
    return true;
  }
  for l in t.rights[w] {
    if (t.up[l] == "R" && is_in(lower(t.form(t.s.links[l].right)), "relative")) {
      return true;
    }
  }
  var last = w;
  for x in t.items(w) {
    if (x > last) {
      last = x;
    }
  }
  if (t.can[last] & PROPER != 0 || last >= s) {
    return false;
  }
  for l in t.rights[last] {
    if (t.up[l] != "R" && t.s.links[l].right <= s) {
      return false;
    }
  }
  if (last + 1 == s) {
    // "a wine glass" is one thing, and no wine that a glass does something to
    return t.is_plural(last) || t.is_plural(s) || t.can[s] & NOUN == 0;
  }
  for l in t.rights[last + 1] {
    if (t.s.links[l].right <= s) {
      return true;
    }
  }
  return false;
}

// The items of a list that what comes after it is said of: all of them, "the type and quantity of bread", but the last alone
// where it says what sorts there are ("roads, and features such as hills") or where a phrase stands after a proper name ("Andrew and
// Mary of Egypt"); from the last on that has a determiner of its own ("coal and the effects of smoke", "research, education and the
// tools and books needed"), and not one that has something of its own said of it ("the power of ideas and love of truth").
def Sent.sharing(t: Sent, xs: List<Int>, w: Int) -> List<Int> {
  if (len(xs) < 2) {
    return xs;
  }
  let last = xs[len(xs) - 1];
  if (t.is_sorts(w) || t.can[w] & (VERB | ADJ) == 0 && lower(t.form(w)) != the("who") && t.is_proper(last)) {
    return [last];
  }
  var from = 0;
  for k in 1 .. len(xs) {
    if (t.determined(xs[k])) {
      from = k;
    }
  }
  var out: List<Int> = [];
  for x in slice(xs, from, len(xs)) {
    var own = false;
    for l in t.rights[x] {
      own = own || t.s.links[l].right != w && list.contains(["M", "MX", "OF", "R", "TO"], t.up[l]);
    }
    if (x == last || !own) {
      out.append(x);
    }
  }
  return out;
}

// Whether what a word names is denied, each item of a list: "no decay".
def Sent.is_none(t: Sent, i: Int) -> Bool {
  let all = t.items(i);
  return len(all) > 0 && list.all(all, fn(z: Int) => t.denied(z));
}

// Whether a name is told apart from all others of its kind: "the first steamship", "the most powerful earthquake".
def Sent.is_one_of_all(t: Sent, v: Int, y: Int) -> Bool {
  for k in v + 1 .. y {
    if (is_in(lower(t.form(k)), "rank") || list.any(t.s.words[k].entries, fn(e: String) => ends_with(e, ".a-s"))) {
      return true;
    }
  }
  return false;
}

// Whether a comma stands right before a word or the idiom it ends: ", according to the study" says who says so, and "is new, thanks to them" not what it is.
def Sent.after_comma(t: Sent, i: Int) -> Bool {
  let first = i + 1 - len(split(t.prep_words(i), " "));
  return first > 0 && t.form(first - 1) == ",";
}

// Whether the comma before a word has "not" after it: "foreign traders, not allowed to mix".
def Sent.not_after_mark(t: Sent, i: Int) -> Bool {
  return list.any(t.lefts[i], fn(l: Int) => t.up[l] == "X" && list.any(t.rights[t.s.links[l].left], fn(k: Int) => t.up[k] == "EB" && t.says_not(t.s.links[k].right)));
}

// Whether a word has a determiner ("a", "the") of its own.
def Sent.determined(t: Sent, i: Int) -> Bool {
  return list.any(t.lefts[i], fn(l: Int) => t.up[l] == "D");
}

// Whether a noun is said of its kind, by the word before it: "a poodle", "poodles", "every poodle", "no poodle", "milk", and not "the
// event", "this website", "his book", "some birds", "not all birds", which speak of one or a few. "This" may hang from the adjective
// between: "this linear sensor". What a list has before it is said of the items that have no such word of their own: "some cats and dogs".
def Sent.is_any(t: Sent, i: Int) -> Bool {
  if (has(t.means, i)) {
    return t.means[i].whole;
  }
  var own = false;
  for l in t.lefts[i] {
    let u = t.up[l];
    let w = t.s.links[l].left;
    if (u == "D" || u == "YS" || u == "YP") {
      own = true;
      if (!is_in(t.whole_word(w), "any-one")) {
        return false;
      }
    }
    if (u == "A" && list.any(t.lefts[w], fn(k: Int) => t.up[k] == "EA" && is_in(lower(t.form(t.s.links[k].left)), "this"))) {
      return false;
    }
  }
  if (own) {
    return true;
  }
  let before = t.item_before(i);
  return before < 0 || t.can[before] & NOUN == 0 || t.is_any(before);
}

// The item before another in a list, -1 for none: "cats" of "dogs" in "cats and dogs".
def Sent.item_before(t: Sent, i: Int) -> Int {
  for l in t.lefts[i] {
    if (t.up[l] == "SJ" && starts_with(t.sub[l], "r")) {
      var last = -1;
      for x in t.items(t.s.links[l].left) {
        if (x < i && x > last) {
          last = x;
        }
      }
      return last;
    }
  }
  return -1;
}

// Whether a noun has "the" before it.
def Sent.has_the(t: Sent, i: Int) -> Bool {
  return list.any(t.lefts[i], fn(l: Int) => lower(t.form(t.s.links[l].left)) == the("the"));
}

// The links to what follows a noun and says more of it: its own, and those of a list it is the last of, which what comes after
// it hangs from: "activity and indicators of obesity".
def Sent.follows(t: Sent, i: Int) -> List<Int> {
  var out: List<Int> = [];
  var way: List<Int> = [i];
  var k = 0;
  while (k < len(way)) {
    for l in t.rights[way[k]] {
      if (t.s.links[l].right > i) {
        out.append(l);
      }
    }
    for l in t.lefts[way[k]] {
      let top = t.s.links[l].left;
      if (t.up[l] == "SJ" && starts_with(t.sub[l], "r") && !list.contains(way, top)) {
        way.append(top);
      }
    }
    k += 1;
  }
  return out;
}

// Whether a noun is said of only some of its kind by what follows it: "diseases of concern", "a bee on a flower", "training for
// mediators", "a treaty that bans it".
def Sent.is_narrowed(t: Sent, i: Int) -> Bool {
  for l in t.follows(i) {
    if (list.contains(["M", "MG", "OF", "R", "RS", "TO", "B"], t.up[l])) {
      return true;
    }
  }
  return false;
}

// Whether a noun says what a thing is to another and not what it is, by one of `ways` after it: "an example of", "a complement
// to", "a part in".
def Sent.is_role(t: Sent, i: Int, ways: String) -> Bool {
  for l in t.follows(i) {
    if ((t.up[l] == "M" || t.up[l] == "OF" || t.up[l] == "MG") && is_in(lower(t.form(t.s.links[l].right)), ways)) {
      return true;
    }
  }
  return false;
}

// Whether a name stands for its whole kind (is_any), all of it (is_narrowed), or is one individual's.
def Sent.is_whole_kind(t: Sent, i: Int) -> Bool {
  return t.can[i] & NOUN == 0 || t.is_any(i) && !t.is_narrowed(i);
}

// Whether "X is a Y" says what every X is: both of their kind, all of the first, the second no role (is_role), and the verb `v`
// in the present, for what is so of a kind is so: "the event was a success" is of one event. With no verb (`v` is -1),
// "alcohol, a practice that ..." is of what the sentence tells of it. A name's bearer is always meant.
def Sent.is_general(t: Sent, x: Int, v: Int, y: Int) -> Bool {
  if (t.can[x] & NOUN == 0) {
    return true;
  }
  return v >= 0 && t.is_whole_kind(x) && t.is_any(y) && !t.is_role(y, "role-by") && is_in(lower(t.form(v)), "is-now");
}

// Whether "Ys such as X" or "X and other Ys" says what every X is: "values such as life in a town" is of some of life, "aspects
// of a policy such as tax" gives a role, and "the enemy, such as a gang" speaks of one; "oxygen and other gases in the lungs"
// says where they are, and oxygen is a gas.
def Sent.is_sort_of(t: Sent, x: Int, y: Int) -> Bool {
  return t.is_whole_kind(x) && !t.is_role(y, "role-of") && (t.is_plural(y) || !t.has_the(y));
}

// Whether a word is one of an opener that names nothing: "for instance", "in fact".
def Sent.is_opener(t: Sent, i: Int) -> Bool {
  return is_in(lower(t.form(i)), "opener") && !t.determined(i) && list.any(t.lefts[i], fn(l: Int) => t.up[l] == "J" || t.up[l] == "SJ") && i > 0 && is_in(lower(t.form(i - 1)), "setting");
}

// "X, a Y": the second name says what the first is.
def Sent.say_same(t: Sent, x: Int, y: Int, inout out: List<Read>) {
  if (t.is_opener(x)) {
    return;
  }
  let p = Pred([the("be")], ["MX"], [], false, false, []);
  t.say(t.name(x), match (t.is_general(x, -1, y)) {
    true => p,
    false => p.of_these(),
  }, t.name(y), false, inout out);
}

// A predicate said of one thing or a few, not of their kind: its links begin with their determiner's (D).
def Pred.of_these(p: Pred) -> Pred {
  if (len(p.path) > 0 && p.path[0] == "D") {
    return p;
  }
  var q = p;
  q.path = list.concat(["D"], p.path);
  return q;
}

// What a verb says of word `x` and word `z`. Where the sentence says it of only some of a kind, and not of the kind, the links are
// marked with a determiner's (D): at their front for its subject ("some cats eat fish", "cats that hunt eat fish", "the cat ate"), and
// at their end for its object where that changes what is said: in a denial ("dogs do not eat food that is spoiled" does not say that
// they eat no food) and of who does it ("chosen by some voters"). Else an object is some of its kind in any case: "cats eat fish".
def Sent.tell(t: Sent, x: Int, p: Pred, z: Int, denied: Bool, inout out: List<Read>) {
  let by = p.words[0] == the("be") && p.words[len(p.words) - 1] == the("by");
  let few = len(p.at) > 0 && (p.neg || denied || by) && !t.is_whole_kind(z);
  t.tell_end(x, match (few) {
    true => p.and_link("D"),
    false => p,
  }, t.end_of(z), denied, inout out);
}

// The same of what may be a number or a date.
def Sent.tell_end(t: Sent, x: Int, p: Pred, z: End, denied: Bool, inout out: List<Read>) {
  t.say(t.name(x), match (len(p.at) > 0 && !t.is_whole_kind(x)) {
    true => p.of_these(),
    false => p,
  }, z, denied, inout out);
}

// What a clause with "there" says there is ("there are lakes in Finland"): some of a kind.
def Sent.there(t: Sent, x: Int, p: Pred) -> Pred {
  return match (t.can[x] & NOUN != 0) {
    true => p.of_these(),
    false => p,
  };
}

// The words of a list a word joins ("and", "or", a comma): the top of the list it is in.
def Sent.is_top(t: Sent, i: Int) -> Bool {
  var joins = false;
  for l in t.lefts[i] {
    joins = joins || t.up[l] == "SJ";
  }
  for l in t.rights[i] {
    if (t.up[l] == "SJ" && starts_with(t.sub[l], "l")) {
      return false;
    }
  }
  return joins;
}

// ---------------------------------------------------------------- names
// Whether what stands before a proper name is part of it: "Tamil Nadu", not "President Lincoln", who is a president.
def Sent.is_part(t: Sent, i: Int) -> Bool {
  return t.is_proper(i) && !noun_class(lower(t.form(i)));
}

// Whether word i is a participle that stands before a noun and says what it is like, listed as one or not: an adverb is part of the
// name with it, "highly specialized treatment", where "usually harmless" says of the statement how often it holds.
def Sent.says_like(t: Sent, i: Int) -> Bool {
  return participle_form(t.form(i)) && list.any(t.rights[i], fn(l: Int) => t.up[l] == "A");
}

// The words of a name: the word and those joined to it as parts (G and idioms: a proper name's; AN, A: a noun's or an
// adjective's before it; NM: a number after it; MG and JG: "University of Rome").
def Sent.parts(t: Sent, i: Int, inout out: List<Int>) {
  if (list.contains(out, i)) {
    return;
  }
  out.append(i);
  // an activity is named with what it is done to: "restoring joint function"
  let one = t.done_to(i);
  if (one >= 0) {
    t.parts(one, inout out);
  }
  for l in t.lefts[i] {
    let u = t.up[l];
    let k = t.s.links[l].left;
    // two adjectives joined, "organic and inorganic material", and no particle of a verb, "make up terrestrial gaits"
    if (u == "AJ" || u == "G" || u == "GN" && t.is_part(k) || u == "AN" || (u == "EA" || u == "E" && (t.can[i] & PAST != 0 || t.says_like(i))) && ends_with(lower(t.form(k)), ending("manner-ending")) && lower(t.form(k)) != the("only") || u == "A" && !is_in(lower(t.form(k)), "which") && !t.is_particle(k) || starts_with(u, "_I")) {
      t.parts(k, inout out);
    }
  }
  for l in t.rights[i] {
    let k = t.s.links[l].right;
    if (t.up[l] == "MG" && t.is_whole(l)) {
      out.append(k);
      for j in t.rights[k] {
        if (t.up[j] == "JG") {
          t.parts(t.s.links[j].right, inout out);
        }
      }
    } else if (t.up[l] == "NM" && !list.contains(out, k) && len(t.ends(k)) == 0) {
      out.append(k);
    } else if (t.up[l] == "AJ" && starts_with(t.sub[l], "r")) {
      t.parts(k, inout out);
    }
  }
}

// Whether a preposition joins two proper names into one: "Bay of Bengal", not "Lang of the University", nor what a person is
// told apart by, "Steve Jones of the Sex Pistols".
def Sent.is_whole(t: Sent, l: Int) -> Bool {
  let w = t.s.links[l].right;
  var x = t.s.links[l].left;
  if (t.can[x] & NOUN != 0 || !is_in(lower(t.form(w)), "of-or-for")) {
    return false;
  }
  var named = false;
  for k in t.rights[w] {
    if (t.up[k] == "JG") {
      named = !t.determined(t.s.links[k].right);
    }
  }
  if (!named) {
    return false;
  }
  while (x >= 0) {
    if (t.is_given(x)) {
      return false;
    }
    var next = -1;
    for k in t.lefts[x] {
      if (t.up[k] == "G") {
        next = t.s.links[k].left;
      }
    }
    x = next;
  }
  return true;
}

def Sent.is_particle(t: Sent, i: Int) -> Bool {
  for l in t.lefts[i] {
    if (t.up[l] == "K") {
      return true;
    }
  }
  return false;
}

// Whether a word has a letter or a digit, of any script: a name does, and "....", "…" and "°" are none.
def has_letter(w: String) -> Bool {
  let bs = bytes(w);
  var i = 0;
  while (i < len(bs)) {
    let b = int(bs[i]);
    if (b == 0xC2) {
      i += 2;
      // U+0080 to U+00BF: signs
    } else if (b == 0xE2 && i + 1 < len(bs) && (int(bs[i + 1]) == 0x80 || int(bs[i + 1]) == 0x81)) {
      i += 3;
      // U+2000 to U+207F: dashes, quotation marks, dots
    } else if (b >= 128 || is_letter(bs[i]) || is_digit(bs[i])) {
      return true;
    } else {
      i += 1;
    }
  }
  return false;
}

// Whether one end of a fact names or says something.
def says_something(e: End) -> Bool {
  return match (e) {
    Name(n, _) => has_letter(n),
    Nothing => false,
    _ => true,
  };
}

// Whether a word says what a thing is like and is written with a capital wherever it stands: "Arab culture", "English units".
def Sent.is_proper_adjective(t: Sent, i: Int) -> Bool {
  return is_capital(t.form(i)) && list.any(t.s.words[i].entries, fn(e: String) => class_of(t.form(i), e) == ADJ && is_capital(e));
}

// A name as the reader gives it: a proper name as written, one individual; a noun by its base form with its parts in lower
// case but for what is always written with a capital, a kind of thing.
def Sent.name(t: Sent, i: Int) -> End {
  if (has(t.means, i)) {
    return Name(t.means[i].name, t.means[i].kind);
  }
  var ps: List<Int> = [];
  t.parts(i, inout ps);
  let head = t.head(i);
  if (head != i) {
    ps.append(head);
  }
  list.sort(inout ps);
  let proper = t.can[i] & NOUN == 0;
  // a plural title at the head of a proper name is not part of it: "Judges Brett Kavanaugh"
  if (proper && len(ps) > 1 && is_plural_noun(lower(t.form(ps[0]))) && t.is_given(ps[1])) {
    ps = slice(ps, 1, len(ps));
  }
  var out: List<String> = [];
  for k in ps {
    let w = t.form(k);
    if (proper || k != head && (t.can[k] & PROPER != 0 && t.can[k] & NOUN == 0 || t.is_proper_adjective(k))) {
      out.append(w);
    } else if (k == head) {
      out.append(match (t.is_mass(k)) {
        true => lower(w),
        false => t.one(k),
      });
    } else {
      out.append(lower(w));
    }
  }
  return Name(join(out, " "), !proper);
}

// Whether a word is part of a longer proper name: "Brett" of "Brett Kavanaugh".
def Sent.inside(t: Sent, i: Int) -> Bool {
  for l in t.rights[i] {
    if (t.up[l] == "G") {
      return true;
    }
  }
  return false;
}

// The plural title at the head of a proper name, by its base form: "judge" for "Judges Brett Kavanaugh"; else none.
def Sent.title(t: Sent, i: Int) -> String {
  if (t.can[i] & NOUN != 0 || t.can[i] & PROPER == 0) {
    return "";
  }
  var ps: List<Int> = [];
  t.parts(i, inout ps);
  list.sort(inout ps);
  let w = lower(t.form(ps[0]));
  return match (len(ps) > 1 && is_plural_noun(w) && t.is_given(ps[1])) {
    true => singular(w),
    false => "",
  };
}

def Sent.number(t: Sent, i: Int) -> End {
  match (parse_float(replace(t.form(i), ",", ""))) {
    Some(v) => {
      return Value(v, u8(0), u8(0));
    }
    None => {
      return Nothing;
    }
  }
}

// What a word is as the end of a fact: a date (a month with its day, TM, and its year, TY), a number, a name, or nothing.
def Sent.end_of(t: Sent, i: Int) -> End {
  if (t.can[i] & MONTH != 0 && is_in(t.form(i), "era")) {
    // the number before it, or after: "37 B.C.", "A.D. 79"
    let y = match (whole_of(t.form(i - 1)) > 0) {
      true => whole_of(t.form(i - 1)),
      false => whole_of(t.form(i + 1)),
    };
    return Day(i32(match (is_in(t.form(i), "before-christ")) {
      true => 0 - y,
      false => y,
    }), u8(0), u8(0));
  }
  if (t.can[i] & MONTH != 0) {
    var k = i;
    if (i > 1 && whole_of(t.form(i - 1)) >= 1 && whole_of(t.form(i - 1)) <= 31) {
      k = i - 1;
    }
    return t.date_at(k).e;
  }
  if (t.can[i] & NUMBER != 0) {
    return t.number(i);
  }
  if (t.is_name(i)) {
    return t.name(i);
  }
  return Nothing;
}

// ---------------------------------------------------------------- what a pronoun may stand for
// The verb whose clause a word is in: the one it is the subject of, or, up from it by the links, the first verb (`by`: Sent.upward).
def Sent.verb_told(t: Sent, i: Int, by: List<Int>) -> Int {
  var w = i;
  for n in 0 .. len(t.s.words) {
    for l in t.rights[w] {
      if (t.up[l] == "S" || t.up[l] == "SF") {
        return t.s.links[l].right;
      }
    }
    for l in t.lefts[w] {
      if (t.up[l] == "SI") {
        return t.s.links[l].left;
      }
    }
    if (w != i && t.can[w] & VERB != 0) {
      return w;
    }
    if (by[w] < 0) {
      break;
    }
    let l = t.s.links[by[w]];
    w = match (l.left == w) {
      true => l.right,
      false => l.left,
    };
  }
  return -1;
}

// How a word stands in its clause (std:reading.pronouns): MAIN, the subject of a main clause, which its opening points at (W), or what
// "there" says there is; CLAUSE, that of another clause, or what someone has ("Peter has a dog. It eats meat."); OBJECT; else OTHER.
def Sent.rank(t: Sent, i: Int) -> Int {
  if (list.any(t.rights[i], fn(l: Int) => t.up[l] == "S")) {
    return match (list.any(t.lefts[i], fn(l: Int) => t.up[l] == "W")) {
      true => MAIN,
      false => CLAUSE,
    };
  }
  for l in t.lefts[i] {
    if (t.up[l] == "SI" && t.is_turned(t.s.links[l].left)) {
      return MAIN;
    }
    if (t.up[l] == "O") {
      let v = t.s.links[l].left;
      return match (t.is_there(v)) {
        true => MAIN,
        false => match (t.verb(v) == the("have")) {
          true => CLAUSE,
          false => OBJECT,
        },
      };
    }
  }
  return OTHER;
}

// The sort of a name (std:reading.pronouns), by its words or, when they do not tell, by what the sentence says it is: "Nagano was an
// officer", "Doheny, a miner", "economist David Wheeler".
def Sent.sort_of(t: Sent, i: Int, names: List<Short>) -> Sort {
  var own = match (one_named(t.name(i), names)) {
    Name(n, kind) => sort_of_name(n, kind),
    _ => Sort(0, true),
  };
  // "the Constitution": no person's name has "the" before it, but "the Emperor" is one
  if (!own.sure && t.is_proper(i) && t.determined(i)) {
    let noun = sort_of_noun(lower(t.form(i)));
    own = match (noun.by == IT || list.any(t.lefts[i], fn(l: Int) => t.up[l] == "G")) {
      true => Sort(IT, true),
      false => noun,
    };
  }
  var ys: List<Int> = [];
  var is_so: List<Int> = [];
  for l in t.rights[i] {
    let w = t.s.links[l].right;
    if (t.up[l] == "MX") {
      ys = list.concat(ys, t.items(w));
    }
    if (t.up[l] == "S" && t.verb(w) == the("be") && !t.denied(w)) {
      is_so = t.is_said(w);
      ys = list.concat(ys, is_so);
    }
  }
  for l in t.lefts[i] {
    if (t.up[l] == "GN" || t.up[l] == "MX") {
      ys = list.concat(ys, t.items(t.s.links[l].left));
    }
  }
  for y in ys {
    match (t.name(y)) {
      Name(n, kind) => {
        let s = sort_of_name(n, kind);
        // "the head of the group was Bernard Glowinski": a person, whatever else a head is
        if (s.sure && (!own.sure || s.by & (HE | SHE) != 0 && own.by == IT && list.contains(is_so, y))) {
          return s;
        }
      }
      _ => {
      }
    }
  }
  return own;
}

// Whether a noun only says more of a name it is linked to: "economist David Wheeler", "Young, a scientist", "his father, Leopold".
def Sent.is_beside_name(t: Sent, i: Int) -> Bool {
  return t.can[i] & NOUN != 0 && (list.any(t.rights[i], fn(l: Int) => (t.up[l] == "GN" || t.up[l] == "MX") && t.is_proper(t.s.links[l].right)) || list.any(t.lefts[i], fn(l: Int) => t.up[l] == "MX" && t.is_name(t.s.links[l].left)));
}

// Whether a word is what a verb says its subject is, no other thing: "a drug" in "aspirin is a drug".
def Sent.is_what_is(t: Sent, i: Int) -> Bool {
  return list.any(t.lefts[i], fn(l: Int) => t.up[l] == "O" && t.verb(t.s.links[l].left) == the("be") && !t.is_there(t.s.links[l].left));
}

// Whether several things are named by a word: a plural, the subject of a verb in the plural, a people ("the Romans"), "CDs".
def Sent.is_many(t: Sent, i: Int) -> Bool {
  for l in t.rights[i] {
    if (t.up[l] == "S" && (starts_with(t.sub[l], "p") || starts_with(t.sub[l], "s"))) {
      // of a word the dictionary does not list it cannot say: "if neutrinos did have mass"
      return starts_with(t.sub[l], "p") || t.can[i] & NOUN != 0 && !listed(lower(t.form(i))) && t.is_plural(i);
    }
  }
  if (t.can[i] & NOUN != 0) {
    return !t.is_mass(i) && t.is_plural(i);
  }
  let w = t.form(i);
  if (!ends_with(w, "s")) {
    return false;
  }
  let one = slice(w, 0, len(w) - 1);
  return is_all_capitals(one) || listed(one) && !is_place(w) && t.determined(i);
}

def Sent.who(t: Sent, i: Int) -> List<Who> {
  return match (t.name(i)) {
    Name(n, kind) => [Who(n, kind, t.is_whole_kind(i))],
    _ => [],
  };
}
)synaptic";

const char kReadingFacts1[] = R"synaptic(
// What a sentence names and its pronouns, for one to stand for another (std:reading.pronouns).
def Sent.tells(t: Sent, names: List<Short>) -> Mentions {
  var named: List<Mention> = [];
  var pronouns: List<Pronoun> = [];
  let by = t.upward();
  // the last word is the end of the sentence
  let n = len(t.s.words) - 1;
  var verbs: List<Int> = [];
  for i in 0 .. n {
    verbs.append(match (len(t.lefts[i]) + len(t.rights[i]) == 0) {
      true => -1,
      false => t.verb_told(i, by),
    });
  }
  // the words that are parts of a longer name: "auction" of "auction house"
  var parts: List<Int> = [];
  for i in 1 .. n {
    if (t.is_name(i)) {
      var ps: List<Int> = [];
      t.parts(i, inout ps);
      parts = list.concat(parts, list.keep(ps, fn(k: Int) => k != i));
    }
  }
  for i in 1 .. n {
    if (len(t.lefts[i]) + len(t.rights[i]) == 0) {
      continue;
    }
    let w = lower(t.form(i));
    let rank = t.rank(i);
    if (t.is_name(i)) {
      if (list.contains(parts, i) || t.is_opener(i) || t.is_what_is(i) || is_time(w) || t.is_beside_name(i) || list.any(t.lefts[i], fn(l: Int) => is_in(t.whole_word(t.s.links[l].left), "none-of"))) {
        continue;
      }
      let many = t.is_many(i);
      let sort = match (many) {
        true => Sort(THEY, true),
        false => t.sort_of(i, names),
      };
      named.append(Mention(i, t.who(i), sort.by, sort.sure, rank));
      continue;
    }
    // a list as a whole: "copper and zinc"
    if (t.is_top(i)) {
      let all = t.items(i);
      if (len(all) > 1 && list.any(t.rights[i], fn(l: Int) => t.up[l] == "SJ")) {
        var who: List<Who> = [];
        for x in all {
          who = list.concat(who, t.who(x));
        }
        // "Grant, an endocrinologist and author": one who is both
        let one = !who[0].kind && lower(t.form(all[0] + 1)) == "," && is_in(lower(t.form(all[0] + 2)), "a");
        let both = !one && (w == the("and") || list.any(t.s.words, fn(x: LinkedWord) => lower(x.form) == the("and")));
        if (one) {
          continue;
        }
        named.append(Mention(i, match (both && len(who) == len(all)) {
          true => who,
          false => [],
        }, THEY, true, rank));
        continue;
      }
    }
    let which = pronoun_of(w);
    if (which == 0) {
      // a subject with no name of its own: "this", "one of them"; but not who speaks
      if (rank > OBJECT && !is_in(w, "who-speaks") && t.can[i] & VERB == 0 && !list.any(t.lefts[i], fn(l: Int) => list.contains(["MX", "R", "M", "B"], t.up[l]))) {
        let what = t.what_this_is(i);
        if (what >= 0) {
          named.append(Mention(what, t.who(what), match (t.is_many(what)) {
            true => THEY,
            false => t.sort_of(what, names).by,
          }, true, rank));
        } else {
          let by = match (list.any(t.rights[i], fn(l: Int) => t.up[l] == "S" && starts_with(t.sub[l], "p"))) {
            true => THEY,
            false => match (is_in(w, "this-or-what")) {
              true => IT,
              false => HE | SHE | IT,
            },
          };
          named.append(Mention(i, [], by, true, rank));
        }
      }
      continue;
    }
    if (list.any(t.rights[i], fn(l: Int) => t.up[l] == "SF") || which == IT && t.is_filler(i) || list.any(t.lefts[i], fn(l: Int) => t.up[l] == "O" && starts_with(t.sub[l], "Xi"))) {
      continue;
    }
    let own = list.any(t.rights[i], fn(l: Int) => t.up[l] == "D");
    var doers: List<Int> = [];
    if (verbs[i] >= 0) {
      doers = t.doers(verbs[i]);
    }
    var apart = doers;
    for k in 1 .. i {
      if (verbs[k] == verbs[i] && k != i) {
        apart.append(k);
      }
    }
    pronouns.append(Pronoun(i, which, own, rank, verbs[i], doers, apart, t.holders(i)));
  }
  return Mentions(named, pronouns, true);
}

// The nouns a pronoun is a part of the name of, which it does not stand for: "price" of "its price", "size" of "the size of its wings".
def Sent.holders(t: Sent, i: Int) -> List<Int> {
  var out: List<Int> = [];
  var w = i;
  for l in t.rights[i] {
    if (t.up[l] == "D") {
      w = t.s.links[l].right;
      out.append(w);
    }
  }
  while (true) {
    let of = list.keep(t.lefts[w], fn(l: Int) => t.up[l] == "J" && lower(t.form(t.s.links[l].left)) == the("of"));
    if (len(of) == 0) {
      break;
    }
    let held = list.keep(t.lefts[t.s.links[of[0]].left], fn(l: Int) => t.up[l] == "M");
    if (len(held) == 0) {
      break;
    }
    w = t.s.links[held[0]].left;
    out.append(w);
  }
  return out;
}

// What "this is a drug" says that this is: the drug's word, -1 for none.
def Sent.what_this_is(t: Sent, i: Int) -> Int {
  if (!is_in(lower(t.form(i)), "points-at")) {
    return -1;
  }
  for l in t.rights[i] {
    let v = t.s.links[l].right;
    if (t.up[l] == "S" && t.verb(v) == the("be")) {
      let ys = t.is_said(v);
      if (len(ys) == 1) {
        return ys[0];
      }
    }
  }
  return -1;
}

// Whether a verb's object is a time: "takes three years".
def Sent.takes_time(t: Sent, v: Int) -> Bool {
  return list.any(t.rights[v], fn(l: Int) => t.up[l] == "O" && is_time(lower(t.form(t.s.links[l].right))));
}

// Whether "it" is the subject of what only says that a clause after it is so, of the weather, of what is needed or of who did
// something: "it can be seen that", "it is good when", "it is worth noting", "it rains", "it may take effort to win", "what it means
// to win", "it was the prophet who fought".
def Sent.is_filler(t: Sent, i: Int) -> Bool {
  for l in t.rights[i] {
    if (t.up[l] != "S") {
      continue;
    }
    let v = t.s.links[l].right;
    if (t.verb(v) == the("be")) {
      for k in t.rights[v] {
        let y = t.s.links[k].right;
        // "it is the mayor that signs", "it was Anna who won"
        if (t.up[k] == "O" && (lower(t.form(y)) == the("worth") || (t.is_proper(y) || t.has_the(y)) && list.any(t.rights[y], fn(m: Int) => t.up[m] == "B") || t.is_name(y) && (t.is_proper(y) || t.determined(y)) && t.sort_of(y, []).by & IT == 0)) {
          return true;
        }
      }
    }
    for p in t.preds(v, Pred([], ["S"], [], false, false, []), []) {
      if (list.any(p.words, fn(w: String) => is_in(w, "weather")) || list.any(p.words, fn(w: String) => is_in(w, "takes-to")) && list.contains(p.words, the("to")) || list.contains(p.words, the("take")) && list.any(p.at, fn(x: Int) => t.takes_time(x))) {
        return true;
      }
      for x in p.at {
        if (list.contains(p.words, the("be")) && list.any(t.rights[x], fn(k: Int) => t.up[k] == "TH" || t.up[k] == "TO" && starts_with(t.sub[k], "t") || t.up[k] == "MV" && (starts_with(t.sub[k], "h") || starts_with(t.sub[k], "s") && is_in(lower(t.form(t.s.links[k].right)), "when-or-if")))) {
          return true;
        }
      }
    }
  }
  return false;
}

// ---------------------------------------------------------------- predicates
// A predicate: the words that say it by their base forms, the links between them, the words its objects hang from, and
// whether it is denied or only said to be possible. `sure`: every kept linkage says it. What is not sure is no fact, nor is
// anything that is said by way of it: no walk below goes on from it, so none follows the links of one linkage into another's.
struct Pred {
  words: List<String>,
  path: List<String>,
  at: List<Int>,
  neg: Bool,
  hedged: Bool,
  via: List<Int>,
}

def Pred.and_word(p: Pred, w: String) -> Pred {
  var q = p;
  q.words.append(w);
  return q;
}

// What was said before a list of verbs, for those after the word that joins it: "not" is said of what stands before "but" alone
// ("the seeds are not washed but dried").
def Pred.after(p: Pred, word: String) -> Pred {
  var q = p;
  q.neg = p.neg && word != the("but");
  return q;
}

def Pred.and_link(p: Pred, u: String) -> Pred {
  var q = p;
  q.path.append(u);
  return q;
}

// Whether a verb has an object of its own.
def Sent.has_object(t: Sent, v: Int) -> Bool {
  for l in t.rights[v] {
    if (t.up[l] == "O") {
      return true;
    }
  }
  return false;
}

// Whether a word that joins a list is "nor", or joins it to one that is: "neither Anna, Peter nor Mary".
def Sent.is_nor(t: Sent, i: Int) -> Bool {
  var way: List<Int> = [i];
  var k = 0;
  while (k < len(way)) {
    if (lower(t.form(way[k])) == the("nor")) {
      return true;
    }
    for l in t.rights[way[k]] {
      let y = t.s.links[l].right;
      if (list.contains(["SJ", "VJ", "AJ"], t.up[l]) && starts_with(t.sub[l], "l") && !list.contains(way, y)) {
        way.append(y);
      }
    }
    k += 1;
  }
  return false;
}

// Whether the word at `i` denies: "not", "never" and their like, or "longer", "means" and "way" that end "no longer", "by no
// means" and "in no way".
def Sent.says_not(t: Sent, i: Int) -> Bool {
  let w = lower(t.form(i));
  return is_not(w) || i > 0 && is_in(w, "not-after-no") && lower(t.form(i - 1)) == the("no");
}

// Whether what joins a list is "but" after a "not": "not a fish but a mammal" denies the first.
def Sent.is_not_but(t: Sent, i: Int) -> Bool {
  return list.any(t.lefts[i], fn(l: Int) => t.up[l] == "EB" && starts_with(t.sub[l], "y") && t.says_not(t.s.links[l].left));
}

// Whether "not" stands between what joins a list and its item `i`: "bread, not cheese", "bread and not cheese".
def Sent.not_joined(t: Sent, joiner: Int, i: Int) -> Bool {
  return list.any(t.rights[joiner], fn(l: Int) => t.up[l] == "EB" && t.s.links[l].right < i && t.says_not(t.s.links[l].right));
}

// Whether a word is denied: linked to "not", "never" or their like, or an item of a list "nor" joins or "not" stands right before, or
// what stands between "not" and "but".
def Sent.denied(t: Sent, i: Int) -> Bool {
  if (is_not(lower(t.form(i)))) {
    return true;
  }
  for l in t.rights[i] {
    if (list.contains(["SJ", "VJ", "AJ"], t.up[l]) && starts_with(t.sub[l], "l") && (t.is_nor(t.s.links[l].right) || t.is_not_but(t.s.links[l].right))) {
      return true;
    }
  }
  for l in t.lefts[i] {
    let u = t.up[l];
    if (list.contains(["SJ", "VJ", "AJ"], u) && starts_with(t.sub[l], "r") && (t.is_nor(t.s.links[l].left) || t.not_joined(t.s.links[l].left, i))) {
      return true;
    }
    if ((u == "E" || u == "EB" || u == "N" || u == "D") && t.says_not(t.s.links[l].left)) {
      return true;
    }
    // "not all birds" are some that do not, "none of the farmers" are farmers who do not
    if (u == "D" && is_not(split(t.whole_word(t.s.links[l].left), " ")[0])) {
      return true;
    }
    // (the same with one verb for them all: "none of the farmers grows wheat")
    if (u == "J" && list.any(t.lefts[t.s.links[l].left], fn(k: Int) => t.up[k] == "M" && is_not(lower(t.form(t.s.links[k].left))))) {
      return true;
    }
  }
  for l in t.rights[i] {
    let u = t.up[l];
    if ((u == "EB" || u == "N") && t.says_not(t.s.links[l].right)) {
      return true;
    }
  }
  return false;
}

// Whether a verb is denied, or one that helps it: "does not permit".
def Sent.denied_or_helped_so(t: Sent, v: Int) -> Bool {
  var at = v;
  for i in 0 .. len(t.s.words) {
    if (t.denied(at)) {
      return true;
    }
    let up = list.keep(t.lefts[at], fn(l: Int) => t.up[l] == "I" || t.up[l] == "PP");
    if (len(up) == 0) {
      return false;
    }
    at = t.s.links[up[0]].left;
  }
  return false;
}

// The words that a word of a list joins, each once though several links lead there: those before it, those after it.
def Sent.joined_before(t: Sent, i: Int, by: List<String>) -> List<Int> {
  var out: List<Int> = [];
  for l in t.lefts[i] {
    if (list.contains(by, t.up[l]) && starts_with(t.sub[l], "l") && !list.contains(out, t.s.links[l].left)) {
      out.append(t.s.links[l].left);
    }
  }
  return out;
}

def Sent.joined_after(t: Sent, i: Int, by: List<String>) -> List<Int> {
  var out: List<Int> = [];
  for l in t.rights[i] {
    if (list.contains(by, t.up[l]) && starts_with(t.sub[l], "r") && !list.contains(out, t.s.links[l].right)) {
      out.append(t.s.links[l].right);
    }
  }
  return out;
}

// Every predicate a verb says, `p` said before it: a list of verbs (VJ) says each; an auxiliary gives way to the verb it
// helps (PP, P, I), and a verb with an infinitive (TO) says itself and "want to eat". `way` is the words the walk came through:
// it enters none twice, as links can lead round ("and" to "then", and "then" to "and").
def Sent.preds(t: Sent, v: Int, p: Pred, way: List<Int>) -> List<Pred> {
  var out: List<Pred> = [];
  if (list.contains(way, v)) {
    return out;
  }
  let gone = list.concat(way, [v]);
  let ls = t.joined_before(v, ["VJ"]);
  let rs = t.joined_after(v, ["VJ"]);
  for w in ls {
    for q in t.preds(w, p, gone) {
      out.append(q);
    }
  }
  for w in rs {
    for q in t.preds(w, p.after(lower(t.form(v))), gone) {
      out.append(q);
    }
  }
  if (len(ls) + len(rs) > 0) {
    for i in 0 .. len(out) {
      out[i].at.append(v);
    }
    return out;
  }
  if (t.can[v] & VERB == 0) {
    return out;
  }
  let form = lower(t.form(v));
  let base = t.verb(v);
  var q = p;
  q.neg = q.neg || t.denied(v);
  q.at.append(v);
  // the verb this one helps
  var helps = false;
  for l in t.rights[v] {
    let u = t.up[l];
    let w = t.s.links[l].right;
    let s = t.sub[l];
    if (u == "PP") {
      helps = true;
      for x in t.preds(w, q.and_link(u), gone) {
        out.append(x);
      }
    } else if (u == "I" && (is_modal(base) || base == the("do") || base == the("help") && !t.has_object(v))) {
      helps = true;
      var r = q.and_link(u);
      if (is_modal(base)) {
        r.words.append(base);
        r.hedged = true;
      }
      // "helps prevent disease"
      if (base == the("help")) {
        r.words.append(base);
      }
      for x in t.preds(w, r, gone) {
        out.append(x);
      }
    } else if (u == "P" && starts_with(s, "g")) {
      // "is eating"; "stopped eating"
      helps = true;
      let r = match (base == the("be")) {
        true => q.and_link(u),
        false => q.and_link(u).and_word(base),
      };
      for x in t.preds(w, r, gone) {
        out.append(x);
      }
    } else if (u == "P" && (starts_with(s, "v") || starts_with(s, "a"))) {
      helps = true;
      for x in t.participles(w, q.and_link(u), gone) {
        out.append(x);
      }
    }
  }
  if (helps) {
    return out;
  }
  q.words.append(base);
  for l in t.rights[v] {
    if (t.up[l] == "K") {
      q.words.append(lower(t.form(t.s.links[l].right)));
    }
  }
  out.append(q);
  // "want to eat", "goes there to study art"; in "the law requires companies to pay" it is the companies that pay (`bidden`)
  let other = t.has_object(v) && !is_in(base, "does-it-itself");
  // "is a part of the system to keep it warm": what a thing is does nothing for the end its name says, but "became the first ship to
  // cross the ocean" says that it did
  let is = is_in(base, "is-or-becomes");
  var one = false;
  if (is) {
    for l in t.rights[v] {
      one = one || t.up[l] == "O" && t.is_one_of_all(v, t.s.links[l].right);
    }
  }
  for l in t.rights[v] {
    let to = t.s.links[l].right;
    // "did not write in order to please" tells of no pleasing
    let vain = q.neg && t.up[l] == "MV" && t.whole_word(to) != the("to");
    if (t.up[l] == "TO" && !other || t.up[l] == "MV" && !vain && (!is || one || !t.has_object(v)) && starts_with(t.sub[l], "i") && len(t.called(v)) == 0) {
      for k in t.rights[to] {
        if (t.up[k] == "I") {
          var r = match (one) {
            true => p.and_link(t.up[l]),
            false => q.and_link(t.up[l]).and_word(the("to")),
          };
          r.at = [];
          for x in t.preds(t.s.links[k].right, r, gone) {
            out.append(x);
          }
        }
      }
    }
  }
  return out;
}

// Whom a verb calls on by its preposition, as the links that lead there: "calls on governments to act".
def Sent.called(t: Sent, v: Int) -> List<Int> {
  var out: List<Int> = [];
  let base = t.verb(v);
  for l in t.rights[v] {
    let w = lower(t.form(t.s.links[l].right));
    if (t.up[l] == "MV" && is_in(base + " " + w, "calls-on")) {
      for k in t.rights[t.s.links[l].right] {
        if (t.up[k] == "J") {
          out.append(k);
        }
      }
    }
  }
  return out;
}

// What someone is bidden, let or helped to do is said of them, in the words "are required to publish reports" has: "the law
// requires companies to publish reports", "helps staff develop programs", "calls on governments to act".
def Sent.bidden(t: Sent, v: Int, inout out: List<Read>) {
  var whom = t.called(v);
  let by = match (len(whom) > 0) {
    true => lower(t.form(t.s.links[whom[0]].left)),
    false => "",
  };
  for l in t.rights[v] {
    if (t.up[l] == "O" && by == "") {
      whom.append(l);
    }
  }
  if (len(whom) == 0) {
    return;
  }
  var p = Pred([the("be"), participle(t.verb(v))], ["O"], [], t.denied_or_helped_so(v), false, []);
  if (by != "") {
    p.words.append(by);
  }
  p.words.append(the("to"));
  for l in t.rights[v] {
    let w = t.s.links[l].right;
    var ps: List<Pred> = [];
    if (t.up[l] == "TO" && by == "" || t.up[l] == "MV" && by != "" && starts_with(t.sub[l], "i")) {
      for k in t.rights[w] {
        if (t.up[k] == "I") {
          for q in t.preds(t.s.links[k].right, p.and_link("TO"), []) {
            ps.append(q);
          }
        }
      }
    } else if (t.up[l] == "I" && by == "") {
      ps = t.preds(w, p.and_link("I"), []);
    }
    for q in ps {
      for k in whom {
        t.args(t.subjects(t.s.links[k].right), q, [], inout out);
      }
    }
  }
}

// "be" and a participle or an adjective: "be born"; a list of them (VJ, AJ) each.
def Sent.participles(t: Sent, w: Int, p: Pred, way: List<Int>) -> List<Pred> {
  var out: List<Pred> = [];
  if (list.contains(way, w)) {
    return out;
  }
  let gone = list.concat(way, [w]);
  let ls = t.joined_before(w, ["VJ", "AJ", "SJ"]);
  let rs = t.joined_after(w, ["VJ", "AJ", "SJ"]);
  for v in ls {
    for q in t.participles(v, p, gone) {
      out.append(q);
    }
  }
  for v in rs {
    for q in t.participles(v, p.after(lower(t.form(w))), gone) {
      out.append(q);
    }
  }
  if (len(ls) + len(rs) > 0) {
    for i in 0 .. len(out) {
      out[i].at.append(w);
    }
    return out;
  }
  let idiom = len(split(t.prep_words(w), " ")) > 1;
  if (t.can[w] & (VERB | ADJ) == 0 && !idiom) {
    return out;
  }
  var q = p;
  q.neg = q.neg || t.denied(w);
  q.words.append(the("be"));
  // "less important than"
  for l in t.lefts[w] {
    let much = lower(t.form(t.s.links[l].left));
    if (t.up[l] == "EA" && is_in(much, "more-or-less")) {
      q.words.append(much);
    }
  }
  q.words.append(match (idiom) {
    true => t.prep_words(w),
    false => lower(t.form(w)),
  });
  for l in t.rights[w] {
    if (t.up[l] == "K") {
      q.words.append(lower(t.form(t.s.links[l].right)));
    }
  }
  q.at.append(w);
  out.append(q);
  for l in t.rights[w] {
    if (t.up[l] == "TO") {
      let to = t.s.links[l].right;
      for k in t.rights[to] {
        if (t.up[k] == "I") {
          var r = q.and_link("TO").and_word(the("to"));
          r.at = [];
          for x in t.preds(t.s.links[k].right, r, gone) {
            out.append(x);
          }
        }
      }
    }
  }
  return out;
}

// A fact kept, once: said by every kept linkage, between two different things, the first of them a name.
def Sent.say(t: Sent, x: End, p: Pred, o: End, denied: Bool, inout out: List<Read>) {
  let named = match (x) {
    Name(_, _) => true,
    _ => false,
  };
  if (!named || !says_something(x) || !says_something(o)) {
    return;
  }
  let k = Kind(join(p.path, " "), join(p.words, " "));
  // "http://" is no verb
  if (x == o || !has_letter(k.words)) {
    return;
  }
  let r = Read(x, k, o, p.neg || denied, p.hedged, u32(t.s.start));
  if (!list.contains(out, r)) {
    out.append(r);
  }
}

// The words of a preposition: an idiom's ("such as", "because of"), or the word itself.
def Sent.prep_words(t: Sent, w: Int) -> String {
  if (lower(t.form(w)) == the("including") || t.form(w) == ":") {
    return the("include");
  }
  let words = t.whole_word(w);
  return match (is_in(words, "gives-examples")) {
    true => the("such as"),
    false => words,
  };
}

// A word with the words of the dictionary's idiom it ends: "because of", "not all"; else the word alone.
def Sent.whole_word(t: Sent, w: Int) -> String {
  var ps: List<Int> = [w];
  var i = 0;
  while (i < len(ps)) {
    for l in t.lefts[ps[i]] {
      let k = t.s.links[l].left;
      if (starts_with(t.up[l], "_I") && !list.contains(ps, k)) {
        ps.append(k);
      }
    }
    i += 1;
  }
  list.sort(inout ps);
  var out: List<String> = [];
  for k in ps {
    out.append(lower(t.form(k)));
  }
  return join(out, " ");
}

// What a preposition joins its left side to, `p` said before it: its objects (J), a year or a date (IN, ON), and what a
// gerund after it does ("for installing heat"); a list of prepositions (MJ) each.
def Sent.prep(t: Sent, xs: List<Int>, w: Int, p: Pred, way: List<Int>, inout out: List<Read>) {
  if (list.contains(way, w) || list.contains(p.via, w)) {
    return;
  }
  let gone = list.concat(way, [w]);
  let ls = t.joined_before(w, ["MJ"]);
  let rs = t.joined_after(w, ["MJ"]);
  for v in ls {
    var q = p;
    q.neg = p.neg || t.is_not_but(w);
    t.prep(xs, v, q, gone, inout out);
  }
  for v in rs {
    // "into a machine but not into a lever", "not to articles but to abstracts"
    var q = p.after(lower(t.form(w)));
    q.neg = q.neg || t.not_joined(w, v);
    t.prep(xs, v, q, gone, inout out);
  }
  if (len(ls) + len(rs) > 0) {
    return;
  }
  // "the prostitute but indifference to the client": "but" says of nothing where it stands to another
  if (t.prep_words(w) == the("but")) {
    return;
  }
  // "three things: flour, sugar and butter" are its sorts; one alone after the colon is not
  if (t.form(w) == ":" && list.any(t.rights[w], fn(l: Int) => t.up[l] == "J" && len(t.items(t.s.links[l].right)) < 2)) {
    return;
  }
  var q = p.and_word(t.prep_words(w));
  q.via.append(w);
  // "run on gas, not on oil"
  q.neg = q.neg || list.any(t.lefts[w], fn(l: Int) => t.up[l] == "E" && lower(t.form(t.s.links[l].left)) == the("not"));
  for l in t.rights[w] {
    let u = t.up[l];
    let y = t.s.links[l].right;
    if (u == "M" && starts_with(t.sub[l], "g")) {
      // "after leaving Yale" is another thing the same one did; "before reaching Rome" need not have been done, and "used for
      // making cheese" goes on with what it is used for
      let when = is_in(lower(t.form(w)), "when");
      var r = match (when) {
        true => Pred([], ["MV", "M"], [], false, p.hedged, p.via),
        false => q.and_link("M"),
      };
      r.at = [];
      // what a verb and its object both have is the verb's: "prevent disease by washing hands"
      if (len(p.words) == 0 && t.is_adverbial(w)) {
        continue;
      }
      for v in t.preds(y, r, gone) {
        t.args(xs, v, gone, inout out);
      }
      continue;
    }
    // "north of the river"
    if (u == "OF") {
      t.prep(xs, y, q.and_link(u), gone, inout out);
    }
    if (u == "J" || u == "JG" || u == "JT") {
      let r = q.and_link(match (u == "JG") {
        true => "J",
        false => u,
      });
      let all = match (t.is_sorts(w)) {
        true => t.items(y),
        false => t.places(y),
      };
      for z in all {
        for x in xs {
          // "farmers, especially women": not every woman is a farmer
          let some = r.words == [the("such as")] && (is_in(lower(t.form(w)), "most-of-all") || !t.is_sort_of(z, x));
          t.tell(x, match (some) {
            true => r.of_these(),
            false => r,
          }, z, t.denied(z), inout out);
        }
      }
    }
  }
}

// What a predicate joins its subjects to: its objects (O), what its prepositions hold (MV, OF, Pp), and, for "be", what the
// name it gives holds by a preposition ("is the capital of France").
// Whether a word that opens a clause is a preposition that says where, when or how, of a thing ("in 1955", "during the
// attack", not "in contrast" nor "by adding salt").
def Sent.sets(t: Sent, w: Int) -> Bool {
  if (t.can[w] & (VERB | NOUN | PROPER) != 0 || !is_in(t.prep_words(w), "setting")) {
    return false;
  }
  for l in t.rights[w] {
    if (t.up[l] == "J" && is_in(lower(t.form(t.s.links[l].right)), "opener") || t.up[l] == "M") {
      return false;
    }
  }
  return true;
}

// Whether a preposition hangs from a verb.
def Sent.is_adverbial(t: Sent, w: Int) -> Bool {
  for l in t.lefts[w] {
    if (t.up[l] == "MV") {
      return true;
    }
  }
  return false;
}

def Sent.args(t: Sent, xs: List<Int>, p: Pred, way: List<Int>, inout out: List<Read>) {
  let be = len(p.words) > 0 && p.words[len(p.words) - 1] == the("be");
  for n in p.at {
    // "showed no decay over time": what is not shown is not shown over time
    let none = list.any(t.rights[n], fn(l: Int) => t.up[l] == "O" && t.is_none(t.s.links[l].right));
    for l in t.rights[n] {
      let u = t.up[l];
      let y = t.s.links[l].right;
      if (u == "O") {
        let q = p.and_link("O");
        // "elected Anna president", "call the lion a king": the second is what the first is said to be
        let whom = match (is_in(p.words[len(p.words) - 1], "naming") && !t.is_passive(n)) {
          true => t.first_object(n, y),
          false => -1,
        };
        if (whom >= 0) {
          let r = Pred([the("be"), participle(p.words[len(p.words) - 1])], ["O", "O"], p.at, p.neg, p.hedged || len(p.words) > 1, p.via);
          for z in t.items(y) {
            for x in t.items(whom) {
              t.tell(x, r, z, t.denied(z), inout out);
            }
          }
          continue;
        }
        for z in t.items(y) {
          if (be && t.can[z] & NUMBER != 0) {
            t.figure(xs, z, q, inout out);
            continue;
          }
          // "is 25 degrees": the number, and what it counts
          let much = match (be) {
            true => t.count_of(z),
            false => Nothing,
          };
          if (much != Nothing) {
            let r = q.and_word(t.one(z));
            for x in xs {
              t.tell_end(x, r, much, false, inout out);
            }
            continue;
          }
          let part = t.part_of(z);
          let r = match (be && part != "") {
            true => q.and_word(part).and_word(the("of")),
            false => q,
          };
          for x in xs {
            let some = be && part == "" && len(p.words) == 1 && (p.path[0] == "B" || !t.is_general(x, n, z));
            t.tell(x, match (some) {
              true => r.of_these(),
              false => r,
            }, z, t.denied(z), inout out);
          }
          if (be && part == "") {
            t.holds(xs, z, q, way, inout out);
          }
        }
      } else if (u == "MV" && be && (t.holder(y) != n || t.after_comma(y)) || t.is_sorts(y) || t.prep_words(y) == the("according to") && t.after_comma(y)) {
        continue;
      } else if (u == "OF" || u == "P" && starts_with(t.sub[l], "p") || u == "MV" && !starts_with(t.sub[l], "g") && !starts_with(t.sub[l], "i")) {
        // "is taller than John"; "sells more cars than trucks" sells no thing by "than"
        if (u == "MV" && t.can[n] & ADJ == 0 && (lower(t.form(y)) == the("than") || t.compares(n, y))) {
          continue;
        }
        var q = p.and_link(u);
        q.neg = q.neg || none;
        t.prep(xs, y, q, way, inout out);
        // an adverb between: "found mainly in fruits"
        for k in t.rights[y] {
          if (t.up[k] == "MV") {
            t.prep(xs, t.s.links[k].right, q.and_link("MV"), way, inout out);
          }
        }
      }
    }
  }
}

// The link by which each word hangs from the word above it, up to the verb of the main clause, which the opening of the sentence
// (WV) points at: whatever kinds of links lie on the way, up is towards that verb. -1 for that verb and for what is not linked
// to it.
def Sent.upward(t: Sent) -> List<Int> {
  var by: List<Int> = [];
  var seen: List<Bool> = [];
  for w in t.s.words {
    by.append(-1);
    seen.append(false);
  }
  var row: List<Int> = [];
  for l in t.rights[0] {
    if (t.up[l] == "WV") {
      row.append(t.s.links[l].right);
      seen[t.s.links[l].right] = true;
    }
  }
  seen[0] = true;
  var i = 0;
  while (i < len(row)) {
    let w = row[i];
    for ends in [t.lefts[w], t.rights[w]] {
      for l in ends {
        let y = match (t.s.links[l].left == w) {
          true => t.s.links[l].right,
          false => t.s.links[l].left,
        };
        if (!seen[y]) {
          seen[y] = true;
          by[y] = l;
          row.append(y);
        }
      }
    }
    i += 1;
  }
  return by;
}

// The verb a comma goes back up to from verb `v`: the comma closes what says which one a noun before it is ("policies that help
// people exercise their rights, expanding ...", "storms that wander close, adding ..."), and what comes after it hangs from the
// verb above that noun.
def Sent.back_up(t: Sent, v: Int) -> Int {
  let by = t.upward();
  var verb = v;
  var out = false;
  var w = v;
  while (by[w] >= 0) {
    let l = by[w];
    let y = match (t.s.links[l].left == w) {
      true => t.s.links[l].right,
      false => t.s.links[l].left,
    };
    let which = list.contains(["R", "B", "RS"], t.up[l]) || t.up[l] == "M" && t.s.links[l].left == y && t.can[w] & (VERB | ADJ) != 0;
    out = out || which;
    if (out && !which && t.can[y] & VERB != 0) {
      verb = y;
      out = false;
    }
    w = y;
  }
  return verb;
}

def Sent.is_using(t: Sent, i: Int) -> Bool {
  return t.can[i] & ING != 0 && lower(t.form(i)) == the("using");
}

// Whether a word is an -ing form, or joins them (VG, whose second letter says what it joins).
def Sent.is_ing(t: Sent, v: Int) -> Bool {
  return t.can[v] & ING != 0 || t.joins_forms(v, "g");
}

// Whether a word is a past form, or joins participles.
def Sent.is_past(t: Sent, v: Int) -> Bool {
  return t.can[v] & PAST != 0 || t.joins_forms(v, "v");
}

// Whether a word joins verbs of the form that a letter of its links says: "lgi" is the left of two -ing forms.
def Sent.joins_forms(t: Sent, v: Int, form: String) -> Bool {
  return list.any(t.lefts[v], fn(l: Int) => t.up[l] == "VJ" && starts_with(t.sub[l], "l" + form));
}

// Who does what a verb says, up from it: the subject of its clause, the noun it hangs from, or who does the verb it hangs from,
// and so on up. "Music" for "facilitating" in "Music changes tasks, facilitating connections".
def Sent.doers(t: Sent, v: Int) -> List<Int> {
  var seen: List<Int> = [];
  return t.doers_up(v, inout seen);
}

def Sent.doers_up(t: Sent, v: Int, inout seen: List<Int>) -> List<Int> {
  var out: List<Int> = [];
  if (list.contains(seen, v)) {
    return out;
  }
  seen.append(v);
  for k in t.finite(v) {
    for x in t.subjects(t.s.links[k].left) {
      if (!list.contains(out, x)) {
        out.append(x);
      }
    }
  }
  if (len(out) > 0) {
    return out;
  }
  // one of a list of verbs: "artists selling their goods and offering portraits"
  for l in t.rights[v] {
    if (t.up[l] == "VJ" && starts_with(t.sub[l], "l")) {
      return t.doers_up(t.s.links[l].right, inout seen);
    }
  }
  for l in t.lefts[v] {
    if (t.up[l] == "VJ" && starts_with(t.sub[l], "r")) {
      return t.doers_up(t.s.links[l].left, inout seen);
    }
  }
  for l in t.lefts[v] {
    let w = t.s.links[l].left;
    // "policies help people exercise their rights", "the law requires companies to report": the object does it
    let told = match (t.up[l] == "I" || t.up[l] == "TO") {
      true => list.keep(t.joined_right(w, "O"), fn(y: Int) => y < v),
      false => [],
    };
    var up: List<Int> = [];
    if (t.up[l] == "M" || t.up[l] == "MX") {
      up = t.subjects(w);
    } else if (len(told) > 0) {
      up = t.items(told[0]);
    } else if (list.contains(["MV", "P", "PP", "I", "TO"], t.up[l])) {
      up = t.doers_up(w, inout seen);
    }
    for x in up {
      if (!list.contains(out, x)) {
        out.append(x);
      }
    }
  }
  return out;
}

// Whether what verb `v` says is done to its subject, alone or in a list of verbs.
def Sent.is_done_to(t: Sent, v: Int) -> Bool {
  return t.is_passive(v) || list.any(t.lefts[v], fn(l: Int) => t.up[l] == "VJ" && t.is_passive(t.s.links[l].left)) || list.any(t.rights[v], fn(l: Int) => t.up[l] == "VJ" && t.is_passive(t.s.links[l].right));
}

// Whether what verb `v` says, or the verb it helps, is done to its subject: "can" in "can be improved". A participle linked as
// an adjective ("improved" there, as "tired" in "is tired") may be, so it is taken to be.
def Sent.ends_passive(t: Sent, v: Int) -> Bool {
  var way: List<Int> = [v];
  var k = 0;
  while (k < len(way)) {
    let w = way[k];
    if (t.is_done_to(w) || list.any(t.lefts[w], fn(l: Int) => t.up[l] == "P") && participle(t.verb(w)) == lower(t.form(w))) {
      return true;
    }
    for l in t.rights[w] {
      if (list.contains(["I", "PP", "P"], t.up[l]) && !list.contains(way, t.s.links[l].right)) {
        way.append(t.s.links[l].right);
      }
    }
    k += 1;
  }
  return false;
}

// The words to the right of `w` that a link of type `kind` joins to it.
def Sent.joined_right(t: Sent, w: Int, kind: String) -> List<Int> {
  var out: List<Int> = [];
  for l in t.rights[w] {
    if (t.up[l] == kind) {
      out.append(t.s.links[l].right);
    }
  }
  return out;
}

// Who does what the preposition or conjunction `p` opens a clause with, when that clause has no subject of its own: who does
// what it hangs from, as it says when, how or in spite of what that is done. "The village responds by creating glaciers", "After
// forcing the army out, the group ...". Nobody when the verb above says what is done to its subject ("The wall was built by
// laying bricks"), when it hangs from a noun ("a way of measuring time"), or when the preposition belongs to what the verb
// means ("used as a key for leading", "keep people from smoking", "insist on leaving"): who does it is then the verb's
// to say, not the grammar's.
// And nobody when the clause need not have come about: "died before reaching Rome", "rather than selling the house". After a
// verb, "after", "since", "while" and "when" say when: `preds` has read those.
def Sent.doers_by(t: Sent, p: Int) -> List<Int> {
  var out: List<Int> = [];
  if (is_in(lower(t.form(p)), "not-by-its-doer")) {
    return out;
  }
  for l in t.rights[p] {
    if (t.up[l] == "CO") {
      let y = t.s.links[l].right;
      let verbs = t.joined_right(y, "S");
      if (len(verbs) > 0 && !list.any(verbs, fn(v: Int) => t.ends_passive(v))) {
        out = t.subjects(y);
      }
    }
  }
  for l in t.lefts[p] {
    let y = t.s.links[l].left;
    if (t.up[l] == "MV" && t.can[y] & VERB != 0 && !t.is_done_to(y) && !is_in(lower(t.form(p)), "says-when")) {
      out = t.doers(y);
    }
  }
  return out;
}

// Whether a participle is what is done to something: "are called", "a thing called".
def Sent.is_passive(t: Sent, n: Int) -> Bool {
  for l in t.lefts[n] {
    if ((t.up[l] == "P" || t.up[l] == "M") && starts_with(t.sub[l], "v")) {
      return true;
    }
  }
  return false;
}

// Whether some linkage joins a word to "as" as what is compared: "as tall as Peter".
def Sent.compares(t: Sent, n: Int, y: Int) -> Bool {
  for l in t.rights[n] {
    if (t.s.links[l].right == y && t.up[l] == "MV" && starts_with(t.sub[l], "z")) {
      return true;
    }
  }
  return false;
}

// The object of verb `v` before another, `y`, that every linkage gives it, -1 for none: "Anna" in "elected Anna president".
def Sent.first_object(t: Sent, v: Int, y: Int) -> Int {
  for l in t.rights[v] {
    let x = t.s.links[l].right;
    if (t.up[l] == "O" && x < y && t.can[x] & ING == 0) {
      return x;
    }
  }
  return -1;
}

// The number written in figures that says how many of a noun: "25 degrees".
def Sent.count_of(t: Sent, z: Int) -> End {
  for l in t.lefts[z] {
    let w = t.s.links[l].left;
    if ((t.up[l] == "D" || t.up[l] == "NM") && t.can[w] & NUMBER != 0) {
      return t.number(w);
    }
  }
  return Nothing;
}

// The word a name is said to be only a part by, "part" in "part of the game"; none for a word of quantity ("a number of").
def Sent.part_of(t: Sent, z: Int) -> String {
  for l in t.lefts[z] {
    if (t.up[l] == "J") {
      for k in t.lefts[t.s.links[l].left] {
        let w = lower(t.form(t.s.links[k].left));
        if (t.up[k] == "OF" && starts_with(t.sub[k], "d") && !is_quantity(w)) {
          return singular(w);
        }
      }
    }
  }
  return "";
}

// What the name a copula gives holds by its prepositions: "is the capital of France".
def Sent.holds(t: Sent, xs: List<Int>, y: Int, p: Pred, way: List<Int>, inout out: List<Read>) {
  let q = p.and_word(t.one(y));
  for l in t.rights[y] {
    if (t.up[l] == "OF" || t.up[l] == "M" && !starts_with(t.sub[l], "v") && !starts_with(t.sub[l], "g")) {
      t.prep(xs, t.s.links[l].right, q.and_link(t.up[l]), way, inout out);
    }
  }
}

// A figure: "the population of Paris is 2,100,000" says it of Paris, by the words between.
def Sent.figure(t: Sent, xs: List<Int>, v: Int, p: Pred, inout out: List<Read>) {
  for x in xs {
    var of_name = false;
    for l in t.rights[x] {
      if (t.up[l] == "M" || t.up[l] == "OF") {
        let w = t.s.links[l].right;
        for k in t.rights[w] {
          if (t.up[k] == "J") {
            for z in t.items(t.s.links[k].right) {
              var q = p;
              q.words = split(join([t.one(x), t.prep_words(w), join(p.words, " ")], " "), " ");
              q.path = split(join([t.up[l], "J", join(p.path, " ")], " "), " ");
              match (t.end_of(z)) {
                Name(_, _) => {
                  t.tell_end(z, q, t.number(v), false, inout out);
                }
                _ => {
                }
              }
              of_name = true;
            }
          }
        }
      }
    }
    if (!of_name) {
      t.tell_end(x, p, t.number(v), false, inout out);
    }
  }
}

// ---------------------------------------------------------------- the facts of a sentence
// The names a subject word stands for: itself or a list's items; for "who", "which" and "that", the name before it (R, MX).
def Sent.subjects(t: Sent, w: Int) -> List<Int> {
  var out: List<Int> = [];
  for i in t.items(w) {
    if (t.is_name(i)) {
      out.append(i);
    }
  }
  if (len(out) == 0) {
    for l in t.lefts[w] {
      // "who" and "that" are the name before them; "you" in "the bread you ate" is not
      if (t.up[l] == "R" && !starts_with(t.sub[l], "n") || t.up[l] == "MX" && ends_with(t.sub[l], "r")) {
        for i in t.items(t.s.links[l].left) {
          if (t.is_name(i)) {
            out.append(i);
          }
        }
      }
    }
  }
  return out;
}

// The links from its subject to the verb that opens the clause a verb is in: "Mary has" for "written" in "that Mary has written",
// by way of what it helps (I, PP, P), of "to" (TO) and of a list of verbs (VJ).
def Sent.finite(t: Sent, v: Int) -> List<Int> {
  var out: List<Int> = [];
  var xs: List<Int> = [v];
  var i = 0;
  while (i < len(xs) && i < len(t.s.words)) {
    for l in t.lefts[xs[i]] {
      let u = t.up[l];
      let w = t.s.links[l].left;
      if (u == "S") {
        out.append(l);
      } else if (list.contains(["I", "PP", "P", "TO"], u) || u == "VJ" && starts_with(t.sub[l], "r")) {
        if (!list.contains(xs, w)) {
          xs.append(w);
        }
      }
    }
    for l in t.rights[xs[i]] {
      if (t.up[l] == "VJ" && starts_with(t.sub[l], "l") && !list.contains(xs, t.s.links[l].right)) {
        xs.append(t.s.links[l].right);
      }
    }
    i += 1;
  }
  return out;
}

// Whether a verb's clause is supposed or asked, by the word that opens it: "if a whale is a fish", "whether aid helps", "unless it
// rains". The sentence does not say that it is so, only that it may be, as a modal does.
def Sent.is_supposed(t: Sent, v: Int) -> Bool {
  for l in t.lefts[v] {
    if (t.up[l] == "CV" && t.supposes(l)) {
      return true;
    }
  }
  return false;
}

// Whether a verb stands before its subject because of what opens the sentence, and it tells and does not ask: "never have the farmers
// seen such a harvest", "not only did the firm lose money".
def Sent.is_turned(t: Sent, v: Int) -> Bool {
  return list.any(t.lefts[v], fn(l: Int) => t.up[l] == "Q" && starts_with(t.sub[l], "wn"));
}

// Whether what opens it so denies it: "never", but not "not only".
def Sent.is_turned_not(t: Sent, v: Int) -> Bool {
  return list.any(t.lefts[v], fn(l: Int) => t.up[l] == "Q" && starts_with(t.sub[l], "wnd"));
}

// Whether a link is from a word that opens what is supposed or asked.
def Sent.supposes(t: Sent, l: Int) -> Bool {
  return is_in(lower(t.form(t.s.links[l].left)), "if");
}

// Whether a word is "which" or its like that says more of a name before it: "the book, which Mary wrote".
def Sent.is_which(t: Sent, w: Int) -> Bool {
  for l in t.lefts[w] {
    if (t.up[l] == "MX" && ends_with(t.sub[l], "r")) {
      return true;
    }
  }
  return false;
}

// What a clause that a name is taken out of says of it, by link `l` (B) from the name, or its "which", to the verb it is the
// object of or to the preposition that holds it: "the book that Mary has written", "the house that Jack lived in".
def Sent.taken(t: Sent, l: Int, inout out: List<Read>) {
  let w = t.s.links[l].left;
  let v = t.s.links[l].right;
  if (!t.opens(w) && !t.is_which(w) && lower(t.form(w)) != the("what")) {
    return;
  }
  // the preposition the name is taken from, and the verbs it hangs from
  var hosts: List<Int> = [v];
  let by = t.can[v] & VERB == 0 && !t.is_top_verb(v);
  if (by) {
    hosts = [];
    for k in t.lefts[v] {
      if (t.up[k] == "MV") {
        hosts.append(t.s.links[k].left);
      }
    }
  }
  for h in hosts {
    for k in t.finite(h) {
      let s = t.s.links[k].left;
      let xs = t.subjects(s);
      for p in t.preds(t.s.links[k].right, Pred([], ["S"], [], list.contains(t.all_denied(xs), true), false, []), []) {
        // "the steps industry takes to prepare for storms" are taken, not prepared
        if (p.at[len(p.at) - 1] != h || list.contains(p.path, "MV") || !t.is_taken(w, s, p)) {
          continue;
        }
        let q = match (by) {
          true => p.and_link("MV").and_word(t.prep_words(v)),
          false => p,
        };
        for x in xs {
          for y in t.what_is(w) {
            t.tell(x, q.and_link("B"), y, false, inout out);
          }
        }
      }
    }
  }
}

// Whether a word joins verbs: "uses and sells".
def Sent.is_top_verb(t: Sent, v: Int) -> Bool {
  for l in t.lefts[v] {
    if (t.up[l] == "VJ") {
      return true;
    }
  }
  return false;
}

// The names a clause is taken out of: those of its word, or what "what" is said to be: "what the company sells is furniture".
def Sent.what_is(t: Sent, w: Int) -> List<Int> {
  if (lower(t.form(w)) == the("what")) {
    for l in t.rights[w] {
      if (t.up[l] == "S" && t.verb(t.s.links[l].right) == the("be")) {
        return t.is_said(t.s.links[l].right);
      }
    }
    return [];
  }
  return t.subjects(w);
}

// Whether a verb's subject is "it" that stands for what comes after: "it was Anna who found the key".
def Sent.is_it(t: Sent, v: Int) -> Bool {
  for l in t.lefts[v] {
    if (t.up[l] == "SF" && lower(t.form(t.s.links[l].left)) == the("it")) {
      return true;
    }
  }
  return false;
}

// What "it was" or "what it does is" gives.
def Sent.is_said(t: Sent, v: Int) -> List<Int> {
  var out: List<Int> = [];
  for l in t.rights[v] {
    if (t.up[l] == "O" && !t.denied(v)) {
      for x in t.items(t.s.links[l].right) {
        if (t.is_name(x)) {
          out.append(x);
        }
      }
    }
  }
  return out;
}

// What a clause says a name is the place of, by link `l` (CV) to its verb: "the city in which he was born", "Texas, where the
// plant grows".
def Sent.placed(t: Sent, l: Int, inout out: List<Read>) {
  let w = t.s.links[l].left;
  let v = t.s.links[l].right;
  var which = false;
  for k in t.rights[w] {
    which = which || t.up[k] == "J" && starts_with(t.sub[k], "w") && lower(t.form(t.s.links[k].right)) == the("which");
  }
  if (!which && lower(t.form(w)) != the("where")) {
    return;
  }
  for m in t.lefts[w] {
    if (t.up[m] != "M" && t.up[m] != "MX") {
      continue;
    }
    // "a case where" and "the point at which" name no place
    if (is_in(t.one(t.s.links[m].left), "no-place")) {
      continue;
    }
    for k in t.finite(v) {
      let xs = t.subjects(t.s.links[k].left);
      let ps = t.preds(t.s.links[k].right, Pred([], ["S"], [], list.contains(t.all_denied(xs), true), false, []), []);
      for p in ps {
        // of "where Jack wanted to live" no one verb is the one
        let last = p.words[len(p.words) - 1];
        if (!list.contains(p.at, v) || len(ps) > 1 || last == the("be") || last == the("do") || is_modal(last)) {
          continue;
        }
        let q = p.and_word(match (which) {
          true => t.prep_words(w),
          false => the("where"),
        }).and_link("CV");
        for x in xs {
          for y in t.subjects(t.s.links[m].left) {
            t.tell(x, q, y, false, inout out);
          }
        }
      }
    }
  }
}

// Every fact the links that all kept linkages of a sentence have state.
def Sent.found(t: Sent) -> List<Read> {
  var out: List<Read> = [];
  let n = len(t.s.words);
  for v in 0 .. n {
    if (v + 1 < n && t.form(v + 1) == "(" && (t.can[v] & PROPER != 0 || v > 1 && t.form(v) == "'s" && t.can[v - 1] & PROPER != 0)) {
      t.life(v, inout out);
    }
    // "Judges Brett Kavanaugh and Janice Rogers Brown": each of the list is one
    let title = match (t.inside(v)) {
      true => "",
      false => t.title(v),
    };
    if (title != "") {
      for y in t.list_of(v) {
        t.say(t.name(y), Pred([the("be")], ["G"], [], false, false, []), Name(title, true), false, inout out);
      }
    }
    let twice = t.named_twice(v);
    if (len(twice) > 0) {
      t.say_same(twice[0], twice[1], inout out);
    }
    // "copper, zinc and other minerals": each of the list is one of the last
    if (t.is_top(v)) {
      let all = t.items(v);
      for y in all {
        // "other vitamins and minerals", "one and then the other building" and "but not other races" say no such thing
        if (t.has_other(y) && y == last_of(all) && (t.is_plural(y) || !t.has_the(y)) && !t.denied(y)) {
          for x in all {
            if (x != y) {
              let p = Pred([the("be")], ["SJ"], [], false, false, []);
              t.say(t.name(x), match (t.is_sort_of(x, y)) {
                true => p,
                false => p.of_these(),
              }, t.name(y), false, inout out);
            }
          }
        }
      }
    }
    // what a verb says of its subject
    var relative = false;
    for l in t.lefts[v] {
      relative = relative || t.up[l] == "RS";
    }
    for l in t.lefts[v] {
      let u = t.up[l];
      let s = t.sub[l];
      let w = t.s.links[l].left;
      var xs: List<Int> = [];
      var ps: List<Pred> = [];
      if (u == "S" || u == "B" && relative) {
        xs = match (u == "B" && t.is_it(w)) {
          true => t.is_said(w),
          false => t.subjects(w),
        };
        if (u == "B") {
          // "education, and the tools that are needed"
          for k in t.lefts[v] {
            if (t.up[k] == "RS") {
              // "Israel and Tyre, which was ruled by Hiram": one of them was, the last
              let who = t.s.links[k].left;
              xs = match (starts_with(s, "s") && len(xs) > 1) {
                true => list.keep(xs, fn(x: Int) => t.head(x) == t.head(xs[len(xs) - 1])),
                false => t.sharing(xs, who),
              };
            }
          }
        }
        ps = t.preds(v, Pred([], [u], [], list.contains(t.all_denied(xs), true), t.is_supposed(v), []), []);
      } else if (u == "M" && starts_with(s, "v") || u == "MX" && (t.is_past(v) || len(s) > 1 && slice(s, 1, 2) == "p" && !t.is_ing(v))) {
        xs = match (u == "M") {
          true => t.sharing(t.subjects(w), v),
          false => t.subjects(w),
        };
        ps = t.participles(v, Pred([], [u], [], t.not_after_mark(v), false, []), []);
      } else if (u == "M" && starts_with(s, "a") && lower(t.form(w)) != the("times")) {
        xs = t.sharing(t.subjects(w), v);
        ps = t.participles(v, Pred([], [u], [], false, false, []), []);
      } else if (u == "M" && starts_with(s, "g") || u == "MX" && t.is_ing(v)) {
        xs = match (u == "M") {
          true => t.sharing(t.subjects(w), v),
          false => t.subjects(w),
        };
        if (len(xs) == 0) {
          xs = t.doers_by(w);
        }
        ps = t.preds(v, Pred([], [u], [], lower(t.form(w)) == the("without") || t.not_after_mark(v), false, []), []);
      } else if (u == "MV" && starts_with(s, "g") && t.is_ing(v) && !t.is_using(v)) {
        // "..., facilitating connections"
        xs = t.doers(match (v > 0 && list.any(t.lefts[v], fn(k: Int) => t.up[k] == "X" && starts_with(t.sub[k], "d"))) {
          true => t.back_up(w),
          false => w,
        });
        ps = t.preds(v, Pred([], [u], [], false, false, []), []);
      }
      for p in ps {
        t.args(xs, p, [], inout out);
      }
      if (u == "B" && !relative) {
        t.taken(l, inout out);
      }
    }
    if (t.can[v] & VERB != 0) {
      t.bidden(v, inout out);
    }
    // "many sports exist, including tennis": the sorts of the plural nearest before
    if (t.is_sorts(v)) {
      for l in t.lefts[v] {
        if (t.up[l] == "MV") {
          let y = t.plural_before(t.s.links[l].left, v);
          if (y >= 0) {
            t.prep(t.subjects(y), v, Pred([], ["MV"], [], false, false, []), [], inout out);
          }
        }
      }
    }
    for l in t.rights[v] {
      let u = t.up[l];
      let s = t.sub[l];
      let w = t.s.links[l].right;
      // "Built in 1889, the tower ...": what a participle opens a clause with is said of its subject
      if (u == "CO" && starts_with(s, "p") && t.is_name(w)) {
        if (t.is_past(v)) {
          for p in t.participles(v, Pred([], [u], [], false, false, []), []) {
            t.args(t.subjects(w), p, [], inout out);
          }
        } else if (t.is_ing(v)) {
          for p in t.preds(v, Pred([], [u], [], false, false, []), []) {
            t.args(t.subjects(w), p, [], inout out);
          }
        }
      }
      // "In 1955, Armstrong transformed the song", "From this data curves were constructed": where, when or how what the subject
      // does is done
      if ((u == "CO" || u == "PF") && t.sets(v)) {
        // "In Finland there are many lakes": what there is, is there
        for k in t.there_is(w) {
          let first = Pred([], [t.up[k]], [], false, false, []);
          for p in t.preds(t.s.links[k].left, first, []) {
            if (len(p.words) == 1) {
              for x in t.subjects(t.s.links[k].right) {
                t.prep([x], v, t.there(x, p).and_link(u), [], inout out);
              }
            }
          }
        }
        for k in match (u == "CO") {
          true => t.rights[w],
          false => t.lefts[w],
        } {
          if (t.up[k] == "S") {
            let xs = t.subjects(t.s.links[k].left);
            let first = Pred([], ["S"], [], list.contains(t.all_denied(xs), true), t.is_supposed(t.s.links[k].right), []);
            for p in t.preds(t.s.links[k].right, first, []) {
              if (p.words[len(p.words) - 1] != the("be") && !list.contains(p.path, "TO") && !list.contains(p.path, "MV")) {
                t.prep(xs, v, p.and_link(u), [], inout out);
              }
            }
          }
        }
      }
      if (u == "CV") {
        t.placed(l, inout out);
      }
      if (u == "SI" && t.is_there(v)) {
        for p in t.preds(v, Pred([], ["SI"], [], false, t.is_supposed(v), []), []) {
          for x in t.subjects(w) {
            t.args([x], t.there(x, p), [], inout out);
          }
        }
      }
      if (u == "SI" && !t.is_there(v) && t.is_turned(v)) {
        let xs = t.subjects(w);
        for p in t.preds(v, Pred([], ["S"], [], t.is_turned_not(v) || list.contains(t.all_denied(xs), true), false, []), []) {
          t.args(xs, p, [], inout out);
        }
      }
      // "its price"
      if (u == "D" && has(t.means, v)) {
        for y in t.items(w) {
          if (t.is_name(y)) {
            t.say(t.name(y), Pred(["'s"], ["YS"], [], false, false, []), t.name(v), false, inout out);
          }
        }
        continue;
      }
      let xs = t.subjects(v);
      if (len(xs) == 0) {
        continue;
      }
      // "an effort to reform customs"
      if (u == "TO" && starts_with(s, "n")) {
        for k in t.rights[w] {
          if (t.up[k] == "I") {
            for p in t.preds(t.s.links[k].right, Pred([the("to")], ["TO"], [], false, false, []), []) {
              t.args(xs, p, [], inout out);
            }
          }
        }
      }
      if (u == "OF" || u == "MG" && !t.is_whole(l) || u == "M" && !starts_with(s, "v") && !starts_with(s, "g") || u == "MX" && !t.is_name(w) && !t.is_top(w) && t.can[w] & (VERB | MONTH) == 0) {
        // Y of X, Y such as X; not what hangs from a participle between them
        if (u != "MG" && t.holder(w) != v && t.is_participle(t.holder(w))) {
          continue;
        }
        // "the number of edges and faces" is of them already: it says nothing of an edge and a face
        if (is_quantity(lower(t.form(v))) && w == v + 1 && lower(t.form(w)) == the("of")) {
          continue;
        }
        let many = match (t.is_sorts(w)) {
          true => t.of_many(v),
          false => v,
        };
        t.prep(t.sharing(match (many != v) {
          true => t.items(many),
          false => xs,
        }, w), w, Pred([], [match (u == "MG") {
          true => "M",
          false => u,
        }], [], false, false, []), [], inout out);
      } else if (u == "MX" && !t.is_sorts(w)) {
        // X, a Y
        for y in t.items(w) {
          if (t.is_name(y) && !t.is_apart(y)) {
            // after a list one thing is another name of the last alone: "sodium and potassium, a metal"
            for x in match (t.is_plural(y)) {
              true => xs,
              false => slice(xs, len(xs) - 1, len(xs)),
            } {
              let alike = (t.can[x] & PROPER == 0) == (t.can[y] & PROPER == 0);
              if (alike && !t.determined(y) && !t.bracketed(w)) {
                continue;
              }
              if (t.can[x] & NOUN != 0 && t.can[y] & NOUN == 0) {
                t.say_same(y, x, inout out);
              } else {
                t.say_same(x, y, inout out);
              }
            }
          }
        }
      } else if (u == "GN" && !t.is_part(v)) {
        // astronauts X and Y: each of the list the name is an item of
        for y in t.list_of(w) {
          t.say(t.name(y), Pred([the("be")], ["GN"], [], false, false, []), t.name(v), false, inout out);
        }
      } else if (u == "YS" || u == "YP") {
        for k in t.rights[w] {
          if (t.up[k] == "D") {
            for y in t.items(t.s.links[k].right) {
              for x in xs {
                t.say(t.name(y), Pred(["'s"], ["YS"], [], false, false, []), t.name(x), false, inout out);
              }
            }
          }
        }
      }
    }
  }
  return out;
}

// What there are sorts of, up from noun `v`: one thing has none ("the world"), so that what lists them after it is said of what
// is of it: "the major religions of the world, including Islam". `v` itself when nothing above it is a plural.
def Sent.of_many(t: Sent, v: Int) -> Int {
  var way: List<Int> = [v];
  var k = 0;
  while (k < len(way)) {
    if (t.is_plural(way[k])) {
      return way[k];
    }
    if (t.determined(way[k])) {
      for j in t.lefts[way[k]] {
        for m in t.lefts[t.s.links[j].left] {
          let up = t.s.links[m].left;
          if (t.up[j] == "J" && (t.up[m] == "M" || t.up[m] == "OF") && !list.contains(way, up)) {
            way.append(up);
          }
        }
      }
    }
    k += 1;
  }
  return v;
}

// The plural noun nearest before word `end` that verb `v` has as its subject or its object, -1 for none.
def Sent.plural_before(t: Sent, v: Int, end: Int) -> Int {
  var near = -1;
  for l in t.rights[v] {
    let y = t.s.links[l].right;
    if (t.up[l] == "O" && y < end && t.is_plural(y)) {
      near = max(near, y);
    }
  }
  for l in t.finite(v) {
    let y = t.s.links[l].left;
    if (near < 0 && t.is_plural(y)) {
      near = y;
    }
  }
  return near;
}

// Whether a word is a participle that hangs from a noun: "created" in "a program created by them".
def Sent.is_participle(t: Sent, i: Int) -> Bool {
  for l in t.lefts[i] {
    if (t.up[l] == "M" && (starts_with(t.sub[l], "v") || starts_with(t.sub[l], "g"))) {
      return true;
    }
  }
  return false;
}

// The nearest word before a preposition that it hangs from, or -1.
def Sent.holder(t: Sent, w: Int) -> Int {
  var near = -1;
  for l in t.lefts[w] {
    let u = t.up[l];
    if (u == "M" || u == "MX" || u == "MV" || u == "OF" || u == "P") {
      near = max(near, t.s.links[l].left);
    }
  }
  return near;
}

// Whether a word is what a bracket holds: "goiter (thyroid enlargement)".
def Sent.bracketed(t: Sent, i: Int) -> Bool {
  return t.opener(i) >= 0;
}

// The bracket that opens before what a word heads, -1 for none.
def Sent.opener(t: Sent, i: Int) -> Int {
  for l in t.lefts[i] {
    if (t.form(t.s.links[l].left) == "(") {
      return t.s.links[l].left;
    }
  }
  return -1;
}

// Whether a noun opens a relative clause without "that": "the book Mary wrote".
def Sent.opens(t: Sent, i: Int) -> Bool {
  for l in t.rights[i] {
    if (t.up[l] == "R") {
      return true;
    }
  }
  return false;
}

// The word of a list that stands last in the sentence.
def last_of(xs: List<Int>) -> Int {
  var last = -1;
  for x in xs {
    if (x > last) {
      last = x;
    }
  }
  return last;
}

// Whether a name is told apart from others ("and other minerals").
def Sent.has_other(t: Sent, i: Int) -> Bool {
  if (!t.is_name(i)) {
    return false;
  }
  for l in t.lefts[i] {
    if (lower(t.form(t.s.links[l].left)) == the("other")) {
      return true;
    }
  }
  return false;
}

// The links to what there is, from the verb "there" opens or the verb that comes before its subject, for a word that opens the
// clause: "there are many lakes", "stands a table".
def Sent.there_is(t: Sent, w: Int) -> List<Int> {
  var verbs: List<Int> = [w];
  for l in t.rights[w] {
    if (t.up[l] == "SF" && lower(t.form(w)) == the("there")) {
      verbs.append(t.s.links[l].right);
    }
  }
  var out: List<Int> = [];
  for v in verbs {
    for l in t.rights[v] {
      let y = t.s.links[l].right;
      if (t.up[l] == "SI" && v == w && (t.determined(y) || t.is_plural(y)) || t.up[l] == "O" && v != w) {
        out.append(l);
      }
    }
  }
  return out;
}

// Whether a verb's subject place is filled by "there".
def Sent.is_there(t: Sent, v: Int) -> Bool {
  for l in t.lefts[v] {
    if (t.up[l] == "SF") {
      return true;
    }
  }
  return false;
}
)synaptic";

const char kReadingFacts2[] = R"synaptic(
// The life in brackets after a name, "Edward Doheny (August 10, 1856 - September 8, 1935)": the days the one named was born
// and died. `k` is the word before the bracket.
def Sent.life(t: Sent, k: Int, inout out: List<Read>) {
  let n = len(t.s.words);
  if (k + 3 < n && t.form(k + 3) == ")") {
    let years = split(replace(t.form(k + 2), "–", "-"), "-");
    if (len(years) == 2 && is_year(years[0]) && is_year(years[1])) {
      t.lived(k, Day(i32(whole_of(years[0])), u8(0), u8(0)), Day(i32(whole_of(years[1])), u8(0), u8(0)), inout out);
    }
    return;
  }
  // "Aristotle (384-322 BC)"
  if (k + 4 < n && t.form(k + 4) == ")" && is_in(t.form(k + 3), "before-christ")) {
    let years = split(replace(t.form(k + 2), "–", "-"), "-");
    if (len(years) == 2 && whole_of(years[0]) > 0 && whole_of(years[1]) > 0) {
      t.lived(k, Day(i32(0 - whole_of(years[0])), u8(0), u8(0)), Day(i32(0 - whole_of(years[1])), u8(0), u8(0)), inout out);
    }
    return;
  }
  let b = t.date_at(k + 2);
  var end = b.next;
  var died: End = Nothing;
  if (end < n && (t.form(end) == "-" || t.form(end) == "--" || is_long_dash(t.form(end)) || lower(t.form(end)) == the("to"))) {
    let d = t.date_at(end + 1);
    died = d.e;
    end = d.next;
  }
  // one date alone is a life only when it says so ("b. 1856"): "Schröder (1992)" names a year of something else
  let marked = k + 2 < n && is_in(lower(t.form(k + 2)), "born");
  if (end >= n || t.form(end) != ")" || end == b.next && !marked) {
    return;
  }
  t.lived(k, b.e, died, inout out);
}

def is_year(w: String) -> Bool {
  return (len(w) == 3 || len(w) == 4) && whole_of(w) >= 100;
}

def Sent.lived(t: Sent, k: Int, born: End, died: End, inout out: List<Read>) {
  // the life of the one a possessive names: "Roy Lichtenstein's (1923-1997) paintings"
  let who = match (lower(t.form(k)) == "'s" && k > 1) {
    true => k - 1,
    false => k,
  };
  t.say(t.name(who), Pred([the("be"), the("born")], ["MX"], [], false, false, []), born, false, inout out);
  t.say(t.name(who), Pred([the("die")], ["MX"], [], false, false, []), died, false, inout out);
}

// A date read, and the word after it.
struct DateAt {
  e: End,
  next: Int,
}

// The date that begins at word k0 ("August 10, 1856", "10 August 1856", "1856", "c. 1630"), and the word after it; Nothing
// when none begins there.
def Sent.date_at(t: Sent, k0: Int) -> DateAt {
  let n = len(t.s.words);
  var k = k0;
  if (k < n && is_in(lower(t.form(k)), "before-a-year")) {
    k += 1;
  }
  var month = 0;
  var day = 0;
  if (k < n && month_number(t.form(k)) > 0) {
    month = month_number(t.form(k));
    k += 1;
    if (k < n && whole_of(t.form(k)) >= 1 && whole_of(t.form(k)) <= 31) {
      day = whole_of(t.form(k));
      k += 1;
      if (k < n && t.form(k) == ",") {
        k += 1;
      }
    }
  } else if (k + 1 < n && whole_of(t.form(k)) >= 1 && whole_of(t.form(k)) <= 31 && month_number(t.form(k + 1)) > 0) {
    day = whole_of(t.form(k));
    month = month_number(t.form(k + 1));
    k += 2;
  }
  if (k < n && len(t.form(k)) >= 3 && whole_of(t.form(k)) >= 100) {
    return DateAt(Day(i32(whole_of(t.form(k))), u8(month), u8(day)), k + 1);
  }
  return DateAt(Nothing, k0);
}

// Whether each of the words is denied: "no dog".
def Sent.all_denied(t: Sent, xs: List<Int>) -> List<Bool> {
  var out: List<Bool> = [];
  for x in xs {
    out.append(t.denied(x));
  }
  return out;
}

// The proper names of the list a word is an item of, or the word.
def Sent.list_of(t: Sent, i: Int) -> List<Int> {
  var top = i;
  var going = true;
  while (going) {
    going = false;
    for l in t.rights[top] {
      if (t.up[l] == "SJ" && starts_with(t.sub[l], "l") && t.s.links[l].right > top) {
        top = t.s.links[l].right;
        going = true;
        break;
      }
    }
  }
  var out: List<Int> = [];
  for k in t.items(top) {
    if (t.can[k] & PROPER != 0) {
      out.append(k);
    }
  }
  return match (len(out) == 0) {
    true => [i],
    false => out,
  };
}

// A text without the marks that count the items of its lists, "(1) a CPU, (2) ROM, and (b) a clock": spaces in their place, so
// that every word stays where it is.
def uncounted(s: String) -> String {
  var b = bytes(s);
  let n = len(b);
  for i in 0 .. n {
    if (b[i] != 40 || i > 0 && b[i - 1] != 32) {
      continue;
    }
    var k = i + 1;
    var digits = true;
    var roman = true;
    while (k < n && k < i + 6 && b[k] != 41) {
      digits = digits && b[k] >= 48 && b[k] <= 57;
      roman = roman && (b[k] == 105 || b[k] == 118 || b[k] == 120);
      k += 1;
    }
    let long = k - i - 1;
    if (k + 1 >= n || b[k] != 41 || b[k + 1] != 32 || long == 0) {
      continue;
    }
    if (digits && long <= 2 || roman && long <= 4 || long == 1 && b[i + 1] >= 97 && b[i + 1] <= 122) {
      for j in i .. k + 1 {
        b[j] = u8(32);
      }
    }
  }
  return text(b);
}

// A name and its short form given in brackets: "the Climate Action Fund (CAF)", "TEALS (Technology Education and Literacy
// in Schools)". `mark` stands in the sentence for a proper name that is written out, so that it is linked as the one name it
// is; the facts give the name back. `at` is where the name begins.
struct Short {
  full: String,
  short: String,
  proper: Bool,
  mark: String,
  at: Int,
}

// A word of a text: where it begins and where it ends.
struct Span {
  from: Int,
  to: Int,
}

def is_small(w: String) -> Bool {
  return is_in(w, "small-in-names");
}

// Whether words from .. to, in lower case, are spelled by the letters from k on: each gives its first letter, or its first two
// or three ("SOlar"); a small word may give none, and so may one of two that "and" joins ("Control and Prevention").
def spelled(words: List<String>, letters: Bytes, i: Int, k: Int) -> Bool {
  if (i == len(words)) {
    return k == len(letters);
  }
  let w = bytes(words[i]);
  var m = 0;
  while (m < 3 && m < len(w) && k + m < len(letters) && w[m] == letters[k + m]) {
    m += 1;
    if (spelled(words, letters, i + 1, k + m)) {
      return true;
    }
  }
  let joined = i > 0 && words[i - 1] == the("and") || i + 1 < len(words) && words[i + 1] == the("and");
  return i > 0 && (is_small(words[i]) || joined) && spelled(words, letters, i + 1, k);
}

// The letters a short form spells with, in lower case, or none when it is no short form: two to ten letters, two of them
// capitals; the "s" of a plural is not one of them.
def letters_of(w: Bytes) -> Bytes {
  var out: Bytes = [];
  var capitals = 0;
  for i in 0 .. len(w) {
    let c = w[i];
    if (c >= 65 && c <= 90) {
      capitals += 1;
      out.append(c + 32);
    } else if (c >= 97 && c <= 122) {
      if (i + 1 < len(w) || c != 115 || capitals < i) {
        out.append(c);
      }
    } else if (c != 45 && c != 38 && c != 46) {
      return [];
    }
  }
  return match (capitals >= 2 && len(out) >= 2 && len(out) <= 10) {
    true => out,
    false => [],
  };
}

// A short form of one thing: "NGO" of "NGOs".
def one_of(short: String) -> String {
  let b = bytes(short);
  let n = len(b);
  return match (n > 2 && b[n - 1] == 115 && b[n - 2] >= 65 && b[n - 2] <= 90) {
    true => text(slice(b, 0, n - 1)),
    false => short,
  };
}

// Whether a name is another's short form, by its letters: "CAF" of "Climate Action Fund".
def is_short_for(short: String, full: String) -> Bool {
  let letters = letters_of(bytes(short));
  if (len(letters) == 0) {
    return false;
  }
  let b = bytes(full);
  let words = lower_words(b, spans(b, 0, len(b)));
  return len(words) > 1 && spelled(words, letters, 0, 0);
}

// What a text says a short form stands for.
struct Stands {
  short: String,
  full: End,
}

// What a fact says a short form stands for: "Climate Action Fund be CAF", "OSA be obstructive sleep apnea" (Short).
def Read.stands(r: Read) -> Option<Stands> {
  if (r.kind.words != the("be") || r.kind.path != "MX" || r.neg || r.hedged) {
    return None;
  }
  match (r.s) {
    Name(s, _) => {
      match (r.o) {
        Name(o, _) => {
          if (is_short_for(o, s)) {
            return Some(Stands(one_of(o), r.s));
          }
          if (is_short_for(s, o)) {
            return Some(Stands(one_of(s), r.o));
          }
        }
        _ => {
        }
      }
    }
    _ => {
    }
  }
  return None;
}

def is_wordy(c: U8) -> Bool {
  return is_letter(c) || c >= 48 && c <= 57 || c == 39 || c >= 128;
}

// The words between two places of a text; what is between two words is a space, a hyphen, a comma or a quote.
def spans(b: Bytes, from: Int, to: Int) -> List<Span> {
  var out: List<Span> = [];
  var i = from;
  while (i < to) {
    if (!is_wordy(b[i])) {
      i += 1;
      continue;
    }
    let k = i;
    while (i < to && is_wordy(b[i])) {
      i += 1;
    }
    out.append(Span(k, i));
  }
  return out;
}

def lower_words(b: Bytes, ws: List<Span>) -> List<String> {
  var out: List<String> = [];
  for w in ws {
    out.append(lower(text(slice(b, w.from, w.to))));
  }
  return out;
}

// The name words give: as written when all but the small ones begin with a capital, else a noun by its base form.
def written_name(b: Bytes, ws: List<Span>) -> End {
  var proper = true;
  let small = lower_words(b, ws);
  for i in 0 .. len(ws) {
    let c = b[ws[i].from];
    proper = proper && (is_small(small[i]) || c >= 65 && c <= 90);
  }
  let all = text(slice(b, ws[0].from, ws[len(ws) - 1].to));
  if (proper) {
    return Name(all, false);
  }
  let head = text(slice(b, ws[0].from, ws[len(ws) - 1].from));
  return Name(lower(head) + singular(small[len(small) - 1]), true);
}

// The short forms a text gives in brackets, and the text to link: no bracket, and a mark for each proper name written out.
// Every other word stays where it is.
struct Shortened {
  text: String,
  names: List<Short>,
}

def shortened(s: String) -> Shortened {
  var b = bytes(s);
  let n = len(b);
  var names: List<Short> = [];
  var last = 0;
  for i in 1 .. n {
    if (b[i] != 40) {
      continue;
    }
    var end = i + 1;
    while (end < n && end < i + 120 && b[end] != 41 && b[end] != 40 && b[end] != 10) {
      end += 1;
    }
    if (end >= n || b[end] != 41) {
      continue;
    }
    // what is before the bracket, back to the last mark that no name goes over
    var from = i;
    while (from > last && from > i - 160 && !list.contains([10, 33, 34, 40, 41, 58, 59, 63, 91, 93], int(b[from - 1])) && !(b[from - 1] == 46 && from < i && b[from] == 32)) {
      from -= 1;
    }
    let before = spans(b, from, i);
    if (len(before) == 0) {
      continue;
    }
    let inside = spans(b, i + 1, end);
    let letters = letters_of(slice(b, i + 1, end));
    if (len(letters) > 0) {
      // the words that spell it: as few as do
      let small = lower_words(b, before);
      var k = len(before) - 1;
      while (k > 0) {
        k -= 1;
        if (!is_small(small[k]) && spelled(slice(small, k, len(small)), letters, 0, 0)) {
          match (written_name(b, slice(before, k, len(before)))) {
            Name(full, kind) => {
              let short = one_of(text(slice(b, i + 1, end)));
              var mark = "";
              if (!kind) {
                mark = "Zq" + text([u8(97 + len(names) / 26 % 26), u8(97 + len(names) % 26)]);
                for j in before[k].from .. i {
                  b[j] = 32;
                }
                let m = bytes(mark);
                for j in 0 .. len(m) {
                  b[before[k].from + j] = m[j];
                }
              }
              names.append(Short(full, short, !kind, mark, before[k].from));
            }
            _ => {
            }
          }
          for j in i .. end + 1 {
            b[j] = 32;
          }
          break;
        }
      }
    } else if (len(inside) > 1) {
      let w = before[len(before) - 1];
      let mine = letters_of(slice(b, w.from, w.to));
      if (len(mine) > 0 && b[i - 1] == 32 && w.to == i - 1 && spelled(lower_words(b, inside), mine, 0, 0)) {
        match (written_name(b, inside)) {
          Name(full, kind) => {
            names.append(Short(full, one_of(text(slice(b, w.from, w.to))), !kind, "", w.from));
          }
          _ => {
          }
        }
        for j in i .. end + 1 {
          b[j] = 32;
        }
      }
    }
    last = end;
  }
  return Shortened(text(b), names);
}

// A name with the marks in it given back.
def one_named(e: End, names: List<Short>) -> End {
  match (e) {
    Name(n, kind) => {
      var out = n;
      for s in names {
        if (s.mark != "" && find_text(out, s.mark) != None) {
          out = replace(out, s.mark, s.full);
        }
      }
      return Name(out, kind);
    }
    _ => {
      return e;
    }
  }
}

// A text as its levels: `text` the sentences without what brackets hold and without quotation marks, which join nothing, and then,
// from `below` on, what the brackets hold, each on a line of its own; every word stands where it is, and `below` farther on in the
// second. `held`: where each bracket opens.
struct Levels {
  text: String,
  below: Int,
  held: List<Int>,
}

// The bytes of a quotation mark that begins at `i`: 1 for a double one, 3 for a curly one; 0 for any other character. A single one
// is a mark only where it opens or closes: "dog's" and "dogs'" keep theirs.
def quote_at(b: Bytes, i: Int) -> Int {
  let n = len(b);
  if (b[i] == 34) {
    return 1;
  }
  // "People 's Lobby", as some texts are written
  let after = match (b[i] == 39) {
    true => i + 1,
    false => i + 3,
  };
  if (after < n && b[after] == 115 && (after + 1 == n || !is_wordy(b[after + 1]))) {
    return 0;
  }
  if (b[i] == 194 && i + 1 < n && (b[i + 1] == 171 || b[i + 1] == 187)) {
    return 2;
  }
  if (b[i] == 226 && i + 2 < n && b[i + 1] == 128) {
    if (b[i + 2] == 156 || b[i + 2] == 157) {
      return 3;
    }
    let opens = i == 0 || !is_wordy(b[i - 1]);
    if (b[i + 2] == 152 && opens) {
      return 3;
    }
    if (b[i + 2] == 153 && (opens || i + 3 < n && list.contains([44, 46, 58, 59, 33, 63], int(b[i + 3])))) {
      return 3;
    }
  }
  if (b[i] == 39 && (i == 0 || b[i - 1] == 32 || i > 0 && list.contains([44, 46, 33, 63], int(b[i - 1])))) {
    return 1;
  }
  return 0;
}

// The bytes of a mark that begins an item of a list at `i`, 0 for none: a dot or a diamond, and a dash after the end of what is
// before it, with a space on both sides.
def bullet_at(b: Bytes, i: Int) -> Int {
  let n = len(b);
  if (i + 1 < n && b[i] == 194 && b[i + 1] == 183 && (i == 0 || b[i - 1] == 32)) {
    return 2;
  }
  if (i + 2 < n && b[i] == 226 && (b[i + 1] == 128 && b[i + 2] == 162 || b[i + 1] == 151 && b[i + 2] == 143 || b[i + 1] == 150 && b[i + 2] == 170 || b[i + 1] == 153 && b[i + 2] == 166)) {
    return 3;
  }
  if (b[i] != 45 || i + 1 >= n || b[i + 1] != 32) {
    return 0;
  }
  var k = i - 1;
  if (k >= 0 && b[k] != 32) {
    return 0;
  }
  while (k >= 0 && (b[k] == 32 || b[k] == 34 || b[k] == 41)) {
    k -= 1;
  }
  return match (k < 0 || list.contains([10, 33, 46, 58, 59, 63], int(b[k]))) {
    true => 1,
    false => 0,
  };
}

// The bytes of a dash that sets words apart, at `i`, 0 for none: a long one, and a short one or two with a space on both sides.
def dash_at(b: Bytes, i: Int) -> Int {
  let n = len(b);
  if (i + 2 < n && b[i] == 226 && b[i + 1] == 128 && b[i + 2] == 148) {
    return 3;
  }
  if (i == 0 || b[i - 1] != 32) {
    return 0;
  }
  if (i + 3 < n && b[i] == 226 && b[i + 1] == 128 && b[i + 2] == 147 && b[i + 3] == 32) {
    return 3;
  }
  if (i + 2 < n && b[i] == 45 && b[i + 1] == 45 && b[i + 2] == 32) {
    return 2;
  }
  return match (i + 1 < n && b[i] == 45 && b[i + 1] == 32) {
    true => 1,
    false => 0,
  };
}

// Where the dash is that closes what the one at `at` opens: the next of its own kind in the same sentence; -1 for none.
def other_dash(b: Bytes, at: Int) -> Int {
  let n = len(b);
  let long = dash_at(b, at);
  var i = at + long;
  while (i < n && b[i] != 10 && !(list.contains([33, 46, 58, 59, 63], int(b[i])) && (i + 1 == n || b[i + 1] == 32))) {
    if (dash_at(b, i) == long && b[i + long - 1] == b[at + long - 1]) {
      return i;
    }
    i += 1;
  }
  return -1;
}

// Whether what a bracket holds is read by itself: it has words, and is no date and nothing that hangs from the word before it as it
// is written, "(such as bread)", "(which was closed)".
def stands_alone(words: List<String>) -> Bool {
  if (len(words) == 0) {
    return false;
  }
  for w in words {
    if (month_number(w) > 0) {
      return false;
    }
  }
  if (whole_of(words[0]) >= 0) {
    return false;
  }
  for w in words {
    var letters = 0;
    for c in bytes(w) {
      if (is_letter(c)) {
        letters += 1;
      }
    }
    if (letters > 2) {
      return true;
    }
  }
  return false;
}

// Whether what a bracket holds hangs from what is before it: "(in 1923)", "(such as bread)", "(for example, bread)", but not where "for
// example" begins a sentence of its own, "(for example, bread is cheap)".
def hangs(words: List<String>) -> Bool {
  let w = words[0];
  if (len(words) > 1 && is_in(w + " " + words[1], "for-example")) {
    return !list.any(words, fn(x: String) => is_modal(x) || verb_base(x) == the("be") || verb_base(x) == the("have"));
  }
  if (len(words) > 2 && is_in(w + " " + words[1], "that-is")) {
    return true;
  }
  return is_in(w, "hangs");
}

// The levels of a text: what brackets hold that hangs from the word before them stays where it is, without the brackets.
def levels(s: String) -> Levels {
  var b = bytes(s);
  let n = len(b);
  var held: List<Int> = [];
  var ends: List<Int> = [];
  // where the last dash without another to close it stands
  var alone = -1;
  var i = 0;
  while (i < n) {
    let q = quote_at(b, i);
    if (q > 0) {
      for j in i .. i + q {
        b[j] = 32;
      }
      i += q;
      continue;
    }
    // an item of a list begins a line of its own: "Check the blade. - Place it here."
    let mark = bullet_at(b, i);
    if (mark > 0) {
      for j in i .. i + mark {
        b[j] = 32;
      }
      b[i] = 10;
      i += mark;
      continue;
    }
    // "Mayim Hayyim—living waters—is a name": what stands between two dashes is a level below, as in brackets
    let dash = dash_at(b, i);
    if (dash > 0 && i > 0) {
      let end = other_dash(b, i);
      // three and more dashes in one sentence list things
      let more = end > 0 && other_dash(b, end) > 0;
      if (more || end < 0) {
        alone = i;
      }
      if (end > 0 && !more && (alone < 0 || other_dash(b, alone) != i)) {
        let words = lower_words(b, spans(b, i + dash, end));
        if (len(words) > 1 && hangs(words)) {
          for j in 0 .. dash {
            b[i + j] = 32;
            b[end + j] = 32;
          }
        } else if (stands_alone(words)) {
          held.append(i);
          ends.append(end + dash - 1);
          for j in 0 .. dash {
            b[i + j] = 32;
            b[end + j] = 32;
          }
          i = end;
        }
      }
      i += dash;
      continue;
    }
    if (b[i] == 40 && i > 0 && b[i - 1] == 32) {
      var end = i + 1;
      while (end < n && b[end] != 41 && b[end] != 40 && b[end] != 10) {
        end += 1;
      }
      if (end < n && b[end] == 41) {
        let words = lower_words(b, spans(b, i + 1, end));
        if (len(words) > 1 && hangs(words)) {
          // "foods (for example, bread)" is read as with a comma before it
          if (is_in(words[0] + " " + words[1], "for-example") && i > 0 && b[i - 1] == 32) {
            b[i - 1] = 44;
          }
          b[i] = 32;
          b[end] = 32;
        } else if (stands_alone(words)) {
          held.append(i);
          ends.append(end);
          i = end;
        }
      }
    }
    i += 1;
  }
  if (len(held) == 0) {
    return Levels(text(b), n + 1, held);
  }
  var low: Bytes = [];
  for j in 0 .. n {
    low.append(match (b[j] == 10) {
      true => u8(10),
      false => u8(32),
    });
  }
  for k in 0 .. len(held) {
    for j in held[k] + 1 .. ends[k] {
      low[j] = match (quote_at(b, j) == 1) {
        true => u8(32),
        false => b[j],
      };
    }
    low[held[k]] = 10;
    low[ends[k]] = 10;
    for j in held[k] .. ends[k] + 1 {
      b[j] = 32;
    }
  }
  return Levels(text(b) + "\n" + text(low), n + 1, held);
}

// The names a level below is, when it is no sentence but a name or a list of names: "(thyroid enlargement)".
def names_of(read: Linkage) -> List<End> {
  var out: List<End> = [];
  if (!read.linked || len(read.phrases) != 1 || len(read.phrases[0].readings) == 0) {
    return out;
  }
  // "(Smith 1992)", "(Romans 4:11)": where to look it up
  for w in read.words {
    if (whole_of(slice(w.form, 0, min(1, len(w.form)))) >= 0) {
      return out;
    }
  }
  let t = one_reading(read, read.phrases[0].readings[0], map());
  for l in t.rights[0] {
    if (t.up[l] == "W" && starts_with(t.sub[l], "a")) {
      for y in t.items(t.s.links[l].right) {
        if (t.is_name(y) && !t.is_apart(y)) {
          out.append(t.name(y));
        }
      }
    }
  }
  return out;
}

// The name that ends right before place `at` of a text, in every reading of its sentence; Nothing when none does.
def name_before(read: Linkage, at: Int) -> End {
  var k = -1;
  for i in 0 .. len(read.words) {
    if (read.words[i].end <= at && read.words[i].end > read.words[i].start) {
      k = i;
    }
  }
  if (k < 0 || read.words[k].end + 1 < at) {
    return Nothing;
  }
  var out: End = Nothing;
  var first = true;
  for p in read.phrases {
    for r in p.readings {
      let t = one_reading(read, r, map());
      if (len(t.lefts[k]) + len(t.rights[k]) == 0) {
        continue;
      }
      let e = match (t.is_name(k)) {
        true => t.name(k),
        false => Nothing,
      };
      if (!first && e != out) {
        return Nothing;
      }
      out = e;
      first = false;
    }
  }
  return out;
}

// Whether a name is of a kind of thing, not of one individual.
def is_kind(e: End) -> Bool {
  match (e) {
    Name(_, kind) => {
      return kind;
    }
    _ => {
      return false;
    }
  }
}

// The facts of a text, its sentences shared out among the threads that are free. The same text gives the same facts, on any
// thread.
def read_facts(reader: LinkReader, text: String) -> List<Read> {
  var out: List<Read> = [];
  let to_link = shortened(uncounted(text));
  let names = to_link.names;
  let two = levels(to_link.text);
  let all = read_links(reader, two.text);
  var sentences: List<Linkage> = [];
  var lower_ones: List<Linkage> = [];
  for s in all {
    if (s.start < two.below) {
      sentences.append(s);
    } else {
      lower_ones.append(s);
    }
  }
  let facts = found_all(sentences, bytes(two.text), names);
  // what brackets hold: what it says by itself, and, a name, what the name before it is; both come in the text's order
  var h = 0;
  var i = 0;
  for x in lower_ones {
    let from = x.start - two.below;
    for f in found_each(x, map()) {
      out.append(Read(one_named(f.s, names), f.kind, one_named(f.o, names), f.neg, f.hedged, u32(from)));
    }
    while (h + 1 < len(two.held) && two.held[h + 1] < from) {
      h += 1;
    }
    let open = two.held[h];
    if (from - open > 5) {
      continue;
    }
    while (i + 1 < len(sentences) && sentences[i + 1].start < open) {
      i += 1;
    }
    if (i >= len(sentences) || sentences[i].start >= open || open > sentences[i].end + 1) {
      continue;
    }
    let a = one_named(name_before(sentences[i], open), names);
    for e in names_of(x) {
      let b = one_named(e, names);
      if (a != Nothing && a != b) {
        // a thing's sorts, its other name or a word on it, not what it is: "the area (grass, flowers)"
        let be = Kind(match (is_kind(a)) {
          true => "D MX",
          false => "MX",
        }, the("be"));
        let at = u32(sentences[i].start);
        if (is_kind(a) && !is_kind(b)) {
          out.append(Read(b, be, a, false, false, at));
        } else {
          out.append(Read(a, be, b, false, false, at));
        }
      }
    }
  }
  var next = 0;
  for i in 0 .. len(facts) {
    for f in facts[i] {
      if (len(names) == 0) {
        out.append(f);
      } else {
        var g = f;
        g.s = one_named(f.s, names);
        g.o = one_named(f.o, names);
        out.append(g);
      }
    }
    // the short forms the sentence gives
    while (next < len(names) && (i + 1 == len(facts) || names[next].at < sentences[i + 1].start)) {
      let x = names[next];
      let at = u32(sentences[i].start);
      let be = Kind("MX", the("be"));
      if (x.proper) {
        out.append(Read(Name(x.full, false), be, Name(x.short, false), false, false, at));
      } else {
        out.append(Read(Name(x.short, false), be, Name(x.full, true), false, false, at));
      }
      next += 1;
    }
  }
  return out;
}

def read_facts_packed(reader: LinkReader, text: String) -> Bytes {
  return pack(read_facts(reader, text));
}

// A sentence with the links of one reading of one of its phrases alone.
def one_reading(read: Linkage, links: List<Link>, means: Map<Int, Who>) -> Sent {
  var one = read;
  one.links = links;
  return Sent.of(one, means);
}

// The words before a phrase that it hangs from in two ways, and what it holds: "with", between "ate" and "cake", with "fork".
struct Hangs {
  verb: Int,
  noun: Int,
  objects: List<Int>,
}

// Whether link `l` holds a phrase to the noun before it; a participle or an adjective hangs from a noun by the same type of link.
def Sent.of_noun(t: Sent, l: Int) -> Bool {
  return t.up[l] == "M" && !starts_with(t.sub[l], "v") && !starts_with(t.sub[l], "g") && !starts_with(t.sub[l], "a");
}

def Sent.hangs(t: Sent, w: Int) -> Hangs {
  var out = Hangs(-1, -1, []);
  for l in t.lefts[w] {
    let x = t.s.links[l].left;
    if (t.up[l] == "MV") {
      out.verb = max(out.verb, x);
    } else if (t.of_noun(l)) {
      out.noun = max(out.noun, x);
    }
  }
  if (out.verb < 0 || out.noun < 0) {
    return out;
  }
  for l in t.rights[w] {
    if (t.up[l] == "J") {
      out.objects.append(t.s.links[l].right);
    }
  }
  return out;
}

// What `i` says beside a phrase, or each item of the list it joins.
def Sent.beside(t: Sent, i: Int, deep: Int, inout out: List<Beside>) {
  var joins = false;
  if (deep < 4) {
    for l in t.lefts[i] {
      if ((t.up[l] == "SJ" || t.up[l] == "VJ") && starts_with(t.sub[l], "l")) {
        joins = true;
        t.beside(t.s.links[l].left, deep + 1, inout out);
      }
    }
    for l in t.rights[i] {
      if ((t.up[l] == "SJ" || t.up[l] == "VJ") && starts_with(t.sub[l], "r")) {
        joins = true;
        t.beside(t.s.links[l].right, deep + 1, inout out);
      }
    }
  }
  if (joins) {
    return;
  }
  // "between 1802 and 1805"
  for x in t.ends(i) {
    t.beside(x, deep + 1, inout out);
    return;
  }
  let w = lower(t.form(t.head(i)));
  let n = whole_of(w);
  let verb = match (t.can[i] & (VERB | PAST | ING) != 0) {
    true => t.verb(i),
    false => "",
  };
  out.append(Beside(t.one(t.head(i)), verb, len(w) == 4 && n >= 1000 && n < 2100, t.can[i] & MONTH != 0));
}

// The phrases of a sentence that hang from a verb and from the noun after it in every one of its readings (`ways`), each left with
// the one it belongs to where the words tell (std:reading.phrases). "Is the capital of France" says it of both: "be" keeps both.
def settle(inout ways: List<Sent>) {
  if (len(ways) == 0) {
    return;
  }
  for w in 0 .. len(ways[0].lefts) {
    if (!list.all(ways, fn(t: Sent) => len(t.hangs(w).objects) > 0)) {
      continue;
    }
    let t = ways[0];
    let h = t.hangs(w);
    if (t.verb(h.verb) == the("be")) {
      continue;
    }
    var verbs: List<Beside> = [];
    var nouns: List<Beside> = [];
    var objects: List<Beside> = [];
    t.beside(h.verb, 0, inout verbs);
    t.beside(h.noun, 0, inout nouns);
    for o in h.objects {
      t.beside(o, 0, inout objects);
    }
    let side = side(lower(t.form(w)), verbs, nouns, objects);
    if (side == Either) {
      continue;
    }
    for i in 0 .. len(ways) {
      ways[i].unlink(w, side == OfNoun);
    }
  }
}

// The phrase of `w` taken from its verb, or from its noun.
def Sent.unlink(inout t: Sent, w: Int, from_verb: Bool) {
  var kept: List<Int> = [];
  for l in t.lefts[w] {
    if (match (from_verb) {
      true => t.up[l] == "MV",
      false => t.of_noun(l),
    }) {
      let x = t.s.links[l].left;
      t.rights[x] = list.keep(t.rights[x], fn(k: Int) => k != l);
    } else {
      kept.append(l);
    }
  }
  t.lefts[w] = kept;
}

// Whether two facts say something of the same two names, or both deny it.
def Read.is_beside(f: Read, g: Read) -> Bool {
  return g.s == f.s && g.o == f.o && g.neg == f.neg;
}

// A fact as other readings of its words bear it out, by what they say of the same two names (not nothing): where each says it of
// only some of a kind, so does the fact, for that is what all of them say ("and four states had rates", where "four" may also hang
// elsewhere).
def Read.borne_out(f: Read, by: List<Read>) -> Read {
  var out = f;
  if (!f.kind.of_few() && list.all(by, fn(g: Read) => g.kind.of_few())) {
    out.kind.path = "D " + out.kind.path;
  }
  if (!f.kind.to_few() && list.all(by, fn(g: Read) => g.kind.to_few())) {
    out.kind.path += " D";
  }
  return out;
}

// What a sentence names and its pronouns, as every reading of its phrases has them.
def tells_each(read: Linkage, names: List<Short>) -> Mentions {
  var out = Mentions([], [], true);
  for p in read.phrases {
    var kept = Mentions([], [], true);
    for i in 0 .. len(p.readings) {
      let one = one_reading(read, p.readings[i], map()).tells(names);
      if (i == 0) {
        kept = one;
        continue;
      }
      kept.named = list.keep(kept.named, fn(n: Mention) => list.contains(one.named, n));
      kept.pronouns = list.keep(kept.pronouns, fn(n: Pronoun) => list.contains(one.pronouns, n));
    }
    for n in kept.named {
      if (!list.contains(out.named, n)) {
        out.named.append(n);
      }
    }
    for n in kept.pronouns {
      if (!list.any(out.pronouns, fn(m: Pronoun) => m.at == n.at)) {
        out.pronouns.append(n);
      }
    }
  }
  return out;
}

// Whether a sentence has a pronoun that may stand for a name.
def has_pronoun(read: Linkage) -> Bool {
  return list.any(read.words, fn(w: LinkedWord) => pronoun_of(lower(w.form)) != 0);
}

// Where the last word of a sentence ends. A line that ends in the middle of one ends no paragraph.
def ends_at(read: Linkage) -> Int {
  var end = read.start;
  for w in read.words {
    end = max(end, w.end);
  }
  return end;
}

// What the pronouns of the sentences of a text (`b`: its bytes) stand for: first what each sentence names, where a pronoun may stand
// for it, on every thread that is free; then, in their order, what each pronoun stands for.
def means_of(sentences: List<Linkage>, b: Bytes, names: List<Short>) -> List<Map<Int, List<Who>>> {
  var next: List<Bool> = [];
  var wanted: List<Bool> = [];
  for i in 0 .. len(sentences) {
    next.append(i > 0 && !list.contains(slice(b, ends_at(sentences[i - 1]), sentences[i].start), u8(10)));
    wanted.append(has_pronoun(sentences[i]) || i + 1 < len(sentences) && has_pronoun(sentences[i + 1]));
  }
  var numbers: List<Int> = [];
  for i in 0 .. len(sentences) {
    numbers.append(i);
  }
  var told = list.par_collect(numbers, fn(i: Int) => match (wanted[i]) {
    true => tells_each(sentences[i], names),
    false => Mentions([], [], true),
  });
  for i in 0 .. len(told) {
    told[i].next = next[i];
  }
  return meant(told);
}

// The facts of the sentences of a text, on every thread that is free, read with the names in the pronouns' places.
def found_all(sentences: List<Linkage>, b: Bytes, names: List<Short>) -> List<List<Read>> {
  let means = means_of(sentences, b, names);
  var numbers: List<Int> = [];
  for i in 0 .. len(sentences) {
    numbers.append(i);
  }
  return list.par_collect(numbers, fn(i: Int) => found_meant(sentences[i], means[i]));
}

// The facts of a sentence whose pronouns stand for `means`.
def found_meant(read: Linkage, means: Map<Int, List<Who>>) -> List<Read> {
  var out: List<Read> = [];
  var most = 1;
  for i in keys(means) {
    most = max(most, len(means[i]));
  }
  for k in 0 .. most {
    var one: Map<Int, Who> = map();
    for i in keys(means) {
      one[i] = means[i][min(k, len(means[i]) - 1)];
    }
    for f in found_each(read, one) {
      if (!list.contains(out, f)) {
        out.append(f);
      }
    }
  }
  return out;
}

// The facts of a sentence: of each phrase, those that every reading of it says. Phrases that share words read those in ways of
// their own, so each is borne out by the others.
def found_each(read: Linkage, means: Map<Int, Who>) -> List<Read> {
  var each: List<List<Read>> = [];
  for p in read.phrases {
    var ways: List<Sent> = [];
    for links in p.readings {
      ways.append(one_reading(read, links, means));
    }
    settle(inout ways);
    var kept: List<Read> = [];
    for i in 0 .. len(ways) {
      let fs = ways[i].found();
      if (i == 0) {
        kept = fs;
        continue;
      }
      var both: List<Read> = [];
      for f in kept {
        let same = list.keep(fs, fn(g: Read) => f.is_beside(g));
        if (len(same) > 0) {
          both.append(f.borne_out(same));
        }
      }
      kept = both;
    }
    each.append(kept);
  }
  var out: List<Read> = [];
  for i in 0 .. len(each) {
    let p = read.phrases[i];
    for f in each[i] {
      var told = f;
      for j in 0 .. len(each) {
        let q = read.phrases[j];
        if (j != i && q.first <= p.last && p.first <= q.last) {
          let same = list.keep(each[j], fn(g: Read) => f.is_beside(g) && g.kind.words == f.kind.words && g.kind.links() == f.kind.links());
          if (len(same) > 0) {
            told = told.borne_out(same);
          }
        }
      }
      if (!list.contains(out, told)) {
        out.append(told);
      }
    }
  }
  return out;
}
)synaptic";

const char kReadingKinds[] = R"synaptic(// std:reading.kinds - what a kind of relation says (std:reading.facts, Kind): whether it is that one thing is another, and else what is
// done, whichever way the text put it: "X causes Y", "X can cause Y" and "Y is caused by X" say one.
private import "std:list" as list;
private import "std:text";
private import "std:reading.english";
private import "std:reading.facts";
private import "std:reading.language";

// Whether a kind places its subject in a space when running the program: what says that one thing is another and no more, by
// whatever links ("X is a Y"; "X, a Y"; "the astronaut X"; expand.synaptic, Schema), but not what says it of some of a kind
// ("the event was a success").
def Kind.places(k: Kind) -> Bool {
  return k.words == the("be") && !k.of_few() && !k.to_few();
}

// Whether a kind places its object in its subject: what says which sorts a thing has ("crops such as almonds"), but not some of
// one ("values such as life in a town").
def Kind.sorts(k: Kind) -> Bool {
  return k.words == the("such as") && !k.of_few();
}

// The ways a walk goes from a name along what lies in what: up, to what it lies in, or down, to what lies in it.
const UP = 1;
const DOWN = 2;

// What a kind says of its subject, UP and DOWN together: that it lies in the object, or the object in it; 0: neither.
def Kind.lies(k: Kind) -> Int {
  return match (k.places()) {
    true => UP,
    false => match (k.sorts()) {
      true => DOWN,
      false => 0,
    },
  };
}

// What a kind of relation says is done, whichever way the text put it.
struct Doing {
  words: String,
  stem: String,
  turned: Bool,
  acts: Bool,
  by_few: Bool,
  to_few: Bool,
}

// Whether a denial of it denies what `d` states, when both say it of the same two names: what some do, others need not, and what is
// not done to some may be done to others.
def Doing.denies(no: Doing, d: Doing) -> Bool {
  return !no.by_few && !no.to_few && !d.by_few;
}

// The doing a kind says. "X causes Y", "X that causes Y", "X can cause Y" and "Y is caused by X" say one: the links tell how the
// sentence was built and a modal how sure it is, not what is done, and a passive with "by" is its verb with the two sides
// exchanged. Whether it is said of a kind or of some of it is no part of what is done, but goes with it, as a denial does.
def Kind.doing(k: Kind) -> Doing {
  return k.doing_by(map());
}

// The same, kept: a question comes to a kind again and again.
def Kind.says(k: Kind) -> Doing {
  return doing_said(k.path, k.words);
}

private kept def doing_said(path: String, words: String) -> Doing {
  return Kind(path, words).doing();
}

// The same, by the marks of verbs known already.
def Kind.doing_by(k: Kind, marks: Map<String, Marks>) -> Doing {
  var w = split(k.words, " ");
  if (len(w) > 1 && is_modal(w[0])) {
    w = slice(w, 1, len(w));
  }
  let n = len(w);
  if (n > 2 && w[0] == the("be") && w[n - 1] == the("by") && !list.contains(w, the("to"))) {
    let verb = marked(marks, w[1], true);
    if (verb != "") {
      return Doing(join(list.concat([verb], slice(w, 2, n - 1)), " "), "v " + verb, true, true, k.to_few(), k.of_few());
    }
  }
  // what the subject's own verb has for its object, with no more than helping verbs between ("has eaten the fish"): not what
  // another verb of the sentence does ("spreads without needing a host")
  let steps = k.links();
  let last = len(steps) - 1;
  var acts = last > 0 && steps[last] == "O" && !has_no_passive(w[0]);
  for i in 1 .. last {
    acts = acts && list.contains(["I", "PP", "P"], steps[i]);
  }
  w[0] = marked(marks, w[0], false);
  return Doing(join(w, " "), doing_stem(w, marks), false, acts, k.of_few(), k.to_few());
}

// The word that tells what a doing is, as the key of what is made of it (std:reading.english, Made.key): "v" and the verb's mark, that
// of the participle in "be located in"; "a" and the word after "be" that says what a thing is or how, "a toxic" of "be toxic to".
def doing_stem(w: List<String>, marks: Map<String, Marks>) -> String {
  if (len(w) > 1 && w[0] == marked(marks, the("be"), false)) {
    let done = marked(marks, w[1], true);
    if (done != "") {
      return "v " + done;
    }
    if (says_what(w[1])) {
      return "a " + w[1];
    }
  }
  return "v " + w[0];
}

// What a noun made of a word says is done (`turned`: it stands for whom or what it is done to), as the word itself would say it:
// "production of" what "produce" does, "toxicity of" what "be toxic" does. That is said by the noun, so nothing is acted on.
def Made.doing(m: Made, turned: Bool) -> Doing {
  return Doing(words_by(m.key()), m.key(), turned, false, false, false);
}

// The words of the doing such a word's key (Made.key) says.
def words_by(key: String) -> String {
  let word = slice(key, 2, len(key));
  return match (starts_with(key, "a ")) {
    true => verb_mark(the("be"), false) + " " + word,
    false => word,
  };
}

// The two sides of a fact as they are written: a name, a number, a date with as much of it as is said ("1910-03"); "" for none.
def End.written(e: End) -> String {
  return match (e) {
    Name(n, _) => n,
    Value(v, _, _) => figure_str(v),
    Day(y, m, d) => date_str(y, m, d),
    Nothing => "",
  };
}

def End.is_name(e: End) -> Bool {
  return match (e) {
    Name(_, _) => true,
    _ => false,
  };
}

def figure_str(v: Float) -> String {
  return match (abs(v) < 1e15 && v == floor(v)) {
    true => str(int(v)),
    false => shortest(v),
  };
}

def date_str(y: I32, m: U8, d: U8) -> String {
  var out = match (y < 0) {
    true => str(-y) + " BC",
    false => str(y),
  };
  if (m != 0) {
    out += "-" + pad2(int(m));
    if (d != 0) {
      out += "-" + pad2(int(d));
    }
  }
  return out;
}

private def pad2(n: Int) -> String {
  return match (n < 10) {
    true => "0" + str(n),
    false => str(n),
  };
}

// A kind's words as a fact says them: "not" before what is denied, and "may" before what is only possible where the words do not
// say so themselves, as "whales are fish" in "he asked whether whales are fish".
def said_str(words: String, neg: Bool, hedged: Bool) -> String {
  let possible = match (hedged && !is_modal(split(words, " ")[0])) {
    true => the("may") + " ",
    false => "",
  };
  return match (neg) {
    true => the("not") + " ",
    false => "",
  } + possible + words;
}
)synaptic";

const char kReadingText[] = R"synaptic(// std:reading.text - a text read as it comes, in bounded memory however long it is: cut into parts, each ending where a line or a sentence
// ends when there is one (TextParts), the parts read together on every thread (facts_of), and what its short forms stand for written
// out, from where the text has said it to its end (Shorts).
private import "std:links";
private import "std:list" as list;
private import "std:reading.facts";

// A text cut into parts as it comes, not read yet.
struct TextParts {
  pending: Bytes,
  base: Int,
  parts: List<String>,
  bases: List<Int>,
}

def TextParts.start() -> TextParts {
  return TextParts([], 0, [], []);
}

// More of the text: what is whole is cut into parts of at most `most` bytes.
def TextParts.add(inout t: TextParts, data: Bytes, most: Int) {
  for b in data {
    t.pending.append(b);
  }
  t.cut(most, false);
}

// Its end: the rest is cut.
def TextParts.finish(inout t: TextParts, most: Int) {
  t.cut(most, true);
}

// The parts cut so far and where each starts, to be read together: the text lets them go.
def TextParts.take(inout t: TextParts) -> TextParts {
  let taken = TextParts([], t.base, t.parts, t.bases);
  t.parts = [];
  t.bases = [];
  return taken;
}

private def TextParts.cut(inout t: TextParts, most: Int, last: Bool) {
  var at = 0;
  let n = len(t.pending);
  while (n - at > most || last && at < n) {
    var end = n;
    if (n - at > most) {
      end = cut_at(t.pending, at, at + most);
    }
    t.parts.append(text(slice(t.pending, at, end)));
    t.bases.append(t.base + at);
    at = end;
  }
  if (at > 0) {
    t.pending = slice(t.pending, at, n);
    t.base += at;
  }
}

// Whether a sentence ends for certain with the space at `k` of a text: a full stop is before it, and a word of five small letters or
// more before that ("Mr.", "v." and "etc." are shorter, and end nothing), and a capital letter comes after it.
def ends_sentence(data: Bytes, k: Int) -> Bool {
  if (k < 6 || k + 1 >= len(data) || data[k] != 32 || data[k - 1] != 46 || data[k + 1] < 65 || data[k + 1] > 90) {
    return false;
  }
  for i in k - 6 .. k - 1 {
    if (data[i] < 97 || data[i] > 122) {
      return false;
    }
  }
  return true;
}

// Where to end a part that starts at `from` and may run to `to` (not included): after the last line end in its second
// half; else after the last place there where a sentence ends for certain; else after the last ". "; else after the last space;
// else before a byte that starts a character.
def cut_at(data: Bytes, from: Int, to: Int) -> Int {
  let half = from + (to - from) / 2;
  var k = to - 1;
  while (k >= half) {
    if (data[k] == 10) {
      return k + 1;
    }
    k -= 1;
  }
  k = to - 1;
  while (k > half) {
    if (ends_sentence(data, k)) {
      return k + 1;
    }
    k -= 1;
  }
  k = to - 1;
  while (k > half) {
    if (data[k] == 32 && data[k - 1] == 46) {
      return k + 1;
    }
    k -= 1;
  }
  k = to - 1;
  while (k >= half) {
    if (data[k] == 32) {
      return k + 1;
    }
    k -= 1;
  }
  k = to;
  while (k > from + 1 && data[k] & 0xc0 == 0x80) {
    k -= 1;
  }
  return k;
}

// The facts of each part of a text (packed: List<Read>), the parts read together (on every thread: `par_collect`). The reader
// meets their words first, each once, and keeps them with their templates for the parts after.
def facts_of(inout reader: LinkReader, parts: List<String>) -> List<Bytes> {
  reader.meet(parts);
  return list.par_collect(parts, fn(s: String) -> Bytes => read_facts_packed(reader, s));
}

// What the short forms of the text being read stand for, as far as it has said.
struct Shorts {
  starts: List<Int>,
  known: Map<String, List<Standing>>,
}

struct Standing {
  at: Int,
  full: End,
}

// Where the text that holds a place of the source's starts.
def Shorts.start_of(s: Shorts, at: Int) -> Int {
  var start = 0;
  for x in s.starts {
    if (x <= at) {
      start = max(start, x);
    }
  }
  return start;
}

// A name as the sentence at a place means it: what a sentence of its text before there said last that it stands for; else itself.
// The sentence that says so keeps the name it gives: "an organization called TEALS (Technology Education and Literacy in Schools)".
def Shorts.meant(s: Shorts, e: End, at: Int) -> End {
  match (e) {
    Name(n, _) => {
      match (get(s.known, one_of(n))) {
        Some(all) => {
          let start = s.start_of(at);
          var said = -1;
          var out = e;
          for x in all {
            if (x.at == at) {
              return e;
            }
            if (x.at >= start && x.at < at && x.at >= said) {
              said = x.at;
              out = x.full;
            }
          }
          return out;
        }
        None => {
        }
      }
    }
    _ => {
    }
  }
  return e;
}

// The facts of the part of the source's text that starts at `base`, the next one after the last given, with what its short forms
// stand for; the part after it starts at `next`.
def Shorts.written_out(inout s: Shorts, facts: List<Read>, base: Int, next: Int) -> List<Read> {
  for f in facts {
    match (f.stands()) {
      Some(x) => {
        let one = Standing(base + int(f.at), x.full);
        if (has(s.known, x.short)) {
          s.known[x.short].append(one);
        } else {
          s.known[x.short] = [one];
        }
      }
      None => {
      }
    }
  }
  var out = facts;
  if (len(s.known) > 0) {
    for i in 0 .. len(facts) {
      let f = facts[i];
      let at = base + int(f.at);
      let who = s.meant(f.s, at);
      let whom = s.meant(f.o, at);
      // what says the two are one stays as it is
      if (who != whom && (who != f.s || whom != f.o)) {
        out[i].s = who;
        out[i].o = whom;
      }
    }
  }
  // the text that goes on into the next part, and what it said last of each
  let start = s.start_of(next);
  s.starts = list.keep(s.starts, fn(x: Int) => x >= start);
  var known: Map<String, List<Standing>> = map();
  for short in keys(s.known) {
    let all = s.known[short];
    var last = -1;
    for i in 0 .. len(all) {
      if (all[i].at >= start && (last < 0 || all[i].at >= all[last].at)) {
        last = i;
      }
    }
    if (last >= 0) {
      known[short] = [all[last]];
    }
  }
  s.known = known;
  return out;
}
)synaptic";

}  // namespace

const std::vector<LibraryModule>& reading_modules() {
  static const std::string facts = std::string(kReadingFacts0) + kReadingFacts1 + kReadingFacts2;
  static const std::vector<LibraryModule> modules = {
      {"std:reading", kReading},
      {"std:reading.language", kReadingLanguage},
      {"std:reading.english", kReadingEnglish},
      {"std:reading.phrases", kReadingPhrases},
      {"std:reading.pronouns", kReadingPronouns},
      {"std:reading.facts", facts},
      {"std:reading.kinds", kReadingKinds},
      {"std:reading.text", kReadingText},
  };
  return modules;
}

}  // namespace synaptic
