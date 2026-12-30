// The module std:links, a part of the library (src/stdlib.cpp) in a file of its own: it is as long as the
// rest together, and a string literal may not be as long as it is.
#include "stdlib_links.hpp"

namespace conforma {

namespace {

const char kLinks0[] = R"conforma(// std:links - text read by a grammar written as rules: a link grammar.
//
// A link grammar is a dictionary: each word with a formula of the links it can make to the
// words on its left and on its right. A sentence is read when every word is linked and no two
// links cross; such a set of links is a linkage. Nothing is learned and nothing is counted: the
// dictionary's costs say which readings are less usual, and the rules of its knowledge file say
// what the links of a clause must hold and may not hold. What the links are, and so what kinds
// of relation a text holds, is the dictionary's.
//
// A grammar lies in a space, and everything in it is found there: a section of the space,
// "grammar", holds the rules, and another, "words", the words that fill them. `load` puts either
// into the space, `links_reader()` makes a reader of what the space holds, and `read_links(reader,
// text)` reads text with it, on every thread of the program and without asking an actor.
//
//     import "std:links" in Language;
//     space Language { M: 2, M_max: 2, ef_construction: 2 }
//     ...
//     load(Language, grammar); load(Language, words);
//     let reader = unwrap(links_reader());
//
// Without the `in` the space is the module's own, `LinkDictionary`.
//
// What lies in the section "grammar":
//   "w:of"    a word the grammar lists, with a link to the definition of each of its entries, named by
//             what the entry adds to the word (".r"); so are the walls and the word classes
//             ("w:<NUMBERS>")
//   "d:17"    a definition, the formula many entries share, compiled: links to two lanes, "left" and "right",
//             and to what goes with what ("both")
//   "t:3"     a lane, a small automaton for the links to one side, with links to the connector ends it can link
//             by; every definition that has it links to it
//   "o:2"     which end of the one lane goes with which end of the other, and what the two cost
//   "u:S"     a kind of link, a sphere with its connector ends in it: "r:Ss" links to the right and "l:Ss"
//             to the left, and each right end has a link, named as the link they make, to each left
//             end it joins
//   "e:past"  an ending, and "-ied", what a word may end in: a rule is a link from this to that, named by it
//             ("?Cy>ied"), in their order
//   "p:verb"  a pattern: the placeholder a stem fills, with a link to the definition of each of its forms,
//             named by the ending that makes it and what the entry adds ("past .v-d")
//   "x:0"     what tells the class of a word by its spelling, one table for many classes
//   "q:0"     a rule of a clause, with links to the kinds of link it names
//   "=ending" a list: a link "has" to each thing in it, in its order. "=connector", "=ending", "=rule",
//             "=spelling" and "=phrase" are lists, and so are the marks cut from words ("=left", "=right",
//             "=middle", ..) and the definitions of names ("=named")
//
// What lies in the section "words", the stems: "s:leaf", with a link "fills" to its pattern; a form
// no ending makes, "s:leaves", with a link to its stem named by the pattern and the ending ("noun
// many"), or, where it is spelled as its stem is, to the pattern, named by the ending ("s:put", "past");
// and a stem of several words, "s:at_home", with a link "begins with" to its first. So a word is
// read by its stem and its ending, and every reading says both.
//
// A grammar is made once. `links_compile(files, language)` reads a dictionary in the format of the
// Link Grammar project's (data/<language>/4.0.dict and the files beside it): `files` maps each
// file's path ("en/4.0.dict", "en/words/words.n.1") to its text, and `en/4.0.patterns`, which is
// this module's own addition, says how each ending makes a form and which forms a pattern has.
// `links_words(grammar, text)` reads "noun: dog city leaf(many: leaves);", each stem by the pattern it
// fills. Both give the bytes of a section, the same on every machine, made in the space, which must
// be empty and is empty after. A program that has the bytes needs neither.
//
// A sentence is read from the shortest stretches of its words up. What a stretch can link
// depends on its own words alone, so a longer one is made from shorter ones, and the rules of a
// clause are checked where the clause closes. A sentence is read into every linkage of the least
// cost whose clauses keep the rules: none is put before another, and none is left out by a
// count. Where no linkage links every word, the sentence is read as its largest phrases: a
// phrase is a stretch of words that all hang together from one of them, its head, which alone may
// have links still to make farther out. A word that hangs together with nothing next to it is
// set aside, and the others are read again as if it were not there: first those next to a
// phrase, since what lies behind one may hang on once it is gone.
//
// `link_span(reader, text, opens)` reads a stretch of a text that need not be a sentence, and
// `join_spans(reader, a, b)` makes one of two that follow each other: what each can link is kept,
// and only what spans the seam is worked out. So a text grows by a word or a stretch on either
// side. `read_span(reader, span)` reads the stretch as a sentence.
private import "std:list" as list;
private import "std:text" as txt;

// The grammar's own space, where a program names none: 16 dimensions, as any space it is put in has.
// What lies in what, the tags and the links say what there is to ask of it, so it keeps few links
// between near neighbours.
space LinkDictionary {
  dim: 16,
  seed: 1,
  M: 2,
  M_max: 2,
  ef_construction: 2,
}

// A word of a sentence as read: `form` as written, `start` and `end` where it is in the text in
// bytes (the walls the dictionary puts at a sentence's ends take none), `entries` the
// dictionary's entries some kept linkage reads it as ("dogs.p"), `guessed` whether the
// dictionary has no entry for it (read by its class, or as an unknown word), and `forms`, for each
// of `entries`, the stem it is a form of and the ending that makes it.
struct LinkedWord {
  form: String,
  start: Int,
  end: Int,
  entries: List<String>,
  guessed: Bool,
  forms: List<LinkForm>,
}

// A reading of a word: its entry ("leaves.p"), the stem it is a form of ("leaf") and the ending that
// makes it ("many", by the name the grammar gives it). What no ending makes is its own stem, by "".
struct LinkForm {
  entry: String,
  stem: String,
  ending: String,
}

// A link of the kept linkages: the words it joins by their number in the sentence (`left` <
// `right`), its name (its connectors' upper-case part and subscript: "Ss", "MVp", "Js"), which
// end is the head where the dictionary marks one (1 the left word, -1 the right one, 0 neither),
// and whether every kept linkage of the words around it has it (`sure`) or some do.
struct Link {
  left: Int,
  right: Int,
  label: String,
  head: Int,
  sure: Bool,
}

// A stretch of a sentence whose words, but for those set aside, all hang together: its first and
// last word, the words it can hang from (its heads: one in each kept linkage, with links still to
// make farther out; none when it is a whole linkage), what its kept linkages cost, and its readings:
// of the kept linkages, each by its links, those whose links are the shortest in all. Linkages that
// join the same words by links of the same types (the capital letters a name begins with) are one
// reading, which has the links of each. Of a phrase with more than 64, 64 are given.
struct LinkPhrase {
  first: Int,
  last: Int,
  heads: List<Int>,
  cost: Float,
  readings: List<List<Link>>,
}

// A sentence, or a part of one, as read: where it is in the text, its words, the links of the
// kept linkages of its phrases, its phrases by their first word (none lies inside another, but
// two may share words), the words set aside, whether one linkage links every word but those set
// aside (`linked`: it is then the only phrase), and whether it is a whole sentence or a part of
// one (a sentence of more than 126 tokens is cut in two at the punctuation nearest its middle).
struct Linkage {
  start: Int,
  end: Int,
  words: List<LinkedWord>,
  links: List<Link>,
  phrases: List<LinkPhrase>,
  aside: List<Int>,
  linked: Bool,
  whole: Bool,
}

// What `read_links` reads with: the tables, templates and rules of the grammar the space holds, and what it
// has met: each word looked up once, and each template opened once, when a word first asks for it. The
// templates are kept as they were compiled, and a reader just made has none open.
struct LinkReader {
  private tables: Tables,
  private templates: Templates,
  private rules: RuleBook,
  private met: Met,
}

// A stretch of a text and what its words can link, to be joined with those around it: the bytes of
// text it covers, its words with their entries, and its tables. The first word of the tables is an
// empty one, before the first of the stretch.
struct LinkSpan {
  private size: Int,
  private words: List<PWord>,
  private entries: List<LinkForm>,
  private defs: List<Int>,
  private went: List<List<Int>>,
  private sent: Sent,
  private spans: Spans,
}

// The most words a sentence is read whole with, its walls among them.
private const MOST_WORDS: Int = 254;
// The most words of a sentence read in one: what reading takes grows with their number cubed.
private const MOST_AT_ONCE: Int = 126;
// The sections of the space, and in the grammar's the sphere of what a word may end in ("-ing").
private const GRAMMAR: String = "grammar";
private const SUFFIXES: String = "suffixes";
private const WORDS: String = "words";

// The grammar a dictionary's files say, as the bytes of the section "grammar".
def links_compile(files: Map<String, String>, language: String) -> Result<Bytes, String> with actor_io {
  try nothing_there();
  let d: Dict = try unpack(try links_read_grammar(files, language));
  build(d);
  return Ok(section(GRAMMAR));
}

// The words of a text, each stem by the pattern of `grammar` it fills, as the bytes of the section "words".
def links_words(grammar: Bytes, text: String) -> Result<Bytes, String> with actor_io {
  try nothing_there();
  let n = try load(LinkDictionary, grammar);
  let made = build_words(try unpack(try links_read_words(text)));
  if (is_err(made)) {
    clear(LinkDictionary);
  }
  try made;
  return Ok(section(WORDS));
}

private def nothing_there() -> Result<Unit, String> with actor_io {
  if (size(LinkDictionary) > 0) {
    return Err("a grammar and its words are made in an empty space, and the grammar's space holds something");
  }
  return Ok();
}

private def section(name: String) -> Bytes with actor_io {
  let made = save(LinkDictionary, in: name);
  clear(LinkDictionary);
  return made;
}

// A reader of the grammar and the words the space holds, both loaded as sections.
def links_reader() -> Result<LinkReader, String> {
  if (grade(fixed LinkDictionary, GRAMMAR) == 0) {
    return Err("the space holds no grammar: `load` puts one in, as `links_compile` gives it");
  }
  let connectors = list.collect(the("connector"), fn(e: String) => after(e, "r:"));
  let t = tables_from_space(connectors);
  return Ok(LinkReader(t, templates_from_space(connectors), rules_from_space(t), none_met()));
}

// The words of `texts` looked up and their templates opened, each once, and kept by the reader for
// the reading of these texts and of any after them. A text whose words the reader has not met is read
// the same, but looks them up again each time.
def LinkReader.meet(inout reader: LinkReader, texts: List<String>) {
  make_room(inout reader);
  let found = list.par_collect(texts, fn(t: String) => unmet_in(reader, t));
  for x in found {
    learn(inout reader, x);
  }
}

// The readings the grammar and its words have for a word as written: as a word of the grammar, as a
// stem, as a form of one that no ending makes, and by each ending. None for a word they do not have.
def links_forms(word: String) -> List<LinkForm> {
  return list.collect(looked_up(word), fn(x: Look) => LinkForm(x.entry, x.stem, x.ending));
}

// The forms an ending makes of a stem ("take", "past": "took"), those written out for it first: of
// each pattern it fills that has the ending ("" for the stem itself), each once.
def links_forms_by(stem: String, ending: String) -> List<String> {
  var out: List<String> = [];
  for p in patterns_of(stem) {
    if (!list.any(forms_of(p), fn(f: DForm) => f.ending == ending)) {
      continue;
    }
    var made = written_out(stem, p, ending);
    if (len(made) == 0 && ending == "") {
      made = [stem];
    }
    if (len(made) == 0 && grade(fixed LinkDictionary, "e:" + ending) > 0) {
      made = [text(form_by(ending_from("e:" + ending), vowels(), bytes(stem)))];
    }
    for x in made {
      if (!list.contains(out, x)) {
        out.append(x);
      }
    }
  }
  return out;
}

// The sentences of `text` with their linkages, read by `reader`, the sentences on every thread.
def read_links(reader: LinkReader, text: String) -> List<Linkage> {
  let runs = runs_of(reader, text);
  let new = unmet(reader, runs);
  if (len(new) == 0 && len(reader.met.walls) > 0) {
    return list.par_collect(runs, fn(x: Run) => read_run(reader, x));
  }
  let r = having_met(reader, new);
  return list.par_collect(runs, fn(x: Run) => read_run(r, x));
}

// The words of a text as a stretch, whatever sentences it holds. `opens`: whether its first word
// may be capitalized because of where it stands (it begins a sentence, or follows a colon or a
// quotation mark), and so is read as its lower-case word too. An error when it has no word, or
// more than a sentence is read whole with.
def link_span(reader: LinkReader, text: String, opens: Bool) -> Result<LinkSpan, String> {
  var toks: List<LinkToken> = [];
  for s in sentences_of(reader.tables, text) {
    for x in s {
      toks.append(x);
    }
  }
  if (len(toks) == 0) {
    return Err("a stretch of a text needs a word");
  }
  if (len(toks) > MOST_WORDS - 2) {
    return Err("a stretch of a text has at most " + str(MOST_WORDS - 2) + " words");
  }
  let run = Run(toks, written(reader.tables, toks, opens), true);
  let new = unmet(reader, [run]);
  if (len(new) == 0) {
    return Ok(span_of(reader, words_of(reader, run), len(bytes(text))));
  }
  let r = having_met(reader, new);
  return Ok(span_of(r, words_of(r, run), len(bytes(text))));
}

// Two stretches, `b` right after `a`, as one: the places of its words are those in the two texts
// put together. An error when they have more words than a sentence is read whole with.
def join_spans(reader: LinkReader, a: LinkSpan, b: LinkSpan) -> Result<LinkSpan, String> {
  if (len(a.words) + len(b.words) > MOST_WORDS - 2) {
    return Err("a stretch of a text has at most " + str(MOST_WORDS - 2) + " words");
  }
  if (all_open(reader.templates, a.defs) && all_open(reader.templates, b.defs)) {
    return Ok(joined(reader, a, b));
  }
  var r = reader;
  open_all(inout r.templates, a.defs);
  open_all(inout r.templates, b.defs);
  return Ok(joined(r, a, b));
}

// A stretch read as a sentence: the walls joined at its ends, and its linkages, or its phrases.
def read_span(reader: LinkReader, span: LinkSpan) -> Linkage {
  if (len(reader.met.walls) > 0 && all_open(reader.templates, span.defs)) {
    return span_read(reader, span);
  }
  var r = having_met(reader, []);
  open_all(inout r.templates, span.defs);
  return span_read(r, span);
}

private def span_read(reader: LinkReader, span: LinkSpan) -> Linkage {
  var x = span;
  var left = no_words();
  add_wall(reader, 0, 0, inout left);
  if (len(left.words) > 0) {
    x = joined(reader, span_of(reader, left, 0), x);
  }
  var right = no_words();
  add_wall(reader, 1, 0, inout right);
  if (len(right.words) > 0) {
    // it stands at the end of the last word
    x = joined(reader, x, span_of(reader, right, 0));
    x.words[len(x.words) - 1] = PWord("RIGHT-WALL", span.words[len(span.words) - 1].end, span.words[len(span.words) - 1].end, false);
  }
  if (len(left.words) > 0) {
    x.words[0] = PWord("LEFT-WALL", span.words[0].start, span.words[0].start, false);
  }
  var c = clauses();
  return phrases_in(reader, x, false, true, inout c);
}

private def cuts_after(form: String) -> Bool {
  return form == "," || form == ";" || form == ":" || form == "--" || form == "—" || form == "–";
}

// A run of tokens read together: a sentence, or, where it has too many words, a part of one
// (`whole`: false), and its words as they are looked up.
private struct Run {
  toks: List<LinkToken>,
  words: List<Written>,
  whole: Bool,
}

// The runs of a text, in its order.
private def runs_of(r: LinkReader, text: String) -> List<Run> {
  var out: List<Run> = [];
  for toks in sentences_of(r.tables, text) {
    add_runs(r.tables, toks, true, inout out);
  }
  return out;
}

// A sentence as one run, or, where it has too many words, as two parts cut at the punctuation
// nearest its middle (at its middle where it has none), each cut the same way.
private def add_runs(t: Tables, toks: List<LinkToken>, whole: Bool, inout out: List<Run>) {
  if (len(toks) == 0) {
    return;
  }
  if (len(toks) <= MOST_AT_ONCE) {
    out.append(Run(toks, written(t, toks, true), whole));
    return;
  }
  let mid = len(toks) / 2;
  var cut = 0;
  for k in 1 .. len(toks) {
    if (cuts_after(toks[k - 1].form) && (cut == 0 || abs(k - mid) < abs(cut - mid))) {
      cut = k;
    }
  }
  if (cut == 0) {
    cut = mid;
  }
  add_runs(t, slice(toks, 0, cut), false, inout out);
  add_runs(t, slice(toks, cut, len(toks)), false, inout out);
}

// A sentence, first as a whole: a link that is part of no whole linkage is let go early, which
// leaves little to look at. Where no whole linkage keeps the rules, its phrases.
private def read_run(r: LinkReader, run: Run) -> Linkage {
  let whole = run.whole;
  var x = no_words();
  add_wall(r, 0, run.toks[0].start, inout x);
  add_words(r, run, inout x);
  add_wall(r, 1, run.toks[len(run.toks) - 1].end, inout x);
  var c = clauses();
  let s = sentence_in(r.tables, r.templates, x.went, x.defs, empties(r.tables, x.defs, x.went, walled(x.words), 0), false, []);
  if (all_have_ways(s)) {
    let k = kept_whole(r, s, spans_of(r.tables, s), 0, inout c);
    if (k.found) {
      var at: List<Int> = [];
      for i in 0 .. len(x.words) {
        at.append(i);
      }
      return linkage_of(r.tables, x.words, x.entries, [KeptPhrase(0, len(x.words) - 1, k)], at, true, whole);
    }
  }
  let open = open_sentence(r, x.went, x.defs, walled(x.words));
  let out = phrases_in(r, LinkSpan(0, x.words, x.entries, x.defs, x.went, open, no_spans(0)), true, whole, inout c);
  return out;
}

private def all_have_ways(s: Sent) -> Bool {
  for w in 0 .. s.n {
    if (s.w0[w] == s.w0[w + 1]) {
      return false;
    }
  }
  return true;
}

// The linkages of a stretch, or its largest phrases. Words that hang together with nothing are set
// aside and the others are read again: at once those that no other word can link to, then those
// next to a phrase. `tried`: that no whole linkage of all its words keeps the rules is known already.
private def phrases_in(r: LinkReader, x: LinkSpan, tried: Bool, whole: Bool, inout c: Clauses) -> Linkage {
  // each word of the tables by its number in the stretch; the first is an empty one
  var at: List<Int> = [-1];
  for i in 0 .. len(x.words) {
    at.append(i);
  }
  let wall = walled(x.words);
  var went = x.went;
  var s = x.sent;
  var p = x.spans;
  var known = tried;
  var parts: List<KeptPhrase> = [];
  while (len(went) > 0) {
    // the words that stay
    var stay: List<Bool> = [false];
    for i in 1 .. s.n {
      stay.append(s.l.s0[i + 1] - s.l.s0[i] > 1 || s.r.s0[i + 1] - s.r.s0[i] > 1);
    }
    if (!list.contains(slice(stay, 1, s.n), false)) {
      if (p.n != s.n) {
        p = spans_of(r.tables, s);
      }
      if (!known) {
        let k = kept_whole(r, s, p, 1, inout c);
        if (k.found) {
          return linkage_of(r.tables, x.words, x.entries, [KeptPhrase(1, s.n - 1, k)], at, true, whole);
        }
      }
      var stops: List<Bool> = [false];
      for i in 1 .. s.n {
        stops.append(cuts_after(x.words[at[i]].form));
      }
      parts = kept_phrases(r, s, p, stops, inout c);
      var held: List<Bool> = [];
      for i in 0 .. s.n + 1 {
        held.append(false);
      }
      for k in parts {
        if (k.last > k.first) {
          for i in k.first .. k.last + 1 {
            held[i] = true;
          }
        }
      }
      // where some words hang together, only those next to them go now: what lies behind one may hang on once it is gone
      let some = list.contains(held, true);
      for i in 1 .. s.n {
        stay[i] = held[i] || some && !held[i - 1] && !held[i + 1];
      }
      if (!list.contains(slice(stay, 1, s.n), false)) {
        return linkage_of(r.tables, x.words, x.entries, parts, at, false, whole);
      }
    }
    known = false;
    var at2: List<Int> = [-1];
    var went2: List<List<Int>> = [];
    for i in 1 .. s.n {
      if (stay[i]) {
        at2.append(at[i]);
        went2.append(went[i - 1]);
      }
    }
    at = at2;
    went = went2;
    if (len(went) > 0) {
      s = open_sentence(r, went, x.defs, wall && at[1] == 0);
      p = no_spans(0);
    }
  }
  return linkage_of(r.tables, x.words, x.entries, [], at, false, whole);
}

private def linkage_of(t: Tables, words: List<PWord>, entries: List<LinkForm>, parts: List<KeptPhrase>, at: List<Int>, linked: Bool, whole: Bool) -> Linkage {
  let nn = len(t.kname);
  // the links of all the phrases, each with whether every phrase around it has it in every linkage
  var ties: Map<Int, Bool> = [:];
  var uses: List<Map<Int, Bool>> = [];
  for w in words {
    uses.append([:]);
  }
  for k in parts {
    var sure: Map<Int, Bool> = [:];
    for x in k.kept.sure {
      sure[x] = true;
    }
    for x in k.kept.some {
      ties[x] = unwrap_or(get(ties, x), true) && has(sure, x);
    }
    for u in k.kept.uses {
      uses[at[u % 256]][u / 256] = true;
    }
  }
  var all = keys(ties);
  list.sort(inout all);
  var links: List<Link> = [];
  for x in all {
    let l = x / nn / 256;
    let r = x / nn % 256;
    var sure = ties[x];
    if (sure) {
      for k in parts {
        if (k.first <= l && r <= k.last && !holds(k.kept.sure, x)) {
          sure = false;
        }
      }
    }
    links.append(Link(at[l], at[r], t.kname[x % nn], t.khead[x % nn], sure));
  }
  var out: List<LinkedWord> = [];
  for w in 0 .. len(words) {
    var used = keys(uses[w]);
    list.sort(inout used);
    var names: List<String> = [];
    var forms: List<LinkForm> = [];
    for e in used {
      names.append(entries[e].entry);
      forms.append(entries[e]);
    }
    out.append(LinkedWord(words[w].form, words[w].start, words[w].end, names, words[w].guessed, forms));
  }
  var phrases: List<LinkPhrase> = [];
  var place: Map<Int, Int> = [:];
  for i in 0 .. len(all) {
    place[all[i]] = i;
  }
  for k in parts {
    var heads: List<Int> = [];
    for h in k.kept.heads {
      heads.append(at[h]);
    }
    var readings: List<List<Link>> = [];
    for one in k.kept.readings {
      var ls: List<Link> = [];
      for x in one {
        ls.append(links[unwrap_or(get(place, x), 0)]);
      }
      readings.append(ls);
    }
    phrases.append(LinkPhrase(at[k.first], at[k.last], heads, float(k.kept.cost) / 1000.0, readings));
  }
  phrases = list.sorted_by(phrases, fn(a: LinkPhrase, b: LinkPhrase) => a.first < b.first);
  var there: Map<Int, Bool> = [:];
  for i in at {
    there[i] = true;
  }
  var aside: List<Int> = [];
  for w in 0 .. len(words) {
    if (!has(there, w)) {
      aside.append(w);
    }
  }
  return Linkage(words[0].start, words[len(words) - 1].end, out, links, phrases, aside, linked, whole);
}

// Whether a sorted list holds a number.
private def holds(xs: List<Int>, x: Int) -> Bool {
  var a = 0;
  var b = len(xs);
  while (a < b) {
    let m = (a + b) / 2;
    if (xs[m] < x) {
      a = m + 1;
    } else {
      b = m;
    }
  }
  return a < len(xs) && xs[a] == x;
}

// --- the grammar, put into its space ---------------------------------------------------------------------------------
private struct DConnector {
  name: String,
  upper: Int,
  lower: String,
  head: String,
  reach: Int,
}

// A part of a formula: a connector (kind 0) to the left (`dir` -1) or to the right (1), or all of its parts (1), or any
// one of them (2).
private struct DNode {
  kind: Int,
  dir: Int,
  multi: Bool,
  cost: Float,
  con: Int,
  kids: List<Int>,
}

// A form of a word or a pattern: what its entry adds to the spelling (".n" for "dog.n" of "dog"; the whole name after "=" when it
// does not begin with it), its definition, and the ending that makes it, "" for the word or the stem itself.
private struct DForm {
  adds: String,
  formula: Int,
  ending: String,
}

private struct DWord {
  form: String,
  forms: List<DForm>,
}

private struct DEnding {
  name: String,
  rules: List<String>,
}

// A pattern: its forms, and per number of words from two the definition of the last word of a stem of so many.
private struct DPattern {
  name: String,
  forms: List<DForm>,
  last: List<Int>,
}

// A mark the affix file has cut from a word, of a kind: "left" of it, "right", "suffix", "prefix", "middle", "quote" or "bullet".
private struct DMark {
  kind: String,
  text: String,
}

// A mark told by what stands around it: which bytes each place takes, one place after another; those from
// `from` up to `to` are the mark.
private struct Cut {
  from: Int,
  to: Int,
  sets: List<List<Bool>>,
}

// What tells a word's class by its spelling: from the state 0 each byte leads from the state `at` (a multiple of `wide`)
// to `table[at + groups[byte]]`, and `says` has for each state the number of the class of a word that ends
// in it, or -1.
private struct Scan {
  wide: Int,
  groups: List<Int>,
  table: List<Int>,
  says: List<Int>,
}

// What `links_read_grammar` packs. `roots`: the formula of each definition. `phrase`: the definitions of the words of a stem of
// several words before its last. `empty_left`, `common`, `named`: per definition whether it can link left by the empty
// connector, is a common word's that may name something when capitalized, or names something.
private struct Dict {
  uppers: List<String>,
  connectors: List<DConnector>,
  nodes: List<DNode>,
  roots: List<Int>,
  words: List<DWord>,
  vowels: String,
  endings: List<DEnding>,
  patterns: List<DPattern>,
  phrase: List<Int>,
  marks: List<DMark>,
  cuts: List<Cut>,
  classes: List<String>,
  scans: List<Scan>,
  joins: List<Int>,
  max_cost: Float,
  empty_con: Int,
  empty_left: List<Bool>,
  common: List<Bool>,
  named: List<Bool>,
  rules: List<String>,
}

// A form no ending makes, and the ending it stands for.
private struct DWritten {
  ending: String,
  form: String,
}

// What `links_read_words` packs: a stem, its pattern, the line it is written in, and the forms no ending makes.
private struct DStem {
  word: String,
  pattern: String,
  line: Int,
  written: List<DWritten>,
}

// The two sections are spheres about the ends of one axis, which the entries a program puts beside them leave free.
private const DIM: Int = 16;
private const AXIS: Int = 2;
private const RADIUS: Float = 0.35;
// The kinds of link lie in a ring of the grammar's section that no name inside it is placed in.
private const RING: Float = 0.29;
private const LINK_RADIUS: Float = 0.04;
// How many entries one call puts into the space: each call is answered well within the program's ask timeout (5
// seconds unless the program says otherwise) on a machine whose every thread is busy.
private const CHUNK: Int = 1024;

private def pole(end: Float) -> Vec {
  var v = none_of(DIM);
  v[AXIS] = end;
  return v;
}

private def none_of(n: Int) -> Vec {
  var v: Vec = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0];
  return v;
}

// The k-th place for a kind of link: in the ring, towards the k-th vector with four coordinates of 1 or -1 and the
// rest 0, the axis among them never. Two of them are at least 0.2 apart (a cosine of at most 3/4 between their
// directions), so spheres of radius 0.04 about them never meet.
private def place(k: Int) -> Vec {
  var v = none_of(DIM);
  var n = k / 16;
  let signs = k % 16;
  for a in 0 .. DIM - 1 {
    for b in a + 1 .. DIM - 1 {
      for c in b + 1 .. DIM - 1 {
        for d in c + 1 .. DIM - 1 {
          if (n == 0) {
            let at: List<Int> = [a, b, c, d];
            for i in 0 .. 4 {
              // (the coordinates past the axis are one farther on)
              let x = match (at[i] < AXIS) {
                true => at[i],
                false => at[i] + 1,
              };
              v[x] = match (signs >> i & 1 == 1) {
                true => -0.5,
                false => 0.5,
              };
            }
            return pole(1.0) * cos(RING) + v * sin(RING);
          }
          n -= 1;
        }
      }
    }
  }
  return v;
}

// The name of the link two connectors make: the upper part, then letter by letter the subscript of either where the
// other has none or '*'.
private def link_label(upper: String, a: DConnector, b: DConnector) -> String {
  let x = bytes(a.lower);
  let y = bytes(b.lower);
  var out = upper;
  var i = 0;
  while (i < len(x) || i < len(y)) {
    var cx: U8 = 42;
    var cy: U8 = 42;
    if (i < len(x)) {
      cx = x[i];
    }
    if (i < len(y)) {
      cy = y[i];
    }
    if (cx == 42) {
      out += text([cy]);
    } else {
      out += text([cx]);
    }
    i += 1;
  }
  return out;
}

// Names put into a section, so many at a time.
private def put_all(names: List<String>, part: String) with actor_io {
  var at = 0;
  while (at < len(names)) {
    put(LinkDictionary, slice(names, at, min(at + CHUNK, len(names))), in: part);
    at += CHUNK;
  }
}

// Links to be made, in their order.
private struct Edges {
  froms: List<String>,
  labels: List<String>,
  tos: List<String>,
}

private def Edges.add(inout e: Edges, from: String, label: String, to: String) {
  e.froms.append(from);
  e.labels.append(label);
  e.tos.append(to);
}

private def link_all(e: Edges) with actor_io {
  var at = 0;
  while (at < len(e.froms)) {
    let to = min(at + CHUNK, len(e.froms));
    link(LinkDictionary, slice(e.froms, at, to), slice(e.labels, at, to), slice(e.tos, at, to));
    at = to;
  }
}

private def def_name(k: Int) -> String {
  return "d:" + str(k);
}

// The name of the link to the definition of a form: the ending that makes it, if one does, and what the entry adds.
private def form_label(f: DForm) -> String {
  if (f.ending == "") {
    return f.adds;
  }
  return f.ending + " " + f.adds;
}

private def build(d: Dict) with actor_io {
  put(LinkDictionary, GRAMMAR, at: pole(1.0), radius: RADIUS);
  let kinds = list.collect(d.uppers, fn(u: String) => "u:" + u);
  let places = list.collect(list.range(0, len(kinds)), fn(k: Int) => place(k));
  var at = 0;
  while (at < len(kinds)) {
    let to = min(at + CHUNK, len(kinds));
    put(LinkDictionary, slice(kinds, at, to), at: slice(places, at, to), radius: LINK_RADIUS);
    at = to;
  }
  var ends: List<List<String>> = list.collect(kinds, fn(u: String) => []);
  for c in d.connectors {
    ends[c.upper].append("r:" + c.name);
    ends[c.upper].append("l:" + c.name);
  }
  for u in 0 .. len(kinds) {
    put_all(ends[u], kinds[u]);
  }
  var names: List<String> = [];
  var there: Map<String, Bool> = [:];
  for w in d.words {
    add_name(inout names, inout there, "w:" + w.form);
  }
  for m in d.marks {
    add_name(inout names, inout there, "w:" + m.text);
  }
  for k in 0 .. len(d.roots) {
    names.append(def_name(k));
  }
  var suffixes: Map<String, Bool> = [:];
  for e in d.endings {
    names.append("e:" + e.name);
    for r in e.rules {
      suffixes[suffix_of(r)] = true;
    }
  }
  put(LinkDictionary, SUFFIXES, at: place(len(kinds)), radius: LINK_RADIUS);
  put_all(keys(suffixes), SUFFIXES);
  for p in d.patterns {
    names.append("p:" + p.name);
  }
  for i in 0 .. len(d.cuts) {
    names.append("c:" + str(i));
  }
  for i in 0 .. len(d.scans) {
    names.append("x:" + str(i));
  }
  for i in 0 .. len(d.rules) {
    names.append("q:" + str(i));
  }
  put_all(names, GRAMMAR);
  var e = Edges([], [], []);
  // The connector ends that join, each pair by the link they make.
  var j = 0;
  while (j < len(d.joins)) {
    let a = d.connectors[d.joins[j]];
    let b = d.connectors[d.joins[j + 1]];
    e.add("r:" + a.name, link_label(d.uppers[a.upper], a, b), "l:" + b.name);
    j += 2;
  }
  for w in d.words {
    for f in w.forms {
      e.add("w:" + w.form, form_label(f), def_name(f.formula));
    }
  }
  for p in d.patterns {
    for f in p.forms {
      e.add("p:" + p.name, form_label(f), def_name(f.formula));
    }
    for k in p.last {
      e.add("p:" + p.name, "last", def_name(k));
    }
  }
  // Definitions, compiled, to the ends they link by.
  let most = min(thousandths(d.max_cost), WAY_COST - NO_COST - 1);
  let nodes = d.nodes;
  let roots = d.roots;
  let parts = list.par_collect_range(0, PARTS, fn(p: Int) => templates_of(nodes, roots, most, p));
  // What is in the lists, each in its order.
  var in_list: List<List<String>> = [];
  var states = 1;
  var ends_of = 1;
  // The lanes and the tables, each kept once however many definitions have it.
  var lanes: Map<List<String>, String> = [:];
  var said: List<String> = [];
  var tables: Map<String, String> = [:];
  for k in 0 .. len(roots) {
    let x = parts[k % PARTS][k / PARTS];
    for side in [["left", "l:"], ["right", "r:"]] {
      let lane = match (side[0] == "left") {
        true => x.left,
        false => x.right,
      };
      let by = list.collect(lane.connectors, fn(c: Int) => side[1] + d.connectors[c].name);
      let key = list.concat(by, [lane.packed]);
      if (!has(lanes, key)) {
        lanes[key] = "t:" + str(len(lanes));
        said.append(lane.packed);
        for c in by {
          e.add(lanes[key], "links by", c);
        }
      }
      e.add(def_name(k), side[0], lanes[key]);
      states = max(states, lane.states);
    }
    if (!has(tables, x.table)) {
      tables[x.table] = "o:" + str(len(tables));
    }
    e.add(def_name(k), "both", tables[x.table]);
    ends_of = max(ends_of, x.ends);
    if (d.empty_left[k]) {
      in_list.append(["empty", def_name(k)]);
    }
    if (d.common[k]) {
      in_list.append(["common", def_name(k)]);
    }
    if (d.named[k]) {
      in_list.append(["named", def_name(k)]);
    }
  }
  put_all(list.concat(values(lanes), values(tables)), GRAMMAR);
  for i in 0 .. len(said) {
    put(LinkDictionary, "t:" + str(i), tags: "template:" + said[i]);
  }
  for t in keys(tables) {
    put(LinkDictionary, tables[t], tags: "template:" + t);
  }
  for c in d.connectors {
    var reach = c.reach;
    if (reach < 0) {
      reach = 255;
    }
    put(LinkDictionary, "r:" + c.name, tags: "reach:" + str(reach));
    in_list.append(["connector", "r:" + c.name]);
  }
  for x in d.endings {
    in_list.append(["ending", "e:" + x.name]);
    for r in x.rules {
      e.add(suffix_of(r), r, "e:" + x.name);
    }
  }
  for k in d.phrase {
    in_list.append(["phrase", def_name(k)]);
  }
  for m in d.marks {
    in_list.append([m.kind, "w:" + m.text]);
  }
  for i in 0 .. len(d.cuts) {
    let c = d.cuts[i];
    var ns: Bytes = [];
    numbers_packed([c.from, c.to, len(c.sets)], inout ns);
    for set in c.sets {
      numbers_packed(list.collect(set, fn(x: Bool) => match (x) {
        true => 1,
        false => 0,
      }), inout ns);
    }
    put(LinkDictionary, "c:" + str(i), tags: "template:" + text(ns));
    in_list.append(["cut", "c:" + str(i)]);
  }
  for i in 0 .. len(d.scans) {
    let x = d.scans[i];
    // (the states, not their places in the table: they are smaller numbers)
    var ns: Bytes = [];
    numbers_packed([x.wide, len(x.says)], inout ns);
    numbers_packed(x.groups, inout ns);
    numbers_packed(list.collect(x.table, fn(to: Int) => to / x.wide), inout ns);
    numbers_packed(x.says, inout ns);
    put(LinkDictionary, "x:" + str(i), tags: "template:" + text(ns));
    in_list.append(["spelling", "x:" + str(i)]);
    var said: Map<Int, Bool> = [:];
    for c in x.says {
      if (c >= 0 && !has(said, c)) {
        said[c] = true;
        e.add("x:" + str(i), str(c), "w:" + d.classes[c]);
      }
    }
  }
  // The rules of the knowledge file: each as written, with links to the kinds of link it names.
  for i in 0 .. len(d.rules) {
    let name = "q:" + str(i);
    put(LinkDictionary, name, tags: "rule:" + d.rules[i]);
    in_list.append(["rule", name]);
    var named: Map<String, Bool> = [:];
    let words = txt.split(d.rules[i], " ");
    for x in slice(words, 1, len(words)) {
      let u = upper_part(x);
      if (!has(named, u) && list.contains(d.uppers, u)) {
        named[u] = true;
        e.add(name, "names", "u:" + u);
      }
    }
  }
  var lists: Map<String, Bool> = [:];
  for x in in_list {
    lists["=" + x[0]] = true;
    e.add("=" + x[0], "has", x[1]);
  }
  put_all(keys(lists), GRAMMAR);
  let longest = list.fold(keys(suffixes), 0, fn(n: Int, x: String) => max(n, len(x) - 1));
  put(LinkDictionary, "=ending", tags: ["vowels:" + d.vowels, "longest:" + str(longest)]);
  link_all(e);
  var says = ["definitions:" + str(len(roots)), "states:" + str(states), "ends:" + str(ends_of)];
  if (d.empty_con >= 0) {
    says.append("empty:" + d.connectors[d.empty_con].name);
  }
  put(LinkDictionary, GRAMMAR, tags: says);
}

// What a rule "?Cy>ied" leaves a form ending in: "-ied".
private def suffix_of(rule: String) -> String {
  return "-" + txt.split(rule, ">")[1];
}

// The words put into a section of their own, beside the grammar whose patterns they fill, by their spelling.
private def build_words(given: List<DStem>) -> Result<Unit, String> with actor_io {
  // by their spelling, those of one spelling as they are written
  let order = list.sorted_by(list.range(0, len(given)), fn(a: Int, b: Int) => given[a].word < given[b].word || given[a].word == given[b].word && a < b);
  let stems = list.collect(order, fn(i: Int) => given[i]);
  var names: List<String> = [];
  var there: Map<String, Bool> = [:];
  var e = Edges([], [], []);
  for i in 0 .. len(stems) {
    let x = stems[i];
    let wrong = "words, line " + str(x.line) + ": ";
    let words = txt.split(x.word, "_");
    if (grade(fixed LinkDictionary, "p:" + x.pattern) == 0) {
      return Err(wrong + "the grammar has no pattern " + x.pattern);
    }
    if (len(words) > 1 && (len(words) - 1 > len(last_of(x.pattern)) || list.contains(words, ""))) {
      return Err(wrong + "the pattern " + x.pattern + " takes no phrase like " + x.word);
    }
    add_name(inout names, inout there, "s:" + x.word);
    e.add("s:" + x.word, "fills", "p:" + x.pattern);
    if (len(words) > 1 && (i == 0 || stems[i - 1].word != x.word)) {
      add_name(inout names, inout there, "s:" + words[0]);
      e.add("s:" + x.word, "begins with", "s:" + words[0]);
    }
    for w in x.written {
      if (!list.any(forms_of(x.pattern), fn(f: DForm) => f.ending == w.ending)) {
        return Err(wrong + "the pattern " + x.pattern + " of " + x.word + " has no form by " + w.ending);
      }
      if (w.form == x.word) {
        e.add("s:" + x.word, w.ending, "p:" + x.pattern);
        continue;
      }
      add_name(inout names, inout there, "s:" + w.form);
      e.add("s:" + w.form, x.pattern + " " + w.ending, "s:" + x.word);
    }
  }
  put(LinkDictionary, WORDS, at: pole(-1.0), radius: RADIUS);
  put_all(names, WORDS);
  link_all(e);
  return Ok();
}

private def add_name(inout names: List<String>, inout there: Map<String, Bool>, name: String) {
  if (!has(there, name)) {
    there[name] = true;
    names.append(name);
  }
}

private def upper_part(pattern: String) -> String {
  let b = bytes(pattern);
  var n = 0;
  while (n < len(b) && (is_upper_byte(b[n]) || b[n] == 95)) {
    n += 1;
  }
  return text(slice(b, 0, n));
}

// Into how many parts the definitions are shared out to be compiled, each part by one thread.
private const PARTS: Int = 16;

// --- templates: each definition compiled ------------------------------------------------------------------------------
// A definition - the formula an entry has, which many entries share - says which links a word may
// make. Written out it is a list of ways, tens of thousands for a verb. Compiled, it is two small
// automata, one for the links to the left and one for those to the right, each read from the
// nearest link outward, and a table of which end of the one goes with which end of the other, at
// which cost. The ways are worked out here once, when the dictionary is put into its space. Lists
// of links written as paths of a tree: a list is the number of its last link, whose `up` is the
// list without it. `con` is the connector * 2, + 1 when it may link many times.
private struct Paths {
  up: List<Int>,
  con: List<Int>,
  kids: Table,
  after: Table,
}

private def paths() -> Paths {
  return Paths([0], [-1], table(12), table(12));
}

private def with_link(inout p: Paths, x: Int, con: Int) -> Int {
  let k = x * 65536 + con + 1;
  let spot = slot(p.kids, k);
  if (p.kids.keys[spot] == k) {
    return p.kids.vals[spot];
  }
  let id = len(p.up);
  p.up.append(x);
  p.con.append(con);
  put(inout p.kids, k, id);
  return id;
}

// The list `x` with the list `y` after it (its links farther out).
private def with_list(inout p: Paths, x: Int, y: Int) -> Int {
  if (y == 0) {
    return x;
  }
  if (x == 0) {
    return y;
  }
  let k = x * 4294967296 + y;
  let spot = slot(p.after, k);
  if (p.after.keys[spot] == k) {
    return p.after.vals[spot];
  }
  let yu = p.up[y];
  let yc = p.con[y];
  let up = with_list(inout p, x, yu);
  let made = with_link(inout p, up, yc);
  put(inout p.after, k, made);
  return made;
}

// A way in one number: its list to the left, its list to the right and its cost in thousandths, so that sorted ways
// come by their lists, the cheapest first. A cost may be below zero: it is kept as so many above `NO_COST`.
private const WAY_COST: Int = 32768;
private const NO_COST: Int = 8192;
private const WAY_LIST: Int = 16777216;

// What a formula is compiled with: `most`, the costliest way a word may be read in, in thousandths;
// `known`, the ways of each part worked out so far.
private struct Compiler {
  nodes: List<DNode>,
  most: Int,
  l: Paths,
  r: Paths,
  known: Map<Int, List<Int>>,
}

private def thousandths(c: Float) -> Int {
  return int(round(c * 1000.0));
}

// Each two lists once, at the least cost.
private def once(inout ways: List<Int>) {
  list.sort(inout ways);
  var at = 0;
  var last = -1;
  for i in 0 .. len(ways) {
    let two = ways[i] / WAY_COST;
    if (two != last) {
      ways[at] = ways[i];
      at += 1;
      last = two;
    }
  }
  ways = slice(ways, 0, at);
}

private def ways_of(inout c: Compiler, id: Int) -> List<Int> {
  match (get(c.known, id)) {
    Some(ws) => {
      return ws;
    }
    None => {
    }
  }
  let n = c.nodes[id];
  let own = max(thousandths(n.cost), -NO_COST);
  var out: List<Int> = [];
  if (n.kind == 0) {
    var con = n.con * 2;
    if (n.multi) {
      con += 1;
    }
    if (own <= c.most) {
      if (n.dir < 0) {
        let x = with_link(inout c.l, 0, con);
        out.append(x * WAY_LIST * WAY_COST + own + NO_COST);
      } else {
        let x = with_link(inout c.r, 0, con);
        out.append(x * WAY_COST + own + NO_COST);
      }
    }
  } else if (n.kind == 2) {
    for x in n.kids {
      let ws = ways_of(inout c, x);
      for w in ws {
        let k = w % WAY_COST + own;
        if (k <= c.most + NO_COST) {
          out.append(w - w % WAY_COST + max(k, 0));
        }
      }
    }
    once(inout out);
  } else {
    if (own <= c.most) {
      out.append(own + NO_COST);
    }
    for x in n.kids {
      let ws = ways_of(inout c, x);
      var next: List<Int> = [];
      for a in out {
        let ac = a % WAY_COST;
        let al = a / WAY_COST / WAY_LIST;
        let ar = a / WAY_COST % WAY_LIST;
        for b in ws {
          let k = max(ac + b % WAY_COST - NO_COST, 0);
          if (k > c.most + NO_COST) {
            continue;
          }
          let l = with_list(inout c.l, al, b / WAY_COST / WAY_LIST);
          let r = with_list(inout c.r, ar, b / WAY_COST % WAY_LIST);
          next.append((l * WAY_LIST + r) * WAY_COST + k);
        }
      }
      once(inout next);
      out = next;
    }
  }
  c.known[id] = out;
  return out;
}

// One side of a definition: `ends` its lists, each with the class of its end and what the end costs. Two states that go
// on alike are one; costs are met as early as they can be; a link that may be made many times leads from its state back
// to it.
// An edge is from, to, connector and cost; an end is state, class and cost.
private struct Lane {
  states: Int,
  edges: List<List<Int>>,
  ends: List<List<Int>>,
}

private def lane(p: Paths, ends: List<Int>, classes: List<Int>, costs: List<Int>) -> Lane {
  var fin: Map<Int, Int> = [:];
  var all: List<Int> = [0];
  var seen: Map<Int, Bool> = [0: true];
  for i in 0 .. len(ends) {
    fin[ends[i]] = i;
    var x = ends[i];
    while (!has(seen, x)) {
      seen[x] = true;
      all.append(x);
      x = p.up[x];
    }
  }
  list.sort(inout all);
  // from the farthest out inward: a list comes after the one it is made of
  var kids: Map<Int, List<Int>> = [:];
  var class_of: Map<Int, Int> = [:];
  var least: Map<Int, Int> = [:];
  var made: Map<List<Int>, Int> = [:];
  var first: List<Int> = [];
  var i = len(all) - 1;
  while (i >= 0) {
    let x = all[i];
    i -= 1;
    var ks = unwrap_or(get(kids, x), []);
    // by connector
    list.sort(inout ks);
    let f = unwrap_or(get(fin, x), -1);
    var m = 1000000000;
    if (f >= 0) {
      m = costs[f];
    }
    for k in ks {
      m = min(m, least[k % 4294967296]);
    }
    least[x] = m;
    var loop = -1;
    if (x == 0) {
      loop = -2;
    } else if (p.con[x] % 2 == 1) {
      loop = p.con[x] / 2;
    }
    var key: List<Int> = [loop, -1, 0];
    if (f >= 0) {
      key[1] = classes[f];
      key[2] = costs[f] - m;
    }
    for k in ks {
      let y = k % 4294967296;
      key.append(k / 4294967296);
      key.append(class_of[y]);
      key.append(least[y] - m);
    }
    match (get(made, key)) {
      Some(c) => {
        class_of[x] = c;
      }
      None => {
        class_of[x] = len(first);
        made[key] = len(first);
        first.append(x);
      }
    }
    if (x != 0) {
      let u = p.up[x];
      let mine = p.con[x] / 2 * 4294967296 + x;
      match (get(kids, u)) {
        Some(ys) => {
          var zs = ys;
          zs.append(mine);
          kids[u] = zs;
        }
        None => {
          kids[u] = [mine];
        }
      }
    }
  }
  // the start is state 0, and a link leads to a later state
  let n = len(first);
  var out = Lane(n, [], []);
  let start = least[0];
  for s in 0 .. n {
    let x = first[n - 1 - s];
    let f = unwrap_or(get(fin, x), -1);
    if (f >= 0) {
      out.ends.append([s, classes[f], costs[f] - least[x] + start]);
    }
    if (x != 0 && p.con[x] % 2 == 1) {
      out.edges.append([s, s, p.con[x] / 2, 0]);
    }
    var ks = unwrap_or(get(kids, x), []);
    list.sort(inout ks);
    for k in ks {
      let y = k % 4294967296;
      out.edges.append([s, n - 1 - class_of[y], k / 4294967296, least[y] - least[x]]);
    }
  }
  return out;
}

// A definition compiled: its two lanes, and per class of left ends the classes of right ends each
// goes with and the cost.
private struct Template {
  l: Lane,
  r: Lane,
  rows: List<List<Int>>,
}

private def template_of(inout c: Compiler, root: Int) -> Template {
  let ways = ways_of(inout c, root);
  // the left lists, each with its right lists and costs; those with the same right lists, but for a cost, are one class
  var lefts: List<Int> = [];
  var lclass: List<Int> = [];
  var lcost: List<Int> = [];
  var rows: List<List<Int>> = [];
  var row_of: Map<List<Int>, Int> = [:];
  var i = 0;
  while (i < len(ways)) {
    let l = ways[i] / WAY_COST / WAY_LIST;
    var j = i;
    var m = WAY_COST;
    while (j < len(ways) && ways[j] / WAY_COST / WAY_LIST == l) {
      m = min(m, ways[j] % WAY_COST);
      j += 1;
    }
    var row: List<Int> = [];
    for x in i .. j {
      row.append(ways[x] % (WAY_COST * WAY_LIST) - m);
    }
    lefts.append(l);
    lcost.append(m - NO_COST);
    match (get(row_of, row)) {
      Some(k) => {
        lclass.append(k);
      }
      None => {
        lclass.append(len(rows));
        row_of[row] = len(rows);
        rows.append(row);
      }
    }
    i = j;
  }
  // the right lists the same way
  var cols: List<Int> = [];
  for a in 0 .. len(rows) {
    for x in rows[a] {
      cols.append((x / WAY_COST * 4194304 + a) * WAY_COST + x % WAY_COST);
    }
  }
  list.sort(inout cols);
  var rights: List<Int> = [];
  var rclass: List<Int> = [];
  var rcost: List<Int> = [];
  var col_of: Map<List<Int>, Int> = [:];
  var table_rows: List<List<Int>> = [];
  for a in 0 .. len(rows) {
    table_rows.append([]);
  }
  i = 0;
  while (i < len(cols)) {
    let r = cols[i] / WAY_COST / 4194304;
    var j = i;
    var m = WAY_COST;
    while (j < len(cols) && cols[j] / WAY_COST / 4194304 == r) {
      m = min(m, cols[j] % WAY_COST);
      j += 1;
    }
    var col: List<Int> = [];
    for x in i .. j {
      col.append(cols[x] % (WAY_COST * 4194304) - m);
    }
    rights.append(r);
    rcost.append(m);
    match (get(col_of, col)) {
      Some(k) => {
        rclass.append(k);
      }
      None => {
        let k = len(col_of);
        rclass.append(k);
        col_of[col] = k;
        for x in col {
          table_rows[x / WAY_COST].append(k);
          table_rows[x / WAY_COST].append(x % WAY_COST);
        }
      }
    }
    i = j;
  }
  return Template(lane(c.l, lefts, lclass, lcost), lane(c.r, rights, rclass, rcost), table_rows);
}

// A definition as it is put into the space: the connectors it links by on each side, each once, and its template as text: `table` says
// which ends of the left lane go with which of the right and what each pair costs, `ends` how many ends the right lane has.
private struct Compiled {
  left: Said,
  right: Said,
  table: String,
  ends: Int,
}

// A lane as an entry says it: the connectors it links by, in order, and its states' links and ends,
// a connector said by its place among those.
private struct Said {
  connectors: List<Int>,
  states: Int,
  packed: String,
}

// The definitions `part`, `part + PARTS`, .. compiled: a part of a formula that several of them
// hold is worked out once.
private def templates_of(nodes: List<DNode>, roots: List<Int>, most: Int, part: Int) -> List<Compiled> {
  var c = Compiler(nodes, most, paths(), paths(), [:]);
  var out: List<Compiled> = [];
  var k = part;
  while (k < len(roots)) {
    let x = template_of(inout c, roots[k]);
    var ns: Bytes = [];
    number_packed(len(x.rows), inout ns);
    for row in x.rows {
      number_packed(len(row) / 2, inout ns);
      for v in row {
        number_packed(v, inout ns);
      }
    }
    let ends = list.fold(x.rows, 1, fn(n: Int, row: List<Int>) => list.fold(list.range(0, len(row) / 2), n, fn(m: Int, i: Int) => max(m, row[i * 2] + 1)));
    out.append(Compiled(lane_said(x.l), lane_said(x.r), text(ns), ends));
    k += PARTS;
  }
  return out;
}

private def connectors_of(x: Lane) -> List<Int> {
  var seen: Map<Int, Bool> = [:];
  for e in x.edges {
    seen[e[2]] = true;
  }
  var out = keys(seen);
  list.sort(inout out);
  return out;
}

private def lane_said(x: Lane) -> Said {
  let by = connectors_of(x);
  var place: Map<Int, Int> = [:];
  for i in 0 .. len(by) {
    place[by[i]] = i;
  }
  var out: Bytes = [];
  number_packed(x.states, inout out);
  number_packed(len(x.edges), inout out);
  var last = 0;
  for e in x.edges {
    // (where a link leads from as from the one before it, where it leads to as from there)
    numbers_packed([e[0] - last, e[1] - e[0], place[e[2]], e[3]], inout out);
    last = e[0];
  }
  number_packed(len(x.ends), inout out);
  for e in x.ends {
    numbers_packed(e, inout out);
  }
  return Said(by, x.states, text(out));
}

private def number_packed(v: Int, inout out: Bytes) {
  var x = v * 2;
  if (v < 0) {
    x = -1 - v * 2;
  }
  while (x >= 32) {
    out.append(u8(48 + 32 + x % 32));
    x = x / 32;
  }
  out.append(u8(48 + x));
}

private def numbers_packed(xs: List<Int>, inout out: Bytes) {
  for x in xs {
    number_packed(x, inout out);
  }
}

private def number_at(b: Bytes, inout at: Int) -> Int {
  var x = 0;
  var shift = 0;
  while (b[at] >= 80) {
    x += int(b[at]) - 80 << shift;
    shift += 5;
    at += 1;
  }
  x += int(b[at]) - 48 << shift;
  at += 1;
  if (x % 2 == 1) {
    return -(x / 2) - 1;
  }
  return x / 2;
}

// --- the reader's tables, read back from the space --------------------------------------------------------------------
// The kinds of link and the connectors, by their numbers in the dictionary; which join (`mbits`: a
// row of bits per right connector, `stride` words of 64), and the link they make: one of the links
// by name and head mark (`kname`, `khead`: 1 the left word, -1 the right one, 0 neither), its
// number in `kind_of` by right connector * `nc` + left connector; and the connectors each joins
// (`j`, from `j0`). Per definition, `empty`, `common` and `named` say whether it can link left by the
// empty connector, is a common word's, or a name's. `marks` are the marks cut from words, by their kinds, `cuts` those
// told by what stands around them, and `scans` and `classes` tell the class of a word by its spelling. What a
// word is read as is asked of the space: the words are not kept a second time here.
private struct Tables {
  cupper: List<Int>,
  creach: List<Int>,
  uppers: Int,
  nc: Int,
  stride: Int,
  mbits: List<U64>,
  kind_of: Table,
  kname: List<String>,
  khead: List<Int>,
  j0: List<Int>,
  j: List<Int>,
  empty: List<Bool>,
  common: List<Bool>,
  named: List<Bool>,
  empty_con: Int,
  marks: Marks,
  cuts: List<Cut>,
  scans: List<Scan>,
  classes: List<Map<Int, String>>,
}

// An ending, and its rules in their order.
private struct Ending {
  name: String,
  rules: List<Rule>,
}

// A way a form is made of its stem ("?Cy>ies"): where the stem ends in `left` after what `before` asks for ('C' a letter that is no
// vowel, '?' any letter; `whole`: and nothing before that), `right` takes the place of `left`.
private struct Rule {
  before: Bytes,
  left: Bytes,
  right: Bytes,
  whole: Bool,
}

private struct Marks {
  left: List<Bytes>,
  right: List<Bytes>,
  suffix: List<Bytes>,
  prefix: List<Bytes>,
  middle: List<Bytes>,
  quotes: List<String>,
  bullets: List<String>,
}

private def after(t: String, head: String) -> String {
  return slice(t, len(head), len(t));
}

private def tag_value(ts: List<String>, head: String) -> String {
  for t in ts {
    if (txt.starts_with(t, head)) {
      return after(t, head);
    }
  }
  return "";
}

private def tag_number(ts: List<String>, head: String, other: Int) -> Int {
  return unwrap_or(txt.parse_int(tag_value(ts, head)), other);
}

private def is_lower_byte(b: U8) -> Bool {
  return b >= 97 && b <= 122;
}

private def is_upper_byte(b: U8) -> Bool {
  return b >= 65 && b <= 90;
}

private def joins(t: Tables, a: Int, b: Int) -> Bool {
  return t.mbits[a * t.stride + b / 64] >> u64(b % 64) & u64(1) != u64(0);
}

// Which end of a link is the head, by the marks of its connectors: 1 the left word, -1 the right one, 0 neither.
private def head_of(a: String, b: String) -> Int {
  if (a == "h" || b == "d") {
    return 1;
  }
  if (a == "d" || b == "h") {
    return -1;
  }
  return 0;
}

// What is in a list of the grammar, in its order.
private kept def the(name: String) -> List<String> {
  return list.collect(match all ("=" + name) -[]-> () in fixed LinkDictionary, fn(l: List<String>) => l[2]);
}

private def number_of(name: String) -> Int {
  return unwrap_or(txt.parse_int(after(name, "d:")), 0);
}

private def bytes_of(names: List<String>) -> List<Bytes> {
  return list.collect(names, fn(w: String) => bytes(after(w, "w:")));
}

private def words_as(label: String) -> List<String> {
  return list.collect(the(label), fn(w: String) => after(w, "w:"));
}

// The endings a word with these last letters may be a form by, in the grammar's order: those that a rule links some of them to.
private kept def endings_of(last: String) -> List<Ending> {
  let w = bytes(last);
  var tails: List<String> = [];
  for k in 1 .. len(w) + 1 {
    tails.append("-" + text(slice(w, len(w) - k, len(w))));
  }
  let found = list.collect(match all (tails) -[]-> () in fixed LinkDictionary, fn(l: List<String>) => l[2]);
  if (len(found) == 0) {
    return [];
  }
  return list.collect(list.keep(the("ending"), fn(e: String) => list.contains(found, e)), fn(e: String) => ending_from(e));
}

// A rule is a link from the suffix it makes to its ending.
private kept def ending_from(name: String) -> Ending {
  let rules = list.keep(match all (name) <-[]- () in fixed LinkDictionary, fn(l: List<String>) => txt.starts_with(l[2], "-"));
  return Ending(after(name, "e:"), list.collect(rules, fn(l: List<String>) => rule_of(bytes(l[1]))));
}

// The most letters a rule of an ending goes by.
private kept def longest() -> Int {
  return tag_number(tags(fixed LinkDictionary, "=ending"), "longest:", 0);
}

// The letters that are vowels.
private kept def vowels() -> Bytes {
  return bytes(tag_value(tags(fixed LinkDictionary, "=ending"), "vowels:"));
}

private def rule_of(b: Bytes) -> Rule {
  var at = 0;
  let whole = b[0] == 94;
  if (whole) {
    at = 1;
  }
  let from = at;
  while (b[at] == 67 || b[at] == 63) {
    at += 1;
  }
  let to = unwrap_or(list.find_index(b, fn(x: U8) => x == 62), 0);
  return Rule(slice(b, from, at), slice(b, at, to), slice(b, to + 1, len(b)), whole);
}

private def tables_from_space(names: List<String>) -> Tables {
  let nc = len(names);
  let ends = list.collect(names, fn(c: String) => "r:" + c);
  var cid: Map<String, Int> = [:];
  var uid: Map<String, Int> = [:];
  var cupper: List<Int> = [];
  var creach: List<Int> = [];
  for c in 0 .. nc {
    cid[names[c]] = c;
    let u = upper_part(unmarked(names[c]));
    if (!has(uid, u)) {
      uid[u] = len(uid);
    }
    cupper.append(uid[u]);
    creach.append(tag_number(tags(fixed LinkDictionary, ends[c]), "reach:", 0));
  }
  let stride = (nc + 63) / 64;
  var mbits = zeros(nc * stride);
  // the links by name, then head mark
  let pairs = match all (ends) -[]-> () in fixed LinkDictionary;
  var made: Map<String, Bool> = [:];
  var pair_of: List<Int> = [];
  var made_of: List<String> = [];
  for p in pairs {
    let x = after(p[0], "r:");
    let y = after(p[2], "l:");
    bit_set(inout mbits, cid[x] * stride, cid[y]);
    let link = p[1] + " " + str(head_of(head_mark(x), head_mark(y)) + 1);
    made[link] = true;
    pair_of.append(cid[x] * nc + cid[y]);
    made_of.append(link);
  }
  var links = keys(made);
  list.sort(inout links);
  var number: Map<String, Int> = [:];
  var kname: List<String> = [];
  var khead: List<Int> = [];
  for x in links {
    let two = txt.split(x, " ");
    number[x] = len(kname);
    kname.append(two[0]);
    khead.append(unwrap_or(txt.parse_int(two[1]), 1) - 1);
  }
  var kind_of = table(12);
  for i in 0 .. len(pair_of) {
    put(inout kind_of, pair_of[i] + 1, number[made_of[i]]);
  }
  var j0: List<Int> = [];
  var j: List<Int> = [];
  for a in 0 .. nc {
    j0.append(len(j));
    for z in 0 .. stride {
      var b = mbits[a * stride + z];
      while (b != u64(0)) {
        j.append(z * 64 + trailing_zeros(b));
        b = b & b - u64(1);
      }
    }
  }
  j0.append(len(j));
  let st = tags(fixed LinkDictionary, GRAMMAR);
  let n = tag_number(st, "definitions:", 0);
  let marks = Marks(bytes_of(the("left")), bytes_of(the("right")), bytes_of(the("suffix")), bytes_of(the("prefix")), bytes_of(the("middle")), words_as("quote"), words_as("bullet"));
  let spellings = the("spelling");
  return Tables(cupper, creach, len(uid), nc, stride, mbits, kind_of, kname, khead, j0, j, flags_of("empty", n), flags_of("common", n), flags_of("named", n), unwrap_or(get(cid, tag_value(st, "empty:")), -1), marks, list.collect(the("cut"), fn(c: String) => cut_from(c)), list.collect(spellings, fn(x: String) => scan_from(x)), list.collect(spellings, fn(x: String) => classes_from(x)));
}

// Of the `n` definitions, which are in a list.
private def flags_of(label: String, n: Int) -> List<Bool> {
  var out = list.collect(list.range(0, n), fn(k: Int) => false);
  for d in the(label) {
    out[number_of(d)] = true;
  }
  return out;
}

// A connector's name is its head mark (h or d, when it has one), its upper part, then its subscript.
private def head_mark(name: String) -> String {
  let b = bytes(name);
  if (len(b) > 1 && is_lower_byte(b[0]) && !is_lower_byte(b[1])) {
    return text([b[0]]);
  }
  return "";
}

private def unmarked(name: String) -> String {
  return after(name, head_mark(name));
}

private def template_from(name: String) -> Bytes {
  return bytes(tag_value(tags(fixed LinkDictionary, name), "template:"));
}

private def cut_from(name: String) -> Cut {
  let b = template_from(name);
  var at = 0;
  let from = number_at(b, inout at);
  let to = number_at(b, inout at);
  let places = number_at(b, inout at);
  var c = Cut(from, to, []);
  for s in 0 .. places {
    let set = numbers_from(b, 256, inout at);
    c.sets.append(list.collect(set, fn(x: Int) => x == 1));
  }
  return c;
}

private def scan_from(name: String) -> Scan {
  let b = template_from(name);
  var at = 0;
  let wide = number_at(b, inout at);
  let states = number_at(b, inout at);
  let groups = numbers_from(b, 256, inout at);
  let to = numbers_from(b, wide * states, inout at);
  let says = numbers_from(b, states, inout at);
  return Scan(wide, groups, list.collect(to, fn(x: Int) => x * wide), says);
}

private def classes_from(name: String) -> Map<Int, String> {
  var out: Map<Int, String> = [:];
  for l in match all (name) -[]-> () in fixed LinkDictionary {
    out[unwrap_or(txt.parse_int(l[1]), 0)] = after(l[2], "w:");
  }
  return out;
}

private def numbers_from(b: Bytes, n: Int, inout at: Int) -> List<Int> {
  var out: List<Int> = [];
  for i in 0 .. n {
    let x = number_at(b, inout at);
    out.append(x);
  }
  return out;
}
)conforma";
const char kLinks1[] = R"conforma(
private def zeros(n: Int) -> List<U64> {
  var xs: List<U64> = [];
  for i in 0 .. n {
    xs.append(u64(0));
  }
  return xs;
}

