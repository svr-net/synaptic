// synaptic -- the English grammar agent's program: English as the Oxford grammars describe it (S. Greenbaum, The
// Oxford English Grammar, 1996, and its condensed Oxford Reference Grammar, ed. E. Weiner, 2000; B. Aarts, Oxford
// Modern English Grammar, 2011) -- their word classes, their phrases (a head and the words that depend on it), the
// elements of a clause (subject, verb, object, complement, adverbial) and its seven patterns (SV, SVA, SVC, SVO,
// SVOA, SVOC, SVOO), the types of sentence (declarative, interrogative) -- written as facts and rules of the grammar
// memory (qecga/grammar.hpp: capsules, caps and rotors). The grammar's structure is followed; no text of those books.
//
// It is the reader and the writer of the agents (qecga/agents.hpp, qecga/live.hpp): the grammar agent reads a text's
// sentences into facts (the store agent keeps them as capsules) and a question into the reads it asks (the concept
// and answer agents reason from them), and says an answer back in English. Its facts teach the word classes -- each
// word "be" its class, so a class is a cap of that memory and a word is of it where its concept, turned by "be", lies in
// that cap -- and its rules, as in ANTLR, read the words: `x:word` is a word the program teaches no class of, `x:R` a
// match of rule R. The actions quote what is read (<@ ... @>). Nothing of a text is kept but what the actions quote.
//
//   Part I     word classes and their forms: closed classes, endings, verbs (the lexicon)
//   Part II    phrases: the noun phrase (determiners, premodifiers, head, postmodifiers), coordination, the
//              prepositional phrase
//   Part III   clauses: the verb phrase and the seven clause patterns, passives, relative and adverbial clauses
//   Part IV    sentences: declaratives, lists after a colon, interrogatives read by the clause grammar
//   Part V     writing: a fact said back as a sentence (subject-verb concord, the verb's present)
//   Part VI    spelling: what the edge's marks say, a sentence as written, proper names
//   Part VII   interrogatives: the forms that restate a question as its declarative, the gap where its answer stands
//   Part VIII  answers said in the question's own words
#pragma once

