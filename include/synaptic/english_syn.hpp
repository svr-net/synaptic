// synaptic -- English, as a program of the language: what reads a text's sentences into facts and a question into the
// read it asks. It is synaptic source, run on a memory of its own (qecga/grammar.hpp: capsules, caps and rotors): its facts teach the
// closed classes of English words -- each word "be" its class, so a class is a cap of that memory and a word is of it
// where its concept, turned by "be", lies in that cap (code.hpp's `x:class` capture, qecga/grammar.hpp) -- and its rules,
// as in ANTLR, read the words: `x:word` is a word the program teaches no class of, `x:R` a match of rule R. The actions quote what
// is read (<@ ... @>): the facts written into the store's memory, or the read a question asks of it. Nothing of a text
// is kept but what the actions quote.
#pragma once

namespace synaptic::english {

inline constexpr const char* kEnglish = R"SYN(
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
# nouns whose final "s" is their own, not a plural's: each names itself as it is spelled
species be invariant; series be invariant; means be invariant; news be invariant; lens be invariant; gas be invariant
bus be invariant; plus be invariant; atlas be invariant; bias be invariant; chaos be invariant; canvas be invariant
alias be invariant; biceps be invariant; triceps be invariant; forceps be invariant; diabetes be invariant
rabies be invariant; measles be invariant; herpes be invariant; feces be invariant; molasses be invariant
headquarters be invariant; scissors be invariant; pants be invariant; clothes be invariant; mumps be invariant
# a comma, as the reader keeps it ("_c"): it parts a list ("tree rings, ice cores, and varves") and an aside
_c be comma

that be conjunction; and be conjunction; or be conjunction; but be conjunction; nor be conjunction; so be conjunction
yet be conjunction; because be conjunction; although be conjunction; though be conjunction; while be conjunction
if be conjunction; unless be conjunction; whether be conjunction; then be conjunction

it be pronoun; they be pronoun; them be pronoun; he be pronoun; she be pronoun; him be pronoun; we be pronoun
us be pronoun; you be pronoun; i be pronoun; me be pronoun; itself be pronoun; themselves be pronoun

# "when" and "where" ask where a verb's fact opens (its "in"): a class of their own, read by their own alternatives
when be whereabout; where be whereabout
# "means" says what a word is (its own alternative reads it): a class of its own, never a verb of a clause
means be meaning
which be wh; who be wh; whom be wh; whose be wh; what be wh; why be wh; how be wh

also be adverb; often be adverb; usually be adverb; always be adverb; sometimes be adverb; generally be adverb
just be adverb; even be adverb; however be adverb; therefore be adverb; thus be adverb; still be adverb
already be adverb; far be adverb; quite be adverb; rather be adverb; too be adverb; mostly be adverb; mainly be adverb
typically be adverb; commonly be adverb; called be adverb; known be adverb; else be adverb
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

rule verbal =
  | v:verb y:particle -> v
  | v:base y:particle -> v
  | v:verb -> v
  | v:base -> v

# ---- a noun phrase: its determiners, its modifiers, its head -- a concept turned by its modifiers; a form of a verb
# after a determiner modifies what follows it ("most living things"), its concept the head the rest names
rule np =
  | d:determiner+ m:verbal ms:word* h:word -> concept h ms
  | d:determiner* ms:word* h:word -> concept h ms
  | d:determiner* ms:word* h:number -> concept h ms
  | p:possessive ms:word* h:word -> concept h ms

# a list of concepts ("tree rings, ice cores, and varves"): each one said what the list is said
rule nplist =
  | a:np "_c" b:np "_c" c:np "_c" d:np "_c" "and" e:np -> [a; b; c; d; e]
  | a:np "_c" b:np "_c" c:np "_c" d:np "and" e:np -> [a; b; c; d; e]
  | a:np "_c" b:np "_c" c:np "_c" "and" d:np -> [a; b; c; d]
  | a:np "_c" b:np "_c" c:np "and" d:np -> [a; b; c; d]
  | a:np "_c" b:np "_c" "and" c:np -> [a; b; c]
  | a:np "_c" b:np "_c" "or" c:np -> [a; b; c]
  | a:np "_c" b:np "and" c:np -> [a; b; c]
  | a:np "_c" b:np "or" c:np -> [a; b; c]
  | a:np "and" b:np -> [a; b]

# ---- a sentence: its subject, and what it says of it -- a copula's identity, a verb's object, what its prepositions
# open; a sentence's clauses read one after another (more), and what no clause reads is let go
rule pp =
  | p:preposition m:verbal o:np -> fun s v -> <@ s v@p o @>
  | p:preposition os:nplist -> fun s v -> map (fun o -> <@ s v@p o @>) os
  | p:preposition o:np -> fun s v -> <@ s v@p o @>
# after a preposition a form of a verb modifies what follows it ("of moving particles").
# a purpose clause ("green plants use sunlight to make sugar from carbon dioxide"): what the subject does to its object,
# and what it does so -- the second verb's object, and its roles. A relative clause ("enzymes are catalysts that speed
# up reactions", "the heart pumps blood that carries oxygen"): what it says, of what it is said of -- of the subject,
# where the subject is that. Two verbs of one subject ("it enters the brain stem and influences activity in
# the cerebellum"): each its object, the second its roles. A copula's roles ("aluminum is the most abundant metal in
# the earth's crust"): where the subject is, what it is of. A list of objects ("include the penis, testes, and
# epididymis"): each an object of the verb.
rule vp =
  # "have" as a verb of its own (birds have feathers): what its subject has; as an auxiliary it stands before a verb
  | a:auxiliary* x:adverb* v:verbal os:nplist ps:pp* -> fun s -> [map (fun o -> <@ s v o @>) os; map (fun f -> f s v) ps]
  | a:auxiliary* x:adverb* v:word os:nplist ps:pp* -> fun s -> [map (fun o -> <@ s v o @>) os; map (fun f -> f s v) ps]
  | c:copula a:adverb* os:nplist ps:pp* -> fun s -> [map (fun o -> <@ s be o @>) os; map (fun f -> f s be) ps]
  | "have" x:adverb* o:np ps:pp* -> fun s -> [<@ s have o @>; map (fun f -> f s have) ps; map (fun f -> f o have) ps]
  | "has" x:adverb* o:np ps:pp* -> fun s -> [<@ s have o @>; map (fun f -> f s have) ps; map (fun f -> f o have) ps]
  | "had" x:adverb* o:np ps:pp* -> fun s -> [<@ s have o @>; map (fun f -> f s have) ps; map (fun f -> f o have) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "to" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | a:auxiliary* x:adverb* v:word o:np "to" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula n:denial a:adverb* o:np -> fun s -> [<@ s be! o @>]
  | c:copula a:adverb* o:np "that" w:verbal o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "which" w:verbal o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "that" w:verbal ps:pp+ -> fun s -> [<@ s be o @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "which" w:verbal ps:pp+ -> fun s -> [<@ s be o @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "that" w:word y:particle? o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "which" w:word y:particle? o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s w o2 @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "that" w:word y:particle? ps:pp+ -> fun s -> [<@ s be o @>; map (fun f -> f s w) ps]
  | c:copula a:adverb* o:np "which" w:word y:particle? ps:pp+ -> fun s -> [<@ s be o @>; map (fun f -> f s w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "that" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ o w o2 @>; map (fun f -> f o w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "which" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ o w o2 @>; map (fun f -> f o w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "and" w:verbal o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ s w o2 @>; map (fun f -> f s w) ps; map (fun f -> f o2 w) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "and" w:word o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ s w o2 @>; map (fun f -> f s w) ps; map (fun f -> f o2 w) ps]
  | c:copula a:adverb* v:verbal ps:pp+ -> fun s -> [map (fun f -> f s v) ps]
  | a:auxiliary* n:denial x:adverb* v:verbal o:np ps:pp* -> fun s -> [<@ s v! o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | a:auxiliary* x:adverb* v:verbal o:np "and" o2:np ps:pp* -> fun s -> [<@ s v o @>; <@ s v o2 @>; map (fun f -> f s v) ps]
  | a:auxiliary* x:adverb* v:verbal o:np ps:pp* -> fun s -> [<@ s v o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | a:auxiliary* x:adverb* v:verbal ps:pp+ -> fun s -> [map (fun f -> f s v) ps]
  | c:copula a:adverb* v:word ps:pp+ -> fun s -> [map (fun f -> f s v) ps]
  | c:copula a:adverb* o:np v:verbal r:word? ps:pp+ -> fun s -> [<@ s be o @>; map (fun f -> f o v) ps]
  | c:copula a:adverb* o:np "and" o2:np ps:pp* -> fun s -> [<@ s be o @>; <@ s be o2 @>]
  | c:copula a:adverb* o:np ps:pp* -> fun s -> [<@ s be o @>; map (fun f -> f s be) ps; map (fun f -> f o be) ps]
  | a:auxiliary* n:denial x:adverb* v:word o:np ps:pp* -> fun s -> [<@ s v! o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | a:auxiliary* x:adverb* v:word o:np ps:pp* -> fun s -> [<@ s v o @>; map (fun f -> f s v) ps; map (fun f -> f o v) ps]
  | a:auxiliary* x:adverb* v:word ps:pp+ -> fun s -> [map (fun f -> f s v) ps]
  | v:meaning o:np -> fun s -> [<@ s v o @>]
# an aside after the subject ("gametogenesis, the production of sperm and eggs, involves meiosis"): what the subject
# is, then what the clause says of it; a list of subjects, each what the clause says; what a subject is of ("the
# products of photosynthesis are needed for cellular respiration"), said of it too
rule clause =
  | s:np "_c" a:np ap:pp* "_c" v:vp -> [<@ s be a @>; map (fun f -> f s be) ap; map (fun f -> f a be) ap; v s]
  | ss:nplist sp:pp* v:vp -> map (fun s -> v s) ss
  | s:np "and" s2:np sp:pp* v:vp -> [v s; v s2]
  | s:np sp:pp+ v:vp -> [v s; map (fun f -> f s be) sp]
  | s:np v:vp -> v s
# the clauses of a sentence, each after the words before it that none reads
rule more =
  | j* c:clause -> c
rule sentence =
  | j* c:clause ms:more* t* -> [c; ms]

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
  | ss:nplist c:copula x:np p:preposition w:wh -> [map (fun s -> <@ s be@p ? @>) ss; <@ x be@p ? @>]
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
  | s:np c:copula k:np? w:wh -> [<@ s be ? @>]
  | s:np j* c:copula a:adverb* w:wh -> [<@ s be ? @>]
# a question, after any words before it that none reads ("Upon death of an organism, during composition, what ..."),
# and before any after it -- read once, here, for every form of question
rule question =
  | j* q:qcore t* -> q
# ---- saying a fact (run forwards: each capture said with the fact's own words, each word as written)
rule say =
  | s:np v:verb o:np -> s
  | s:np v:word o:np -> s
rule sayAt =
  | s:np v:verb p:preposition o:np -> s
  | s:np v:word p:preposition o:np -> s
rule sayNot =
  | s:np "does" "not" v:base o:np -> s
  | s:np "does" "not" v:word o:np -> s
rule sayBe =
  | s:np "is" o:np -> s
rule sayNotBe =
  | s:np "is" "not" o:np -> s

rule related =
  | w:wh c:copula a:np "and" b:np "related" t* -> <@ a ?? b @>
  | w:wh c:copula a:np "related" "to" b:np t* -> <@ a ?? b @>
  | w:wh a:auxiliary x:np "relate" "to" y:np t* -> <@ x ?? y @>
)SYN";

}  // namespace synaptic::english