private def bit_set(inout bits: List<U64>, at: Int, i: Int) {
  bits[at + i / 64] = bits[at + i / 64] | u64(1) << u64(i % 64);
}

private def bit(bits: List<U64>, at: Int, i: Int) -> Bool {
  return bits[at + i / 64] >> u64(i % 64) & u64(1) != u64(0);
}

// --- the templates ----------------------------------------------------------------------------------------------------
// One lane of every definition whose template is open. Per definition how many states it has and where
// its links (`e0` to `e1`), its ends (`f0` to `f1`) and its connectors (`c0` to `c1`, each once) are;
// per link its two states and its connector as one number (`packed`), nearer links first, and its
// cost; per end its state, class and cost. `g0` is where a definition's states start in `go`, which has
// for each the right ends that lie on from it as bits (from a left state: those that go with a left end
// that lies on).
private struct Side {
  states: List<Int>,
  e0: List<Int>,
  e1: List<Int>,
  f0: List<Int>,
  f1: List<Int>,
  c0: List<Int>,
  c1: List<Int>,
  g0: List<Int>,
  link: List<Int>,
  cost: List<Int>,
  fstate: List<Int>,
  fclass: List<Int>,
  fcost: List<Int>,
  cs: List<Int>,
  go: List<U64>,
}

