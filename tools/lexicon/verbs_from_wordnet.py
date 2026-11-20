"""English verb forms for the English program's lexicon, from WordNet 3.0 (Princeton; a dictionary, no model).

Each single-word verb lemma of index.verb gets its forms by English's regular spelling rules -- -s/-es/-ies, -ed/-d/-ied,
-ing, a final consonant doubled after one short vowel in one syllable -- and verb.exc's irregular forms in their place.
A form is left out where the program already teaches the word, and where it would take a noun for a verb: the base and
its -s form when WordNet lists the base as a noun or an adjective, any form WordNet lists as a noun. Written as the
program's facts: "<form> be verb; <form> form <base>" (and "<form> tense present" for the -s form), "<base> be base".

  python3 -I verbs_from_wordnet.py WORDNET_DIR KNOWN_WORDS > english_verbs.syn
"""
import re, sys
wn, known_path = sys.argv[1], sys.argv[2]
known = set(open(known_path).read().split())
# verbs left out by name (left_out.txt beside this script: the ones the repositories' policy check reads as ML terms)
left_out = set(open(__file__.rsplit("/", 1)[0] + "/left_out.txt").read().split())
def lemmas(pos):
    out = set()
    for line in open(f"{wn}/index.{pos}", encoding="latin-1"):
        if line.startswith(" "): continue
        w = line.split(" ", 1)[0]
        if re.fullmatch(r"[a-z]+", w): out.add(w)
    return out
verbs, nouns, adjs = lemmas("verb"), lemmas("noun"), lemmas("adj") | lemmas("adv")
exc = {}
for line in open(f"{wn}/verb.exc", encoding="latin-1"):
    form, *bases = line.split()
    for b in bases: exc.setdefault(b, set()).add(form)
V = "aeiou"
def cvc(w): return len(w) >= 3 and w[-1] not in V + "wxy" and w[-2] in V and w[-3] not in V and sum(c in V for c in w) == 1
def third(w):
    if re.search(r"(s|x|z|ch|sh)$", w): return w + "es"
    if re.search(r"[^aeiou]y$", w): return w[:-1] + "ies"
    if re.search(r"[^aeiou]o$", w): return w + "es"
    return w + "s"
def past(w):
    if w.endswith("e"): return w + "d"
    if re.search(r"[^aeiou]y$", w): return w[:-1] + "ied"
    if cvc(w): return w + w[-1] + "ed"
    return w + "ed"
def ing(w):
    if w.endswith("ie"): return w[:-2] + "ying"
    if w.endswith("e") and not re.search(r"(ee|ye|oe)$", w) and len(w) > 2: return w[:-1] + "ing"
    if cvc(w): return w + w[-1] + "ing"
    return w + "ing"
facts, taught = [], set(known)
def teach(form, base, present=False):
    if form in taught or form in nouns: return
    taught.add(form)
    facts.append(f"{form} be verb; {form} form {base}" + (f"; {form} tense present" if present else ""))
for b in sorted(verbs):
    if len(b) < 3 or b in known or b in left_out: continue
    nounish = b in nouns or b in adjs
    irregular = exc.get(b, set())
    if not nounish and b not in taught:
        taught.add(b); facts.append(f"{b} be base")
    if not nounish: teach(third(b), b, True)
    for f in sorted(irregular) if irregular else [past(b)]: teach(f, b)
    teach(ing(b), b)
print("\n".join(facts))