namespace synaptic::english {

inline constexpr const char* kEnglish = R"SYN(
# ==== Part I. Word classes (the Oxford grammars: noun, verb -- main and auxiliary, primary and modal --, adjective,
# adverb, pronoun, determiner, preposition, conjunction). A closed class is taught word by word; an open word (a noun,
# an adjective, a verb the lexicon does not list) is of no class, read by its ending where it has one.
# ---- the closed classes: each word its one class
# a verb's particle ("speed up reactions", "break down food"): part of its verb, never of its object
up be particle; down be particle; out be particle
# existential "there" ("there are 8 ounces in a cup"): it names nothing
there be existential
the be determiner; a be determiner; an be determiner; this be determiner; these be determiner; those be determiner
some be determiner; any be determiner; every be determiner; each be determiner; all be determiner; both be determiner
either be determiner; neither be determiner; another be determiner; such be determiner; much be determiner
many be determiner; few be determiner; several be determiner; most be determiner; more be determiner
less be determiner; other be determiner; same be determiner; own be determiner; only be determiner; very be determiner
my be determiner; one be determiner; two be determiner; three be determiner; first be determiner

your be possessive; his be possessive; her be possessive; its be possessive; our be possessive; their be possessive

in be preposition; on be preposition; at be preposition; by be preposition; for be preposition; with be preposition
about be preposition; against be preposition; between be preposition; into be preposition; through be preposition
during be preposition; before be preposition; after be preposition; above be preposition; below be preposition
to be preposition; from be preposition; of be preposition; off be preposition; over be preposition
under be preposition; near be preposition; across be preposition; along be preposition; around be preposition
among be preposition; behind be preposition; beside be preposition; beyond be preposition; inside be preposition
outside be preposition; within be preposition; without be preposition; upon be preposition; via be preposition
onto be preposition; toward be preposition; towards be preposition; throughout be preposition; despite be preposition
like be preposition; as be preposition; than be preposition; per be preposition; until be preposition
since be preposition; except be preposition; including be preposition; due be preposition

is be copula; are be copula; was be copula; were be copula; be be copula; been be copula; being be copula
am be copula; become be copula; becomes be copula; became be copula; remain be copula; remains be copula

do be auxiliary; does be auxiliary; did be auxiliary; have be auxiliary; has be auxiliary; had be auxiliary
will be auxiliary; would be auxiliary; can be auxiliary; could be auxiliary; may be auxiliary; might be auxiliary
must be auxiliary; shall be auxiliary; should be auxiliary; cannot be auxiliary

not be denial; never be denial; no be denial
# nouns whose final "s" is their own, not a plural's: each its own singular
species singular species; series singular series; means singular means; news singular news; lens singular lens; gas singular gas
bus singular bus; plus singular plus; atlas singular atlas; bias singular bias; chaos singular chaos; canvas singular canvas
alias singular alias; biceps singular biceps; triceps singular triceps; forceps singular forceps; diabetes singular diabetes
rabies singular rabies; measles singular measles; herpes singular herpes; feces singular feces; molasses singular molasses
headquarters singular headquarters; scissors singular scissors; pants singular pants; clothes singular clothes; mumps singular mumps
# ---- endings: a word the program teaches nothing of is read by its ending -- the longest one taught here that it ends
# in, where the word is longer than three letters and at least two longer than the ending. "mark": the class the ending
# says, three letters before it at least ("-ize", "-ify", "-ed": a verb's form; "-ly": an adverb; "-eed", "-ing": none). "stem": what the ending stands
# for in the word's stem ("none": nothing) -- a form's base ("neutralizes": "neutralize"; of two, "named": "nam" or
# "name", the one taught as a base), a plural's singular. "plural": an ending a noun's plural may have ("-ss", "-us",
# "-is", "-ics" stand for themselves: no plural's)
# only a word longer than three letters has an ending, and only where it leaves a stem of two letters at least; a word
# of no class takes the class its ending marks where three letters at least come before it
_ending word-longer-than 3; _ending stem-at-least 2; _mark stem-at-least 3
ize be ending; ize mark verb; izes be ending; izes mark verb; izes stem ize; ized be ending; ized mark verb
ized stem ize; izing be ending; izing mark verb; izing stem ize; ised be ending; ised mark verb; ised stem ise
ising be ending; ising mark verb; ising stem ise; ify be ending; ify mark verb; ifies be ending; ifies mark verb
ifies stem ify; ified be ending; ified mark verb; ified stem ify; ifying be ending; ifying mark verb; ifying stem ify
ed be ending; ed mark verb; ed stem none; ed stem e; ied be ending; ied mark verb; ied stem y; eed be ending
ing be ending; ing stem none; ing stem e
ly be ending; ly mark adverb; ily be ending; ply be ending; aly be ending
# nouns in "-ly" (butterfly, dragonfly, firefly, housefly, assembly, monopoly): endings that mark nothing ("briefly",
# "chiefly", "humbly" stay adverbs)
erfly be ending; onfly be ending; refly be ending; sefly be ending; sembly be ending; opoly be ending
s be ending; s be plural; s stem none; ies be ending; ies be plural; ies stem y; sses be ending; sses be plural
sses stem ss; shes be ending; shes be plural; shes stem sh; ches be ending; ches be plural; ches stem ch
xes be ending; xes be plural; xes stem x; zes be ending; zes be plural; zes stem z; ss be ending; ss be plural
ss stem ss; us be ending; us be plural; us stem us; is be ending; is be plural; is stem is; ics be ending
ics be plural; ics stem ics; 's be ending; 's be plural; 's stem 's
# plurals no ending says: each its singular ("-ves" of "-f", "-fe"; "-uses" of "-us")
lives singular life; wives singular wife; knives singular knife; leaves singular leaf; wolves singular wolf
halves singular half; shelves singular shelf; selves singular self; calves singular calf; loaves singular loaf
thieves singular thief; elves singular elf; sheaves singular sheaf; scarves singular scarf; hooves singular hoof
viruses singular virus; buses singular bus; bonuses singular bonus; campuses singular campus; statuses singular status
censuses singular census; fetuses singular fetus; geniuses singular genius; octopuses singular octopus
sinuses singular sinus; surpluses singular surplus; apparatuses singular apparatus; prospectuses singular prospectus
choruses singular chorus; citruses singular citrus; walruses singular walrus; cactuses singular cactus
# a question's gap, as the reader keeps it ("qgap"): what the question asks, read where a concept is
qgap be gap
# a comma, as the reader keeps it ("_c"): it parts a list ("tree rings, ice cores, and varves") and an aside
_c be comma
# the reader's other marks (wordsWithMarks): an opening bracket "_o", a closing one "_x", a blank "_b", a word cut at a
# hyphen "_h" after it; each, and a comma, a mark of punctuation. A blank is the question's gap, said as "what".
_c be punctuation; _o be punctuation; _x be punctuation; _b be punctuation; _h be punctuation
_o be opening; _o be bracket; _x be closing; _x be bracket; _b be blank; _h be cut
_o be spellmark; _x be spellmark; _b be spellmark; _h be spellmark
_b said-as what

that be conjunction; and be conjunction; or be conjunction; and be joining; or be joining; plus be joining; but be conjunction; nor be conjunction; so be conjunction
yet be conjunction; because be conjunction; although be conjunction; though be conjunction; while be conjunction
if be conjunction; unless be conjunction; whether be conjunction; then be conjunction

it be pronoun; they be pronoun; them be pronoun; he be pronoun; she be pronoun; him be pronoun; we be pronoun
us be pronoun; you be pronoun; i be pronoun; me be pronoun; itself be pronoun; themselves be pronoun

# a name given ("is called the lumen", "tissues called tendons"): the word that gives it
called be naming; named be naming; termed be naming; dubbed be naming
named be verb; termed be verb; dubbed be verb
# how a verb holds ("is able to transmit"); "unable", "unwilling" deny it
able be modal; likely be modal; sure be modal; certain be modal; willing be modal
unable be unable; unlikely be unable; unwilling be unable
# a clause after a verb that opens a role of it ("form when nitrogen and oxygen combine"): its word the role
when be subordinate; whenever be subordinate; while be subordinate; because be subordinate; if be subordinate
unless be subordinate
# a number said in words, no determiner: a noun phrase's modifier or head ("four weeks", "in four"); the words that
# count, these and the determiners that do, what a list after a colon counts
four be numeral; five be numeral; six be numeral; seven be numeral; eight be numeral; nine be numeral; ten be numeral
eleven be numeral; twelve be numeral
two be cardinal; three be cardinal; several be cardinal; many be cardinal; both be cardinal
# "when" and "where" ask where a verb's fact opens (its "in"): a class of their own, read by their own alternatives
when be whereabout; where be whereabout
# "means" says what a word is (its own alternative reads it): a class of its own, never a verb of a clause
means be meaning
which be wh; who be wh; whom be wh; whose be wh; what be wh; why be wh; how be wh
# the interrogative determiners: a wh word that opens a noun phrase ("what type of energy", "which team")
which be interrogative; what be interrogative; whose be interrogative

also be adverb; often be adverb; usually be adverb; always be adverb; sometimes be adverb; generally be adverb
just be adverb; even be adverb; however be adverb; therefore be adverb; thus be adverb; still be adverb
already be adverb; far be adverb; quite be adverb; rather be adverb; too be adverb; mostly be adverb; mainly be adverb
typically be adverb; commonly be adverb; known be adverb; else be adverb; here be adverb; instead be adverb; meanwhile be adverb
probably be adverb; actually be adverb; almost be adverb; nearly be adverb; really be adverb; highly be adverb
merely be adverb; simply be adverb; currently be adverb; recently be adverb; particularly be adverb
especially be adverb; extremely be adverb; largely be adverb; primarily be adverb; essentially be adverb
basically be adverb; widely be adverb; roughly be adverb; approximately be adverb; exactly be adverb
directly be adverb; completely be adverb; entirely be adverb; relatively be adverb; slightly be adverb
significantly be adverb; increasingly be adverb; normally be adverb; frequently be adverb; rarely be adverb
originally be adverb; previously be adverb; eventually be adverb; finally be adverb; clearly be adverb
certainly be adverb; perhaps be adverb; now be adverb; actively be adverb; fairly be adverb; truly be adverb

# ---- verbs: the forms of the common ones, each a verb and a form of its verb ("kills be verb; kills form kill"): what
# is read is written in the form it is a form of; the verb itself a base ("kill be base")

accepted be verb; accepted form accept; accepting be verb; accepting form accept; accepts be verb; accepts form accept
added be verb; added form add; adding be verb; adding form add; adds be verb; adds form add; affected be verb
affected form affect; affecting be verb; affecting form affect; affects be verb; affects form affect; allowed be verb
allowed form allow; allowing be verb; allowing form allow; allows be verb; allows form allow; appeared be verb
appeared form appear; appearing be verb; appearing form appear; appears be verb; appears form appear; applied be verb
applied form apply; applies be verb; applies form apply; applying be verb; applying form apply; arised be verb
arised form arise; arises be verb; arises form arise; arising be verb; arising form arise; asked be verb
asked form ask; asking be verb; asking form ask; asks be verb; asks form ask; attached be verb; attached form attach
attaches be verb; attaches form attach; attaching be verb; attaching form attach; attracted be verb
attracted form attract; attracting be verb; attracting form attract; attracts be verb; attracts form attract
begined be verb; begined form begin; begining be verb; begining form begin; begins be verb; begins form begin
believed be verb; believed form believe; believes be verb; believes form believe; believing be verb
believing form believe; belonged be verb; belonged form belong; belonging be verb; belonging form belong
belongs be verb; belongs form belong; binded be verb; binded form bind; binding be verb; binding form bind
binds be verb; binds form bind; breaked be verb; breaked form break; breaking be verb; breaking form break
born be verb; born form bear; bore be verb; bore form bear; bears be verb; bears form bear
speeds be verb; speeds form speed; sped be verb; sped form speed; speeding be verb; speeding form speed
breaks be verb; breaks form break; bringed be verb; bringed form bring; bringing be verb; bringing form bring
brings be verb; brings form bring; builded be verb; builded form build; building be verb; building form build
builds be verb; builds form build; burned be verb; burned form burn; burning be verb; burning form burn; burns be verb
burns form burn; buyed be verb; buyed form buy; buying be verb; buying form buy; buys be verb; buys form buy
calling be verb; calling form call; calls be verb; calls form call; carried be verb; carried form carry
carries be verb; carries form carry; carrying be verb; carrying form carry; catched be verb; catched form catch
catches be verb; catches form catch; catching be verb; catching form catch; caused be verb; caused form cause
causes be verb; causes form cause; causing be verb; causing form cause; changed be verb; changed form change
changes be verb; changes form change; changing be verb; changing form change; choosed be verb; choosed form choose
chooses be verb; chooses form choose; choosing be verb; choosing form choose; classified be verb
classified form classify; classifies be verb; classifies form classify; classifying be verb; classifying form classify
collected be verb; collected form collect; collecting be verb; collecting form collect; collects be verb
collects form collect; combined be verb; combined form combine; combines be verb; combines form combine
combining be verb; combining form combine; comed be verb; comed form come; comes be verb; comes form come
coming be verb; coming form come; compared be verb; compared form compare; compares be verb; compares form compare
comparing be verb; comparing form compare; competed be verb; competed form compete; competes be verb
competes form compete; competing be verb; competing form compete; connected be verb; connected form connect
connecting be verb; connecting form connect; connects be verb; connects form connect; consisted be verb
consisted form consist; consisting be verb; consisting form consist; consists be verb; consists form consist
consumed be verb; consumed form consume; consumes be verb; consumes form consume; consuming be verb
consuming form consume; contained be verb; contained form contain; containing be verb; containing form contain
contains be verb; contains form contain; continued be verb; continued form continue; continues be verb
continues form continue; continuing be verb; continuing form continue; contracted be verb; contracted form contract
contracting be verb; contracting form contract; contracts be verb; contracts form contract; controled be verb
controled form control; controling be verb; controling form control; controls be verb; controls form control
converted be verb; converted form convert; converting be verb; converting form convert; converts be verb
converts form convert; cooled be verb; cooled form cool; cooling be verb; cooling form cool; cools be verb
cools form cool; covered be verb; covered form cover; covering be verb; covering form cover; covers be verb
covers form cover; created be verb; created form create; creates be verb; creates form create; creating be verb
creating form create; crossed be verb; crossed form cross; crosses be verb; crosses form cross; crossing be verb
crossing form cross; damaged be verb; damaged form damage; damages be verb; damages form damage; damaging be verb
damaging form damage; decided be verb; decided form decide; decides be verb; decides form decide; deciding be verb
deciding form decide; decreased be verb; decreased form decrease; decreases be verb; decreases form decrease
decreasing be verb; decreasing form decrease; defended be verb; defended form defend; defending be verb
defending form defend; defends be verb; defends form defend; defined be verb; defined form define; defines be verb
defines form define; defining be verb; defining form define; depended be verb; depended form depend; depending be verb
depending form depend; depends be verb; depends form depend; deposited be verb; deposited form deposit
depositing be verb; depositing form deposit; deposits be verb; deposits form deposit; described be verb
described form describe; describes be verb; describes form describe; describing be verb; describing form describe
destroyed be verb; destroyed form destroy; destroying be verb; destroying form destroy; destroys be verb
destroys form destroy; detected be verb; detected form detect; detecting be verb; detecting form detect
detects be verb; detects form detect; determined be verb; determined form determine; determines be verb
determines form determine; determining be verb; determining form determine; developed be verb; developed form develop
developing be verb; developing form develop; develops be verb; develops form develop; died be verb; died form die
dies be verb; dies form die; diing be verb; diing form die; differed be verb; differed form differ; differing be verb
differing form differ; differs be verb; differs form differ; digested be verb; digested form digest; digesting be verb
digesting form digest; digests be verb; digests form digest; discovered be verb; discovered form discover
discovering be verb; discovering form discover; discovers be verb; discovers form discover; dissolved be verb
dissolved form dissolve; dissolves be verb; dissolves form dissolve; dissolving be verb; dissolving form dissolve
distributed be verb; distributed form distribute; distributes be verb; distributes form distribute
distributing be verb; distributing form distribute; divided be verb; divided form divide; divides be verb
divides form divide; dividing be verb; dividing form divide; drawed be verb; drawed form draw; drawing be verb
drawing form draw; draws be verb; draws form draw; drinked be verb; drinked form drink; drinking be verb
drinking form drink; drinks be verb; drinks form drink; drived be verb; drived form drive; drives be verb
drives form drive; driving be verb; driving form drive; eated be verb; eated form eat; eating be verb; eating form eat
eats be verb; eats form eat; emits be verb; emits form emit; emitted be verb; emitted form emit; emitting be verb
emitting form emit; enabled be verb; enabled form enable; enables be verb; enables form enable; enabling be verb
enabling form enable; ended be verb; ended form end; ending be verb; ending form end; ends be verb; ends form end
entered be verb; entered form enter; entering be verb; entering form enter; enters be verb; enters form enter
escaped be verb; escaped form escape; escapes be verb; escapes form escape; escaping be verb; escaping form escape
evolved be verb; evolved form evolve; evolves be verb; evolves form evolve; evolving be verb; evolving form evolve
existed be verb; existed form exist; existing be verb; existing form exist; exists be verb; exists form exist
expanded be verb; expanded form expand; expanding be verb; expanding form expand; expands be verb; expands form expand
explained be verb; explained form explain; explaining be verb; explaining form explain; explains be verb
explains form explain; expressed be verb; expressed form express; expresses be verb; expresses form express
expressing be verb; expressing form express; extended be verb; extended form extend; extending be verb
extending form extend; extends be verb; extends form extend; falled be verb; falled form fall; falling be verb
falling form fall; falls be verb; falls form fall; feeded be verb; feeded form feed; feeding be verb
feeding form feed; feeds be verb; feeds form feed; feeled be verb; feeled form feel; feeling be verb
feeling form feel; feels be verb; feels form feel; fighted be verb; fighted form fight; fighting be verb
fighting form fight; fights be verb; fights form fight; filled be verb; filled form fill; filling be verb
filling form fill; fills be verb; fills form fill; finded be verb; finded form find; finding be verb
finding form find; finds be verb; finds form find; flowed be verb; flowed form flow; flowing be verb
flowing form flow; flows be verb; flows form flow; flied be verb; flied form fly; flies be verb; flies form fly
flying be verb; flying form fly; followed be verb; followed form follow; following be verb; following form follow
follows be verb; follows form follow; formed be verb; formed form form; forming be verb; forming form form
forms be verb; forms form form; gets be verb; gets form get; getted be verb; getted form get; getting be verb
getting form get; gived be verb; gived form give; gives be verb; gives form give; giving be verb; giving form give
goed be verb; goed form go; goes be verb; goes form go; going be verb; going form go; growed be verb; growed form grow
growing be verb; growing form grow; grows be verb; grows form grow; happened be verb; happened form happen
happening be verb; happening form happen; happens be verb; happens form happen; hated be verb; hated form hate
hates be verb; hates form hate; hating be verb; hating form hate; heared be verb; heared form hear; hearing be verb
hearing form hear; hears be verb; hears form hear; helped be verb; helped form help; helping be verb
helping form help; helps be verb; helps form help; holded be verb; holded form hold; holding be verb
holding form hold; holds be verb; holds form hold; hunted be verb; hunted form hunt; hunting be verb
hunting form hunt; hunts be verb; hunts form hunt; identified be verb; identified form identify; identifies be verb
identifies form identify; identifying be verb; identifying form identify; included be verb; included form include
includes be verb; includes form include; increased be verb; increased form increase; increases be verb
increases form increase; increasing be verb; increasing form increase; indicated be verb; indicated form indicate
indicates be verb; indicates form indicate; indicating be verb; indicating form indicate; influenced be verb
influenced form influence; influences be verb; influences form influence; influencing be verb
influencing form influence; inherited be verb; inherited form inherit; inheriting be verb; inheriting form inherit
inherits be verb; inherits form inherit; inhibited be verb; inhibited form inhibit; inhibiting be verb
inhibiting form inhibit; inhibits be verb; inhibits form inhibit; involved be verb; involved form involve
involves be verb; involves form involve; involving be verb; involving form involve; joined be verb; joined form join
joining be verb; joining form join; joins be verb; joins form join; keeped be verb; keeped form keep; keeping be verb
keeping form keep; keeps be verb; keeps form keep; killed be verb; killed form kill; killing be verb
killing form kill; kills be verb; kills form kill; knowed be verb; knowed form know; knowing be verb
knowing form know; knows be verb; knows form know; lacked be verb; lacked form lack; lacking be verb
lacking form lack; lacks be verb; lacks form lack; lasted be verb; lasted form last; lasting be verb
lasting form last; lasts be verb; lasts form last; leaded be verb; leaded form lead; leading be verb
leading form lead; leads be verb; leads form lead; learned be verb; learned form learn; learning be verb
learning form learn; learns be verb; learns form learn; leaved be verb; leaved form leave; leaves be verb
leaves form leave; leaving be verb; leaving form leave; lied be verb; lied form lie; lies be verb; lies form lie
liing be verb; liing form lie; lived be verb; lived form live; lives be verb; lives form live; living be verb
living form live; looked be verb; looked form look; looking be verb; looking form look; looks be verb; looks form look
losed be verb; losed form lose; loses be verb; loses form lose; losing be verb; losing form lose; loved be verb
loved form love; loves be verb; loves form love; loving be verb; loving form love; maintained be verb
maintained form maintain; maintaining be verb; maintaining form maintain; maintains be verb; maintains form maintain
maked be verb; maked form make; makes be verb; makes form make; making be verb; making form make; measured be verb
measured form measure; measures be verb; measures form measure; measuring be verb; measuring form measure
meeted be verb; meeted form meet; meeting be verb; meeting form meet; meets be verb; meets form meet; melted be verb
melted form melt; melting be verb; melting form melt; melts be verb; melts form melt; migrated be verb
migrated form migrate; migrates be verb; migrates form migrate; migrating be verb; migrating form migrate
mixed be verb; mixed form mix; mixes be verb; mixes form mix; mixing be verb; mixing form mix; moved be verb
moved form move; moves be verb; moves form move; moving be verb; moving form move; needed be verb; needed form need
needing be verb; needing form need; needs be verb; needs form need; noted be verb; noted form note; notes be verb
notes form note; noting be verb; noting form note; observed be verb; observed form observe; observes be verb
observes form observe; observing be verb; observing form observe; obtained be verb; obtained form obtain
obtaining be verb; obtaining form obtain; obtains be verb; obtains form obtain; occured be verb; occured form occur
occuring be verb; occuring form occur; occurs be verb; occurs form occur; offered be verb; offered form offer
offering be verb; offering form offer; offers be verb; offers form offer; openned be verb; openned form open
openning be verb; openning form open; opens be verb; opens form open; passed be verb; passed form pass; passes be verb
passes form pass; passing be verb; passing form pass; payed be verb; payed form pay; paying be verb; paying form pay
pays be verb; pays form pay; performed be verb; performed form perform; performing be verb; performing form perform
performs be verb; performs form perform; picked be verb; picked form pick; picking be verb; picking form pick
picks be verb; picks form pick; prefered be verb; prefered form prefer; prefering be verb; prefering form prefer
prefers be verb; prefers form prefer; predicted be verb; predicted form predict; predicting be verb
predicting form predict; predicts be verb; predicts form predict; prepared be verb; prepared form prepare
prepares be verb; prepares form prepare; preparing be verb; preparing form prepare; prevented be verb
prevented form prevent; preventing be verb; preventing form prevent; prevents be verb; prevents form prevent
produced be verb; produced form produce; produces be verb; produces form produce; producing be verb
producing form produce; protected be verb; protected form protect; protecting be verb; protecting form protect
protects be verb; protects form protect; provided be verb; provided form provide; provides be verb
provides form provide; providing be verb; providing form provide; pulled be verb; pulled form pull; pulling be verb
pulling form pull; pulls be verb; pulls form pull; pushed be verb; pushed form push; pushes be verb; pushes form push
pushing be verb; pushing form push; raised be verb; raised form raise; raises be verb; raises form raise
raising be verb; raising form raise; reached be verb; reached form reach; reaches be verb; reaches form reach
reaching be verb; reaching form reach; reacted be verb; reacted form react; reacting be verb; reacting form react
reacts be verb; reacts form react; readed be verb; readed form read; reading be verb; reading form read; reads be verb
reads form read; received be verb; received form receive; receives be verb; receives form receive; receiving be verb
receiving form receive; reduced be verb; reduced form reduce; reduces be verb; reduces form reduce; reducing be verb
reducing form reduce; reflected be verb; reflected form reflect; reflecting be verb; reflecting form reflect
reflects be verb; reflects form reflect; regulated be verb; regulated form regulate; regulates be verb
regulates form regulate; regulating be verb; regulating form regulate; released be verb; released form release
releases be verb; releases form release; releasing be verb; releasing form release; relied be verb; relied form rely
relies be verb; relies form rely; relying be verb; relying form rely; removed be verb; removed form remove
removes be verb; removes form remove; removing be verb; removing form remove; repeated be verb; repeated form repeat
repeating be verb; repeating form repeat; repeats be verb; repeats form repeat; replaced be verb
replaced form replace; replaces be verb; replaces form replace; replacing be verb; replacing form replace
reproduced be verb; reproduced form reproduce; reproduces be verb; reproduces form reproduce; reproducing be verb
reproducing form reproduce; required be verb; required form require; requires be verb; requires form require
requiring be verb; requiring form require; responded be verb; responded form respond; responding be verb
responding form respond; responds be verb; responds form respond; runned be verb; runned form run; running be verb
running form run; runs be verb; runs form run; saved be verb; saved form save; saves be verb; saves form save
saving be verb; saving form save; sayed be verb; sayed form say; saying be verb; saying form say; says be verb
says form say; seed be verb; seed form see; sees be verb; sees form see; seing be verb; seing form see; seemed be verb
seemed form seem; seeming be verb; seeming form seem; seems be verb; seems form seem; selled be verb; selled form sell
selling be verb; selling form sell; sells be verb; sells form sell; sended be verb; sended form send; sending be verb
sending form send; sends be verb; sends form send; separated be verb; separated form separate; separates be verb
separates form separate; separating be verb; separating form separate; served be verb; served form serve
serves be verb; serves form serve; serving be verb; serving form serve; shared be verb; shared form share
shares be verb; shares form share; sharing be verb; sharing form share; shined be verb; shined form shine
shines be verb; shines form shine; shining be verb; shining form shine; showed be verb; showed form show
showing be verb; showing form show; shows be verb; shows form show; shrinked be verb; shrinked form shrink
shrinking be verb; shrinking form shrink; shrinks be verb; shrinks form shrink; sits be verb; sits form sit
sitted be verb; sitted form sit; sitting be verb; sitting form sit; sleeped be verb; sleeped form sleep
sleeping be verb; sleeping form sleep; sleeps be verb; sleeps form sleep; slowed be verb; slowed form slow
slowing be verb; slowing form slow; slows be verb; slows form slow; solved be verb; solved form solve; solves be verb
solves form solve; solving be verb; solving form solve; speaked be verb; speaked form speak; speaking be verb
speaking form speak; speaks be verb; speaks form speak; spended be verb; spended form spend; spending be verb
spending form spend; spends be verb; spends form spend; standed be verb; standed form stand; standing be verb
standing form stand; stands be verb; stands form stand; started be verb; started form start; starting be verb
starting form start; starts be verb; starts form start; stayed be verb; stayed form stay; staying be verb
staying form stay; stays be verb; stays form stay; stimulated be verb; stimulated form stimulate; stimulates be verb
stimulates form stimulate; stimulating be verb; stimulating form stimulate; stopped be verb; stopped form stop
stopping be verb; stopping form stop; stops be verb; stops form stop; stored be verb; stored form store
stores be verb; stores form store; storing be verb; storing form store; suggested be verb; suggested form suggest
suggesting be verb; suggesting form suggest; suggests be verb; suggests form suggest; supplied be verb
supplied form supply; supplies be verb; supplies form supply; supplying be verb; supplying form supply
supported be verb; supported form support; supporting be verb; supporting form support; supports be verb
supports form support; surrounded be verb; surrounded form surround; surrounding be verb; surrounding form surround
surrounds be verb; surrounds form surround; survived be verb; survived form survive; survives be verb
survives form survive; surviving be verb; surviving form survive; taked be verb; taked form take; takes be verb
takes form take; taking be verb; taking form take; talked be verb; talked form talk; talking be verb
talking form talk; talks be verb; talks form talk; teached be verb; teached form teach; teaches be verb
teaches form teach; teaching be verb; teaching form teach; telled be verb; telled form tell; telling be verb
telling form tell; tells be verb; tells form tell; tended be verb; tended form tend; tending be verb
tending form tend; tends be verb; tends form tend; thinked be verb; thinked form think; thinking be verb
thinking form think; thinks be verb; thinks form think; throwed be verb; throwed form throw; throwing be verb
throwing form throw; throws be verb; throws form throw; transfered be verb; transfered form transfer
transfering be verb; transfering form transfer; transfers be verb; transfers form transfer; transformed be verb
transformed form transform; transforming be verb; transforming form transform; transforms be verb
transforms form transform; transmited be verb; transmited form transmit; transmiting be verb
transmiting form transmit; transmits be verb; transmits form transmit; transported be verb; transported form transport
transporting be verb; transporting form transport; transports be verb; transports form transport; traveled be verb
traveled form travel; traveling be verb; traveling form travel; travels be verb; travels form travel; treated be verb
treated form treat; treating be verb; treating form treat; treats be verb; treats form treat; tried be verb
tried form try; tries be verb; tries form try; trying be verb; trying form try; turned be verb; turned form turn
turning be verb; turning form turn; turns be verb; turns form turn; understanded be verb; understanded form understand
understanding be verb; understanding form understand; understands be verb; understands form understand
undergoed be verb; undergoed form undergo; undergoes be verb; undergoes form undergo; undergoing be verb
undergoing form undergo; used be verb; used form use; uses be verb; uses form use; using be verb; using form use
varied be verb; varied form vary; varies be verb; varies form vary; varying be verb; varying form vary; waited be verb
waited form wait; waiting be verb; waiting form wait; waits be verb; waits form wait; walked be verb; walked form walk
walking be verb; walking form walk; walks be verb; walks form walk; wanted be verb; wanted form want; wanting be verb
wanting form want; wants be verb; wants form want; warmed be verb; warmed form warm; warming be verb
warming form warm; warms be verb; warms form warm; washed be verb; washed form wash; washes be verb; washes form wash
washing be verb; washing form wash; watched be verb; watched form watch; watches be verb; watches form watch
watching be verb; watching form watch; weared be verb; weared form wear; wearing be verb; wearing form wear
wears be verb; wears form wear; winned be verb; winned form win; winning be verb; winning form win; wins be verb
wins form win; worked be verb; worked form work; working be verb; working form work; works be verb; works form work
writed be verb; writed form write; writes be verb; writes form write; writing be verb; writing form write
yielded be verb; yielded form yield; yielding be verb; yielding form yield; yields be verb; yields form yield
ate be verb; ate form eat; began be verb; began form begin; bought be verb; bought form buy; brought be verb
brought form bring; built be verb; built form build; caught be verb; caught form catch; chose be verb
chose form choose; came be verb; came form come; drew be verb; drew form draw; drank be verb; drank form drink
drove be verb; drove form drive; fell be verb; fell form fall; fed be verb; fed form feed; felt be verb
felt form feel; fought be verb; fought form fight; flew be verb; flew form fly; forgot be verb; forgot form forget
froze be verb; froze form freeze; gave be verb; gave form give; went be verb; went form go; grew be verb
grew form grow; heard be verb; heard form hear; hid be verb; hid form hide; held be verb; held form hold; kept be verb
kept form keep; knew be verb; knew form know; laid be verb; laid form lay; led be verb; led form lead; left be verb
left form leave; lost be verb; lost form lose; made be verb; made form make; meant be verb; meant form mean
met be verb; met form meet; paid be verb; paid form pay; ran be verb; ran form run
said be verb; said form say; saw be verb; saw form see; sold be verb; sold form sell; sent be verb; sent form send
shook be verb; shook form shake; shone be verb; shone form shine; sat be verb; sat form sit; slept be verb
slept form sleep; spoke be verb; spoke form speak; spent be verb; spent form spend; stood be verb; stood form stand
stole be verb; stole form steal; struck be verb; struck form strike; swam be verb; swam form swim; took be verb
took form take; taught be verb; taught form teach; told be verb; told form tell; thought be verb; thought form think
threw be verb; threw form throw; understood be verb; understood form understand; woke be verb; woke form wake
wore be verb; wore form wear; won be verb; won form win; wrote be verb; wrote form write; found be verb
found form find; got be verb; got form get; gone be verb; gone form go; taken be verb; taken form take; given be verb
given form give; seen be verb; seen form see; grown be verb; grown form grow; shown be verb; shown form show
written be verb; written form write; eaten be verb; eaten form eat; broken be verb; broken form break; chosen be verb
chosen form choose; driven be verb; driven form drive; fallen be verb; fallen form fall; flown be verb; flown form fly
spoken be verb; spoken form speak; begun be verb; begun form begin; drawn be verb
done be verb; done form do; proven be verb; proven form prove
drawn form draw; thrown be verb; thrown form throw; worn be verb; worn form wear; undergone be verb
undergone form undergo; arose be verb; arose form arise; arisen be verb; arisen form arise; bound be verb
bound form bind; lain be verb; lain form lie; dealt be verb
dealt form deal; sought be verb; sought form seek; withdrew be verb; withdrew form withdraw; overcame be verb
overcame form overcome; shrank be verb; shrank form shrink; sank be verb; sank form sink; sang be verb; sang form sing
rang be verb; rang form ring; bit be verb; bit form bite; bitten be verb; bitten form bite; hidden be verb
hidden form hide; stolen be verb; stolen form steal; frozen be verb; frozen form freeze; forgotten be verb
forgotten form forget; woken be verb; woken form wake; swum be verb; swum form swim; drunk be verb; drunk form drink

chased be verb; chased form chase; chases be verb; chases form chase; chasing be verb; chasing form chase
orbited be verb; orbited form orbit; orbiting be verb; orbiting form orbit; orbits be verb; orbits form orbit
spreaded be verb; spreaded form spread; spreading be verb; spreading form spread; spreads be verb; spreads form spread
trained be verb; trained form train; training be verb; training form train; trains be verb; trains form train
absorbed be verb; absorbed form absorb; absorbing be verb; absorbing form absorb; absorbs be verb; absorbs form absorb
breathed be verb; breathed form breathe; breathes be verb; breathes form breathe; breathing be verb
breathing form breathe; erupted be verb; erupted form erupt; erupting be verb; erupting form erupt; erupts be verb
erupts form erupt; fertilized be verb; fertilized form fertilize; fertilizes be verb; fertilizes form fertilize
fertilizing be verb; fertilizing form fertilize; germinated be verb; germinated form germinate; germinates be verb
germinates form germinate; germinating be verb; germinating form germinate; hatched be verb; hatched form hatch
hatches be verb; hatches form hatch; hatching be verb; hatching form hatch; heated be verb; heated form heat
heating be verb; heating form heat; heats be verb; heats form heat; infected be verb; infected form infect
infecting be verb; infecting form infect; infects be verb; infects form infect; leaked be verb; leaked form leak
leaking be verb; leaking form leak; leaks be verb; leaks form leak; pollinated be verb; pollinated form pollinate
pollinates be verb; pollinates form pollinate; pollinating be verb; pollinating form pollinate; preyed be verb
preyed form prey; preying be verb; preying form prey; preys be verb; preys form prey; ripened be verb
ripened form ripen; ripening be verb; ripening form ripen; ripens be verb; ripens form ripen; sweated be verb
sweated form sweat; sweating be verb; sweating form sweat; sweats be verb; sweats form sweat; swallowed be verb
swallowed form swallow; swallowing be verb; swallowing form swallow; swallows be verb; swallows form swallow
vibrated be verb; vibrated form vibrate; vibrates be verb; vibrates form vibrate; vibrating be verb
vibrating form vibrate; weighed be verb; weighed form weigh; weighing be verb; weighing form weigh; weighs be verb
weighs form weigh; breeded be verb; breeded form breed; breeding be verb; breeding form breed; breeds be verb
breeds form breed; bloomed be verb; bloomed form bloom; blooming be verb; blooming form bloom; blooms be verb
blooms form bloom; bended be verb; bended form bend; bending be verb; bending form bend; bends be verb
bends form bend; boiled be verb; boiled form boil; boiling be verb; boiling form boil; boils be verb; boils form boil
fused be verb; fused form fuse; fuses be verb; fuses form fuse; fusing be verb; fusing form fuse
photosynthesized be verb; photosynthesized form photosynthesize; photosynthesizes be verb
photosynthesizes form photosynthesize; photosynthesizing be verb; photosynthesizing form photosynthesize
eroded be verb; eroded form erode; erodes be verb; erodes form erode; eroding be verb; eroding form erode
evaporated be verb; evaporated form evaporate; evaporates be verb; evaporates form evaporate; evaporating be verb
evaporating form evaporate; condensed be verb; condensed form condense; condenses be verb; condenses form condense
condensing be verb; condensing form condense; multiplied be verb; multiplied form multiply; multiplies be verb
multiplies form multiply; multiplying be verb; multiplying form multiply; mutated be verb; mutated form mutate
mutates be verb; mutates form mutate; mutating be verb; mutating form mutate; adapted be verb; adapted form adapt
adapting be verb; adapting form adapt; adapts be verb; adapts form adapt; resisted be verb; resisted form resist
resisting be verb; resisting form resist; resists be verb; resists form resist; secreted be verb
secreted form secrete; secretes be verb; secretes form secrete; secreting be verb; secreting form secrete
excreted be verb; excreted form excrete; excretes be verb; excretes form excrete; excreting be verb
excreting form excrete; filtered be verb; filtered form filter; filtering be verb; filtering form filter
filters be verb; filters form filter; pumped be verb; pumped form pump; pumping be verb; pumping form pump
pumps be verb; pumps form pump; circulated be verb; circulated form circulate; circulates be verb
circulates form circulate; circulating be verb; circulating form circulate; composed be verb; composed form compose
composes be verb; composes form compose; composing be verb; composing form compose; decomposed be verb
decomposed form decompose; decomposes be verb; decomposes form decompose; decomposing be verb
decomposing form decompose; collided be verb; collided form collide; collides be verb; collides form collide
colliding be verb; colliding form collide; exploded be verb; exploded form explode; explodes be verb
explodes form explode; exploding be verb; exploding form explode; exerted be verb; exerted form exert
exerting be verb; exerting form exert; exerts be verb; exerts form exert; generated be verb; generated form generate
generates be verb; generates form generate; generating be verb; generating form generate; repeled be verb
repeled form repel; repeling be verb; repeling form repel; repels be verb; repels form repel; conducted be verb
conducted form conduct; conducting be verb; conducting form conduct; conducts be verb; conducts form conduct
insulated be verb; insulated form insulate; insulates be verb; insulates form insulate; insulating be verb
insulating form insulate; magnified be verb; magnified form magnify; magnifies be verb; magnifies form magnify
magnifying be verb; magnifying form magnify

returned be verb; returned form return; returning be verb; returning form return; returns be verb; returns form return
characterized be verb; characterized form characterize; characterizes be verb; characterizes form characterize
characterizing be verb; characterizing form characterize; distinguished be verb; distinguished form distinguish
distinguishes be verb; distinguishes form distinguish; distinguishing be verb; distinguishing form distinguish
exhibited be verb; exhibited form exhibit; exhibiting be verb; exhibiting form exhibit; exhibits be verb
exhibits form exhibit; estimated be verb; estimated form estimate; estimates be verb; estimates form estimate
estimating be verb; estimating form estimate; associated be verb; associated form associate; associates be verb
associates form associate; associating be verb; associating form associate; mediated be verb; mediated form mediate
mediates be verb; mediates form mediate; mediating be verb; mediating form mediate; sustained be verb
sustained form sustain; sustaining be verb; sustaining form sustain; sustains be verb; sustains form sustain
related be verb; related form relate; relates be verb; relates form relate; relating be verb; relating form relate
linked be verb; linked form link; linking be verb; linking form link; links be verb; links form link; refered be verb
refered form refer; refering be verb; refering form refer; refers be verb; refers form refer; represented be verb
represented form represent; representing be verb; representing form represent; represents be verb
represents form represent

emerged be verb; emerged form emerge; emerges be verb; emerges form emerge; emerging be verb
emerging form emerge; matured be verb; matured form mature; matures be verb; matures form mature; maturing be verb
maturing form mature
decayed be verb; decayed form decay; decaying be verb; decaying form decay; decays be verb; decays form decay
recycled be verb; recycled form recycle; recycles be verb; recycles form recycle; recycling be verb
recycling form recycle; refracted be verb; refracted form refract; refracting be verb; refracting form refract
refracts be verb; refracts form refract; resembled be verb; resembled form resemble; resembles be verb
resembles form resemble; resembling be verb; resembling form resemble; interacted be verb; interacted form interact
interacting be verb; interacting form interact; interacts be verb; interacts form interact
detached be verb
detached form detach; detaches be verb; detaches form detach; detaching be verb; detaching form detach
splited be verb; splited form split; spliting be verb; spliting form split; splits be verb; splits form split
replicated be verb; replicated form replicate; replicates be verb; replicates form replicate; replicating be verb
replicating form replicate; mated be verb; mated form mate; mates be verb; mates form mate; mating be verb
mating form mate

manufactured be verb; manufactured form manufacture; manufactures be verb
manufactures form manufacture; manufacturing be verb; manufacturing form manufacture; synthesized be verb
synthesized form synthesize; synthesizes be verb; synthesizes form synthesize; synthesizing be verb
synthesizing form synthesize

injured be verb; injured form injure; injures be verb; injures form injure; injuring be verb
injuring form injure

inhaled be verb; inhaled form inhale; inhales be verb; inhales form inhale; inhaling be verb; inhaling form inhale
exhaled be verb; exhaled form exhale; exhales be verb; exhales form exhale; exhaling be verb; exhaling form exhale
respired be verb; respired form respire; respires be verb; respires form respire; respiring be verb
respiring form respire; fermented be verb; fermented form ferment; fermenting be verb; fermenting form ferment
ferments be verb; ferments form ferment; oxidized be verb; oxidized form oxidize; oxidizes be verb
oxidizes form oxidize; oxidizing be verb; oxidizing form oxidize; precipitated be verb; precipitated form precipitate
precipitates be verb; precipitates form precipitate; precipitating be verb; precipitating form precipitate
crystallized be verb; crystallized form crystallize; crystallizes be verb; crystallizes form crystallize
crystallizing be verb; crystallizing form crystallize; weathered be verb; weathered form weather; weathering be verb
weathering form weather; weathers be verb; weathers form weather; lifted be verb; lifted form lift; lifting be verb
lifting form lift; lifts be verb; lifts form lift; rotated be verb; rotated form rotate; rotates be verb
rotates form rotate; rotating be verb; rotating form rotate; revolved be verb; revolved form revolve; revolves be verb
revolves form revolve; revolving be verb; revolving form revolve

communicated be verb
communicated form communicate; communicates be verb; communicates form communicate; communicating be verb
communicating form communicate; remembered be verb; remembered form remember; remembering be verb
remembering form remember; remembers be verb; remembers form remember; activated be verb; activated form activate
activates be verb; activates form activate; activating be verb; activating form activate; triggered be verb
triggered form trigger; triggering be verb; triggering form trigger; triggers be verb; triggers form trigger
permited be verb; permited form permit; permiting be verb; permiting form permit; permits be verb; permits form permit

restricted be verb; restricted form restrict; restricting be verb; restricting form restrict; restricts be verb
restricts form restrict; excluded be verb; excluded form exclude; excludes be verb; excludes form exclude
excluding be verb; excluding form exclude; lowered be verb; lowered form lower; lowering be verb; lowering form lower
lowers be verb; lowers form lower; stretched be verb; stretched form stretch; stretches be verb
stretches form stretch; stretching be verb; stretching form stretch; twisted be verb; twisted form twist
twisting be verb; twisting form twist; twists be verb; twists form twist; gained be verb; gained form gain
gaining be verb; gaining form gain; gains be verb; gains form gain
defeated be verb; defeated form defeat; defeating be verb
defeating form defeat; defeats be verb; defeats form defeat
broadcasted be verb; broadcasted form broadcast
broadcasting be verb; broadcasting form broadcast; broadcasts be verb; broadcasts form broadcast
announced be verb
announced form announce; announces be verb; announces form announce; announcing be verb; announcing form announce
elected be verb; elected form elect; electing be verb; electing form elect; elects be verb; elects form elect

# ---- the irregular pasts and participles of the verbs above ("known form know", "given form give")
borne be verb; borne form bear; bent be verb; bent form bend; broke be verb; broke form break
bred be verb; bred form breed; burnt be verb; burnt form burn; gotten be verb; gotten form get
known be verb; known form know; rung be verb; rung form ring
shaken be verb; shaken form shake; shrunk be verb; shrunk form shrink; sung be verb; sung form sing
sunk be verb; sunk form sink; stricken be verb; stricken form strike; underwent be verb; underwent form undergo
withdrawn be verb; withdrawn form withdraw

# ---- the present of each verb ("kills tense present"): the form an answer is said in
absorbs tense present; accepts tense present; activates tense present; adapts tense present; adds tense present
affects tense present; allows tense present; announces tense present; appears tense present; applies tense present
arises tense present; asks tense present; associates tense present; attaches tense present; attracts tense present
begins tense present; believes tense present; belongs tense present; bends tense present; binds tense present
speeds tense present; blooms tense present; boils tense present; breaks tense present; breathes tense present; breeds tense present
brings tense present; broadcasts tense present; builds tense present; burns tense present; buys tense present
calls tense present; carries tense present; catches tense present; causes tense present; changes tense present
characterizes tense present; chases tense present; chooses tense present; circulates tense present
classifies tense present; collects tense present; collides tense present; combines tense present; comes tense present
communicates tense present; compares tense present; competes tense present; composes tense present
condenses tense present; conducts tense present; connects tense present; consists tense present
consumes tense present; contains tense present; continues tense present; contracts tense present
controls tense present; converts tense present; cools tense present; covers tense present; creates tense present
crosses tense present; crystallizes tense present; damages tense present; decays tense present; decides tense present
decomposes tense present; decreases tense present; defeats tense present; defends tense present; defines tense present
depends tense present; deposits tense present; describes tense present; destroys tense present; detaches tense present
detects tense present; determines tense present; develops tense present; dies tense present; differs tense present
digests tense present; discovers tense present; dissolves tense present; distinguishes tense present
distributes tense present; divides tense present; draws tense present; drinks tense present; drives tense present
eats tense present; elects tense present; emerges tense present; emits tense present; enables tense present
ends tense present; enters tense present; erodes tense present; erupts tense present; escapes tense present
estimates tense present; evaporates tense present; evolves tense present; excludes tense present
excretes tense present; exerts tense present; exhales tense present; exhibits tense present; exists tense present
expands tense present; explains tense present; explodes tense present; expresses tense present; extends tense present
falls tense present; feeds tense present; feels tense present; ferments tense present; fertilizes tense present
fights tense present; fills tense present; filters tense present; finds tense present; flies tense present
flows tense present; follows tense present; forms tense present; fuses tense present; gains tense present
generates tense present; germinates tense present; gets tense present; gives tense present; goes tense present
grows tense present; happens tense present; hatches tense present; hates tense present; hears tense present
heats tense present; helps tense present; holds tense present; hunts tense present; identifies tense present
includes tense present; increases tense present; indicates tense present; infects tense present
influences tense present; inhales tense present; inherits tense present; inhibits tense present; injures tense present
insulates tense present; interacts tense present; involves tense present; joins tense present; keeps tense present
kills tense present; knows tense present; lacks tense present; lasts tense present; leads tense present
leaks tense present; learns tense present; leaves tense present; lies tense present; lifts tense present
links tense present; lives tense present; looks tense present; loses tense present; loves tense present
lowers tense present; magnifies tense present; maintains tense present; makes tense present
manufactures tense present; mates tense present; matures tense present; measures tense present; mediates tense present
meets tense present; melts tense present; migrates tense present; mixes tense present; moves tense present
multiplies tense present; mutates tense present; needs tense present; notes tense present; observes tense present
obtains tense present; occurs tense present; offers tense present; opens tense present; orbits tense present
oxidizes tense present; passes tense present; pays tense present; performs tense present; permits tense present
photosynthesizes tense present; picks tense present; pollinates tense present; precipitates tense present
predicts tense present; prefers tense present; prepares tense present; prevents tense present; preys tense present
produces tense present; protects tense present; provides tense present; pulls tense present; pumps tense present
pushes tense present; raises tense present; reaches tense present; reacts tense present; reads tense present
receives tense present; recycles tense present; reduces tense present; refers tense present; reflects tense present
refracts tense present; regulates tense present; relates tense present; releases tense present; relies tense present
remembers tense present; removes tense present; repeats tense present; repels tense present; replaces tense present
replicates tense present; represents tense present; reproduces tense present; requires tense present
resembles tense present; resists tense present; respires tense present; responds tense present
restricts tense present; returns tense present; revolves tense present; ripens tense present; rotates tense present
runs tense present; saves tense present; says tense present; secretes tense present; seems tense present
sees tense present; sells tense present; sends tense present; separates tense present; serves tense present
shares tense present; shines tense present; shows tense present; shrinks tense present; sits tense present
sleeps tense present; slows tense present; solves tense present; speaks tense present; spends tense present
splits tense present; spreads tense present; stands tense present; starts tense present; stays tense present
stimulates tense present; stops tense present; stores tense present; stretches tense present; suggests tense present
supplies tense present; supports tense present; surrounds tense present; survives tense present
sustains tense present; swallows tense present; sweats tense present; synthesizes tense present; takes tense present
talks tense present; teaches tense present; tells tense present; tends tense present; thinks tense present
throws tense present; trains tense present; transfers tense present; transforms tense present; transmits tense present
transports tense present; travels tense present; treats tense present; tries tense present; triggers tense present
turns tense present; twists tense present; undergoes tense present; understands tense present; uses tense present
varies tense present; vibrates tense present; waits tense present; walks tense present; wants tense present
warms tense present; washes tense present; watches tense present; wears tense present; weathers tense present
weighs tense present; wins tense present; works tense present; writes tense present; yields tense present

# the forms of verbs whose base is also a common noun or adjective (export, border, direct, study, ...): only the
# forms are listed, so the base still names a thing (a word of a class is never a word of no class); a form that is
# as often a plural noun (studies, awards, designs) is not listed either
locates be verb; locates form locate; located be verb; located form locate; locating be verb; locating form locate
establishes be verb; establishes form establish; established be verb; established form establish; establishing be verb
establishing form establish; introduces be verb; introduces form introduce; introduced be verb
introduced form introduce; introducing be verb; introducing form introduce; publishes be verb; publishes form publish
published be verb; published form publish; publishing be verb; publishing form publish; occupies be verb
occupies form occupy; occupied be verb; occupied form occupy; occupying be verb; occupying form occupy
retains be verb; retains form retain; retained be verb; retained form retain; retaining be verb; retaining form retain
incorporates be verb; incorporates form incorporate; incorporated be verb; incorporated form incorporate
incorporating be verb; incorporating form incorporate; deploys be verb; deploys form deploy; deployed be verb
deployed form deploy; deploying be verb; deploying form deploy; collaborates be verb; collaborates form collaborate
collaborated be verb; collaborated form collaborate; collaborating be verb; collaborating form collaborate
organizes be verb; organizes form organize; organized be verb; organized form organize; organizing be verb
organizing form organize; organises be verb; organises form organise; organised be verb; organised form organise
organising be verb; organising form organise; conquers be verb; conquers form conquer; conquered be verb
conquered form conquer; conquering be verb; conquering form conquer; nominates be verb; nominates form nominate
nominated be verb; nominated form nominate; nominating be verb; nominating form nominate; illustrates be verb
illustrates form illustrate; illustrated be verb; illustrated form illustrate; illustrating be verb
illustrating form illustrate; earns be verb; earns form earn; earned be verb; earned form earn; earning be verb
earning form earn; acquires be verb; acquires form acquire; acquired be verb; acquired form acquire; acquiring be verb
acquiring form acquire; narrates be verb; narrates form narrate; narrated be verb; narrated form narrate
narrating be verb; narrating form narrate; employs be verb; employs form employ; employed be verb
employed form employ; employing be verb; employing form employ; abandons be verb; abandons form abandon
abandoned be verb; abandoned form abandon; abandoning be verb; abandoning form abandon; marries be verb
marries form marry; married be verb; married form marry; marrying be verb; marrying form marry; inspires be verb
inspires form inspire; inspired be verb; inspired form inspire; inspiring be verb; inspiring form inspire
descends be verb; descends form descend; descended be verb; descended form descend; descending be verb
descending form descend; settles be verb; settles form settle; settled be verb; settled form settle; settling be verb
settling form settle; dedicates be verb; dedicates form dedicate; dedicated be verb; dedicated form dedicate
dedicating be verb; dedicating form dedicate; arrives be verb; arrives form arrive; arrived be verb
arrived form arrive; arriving be verb; arriving form arrive; accompanies be verb; accompanies form accompany
accompanied be verb; accompanied form accompany; accompanying be verb; accompanying form accompany; relocates be verb
relocates form relocate; relocated be verb; relocated form relocate; relocating be verb; relocating form relocate
governs be verb; governs form govern; governed be verb; governed form govern; governing be verb; governing form govern
merges be verb; merges form merge; merged be verb; merged form merge; merging be verb; merging form merge
originates be verb; originates form originate; originated be verb; originated form originate; originating be verb
originating form originate; participates be verb; participates form participate; participated be verb
participated form participate; participating be verb; participating form participate; preserves be verb
preserves form preserve; preserved be verb; preserved form preserve; preserving be verb; preserving form preserve
celebrates be verb; celebrates form celebrate; celebrated be verb; celebrated form celebrate; celebrating be verb
celebrating form celebrate; attends be verb; attends form attend; attended be verb; attended form attend
attending be verb; attending form attend; achieves be verb; achieves form achieve; achieved be verb
achieved form achieve; achieving be verb; achieving form achieve; completes be verb; completes form complete
completed be verb; completed form complete; completing be verb; completing form complete; owns be verb; owns form own
owned be verb; owned form own; owning be verb; owning form own; launched be verb; launched form launch
launching be verb; launching form launch; debuted be verb; debuted form debut; debuting be verb; debuting form debut
erects be verb; erects form erect; erected be verb; erected form erect; erecting be verb; erecting form erect
awarded be verb; awarded form award; awarding be verb; awarding form award; purchased be verb; purchased form purchase
purchasing be verb; purchasing form purchase; hosted be verb; hosted form host; hosting be verb; hosting form host
designed be verb; designed form design; designing be verb; designing form design; commanded be verb
commanded form command; commanding be verb; commanding form command; sponsored be verb; sponsored form sponsor
sponsoring be verb; sponsoring form sponsor; signed be verb; signed form sign; signing be verb; signing form sign
visited be verb; visited form visit; visiting be verb; visiting form visit; captured be verb; captured form capture
capturing be verb; capturing form capture; exports be verb; exports form export; exported be verb
exported form export; exporting be verb; exporting form export; borders be verb; borders form border; bordered be verb
bordered form border; bordering be verb; bordering form border; directs be verb; directs form direct; directed be verb
directed form direct; directing be verb; directing form direct; studied be verb; studied form study; studying be verb
studying form study; recorded be verb; recorded form record; listed be verb; listed form list; opened be verb
opened form open; finishes be verb; finishes form finish; finished be verb; finished form finish; finishing be verb
finishing form finish; based be verb; based form base; founded be verb; founded form found; founding be verb
founding form found
locates tense present; establishes tense present; introduces tense present; publishes tense present
occupies tense present; retains tense present; incorporates tense present; deploys tense present
collaborates tense present; organizes tense present; organises tense present; conquers tense present
nominates tense present; illustrates tense present; earns tense present; acquires tense present
narrates tense present; employs tense present; abandons tense present; marries tense present; inspires tense present
descends tense present; settles tense present; dedicates tense present; arrives tense present
accompanies tense present; relocates tense present; governs tense present; merges tense present
originates tense present; participates tense present; preserves tense present; celebrates tense present
attends tense present; achieves tense present; completes tense present; owns tense present; erects tense present
exports tense present; borders tense present; directs tense present; finishes tense present

# ---- the verbs those are forms of: each a base
bear be base; speed be base; accept be base; add be base; affect be base; allow be base; appear be base; apply be base; arise be base; ask be base
attach be base; attract be base; begin be base; believe be base; belong be base; bind be base; bite be base
break be base; bring be base; build be base; burn be base; buy be base; call be base; carry be base; catch be base
cause be base; change be base; choose be base; classify be base; collect be base; combine be base; come be base
compare be base; compete be base; connect be base; consist be base; consume be base; contain be base; continue be base
contract be base; control be base; convert be base; cool be base; cover be base; create be base; cross be base
damage be base; deal be base; decide be base; decrease be base; defend be base; define be base; depend be base
deposit be base; describe be base; destroy be base; detect be base; determine be base; develop be base; die be base
differ be base; digest be base; discover be base; dissolve be base; distribute be base; divide be base; draw be base
drink be base; drive be base; eat be base; emit be base; enable be base; end be base; enter be base; escape be base
evolve be base; exist be base; expand be base; explain be base; express be base; extend be base; fall be base
feed be base; feel be base; fight be base; fill be base; find be base; flow be base; fly be base; follow be base
forget be base; form be base; freeze be base; get be base; give be base; go be base; grow be base; happen be base
hate be base; hear be base; help be base; hide be base; hold be base; hunt be base; identify be base; include be base
increase be base; indicate be base; influence be base; inherit be base; inhibit be base; involve be base; join be base
keep be base; kill be base; know be base; lack be base; last be base; lead be base; learn be base; leave be base
lie be base; live be base; look be base; lose be base; love be base; maintain be base; make be base; mean be base
measure be base; meet be base; melt be base; migrate be base; mix be base; move be base; need be base; note be base
observe be base; obtain be base; occur be base; offer be base; open be base; overcome be base; pass be base
pay be base; perform be base; pick be base; predict be base; prefer be base; prepare be base; prevent be base
produce be base; protect be base; provide be base; pull be base; push be base; raise be base; reach be base
react be base; read be base; receive be base; reduce be base; reflect be base; regulate be base; release be base
rely be base; remove be base; repeat be base; replace be base; reproduce be base; require be base; respond be base
ring be base; run be base; save be base; say be base; see be base; seek be base; seem be base
sell be base; send be base; separate be base; serve be base; shake be base; share be base; shine be base; show be base
shrink be base; sing be base; sink be base; sit be base; sleep be base; slow be base; solve be base; speak be base
spend be base; stand be base; start be base; stay be base; steal be base; stimulate be base
stop be base; store be base; strike be base; suggest be base; supply be base; support be base; surround be base
survive be base; swim be base; take be base; talk be base; teach be base; tell be base; tend be base; think be base
throw be base; transfer be base; transform be base; transmit be base; transport be base; travel be base; treat be base
try be base; turn be base; undergo be base; understand be base; use be base; vary be base; wait be base; wake be base
walk be base; want be base; warm be base; wash be base; watch be base; wear be base; win be base; withdraw be base
work be base; write be base; yield be base
chase be base; orbit be base; spread be base; train be base; absorb be base; breathe be base; erupt be base
fertilize be base; germinate be base; hatch be base; heat be base; infect be base; leak be base; pollinate be base
prey be base; ripen be base; sweat be base; swallow be base; vibrate be base; weigh be base; breed be base
bloom be base; bend be base; boil be base; fuse be base; photosynthesize be base; erode be base; evaporate be base
condense be base; multiply be base; mutate be base; adapt be base; resist be base; secrete be base; excrete be base
filter be base; pump be base; circulate be base; compose be base; decompose be base; collide be base; explode be base
exert be base; generate be base; repel be base; conduct be base; insulate be base; magnify be base
return be base; characterize be base; distinguish be base; exhibit be base; estimate be base; associate be base
mediate be base; sustain be base; relate be base; link be base; refer be base; represent be base
emerge be base; mature be base; decay be base; recycle be base; refract be base
resemble be base; interact be base; detach be base; split be base; replicate be base; mate be base
manufacture be base; synthesize be base
# "lay" its own verb (birds lay eggs), not read as lie's past
lay be base; lays be verb; lays form lay; laying be verb; laying form lay; lays tense present
locate be base; establish be base; introduce be base; publish be base; occupy be base; retain be base
incorporate be base; deploy be base; collaborate be base; organize be base; organise be base; conquer be base
nominate be base; illustrate be base; earn be base; acquire be base; narrate be base; employ be base; abandon be base
marry be base; inspire be base; descend be base; settle be base; dedicate be base; arrive be base; accompany be base
relocate be base; govern be base; merge be base; originate be base; participate be base; preserve be base
celebrate be base; attend be base; achieve be base
injure be base; inhale be base; exhale be base; respire be base
ferment be base; oxidize be base; precipitate be base; crystallize be base; weather be base; lift be base
rotate be base; revolve be base
communicate be base; remember be base; activate be base; trigger be base; permit be base
restrict be base; exclude be base; lower be base; stretch be base; twist be base; gain be base
defeat be base; broadcast be base; announce be base; elect be base

# ---- more verbs of English, each one no common noun is spelled as (their forms, their present, each a base)
adopted be verb; adopted form adopt; adopting be verb; adopting form adopt; adopts be verb; adopts form adopt; adopts tense present; adopt be base
advised be verb; advised form advise; advises be verb; advises form advise; advising be verb; advising form advise; advises tense present; advise be base
afforded be verb; afforded form afford; affording be verb; affording form afford; affords be verb; affords form afford; affords tense present; afford be base
agreed be verb; agreed form agree; agreeing be verb; agreeing form agree; agrees be verb; agrees form agree; agrees tense present; agree be base
allocated be verb; allocated form allocate; allocates be verb; allocates form allocate; allocating be verb; allocating form allocate; allocates tense present; allocate be base
altered be verb; altered form alter; altering be verb; altering form alter; alters be verb; alters form alter; alters tense present; alter be base
amplified be verb; amplified form amplify; amplifies be verb; amplifies form amplify; amplifying be verb; amplifying form amplify; amplifies tense present; amplify be base
analyzed be verb; analyzed form analyze; analyzes be verb; analyzes form analyze; analyzing be verb; analyzing form analyze; analyzes tense present; analyze be base
analysed be verb; analysed form analyse; analyses be verb; analyses form analyse; analysing be verb; analysing form analyse; analyses tense present; analyse be base
anticipated be verb; anticipated form anticipate; anticipates be verb; anticipates form anticipate; anticipating be verb; anticipating form anticipate; anticipates tense present; anticipate be base
appointed be verb; appointed form appoint; appointing be verb; appointing form appoint; appoints be verb; appoints form appoint; appoints tense present; appoint be base
arranged be verb; arranged form arrange; arranges be verb; arranges form arrange; arranging be verb; arranging form arrange; arranges tense present; arrange be base
assembled be verb; assembled form assemble; assembles be verb; assembles form assemble; assembling be verb; assembling form assemble; assembles tense present; assemble be base
asserted be verb; asserted form assert; asserting be verb; asserting form assert; asserts be verb; asserts form assert; asserts tense present; assert be base
assessed be verb; assessed form assess; assesses be verb; assesses form assess; assessing be verb; assessing form assess; assesses tense present; assess be base
assigned be verb; assigned form assign; assigning be verb; assigning form assign; assigns be verb; assigns form assign; assigns tense present; assign be base
assisted be verb; assisted form assist; assisting be verb; assisting form assist; assists be verb; assists form assist; assists tense present; assist be base
assumed be verb; assumed form assume; assumes be verb; assumes form assume; assuming be verb; assuming form assume; assumes tense present; assume be base
attained be verb; attained form attain; attaining be verb; attaining form attain; attains be verb; attains form attain; attains tense present; attain be base
attempted be verb; attempted form attempt; attempting be verb; attempting form attempt; attempts be verb; attempts form attempt; attempts tense present; attempt be base
attenuated be verb; attenuated form attenuate; attenuates be verb; attenuates form attenuate; attenuating be verb; attenuating form attenuate; attenuates tense present; attenuate be base
avoided be verb; avoided form avoid; avoiding be verb; avoiding form avoid; avoids be verb; avoids form avoid; avoids tense present; avoid be base
became be verb; became form become; becomes be verb; becomes form become; becoming be verb; becoming form become; becomes tense present; become be base
behaved be verb; behaved form behave; behaves be verb; behaves form behave; behaving be verb; behaving form behave; behaves tense present; behave be base
bled be verb; bled form bleed; bleeding be verb; bleeding form bleed; bleeds be verb; bleeds form bleed; bleeds tense present; bleed be base
calculated be verb; calculated form calculate; calculates be verb; calculates form calculate; calculating be verb; calculating form calculate; calculates tense present; calculate be base
ceased be verb; ceased form cease; ceases be verb; ceases form cease; ceasing be verb; ceasing form cease; ceases tense present; cease be base
cited be verb; cited form cite; cites be verb; cites form cite; citing be verb; citing form cite; cites tense present; cite be base
climbed be verb; climbed form climb; climbing be verb; climbing form climb; climbs be verb; climbs form climb; climbs tense present; climb be base
collapsed be verb; collapsed form collapse; collapses be verb; collapses form collapse; collapsing be verb; collapsing form collapse; collapses tense present; collapse be base
commits be verb; commits form commit; committed be verb; committed form commit; committing be verb; committing form commit; commits tense present; commit be base
complained be verb; complained form complain; complaining be verb; complaining form complain; complains be verb; complains form complain; complains tense present; complain be base
compressed be verb; compressed form compress; compresses be verb; compresses form compress; compressing be verb; compressing form compress; compresses tense present; compress be base
comprised be verb; comprised form comprise; comprises be verb; comprises form comprise; comprising be verb; comprising form comprise; comprises tense present; comprise be base
computed be verb; computed form compute; computes be verb; computes form compute; computing be verb; computing form compute; computes tense present; compute be base
concentrated be verb; concentrated form concentrate; concentrates be verb; concentrates form concentrate; concentrating be verb; concentrating form concentrate; concentrates tense present; concentrate be base
concluded be verb; concluded form conclude; concludes be verb; concludes form conclude; concluding be verb; concluding form conclude; concludes tense present; conclude be base
confered be verb; confered form confer; confering be verb; confering form confer; confers be verb; confers form confer; confers tense present; confer be base
confirmed be verb; confirmed form confirm; confirming be verb; confirming form confirm; confirms be verb; confirms form confirm; confirms tense present; confirm be base
considered be verb; considered form consider; considering be verb; considering form consider; considers be verb; considers form consider; considers tense present; consider be base
constituted be verb; constituted form constitute; constitutes be verb; constitutes form constitute; constituting be verb; constituting form constitute; constitutes tense present; constitute be base
constructed be verb; constructed form construct; constructing be verb; constructing form construct; constructs be verb; constructs form construct; constructs tense present; construct be base
contributed be verb; contributed form contribute; contributes be verb; contributes form contribute; contributing be verb; contributing form contribute; contributes tense present; contribute be base
conveyed be verb; conveyed form convey; conveying be verb; conveying form convey; conveys be verb; conveys form convey; conveys tense present; convey be base
cooperated be verb; cooperated form cooperate; cooperates be verb; cooperates form cooperate; cooperating be verb; cooperating form cooperate; cooperates tense present; cooperate be base
coordinated be verb; coordinated form coordinate; coordinates be verb; coordinates form coordinate; coordinating be verb; coordinating form coordinate; coordinates tense present; coordinate be base
coped be verb; coped form cope; copes be verb; copes form cope; coping be verb; coping form cope; copes tense present; cope be base
correlated be verb; correlated form correlate; correlates be verb; correlates form correlate; correlating be verb; correlating form correlate; correlates tense present; correlate be base
cultivated be verb; cultivated form cultivate; cultivates be verb; cultivates form cultivate; cultivating be verb; cultivating form cultivate; cultivates tense present; cultivate be base
degraded be verb; degraded form degrade; degrades be verb; degrades form degrade; degrading be verb; degrading form degrade; degrades tense present; degrade be base
delivered be verb; delivered form deliver; delivering be verb; delivering form deliver; delivers be verb; delivers form deliver; delivers tense present; deliver be base
demonstrated be verb; demonstrated form demonstrate; demonstrates be verb; demonstrates form demonstrate; demonstrating be verb; demonstrating form demonstrate; demonstrates tense present; demonstrate be base
denied be verb; denied form deny; denies be verb; denies form deny; denying be verb; denying form deny; denies tense present; deny be base
derived be verb; derived form derive; derives be verb; derives form derive; deriving be verb; deriving form derive; derives tense present; derive be base
deserved be verb; deserved form deserve; deserves be verb; deserves form deserve; deserving be verb; deserving form deserve; deserves tense present; deserve be base
devoted be verb; devoted form devote; devotes be verb; devotes form devote; devoting be verb; devoting form devote; devotes tense present; devote be base
differentiated be verb; differentiated form differentiate; differentiates be verb; differentiates form differentiate; differentiating be verb; differentiating form differentiate; differentiates tense present; differentiate be base
disappeared be verb; disappeared form disappear; disappearing be verb; disappearing form disappear; disappears be verb; disappears form disappear; disappears tense present; disappear be base
discussed be verb; discussed form discuss; discusses be verb; discusses form discuss; discussing be verb; discussing form discuss; discusses tense present; discuss be base
dismissed be verb; dismissed form dismiss; dismisses be verb; dismisses form dismiss; dismissing be verb; dismissing form dismiss; dismisses tense present; dismiss be base
dominated be verb; dominated form dominate; dominates be verb; dominates form dominate; dominating be verb; dominating form dominate; dominates tense present; dominate be base
educated be verb; educated form educate; educates be verb; educates form educate; educating be verb; educating form educate; educates tense present; educate be base
elevated be verb; elevated form elevate; elevates be verb; elevates form elevate; elevating be verb; elevating form elevate; elevates tense present; elevate be base
eliminated be verb; eliminated form eliminate; eliminates be verb; eliminates form eliminate; eliminating be verb; eliminating form eliminate; eliminates tense present; eliminate be base
embraced be verb; embraced form embrace; embraces be verb; embraces form embrace; embracing be verb; embracing form embrace; embraces tense present; embrace be base
emphasized be verb; emphasized form emphasize; emphasizes be verb; emphasizes form emphasize; emphasizing be verb; emphasizing form emphasize; emphasizes tense present; emphasize be base
encoded be verb; encoded form encode; encodes be verb; encodes form encode; encoding be verb; encoding form encode; encodes tense present; encode be base
encountered be verb; encountered form encounter; encountering be verb; encountering form encounter; encounters be verb; encounters form encounter; encounters tense present; encounter be base
encouraged be verb; encouraged form encourage; encourages be verb; encourages form encourage; encouraging be verb; encouraging form encourage; encourages tense present; encourage be base
endured be verb; endured form endure; endures be verb; endures form endure; enduring be verb; enduring form endure; endures tense present; endure be base
engaged be verb; engaged form engage; engages be verb; engages form engage; engaging be verb; engaging form engage; engages tense present; engage be base
enhanced be verb; enhanced form enhance; enhances be verb; enhances form enhance; enhancing be verb; enhancing form enhance; enhances tense present; enhance be base
enjoyed be verb; enjoyed form enjoy; enjoying be verb; enjoying form enjoy; enjoys be verb; enjoys form enjoy; enjoys tense present; enjoy be base
ensured be verb; ensured form ensure; ensures be verb; ensures form ensure; ensuring be verb; ensuring form ensure; ensures tense present; ensure be base
evaluated be verb; evaluated form evaluate; evaluates be verb; evaluates form evaluate; evaluating be verb; evaluating form evaluate; evaluates tense present; evaluate be base
examined be verb; examined form examine; examines be verb; examines form examine; examining be verb; examining form examine; examines tense present; examine be base
exceeded be verb; exceeded form exceed; exceeding be verb; exceeding form exceed; exceeds be verb; exceeds form exceed; exceeds tense present; exceed be base
excited be verb; excited form excite; excites be verb; excites form excite; exciting be verb; exciting form excite; excites tense present; excite be base
executed be verb; executed form execute; executes be verb; executes form execute; executing be verb; executing form execute; executes tense present; execute be base
expected be verb; expected form expect; expecting be verb; expecting form expect; expects be verb; expects form expect; expects tense present; expect be base
exploited be verb; exploited form exploit; exploiting be verb; exploiting form exploit; exploits be verb; exploits form exploit; exploits tense present; exploit be base
explored be verb; explored form explore; explores be verb; explores form explore; exploring be verb; exploring form explore; explores tense present; explore be base
exposed be verb; exposed form expose; exposes be verb; exposes form expose; exposing be verb; exposing form expose; exposes tense present; expose be base
extracted be verb; extracted form extract; extracting be verb; extracting form extract; extracts be verb; extracts form extract; extracts tense present; extract be base
facilitated be verb; facilitated form facilitate; facilitates be verb; facilitates form facilitate; facilitating be verb; facilitating form facilitate; facilitates tense present; facilitate be base
failed be verb; failed form fail; failing be verb; failing form fail; fails be verb; fails form fail; fails tense present; fail be base
fulfiled be verb; fulfiled form fulfil; fulfiling be verb; fulfiling form fulfil; fulfils be verb; fulfils form fulfil; fulfils tense present; fulfil be base
fulfilled be verb; fulfilled form fulfill; fulfilling be verb; fulfilling form fulfill; fulfills be verb; fulfills form fulfill; fulfills tense present; fulfill be base
gathered be verb; gathered form gather; gathering be verb; gathering form gather; gathers be verb; gathers form gather; gathers tense present; gather be base
ignored be verb; ignored form ignore; ignores be verb; ignores form ignore; ignoring be verb; ignoring form ignore; ignores tense present; ignore be base
imagined be verb; imagined form imagine; imagines be verb; imagines form imagine; imagining be verb; imagining form imagine; imagines tense present; imagine be base
implemented be verb; implemented form implement; implementing be verb; implementing form implement; implements be verb; implements form implement; implements tense present; implement be base
implied be verb; implied form imply; implies be verb; implies form imply; implying be verb; implying form imply; implies tense present; imply be base
imposed be verb; imposed form impose; imposes be verb; imposes form impose; imposing be verb; imposing form impose; imposes tense present; impose be base
impressed be verb; impressed form impress; impresses be verb; impresses form impress; impressing be verb; impressing form impress; impresses tense present; impress be base
improved be verb; improved form improve; improves be verb; improves form improve; improving be verb; improving form improve; improves tense present; improve be base
induced be verb; induced form induce; induces be verb; induces form induce; inducing be verb; inducing form induce; induces tense present; induce be base
infered be verb; infered form infer; infering be verb; infering form infer; infers be verb; infers form infer; infers tense present; infer be base
informed be verb; informed form inform; informing be verb; informing form inform; informs be verb; informs form inform; informs tense present; inform be base
inhabited be verb; inhabited form inhabit; inhabiting be verb; inhabiting form inhabit; inhabits be verb; inhabits form inhabit; inhabits tense present; inhabit be base
initiated be verb; initiated form initiate; initiates be verb; initiates form initiate; initiating be verb; initiating form initiate; initiates tense present; initiate be base
injected be verb; injected form inject; injecting be verb; injecting form inject; injects be verb; injects form inject; injects tense present; inject be base
inserted be verb; inserted form insert; inserting be verb; inserting form insert; inserts be verb; inserts form insert; inserts tense present; insert be base
insisted be verb; insisted form insist; insisting be verb; insisting form insist; insists be verb; insists form insist; insists tense present; insist be base
inspected be verb; inspected form inspect; inspecting be verb; inspecting form inspect; inspects be verb; inspects form inspect; inspects tense present; inspect be base
installed be verb; installed form install; installing be verb; installing form install; installs be verb; installs form install; installs tense present; install be base
integrated be verb; integrated form integrate; integrates be verb; integrates form integrate; integrating be verb; integrating form integrate; integrates tense present; integrate be base
intended be verb; intended form intend; intending be verb; intending form intend; intends be verb; intends form intend; intends tense present; intend be base
interfered be verb; interfered form interfere; interferes be verb; interferes form interfere; interfering be verb; interfering form interfere; interferes tense present; interfere be base
interpreted be verb; interpreted form interpret; interpreting be verb; interpreting form interpret; interprets be verb; interprets form interpret; interprets tense present; interpret be base
interrupted be verb; interrupted form interrupt; interrupting be verb; interrupting form interrupt; interrupts be verb; interrupts form interrupt; interrupts tense present; interrupt be base
invaded be verb; invaded form invade; invades be verb; invades form invade; invading be verb; invading form invade; invades tense present; invade be base
invented be verb; invented form invent; inventing be verb; inventing form invent; invents be verb; invents form invent; invents tense present; invent be base
invested be verb; invested form invest; investing be verb; investing form invest; invests be verb; invests form invest; invests tense present; invest be base
investigated be verb; investigated form investigate; investigates be verb; investigates form investigate; investigating be verb; investigating form investigate; investigates tense present; investigate be base
invited be verb; invited form invite; invites be verb; invites form invite; inviting be verb; inviting form invite; invites tense present; invite be base
isolated be verb; isolated form isolate; isolates be verb; isolates form isolate; isolating be verb; isolating form isolate; isolates tense present; isolate be base
justified be verb; justified form justify; justifies be verb; justifies form justify; justifying be verb; justifying form justify; justifies tense present; justify be base
lending be verb; lending form lend; lends be verb; lends form lend; lent be verb; lent form lend; lends tense present; lend be base
leting be verb; leting form let; lets be verb; lets form let; lets tense present; let be base
managed be verb; managed form manage; manages be verb; manages form manage; managing be verb; managing form manage; manages tense present; manage be base
manipulated be verb; manipulated form manipulate; manipulates be verb; manipulates form manipulate; manipulating be verb; manipulating form manipulate; manipulates tense present; manipulate be base
mentioned be verb; mentioned form mention; mentioning be verb; mentioning form mention; mentions be verb; mentions form mention; mentions tense present; mention be base
metabolized be verb; metabolized form metabolize; metabolizes be verb; metabolizes form metabolize; metabolizing be verb; metabolizing form metabolize; metabolizes tense present; metabolize be base
mimicked be verb; mimicked form mimic; mimicking be verb; mimicking form mimic; mimics be verb; mimics form mimic; mimics tense present; mimic be base
minimized be verb; minimized form minimize; minimizes be verb; minimizes form minimize; minimizing be verb; minimizing form minimize; minimizes tense present; minimize be base
modified be verb; modified form modify; modifies be verb; modifies form modify; modifying be verb; modifying form modify; modifies tense present; modify be base
modulated be verb; modulated form modulate; modulates be verb; modulates form modulate; modulating be verb; modulating form modulate; modulates tense present; modulate be base
motivated be verb; motivated form motivate; motivates be verb; motivates form motivate; motivating be verb; motivating form motivate; motivates tense present; motivate be base
neglected be verb; neglected form neglect; neglecting be verb; neglecting form neglect; neglects be verb; neglects form neglect; neglects tense present; neglect be base
negotiated be verb; negotiated form negotiate; negotiates be verb; negotiates form negotiate; negotiating be verb; negotiating form negotiate; negotiates tense present; negotiate be base
obeyed be verb; obeyed form obey; obeying be verb; obeying form obey; obeys be verb; obeys form obey; obeys tense present; obey be base
operated be verb; operated form operate; operates be verb; operates form operate; operating be verb; operating form operate; operates tense present; operate be base
opposed be verb; opposed form oppose; opposes be verb; opposes form oppose; opposing be verb; opposing form oppose; opposes tense present; oppose be base
owed be verb; owed form owe; owes be verb; owes form owe; owing be verb; owing form owe; owes tense present; owe be base
penetrated be verb; penetrated form penetrate; penetrates be verb; penetrates form penetrate; penetrating be verb; penetrating form penetrate; penetrates tense present; penetrate be base
perceived be verb; perceived form perceive; perceives be verb; perceives form perceive; perceiving be verb; perceiving form perceive; perceives tense present; perceive be base
persisted be verb; persisted form persist; persisting be verb; persisting form persist; persists be verb; persists form persist; persists tense present; persist be base
possessed be verb; possessed form possess; possesses be verb; possesses form possess; possessing be verb; possessing form possess; possesses tense present; possess be base
preceded be verb; preceded form precede; precedes be verb; precedes form precede; preceding be verb; preceding form precede; precedes tense present; precede be base
pretended be verb; pretended form pretend; pretending be verb; pretending form pretend; pretends be verb; pretends form pretend; pretends tense present; pretend be base
prevailed be verb; prevailed form prevail; prevailing be verb; prevailing form prevail; prevails be verb; prevails form prevail; prevails tense present; prevail be base
proceeded be verb; proceeded form proceed; proceeding be verb; proceeding form proceed; proceeds be verb; proceeds form proceed; proceeds tense present; proceed be base
prohibited be verb; prohibited form prohibit; prohibiting be verb; prohibiting form prohibit; prohibits be verb; prohibits form prohibit; prohibits tense present; prohibit be base
prolonged be verb; prolonged form prolong; prolonging be verb; prolonging form prolong; prolongs be verb; prolongs form prolong; prolongs tense present; prolong be base
promoted be verb; promoted form promote; promotes be verb; promotes form promote; promoting be verb; promoting form promote; promotes tense present; promote be base
pronounced be verb; pronounced form pronounce; pronounces be verb; pronounces form pronounce; pronouncing be verb; pronouncing form pronounce; pronounces tense present; pronounce be base
proposed be verb; proposed form propose; proposes be verb; proposes form propose; proposing be verb; proposing form propose; proposes tense present; propose be base
proved be verb; proved form prove; proves be verb; proves form prove; proving be verb; proving form prove; proves tense present; prove be base
pursued be verb; pursued form pursue; pursues be verb; pursues form pursue; pursuing be verb; pursuing form pursue; pursues tense present; pursue be base
qualified be verb; qualified form qualify; qualifies be verb; qualifies form qualify; qualifying be verb; qualifying form qualify; qualifies tense present; qualify be base
realized be verb; realized form realize; realizes be verb; realizes form realize; realizing be verb; realizing form realize; realizes tense present; realize be base
rebuilding be verb; rebuilding form rebuild; rebuilds be verb; rebuilds form rebuild; rebuilt be verb; rebuilt form rebuild; rebuilds tense present; rebuild be base
recalled be verb; recalled form recall; recalling be verb; recalling form recall; recalls be verb; recalls form recall; recalls tense present; recall be base
recognized be verb; recognized form recognize; recognizes be verb; recognizes form recognize; recognizing be verb; recognizing form recognize; recognizes tense present; recognize be base
recommended be verb; recommended form recommend; recommending be verb; recommending form recommend; recommends be verb; recommends form recommend; recommends tense present; recommend be base
recovered be verb; recovered form recover; recovering be verb; recovering form recover; recovers be verb; recovers form recover; recovers tense present; recover be base
recruited be verb; recruited form recruit; recruiting be verb; recruiting form recruit; recruits be verb; recruits form recruit; recruits tense present; recruit be base
refused be verb; refused form refuse; refuses be verb; refuses form refuse; refusing be verb; refusing form refuse; refuses tense present; refuse be base
reinforced be verb; reinforced form reinforce; reinforces be verb; reinforces form reinforce; reinforcing be verb; reinforcing form reinforce; reinforces tense present; reinforce be base
rejected be verb; rejected form reject; rejecting be verb; rejecting form reject; rejects be verb; rejects form reject; rejects tense present; reject be base
relaxed be verb; relaxed form relax; relaxes be verb; relaxes form relax; relaxing be verb; relaxing form relax; relaxes tense present; relax be base
relieved be verb; relieved form relieve; relieves be verb; relieves form relieve; relieving be verb; relieving form relieve; relieves tense present; relieve be base
remained be verb; remained form remain; remaining be verb; remaining form remain; remains be verb; remains form remain; remains tense present; remain be base
rendered be verb; rendered form render; rendering be verb; rendering form render; renders be verb; renders form render; renders tense present; render be base
renewed be verb; renewed form renew; renewing be verb; renewing form renew; renews be verb; renews form renew; renews tense present; renew be base
resided be verb; resided form reside; resides be verb; resides form reside; residing be verb; residing form reside; resides tense present; reside be base
resolved be verb; resolved form resolve; resolves be verb; resolves form resolve; resolving be verb; resolving form resolve; resolves tense present; resolve be base
restored be verb; restored form restore; restores be verb; restores form restore; restoring be verb; restoring form restore; restores tense present; restore be base
resumed be verb; resumed form resume; resumes be verb; resumes form resume; resuming be verb; resuming form resume; resumes tense present; resume be base
retired be verb; retired form retire; retires be verb; retires form retire; retiring be verb; retiring form retire; retires tense present; retire be base
revealed be verb; revealed form reveal; revealing be verb; revealing form reveal; reveals be verb; reveals form reveal; reveals tense present; reveal be base
satisfied be verb; satisfied form satisfy; satisfies be verb; satisfies form satisfy; satisfying be verb; satisfying form satisfy; satisfies tense present; satisfy be base
selected be verb; selected form select; selecting be verb; selecting form select; selects be verb; selects form select; selects tense present; select be base
simulated be verb; simulated form simulate; simulates be verb; simulates form simulate; simulating be verb; simulating form simulate; simulates tense present; simulate be base
specialized be verb; specialized form specialize; specializes be verb; specializes form specialize; specializing be verb; specializing form specialize; specializes tense present; specialize be base
specified be verb; specified form specify; specifies be verb; specifies form specify; specifying be verb; specifying form specify; specifies tense present; specify be base
stabilized be verb; stabilized form stabilize; stabilizes be verb; stabilizes form stabilize; stabilizing be verb; stabilizing form stabilize; stabilizes tense present; stabilize be base
strengthened be verb; strengthened form strengthen; strengthening be verb; strengthening form strengthen; strengthens be verb; strengthens form strengthen; strengthens tense present; strengthen be base
striven be verb; striven form strive; strives be verb; strives form strive; striving be verb; striving form strive; strove be verb; strove form strive; strives tense present; strive be base
submits be verb; submits form submit; submitted be verb; submitted form submit; submitting be verb; submitting form submit; submits tense present; submit be base
succeeded be verb; succeeded form succeed; succeeding be verb; succeeding form succeed; succeeds be verb; succeeds form succeed; succeeds tense present; succeed be base
succumbed be verb; succumbed form succumb; succumbing be verb; succumbing form succumb; succumbs be verb; succumbs form succumb; succumbs tense present; succumb be base
suffered be verb; suffered form suffer; suffering be verb; suffering form suffer; suffers be verb; suffers form suffer; suffers tense present; suffer be base
summarized be verb; summarized form summarize; summarizes be verb; summarizes form summarize; summarizing be verb; summarizing form summarize; summarizes tense present; summarize be base
suppressed be verb; suppressed form suppress; suppresses be verb; suppresses form suppress; suppressing be verb; suppressing form suppress; suppresses tense present; suppress be base
suspected be verb; suspected form suspect; suspecting be verb; suspecting form suspect; suspects be verb; suspects form suspect; suspects tense present; suspect be base
terminated be verb; terminated form terminate; terminates be verb; terminates form terminate; terminating be verb; terminating form terminate; terminates tense present; terminate be base
threatened be verb; threatened form threaten; threatening be verb; threatening form threaten; threatens be verb; threatens form threaten; threatens tense present; threaten be base
tolerated be verb; tolerated form tolerate; tolerates be verb; tolerates form tolerate; tolerating be verb; tolerating form tolerate; tolerates tense present; tolerate be base
translated be verb; translated form translate; translates be verb; translates form translate; translating be verb; translating form translate; translates tense present; translate be base
undertaken be verb; undertaken form undertake; undertakes be verb; undertakes form undertake; undertaking be verb; undertaking form undertake; undertook be verb; undertook form undertake; undertakes tense present; undertake be base
united be verb; united form unite; unites be verb; unites form unite; uniting be verb; uniting form unite; unites tense present; unite be base
utilized be verb; utilized form utilize; utilizes be verb; utilizes form utilize; utilizing be verb; utilizing form utilize; utilizes tense present; utilize be base
verified be verb; verified form verify; verifies be verb; verifies form verify; verifying be verb; verifying form verify; verifies tense present; verify be base
warned be verb; warned form warn; warning be verb; warning form warn; warns be verb; warns form warn; warns tense present; warn be base
argued be verb; argued form argue; argues be verb; argues form argue; arguing be verb; arguing form argue; argues tense present; argue be base
borrowed be verb; borrowed form borrow; borrowing be verb; borrowing form borrow; borrows be verb; borrows form borrow; borrows tense present; borrow be base
accumulated be verb; accumulated form accumulate; accumulates be verb; accumulates form accumulate; accumulating be verb; accumulating form accumulate; accumulates tense present; accumulate be base

rule verbal =
  | v:verb y:particle -> v
  | v:base y:particle -> v
  | v:verb -> v
  | v:base -> v


# ==== Part II. Phrases (the Oxford grammars: a phrase is its head and the words that depend on it)
# ---- II.1 The noun phrase: determiners, premodifiers, the head, postmodifiers. The concept is its head turned by its
# premodifiers and by the noun its of-phrase names -- the of-phrase is the noun's postmodifier, never the verb's
# adverbial ("the capital of France": France's capital, "france capital"; "the average salary of a pharmacy
# technician": "average pharmacy technician salary"; "the symptoms of flat feet": "flat feet symptom"). A name with
# "of" in it is one name ("the University of Chicago", "the Gulf of Mexico"). A partitive before "of" ("a number of
# species", "a type of energy", "one of the largest animals", "most of the energy") quantifies: the head is what
# "of" opens; a partitive is a noun of its own class, the head of a phrase where no "of" follows ("blood type").
# A form of a verb after a determiner modifies what follows it ("most living things"), or is the head where
# nothing follows ("took the lead"); a number before the words is a modifier too ("2 h postrace")
lot be partitive; lots be partitive; variety be partitive; range be partitive; couple be partitive
handful be partitive; plenty be partitive; majority be partitive; kind be partitive; kinds be partitive
type be partitive; types be partitive; sort be partitive; sorts be partitive; form be partitive; forms be partitive
example be partitive; examples be partitive; rest be partitive; dozens be partitive; hundreds be partitive
thousands be partitive; millions be partitive; billions be partitive
rule ofnp =
  | d:determiner* ps:capital+ "of" e:determiner* qs:capital* h:capital -> concept h [ps; of; qs]
  | d:determiner* p:partitive "of" e:determiner* ms:word* h:word -> concept h ms
  | "a" "number" "of" e:determiner* ms:word* h:word -> concept h ms
  | d:determiner+ "of" e:determiner* ms:word* h:word -> concept h ms
  | d:determiner* n:numeral "of" e:determiner* ms:word* h:word -> concept h ms
  | d:determiner* ms:word* h:word "of" e:determiner* os:word* oh:word -> concept h [ms; os; oh]
  | p:possessive ms:word* h:word "of" e:determiner* os:word* oh:word -> concept h [ms; os; oh]
  | d:determiner* ms:word* h:word "of" e:possessive os:word* oh:word -> concept h [ms; os; oh]
rule np =
  | o:ofnp -> o
  | d:determiner* ms:word* h:partitive -> concept h ms
  | d:determiner+ m:verbal ms:word* h:word -> concept h [m; ms]
  | d:determiner* ms:word* h:word -> concept h ms
  | d:determiner* ms:word* h:number -> concept h ms
  | d:determiner* n:number ms:word* h:word -> concept h [n; ms]
  | d:determiner* n:numeral ms:word* h:word -> concept h [n; ms]
  | d:determiner* h:numeral -> concept h h
  | d:determiner* x:adverb+ ms:word* h:word -> concept h ms
  | p:possessive ms:word* h:word -> concept h ms
  | d:determiner+ h:verbal -> concept h h
  | g:gap -> concept g g
  | d:determiner* g:gap ms:word* h:word -> concept h [g; ms]
# after a preposition, a verb's form (never its base: "to make ATP" is a purpose) begins a noun phrase ("at selected
# time points") or ends one ("a solution to climate
# change", "problems with sleep and energy")
rule vnp =
  | m:verb ms:word* h:word -> concept h [m; ms]
  | ms:word+ h:verbal -> concept h ms
# a verb's form alone, the first of a list ("with sleep and energy")
rule vword =
  | h:verbal -> concept h h
# a noun phrase a determiner or a possessive opens: what may follow a verb the program does not teach
rule dnp =
  | d:determiner+ ms:word* h:word -> concept h ms
  | p:possessive ms:word* h:word -> concept h ms

# ---- II.2 Coordination: a list of noun phrases, each one said what the list is said
# a list of concepts ("tree rings, ice cores, and varves", "sperm and eggs"): each one said what the list is said
rule also =
  | "_c" n:np -> n
rule nplist =
  | a:np ns:also* "_c"? j:joining z:np -> [a; ns; z]
  | a:vnp ns:also* "_c"? j:joining z:np -> [a; ns; z]
  | a:vword ns:also* "_c"? j:joining z:np -> [a; ns; z]

# ---- II.3 The prepositional phrase: a preposition and its complement -- in a clause, an adverbial of its verb
# (Part III: "s v@p o"). What a preposition opens, an adverb before it the verb's ("found mainly in the skin"); a list it
# opens, each; a name given after it ("attached by tough connective tissues called tendons"), the name, and what the
# name is; a preposition and "to" one role ("arises due to crossing over": "due")
rule pp =
  | x:adverb* p:preposition o:vnp -> fun s v -> <@ s v@p o @>
  | x:adverb* p:preposition o:np -> fun s v -> <@ s v@p o @>
  | x:adverb* p:preposition os:nplist -> fun s v -> map (fun o -> <@ s v@p o @>) os
  | x:adverb* p:preposition o:np n:naming m:np -> fun s v -> [<@ s v@p m @>; <@ m be o @>]
  | x:adverb* p:preposition "to" o:np -> fun s v -> <@ s v@p o @>
  | x:adverb* p:preposition "to" os:nplist -> fun s v -> map (fun o -> <@ s v@p o @>) os

# the first of two objects (SVOO, SVOC): a pronoun, or a name a capital begins ("gave him a book", "named Rivera MVP")
rule receiver =
  | p:pronoun -> concept p p
  | h:capital -> concept h h
  | p:possessive ms:word* h:word -> concept h ms
  | d:determiner+ ms:word* h:word -> concept h ms
# the complex-transitive verbs (SVOC): their object is what the complement after it says
elect be complex; elects be complex; elected be complex; appoint be complex; appoints be complex
appointed be complex; crown be complex; crowns be complex; crowned be complex; declare be complex
declares be complex; declared be complex; consider be complex; considers be complex; considered be complex
# the ditransitive verbs (SVOO): their first object receives the second
give be ditransitive; gives be ditransitive; gave be ditransitive; given be ditransitive; send be ditransitive
sends be ditransitive; sent be ditransitive; show be ditransitive; shows be ditransitive; showed be ditransitive
tell be ditransitive; tells be ditransitive; told be ditransitive; offer be ditransitive; offers be ditransitive
offered be ditransitive; teach be ditransitive; teaches be ditransitive; taught be ditransitive; bring be ditransitive
brings be ditransitive; brought be ditransitive; lend be ditransitive; lends be ditransitive; lent be ditransitive
pay be ditransitive; pays be ditransitive; paid be ditransitive; sell be ditransitive; sells be ditransitive
sold be ditransitive; award be ditransitive; awards be ditransitive; awarded be ditransitive; grant be ditransitive
grants be ditransitive; granted be ditransitive; hand be ditransitive; hands be ditransitive; handed be ditransitive

# ==== Part III. Clauses: the verb phrase (an operator -- the first auxiliary -- the other auxiliaries, the main verb; a
# denial after the operator) and what follows it, by the seven clause patterns of the Oxford grammars, each read as the
# facts it says:
#   SVO   a monotransitive verb and its object             "Fleming discovered penicillin"   fleming discover penicillin
#   SVOA  and an adverbial                                 "... in 1928"                     fleming discover@in 1928
#   SVC   a copula and its complement                      "enzymes are proteins"            enzyme be protein
#   SVA   a copula and an adverbial                        "the museum is in Warsaw"         museum be@in warsaw
#   SV    an intransitive verb, and its adverbials          "the baby slept in the car"       baby sleep@in car
#   SVOO  a ditransitive verb: its direct object, and its indirect one as the receiver ("she gave him a book": she give
#         book; she give@to him)
#   SVOC  a complex-transitive verb: its object, and what the object is ("they elected him president": they elect him;
#         him be president)
# A passive is its verb's: the subject what the verb was done to, "by" its agent (the agents read "v@by" actively).
# A purpose clause ("green plants use sunlight to make sugar from carbon dioxide"): what the subject does to its object,
# and what it does so (a verb with no object of its own: "come together to create continents and supercontinents").
# A relative clause ("enzymes are catalysts that speed up reactions", "the heart pumps blood that
# carries oxygen"): what it says, of what it is said of -- of the subject, where the subject is that; a participle after
# the object ("replaced an earlier market built in 1808"), its roles of the object. Two verbs of one subject: each its
# object, the second its roles. A copula's roles ("aluminum is the most abundant metal in the
# earth's crust"): where the subject is, what it is of. A list of objects: each an object of the verb. A name given in
# the passive ("is called the lumen", "was named MVP", "is known as a clone"): what the subject is. An auxiliary
# before a copula ("can be found in", "will be the capital"). A single word after a copula, no determiner before it and
# no plural ("DNA is elusive", "the structure remains elusive", "the traps are interferogenic"), after an auxiliary
# or a degree ("would be much more sustainable"), each of a list of such words ("strong and edible"): a quality of the
# subject, an operator of its own ("be@quality") -- never what the subject is ("DNA is the carrier of genetic
# information", "enzymes are proteins"). A copula and roles alone ("the museum is in Warsaw"):
# where the subject is. A passive's purpose ("is used to make measurements"): what the subject does. "Is able to"
# says how the verb after it holds, never what the subject is ("unable": the verb denied). A verb the program does not
# teach: after an auxiliary or an adverb, or before an object a determiner opens.
# SVOO and SVOC (the first alternatives below): a pronoun or a name the first object, a ditransitive verb's receiver
# or a complex-transitive verb's object (what it is said to be after it)
rule vp =
  # "have" as a verb of its own (birds have feathers): what its subject has; as an auxiliary it stands before a verb
  | a:auxiliary* x:adverb* v:complex i:receiver o:np ps:pp* -> fun s -> [<@ s v i @>; <@ i be o @>; map (fun f -> f s v) ps]
  | a:auxiliary* x:adverb* v:ditransitive i:receiver o:np ps:pp* -> fun s -> [<@ s v o @>; <@ s v@to i @>; map (fun f -> f s v) ps]
  | "have" x:adverb* o:np ps:pp* -> fun s -> [<@ s have o @>; map (fun f -> f s have) ps; map (fun f -> f o have) ps]
  | "has" x:adverb* o:np ps:pp* -> fun s -> [<@ s have o @>; map (fun f -> f s have) ps; map (fun f -> f o have) ps]
  | "had" x:adverb* o:np ps:pp* -> fun s -> [<@ s have o @>; map (fun f -> f s have) ps; map (fun f -> f o have) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "to" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "to" w:verbal os:nplist ps:pp* -> fun s -> [<@ s v o @>; map (fun o2 -> <@ s w o2 @>) os; map (fun f -> f s w) ps]
  | a:auxiliary* x:adverb* v:verbal "to" w:verbal os:nplist ps:pp* -> fun s -> [map (fun o2 -> <@ s w o2 @>) os; map (fun f -> f s w) ps]
  | a:auxiliary* x:adverb* v:verbal "to" w:verbal o2:np ps:pp* -> fun s -> [<@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula n:denial a:adverb* o:np -> fun s -> [<@ s be! o @>]
  | c:copula a:adverb* o:np "that" w:verbal o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "which" w:verbal o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "that" w:verbal ps:pp+ -> fun s -> [<@ s be o @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "that" c2:copula y:adverb* w:verbal ps:pp+ -> fun s -> [<@ s be o @>; map (fun f -> f s w) ps]
  | a:auxiliary* c:copula x:adverb* v:verbal "to" w:verbal o2:np ps:pp* -> fun s -> [<@ s w o2 @>; map (fun f -> f s w) ps]
  | a:auxiliary* c:copula x:adverb* v:verbal "to" w:verbal os:nplist ps:pp* -> fun s -> [map (fun o2 -> <@ s w o2 @>) os; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "which" w:verbal ps:pp+ -> fun s -> [<@ s be o @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "that" w:word y:particle? o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "which" w:word y:particle? o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "that" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ o w o2 @>; map (fun f -> f o w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "which" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ o w o2 @>; map (fun f -> f o w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "and" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ s w o2 @>; map (fun f -> f s w) ps; map (fun f -> f o2 w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np y:adverb* w:verbal ps:pp+ -> fun s -> [<@ s v o @>; map (fun f -> f o w) ps]
  | a:auxiliary* c:copula x:adverb* n:naming o:np ps:pp* -> fun s -> [<@ s be o @>; map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* "known" "as" o:np ps:pp* -> fun s -> [<@ s be o @>; map (fun f -> f s be) ps]
  | c:copula m:modal "to" w:verbal o2:np ps:pp* -> fun s -> [<@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula m:modal "to" w:verbal ps:pp+ -> fun s -> [map (fun f -> f s w) ps]
  | c:copula m:unable "to" w:verbal o2:np ps:pp* -> fun s -> [<@ s w! o2 @>]
  | c:copula m:unable "to" w:verbal ps:pp* -> fun s -> []
  | a:auxiliary* c:copula x:adverb* v:verbal ps:pp+ -> fun s -> [map (fun f -> f s v) ps]
  | a:auxiliary* n:denial x:adverb* v:verbal o:np ps:pp* -> fun s -> [<@ s v! o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | a:auxiliary* x:adverb* v:verbal os:nplist ps:pp* -> fun s -> [map (fun o -> <@ s v o @>) os; map (fun f -> f s v) ps]
  | a:auxiliary* x:adverb* v:verbal o:np ps:pp* -> fun s -> [<@ s v o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | a:auxiliary* x:adverb* v:verbal ps:pp+ -> fun s -> [map (fun f -> f s v) ps]
  | c:copula a:adverb* os:nplist ps:pp* -> fun s -> [map (fun o -> <@ s be o @>) os; map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* o:np ps:pp* -> fun s -> [<@ s be o @>; map (fun f -> f s be) ps; map (fun f -> f o be) ps]
  | a:auxiliary* c:copula x:adverb* ps:pp+ -> fun s -> [map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* q:plain ps:pp* -> fun s -> [<@ s be@quality q @>; map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* "more" q:plain ps:pp* -> fun s -> [<@ s be@quality q @>; map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* "much" "more" q:plain ps:pp* -> fun s -> [<@ s be@quality q @>; map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* "less" q:plain ps:pp* -> fun s -> [<@ s be@quality q @>; map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* "most" q:plain ps:pp* -> fun s -> [<@ s be@quality q @>; map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* q:plain "and" r:plain ps:pp* -> fun s -> [<@ s be@quality q @>; <@ s be@quality r @>; map (fun f -> f s be) ps]
  | a:auxiliary* c:copula x:adverb* q:plain "_c" r:plain "_c"? "and" t:plain ps:pp* -> fun s -> [<@ s be@quality q @>; <@ s be@quality r @>; <@ s be@quality t @>; map (fun f -> f s be) ps]
  | a:auxiliary+ n:denial x:adverb* v:word o:np ps:pp* -> fun s -> [<@ s v! o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | a:auxiliary+ x:adverb* v:word o:np ps:pp* -> fun s -> [<@ s v o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | a:auxiliary+ x:adverb* v:word ps:pp+ -> fun s -> [map (fun f -> f s v) ps]
  | x:adverb+ v:word o:np ps:pp* -> fun s -> [<@ s v o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | x:adverb+ v:word ps:pp+ -> fun s -> [map (fun f -> f s v) ps]
  | v:word o:dnp ps:pp* -> fun s -> [<@ s v o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | v:meaning o:np -> fun s -> [<@ s v o @>]
# A subordinate clause after a verb ("nitrogen oxides form when nitrogen and oxygen combine", "a disease that occurs
# when the cell cycle is no longer regulated"): a role of that verb, its object each subject of the clause; the clause
# then said of its own subjects -- or nothing more, where its verb stands alone at the end ("when the sac breaks")
rule since =
  | k:subordinate x:np xp:pp* a:auxiliary* y:adverb* w:verbal -> fun s v -> [<@ s v@k x @>; map (fun f -> f x be) xp]
  | k:subordinate x:np xp:pp* w:vp -> fun s v -> [<@ s v@k x @>; w x; map (fun f -> f x be) xp]
  | k:subordinate xs:nplist xp:pp* w:vp -> fun s v -> [map (fun x -> <@ s v@k x @>) xs; map (fun x -> w x) xs; map (fun x -> map (fun f -> f x be) xp) xs]
# An aside after the subject ("gametogenesis, the production of sperm and eggs, involves meiosis"): what the subject is,
# then what the clause says of it; a participle's aside ("Newcastle Mela, held on the late August weekend, is an
# event"): its roles of the subject; any other aside between commas let go. A name given after the subject ("cells
# called neurons carry signals"): the name, and what it is. A list of subjects: each what the clause says. What a
# subject is of ("the products of photosynthesis are needed for cellular respiration"), said of it too. A pronoun: what
# the text was last about (the reader's). "There is" a concept somewhere: where it is.
rule clause =
  | s:np "_c" a:np ap:pp* "_c" v:vp -> [<@ s be a @>; map (fun f -> f s be) ap; map (fun f -> f a be) ap; v s]
  | s:np "_c" w:verbal ap:pp* "_c" v:vp -> [map (fun f -> f s w) ap; v s]
  | s:np "_c" j+ "_c" v:vp -> v s
  | ss:nplist "_c" j+ "_c" v:vp -> map (fun s -> v s) ss
  | s:np n:naming m:np v:vp -> [<@ m be s @>; v m]
  | ss:nplist sp:pp* v:vp -> map (fun s -> [v s; map (fun f -> f s be) sp]) ss
  | s:np sp:pp+ v:vp -> [v s; map (fun f -> f s be) sp]
  | s:np a:auxiliary* x:adverb* v:verbal ps:pp* k:since -> [map (fun f -> f s v) ps; k s v]
  | s:np a:auxiliary* x:adverb* v:verbal o:np ps:pp* k:since -> [<@ s v o @>; map (fun f -> f s v) ps; k s v]
  | s:np c:copula x:adverb* o:np "that" v:verbal ps:pp* k:since -> [<@ s be o @>; map (fun f -> f s v) ps; k s v]
  | s:np c:copula x:adverb* o:np "that" v:word ps:pp* k:since -> [<@ s be o @>; map (fun f -> f s v) ps; k s v]
  | s:np v:vp -> v s
  | p:pronoun v:vp -> v (concept p p)
  | "there" c:copula x:adverb* o:np ps:pp+ -> map (fun f -> f o be) ps
  | "there" c:copula x:adverb* os:nplist ps:pp+ -> map (fun o -> map (fun f -> f o be) ps) os
# ==== Part IV. Sentences: a declarative is its clauses (each a pattern of Part III); a list after a colon; an
# interrogative restated as its declarative (Part VII) and read by the same clause grammar
# the clauses of a sentence, each after the words before it that none reads; an aside is read only between a subject
# and its verb (clause): two nouns between commas elsewhere are as often a list's ("absorption, distribution,
# metabolism and excretion") as an aside; a list no clause reads says nothing ("starring Tommy Lee Jones, Melanie
# Griffith, Sean Bean and Sting")
rule more =
  | j* c:clause -> c
  | j* l:nplist -> []
rule sentence =
  | j* c:clause ms:more* t* -> [c; ms]

# ---- a list after a colon ("_k"), read with the sentence before it: each item one of what that sentence counted -- the
# concept a number modifies ("plants need three things: water, light, and carbon dioxide") -- else of the concept right
# before the colon ("at selected time points: pre-, mid-, and 2 h postrace")
rule tally =
  | n:number ms:word* h:word -> concept h ms
  | d:cardinal ms:word* h:word -> concept h ms
  | d:numeral ms:word* h:word -> concept h ms
rule items =
  | l:nplist -> l
  | "and"? n:np -> [n]
rule tallied =
  | j* k:tally j* "_k" l:items -> map (fun x -> <@ x be k @>) l
rule listed =
  | j* o:np "_k" l:items -> map (fun x -> <@ x be o @>) l
  | j* o:vnp "_k" l:items -> map (fun x -> <@ x be o @>) l
# the rules a sentence after a colon is read by with the one before it, in turn: the first that reads it says it (else
# the sentence is read alone)
rule colonRead =
  | w* "_k" r* -> [tallied; listed]

# ---- a question: the read its gap asks
rule qpp =
  | p:preposition o:np -> fun v -> <@ ? v@p o @>
# a concept another clause says something of ("the animal that chased the mouse"): that clause's answer, fed on
rule which =
  | k:np "that" v:verbal d:determiner* o:np -> ? v o
  | k:np "that" v:word d:determiner* o:np -> ? v o
  | k:np "which" v:verbal d:determiner* o:np -> ? v o
# A question asked after a preposition ("In what Super Bowl did Rivera play?", "At what university is Bellomy Field
# located?") reads the verb in that role, and the verb alone where the facts give it none; one whose answer is two
# prepositions on ("characterized by the presence of what?") the verb in the last role, then the first; how something
# is done ("How does a neon light produce visible light?"), what it is done by; what a subject does to something, a
# role said after it ("What do green plants make from sunlight?"), the verb's object.
rule qcore =
  | s:np "_c" "which" c:copula x:np p:preposition w:wh -> [<@ s be@p ? @>; <@ x be@p ? @>]
  | s:np "_c" "which" c:copula w:wh -> [<@ s be ? @>]
  | w:wh a:auxiliary s:np x:adverb* v:verbal "to" w2:verbal -> <@ s v ? @>
  | w:wh a:auxiliary s:np x:adverb* v:word "to" w2:verbal -> <@ s v ? @>
  | w:wh a:auxiliary s:np x:adverb* v:verbal "to" w2:word -> <@ s v ? @>
  | w:wh a:auxiliary s:np x:adverb* v:word "to" w2:word -> <@ s v ? @>
  | s:np "that" r:verbal rp:pp* a:auxiliary* x:adverb* v:verbal w:wh -> <@ s v ? @>
  | s:np "that" r:verbal rp:pp* a:auxiliary* x:adverb* v:word w:wh -> <@ s v ? @>
  | s:np "that" r:word rp:pp* a:auxiliary* x:adverb* v:verbal w:wh -> <@ s v ? @>
  | s:np "that" r:word rp:pp* a:auxiliary* x:adverb* v:word w:wh -> <@ s v ? @>
  | w:wh c:copula k:np "for" x:np -> [<@ x be ? @>; <@ ? be x @>]
  | w:wh k:np "of" n:np c:copula x:adverb* v:verbal p:preposition y:np -> [<@ y be ? @>; <@ ? v@p y @>]
  | w:wh c:copula "by" "far" x:np -> [<@ ? be x @>]
  | p:preposition w:wh k:np a:auxiliary s:np x:adverb* v:verbal o:np? -> [<@ s v@p ? @>; <@ s v ? @>]
  | p:preposition w:wh k:np a:auxiliary s:np x:adverb* v:word o:np? -> [<@ s v@p ? @>; <@ s v ? @>]
  | p:preposition w:wh k:np c:copula s:np x:adverb* v:verbal -> [<@ s v@p ? @>; <@ s be@p ? @>; <@ s v ? @>]
  | p:preposition w:wh k:np c:copula s:np x:adverb* v:word -> [<@ s v@p ? @>; <@ s v ? @>]
  | s:np sp:pp* c:copula x:adverb* v:verbal p:preposition k:np q:preposition w:wh -> [<@ s v@q ? @>; <@ s v@p ? @>]
  | s:np sp:pp* a:auxiliary* x:adverb* v:verbal p:preposition k:np q:preposition w:wh -> [<@ s v@q ? @>; <@ s v@p ? @>]
  | "how" a:auxiliary s:np x:adverb* v:verbal o:np -> [<@ s v@by ? @>; <@ o v@by ? @>]
  | "how" a:auxiliary s:np x:adverb* v:word o:np -> [<@ s v@by ? @>; <@ o v@by ? @>]
  | "how" a:auxiliary s:np x:adverb* v:verbal -> [<@ s v@by ? @>; <@ s v ? @>]
  | w:wh a:auxiliary s:np x:adverb* v:verbal ps:qpp+ -> [<@ s v ? @>]
  | "how" "many" k:np a:auxiliary s:np sp:pp* x:adverb* v:verbal -> [<@ s v ? @>]
  | "how" "many" k:np a:auxiliary s:np sp:pp* x:adverb* v:word -> [<@ s v ? @>]
  | w:interrogative k:np a:auxiliary s:np sp:pp* x:adverb* v:verbal -> [<@ s v ? @>]
  | w:interrogative k:np a:auxiliary s:np sp:pp* x:adverb* v:word -> [<@ s v ? @>]
  | w:interrogative k:np a:auxiliary s:np sp:pp* x:adverb* "have" -> [<@ s have ? @>]
  | "when" c:copula s:np sp:pp+ v:verbal -> <@ s v@in ? @>
  | "when" c:copula s:np sp:pp+ v:word -> <@ s v@in ? @>
  | "when" a:auxiliary s:np sp:pp+ v:verbal -> <@ s v@in ? @>
  | "when" a:auxiliary s:np sp:pp+ v:word -> <@ s v@in ? @>
  | "where" a:auxiliary s:np sp:pp* v:verbal o:np -> [<@ s v@in ? @>; <@ o v@in ? @>; <@ s v@at ? @>]
  | "where" a:auxiliary s:np sp:pp* v:word o:np -> [<@ s v@in ? @>; <@ o v@in ? @>; <@ s v@at ? @>]
  | "where" a:auxiliary s:np "and" s2:np v:verbal o:np -> [<@ s v@in ? @>; <@ s2 v@in ? @>; <@ o v@in ? @>]
  | "where" a:auxiliary s:np "and" s2:np v:word o:np -> [<@ s v@in ? @>; <@ s2 v@in ? @>; <@ o v@in ? @>]
  | w:wh a:auxiliary s:np sp:pp+ x:adverb* v:verbal -> <@ s v ? @>
  | w:wh a:auxiliary s:np sp:pp+ x:adverb* v:word -> <@ s v ? @>
  | s:np sp:pp* c:copula x:adverb* "called" w:wh? -> [<@ s be ? @>; <@ ? be s @>]
  | w:wh kp:pp+ v:verbal o:np -> <@ ? v o @>
  | w:wh kp:pp+ v:word o:np -> <@ ? v o @>
  | w:wh k:np x:adverb+ v:verbal o:np -> <@ ? v o @>
  | w:wh k:np x:adverb+ v:word o:np -> <@ ? v o @>
  | w:wh k:np kp:pp+ "means" d:determiner* x:np -> [<@ ? be x @>; <@ x be ? @>]
  | w:wh k:np "means" d:determiner* x:np -> [<@ ? be x @>; <@ x be ? @>]
  | w:wh k:np "is" "called" -> [<@ ? be k @>]
  | s:np sp:pp* a:auxiliary* x:adverb* v:verbal y* p:preposition w:wh k:np? ps:pp* -> <@ s v@p ? @>
  | s:np sp:pp* c:copula x:adverb* v:verbal p:preposition w:wh k:np? ps:pp* -> <@ s v@p ? @>
  | w:wh v:verbal d:determiner* r:which -> <@ ? v r @>
  | w:wh v:word d:determiner* r:which -> <@ ? v r @>
  | "when" c:copula s:np v:verbal -> <@ s v@in ? @>
  | "when" a:auxiliary s:np v:verbal d:determiner* o:np -> [<@ s v@in ? @>; <@ o v@in ? @>]
  | "when" a:auxiliary s:np v:verbal -> <@ s v@in ? @>
  | "when" c:copula s:np v:word -> <@ s v@in ? @>
  | "when" a:auxiliary s:np v:word -> <@ s v@in ? @>
  | w:wh a:auxiliary s:np n:denial v:verbal -> <@ s v! ? @>
  | w:wh a:auxiliary s:np n:denial v:word -> <@ s v! ? @>
  | "where" c:copula s:np v:verbal -> <@ s v@in ? @>
  | "where" a:auxiliary s:np v:verbal -> <@ s v@in ? @>
  | w:wh a:auxiliary s:np x:adverb* v:verbal p:preposition -> <@ s v@p ? @>
  | w:wh a:auxiliary s:np x:adverb* v:verbal o:np p:preposition -> [<@ s v@p ? @>; <@ o v@p ? @>]
  | w:wh a:auxiliary s:np x:adverb* v:word o:np p:preposition -> [<@ s v@p ? @>; <@ o v@p ? @>]
  | w:wh a:auxiliary s:np x:adverb* v:verbal -> <@ s v ? @>
  | w:wh k:np kp:pp* v:verbal o:np -> <@ ? v o @>
  | w:wh k:np kp:pp* v:verbal ps:qpp+ -> map (fun f -> f v) ps
  | w:wh v:verbal o:np -> <@ ? v o @>
  | w:wh v:verbal ps:qpp+ -> map (fun f -> f v) ps
  | w:wh c:copula s:np v:verbal -> <@ ? v s @>
  | a:auxiliary s:np v:verbal o:np -> <@ s v o ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:verbal o:np p:preposition k:np? w:wh -> <@ s v@p ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:verbal p:preposition k:np? w:wh -> <@ s v@p ? @>
  | s:np sp:pp* c:copula x:adverb* v:verbal p:preposition k:np? w:wh -> <@ s v@p ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:verbal k:np? w:wh -> <@ s v ? @>
  | "where" c:copula s:np v:word -> <@ s v@in ? @>
  | "where" c:copula s:np -> [<@ s be@in ? @>; <@ s be@at ? @>]
  | "where" a:auxiliary s:np v:word -> <@ s v@in ? @>
  | w:wh a:auxiliary s:np x:adverb* v:word p:preposition -> <@ s v@p ? @>
  | w:wh a:auxiliary s:np x:adverb* "have" -> <@ s have ? @>
  | w:wh a:auxiliary s:np x:adverb* v:word -> <@ s v ? @>
  | w:wh k:np kp:pp* v:word o:np -> <@ ? v o @>
  | w:wh k:np kp:pp* v:word ps:qpp+ -> map (fun f -> f v) ps
  | w:wh k:np kp:pp* c:copula a:adverb* v:word ps:qpp+ -> map (fun f -> f v) ps
  | w:wh c:copula a:adverb* v:word ps:qpp+ -> map (fun f -> f v) ps
  | w:wh c:copula a:adverb* x:np -> [<@ x be ? @>; <@ ? be x @>]
  | w:wh "has" o:np -> <@ ? have o @>
  | w:wh "have" o:np -> <@ ? have o @>
  | w:wh v:word y:particle o:np -> <@ ? v o @>
  | w:wh v:word o:np -> <@ ? v o @>
  | w:wh v:word ps:qpp+ -> map (fun f -> f v) ps
  | w:wh k:np c:copula a:adverb* x:np -> [<@ x be ? @>; <@ ? be x @>]
  | a:auxiliary s:np v:word o:np -> <@ s v o ? @>
  | c:copula s:np o:np -> <@ s be o ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:word o:np p:preposition k:np? w:wh -> <@ s v@p ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:word p:preposition k:np? w:wh -> <@ s v@p ? @>
  | s:np sp:pp* c:copula x:adverb* v:word p:preposition k:np? w:wh -> <@ s v@p ? @>
  | s:np sp:pp* "have" x:adverb* k:np? w:wh -> <@ s have ? @>
  | s:np sp:pp* "has" x:adverb* k:np? w:wh -> <@ s have ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:word k:np? w:wh -> <@ s v ? @>
  | s:np sp:pp* c:copula x:adverb* v:word w:wh -> <@ s v ? @>
  | s:np c:copula a:adverb* d:determiner* p:partitive "of" w:interrogative k:np -> [<@ s be ? @>]
  | s:np c:copula a:adverb* d:determiner* p:partitive "of" w:wh -> [<@ s be ? @>]
  | l:nplist c:copula a:adverb* d:determiner* p:partitive "of" w:interrogative k:np -> map (fun s -> <@ s be ? @>) l
  | l:nplist c:copula a:adverb* d:determiner* p:partitive "of" w:wh -> map (fun s -> <@ s be ? @>) l
  | s:np sp:pp* "has" x:adverb* w:interrogative k:np -> <@ s have ? @>
  | s:np sp:pp* "have" x:adverb* w:interrogative k:np -> <@ s have ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:word w:interrogative k:np -> <@ s v ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:verbal w:interrogative k:np -> <@ s v ? @>
  | s:np c:copula k:np? w:wh -> [<@ s be ? @>]
  | s:np j* c:copula a:adverb* w:wh -> [<@ s be ? @>]
# a question, after any words before it that none reads ("Upon death of an organism, during composition, what ..."),
# and before any after it -- read once, here, for every form of question
rule question =
  | j* q:qcore t* -> q
# ==== Part V. Writing: a fact said back as a sentence -- its subject, its verb in the present agreeing with the subject
# in number (the Oxford grammars' subject-verb concord), its object or complement
# ---- saying (the owner, 2026-12-04: what is said, and how, the program's alone, never the sayer's code). A say rule
# runs forwards: each capture said with the words it is given, as its type says -- a class or its own word, where the
# word is of it; a relation of the program, what its facts carry the word to ("be with-many are"); "lower" the word in
# lower case; "present" the verb's present, "unpresent" the base of a verb said in its present; "one" / "many" the
# word where it names one / many (its singular, the grammar's, itself or another; or its plural's ending "agrees-as"
# many);
# "common" the word where no capital begins it; "same-" a capture, the word where it is the same name as that
# capture's last word; "un-" a type, the word where that type says it no way; "unsaid" heard and not said ("unsaid-" a
# type: where that type says it). Of the sayings that say every capture whole, the deepest.
#
# a fact: "s" its subject's words, "v" its verb, "n" where it is denied, "p" its role, "o" its object's words. The
# subject's last word says the verb's number: of one, "be" as "copula-one" carries it ("is"), the verb's present
# ("kills"; "with-one": "has"), "does not" before a denied verb; of many, "copula-many" ("are"), the verb as it is
# ("with-many": "has" -> "have"), "do not". A plural's ending that stands for itself ("-ics") still agrees as many
# ("agrees-as"). A role: a preposition said, a role of none ("quality": what a copula says of its subject) let go. A
# fact none of these says, its words in turn.
be copula-one is; be copula-many are; have with-one has; do with-one does
is with-many are; was with-many were; has with-many have; does with-many do
ics agrees-as many
rule ofOne =
  | m* h:one -> []
rule ofMany =
  | m* h:many -> []
rule roleOf =
  | x:preposition -> []
  | x:unsaid-un-preposition -> []
rule sayFact =
  | s:ofOne v:copula-one p:roleOf? o+ -> []
  | s:ofOne v:copula-one n:unsaid "not" p:roleOf? o+ -> []
  | s:ofOne v:with-one p:roleOf? o+ -> []
  | s:ofOne v:present p:roleOf? o+ -> []
  | s:ofOne v:un-present p:roleOf? o+ -> []
  | s:ofOne "does" n:unsaid "not" v p:roleOf? o+ -> []
  | s:ofMany v:copula-many p:roleOf? o+ -> []
  | s:ofMany v:copula-many n:unsaid "not" p:roleOf? o+ -> []
  | s:ofMany v:with-many p:roleOf? o+ -> []
  | s:ofMany v p:roleOf? o+ -> []
  | s:ofMany "do" n:unsaid "not" v p:roleOf? o+ -> []
  | s+ v p? o+ -> []
  | s+ n:unsaid "not" v p? o+ -> []
# a question's own auxiliary, where it asks of its subject ("what do antibiotics not kill"): the word after its first,
# said as the answer's agrees with it
rule doword =
  | "do" -> []
  | "does" -> []
  | "did" -> []
rule auxed =
  | w a:doword r+ -> auxOf
rule auxOf =
  | a:lower -> []
# a passive's agent ("what was killed by penicillin"): the role a question asks of as the verb's subject too
by be agent
# a fact asked of with the question's own auxiliary ("x"), where the question has no statement form: denied, the
# auxiliary kept ("antibiotics do not kill viruses"); "do" and "did" said with the verb ("do" let go after, as any
# statement's)
rule didding =
  | "did" -> []
rule sayAsked =
  | s+ x:auxiliary n:unsaid "not" v:un-copula p? o+ -> []
  | s+ x:doing v:un-copula p? o+ -> []
  | s+ x:didding v:un-copula p? o+ -> []
# a fact asked of its subject (a test's question: what a text's own facts answer): "what", the copula agreeing with
# the subject, and the subject ("What is vestibular system?", "What are enzymes?") -- of a fact of "be", in no role and
# affirmed; no other fact is asked so
rule sayWhatIs =
  | "what" v:copula-one s:ofOne -> []
  | "what" v:copula-many s:ofMany -> []
# a yes / no question answered: "yes" and the statement as asked, "no" and the statement turned ("s"); where the
# question has no statement form, the word alone. The words a verdict is said in (what a yes / no gold is judged by):
# what "is-verdict" carries "_verdict" to.
_verdict is-verdict yes; _verdict is-verdict no; _verdict is-verdict maybe
rule sayYes =
  | "yes" "_c" s+ -> []
  | "yes" -> []
rule sayNo =
  | "no" "_c" s+ -> []
  | "no" -> []
# the verdict an answer says: the one it begins with ("Yes, antibiotics kill bacteria."), said as the program says it
rule verdictOf =
  | "yes" r* -> sayYes
  | "no" r* -> sayNo
  | "maybe" r* -> sayMaybe
rule sayMaybe =
  | "maybe" -> []

# ==== Part VI. Spelling: what the edge's marks say, a sentence as it is written, a proper name
# ---- a sentence's spelling: what its marks say, and what words say nothing, said by the stages "spelling" names, in
# turn, before the sentence is read. An aside in brackets ("long-chain hydrocarbons (such as motor oils) are viscous")
# is let go, with any aside within it, and one not closed with all after it; a closing bracket with no opening, let go;
# a word cut at a hyphen ("pre-, mid-, and 2 h postrace") names nothing on its own: let go; a blank, as "said-as" says
# it; a comma parts what is said -- none before the first word said, none after the last, one between two.
rule spelling =
  | w:unmarked w:unmarkedOn* -> [headed]
  | w* m:spellmark r* -> [spelled; headed]
  | c:comma r* -> [spelled; headed]
  | w* c:comma -> [spelled; headed]
  | w* c:comma d:comma r* -> [spelled; headed]
# a sentence with nothing to spell: no mark but commas, a word first and after each comma
rule unmarked =
  | x:un-punctuation -> []
rule unmarkedOn =
  | x:un-punctuation -> []
  | c:comma x:un-punctuation -> []
rule spelled =
  | w* -> spelledSaid
rule spelledSaid =
  | w:quiet* w:spelledWord w:onward* w:tail* -> []
  | w:quiet* w:tail* -> []
rule spelledWord =
  | x:un-punctuation -> []
  | x:said-as -> []
rule aside =
  | o:unsaid-opening y:inside* c:unsaid-closing -> []
rule inside =
  | y:unsaid-un-bracket -> []
  | z:aside -> []
rule unsaidPart =
  | z:aside -> []
  | c:unsaid-closing -> []
  | x:unsaid h:unsaid-cut -> []
rule quiet =
  | x:unsaidPart -> []
  | k:unsaid-comma -> []
rule onward =
  | x:unsaidPart -> []
  | x:spelledWord -> []
  | k:comma q:quiet* x:spelledWord -> []
rule tail =
  | x:unsaidPart -> []
  | k:unsaid-comma -> []
  | o:unsaid-opening y:inside* -> []
# a section's number and heading before its first sentence ("4 Protein Metabolism Digestion of proteins begins ..."):
# the number, then words a capital begins, the last of them the sentence's first -- the heading says nothing
rule headed =
  | n:number h:capital+ f:capital s:un-capital r* -> headedSaid
rule headedSaid =
  | f s r* -> []
# ---- a saying as it is written: a capital first, a full stop ("_p") after it -- a question's, its mark ("_q")
rule written =
  | c:comma* f w* -> writtenSaid
rule writtenSaid =
  | c* f:capitalized w* "_p" -> []
rule writtenAsked =
  | c:comma* f w* -> askedSaid
rule askedSaid =
  | c* f:capitalized w* "_q" -> []
# ---- a name a capital begins, the modifiers a capital begins right before it, is one name ("Alexander Fleming"): a
# concept's words (its modifiers in the order said, then its head) said as the modifiers left and the name
rule proper =
  | d:determiner ps:un-determiner+ "of" qs:capital* h:capital -> [properMods; properNameOf]
  | ps:un-determiner+ "of" qs:capital* h:capital -> [properMods; properNameOf]
  | ms:un-preposition* ps:capital* h:capital -> [properMods; properName]
rule properMods =
  | ms* -> []
rule properName =
  | ps* h -> []
# a name with "of" in it ("University of Chicago", "Gulf of Mexico"): one name, its "of" with it (Part II)
rule properNameOf =
  | ps* "of" qs* h -> []

# ==== Part VII. Interrogatives (the Oxford grammars: a yes / no question by subject-operator inversion, a wh-question
# by the wh-element fronted): each form restates the question as the declarative it inverts, its gap ("qgap") where
# the wh-element stands, read by the clause grammar of Parts II-IV
# ---- a question's forms (the owner, 2026-12-04: a question read by the program alone, never by the reader's code).
# A form reads the question's words and names the rules that say it as a statement -- its words in a statement's order,
# the gap ("qgap") where the answer stands -- then read as a sentence; each alternative of a form gives every way it
# reads the question as deep as its deepest. An action names the rule that says what is read, then (where the answer
# is said otherwise) the one the answer is said in, then (a test's) the statement turned. A capture typed "lower" is
# said in lower case; "present" as the verb's present form.
rule asking =
  | "what" -> []
  | "which" -> []
  | "who" -> []
  | "whom" -> []
rule vb =
  | x:verb -> []
  | x:base -> []
rule bound =
  | x:determiner -> []
  | x:possessive -> []
  | x:preposition -> []
# a word no verb (a class, an open word or a number; a verb's base where "notverb", the form of no verb a copula asks of)
rule nonverb =
  | x:word -> []
  | x:number -> []
  | x:determiner -> []
  | x:possessive -> []
  | x:preposition -> []
  | x:adverb -> []
  | x:conjunction -> []
  | x:pronoun -> []
  | x:numeral -> []
  | x:cardinal -> []
  | x:comma -> []
  | x:copula -> []
  | x:auxiliary -> []
  | x:denial -> []
  | x:particle -> []
  | x:gap -> []
  | x:naming -> []
  | x:modal -> []
  | x:unable -> []
  | x:subordinate -> []
  | x:joining -> []
  | x:existential -> []
  | x:meaning -> []
  | x:wh -> []
  | x:whereabout -> []
# a word no particle: what follows a verb's particles
rule unparticled =
  | x:word -> []
  | x:number -> []
  | x:determiner -> []
  | x:possessive -> []
  | x:preposition -> []
  | x:adverb -> []
  | x:conjunction -> []
  | x:pronoun -> []
  | x:numeral -> []
  | x:cardinal -> []
  | x:comma -> []
  | x:copula -> []
  | x:auxiliary -> []
  | x:denial -> []
  | x:gap -> []
  | x:naming -> []
  | x:modal -> []
  | x:unable -> []
  | x:subordinate -> []
  | x:joining -> []
  | x:existential -> []
  | x:meaning -> []
  | x:wh -> []
  | x:whereabout -> []
  | x:verb -> []
  | x:base -> []
rule notverb =
  | x:nonverb -> []
  | x:base -> []
rule content =
  | x:word -> []
  | x:number -> []
# a word of no wh-word's class: what stands before the first wh-word, and before the end of a question none asks by
rule unasking =
  | x:word -> []
  | x:number -> []
  | x:determiner -> []
  | x:possessive -> []
  | x:preposition -> []
  | x:adverb -> []
  | x:conjunction -> []
  | x:pronoun -> []
  | x:numeral -> []
  | x:cardinal -> []
  | x:comma -> []
  | x:copula -> []
  | x:auxiliary -> []
  | x:denial -> []
  | x:particle -> []
  | x:gap -> []
  | x:naming -> []
  | x:modal -> []
  | x:unable -> []
  | x:subordinate -> []
  | x:joining -> []
  | x:existential -> []
  | x:meaning -> []
  | x:whereabout -> []
  | x:verb -> []
  | x:base -> []
  | "how" -> []
  | "why" -> []
  | "whose" -> []

# the forms a question is read by, in turn: the first that reads it says the statements it asks
rule questionRead =
  | w* -> [named; asked]

# a name asked ("what is the name of X", "what is another term for X", "what term means X", "what word describes X"):
# what X is called -- X is the gap; a sentence asked so is asked so alone
rule namesort =
  | "scientific" -> []
  | "common" -> []
  | "technical" -> []
  | "general" -> []
rule nameword =
  | "name" -> []
  | "term" -> []
  | "word" -> []
rule nameof =
  | "of" -> []
  | "for" -> []
rule namemeans =
  | "means" -> []
  | "describes" -> []
  | "refers" -> []
  | "refers" "to" -> []
rule named =
  | w:asking c:copula d:determiner* k:namesort* n:nameword p:nameof x+ "called"* -> namedIs
  | w:asking n:nameword m:namemeans x+ "called"* -> namedIs
rule namedIs =
  | x+ "is" "qgap" -> []
# the other forms: a question that puts its auxiliary before its subject ("what did England do in ...", "where was X
# born"), said with the auxiliary after the subject -- the subject ending where a verb begins, or (no verb taught,
# after an auxiliary) at the last word -- the gap at the end, and right after the verb (its particles with it) where
# words follow ("what do waves deposit to form sandbars": waves do deposit what); "where" and "when", the gap after
# "in"; a copula and no verb ("who is the head coach of the Broncos", "what is the mayor of Warsaw called"): what it
# names is the gap; how something is done ("how does a neon light produce visible light"): by what, said with its
# auxiliary before the verb it helps; the question as it stands, its wh-word the gap; ending on a preposition or an
# article ("Steam can vary in?", "Newton was recognized by the?"), the gap at its end
rule asked =
  | w:asking a:auxiliary s+ v:vb y:particle* f:unparticled r* -> atVerb
  | w:asking a:auxiliary s+ v:vb y:particle* r* -> atEnd
  | w:asking a:copula s+ v:vb y:particle* f:unparticled r* -> atVerb
  | w:asking a:copula s+ v:vb y:particle* r* -> atEnd
  | w:whereabout a:auxiliary s+ v:vb y:particle* f:unparticled r* -> atVerbIn
  | w:whereabout a:auxiliary s+ v:vb y:particle* r* -> atEndIn
  | w:whereabout a:copula s+ v:vb y:particle* f:unparticled r* -> atVerbIn
  | w:whereabout a:copula s+ v:vb y:particle* r* -> atEndIn
  | w:asking a:auxiliary s:nonverb+ v:content -> atEnd
  | w:whereabout a:auxiliary s:nonverb+ v:content -> atEndIn
  | w:asking a:copula s:notverb+ "called"? -> copulaEnd
  | w:whereabout a:copula s:notverb+ "called"? -> copulaEndIn
  | "how" a:auxiliary s+ v:base r* -> [howRead; howSaid]
  | "how" a:auxiliary s+ -> howRead
  | "how" a:copula s+ -> howRead
  | j:unasking* w:asking r* -> gapped
  | r:unasking+ p:preposition d:determiner? -> endGap
  | r:unasking+ p:copula d:determiner? -> endGap
rule atVerb =
  | s+ a v y* "qgap" f r* -> []
rule atEnd =
  | s+ a v y* r* "qgap" -> []
rule atVerbIn =
  | s+ a v y* "in" "qgap" f r* -> []
rule atEndIn =
  | s+ a v y* r* "in" "qgap" -> []
rule copulaEnd =
  | s+ a "qgap" -> []
rule copulaEndIn =
  | s+ a "in" "qgap" -> []
rule howRead =
  | s+ v? r* "by" "qgap" -> []
rule howSaid =
  | s+ a v r* "by" "qgap" -> []
rule gapped =
  | j* "qgap" r* -> []
rule endGap =
  | r+ p "qgap" -> []
# a yes / no question ("is columbus day a national holiday", "do antibiotics kill viruses"): the statement it tests --
# its copula after its subject; an auxiliary before a verb let go ("do"), folded into the verb ("does": its present),
# or kept ("can stress cause skin rashes": stress can cause skin rashes); kept before what is not a verb -- and that
# statement turned: "not" after the copula or the auxiliary, let go where the question says it
rule doing =
  | "do" -> []
rule doesing =
  | "does" -> []
rule subject =
  | n:np -> []
  | p:pronoun -> []
  | p:existential -> []
  | l:nplist -> []
  | v:vb n:np -> []
  | d:determiner* c:content+ -> []
  | f n:unbound* -> []
# a word that does not end a test's subject (no determiner, possessive, preposition or verb begins what is said of it)
rule unbound =
  | x:word -> []
  | x:number -> []
  | x:adverb -> []
  | x:conjunction -> []
  | x:pronoun -> []
  | x:numeral -> []
  | x:cardinal -> []
  | x:comma -> []
  | x:copula -> []
  | x:auxiliary -> []
  | x:denial -> []
  | x:particle -> []
  | x:gap -> []
  | x:naming -> []
  | x:modal -> []
  | x:unable -> []
  | x:subordinate -> []
  | x:joining -> []
  | x:existential -> []
  | x:meaning -> []
  | x:wh -> []
  | x:whereabout -> []
rule testverb =
  | x:vb -> []
  | "have" -> []
  | "has" -> []
  | "had" -> []
rule tested =
  | c:copula s:subject "not" r+ -> [testNot; testNot; testNotTurned]
  | c:copula s:subject r+ -> [testCopula; testCopula; testCopulaTurned]
  | a:auxiliary s:subject "not" x:adverb* v:testverb r* -> [testNotVerb; testNotVerb; testNotVerbTurned]
  | a:doing s:subject x:adverb* v:testverb r* -> [testVerb; testVerb; testVerbTurned]
  | a:doesing s:subject x:adverb* v:testverb r* -> [testVerb; testDoes; testVerbTurned]
  | a:auxiliary s:subject x:adverb* v:testverb r* -> [testVerb; testKept; testVerbTurned]
  | a:auxiliary s:subject x:adverb* c:copula y:adverb* v:vb r* -> [testBe; testBeKept; testBeTurned]
  | a:auxiliary s:subject b:bound r* -> [testBound; testBound; testBoundTurned]
  | a:auxiliary s:subject b:content -> [testBound; testBound; testBoundTurned]
rule testNot =
  | s+ c:lower "not" r+ -> []
rule testNotTurned =
  | s+ c:lower r+ -> []
rule testCopula =
  | s+ c:lower r+ -> []
rule testCopulaTurned =
  | s+ c:lower "not" r+ -> []
rule testNotVerb =
  | s+ "not" x* v r* -> []
rule testNotVerbTurned =
  | s+ x* v r* -> []
rule testVerb =
  | s+ x* v r* -> []
rule testDoes =
  | s+ x* v:present r* -> []
  | s+ x* "does" v r* -> []
rule testKept =
  | s+ x* a:lower v r* -> []
rule testVerbTurned =
  | s+ x* a:lower "not" v r* -> []
rule testBe =
  | s+ x* c y* v r* -> []
rule testBeKept =
  | s+ x* a:lower c y* v r* -> []
rule testBeTurned =
  | s+ x* a:lower "not" c y* v r* -> []
rule testBound =
  | s+ a:lower b r* -> []
rule testBoundTurned =
  | s+ a:lower "not" b r* -> []
# a read no question asks: what kind or part of something is asked ("what type of drug", "which part of the eye") --
# never what is said to be of it; what a concept is asked ("What is DNA?", "What is a cell?": the question names it
# and nothing more) -- never what is it
rule whatwhich =
  | "what" -> []
  | "which" -> []
rule kindword =
  | "type" -> []
  | "types" -> []
  | "kind" -> []
  | "kinds" -> []
  | "sort" -> []
  | "part" -> []
  | "parts" -> []
  | "form" -> []
rule article =
  | "a" -> []
  | "an" -> []
rule defword =
  | x:word -> []
  | x:number -> []
  | x:base -> []
rule unasked =
  | j* w:whatwhich k:kindword "of" r* -> <@ ? be@of qgap @>
rule defined =
  | "what" c:copula d:article? x:defword -> <@ ? be qgap @>
  | "what" c:copula d:article? m:defword x:defword -> <@ ? be qgap @>
  | "what" c:copula d:article? m:defword n:defword x:defword -> <@ ? be qgap @>
# a question asked inside another ("what chased the animal that chased the mouse"): a relative clause after its first word
rule nested =
  | x+ "that" y* -> []
  | x x2+ "which" y* -> []
# a question in the form of a test: a copula or an auxiliary first, three words at least
rule testing =
  | c:copula x x2+ -> []
  | a:auxiliary x x2+ -> []

# ==== Part VIII. Answers said in the question's own words
# ---- an answer said in the question's own words: the statement a question was read as (its said words: "qgap" where
# the answer stands; where the gap asks of a concept after it, "which architectural building", "qtail" after that
# concept's words) said again by the forms "filled" names, in turn -- a form that does not read the words, or reads
# them in more than one way, leaves them as they are. "answer" is the answer's words, as the capsules name it;
# "several" is there where several concepts answer; "role" the closing fact's role, where it is another than the role
# the read asked ("asked").
# several answers, as the capsules name them, each after a comma ("_c") but the first: said as a list ("penicillin,
# ampicillin and streptomycin"), the last after "and" ("answersListed"); and "several", where there is more than one
# ("answersSeveral")
rule answersListed =
  | i:listItem m:listMore* k:comma j:listItem -> sayList
rule answersSeveral =
  | i:listItem m:listMore* k:comma j:listItem -> sayMany
rule listItem =
  | x:un-comma+ -> []
rule listMore =
  | k:comma x:un-comma+ -> []
rule sayList =
  | i+ m* "and" j+ -> []
rule sayMany =
  | "several" -> []
rule filled =
  | w* -> [stated; folded; spanned; roled; placedTail; placedEnd; placedAt]
# a wh-word first with its auxiliary ("where does the energy produced by plants come from"): the auxiliary before the
# verb it helps (its base: "produced" is not), the wh-word let go; "what are the little sacs ... called": the sacs are
# called the answer
rule whenword =
  | "where" -> []
  | "when" -> []
  | "how" -> []
  | "why" -> []
rule stated =
  | w:whenword a:auxiliary s:un-base+ v:base r* "qgap" t* -> statedHelped
  | "qgap" c:copula s+ "called" -> statedCalled
rule statedHelped =
  | s+ a v r* "qgap" t* -> []
rule statedCalled =
  | s+ c "called" "qgap" -> []
# "do" / "does" before a verb ("the Hmong do live in", "birds do have"): the statement says the verb itself, its present
# after "does"
rule folded =
  | b* "do" v:testverb r* -> foldedDo
  | b* "does" v:vb r* -> foldedDoes
rule foldedDo =
  | b* v r* -> []
rule foldedDoes =
  | b* v:present r* -> []
# a kind or a part asked ("what type of drug", "which part of the eye"): the noun phrase "of" opens is the gap's
# concept's too
rule spanned =
  | b* "qgap" c+ "qtail" "of" n:np r* -> spannedOf
rule spannedOf =
  | b* "qgap" c+ "of" n+ "qtail" r* -> []
# the preposition before the gap, where it is the role the read asked, the closing fact's own ("where is the funfair
# held" asks "in", a fact "held on" says "on")
rule roled =
  | b* p:preposition "qgap" r* -> roledBy
rule roledBy =
  | b* p:unsaid-same-asked role "qgap" r* -> []
# the gap asks of a concept after it ("e" its last word): the answer after that concept's words, "the" before them
# where no determiner stands ("the architectural building <answer> was demolished"); "part of" opening them, the
# answer in the part's place ("the head of the sperm"); where the answer names that concept itself (its last word the
# same name), in their place ("the vestibular system controls balance": "the" before a common name). Several standing
# first, the subject: the verb after them agreeing with many.
rule partword =
  | "part" -> []
  | "parts" -> []
rule ofword =
  | "of" -> []
rule firstCommon =
  | f:common m* -> []
rule firstNamed =
  | f:un-common m* -> []
rule placedTail =
  | b* d:determiner? "qgap" h:partword? o:ofword? c* e "qtail" v r* -> placedConcept
  | b* d:determiner? "qgap" h:partword? o:ofword? c* e "qtail" -> placedConcept
rule placedConcept =
  | b* d answer+ h:unsaid? o:unsaid? c:unsaid* e:unsaid-same-answer v? r* several:unsaid? -> []
  | b* "the" answer:firstCommon h:unsaid? o:unsaid? c:unsaid* e:unsaid-same-answer v? r* several:unsaid? -> []
  | b* answer:firstNamed h:unsaid? o:unsaid? c:unsaid* e:unsaid-same-answer v? r* several:unsaid? -> []
  | answer:firstNamed h:unsaid? o:unsaid? c:unsaid* e:unsaid-same-answer several:unsaid v:with-many r* -> []
  | answer:firstNamed h:unsaid? o:unsaid? c:unsaid* e:unsaid-same-answer several:unsaid v:unpresent r* -> []
  | b* d h:unsaid answer+ o c* e:un-same-answer v? r* several:unsaid? -> []
  | b* "the" h:unsaid answer+ o c* e:un-same-answer v? r* several:unsaid? -> []
  | b* d o? c* e:un-same-answer answer+ v? r* several:unsaid? -> []
  | b* d h c* e:un-same-answer answer+ v? r* several:unsaid? -> []
  | b* "the" o? c* e:un-same-answer answer+ v? r* several:unsaid? -> []
  | b* "the" h c* e:un-same-answer answer+ v? r* several:unsaid? -> []
# a preposition the gap stands after, with words after the gap ("the comet did reach in <answer> the inner system"):
# said at the end, where a circumstance goes
rule placedEnd =
  | b* p:preposition "qgap" r+ -> placedLast
rule placedLast =
  | b* r+ p answer+ several:unsaid? -> []
# elsewhere, the answer where the gap stands; several standing first, the subject: the verb after them agreeing with
# many ("penicillin, ampicillin and streptomycin kill bacteria")
rule placedAt =
  | b* "qgap" v r* -> placedHere
  | b* "qgap" -> placedHere
rule placedHere =
  | answer+ several:unsaid v:with-many r* -> []
  | answer+ several:unsaid v:unpresent r* -> []
  | b* answer+ several:unsaid? v? r* -> []

rule related =
  | w:wh c:copula a:np "and" b:np "related" t* -> <@ a ?? b @>
  | w:wh c:copula a:np "related" "to" b:np t* -> <@ a ?? b @>
  | w:wh a:auxiliary x:np "relate" "to" y:np t* -> <@ x ?? y @>
)SYN";

}  // namespace synaptic::english