// The templates of the `count` definitions that are open. One is opened, read from the space into the lists of the two
// lanes and those below, when a word first needs it, and stays open (`open`; empty while none is). `numbers` are the
// numbers of the connectors by their names. `most` is the most states a lane
// has, and `wide` the 64-bit words of a set of a definition's right ends. Per definition, `a0` is where
// the rows of its left ends start; per row, `p0` is where its pairs start (right end `pb`, cost `pc`),
// up to where the next row's do, the same as bits in `pw`. Per definition, `r0` is where its right ends
// start, and per right end `rf0` where in the right lane's ends (`rf`) it is met.
private struct Templates {
  count: Int,
  numbers: Map<String, Int>,
  most: Int,
  wide: Int,
  open: List<Bool>,
  l: Side,
  r: Side,
  a0: List<Int>,
  p0: List<Int>,
  pb: List<Int>,
  pc: List<Int>,
  pw: List<U64>,
  r0: List<Int>,
  rf0: List<Int>,
  rf: List<Int>,
}

private def side(n: Int) -> Side {
  let none = nones(n);
  return Side(none, none, none, none, none, none, none, none, [], [], [], [], [], [], []);
}

private def nones(n: Int) -> List<Int> {
  var out: List<Int> = [];
  for i in 0 .. n {
    out.append(0);
  }
  return out;
}

private def all_open(tp: Templates, defs: List<Int>) -> Bool {
  for k in defs {
    if (len(tp.open) == 0 || !tp.open[k]) {
      return false;
    }
  }
  return true;
}

private def open_all(inout tp: Templates, defs: List<Int>) {
  if (len(tp.open) == 0) {
    let n = tp.count;
    for i in 0 .. n {
      tp.open.append(false);
    }
    tp.l = side(n);
    tp.r = side(n);
    tp.a0 = nones(n);
    tp.r0 = nones(n);
  }
  for k in defs {
    if (!tp.open[k]) {
      tp.open[k] = true;
      open_one(inout tp, k);
    }
  }
}

private def open_one(inout tp: Templates, k: Int) {
  let wide = tp.wide;
  let none = u64(0);
  let made = match all (def_name(k)) -[]-> () in fixed LinkDictionary;
  let numbers = tp.numbers;
  open_lane(made[0][2], k, wide, numbers, inout tp.l);
  open_lane(made[1][2], k, wide, numbers, inout tp.r);
  let b = template_from(made[2][2]);
  var at = 0;
  tp.a0[k] = len(tp.p0);
  let rows = number_at(b, inout at);
  for a in 0 .. rows + 1 {
    // the one after the last row has no pairs: it says where the last row's end
    let row = len(tp.p0) * wide;
    tp.p0.append(len(tp.pb));
    for z in 0 .. wide {
      tp.pw.append(none);
    }
    if (a < rows) {
      let pairs = number_at(b, inout at);
      for q in 0 .. pairs {
        let end = number_at(b, inout at);
        let cost = number_at(b, inout at);
        tp.pb.append(end);
        tp.pc.append(cost);
        bit_set(inout tp.pw, row, end);
      }
    }
  }
  // the right ends by their number
  tp.r0[k] = len(tp.rf0);
  var last = -1;
  for i in tp.r.f0[k] .. tp.r.f1[k] {
    last = max(last, tp.r.fclass[i]);
  }
  for end in 0 .. last + 1 {
    tp.rf0.append(len(tp.rf));
    for i in tp.r.f0[k] .. tp.r.f1[k] {
      if (tp.r.fclass[i] == end) {
        tp.rf.append(i);
      }
    }
  }
  tp.rf0.append(len(tp.rf));
  // the ends that lie on from each state
  for i in tp.l.f0[k] .. tp.l.f1[k] {
    let to = tp.l.g0[k] + tp.l.fstate[i] * wide;
    let row = (tp.a0[k] + tp.l.fclass[i]) * wide;
    for z in 0 .. wide {
      tp.l.go[to + z] = tp.l.go[to + z] | tp.pw[row + z];
    }
  }
  lies_on(inout tp.l, k, wide);
  for i in tp.r.f0[k] .. tp.r.f1[k] {
    let to = tp.r.g0[k] + tp.r.fstate[i] * wide;
    let end = tp.r.fclass[i];
    bit_set(inout tp.r.go, to, end);
  }
  lies_on(inout tp.r, k, wide);
}

private def open_lane(name: String, k: Int, wide: Int, numbers: Map<String, Int>, inout s: Side) {
  // (the names of connectors begin with "l:" or "r:")
  let connectors = list.collect(match all (name) -[]-> () in fixed LinkDictionary, fn(l: List<String>) => numbers[slice(l[2], 2, len(l[2]))]);
  let b = template_from(name);
  var at = 0;
  let states = number_at(b, inout at);
  s.states[k] = states;
  s.e0[k] = len(s.link);
  s.c0[k] = len(s.cs);
  let links = number_at(b, inout at);
  var from = 0;
  for i in 0 .. links {
    let step = number_at(b, inout at);
    from += step;
    let over = number_at(b, inout at);
    let to = from + over;
    let place = number_at(b, inout at);
    let con = connectors[place];
    let cost = number_at(b, inout at);
    s.link.append(packed(from, to, con));
    s.cost.append(cost);
    var seen = false;
    for j in s.c0[k] .. len(s.cs) {
      seen = seen || s.cs[j] == con;
    }
    if (!seen) {
      s.cs.append(con);
    }
  }
  s.e1[k] = len(s.link);
  s.c1[k] = len(s.cs);
  s.f0[k] = len(s.fstate);
  let ends = number_at(b, inout at);
  for i in 0 .. ends {
    let state0 = number_at(b, inout at);
    let class = number_at(b, inout at);
    let cost = number_at(b, inout at);
    s.fstate.append(state0);
    s.fclass.append(class);
    s.fcost.append(cost);
  }
  s.f1[k] = len(s.fstate);
  s.g0[k] = len(s.go);
  let none = u64(0);
  for i in 0 .. states * wide {
    s.go.append(none);
  }
}

// The templates of the grammar, none open.
private def templates_from_space(connectors: List<String>) -> Templates {
  let st = tags(fixed LinkDictionary, GRAMMAR);
  var numbers: Map<String, Int> = [:];
  for c in 0 .. len(connectors) {
    numbers[connectors[c]] = c;
  }
  return Templates(tag_number(st, "definitions:", 0), numbers, tag_number(st, "states:", 1), (tag_number(st, "ends:", 1) + 63) / 64, [], side(0), side(0), [], [], [], [], [], [], [], []);
}

// What lies on from a state lies on from those that lead to it.
private def lies_on(inout s: Side, k: Int, wide: Int) {
  var i = s.e1[k] - 1;
  while (i >= s.e0[k]) {
    let to = s.g0[k] + link_to(s.link[i]) * wide;
    let from = s.g0[k] + link_from(s.link[i]) * wide;
    for z in 0 .. wide {
      s.go[from + z] = s.go[from + z] | s.go[to + z];
    }
    i -= 1;
  }
}

// --- the rules of a clause --------------------------------------------------------------------------------------------
// The knowledge file says what the links of a clause must hold (one of its rules: a link of this
// name needs one of those in its clause) and may not hold (a link of this name bars those), which
// links start a clause, which must lie on a loop, and which clauses may not link back past where
// they start.
//
// Per link (its number in the tables' `kname`): the rules it is the trigger of and those it meets,
// and what it does to clauses. `start`: 0 nothing; 1 the right word starts a clause; 2 a clause
// that holds the left word too; 3 the left word starts one that lies between the two; 4 the left
// word's side is the clause. Per rule, `bars` says whether it bars (else it needs). Per connector,
// `rtrig` and `ltrig` are the rules its links can be the trigger of, as a right one and as a left
// one: bits, `wide` words of 64 each.
private struct RuleBook {
  bars: List<Bool>,
  trig: List<List<Int>>,
  meets: List<List<Int>>,
  start: List<Int>,
  inside: List<Bool>,
  ignored: List<Bool>,
  cycle: List<Bool>,
  bounded: List<Bool>,
  wide: Int,
  rtrig: List<U64>,
  ltrig: List<U64>,
}

// Whether a link's name is one a pattern of the knowledge file names: the same upper-case part, and the pattern's
// subscript letter by letter, where '#' stands for any letter and a name's missing letter is '*'.
private def pattern_is(pattern: String, name: String) -> Bool {
  let p = bytes(pattern);
  let q = bytes(name);
  let n = len(bytes(upper_part(pattern)));
  if (upper_part(pattern) != upper_part(name)) {
    return false;
  }
  for i in n .. len(p) {
    var c: U8 = 42;
    if (i < len(q)) {
      c = q[i];
    }
    if (p[i] != 35 && p[i] != c) {
      return false;
    }
  }
  return true;
}

private def any_is(ps: List<String>, from: Int, name: String) -> Bool {
  for i in from .. len(ps) {
    if (pattern_is(ps[i], name)) {
      return true;
    }
  }
  return false;
}

private def rules_from_space(t: Tables) -> RuleBook {
  var rules: List<List<String>> = [];
  var bars: List<Bool> = [];
  var sets: Map<String, List<String>> = [:];
  for q in the("rule") {
    let x = txt.split(tag_value(tags(fixed LinkDictionary, q), "rule:"), " ");
    if (x[0] == "needs" || x[0] == "bars") {
      rules.append(x);
      bars.append(x[0] == "bars");
    } else {
      sets[x[0]] = x;
    }
  }
  let wide = (len(rules) + 63) / 64;
  var b = RuleBook(bars, [], [], [], [], [], [], [], wide, zeros(t.nc * wide), zeros(t.nc * wide));
  let starts = ["starts", "holds", "between", "left"];
  let types = unwrap_or(get(sets, "types"), []);
  let bounded = unwrap_or(get(sets, "bounded"), []);
  // the rules that name each kind of link
  var naming: Map<String, List<Int>> = [:];
  for r in 0 .. len(rules) {
    for x in slice(rules[r], 1, len(rules[r])) {
      let u = upper_part(x);
      var rs = unwrap_or(get(naming, u), []);
      if (len(rs) == 0 || rs[len(rs) - 1] != r) {
        rs.append(r);
        naming[u] = rs;
      }
    }
  }
  for name in t.kname {
    var trig: List<Int> = [];
    var meets: List<Int> = [];
    for r in unwrap_or(get(naming, upper_part(name)), []) {
      if (pattern_is(rules[r][1], name)) {
        trig.append(r);
      }
      if (any_is(rules[r], 2, name)) {
        meets.append(r);
      }
    }
    b.trig.append(trig);
    b.meets.append(meets);
    var start = 0;
    for i in 0 .. len(starts) {
      if (start == 0 && any_is(unwrap_or(get(sets, starts[i]), []), 1, name)) {
        start = i + 1;
      }
    }
    b.start.append(start);
    b.inside.append(any_is(unwrap_or(get(sets, "inside"), []), 1, name));
    b.ignored.append(any_is(unwrap_or(get(sets, "ignored"), []), 1, name));
    b.cycle.append(any_is(unwrap_or(get(sets, "loop"), []), 1, name));
    // the type of the clause a link starts is that of the first pattern that names it
    var type_of = "";
    var i = 1;
    while (i + 1 < len(types) && type_of == "") {
      if (pattern_is(types[i], name)) {
        type_of = types[i + 1];
      }
      i += 2;
    }
    b.bounded.append(type_of != "" && list.contains(slice(bounded, 1, len(bounded)), type_of));
  }
  for ca in 0 .. t.nc {
    for i in t.j0[ca] .. t.j0[ca + 1] {
      for x in b.trig[value(t.kind_of, ca * t.nc + t.j[i])] {
        bit_set(inout b.rtrig, ca * wide, x);
        bit_set(inout b.ltrig, t.j[i] * wide, x);
      }
    }
  }
  return b;
}

private def value(t: Table, k: Int) -> Int {
  return t.vals[slot(t, k + 1)];
}

// A table from regions to numbers: open addressing, keys never 0 (a region's right end is past its left one). A key's place is
// the top bits of its product, `shift` of them left out: only those have something of every bit of the key.
private struct Table {
  keys: List<Int>,
  vals: List<Int>,
  size: Int,
  mask: Int,
  shift: U64,
}

private def table(bits: Int) -> Table {
  var keys: List<Int> = [];
  var vals: List<Int> = [];
  for i in 0 .. 1 << bits {
    keys.append(0);
    vals.append(0);
  }
  return Table(keys, vals, 0, (1 << bits) - 1, u64(64 - bits));
}

private def slot(t: Table, k: Int) -> Int {
  var i = int(u64(k) * 0x9E3779B97F4A7C15 >> t.shift);
  while (t.keys[i] != 0 && t.keys[i] != k) {
    i = i + 1 & t.mask;
  }
  return i;
}

private def put(inout t: Table, k: Int, v: Int) {
  if ((t.size + 1) * 2 > t.mask + 1) {
    let old_keys = t.keys;
    let old_vals = t.vals;
    var bits = 0;
    while (1 << bits < (t.mask + 1) * 2) {
      bits += 1;
    }
    t = table(bits);
    for i in 0 .. len(old_keys) {
      if (old_keys[i] != 0) {
        let at = slot(t, old_keys[i]);
        t.keys[at] = old_keys[i];
        t.vals[at] = old_vals[i];
        t.size += 1;
      }
    }
  }
  let at = slot(t, k);
  if (t.keys[at] == 0) {
    t.size += 1;
  }
  t.keys[at] = k;
  t.vals[at] = v;
}

// --- the words of a sentence and their entries -----------------------------------------------------------------------
private struct LinkToken {
  form: String,
  start: Int,
  end: Int,
}

private struct PWord {
  form: String,
  start: Int,
  end: Int,
  guessed: Bool,
}

// Words with their entries, each word's by their numbers: `entries` as they read the word, `defs` their definitions.
private struct Words {
  words: List<PWord>,
  went: List<List<Int>>,
  entries: List<LinkForm>,
  defs: List<Int>,
  index: Table,
}

// A reading of a word, and its definition's number.
private struct Look {
  entry: String,
  stem: String,
  ending: String,
  formula: Int,
}

private def no_words() -> Words {
  return Words([], [], [], [], table(7));
}

private def walled(words: List<PWord>) -> Bool {
  return words[0].form == "LEFT-WALL" && words[0].start == words[0].end;
}

private def imin(a: Int, b: Int) -> Int {
  if (a < b) {
    return a;
  }
  return b;
}

private def imax(a: Int, b: Int) -> Int {
  if (a > b) {
    return a;
  }
  return b;
}

// --- words and their entries -----------------------------------------------------------------------------------------
private def lower_ascii(s: String) -> String {
  var b = bytes(s);
  for i in 0 .. len(b) {
    if (b[i] >= 65 && b[i] <= 90) {
      b[i] = b[i] + 32;
    }
  }
  return text(b);
}

// --- a word looked up in the space -----------------------------------------------------------------------------------
// The patterns a stem fills.
private kept def patterns_of(stem: String) -> List<String> {
  return list.collect(match all ("s:" + stem) -["fills"]-> () in fixed LinkDictionary, fn(l: List<String>) => after(l[2], "p:"));
}

// The forms of the stems of a pattern.
private kept def forms_of(pattern: String) -> List<DForm> {
  var out: List<DForm> = [];
  for l in match all ("p:" + pattern) -[]-> () in fixed LinkDictionary {
    if (l[1] == "last") {
      continue;
    }
    let at = unwrap_or(txt.find_text(l[1], " "), -1);
    out.append(DForm(slice(l[1], at + 1, len(l[1])), number_of(l[2]), slice(l[1], 0, max(at, 0))));
  }
  return out;
}

// What the last word of a phrase of a pattern is read as, of two words, of three, ..
private def last_of(pattern: String) -> List<Int> {
  return list.collect(match all ("p:" + pattern) -["last"]-> () in fixed LinkDictionary, fn(l: List<String>) => number_of(l[2]));
}

// The forms of a stem in a pattern that no ending makes.
private def written_out(stem: String, pattern: String, ending: String) -> List<String> {
  var out: List<String> = [];
  for l in match all ("s:" + stem) -[ending]-> () in fixed LinkDictionary {
    if (l[2] == "p:" + pattern) {
      out.append(stem);
    }
  }
  return list.concat(out, list.collect(match all ("s:" + stem) <-[pattern + " " + ending]- () in fixed LinkDictionary, fn(l: List<String>) => after(l[2], "s:")));
}

private def begins(b: Bytes, head: Bytes) -> Bool {
  return len(b) >= len(head) && slice(b, 0, len(head)) == head;
}

private def ends(b: Bytes, tail: Bytes) -> Bool {
  return len(b) >= len(tail) && slice(b, len(b) - len(tail), len(b)) == tail;
}

// What an ending makes of a stem, by the first of its rules that fits it; nothing where none does.
private def form_by(e: Ending, vowels: Bytes, stem: Bytes) -> Bytes {
  for r in e.rules {
    let kept = len(stem) - len(r.left);
    let n = len(r.before);
    if (kept < n || !ends(stem, r.left) || r.whole && kept != n) {
      continue;
    }
    var fits = true;
    for i in 0 .. n {
      fits = fits && (r.before[i] == 63 || !list.contains(vowels, stem[kept - n + i]));
    }
    if (fits) {
      return list.concat(slice(stem, 0, kept), r.right);
    }
  }
  return [];
}

// The readings of a word as written, in the order of the grammar: none when it has it not.
private kept def looked_up(word: String) -> List<Look> {
  var out: List<Look> = [];
  for l in match all ("w:" + word) -[]-> () in fixed LinkDictionary {
    if (!txt.starts_with(l[2], "d:")) {
      continue;
    }
    if (txt.starts_with(l[1], "=")) {
      out.append(Look(after(l[1], "="), word, "", number_of(l[2])));
    } else {
      out.append(Look(word + l[1], word, "", number_of(l[2])));
    }
  }
  // as a stem, then as a form of one that no ending makes
  let own = match all ("s:" + word) -[]-> () in fixed LinkDictionary;
  for l in own {
    if (l[1] == "fills") {
      for f in forms_of(after(l[2], "p:")) {
        if (f.ending == "") {
          out.append(Look(word + f.adds, word, "", f.formula));
        }
      }
    }
  }
  for l in own {
    if (l[1] == "fills" || l[1] == "begins with") {
      continue;
    }
    // ("noun many" to its stem, or "many" to the pattern where it is spelled as its stem is)
    let itself = txt.starts_with(l[2], "p:");
    let two = match (itself) {
      true => [after(l[2], "p:"), l[1]],
      false => txt.split(l[1], " "),
    };
    let stem = match (itself) {
      true => word,
      false => after(l[2], "s:"),
    };
    for f in forms_of(two[0]) {
      if (f.ending == two[1]) {
        out.append(Look(word + f.adds, stem, f.ending, f.formula));
      }
    }
  }
  // by each ending: back to the stem each of its rules would have made the word of
  let w = bytes(word);
  for e in endings_of(text(slice(w, max(0, len(w) - longest()), len(w)))) {
    var said: List<Bytes> = [];
    for r in e.rules {
      if (!ends(w, r.right)) {
        continue;
      }
      let stem = list.concat(slice(w, 0, len(w) - len(r.right)), r.left);
      if (list.contains(said, stem)) {
        continue;
      }
      said.append(stem);
      let name = text(stem);
      let patterns = patterns_of(name);
      if (len(patterns) == 0 || form_by(e, vowels(), stem) != w) {
        continue;
      }
      for p in patterns {
        for f in forms_of(p) {
          if (f.ending == e.name && len(written_out(name, p, e.name)) == 0) {
            out.append(Look(word + f.adds, name, e.name, f.formula));
          }
        }
      }
    }
  }
  return out;
}

// The readings of a word class ("<CAPITALIZED-WORDS>"), or of an unknown word, as those of `form`: it is its own stem.
private def looked_up_as(class: String, form: String) -> List<Look> {
  return list.collect(looked_up(class), fn(x: Look) => Look(x.entry, form, "", x.formula));
}

// The class a word the grammar does not have is of, by its spelling; "" when it is of none.
private def class_of(t: Tables, word: String) -> String {
  let b = bytes(word);
  for i in 0 .. len(t.scans) {
    let x = t.scans[i];
    var at = 0;
    for c in b {
      at = x.table[at + x.groups[int(c)]];
    }
    let says = x.says[at / x.wide];
    if (says >= 0) {
      return t.classes[i][says];
    }
  }
  return "";
}

// The phrases of the words that begin with a word: every word of one but the last links to the next alone.
private def phrases_with(word: String) -> List<Phrase> {
  var out: List<Phrase> = [];
  for l in match all ("s:" + word) <-["begins with"]- () in fixed LinkDictionary {
    let stem = after(l[2], "s:");
    let words = txt.split(stem, "_");
    let n = len(words);
    let inner = the("phrase");
    for p in patterns_of(stem) {
      var looks: List<Look> = [];
      for k in 0 .. n - 1 {
        looks.append(Look(words[k] + ".I", words[k], "", number_of(inner[k])));
      }
      looks.append(Look(stem + forms_of(p)[0].adds, stem, "", last_of(p)[n - 2]));
      out.append(Phrase(words, looks));
    }
  }
  return out;
}

// --- a text cut into words -------------------------------------------------------------------------------------------
private def is_space(b: U8) -> Bool {
  return b == 32 || b >= 9 && b <= 13;
}

// A token after which a sentence may end: one made of full stops, question and exclamation marks and ellipses.
private def ends_sentence(b: Bytes) -> Bool {
  var i = 0;
  while (i < len(b)) {
    if (b[i] == 46 || b[i] == 63 || b[i] == 33) {
      i += 1;
    } else if (i + 3 <= len(b) && list.contains(["…", "。"], text(slice(b, i, i + 3)))) {
      i += 3;
    } else {
      return false;
    }
  }
  return len(b) > 0;
}

// A token that closes what a sentence's end may be inside of: quotes and brackets.
private def a_closing_mark(form: String) -> Bool {
  return list.contains([")", "]", "}", "\"", "'", "”", "’", "»", "''"], form);
}

// A token a sentence may begin with: a capital letter or a digit first, an opening quote or bracket, or a letter outside ASCII.
private def may_begin(form: String) -> Bool {
  let c = bytes(form)[0];
  return is_upper_byte(c) || c >= 48 && c <= 57 || c >= 128 || list.contains([34, 39, 40, 91], int(c));
}

// Is this a word the grammar reads as it is, with nothing to cut off?
private def known(t: Tables, b: Bytes) -> Bool {
  let word = text(b);
  return len(looked_up(word)) > 0 || is_upper_byte(b[0]) && len(looked_up(lower_ascii(word))) > 0 || class_of(t, word) != "";
}

// The first of these marks that stands at a place of a word, with a letter after it; its length, 0 where none does.
private def mark_at(marks: List<Bytes>, b: Bytes, at: Int) -> Int {
  for m in marks {
    if (at + len(m) < len(b) && slice(b, at, at + len(m)) == m) {
      return len(m);
    }
  }
  return 0;
}

private def mark_before_end(marks: List<Bytes>, b: Bytes) -> Int {
  for m in marks {
    if (len(b) > len(m) && ends(b, m)) {
      return len(m);
    }
  }
  return 0;
}

// Where a mark told by what stands around it is found first: where its places begin; -1 when it is not there.
private def cut_at(c: Cut, b: Bytes) -> Int {
  for i in 0 .. len(b) - len(c.sets) + 1 {
    var fits = true;
    for k in 0 .. len(c.sets) {
      fits = fits && c.sets[k][int(b[i + k])];
    }
    if (fits) {
      return i;
    }
  }
  return -1;
}

// The tokens of one run of characters without spaces, by the places they end: marks in its middle cut it, then those told
// by what stands around them, and then marks come off the ends of each part until the rest is a word the grammar reads.
private def cut_up(t: Tables, chunk: Bytes) -> List<Int> {
  var ends_at: List<Int> = [];
  var from = 0;
  if (!known(t, chunk)) {
    var i = 1;
    while (i + 1 < len(chunk)) {
      let n = mark_at(t.marks.middle, chunk, i);
      if (n == 0) {
        i += 1;
        continue;
      }
      if (i > from) {
        ends_at.append(i);
      }
      ends_at.append(i + n);
      from = i + n;
      i = from + 1;
    }
  }
  if (from < len(chunk)) {
    ends_at.append(len(chunk));
  }
  for c in t.cuts {
    var next: List<Int> = [];
    var at = 0;
    for end in ends_at {
      var cutting = true;
      while (cutting) {
        let rest = slice(chunk, at, end);
        let found = cut_at(c, rest);
        cutting = found >= 0 && found + c.from > 0 && found + c.to < len(rest) && !known(t, rest);
        if (cutting) {
          next.append(at + found + c.from);
          next.append(at + found + c.to);
          at += found + c.to;
        }
      }
      next.append(end);
      at = end;
    }
    ends_at = next;
  }
  var out: List<Int> = [];
  var at = 0;
  for end in ends_at {
    var a = at;
    var b = end;
    var off: List<Int> = [];
    var cutting = true;
    while (cutting && !known(t, slice(chunk, a, b))) {
      let rest = slice(chunk, a, b);
      var front = mark_at(t.marks.left, rest, 0);
      var back = 0;
      if (front == 0) {
        back = mark_before_end(t.marks.right, rest);
      }
      if (front == 0 && back == 0) {
        back = mark_before_end(t.marks.suffix, rest);
      }
      if (front == 0 && back == 0) {
        front = mark_at(t.marks.prefix, rest, 0);
      }
      cutting = front + back > 0;
      if (front > 0) {
        a += front;
        out.append(a);
      }
      if (back > 0) {
        off.append(b);
        b -= back;
      }
    }
    out.append(b);
    for i in 0 .. len(off) {
      out.append(off[len(off) - 1 - i]);
    }
    at = end;
  }
  return out;
}

// The sentences of a text as tokens: a line ends a sentence, and so does a token that ends one (with the
// closing marks after it) when what follows may begin one, but for the full stop of an initial.
private def sentences_of(t: Tables, whole: String) -> List<List<LinkToken>> {
  let b = bytes(whole);
  var out: List<List<LinkToken>> = [];
  var cuts: Map<String, List<Int>> = [:];
  var toks: List<LinkToken> = [];
  var i = 0;
  while (i < len(b)) {
    if (b[i] == 10) {
      add_sentences(toks, inout out);
      toks = [];
    }
    let gap = space_at(b, i);
    if (gap > 0) {
      i += gap;
      continue;
    }
    let from = i;
    while (i < len(b) && space_at(b, i) == 0) {
      i += 1;
    }
    let chunk = slice(b, from, i);
    let form = text(chunk);
    if (!has(cuts, form)) {
      cuts[form] = cut_up(t, chunk);
    }
    var at = 0;
    for end in cuts[form] {
      toks.append(LinkToken(text(slice(chunk, at, end)), from + at, from + end));
      at = end;
    }
  }
  add_sentences(toks, inout out);
  return out;
}

// How many bytes a space at a place of a text takes, 0 where there is none; one that does not break a line is a space.
private def space_at(b: Bytes, i: Int) -> Int {
  if (is_space(b[i])) {
    return 1;
  }
  if (b[i] == 194 && i + 1 < len(b) && b[i + 1] == 160) {
    return 2;
  }
  return 0;
}

private def add_sentences(toks: List<LinkToken>, inout out: List<List<LinkToken>>) {
  var from = 0;
  var k = 0;
  while (k < len(toks)) {
    if (!ends_sentence(bytes(toks[k].form))) {
      k += 1;
      continue;
    }
    var j = k + 1;
    while (j < len(toks) && a_closing_mark(toks[j].form)) {
      j += 1;
    }
    let initial = k > 0 && toks[k].form == "." && len(bytes(toks[k - 1].form)) == 1 && is_upper_byte(bytes(toks[k - 1].form)[0]);
    if ((j == len(toks) || may_begin(toks[j].form)) && !initial) {
      out.append(slice(toks, from, j));
      from = j;
    }
    k = j;
  }
  if (from < len(toks)) {
    out.append(slice(toks, from, len(toks)));
  }
}

private def any_flag(flags: List<Bool>, looked: List<Look>) -> Bool {
  for x in looked {
    if (flags[x.formula]) {
      return true;
    }
  }
  return false;
}

// What a reader has met: `words` the words as written, and `first` those written with a capital where
// that is a convention, each with the numbers of its readings in `looks`; `walls` the left and the right
// wall (none looked up yet: empty).
private struct Met {
  words: Map<String, MetWord>,
  first: Map<String, MetWord>,
  walls: List<MetWord>,
  looks: List<Look>,
}

private struct MetWord {
  looks: List<Int>,
  guessed: Bool,
  phrases: List<MetPhrase>,
}

// A phrase of the words that begins with a word: its words, and the number of the reading each has in it.
private struct MetPhrase {
  words: List<String>,
  looks: List<Int>,
}

// A phrase as it is looked up: its words, and the reading of each.
private struct Phrase {
  words: List<String>,
  looks: List<Look>,
}

// The most words a reader keeps: one that has more starts anew with the next texts it meets.
private const MOST_MET: Int = 32768;

private def none_met() -> Met {
  return Met([:], [:], [], []);
}

// A word to look up, and whether a capital is a convention where it stands.
private struct Written {
  form: String,
  first: Bool,
}

// The words of a run of tokens as they are looked up: whether a capital is a convention where each stands
// is asked of those alone that begin with one (`opens`: it is where the run begins).
private def written(t: Tables, toks: List<LinkToken>, opens: Bool) -> List<Written> {
  var out: List<Written> = [];
  var before = "";
  var first = opens;
  for tk in toks {
    let b = bytes(tk.form);
    let capital = len(b) > 0 && b[0] >= 65 && b[0] <= 90;
    let conventional = capital && (first || before == ":" || before == "." || before == "..." || before == "…" || before == "?" || before == "!" || before == "？" || before == "！" || list.contains(t.marks.bullets, before) || list.contains(t.marks.quotes, before));
    out.append(Written(tk.form, conventional));
    before = tk.form;
    first = false;
  }
  return out;
}

private def has_met(m: Met, w: Written) -> Bool {
  if (w.first) {
    return has(m.first, w.form);
  }
  return has(m.words, w.form);
}

// The words of the runs that the reader has not met, each once.
private def unmet(r: LinkReader, runs: List<Run>) -> List<Written> {
  var out: List<Written> = [];
  var words: Map<String, Bool> = [:];
  var first: Map<String, Bool> = [:];
  for run in runs {
    for w in run.words {
      if (has_met(r.met, w) || w.first && has(first, w.form) || !w.first && has(words, w.form)) {
        continue;
      }
      if (w.first) {
        first[w.form] = true;
      } else {
        words[w.form] = true;
      }
      out.append(w);
    }
  }
  return out;
}

// A word looked up.
private struct Found {
  word: Written,
  looks: List<Look>,
  guessed: Bool,
  phrases: List<Phrase>,
}

private def unmet_in(r: LinkReader, text: String) -> List<Found> {
  return list.collect(unmet(r, runs_of(r, text)), fn(w: Written) => found(r.tables, w));
}

// A reader that has met too many words starts anew; the walls are looked up first.
private def make_room(inout r: LinkReader) {
  if (len(r.met.words) + len(r.met.first) > MOST_MET) {
    r.met = none_met();
  }
  if (len(r.met.walls) == 0) {
    for form in ["LEFT-WALL", "RIGHT-WALL"] {
      let looks = looked_up(form);
      let ids = numbered_once(inout r, looks);
      r.met.walls.append(MetWord(ids, false, []));
    }
  }
}

// The words found, kept, and their templates opened.
private def learn(inout r: LinkReader, new: List<Found>) {
  for x in new {
    if (has_met(r.met, x.word)) {
      continue;
    }
    let ids = numbered_once(inout r, x.looks);
    // (two phrases that begin alike read their first words alike: each reading once)
    let from = len(r.met.looks);
    var phrases: List<MetPhrase> = [];
    for p in x.phrases {
      var its: List<Int> = [];
      for l in p.looks {
        let i = numbered_from(inout r, from, l);
        its.append(i);
      }
      phrases.append(MetPhrase(p.words, its));
    }
    if (x.word.first) {
      r.met.first[x.word.form] = MetWord(ids, x.guessed, phrases);
    } else {
      r.met.words[x.word.form] = MetWord(ids, x.guessed, phrases);
    }
  }
}

// A reader that has met these words too.
private def having_met(reader: LinkReader, new: List<Written>) -> LinkReader {
  var r = reader;
  if (len(r.met.walls) == 0) {
    make_room(inout r);
  }
  learn(inout r, list.collect(new, fn(w: Written) => found(reader.tables, w)));
  return r;
}

// A word's readings by their numbers, each once, their templates open.
private def numbered_once(inout r: LinkReader, looks: List<Look>) -> List<Int> {
  let from = len(r.met.looks);
  for l in looks {
    let i = numbered_from(inout r, from, l);
  }
  return list.range(from, len(r.met.looks));
}

// The number of a reading among those from number `from` on; one that is not there is put there, its template open.
private def numbered_from(inout r: LinkReader, from: Int, l: Look) -> Int {
  for i in from .. len(r.met.looks) {
    if (r.met.looks[i] == l) {
      return i;
    }
  }
  r.met.looks.append(l);
  open_all(inout r.templates, [l.formula]);
  return len(r.met.looks) - 1;
}

// The phrases of the words that begin with a word.
private def phrases_from(w: Written) -> List<Phrase> {
  let own = phrases_with(w.form);
  if (!w.first) {
    return own;
  }
  return list.concat(own, phrases_with(lower_ascii(w.form)));
}

// A word's readings, as the dictionary gives them: one written with a capital where capitals are a
// convention is also read as its lower-case word, and a word not in the dictionary by its class, else
// as an unknown word.
private def found(t: Tables, w: Written) -> Found {
  var looked = looked_up(w.form);
  let known = len(looked) > 0;
  if (w.first) {
    let small = looked_up(lower_ascii(w.form));
    if (len(small) > 0) {
      for l in small {
        looked.append(l);
      }
      if (!known) {
        let c = class_of(t, w.form);
        if (c != "") {
          let named = looked_up_as(c, w.form);
          if (any_flag(t.common, small) || any_flag(t.named, named)) {
            for l in named {
              looked.append(l);
            }
          }
        }
      }
    }
  }
  let phrases = phrases_from(w);
  if (len(looked) > 0) {
    return Found(w, looked, false, phrases);
  }
  let c = class_of(t, w.form);
  if (c != "") {
    looked = looked_up_as(c, w.form);
  }
  if (len(looked) == 0) {
    looked = looked_up_as("<UNKNOWN-WORD>", w.form);
  }
  return Found(w, looked, len(looked) > 0, phrases);
}

// A wall of a sentence (0: the left one, 1: the right one), where the dictionary has one.
private def add_wall(r: LinkReader, which: Int, at: Int, inout x: Words) {
  let there = r.met.walls[which];
  if (len(there.looks) > 0) {
    x.words.append(PWord(match (which) {
      0 => "LEFT-WALL",
      _ => "RIGHT-WALL",
    }, at, at, false));
    let got = numbered_in(r.met, there.looks, inout x);
    x.went.append(got);
  }
}

private def words_of(r: LinkReader, run: Run) -> Words {
  var x = no_words();
  add_words(r, run, inout x);
  return x;
}

// The words of a run, each with its entries, as the reader has met them.
private def add_words(r: LinkReader, run: Run, inout x: Words) {
  // what the words are read as in the phrases that stand here
  var here: List<List<Int>> = [];
  for w in run.words {
    here.append([]);
  }
  for i in 0 .. len(run.words) {
    let w = run.words[i];
    let there = match (w.first) {
      true => r.met.first[w.form],
      false => r.met.words[w.form],
    };
    for p in there.phrases {
      let n = len(p.words);
      if (i + n > len(run.words)) {
        continue;
      }
      var stands = true;
      for k in 1 .. n {
        stands = stands && run.words[i + k].form == p.words[k];
      }
      if (stands) {
        for k in 0 .. n {
          if (!list.contains(here[i + k], p.looks[k])) {
            here[i + k].append(p.looks[k]);
          }
        }
      }
    }
    x.words.append(PWord(w.form, run.toks[i].start, run.toks[i].end, there.guessed));
    let got = numbered_in(r.met, list.concat(there.looks, here[i]), inout x);
    x.went.append(got);
  }
}

// The sentence's numbers of a word's entries, in order: each reading is numbered where the sentence first has it.
private def numbered_in(m: Met, looks: List<Int>, inout x: Words) -> List<Int> {
  var out: List<Int> = [];
  for i in looks {
    let at = slot(x.index, i + 1);
    if (x.index.keys[at] != 0) {
      out.append(x.index.vals[at]);
      continue;
    }
    let l = m.looks[i];
    let n = len(x.entries);
    out.append(n);
    put(inout x.index, i + 1, n);
    x.entries.append(LinkForm(l.entry, l.stem, l.ending));
    x.defs.append(l.formula);
  }
  list.sort(inout out);
  return out;
}

// --- the links that some other word could take -----------------------------------------------------------------------
// One side of every word of a sentence: its states numbered apart (state 0: no link made yet), and its edges grouped by
// the state they lead to.
// `deep` is the least number of links nearer than each edge's.
private struct Half {
  s0: List<Int>,
  in0: List<Int>,
  from: List<Int>,
  con: List<Int>,
  cost: List<Int>,
  deep: List<Int>,
  to: List<Int>,
}

// The ways a word's two sides end together: per word a list of (left state, right state, cost, entry).
// Per word, `e0` is where its entries that are left start: the definition `ek`, the first left and
// right state, and `ee`, whether its next word may be empty. Per left and right state, `le` and
// `re` are its entry (as `ek`; -1: state 0, which all share), `lt` and `rt` its state in its
// definition (a right state 0 of an entry: after the empty connector).
private struct Sent {
  n: Int,
  l: Half,
  r: Half,
  w0: List<Int>,
  wu: List<Int>,
  wv: List<Int>,
  wc: List<Int>,
  we: List<Int>,
  e0: List<Int>,
  ek: List<Int>,
  ee: List<Int>,
  le: List<Int>,
  lt: List<Int>,
  re: List<Int>,
  rt: List<Int>,
}

private def half() -> Half {
  return Half([], [], [], [], [], [], []);
}

// The links still alive on one side of a sentence's words, in the order of their templates (nearer links first): each
// as its two states and its connector (`link`, as `packed` puts them), and its cost and the least number of links
// nearer than it (`cd`: cost * FIELD + number).
private struct Alive {
  link: List<Int>,
  cd: List<Int>,
}

// What is left of one entry of one word: where its live links start and end, left and right.
private struct Live {
  e: Int,
  k: Int,
  l0: Int,
  l1: Int,
  r0: Int,
  r1: Int,
  dead: Bool,
}

// How often a sentence's links are gone over: what is left after that is found out by the tables.
private const ROUNDS: Int = 12;

// Room for one template at a time: which states are reached, over how many links at least, and which lead to an end.
private struct Room {
  met: List<Int>,
  deep: List<Int>,
  good: List<Int>,
  turn: Int,
}

// The connectors on one side of a sentence's words, as sets of words, `wide` 64-bit words each: `has`, the words that
// have one alive; `to`, those with one that joins it. For the word looked at (`mark`) `far` says how far off the farthest
// word lies that a connector may link to (0: none), worked out when it is asked for (`at`). `lost` and `moved`: the round
// in which a connector's `has` and its `to` last changed. `used`: the connectors there are; `cons`, from `c0` to `c1` per
// word: those of each word; `seen`: the word a connector was last met in.
private struct Reach {
  right: Bool,
  n: Int,
  wide: Int,
  has: List<U64>,
  to: List<U64>,
  far: List<Int>,
  at: List<Int>,
  lost: List<Int>,
  moved: List<Int>,
  seen: List<Int>,
  used: List<Int>,
  cons: List<Int>,
  c0: List<Int>,
  c1: List<Int>,
}

private def reach_of(right: Bool, n: Int, nc: Int) -> Reach {
  let wide = (n + 63) / 64;
  var o = Reach(right, n, wide, zeros(nc * wide), zeros(nc * wide), [], [], [], [], [], [], [], [], []);
  for i in 0 .. nc {
    o.far.append(0);
    o.at.append(-1);
    o.lost.append(-1);
    o.moved.append(-1);
    o.seen.append(-1);
  }
  return o;
}

private def brings(inout x: Reach, c: Int, w: Int) {
  let i = c * x.wide + w / 64;
  if (x.has[i] == u64(0)) {
    x.used.append(c);
  }
  x.has[i] = x.has[i] | u64(1) << u64(w % 64);
}

// The words that the connectors of `x` may link to, from those that have the others: what changed in round `round`.
private def look_across(t: Tables, other: Reach, round: Int, inout x: Reach) {
  for c in x.used {
    var again = round == 0;
    if (!again) {
      for q in t.j0[c] .. t.j0[c + 1] {
        if (other.lost[t.j[q]] == round) {
          again = true;
        }
      }
    }
    if (again) {
      for z in 0 .. x.wide {
        var b = u64(0);
        for q in t.j0[c] .. t.j0[c + 1] {
          b = b | other.has[t.j[q] * x.wide + z];
        }
        if (x.to[c * x.wide + z] != b) {
          x.to[c * x.wide + z] = b;
          x.moved[c] = round;
        }
      }
    }
  }
}

private def far_of(t: Tables, w: Int, mark: Int, c: Int, inout x: Reach) -> Int {
  if (x.at[c] != mark) {
    x.at[c] = mark;
    if (x.right) {
      x.far[c] = far_right(x.to, c * x.wide, w, t.creach[c], x.n);
    } else {
      x.far[c] = far_left(x.to, c * x.wide, w, t.creach[c]);
    }
  }
  return x.far[c];
}

// A link's two states and its connector as one number.
private const FIELD: Int = 1048576;

private def packed(from: Int, to: Int, con: Int) -> Int {
  return (con * FIELD + to) * FIELD + from;
}

private def link_from(k: Int) -> Int {
  return k & FIELD - 1;
}

private def link_to(k: Int) -> Int {
  return k >> 20 & FIELD - 1;
}

private def link_con(k: Int) -> Int {
  return k >> 40;
}

// The links of a template that still have a word to reach, from its start outward.
private def begin_links(t: Tables, s: Side, k: Int, w: Int, mark: Int, inout x: Reach, inout a: Alive, inout m: Room) {
  m.turn += 1;
  let turn = m.turn;
  m.met[0] = turn;
  m.deep[0] = 0;
  for i in s.e0[k] .. s.e1[k] {
    let link = s.link[i];
    let f = link_from(link);
    if (m.met[f] != turn) {
      continue;
    }
    let d = m.deep[f];
    let far = far_of(t, w, mark, link_con(link), inout x);
    if (far <= d) {
      continue;
    }
    let g = link_to(link);
    if (m.met[g] != turn) {
      m.met[g] = turn;
      m.deep[g] = d + 1;
    } else if (d + 1 < m.deep[g]) {
      m.deep[g] = d + 1;
    }
    a.link.append(link);
    a.cd.append(s.cost[i] * FIELD + d);
  }
}

// The same for links taken before: those that have no word any more are dropped. Gives where they now end.
private def keep_links(t: Tables, a0: Int, a1: Int, w: Int, mark: Int, inout x: Reach, inout a: Alive, inout m: Room) -> Int {
  m.turn += 1;
  let turn = m.turn;
  m.met[0] = turn;
  m.deep[0] = 0;
  var at = a0;
  for i in a0 .. a1 {
    let k = a.link[i];
    let f = link_from(k);
    if (m.met[f] != turn) {
      continue;
    }
    let d = m.deep[f];
    let far = far_of(t, w, mark, link_con(k), inout x);
    if (far <= d) {
      continue;
    }
    let g = link_to(k);
    if (m.met[g] != turn) {
      m.met[g] = turn;
      m.deep[g] = d + 1;
    } else if (d + 1 < m.deep[g]) {
      m.deep[g] = d + 1;
    }
    a.link[at] = k;
    a.cd[at] = (a.cd[i] >> 20) * FIELD + d;
    at += 1;
  }
  return at;
}

// Drops the links that lead to no end marked in `m.good`. Gives where they now end.
private def drop_loose(a0: Int, a1: Int, inout a: Alive, inout m: Room) -> Int {
  let turn = m.turn;
  var i = a1 - 1;
  var lost = 0;
  while (i >= a0) {
    let k = a.link[i];
    if (m.good[link_to(k)] == turn) {
      m.good[link_from(k)] = turn;
    } else {
      a.link[i] = -1;
      lost += 1;
    }
    i -= 1;
  }
  if (lost == 0) {
    return a1;
  }
  var at = a0;
  for i in a0 .. a1 {
    if (a.link[i] >= 0) {
      a.link[at] = a.link[i];
      a.cd[at] = a.cd[i];
      at += 1;
    }
  }
  return at;
}

private def room(n: Int) -> Room {
  var a: List<Int> = [];
  var b: List<Int> = [];
  var c: List<Int> = [];
  for i in 0 .. n {
    a.append(0);
    b.append(0);
    c.append(0);
  }
  return Room(a, b, c, 0);
}

// How far right of word `w` the farthest word in a set lies, no farther than `reach` (0: there is none).
private def far_right(bits: List<U64>, at: Int, w: Int, reach: Int, n: Int) -> Int {
  let last = imin(n - 1, w + reach);
  var z = last / 64;
  while (z >= w / 64) {
    var b = bits[at + z];
    if (z == last / 64 && last % 64 != 63) {
      b = b & (u64(1) << u64(last % 64 + 1)) - u64(1);
    }
    if (b != u64(0)) {
      return imax(0, z * 64 + 63 - leading_zeros(b) - w);
    }
    z -= 1;
  }
  return 0;
}

private def far_left(bits: List<U64>, at: Int, w: Int, reach: Int) -> Int {
  let first = imax(0, w - reach);
  for z in first / 64 .. w / 64 + 1 {
    var b = bits[at + z];
    if (z == first / 64) {
      b = b >> u64(first % 64) << u64(first % 64);
    }
    if (b != u64(0)) {
      return imax(0, w - z * 64 - trailing_zeros(b));
    }
  }
  return 0;
}

// What a word's entries have left after a round: a connector that none of them has any more is let go.
private def word_left(live: List<Live>, v0: Int, v1: Int, a: Alive, w: Int, round: Int, empty: Int, inout x: Reach) {
  for vi in v0 .. v1 {
    if (live[vi].dead) {
      continue;
    }
    let from = match (x.right) {
      true => live[vi].r0,
      false => live[vi].l0,
    };
    let to = match (x.right) {
      true => live[vi].r1,
      false => live[vi].l1,
    };
    for i in from .. to {
      x.seen[link_con(a.link[i])] = w;
    }
    if (empty >= 0) {
      x.seen[empty] = w;
    }
  }
  let i0 = w / 64;
  let bit = u64(1) << u64(w % 64);
  var at = x.c0[w];
  for i in x.c0[w] .. x.c1[w] {
    let c = x.cons[i];
    if (x.seen[c] == w) {
      x.cons[at] = c;
      at += 1;
      // (another word may meet it next, and this one again in a later round)
      x.seen[c] = -1;
    } else {
      x.has[c * x.wide + i0] = x.has[c * x.wide + i0] & ~bit;
      x.lost[c] = round + 1;
    }
  }
  x.c1[w] = at;
}

private def any_moved(x: Reach, w: Int, round: Int) -> Bool {
  for i in x.c0[w] .. x.c1[w] {
    if (x.moved[x.cons[i]] == round) {
      return true;
    }
  }
  return false;
}

private def links_moved(a: Alive, a0: Int, a1: Int, x: Reach, round: Int) -> Bool {
  for i in a0 .. a1 {
    if (x.moved[link_con(a.link[i])] == round) {
      return true;
    }
  }
  return false;
}

// The words of a stretch with the links of their templates that some other word could take. A link
// with no word left to reach is dropped, then a word's ways on that need it, and with them the
// links they alone would have made, and so on until nothing more goes: a word is gone over again only
// where what its links may reach has changed. `ents`: each word's entries,
// `defs` their definitions; `empty`: whether the word after may be linked by the empty connector;
// `open`: that words may still join the stretch, so that a way on needs no partner yet; `before`:
// the stretches this one is made of, whose states keep their numbers.
private def sentence_in(t: Tables, tp: Templates, ents: List<List<Int>>, defs: List<Int>, empty: List<Bool>, open: Bool, before: List<Sent>) -> Sent {
  let n = len(ents);
  let zero = u64(0);
  var live: List<Live> = [];
  var v0: List<Int> = [];
  var x = reach_of(false, n, t.nc);
  var y = reach_of(true, n, t.nc);
  for w in 0 .. n {
    v0.append(len(live));
    x.c0.append(len(x.cons));
    y.c0.append(len(y.cons));
    for e in ents[w] {
      let k = defs[e];
      live.append(Live(e, k, 0, 0, 0, 0, false));
      for i in tp.l.c0[k] .. tp.l.c1[k] {
        let c = tp.l.cs[i];
        if (x.seen[c] != w) {
          x.seen[c] = w;
          x.cons.append(c);
          brings(inout x, c, w);
        }
      }
      for i in tp.r.c0[k] .. tp.r.c1[k] {
        let c = tp.r.cs[i];
        if (y.seen[c] != w) {
          y.seen[c] = w;
          y.cons.append(c);
          brings(inout y, c, w);
        }
      }
    }
    if (empty[w] && y.seen[t.empty_con] != w) {
      y.cons.append(t.empty_con);
      brings(inout y, t.empty_con, w);
    }
    x.c1.append(len(x.cons));
    y.c1.append(len(y.cons));
  }
  v0.append(len(live));
  for c in x.used {
    x.seen[c] = -1;
  }
  for c in y.used {
    y.seen[c] = -1;
  }
  var a = Alive([], []);
  var b = Alive([], []);
  var m = room(tp.most);
  let tw = tp.wide;
  var ends = zeros(tw);
  var got = zeros(tw);
  var lmet: List<Int> = [];
  var round = 0;
  var changed = true;
  while (changed && round < ROUNDS) {
    changed = false;
    look_across(t, y, round, inout x);
    look_across(t, x, round, inout y);
    for w in 0 .. n {
      if (round > 0 && !any_moved(x, w, round) && !any_moved(y, w, round)) {
        continue;
      }
      let mark = round * 256 + w;
      var less = round == 0;
      for vi in v0[w] .. v0[w + 1] {
        let v = live[vi];
        if (v.dead || round > 0 && !links_moved(a, v.l0, v.l1, x, round) && !links_moved(b, v.r0, v.r1, y, round)) {
          continue;
        }
        let k = v.k;
        var l0 = v.l0;
        var l1 = v.l1;
        if (round == 0) {
          l0 = len(a.link);
          begin_links(t, tp.l, k, w, mark, inout x, inout a, inout m);
          l1 = len(a.link);
        } else {
          l1 = keep_links(t, l0, l1, w, mark, inout x, inout a, inout m);
        }
        var dead = false;
        if (!open) {
          // the right ends that go with a left end that is reached
          let turn = m.turn;
          for z in 0 .. tw {
            ends[z] = zero;
            got[z] = zero;
          }
          clear(lmet);
          for i in tp.l.f0[k] .. tp.l.f1[k] {
            if (m.met[tp.l.fstate[i]] == turn) {
              lmet.append(i);
              let row = (tp.a0[k] + tp.l.fclass[i]) * tw;
              for z in 0 .. tw {
                ends[z] = ends[z] | tp.pw[row + z];
              }
            }
          }
          dead = len(lmet) == 0;
        }
        var r0 = v.r0;
        var r1 = v.r1;
        if (dead) {
          l1 = l0;
          r1 = r0;
        } else {
          if (round == 0) {
            r0 = len(b.link);
            begin_links(t, tp.r, k, w, mark, inout y, inout b, inout m);
            r1 = len(b.link);
          } else {
            r1 = keep_links(t, r0, r1, w, mark, inout y, inout b, inout m);
          }
          if (!open) {
            let turn = m.turn;
            for i in tp.r.f0[k] .. tp.r.f1[k] {
              let f = tp.r.fstate[i];
              let c = tp.r.fclass[i];
              if (m.met[f] == turn && ends[c / 64] >> u64(c % 64) & u64(1) != zero) {
                m.good[f] = turn;
                got[c / 64] = got[c / 64] | u64(1) << u64(c % 64);
              }
            }
            r1 = drop_loose(r0, r1, inout b, inout m);
            dead = m.good[0] != turn;
            m.turn += 1;
            for i in lmet {
              let row = (tp.a0[k] + tp.l.fclass[i]) * tw;
              for z in 0 .. tw {
                if (tp.pw[row + z] & got[z] != zero) {
                  m.good[tp.l.fstate[i]] = m.turn;
                }
              }
            }
            l1 = drop_loose(l0, l1, inout a, inout m);
            dead = dead || m.good[0] != m.turn;
          }
        }
        if (l1 != v.l1 || r1 != v.r1 || dead) {
          less = true;
        }
        live[vi] = Live(v.e, k, l0, l1, r0, r1, dead);
      }
      if (less) {
        changed = true;
        word_left(live, v0[w], v0[w + 1], a, w, round, -1, inout x);
        word_left(live, v0[w], v0[w + 1], b, w, round, match (empty[w]) {
          true => t.empty_con,
          false => -1,
        }, inout y);
      }
    }
    round += 1;
  }
  return numbered(t, tp, live, v0, empty, a, b, n, before);
}

// The words' states numbered one after another, and their links by the state they lead to. The
// states that the stretches `before` had keep their numbers, and new ones come after.
private def numbered(t: Tables, tp: Templates, live: List<Live>, v0: List<Int>, empty: List<Bool>, a: Alive, b: Alive, n: Int, before: List<Sent>) -> Sent {
  var l = half();
  var r = half();
  var w0: List<Int> = [];
  var wu: List<Int> = [];
  var wv: List<Int> = [];
  var wc: List<Int> = [];
  var we: List<Int> = [];
  var e0: List<Int> = [];
  var ek: List<Int> = [];
  var ee: List<Int> = [];
  var tl: List<Int> = [];
  var tr: List<Int> = [];
  var el: List<Int> = [];
  var er: List<Int> = [];
  var part = 0;
  var pw = 0;
  l.s0.append(0);
  r.s0.append(0);
  // a template's state to the word's, for one entry at a time
  var nl: List<Int> = [];
  var nr: List<Int> = [];
  for i in 0 .. tp.most {
    nl.append(-1);
    nr.append(-1);
  }
  var got = zeros(tp.wide);
  var la = Alive([], []);
  var ra = Alive([], []);
  var count: List<Int> = [];
  var order: List<Int> = [];
  for w in 0 .. n {
    var cl = 1;
    var cr = 1;
    w0.append(len(wu));
    e0.append(len(ek));
    tl.append(0);
    tr.append(0);
    el.append(-1);
    er.append(-1);
    // the numbers this word's states have already
    if (len(before) > 0) {
      if (pw == before[part].n) {
        part += 1;
        // (the first word of a stretch is an empty one)
        pw = 1;
      }
      let o = before[part];
      let shift = len(ek) - o.e0[pw];
      for i in o.l.s0[pw] + 1 .. o.l.s0[pw + 1] {
        tl.append(o.lt[i]);
        el.append(o.le[i] + shift);
        cl += 1;
      }
      for i in o.r.s0[pw] + 1 .. o.r.s0[pw + 1] {
        tr.append(o.rt[i]);
        er.append(o.re[i] + shift);
        cr += 1;
      }
      pw += 1;
    }
    let old_l = cl;
    let old_r = cr;
    clear(la.link);
    clear(la.cd);
    clear(ra.link);
    clear(ra.cd);
    for vi in v0[w] .. v0[w + 1] {
      let v = live[vi];
      if (v.dead) {
        continue;
      }
      let k = v.k;
      let me = len(ek);
      ek.append(k);
      ee.append(v.e);
      nl[0] = 0;
      nr[0] = 0;
      // After the empty connector: a copy of the start.
      var after = -1;
      for i in 1 .. old_l {
        if (el[l.s0[w] + i] == me) {
          nl[tl[l.s0[w] + i]] = i;
        }
      }
      for i in 1 .. old_r {
        if (er[r.s0[w] + i] == me) {
          if (tr[r.s0[w] + i] == 0) {
            after = i;
          } else {
            nr[tr[r.s0[w] + i]] = i;
          }
        }
      }
      for i in v.l0 .. v.l1 {
        let x = a.link[i];
        let g = link_to(x);
        if (nl[g] < 0) {
          nl[g] = cl;
          cl += 1;
          tl.append(g);
          el.append(me);
        }
        la.link.append(packed(nl[link_from(x)], nl[g], link_con(x)));
        la.cd.append(a.cd[i]);
      }
      for i in v.r0 .. v.r1 {
        let x = b.link[i];
        let g = link_to(x);
        if (nr[g] < 0) {
          nr[g] = cr;
          cr += 1;
          tr.append(g);
          er.append(me);
        }
        ra.link.append(packed(nr[link_from(x)], nr[g], link_con(x)));
        ra.cd.append(b.cd[i]);
      }
      if (empty[w]) {
        if (after < 0) {
          after = cr;
          tr.append(0);
          er.append(me);
          cr += 1;
        }
        ra.link.append(packed(0, after, t.empty_con));
        ra.cd.append(0);
        for i in v.r0 .. v.r1 {
          let x = b.link[i];
          if (link_from(x) == 0) {
            ra.link.append(packed(after, nr[link_to(x)], link_con(x)));
            ra.cd.append((b.cd[i] >> 20) * FIELD + 1);
          }
        }
      }
      // the right ends that lie at a state there is
      for z in 0 .. tp.wide {
        got[z] = u64(0);
      }
      for i in tp.r.f0[k] .. tp.r.f1[k] {
        if (nr[tp.r.fstate[i]] >= 0) {
          bit_set(inout got, 0, tp.r.fclass[i]);
        }
      }
      for i in tp.l.f0[k] .. tp.l.f1[k] {
        let f = nl[tp.l.fstate[i]];
        if (f < 0) {
          continue;
        }
        let row = tp.a0[k] + tp.l.fclass[i];
        var some = u64(0);
        for z in 0 .. tp.wide {
          some = some | tp.pw[row * tp.wide + z] & got[z];
        }
        if (some == u64(0)) {
          continue;
        }
        for q in tp.p0[row] .. tp.p0[row + 1] {
          if (!bit(got, 0, tp.pb[q])) {
            continue;
          }
          let rx = tp.r0[k] + tp.pb[q];
          for y in tp.rf0[rx] .. tp.rf0[rx + 1] {
            let j = tp.rf[y];
            let g = nr[tp.r.fstate[j]];
            if (g < 0) {
              continue;
            }
            let c = tp.l.fcost[i] + tp.pc[q] + tp.r.fcost[j];
            if (f != 0 || g != 0) {
              wu.append(f);
              wv.append(g);
              wc.append(c);
              we.append(v.e);
            }
            if (after >= 0 && g == 0) {
              wu.append(f);
              wv.append(after);
              wc.append(c);
              we.append(v.e);
            }
          }
        }
      }
      // the next entry's states are its own
      for i in v.l0 .. v.l1 {
        nl[link_to(a.link[i])] = -1;
      }
      for i in v.r0 .. v.r1 {
        nr[link_to(b.link[i])] = -1;
      }
      if (len(before) > 0) {
        for i in 1 .. old_l {
          nl[tl[l.s0[w] + i]] = -1;
        }
        for i in 1 .. old_r {
          nr[tr[r.s0[w] + i]] = -1;
        }
      }
    }
    grouped_edges(cl, la, inout count, inout order, inout l);
    grouped_edges(cr, ra, inout count, inout order, inout r);
    l.s0.append(l.s0[w] + cl);
    r.s0.append(r.s0[w] + cr);
  }
  w0.append(len(wu));
  e0.append(len(ek));
  l.in0.append(len(l.from));
  r.in0.append(len(r.from));
  return Sent(n, l, r, w0, wu, wv, wc, we, e0, ek, ee, el, tl, er, tr);
}

// A word's edges by the state they lead to. `count` and `order` are room to work in.
private def grouped_edges(ns: Int, a: Alive, inout count: List<Int>, inout order: List<Int>, inout h: Half) {
  clear(count);
  clear(order);
  for i in 0 .. ns + 1 {
    count.append(0);
  }
  for x in a.link {
    count[link_to(x) + 1] += 1;
    order.append(0);
  }
  for i in 1 .. ns + 1 {
    count[i] += count[i - 1];
  }
  let base = len(h.from);
  for i in 0 .. ns {
    h.in0.append(base + count[i]);
  }
  for i in 0 .. len(a.link) {
    let g = link_to(a.link[i]);
    order[count[g]] = i;
    count[g] += 1;
  }
  for i in order {
    let x = a.link[i];
    h.from.append(link_from(x));
    h.con.append(link_con(x));
    h.cost.append(a.cd[i] >> 20);
    h.deep.append(a.cd[i] & FIELD - 1);
    h.to.append(link_to(x));
  }
}

// --- what stretches of words can link, from the shortest up ----------------------------------------------------------
// For every two words of a stretch, whether everything strictly between them can be linked, for each state of the left
// word's links to the right (rows) and each state of the right word's links to the left (bits): `r`. `p`: the same with
// the two words linked to each other by their last links. `m`: given what lies between two words (and, but for state 0
// of the left one, a link between them), the right ends the right one may go on with. A table is worked out once and
// depends only on the words it spans, so a stretch grows on either side, or by another stretch, by the tables that span
// the seam alone. The word after the last (and, with an empty first word, the one before the first) is a word of no
// links.
// Per pair of words (left * (n + 1) + right), `at` is where its table starts (-1: not worked out), `rows` its rows and
// `wide` the 64-bit words of a row; `mat` is where its `m` starts and `mwide` the words of a row of it (after its rows
// stands one that has every bit some row has); and `some` and `somep`, `swide` words each at `sat`, are the rows that
// have a bit in `r` or `p`, and in `p`. `after`, `nw` words for each left word, has as bits the right words that may go on
// after it, and `before`, `nw` for each right word, the left words with a row in `some`: only a word in both can stand
// between two others.
private struct Spans {
  n: Int,
  at: List<Int>,
  rows: List<Int>,
  wide: List<Int>,
  mat: List<Int>,
  mwide: List<Int>,
  r: List<U64>,
  p: List<U64>,
  m: List<U64>,
  sat: List<Int>,
  swide: List<Int>,
  some: List<U64>,
  somep: List<U64>,
  nw: Int,
  after: List<U64>,
  before: List<U64>,
}

// What the words of a stretch bring: per left end the right ends it goes with, as bits (`pairs`, from `pat` for a word,
// `rwide` words a left end); each word's links to the left by the kind of link (`ge`, from `g0` for a group, which is
// `gof` of the word * `kinds` + the kind as numbered here, -1: none); and its links to the right by the state they lead
// from (`out`, from `o0` for a state, each with its kind in `ok`: -1 when no word has a link of it to the left).
private struct Seats {
  pat: List<Int>,
  rwide: List<Int>,
  pairs: List<U64>,
  g0: List<Int>,
  ge: List<Int>,
  kinds: Int,
  gof: List<Int>,
  o0: List<Int>,
  out: List<Int>,
  ok: List<Int>,
}

private def seats_of(t: Tables, s: Sent) -> Seats {
  var o = Seats([], [], [], [], [], 0, [], [], [], []);
  for w in 0 .. s.n {
    let rw = (s.r.s0[w + 1] - s.r.s0[w] + 63) / 64;
    o.rwide.append(rw);
    o.pat.append(len(o.pairs));
    for k in 0 .. (s.l.s0[w + 1] - s.l.s0[w]) * rw {
      o.pairs.append(u64(0));
    }
    for i in s.w0[w] .. s.w0[w + 1] {
      let a = o.pat[w] + s.wu[i] * rw + s.wv[i] / 64;
      o.pairs[a] = o.pairs[a] | u64(1) << u64(s.wv[i] % 64);
    }
  }
  // the kinds of the links to the left, numbered as they come
  var kind_of: List<Int> = [];
  for i in 0 .. t.uppers {
    kind_of.append(-1);
  }
  for c in s.l.con {
    if (kind_of[t.cupper[c]] < 0) {
      kind_of[t.cupper[c]] = o.kinds;
      o.kinds += 1;
    }
  }
  var count: List<Int> = [];
  for i in 0 .. o.kinds {
    count.append(0);
  }
  var ups: List<Int> = [];
  for w in 0 .. s.n {
    for i in 0 .. o.kinds {
      o.gof.append(-1);
    }
    clear(ups);
    let i0 = s.l.in0[s.l.s0[w]];
    let i1 = s.l.in0[s.l.s0[w + 1]];
    for i in i0 .. i1 {
      let u = kind_of[t.cupper[s.l.con[i]]];
      if (count[u] == 0) {
        ups.append(u);
      }
      count[u] += 1;
      o.ge.append(0);
    }
    var at = i0;
    for u in ups {
      o.gof[w * o.kinds + u] = len(o.g0);
      o.g0.append(at);
      at += count[u];
      count[u] = at - count[u];
    }
    for i in i0 .. i1 {
      let u = kind_of[t.cupper[s.l.con[i]]];
      o.ge[count[u]] = i;
      count[u] += 1;
    }
    for u in ups {
      count[u] = 0;
    }
  }
  o.g0.append(len(o.ge));
  // the links to the right by the state they lead from
  var n0: List<Int> = [];
  for i in 0 .. s.r.s0[s.n] + 1 {
    n0.append(0);
  }
  for w in 0 .. s.n {
    for i in s.r.in0[s.r.s0[w]] .. s.r.in0[s.r.s0[w + 1]] {
      n0[s.r.s0[w] + s.r.from[i] + 1] += 1;
      o.out.append(0);
      o.ok.append(0);
    }
  }
  for i in 1 .. len(n0) {
    n0[i] += n0[i - 1];
  }
  o.o0 = n0;
  for w in 0 .. s.n {
    for i in s.r.in0[s.r.s0[w]] .. s.r.in0[s.r.s0[w + 1]] {
      let q = s.r.s0[w] + s.r.from[i];
      o.out[n0[q]] = i;
      o.ok[n0[q]] = kind_of[t.cupper[s.r.con[i]]];
      n0[q] += 1;
    }
  }
  return o;
}
)conforma";
const char kLinks2[] = R"conforma(
private def no_spans(n: Int) -> Spans {
  let nw = n / 64 + 1;
  var c = Spans(n, [], [], [], [], [], [], [], [], [], [], [], [], nw, [], []);
  for i in 0 .. nw * (n + 1) {
    c.after.append(u64(0));
    c.before.append(u64(0));
  }
  for i in 0 .. n * (n + 1) {
    c.at.append(-1);
    c.rows.append(0);
    c.wide.append(0);
    c.mat.append(0);
    c.mwide.append(0);
    c.sat.append(0);
    c.swide.append(0);
  }
  return c;
}

private def note_some(inout c: Spans, l: Int, r: Int) {
  let cell = l * (c.n + 1) + r;
  let row = r * c.nw;
  for z in c.sat[cell] .. c.sat[cell] + c.swide[cell] {
    if (c.some[z] != u64(0)) {
      bit_set(inout c.before, row, l);
      return;
    }
  }
}

// Works out the tables of words `l` and `r` from those of the words between them.
private def span_words(t: Tables, s: Sent, o: Seats, inout c: Spans, l: Int, r: Int) {
  let zero = u64(0);
  let one = u64(1);
  let n1 = s.n + 1;
  let gap = r - l;
  let cell = l * n1 + r;
  let nrows = s.r.s0[l + 1] - s.r.s0[l];
  var wr = 1;
  if (r < s.n) {
    wr = (s.l.s0[r + 1] - s.l.s0[r] + 63) / 64;
  }
  let base = len(c.r);
  let sw = (nrows + 63) / 64;
  let sb = len(c.some);
  c.at[cell] = base;
  c.rows[cell] = nrows;
  c.wide[cell] = wr;
  c.sat[cell] = sb;
  c.swide[cell] = sw;
  for k in 0 .. nrows * wr {
    c.r.append(zero);
    c.p.append(zero);
  }
  for k in 0 .. sw {
    c.some.append(zero);
    c.somep.append(zero);
  }
  if (gap == 1) {
    c.r[base] = one;
    c.some[sb] = one;
  } else {
    for nz in 0 .. c.nw {
      var between = c.after[l * c.nw + nz] & c.before[r * c.nw + nz];
      while (between != zero) {
        let w = nz * 64 + trailing_zeros(between);
        between = between & between - one;
        let mc = l * n1 + w;
        let wcell = w * n1 + r;
        let ws = c.sat[wcell];
        let mw = c.mwide[mc];
        let rw = imin(mw, c.swide[wcell]);
        // often no state of the one goes on to a state of the other
        let every = c.mat[mc] + c.rows[mc] * mw;
        var hit = zero;
        for z in 0 .. rw {
          hit = hit | c.m[every + z] & c.some[ws + z];
        }
        if (hit == zero) {
          continue;
        }
        let wb = c.at[wcell];
        let ww = c.wide[wcell];
        let ms = c.sat[mc];
        for xz in 0 .. sw {
          var xs = c.some[ms + xz];
          while (xs != zero) {
            let x = xz * 64 + trailing_zeros(xs);
            xs = xs & xs - one;
            let mrow = c.mat[mc] + x * mw;
            let dst = base + x * wr;
            for z in 0 .. rw {
              if (x == 0) {
                var b = c.m[mrow + z] & c.somep[ws + z];
                while (b != zero) {
                  let src = wb + (z * 64 + trailing_zeros(b)) * ww;
                  b = b & b - one;
                  for q in 0 .. ww {
                    c.r[dst + q] = c.r[dst + q] | c.p[src + q];
                  }
                }
              } else {
                var b = c.m[mrow + z] & c.some[ws + z];
                while (b != zero) {
                  let src = wb + (z * 64 + trailing_zeros(b)) * ww;
                  b = b & b - one;
                  for q in 0 .. ww {
                    c.r[dst + q] = c.r[dst + q] | c.p[src + q] | c.r[src + q];
                  }
                }
              }
            }
          }
        }
      }
    }
    for x in 0 .. nrows {
      var a = zero;
      for q in 0 .. wr {
        a = a | c.r[base + x * wr + q];
      }
      if (a != zero) {
        c.some[sb + x / 64] = c.some[sb + x / 64] | one << u64(x % 64);
      }
    }
  }
  if (r == s.n) {
    note_some(inout c, l, r);
    return;
  }
  // the two words linked, over what is between
  for xz in 0 .. sw {
    var xs = c.some[sb + xz];
    while (xs != zero) {
      let x = xz * 64 + trailing_zeros(xs);
      xs = xs & xs - one;
      let src = base + x * wr;
      for h in o.o0[s.r.s0[l] + x] .. o.o0[s.r.s0[l] + x + 1] {
        if (o.ok[h] < 0) {
          continue;
        }
        let g = o.gof[r * o.kinds + o.ok[h]];
        if (g < 0) {
          continue;
        }
        let i = o.out[h];
        let a = s.r.con[i];
        if (gap > t.creach[a] || gap <= s.r.deep[i]) {
          continue;
        }
        let to = s.r.to[i];
        let dst = base + to * wr;
        for j in o.g0[g] .. o.g0[g + 1] {
          let f = o.ge[j];
          let y0 = s.l.from[f];
          if (c.r[src + y0 / 64] >> u64(y0 % 64) & one != zero && gap <= t.creach[s.l.con[f]] && joins(t, a, s.l.con[f])) {
            let y = s.l.to[f];
            c.p[dst + y / 64] = c.p[dst + y / 64] | one << u64(y % 64);
            c.somep[sb + to / 64] = c.somep[sb + to / 64] | one << u64(to % 64);
          }
        }
      }
    }
  }
  for z in 0 .. sw {
    c.some[sb + z] = c.some[sb + z] | c.somep[sb + z];
  }
  note_some(inout c, l, r);
  go_on(s, o, inout c, l, r);
}

// What word `r` may go on with, given what lies between it and word `l`.
private def go_on(s: Sent, o: Seats, inout c: Spans, l: Int, r: Int) {
  let zero = u64(0);
  let cell = l * (s.n + 1) + r;
  let rw = o.rwide[r];
  let wr = c.wide[cell];
  let mb = len(c.m);
  c.mat[cell] = mb;
  c.mwide[cell] = rw;
  for k in 0 .. (c.rows[cell] + 1) * rw {
    c.m.append(zero);
  }
  let every = mb + c.rows[cell] * rw;
  for xz in 0 .. c.swide[cell] {
    var xs = c.some[c.sat[cell] + xz];
    while (xs != zero) {
      let x = xz * 64 + trailing_zeros(xs);
      xs = xs & xs - u64(1);
      let dst = mb + x * rw;
      let row = c.at[cell] + x * wr;
      for q in 0 .. wr {
        var ys = c.p[row + q];
        if (x == 0) {
          ys = c.r[row + q];
        }
        while (ys != zero) {
          let src = o.pat[r] + (q * 64 + trailing_zeros(ys)) * rw;
          ys = ys & ys - u64(1);
          for z in 0 .. rw {
            c.m[dst + z] = c.m[dst + z] | o.pairs[src + z];
          }
        }
      }
      for z in 0 .. rw {
        c.m[every + z] = c.m[every + z] | c.m[dst + z];
      }
    }
  }
  let row = l * c.nw;
  for z in 0 .. rw {
    if (c.m[every + z] != zero) {
      bit_set(inout c.after, row, r);
      return;
    }
  }
}

// Works out every table of a stretch that is not there yet, the shorter ones first.
private def span_rest(t: Tables, s: Sent, o: Seats, inout c: Spans) {
  for gap in 1 .. s.n + 1 {
    for l in 0 .. s.n - gap + 1 {
      if (c.at[l * (s.n + 1) + l + gap] < 0) {
        span_words(t, s, o, inout c, l, l + gap);
      }
    }
  }
}

private def spans_of(t: Tables, s: Sent) -> Spans {
  var c = no_spans(s.n);
  span_rest(t, s, seats_of(t, s), inout c);
  return c;
}

// Whether what lies between two words can be linked, for a state of each (`r`), and with the two linked (`p`).
private def has_state(c: Spans, l: Int, r: Int, x: Int, y: Int) -> Bool {
  let cell = l * (c.n + 1) + r;
  return x < c.rows[cell] && y / 64 < c.wide[cell] && bit(c.r, c.at[cell] + x * c.wide[cell], y);
}

private def has_linked(c: Spans, l: Int, r: Int, x: Int, y: Int) -> Bool {
  let cell = l * (c.n + 1) + r;
  return x < c.rows[cell] && y / 64 < c.wide[cell] && bit(c.p, c.at[cell] + x * c.wide[cell], y);
}

private def nothing_after(t: Tables, defs: List<Int>, went: List<List<Int>>, w: Int) -> Bool {
  if (t.empty_con < 0 || w + 1 >= len(went) || len(went[w]) == 0) {
    return false;
  }
  for e in went[w + 1] {
    if (t.empty[defs[e]]) {
      return true;
    }
  }
  return false;
}

// Per word whether the word after it may be linked to it by the empty connector (never to a left wall, `wall`, which is
// the word `first`).
private def empties(t: Tables, defs: List<Int>, went: List<List<Int>>, wall: Bool, first: Int) -> List<Bool> {
  var out: List<Bool> = [];
  for w in 0 .. len(went) {
    out.append(!(wall && w == first) && nothing_after(t, defs, went, w));
  }
  return out;
}

// Words as the first of a stretch that may grow: an empty word before them.
private def after_none(went: List<List<Int>>) -> List<List<Int>> {
  var out: List<List<Int>> = [[]];
  for x in went {
    out.append(x);
  }
  return out;
}

private def open_sentence(r: LinkReader, went: List<List<Int>>, defs: List<Int>, wall: Bool) -> Sent {
  let ents = after_none(went);
  return sentence_in(r.tables, r.templates, ents, defs, empties(r.tables, defs, ents, wall, 1), true, []);
}

private def span_of(r: LinkReader, x: Words, size: Int) -> LinkSpan {
  let s = open_sentence(r, x.went, x.defs, walled(x.words));
  return LinkSpan(size, x.words, x.entries, x.defs, x.went, s, spans_of(r.tables, s));
}

// Two stretches as one: the tables each has are kept, and only those that span the seam are worked out.
private def joined(r: LinkReader, a: LinkSpan, b: LinkSpan) -> LinkSpan {
  var words = a.words;
  for w in b.words {
    words.append(PWord(w.form, w.start + a.size, w.end + a.size, w.guessed));
  }
  var entries = a.entries;
  for e in b.entries {
    entries.append(e);
  }
  var defs = a.defs;
  for d in b.defs {
    defs.append(d);
  }
  var went = a.went;
  for xs in b.went {
    var ys: List<Int> = [];
    for e in xs {
      ys.append(e + len(a.entries));
    }
    went.append(ys);
  }
  let ents = after_none(went);
  let s = sentence_in(r.tables, r.templates, ents, defs, empties(r.tables, defs, ents, walled(words), 1), true, [a.sent, b.sent]);
  var c = no_spans(s.n);
  take_tables(a.spans, 0, a.spans.n, 0, inout c);
  take_tables(b.spans, 1, b.spans.n + 1, a.spans.n - 1, inout c);
  let o = seats_of(r.tables, s);
  for q in 1 .. s.n {
    for l in 0 .. q {
      if (c.at[l * (s.n + 1) + q] >= 0) {
        go_on(s, o, inout c, l, q);
      }
    }
  }
  span_rest(r.tables, s, o, inout c);
  return LinkSpan(a.size + b.size, words, entries, defs, went, s, c);
}

// Copies the tables of the words `first` .. `last` (`last` not in it) of a stretch, `shift` words on.
private def take_tables(from: Spans, first: Int, last: Int, shift: Int, inout c: Spans) {
  let rb = len(c.r);
  let sb = len(c.some);
  for x in from.r {
    c.r.append(x);
  }
  for x in from.p {
    c.p.append(x);
  }
  for x in from.some {
    c.some.append(x);
  }
  for x in from.somep {
    c.somep.append(x);
  }
  for l in first .. last {
    for r in l + 1 .. last {
      let i = l * (from.n + 1) + r;
      let j = (l + shift) * (c.n + 1) + r + shift;
      c.at[j] = from.at[i] + rb;
      c.rows[j] = from.rows[i];
      c.wide[j] = from.wide[i];
      c.sat[j] = from.sat[i] + sb;
      c.swide[j] = from.swide[i];
      note_some(inout c, l + shift, r + shift);
    }
  }
}

// --- the least-cost linkages, from the top down ----------------------------------------------------------------------
// The parts of the linkages of a sentence, each once: 0, what lies between two words, for a state of each; 1, the same
// with the two words linked; 2, that together with the right word's own way (what its right side goes on with). `cost`
// is the least cost of the part; its makings - the parts it is made of and what they add - are `da`, `db` (-1: none),
// `dc` and `dt` (a link's connectors, or the entry a word is read as) from `d0` to `d1`.
// `v0` and `vi` are each word's ways by their right end. `sa` .. `st`: the makings of the parts being worked out, one
// inside the other.
private struct Items {
  index: Table,
  kind: List<Int>,
  l: List<Int>,
  r: List<Int>,
  cost: List<Int>,
  d0: List<Int>,
  d1: List<Int>,
  da: List<Int>,
  db: List<Int>,
  dc: List<Int>,
  dt: List<Int>,
  v0: List<Int>,
  vi: List<Int>,
  sa: List<Int>,
  sb: List<Int>,
  sc: List<Int>,
  st: List<Int>,
}

private const FAR: Int = 1000000000;

private def items_of(s: Sent) -> Items {
  var v0: List<Int> = [];
  var vi: List<Int> = [];
  for w in 0 .. s.n {
    let ns = s.r.s0[w + 1] - s.r.s0[w];
    var count: List<Int> = [];
    for i in 0 .. ns + 1 {
      count.append(0);
    }
    for i in s.w0[w] .. s.w0[w + 1] {
      count[s.wv[i] + 1] += 1;
    }
    for i in 1 .. ns + 1 {
      count[i] += count[i - 1];
    }
    let base = len(vi);
    for i in 0 .. ns {
      v0.append(base + count[i]);
    }
    for i in s.w0[w] .. s.w0[w + 1] {
      vi.append(0);
    }
    for i in s.w0[w] .. s.w0[w + 1] {
      vi[base + count[s.wv[i]]] = i;
      count[s.wv[i]] += 1;
    }
  }
  v0.append(len(vi));
  return Items(table(12), [], [], [], [], [], [], [], [], [], [], v0, vi, [], [], [], []);
}

private def part(t: Tables, s: Sent, c: Spans, inout q: Items, kind: Int, l: Int, r: Int, x: Int, y: Int) -> Int {
  let k = (((kind * 256 + l) * 256 + r) * 1048576 + x) * 1048576 + y + 1;
  let spot = slot(q.index, k);
  if (q.index.keys[spot] == k) {
    return q.index.vals[spot];
  }
  let mine = len(q.sa);
  var best = FAR;
  if (kind == 0) {
    if (r == l + 1) {
      best = 0;
    } else {
      for nz in 0 .. c.nw {
        var between = c.after[l * c.nw + nz] & c.before[r * c.nw + nz];
        while (between != u64(0)) {
          let w = nz * 64 + trailing_zeros(between);
          between = between & between - u64(1);
          let mc = l * (s.n + 1) + w;
          let wc = w * (s.n + 1) + r;
          if (x >= c.rows[mc]) {
            continue;
          }
          let mrow = c.mat[mc] + x * c.mwide[mc];
          for z in 0 .. imin(c.mwide[mc], c.swide[wc]) {
            var b = c.m[mrow + z] & c.some[c.sat[wc] + z];
            while (b != u64(0)) {
              let v = z * 64 + trailing_zeros(b);
              b = b & b - u64(1);
              let hasp = has_linked(c, w, r, v, y);
              let hasr = x != 0 && has_state(c, w, r, v, y);
              if (!hasp && !hasr) {
                continue;
              }
              let f = part(t, s, c, inout q, 2, l, w, x, v);
              let fc = q.cost[f];
              if (hasp) {
                let g = part(t, s, c, inout q, 1, w, r, v, y);
                q.sa.append(f);
                q.sb.append(g);
                q.sc.append(0);
                q.st.append(-1);
                best = imin(best, fc + q.cost[g]);
              }
              if (hasr) {
                let g = part(t, s, c, inout q, 0, w, r, v, y);
                q.sa.append(f);
                q.sb.append(g);
                q.sc.append(0);
                q.st.append(-1);
                best = imin(best, fc + q.cost[g]);
              }
            }
          }
        }
      }
    }
  } else if (kind == 1) {
    for i in s.r.in0[s.r.s0[l] + x] .. s.r.in0[s.r.s0[l] + x + 1] {
      let a = s.r.con[i];
      if (r - l > t.creach[a]) {
        continue;
      }
      for j in s.l.in0[s.l.s0[r] + y] .. s.l.in0[s.l.s0[r] + y + 1] {
        let b = s.l.con[j];
        if (has_state(c, l, r, s.r.from[i], s.l.from[j]) && r - l <= t.creach[b] && joins(t, a, b)) {
          let g = part(t, s, c, inout q, 0, l, r, s.r.from[i], s.l.from[j]);
          let more = s.r.cost[i] + s.l.cost[j];
          q.sa.append(g);
          q.sb.append(-1);
          q.sc.append(more);
          q.st.append(a * t.nc + b);
          best = imin(best, q.cost[g] + more);
        }
      }
    }
  } else {
    // kind 2: `y` is the right word's right end
    let g0 = q.v0[s.r.s0[r] + y];
    let g1 = q.v0[s.r.s0[r] + y + 1];
    for g in g0 .. g1 {
      let i = q.vi[g];
      let u = s.wu[i];
      var ok = false;
      var under = 1;
      if (x == 0) {
        ok = has_state(c, l, r, x, u);
        under = 0;
      } else {
        ok = has_linked(c, l, r, x, u);
      }
      if (ok) {
        let h = part(t, s, c, inout q, under, l, r, x, u);
        q.sa.append(h);
        q.sb.append(-1);
        q.sc.append(s.wc[i]);
        q.st.append(s.we[i]);
        best = imin(best, q.cost[h] + s.wc[i]);
      }
    }
  }
  let id = len(q.kind);
  q.kind.append(kind);
  q.l.append(l);
  q.r.append(r);
  q.cost.append(best);
  q.d0.append(len(q.da));
  for i in mine .. len(q.sa) {
    q.da.append(q.sa[i]);
    q.db.append(q.sb[i]);
    q.dc.append(q.sc[i]);
    q.dt.append(q.st[i]);
  }
  while (len(q.sa) > mine) {
    pop(q.sa);
    pop(q.sb);
    pop(q.sc);
    pop(q.st);
  }
  q.d1.append(len(q.da));
  put(inout q.index, k, id);
  return id;
}

// A part that is the whole of a phrase: 3 - a phrase whose head word may have links open, 4 - a whole sentence.
private def top_part(inout q: Items, kind: Int, l: Int, r: Int, da: List<Int>, db: List<Int>, dc: List<Int>, dt: List<Int>) -> Int {
  var best = FAR;
  q.kind.append(kind);
  q.l.append(l);
  q.r.append(r);
  q.d0.append(len(q.da));
  for i in 0 .. len(da) {
    q.da.append(da[i]);
    q.db.append(db[i]);
    q.dc.append(dc[i]);
    q.dt.append(dt[i]);
    var k = q.cost[da[i]] + dc[i];
    if (db[i] >= 0) {
      k += q.cost[db[i]];
    }
    best = imin(best, k);
  }
  q.d1.append(len(q.da));
  q.cost.append(best);
  return len(q.kind) - 1;
}

// The part that is the whole sentence, from its first word: -1 when it does not link.
private def whole_part(t: Tables, s: Sent, c: Spans, first: Int, inout q: Items) -> Int {
  var da: List<Int> = [];
  var db: List<Int> = [];
  var dc: List<Int> = [];
  var dt: List<Int> = [];
  for i in s.w0[first] .. s.w0[first + 1] {
    if (s.wu[i] == 0 && has_state(c, first, c.n, s.wv[i], 0)) {
      let g = part(t, s, c, inout q, 0, first, s.n, s.wv[i], 0);
      da.append(g);
      db.append(-1);
      dc.append(s.wc[i]);
      dt.append(s.we[i]);
    }
  }
  if (len(da) == 0) {
    return -1;
  }
  let id = top_part(inout q, 4, first, s.n, da, db, dc, dt);
  return id;
}

// Whether some left end that lies on from a left state of a definition goes with some right end
// that lies on from a right state.
private def meet_on(tp: Templates, k: Int, u: Int, v: Int) -> Bool {
  let lg = tp.l.g0[k] + u * tp.wide;
  let rg = tp.r.g0[k] + v * tp.wide;
  for z in 0 .. tp.wide {
    if (tp.l.go[lg + z] & tp.r.go[rg + z] != u64(0)) {
      return true;
    }
  }
  return false;
}

// The parts of a phrase's head word: (left state, right state, entry) that may go together, with links still open
// farther out than those made.
private def open_pairs(tp: Templates, s: Sent, c: Spans, before: Int, w: Int, last: Int) -> List<Int> {
  var vs: List<Int> = [];
  for v in 0 .. s.r.s0[w + 1] - s.r.s0[w] {
    if (has_state(c, w, last + 1, v, 0)) {
      vs.append(v);
    }
  }
  var out: List<Int> = [];
  let l0 = s.l.s0[w];
  let r0 = s.r.s0[w];
  for u in 0 .. s.l.s0[w + 1] - l0 {
    if (!has_state(c, before, w, 0, u)) {
      continue;
    }
    for v in vs {
      let a = s.le[l0 + u];
      let b = s.re[r0 + v];
      var e0 = imax(a, b);
      var e1 = e0 + 1;
      if (e0 < 0) {
        // no link made: any entry
        e0 = s.e0[w];
        e1 = s.e0[w + 1];
      } else if (a >= 0 && b >= 0 && a != b) {
        continue;
      }
      for e in e0 .. e1 {
        let k = s.ek[e];
        if (meet_on(tp, k, s.lt[l0 + u], s.rt[r0 + v])) {
          out.append(u);
          out.append(v);
          out.append(e);
        }
      }
    }
  }
  return out;
}

// The left ends of a definition that a left state leads on to, each once.
private def ends_on(tp: Templates, k: Int, from: Int) -> List<Int> {
  var ahead: List<Bool> = [];
  for i in 0 .. tp.l.states[k] {
    ahead.append(i == from);
  }
  for i in tp.l.e0[k] .. tp.l.e1[k] {
    if (ahead[link_from(tp.l.link[i])]) {
      ahead[link_to(tp.l.link[i])] = true;
    }
  }
  var out: List<Int> = [];
  for i in tp.l.f0[k] .. tp.l.f1[k] {
    if (ahead[tp.l.fstate[i]] && !list.contains(out, tp.l.fclass[i])) {
      out.append(tp.l.fclass[i]);
    }
  }
  return out;
}

// The part that is the phrase from word `a` to word `b`, over its heads: -1 when no word can be its head. `heads`: as
// `heads_of` gives them.
private def phrase_part(t: Tables, tp: Templates, s: Sent, c: Spans, inout q: Items, a: Int, b: Int, heads: Heads) -> Int {
  var da: List<Int> = [];
  var db: List<Int> = [];
  var dc: List<Int> = [];
  var dt: List<Int> = [];
  for w in a .. b + 1 {
    let z = w / 64;
    if (heads.left[a * heads.wide + z] & heads.right[b * heads.wide + z] & u64(1) << u64(w % 64) == u64(0)) {
      continue;
    }
    let ps = open_pairs(tp, s, c, a - 1, w, b);
    var i = 0;
    while (i < len(ps)) {
      let k = s.ek[ps[i + 2]];
      let lg = tp.l.g0[k] + s.lt[s.l.s0[w] + ps[i]] * tp.wide;
      let rg = tp.r.g0[k] + s.rt[s.r.s0[w] + ps[i + 1]] * tp.wide;
      // what this kind of word costs at least with such ends
      var least = FAR;
      for end in ends_on(tp, k, s.lt[s.l.s0[w] + ps[i]]) {
        let row = tp.a0[k] + end;
        for p in tp.p0[row] .. tp.p0[row + 1] {
          let z = tp.pb[p] / 64;
          if (tp.pc[p] < least && (tp.l.go[lg + z] & tp.r.go[rg + z]) >> u64(tp.pb[p] % 64) & u64(1) != u64(0)) {
            least = tp.pc[p];
          }
        }
      }
      let g = part(t, s, c, inout q, 0, a - 1, w, 0, ps[i]);
      let h = part(t, s, c, inout q, 0, w, b + 1, ps[i + 1], 0);
      da.append(g);
      db.append(h);
      dc.append(least);
      dt.append(s.ee[ps[i + 2]]);
      i += 3;
    }
  }
  if (len(da) == 0) {
    return -1;
  }
  let id = top_part(inout q, 3, a, b, da, db, dc, dt);
  return id;
}

// The words a phrase may hang from, as bits, `wide` words each: per first word of it (`left`) those that can link all from
// there, and per last word (`right`) those that can link all up to there.
private struct Heads {
  wide: Int,
  left: List<U64>,
  right: List<U64>,
}

private def heads_of(s: Sent, c: Spans) -> Heads {
  let n = s.n;
  let wide = (n + 63) / 64;
  var out = Heads(wide, zeros(n * wide), zeros(n * wide));
  for w in 1 .. n {
    for a in 1 .. w + 1 {
      if (c.some[c.sat[(a - 1) * (n + 1) + w]] & u64(1) != u64(0)) {
        bit_set(inout out.left, a * wide, w);
      }
    }
    for b in w .. n {
      let cell = w * (n + 1) + b + 1;
      var any = u64(0);
      for v in 0 .. c.rows[cell] {
        any = any | c.r[c.at[cell] + v * c.wide[cell]];
      }
      if (any & u64(1) != u64(0)) {
        bit_set(inout out.right, b * wide, w);
      }
    }
  }
  return out;
}

// What a part of a linkage, between two words, still leaves open for the rules: `lt`, `lq` the rules triggered and met
// so far in the left word's clause by what hangs on it here, `rt`, `rq` in the right word's; whether the two are
// connected here (`joined`), and then whether the right word is in a clause of its own (`own`: 1, or 2 when that clause
// may not reach back left); whether the two must be connected around the outside (`need`: a link that must lie on a
// loop) or must not be (`apart`); and whether the left word's right side is a clause of its own (`right`).
private struct Open {
  joined: Bool,
  own: Int,
  need: Bool,
  apart: Bool,
  right: Bool,
  lt: U64,
  lq: U64,
  rt: U64,
  rq: U64,
}

// What is met while a sentence's clauses are followed. `bit_of` numbers the rules a sentence can
// break as bits, and `bars` says which of the bits bar; `known` gives each class of facts met so
// far the number of its bits, `t` and `q`.
private struct Clauses {
  bit_of: List<Int>,
  bars: U64,
  known: Table,
  t: List<U64>,
  q: List<U64>,
  open: List<Open>,
  index: Table,
  links: Table,
  joins: Table,
}

private def clauses() -> Clauses {
  return Clauses([], u64(0), table(6), [], [], [], table(8), table(6), table(6));
}

private def keeps(c: Clauses, t: U64, q: U64) -> Bool {
  // a clause that closes: every rule triggered in it is met in it
  return t & ~q & ~c.bars == u64(0);
}

private def clear_of(c: Clauses, t: U64, q: U64) -> Bool {
  // no rule that bars is both triggered and met
  return t & q & c.bars == u64(0);
}

private def open_id(inout c: Clauses, o: Open) -> Int {
  var f = o.own * 16;
  if (o.joined) {
    f += 1;
  }
  if (o.need) {
    f += 2;
  }
  if (o.apart) {
    f += 4;
  }
  if (o.right) {
    f += 8;
  }
  // its place by its bits mixed; the few that share one follow each other
  var h = mixed(mixed(mixed(mixed(u64(f), o.lt), o.lq), o.rt), o.rq);
  var k = int(h >> u64(2)) + 1;
  while (true) {
    let spot = slot(c.index, k);
    if (c.index.keys[spot] != k) {
      break;
    }
    let i = c.index.vals[spot];
    if (same_open(c.open[i], o)) {
      return i;
    }
    k += 1;
  }
  let i = len(c.open);
  put(inout c.index, k, i);
  c.open.append(o);
  return i;
}

private def mixed(h: U64, x: U64) -> U64 {
  let y = (h ^ x) * u64(-7046029254386353131);
  return y ^ y >> u64(29);
}

private def same_open(a: Open, b: Open) -> Bool {
  return a.lt == b.lt && a.lq == b.lq && a.rt == b.rt && a.rq == b.rq && a.own == b.own && a.joined == b.joined && a.need == b.need && a.apart == b.apart && a.right == b.right;
}

// A trigger that is met needs no more keeping: it is dropped, so that parts that differ in it alone are one.
private def settled(c: Clauses, t: U64, q: U64) -> U64 {
  return t & (~q | c.bars);
}

// The part with its two words linked by a link of class `f`: -1 when a rule is broken.
private def linked(b: RuleBook, inout c: Clauses, id: Int, f: Int) -> Int {
  let k = id * 1048576 + f + 1;
  let spot = slot(c.links, k);
  if (c.links.keys[spot] == k) {
    return c.links.vals[spot] - 1;
  }
  let made = linked_new(b, inout c, id, f);
  put(inout c.links, k, made + 1);
  return made;
}

// The rules a class of facts is the trigger of and those it meets, as the sentence's bits.
private def facts(b: RuleBook, inout c: Clauses, f: Int) -> Int {
  let spot = slot(c.known, f + 1);
  if (c.known.keys[spot] == f + 1) {
    return c.known.vals[spot];
  }
  var t = u64(0);
  var q = u64(0);
  for r in b.trig[f] {
    if (c.bit_of[r] >= 0) {
      t = t | u64(1) << u64(c.bit_of[r]);
    }
  }
  for r in b.meets[f] {
    if (c.bit_of[r] >= 0) {
      q = q | u64(1) << u64(c.bit_of[r]);
    }
  }
  let m = len(c.t);
  c.t.append(t);
  c.q.append(q);
  put(inout c.known, f + 1, m);
  return m;
}

private def linked_new(b: RuleBook, inout c: Clauses, id: Int, f: Int) -> Int {
  var o = c.open[id];
  let m = facts(b, inout c, f);
  let ft = c.t[m];
  let fq = c.q[m];
  let must = b.cycle[f] && !o.joined;
  if (b.ignored[f]) {
    o.need = o.need || must;
    let same = open_id(inout c, o);
    return same;
  }
  if (o.apart) {
    return -1;
  }
  o.need = must;
  if (b.start[f] == 1 || b.start[f] == 4) {
    // the link parts two clauses: its own is that of the word it starts, or the other
    o.own = 1;
    if (b.bounded[f] && b.start[f] == 1) {
      o.own = 2;
    }
    if (b.inside[f] == (b.start[f] == 1)) {
      o.rt = o.rt | ft;
      o.rq = o.rq | fq;
    } else {
      o.lt = o.lt | ft;
      o.lq = o.lq | fq;
    }
  } else {
    if (!o.joined) {
      o.own = 0;
    }
    if (b.start[f] == 3) {
      if (!keeps(c, o.lt, o.lq)) {
        return -1;
      }
      o.lt = u64(0);
      o.lq = u64(0);
    }
    o.rt = o.rt | ft;
    o.rq = o.rq | fq;
    if (b.start[f] == 2) {
      o.right = true;
    }
  }
  o.joined = true;
  if (!clear_of(c, o.lt, o.lq) || !clear_of(c, o.rt, o.rq)) {
    return -1;
  }
  o.lt = settled(c, o.lt, o.lq);
  o.rt = settled(c, o.rt, o.rq);
  let id2 = open_id(inout c, o);
  return id2;
}

// Two parts that meet at a word, `i` left of it and `j` right of it, as one: -1 when a rule is broken.
private def met(inout c: Clauses, i: Int, j: Int) -> Int {
  let k = i * 1048576 + j + 1;
  let spot = slot(c.joins, k);
  if (c.joins.keys[spot] == k) {
    return c.joins.vals[spot] - 1;
  }
  let made = met_new(inout c, i, j);
  put(inout c.joins, k, made + 1);
  return made;
}

private def met_new(inout c: Clauses, i: Int, j: Int) -> Int {
  let a = c.open[i];
  let b = c.open[j];
  var o = Open(false, 0, false, false, a.right, a.lt, a.lq, b.rt, b.rq);
  // the clause of the word they meet at
  var t = a.rt;
  var q = a.rq;
  if (b.right) {
    if (!keeps(c, b.lt, b.lq)) {
      return -1;
    }
  } else {
    t = t | b.lt;
    q = q | b.lq;
  }
  if (a.joined && b.joined) {
    o.joined = true;
    o.need = a.need || b.need;
    o.apart = a.apart || b.apart || b.own == 2;
    if (b.own == 0) {
      o.rt = o.rt | t;
      o.rq = o.rq | q;
      o.own = a.own;
    } else {
      o.own = 1;
      if (a.own == 0) {
        o.lt = o.lt | t;
        o.lq = o.lq | q;
      } else if (!keeps(c, t, q)) {
        return -1;
      }
    }
  } else if (a.joined) {
    if (a.need) {
      return -1;
    }
    o.need = b.need;
    o.apart = b.apart;
    if (a.own == 0) {
      o.lt = o.lt | t;
      o.lq = o.lq | q;
    } else if (!keeps(c, t, q)) {
      return -1;
    }
  } else if (!b.joined) {
    // the word they meet at hangs on ignored links alone: no clause reaches it
    if (a.need || b.need) {
      return -1;
    }
    o.apart = a.apart || b.apart;
  } else {
    if (b.need) {
      return -1;
    }
    o.need = a.need;
    o.apart = a.apart || b.own == 2;
    if (b.own == 0) {
      o.rt = o.rt | t;
      o.rq = o.rq | q;
    } else if (!keeps(c, t, q)) {
      return -1;
    }
  }
  if (!clear_of(c, o.lt, o.lq) || !clear_of(c, o.rt, o.rq) || !clear_of(c, t, q)) {
    return -1;
  }
  o.lt = settled(c, o.lt, o.lq);
  o.rt = settled(c, o.rt, o.rq);
  let id = open_id(inout c, o);
  return id;
}

// Whether a whole linkage keeps the rules: nothing left open that something further out would have to close.
private def closes(c: Clauses, id: Int) -> Bool {
  let o = c.open[id];
  return !o.need && (!o.right || keeps(c, o.lt, o.lq));
}

// Two parts that meet at a phrase's head, which may have links open: -1 when a clause inside breaks a rule, or the
// head's own clause has what it may not have. What it still needs may come with its open links.
private def headed(c: Clauses, i: Int, j: Int) -> Int {
  let a = c.open[i];
  let b = c.open[j];
  if (a.need || b.need) {
    return -1;
  }
  var t = a.rt;
  var q = a.rq;
  if (b.right) {
    if (!keeps(c, b.lt, b.lq)) {
      return -1;
    }
  } else {
    t = t | b.lt;
    q = q | b.lq;
  }
  if (!clear_of(c, t, q)) {
    return -1;
  }
  return 0;
}

// The rules a sentence's links can break, each given a bit.
private def number_rules(b: RuleBook, s: Sent, inout c: Clauses) {
  let zero = u64(0);
  var rs: List<U64> = [];
  var ls: List<U64> = [];
  for z in 0 .. b.wide {
    rs.append(zero);
    ls.append(zero);
  }
  for x in s.r.con {
    for z in 0 .. b.wide {
      rs[z] = rs[z] | b.rtrig[x * b.wide + z];
    }
  }
  for x in s.l.con {
    for z in 0 .. b.wide {
      ls[z] = ls[z] | b.ltrig[x * b.wide + z];
    }
  }
  c.bars = zero;
  c.bit_of = [];
  var nb = 0;
  for x in 0 .. len(b.bars) {
    c.bit_of.append(-1);
    if ((rs[x / 64] & ls[x / 64]) >> u64(x % 64) & u64(1) != zero && nb < 64) {
      c.bit_of[x] = nb;
      if (b.bars[x]) {
        c.bars = c.bars | u64(1) << u64(nb);
      }
      nb += 1;
    }
  }
  c.known = table(6);
  c.t = [];
  c.q = [];
  c.open = [];
  c.index = table(8);
  c.links = table(8);
  c.joins = table(8);
}

// --- the least-cost linkages whose clauses keep the rules --------------------------------------------------------------
// What the kept linkages of a part say: whether there are any, their cost in thousandths, the links
// each has and those some has (as (left * 256 + right) * the number of links there are + the
// link's), the entries words are read as (entry * 256 + word), the heads, and the readings, each
// by its links.
private struct Kept {
  found: Bool,
  cost: Int,
  sure: List<Int>,
  some: List<Int>,
  uses: List<Int>,
  heads: List<Int>,
  readings: List<List<Int>>,
}

// Per item, `n0` is where its nodes start; per node, `open` is what it leaves open, `cost` its
// least cost, and `ma`, `mb` and `mt` its makings, from `m0`.
private struct Nodes {
  n0: List<Int>,
  open: List<Int>,
  cost: List<Int>,
  m0: List<Int>,
  ma: List<Int>,
  mb: List<Int>,
  mt: List<Int>,
}

private def nodes() -> Nodes {
  return Nodes([], [], [], [0], [], [], []);
}

// The nodes of the parts up to `upto` that have none yet. Those of a part that cost more than
// `slack` above its least are let go, and with `out` (what the rest costs at least around each
// part) those that make the whole cost more than `most`. `front`: only what the least cost is made
// of is sought, so that of two nodes that cost the same the one that asks no more of what lies
// around it is enough.
private def grow(t: Tables, b: RuleBook, q: Items, inout cl: Clauses, inout n: Nodes, upto: Int, slack: Int, out: List<Int>, most: Int, front: Bool) {
  let shut = open_id(inout cl, Open(false, 0, false, false, false, u64(0), u64(0), u64(0), u64(0)));
  var ids: List<Int> = [];
  var least: List<Int> = [];
  var xo: List<Int> = [];
  var xk: List<Int> = [];
  var xa: List<Int> = [];
  var xb: List<Int> = [];
  var xt: List<Int> = [];
  for i in len(n.n0) .. upto + 1 {
    n.n0.append(len(n.open));
    var lim = q.cost[i] + slack;
    if (len(out) > 0) {
      lim = most - out[i];
    }
    if (q.cost[i] > lim) {
      continue;
    }
    if (q.d0[i] == q.d1[i]) {
      // two words side by side
      n.open.append(shut);
      n.cost.append(0);
      n.m0.append(len(n.ma));
      continue;
    }
    clear(ids);
    clear(least);
    clear(xo);
    clear(xk);
    clear(xa);
    clear(xb);
    clear(xt);
    let kind = q.kind[i];
    for d in q.d0[i] .. q.d1[i] {
      let a = q.da[d];
      let g = q.db[d];
      var k = q.dc[d] + q.cost[a];
      if (g >= 0) {
        k += q.cost[g];
      }
      if (k > lim) {
        continue;
      }
      // what the making says: a link, or the entry a word is read as (from -2 down), or nothing
      var f = 0;
      var says = -1;
      if (kind == 1) {
        f = value(t.kind_of, q.dt[d]);
        says = (q.l[i] * 256 + q.r[i]) * len(t.kname) + f;
      } else if (kind == 2) {
        says = -2 - (q.dt[d] * 256 + q.r[i]);
      } else if (kind == 3) {
        says = -2 - (q.dt[d] * 256 + q.l[g]);
      } else if (kind == 4) {
        says = -2 - (q.dt[d] * 256 + q.l[i]);
      }
      let a1 = nodes_end(n, a);
      for x in n.n0[a] .. a1 {
        if (g >= 0) {
          let g1 = nodes_end(n, g);
          for y in n.n0[g] .. g1 {
            let w = n.cost[x] + n.cost[y] + q.dc[d];
            if (w > lim) {
              continue;
            }
            var z = 0;
            if (kind == 0) {
              z = met(inout cl, n.open[x], n.open[y]);
            } else {
              z = headed(cl, n.open[x], n.open[y]);
            }
            if (z >= 0) {
              xo.append(z);
              xk.append(w);
              xa.append(x);
              xb.append(y);
              xt.append(says);
            }
          }
        } else {
          let w = n.cost[x] + q.dc[d];
          if (w > lim) {
            continue;
          }
          var z = n.open[x];
          if (kind == 1) {
            z = linked(b, inout cl, z, f);
          } else if (kind == 4) {
            if (closes(cl, z)) {
              z = 0;
            } else {
              z = -1;
            }
          }
          if (z >= 0) {
            xo.append(z);
            xk.append(w);
            xa.append(x);
            xb.append(-1);
            xt.append(says);
          }
        }
      }
    }
    for e in 0 .. len(xo) {
      var at = 0;
      while (at < len(ids) && ids[at] != xo[e]) {
        at += 1;
      }
      if (at == len(ids)) {
        ids.append(xo[e]);
        least.append(xk[e]);
      } else {
        least[at] = imin(least[at], xk[e]);
      }
    }
    for at in 0 .. len(ids) {
      if (needless(cl, ids, least, at, front)) {
        continue;
      }
      n.open.append(ids[at]);
      n.cost.append(least[at]);
      for e in 0 .. len(xo) {
        if (xo[e] == ids[at] && xk[e] == least[at]) {
          n.ma.append(xa[e]);
          n.mb.append(xb[e]);
          n.mt.append(xt[e]);
        }
      }
      n.m0.append(len(n.ma));
    }
  }
}

// Whether one of the states `ids` asks no more of what lies around it than the one at `at` and
// costs less (or, `front`, no more): no least-cost linkage holds that one.
private def needless(c: Clauses, ids: List<Int>, least: List<Int>, at: Int, front: Bool) -> Bool {
  for i in 0 .. len(ids) {
    if ((least[i] < least[at] || front && i != at && least[i] == least[at]) && asks_no_more(c, ids[i], ids[at])) {
      return true;
    }
  }
  return false;
}

private def asks_no_more(c: Clauses, i: Int, j: Int) -> Bool {
  let a = c.open[i];
  let b = c.open[j];
  if (a.joined != b.joined || a.own != b.own || a.right != b.right || a.need && !b.need || a.apart && !b.apart) {
    return false;
  }
  // what is triggered in it is in the other, what it has met of the rules that need holds the other's, and what it has
  // met of those that bar is in the other's
  let more = a.lt & ~b.lt | a.rt & ~b.rt | (b.lq & ~a.lq | b.rq & ~a.rq) & ~c.bars | (a.lq & ~b.lq | a.rq & ~b.rq) & c.bars;
  return more == u64(0);
}

private def nodes_end(n: Nodes, i: Int) -> Int {
  if (i + 1 < len(n.n0)) {
    return n.n0[i + 1];
  }
  return len(n.open);
}

private def kept_none() -> Kept {
  return Kept(false, FAR, [], [], [], [], []);
}

private def kept_top(t: Tables, q: Items, top: Int, n: Nodes) -> Kept {
  let last = n.n0[top];
  if (last >= nodes_end(n, top)) {
    return kept_none();
  }
  var heads: List<Int> = [];
  if (q.kind[top] == 3) {
    for d in n.m0[last] .. n.m0[last + 1] {
      let h = (-2 - n.mt[d]) % 256;
      if (!list.contains(heads, h)) {
        heads.append(h);
      }
    }
    list.sort(inout heads);
  }
  var res = Kept(true, n.cost[last], [], [], [], heads, []);
  shared_links(n, last, inout res);
  readings_of(t, n, last, inout res);
  return res;
}

// What the rest of the linkages from `top` costs at least around each part.
private def around(q: Items, top: Int) -> List<Int> {
  var out: List<Int> = [];
  for i in 0 .. top + 1 {
    out.append(FAR);
  }
  out[top] = 0;
  var i = top;
  while (i >= 0) {
    if (out[i] < FAR) {
      for d in q.d0[i] .. q.d1[i] {
        let g = q.db[d];
        var k = out[i] + q.dc[d];
        if (g >= 0) {
          out[g] = imin(out[g], k + q.cost[q.da[d]]);
          k += q.cost[g];
        }
        out[q.da[d]] = imin(out[q.da[d]], k);
      }
    }
    i -= 1;
  }
  return out;
}

private def has_node(n: Nodes, i: Int) -> Bool {
  return n.n0[i] < nodes_end(n, i);
}

// How much more than the least a linkage may cost for the rules to be kept, in thousandths: a whole one, and a phrase.
private const WHOLE_SLACK: Int = 8000;
private const PHRASE_SLACK: Int = 3000;
// The most that is worked out while the phrases of a part of a sentence are sought, in ways a part of one is made. The
// sentences of four megabytes of web pages take less than half of it each; a heading of two hundred capitalized words, any
// of which may hang together, takes seventeen times it.
private const MOST_WORK: Int = 2097152;

// The least-cost linkages of a whole sentence, from its word `first`, whose clauses keep the rules: first those of the
// least cost of all; when none of them does, the least cost at which one does is sought, and all of that cost are kept.
private def kept_whole(r: LinkReader, s: Sent, c: Spans, first: Int, inout cl: Clauses) -> Kept {
  var q = items_of(s);
  let top = whole_part(r.tables, s, c, first, inout q);
  if (top < 0) {
    return kept_none();
  }
  let out = around(q, top);
  number_rules(r.rules, s, inout cl);
  var n = nodes();
  grow(r.tables, r.rules, q, inout cl, inout n, top, 0, out, q.cost[top], false);
  if (has_node(n, top)) {
    return kept_top(r.tables, q, top, n);
  }
  var f = nodes();
  grow(r.tables, r.rules, q, inout cl, inout f, top, 0, out, q.cost[top] + WHOLE_SLACK, true);
  if (!has_node(f, top)) {
    return kept_none();
  }
  n = nodes();
  grow(r.tables, r.rules, q, inout cl, inout n, top, 0, out, f.cost[f.n0[top]], false);
  return kept_top(r.tables, q, top, n);
}

// A phrase: its first and last word, and its kept linkages.
private struct KeptPhrase {
  first: Int,
  last: Int,
  kept: Kept,
}

// The largest phrases of a sentence whose clauses keep the rules, for a sentence whose first word is an empty one: a
// phrase is a stretch of words that all hang together from one of them, its head, which alone may have links still
// open. None lies inside another. `stops`: the words after which a part that takes too much is cut.
private def kept_phrases(r: LinkReader, s: Sent, c: Spans, stops: List<Bool>, inout cl: Clauses) -> List<KeptPhrase> {
  var out: List<KeptPhrase> = [];
  let heads = heads_of(s, c);
  number_rules(r.rules, s, inout cl);
  // per first word the last word of the farthest phrase that starts there or before
  var far: List<Int> = [];
  for i in 0 .. s.n + 1 {
    far.append(0);
  }
  phrases_between(r, s, c, heads, stops, 1, s.n - 1, inout cl, inout far, inout out);
  return out;
}

// Those from word `from` to word `to`, resolved part by part: where a part takes too much it is cut in two and each half is
// read by itself, cut again if it has to be. No phrase reaches over a cut.
private def phrases_between(r: LinkReader, s: Sent, c: Spans, heads: Heads, stops: List<Bool>, from: Int, to: Int, inout cl: Clauses, inout far: List<Int>, inout out: List<KeptPhrase>) {
  let resolved = phrases_of_part(r, s, c, heads, from, to, inout cl, inout far, inout out);
  if (!resolved) {
    let cut = middle_stop(stops, from, to);
    phrases_between(r, s, c, heads, stops, from, cut, inout cl, inout far, inout out);
    phrases_between(r, s, c, heads, stops, cut + 1, to, inout cl, inout far, inout out);
  }
}

// The largest phrases of a part, from the longest down: false when that takes more than MOST_WORK, with those found so far.
private def phrases_of_part(r: LinkReader, s: Sent, c: Spans, heads: Heads, from: Int, to: Int, inout cl: Clauses, inout far: List<Int>, inout out: List<KeptPhrase>) -> Bool {
  var q = items_of(s);
  // the nodes of the least cost, and what the least cost that keeps the rules is made of: phrases share them
  var n = nodes();
  var f = nodes();
  var long = to - from + 1;
  while (long >= 1) {
    for a in from .. to - long + 2 {
      let e = a + long - 1;
      if (far[a] >= e) {
        continue;
      }
      if (long > 1 && len(q.da) + len(n.ma) + len(f.ma) > MOST_WORK) {
        return false;
      }
      let top = phrase_part(r.tables, r.templates, s, c, inout q, a, e, heads);
      if (top < 0) {
        continue;
      }
      grow(r.tables, r.rules, q, inout cl, inout n, top, 0, [], 0, false);
      if (has_node(n, top)) {
        out.append(KeptPhrase(a, e, kept_top(r.tables, q, top, n)));
      } else {
        grow(r.tables, r.rules, q, inout cl, inout f, top, PHRASE_SLACK, [], 0, true);
        if (!has_node(f, top)) {
          continue;
        }
        var m = nodes();
        grow(r.tables, r.rules, q, inout cl, inout m, top, 0, around(q, top), f.cost[f.n0[top]], false);
        out.append(KeptPhrase(a, e, kept_top(r.tables, q, top, m)));
      }
      for i in a .. s.n {
        far[i] = imax(far[i], e);
      }
    }
    long -= 1;
  }
  return true;
}

// The word after which the part from `from` to `to` is cut: the punctuation nearest its middle, or its middle where none
// stands in the half around it.
private def middle_stop(stops: List<Bool>, from: Int, to: Int) -> Int {
  var cut = (from + to) / 2;
  var off = (to - from) / 2;
  for k in from .. to {
    if (stops[k] && abs(2 * k - from - to) < off) {
      off = abs(2 * k - from - to);
      cut = k;
    }
  }
  return cut;
}

// The links of every linkage under a node, and those of some.
private def shared_links(n: Nodes, end: Int, inout res: Kept) {
  var need: List<Bool> = [];
  let nn = len(n.open);
  for i in 0 .. nn {
    need.append(false);
  }
  need[end] = true;
  var some: Map<Int, Bool> = [:];
  var i = nn - 1;
  while (i >= 0) {
    if (need[i]) {
      for d in n.m0[i] .. n.m0[i + 1] {
        need[n.ma[d]] = true;
        if (n.mb[d] >= 0) {
          need[n.mb[d]] = true;
        }
        if (n.mt[d] >= 0) {
          some[n.mt[d]] = true;
        }
      }
    }
    i -= 1;
  }
  var sures: List<List<Int>> = [];
  for i in 0 .. nn {
    var got: List<Int> = [];
    if (need[i]) {
      for d in n.m0[i] .. n.m0[i + 1] {
        var mine = sures[n.ma[d]];
        if (n.mb[d] >= 0) {
          mine = join_sorted(mine, sures[n.mb[d]]);
        }
        if (n.mt[d] >= 0) {
          mine = join_sorted(mine, [n.mt[d]]);
        }
        if (d == n.m0[i]) {
          got = mine;
        } else {
          got = meet(got, mine);
        }
      }
    }
    sures.append(got);
  }
  res.sure = sures[end];
  var all = keys(some);
  list.sort(inout all);
  res.some = all;
}

// Per link of `some` the first of them that joins the same words by the same type: the capital letters its name begins with.
private def by_type(t: Tables, some: List<Int>) -> Map<Int, Int> {
  let nn = len(t.kname);
  var out: Map<Int, Int> = [:];
  var first: Map<String, Int> = [:];
  for x in some {
    let b = bytes(t.kname[x % nn]);
    var k = 0;
    while (k < len(b) && (b[k] >= 65 && b[k] <= 90 || b[k] == 95)) {
      k += 1;
    }
    let key = str(x / nn) + slice(t.kname[x % nn], 0, k);
    if (!has(first, key)) {
      first[key] = x;
    }
    out[x] = unwrap_or(get(first, key), x);
  }
  return out;
}

// The most readings of a phrase that are given.
private const MOST_READINGS: Int = 64;

// The readings under a node whose linkages have the links `res.some`: the sets of links that are the shortest in all, each with
// every link of such a linkage that is one of its own but for the rest of the name; and the entries their words are read as. A
// longer linkage of the same cost has no say in either.
private def readings_of(t: Tables, n: Nodes, end: Int, inout res: Kept) {
  let some = res.some;
  let nn = len(t.kname);
  var need: List<Bool> = [];
  for i in 0 .. end + 1 {
    need.append(false);
  }
  need[end] = true;
  var i = end;
  while (i >= 0) {
    if (need[i]) {
      for d in n.m0[i] .. n.m0[i + 1] {
        need[n.ma[d]] = true;
        if (n.mb[d] >= 0) {
          need[n.mb[d]] = true;
        }
      }
    }
    i -= 1;
  }
  let one_of = by_type(t, some);
  // per node the least length of the links under it, and the sets that have it
  var least: List<Int> = [];
  var sets: List<List<List<Int>>> = [];
  for i in 0 .. end + 1 {
    var mine: List<List<Int>> = [];
    var short = FAR;
    if (need[i] && n.m0[i] == n.m0[i + 1]) {
      mine.append([]);
      short = 0;
    } else if (need[i]) {
      var long: List<Int> = [];
      for d in n.m0[i] .. n.m0[i + 1] {
        let k = length_of(t, n, d, least);
        long.append(k);
        short = imin(short, k);
      }
      for d in n.m0[i] .. n.m0[i + 1] {
        if (long[d - n.m0[i]] > short) {
          continue;
        }
        var link: List<Int> = [];
        if (n.mt[d] >= 0) {
          link = [unwrap_or(get(one_of, n.mt[d]), 0)];
        }
        for a in sets[n.ma[d]] {
          if (len(mine) >= MOST_READINGS) {
            break;
          }
          let left = join_sorted(a, link);
          if (n.mb[d] < 0) {
            add_reading(left, inout mine);
          } else {
            for b in sets[n.mb[d]] {
              add_reading(join_sorted(left, b), inout mine);
            }
          }
        }
      }
    }
    least.append(short);
    sets.append(mine);
  }
  // the links and the entries of the shortest linkages
  var used: List<Bool> = [];
  for i in 0 .. end + 1 {
    used.append(i == end);
  }
  var links: Map<Int, Bool> = [:];
  var uses: Map<Int, Bool> = [:];
  i = end;
  while (i >= 0) {
    if (used[i]) {
      for d in n.m0[i] .. n.m0[i + 1] {
        if (length_of(t, n, d, least) > least[i]) {
          continue;
        }
        used[n.ma[d]] = true;
        if (n.mb[d] >= 0) {
          used[n.mb[d]] = true;
        }
        if (n.mt[d] >= 0) {
          links[n.mt[d]] = true;
        } else if (n.mt[d] < -1) {
          uses[-2 - n.mt[d]] = true;
        }
      }
    }
    i -= 1;
  }
  var out: List<List<Int>> = [];
  for one in sets[end] {
    var mine: List<Int> = [];
    for x in some {
      if (has(links, x) && holds(one, unwrap_or(get(one_of, x), x))) {
        mine.append(x);
      }
    }
    out.append(mine);
  }
  res.readings = out;
  res.uses = keys(uses);
}

// How long the links of the shortest linkage are that is made as `d` says, `least` having that of its parts. The links that hold the
// words of an idiom together are no longer than those inside a word: they count nothing.
private def length_of(t: Tables, n: Nodes, d: Int, least: List<Int>) -> Int {
  let nn = len(t.kname);
  var k = least[n.ma[d]];
  if (n.mb[d] >= 0) {
    k += least[n.mb[d]];
  }
  if (n.mt[d] >= 0 && slice(t.kname[n.mt[d] % nn], 0, 1) != "_") {
    k += n.mt[d] / nn % 256 - n.mt[d] / nn / 256;
  }
  return k;
}

private def add_reading(links: List<Int>, inout to: List<List<Int>>) {
  if (len(to) < MOST_READINGS && !list.contains(to, links)) {
    to.append(links);
  }
}

private def meet(a: List<Int>, b: List<Int>) -> List<Int> {
  var out: List<Int> = [];
  var i = 0;
  var j = 0;
  while (i < len(a) && j < len(b)) {
    if (a[i] == b[j]) {
      out.append(a[i]);
      i += 1;
      j += 1;
    } else if (a[i] < b[j]) {
      i += 1;
    } else {
      j += 1;
    }
  }
  return out;
}

private def join_sorted(a: List<Int>, b: List<Int>) -> List<Int> {
  var out: List<Int> = [];
  var i = 0;
  var j = 0;
  while (i < len(a) || j < len(b)) {
    if (j >= len(b) || i < len(a) && a[i] < b[j]) {
      out.append(a[i]);
      i += 1;
    } else if (i >= len(a) || b[j] < a[i]) {
      out.append(b[j]);
      j += 1;
    } else {
      out.append(a[i]);
      i += 1;
      j += 1;
    }
  }
  return out;
}
)conforma";

}  // namespace

const std::string& links_source() {
  static const std::string text = std::string(kLinks0) + kLinks1 + kLinks2;
  return text;
}

}  // namespace conforma
