// synaptic -- English, as a program of the language: what reads a text's sentences into facts and a question into the
// read it asks. It is synaptic source, run on a memory of its own (english.hpp's Grammar): its facts teach the
// closed classes of English words -- each word "be" its class, so a class is a cap of that memory and a word is of it
// where its concept, turned by "be", lies in that cap (code.hpp's `x:class` capture, Interpreter::is) -- and its rules,
// as in ANTLR, read the words: `x:word` is a word the program teaches no class of, `x:R` a match of rule R. The actions quote what
// is read (<@ ... @>): the facts written into the store's memory, or the read a question asks of it. Nothing of a text
// is kept but what the actions quote.
#pragma once

namespace synaptic::english {

inline constexpr const char* kEnglish = R"SYN(
# ---- the closed classes: each word its one class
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

that be conjunction; and be conjunction; or be conjunction; but be conjunction; nor be conjunction; so be conjunction
yet be conjunction; because be conjunction; although be conjunction; though be conjunction; while be conjunction
if be conjunction; unless be conjunction; whether be conjunction; then be conjunction

it be pronoun; they be pronoun; them be pronoun; he be pronoun; she be pronoun; him be pronoun; we be pronoun
us be pronoun; you be pronoun; i be pronoun; me be pronoun; itself be pronoun; themselves be pronoun

when be wh; where be wh; which be wh; who be wh; whom be wh; whose be wh; what be wh; why be wh; how be wh

also be adverb; often be adverb; usually be adverb; always be adverb; sometimes be adverb; generally be adverb
just be adverb; even be adverb; however be adverb; therefore be adverb; thus be adverb; still be adverb
already be adverb; far be adverb; quite be adverb; rather be adverb; too be adverb; mostly be adverb; mainly be adverb
typically be adverb; commonly be adverb; called be adverb; known be adverb; else be adverb

# ---- verbs: the common ones, each of its forms a verb too and a form of it ("kills form kill"): what is read is
# written in the form it is a form of
accept be verb; add be verb; affect be verb; allow be verb; appear be verb; apply be verb; arise be verb; ask be verb
attach be verb; attract be verb; begin be verb; believe be verb; belong be verb; bind be verb; break be verb
bring be verb; build be verb; burn be verb; buy be verb; call be verb; carry be verb; catch be verb; cause be verb
change be verb; choose be verb; classify be verb; collect be verb; combine be verb; come be verb; compare be verb
compete be verb; connect be verb; consist be verb; consume be verb; contain be verb; continue be verb
contract be verb; control be verb; convert be verb; cool be verb; cover be verb; create be verb; cross be verb
damage be verb; decide be verb; decrease be verb; defend be verb; define be verb; depend be verb; deposit be verb
describe be verb; destroy be verb; detect be verb; determine be verb; develop be verb; die be verb; differ be verb
digest be verb; discover be verb; dissolve be verb; distribute be verb; divide be verb; draw be verb; drink be verb
drive be verb; eat be verb; emit be verb; enable be verb; end be verb; enter be verb; escape be verb; evolve be verb
exist be verb; expand be verb; explain be verb; express be verb; extend be verb; fall be verb; feed be verb
feel be verb; fight be verb; fill be verb; find be verb; flow be verb; fly be verb; follow be verb; form be verb
get be verb; give be verb; go be verb; grow be verb; happen be verb; hate be verb; hear be verb; help be verb
hold be verb; hunt be verb; identify be verb; include be verb; increase be verb; indicate be verb; influence be verb
inherit be verb; inhibit be verb; involve be verb; join be verb; keep be verb; kill be verb; know be verb
lack be verb; last be verb; lead be verb; learn be verb; leave be verb; lie be verb; live be verb; look be verb
lose be verb; love be verb; maintain be verb; make be verb; measure be verb; meet be verb; melt be verb
migrate be verb; mix be verb; move be verb; need be verb; note be verb; observe be verb; obtain be verb; occur be verb
offer be verb; open be verb; pass be verb; pay be verb; perform be verb; pick be verb; prefer be verb; predict be verb
prepare be verb; prevent be verb; produce be verb; protect be verb; provide be verb; pull be verb; push be verb
raise be verb; reach be verb; react be verb; read be verb; receive be verb; reduce be verb; reflect be verb
regulate be verb; release be verb; rely be verb; remove be verb; repeat be verb; replace be verb; reproduce be verb
require be verb; respond be verb; run be verb; save be verb; say be verb; see be verb; seem be verb; sell be verb
send be verb; separate be verb; serve be verb; share be verb; shine be verb; show be verb; shrink be verb; sit be verb
sleep be verb; slow be verb; solve be verb; speak be verb; spend be verb; stand be verb; start be verb; stay be verb
stimulate be verb; stop be verb; store be verb; suggest be verb; supply be verb; support be verb; surround be verb
survive be verb; take be verb; talk be verb; teach be verb; tell be verb; tend be verb; think be verb; throw be verb
transfer be verb; transform be verb; transmit be verb; transport be verb; travel be verb; treat be verb; try be verb
turn be verb; understand be verb; undergo be verb; use be verb; vary be verb; wait be verb; walk be verb; want be verb
warm be verb; wash be verb; watch be verb; wear be verb; win be verb; work be verb; write be verb; yield be verb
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
met be verb; met form meet; paid be verb; paid form pay; ran be verb; ran form run; rose be verb; rose form rise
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
risen be verb; risen form rise; spoken be verb; spoken form speak; begun be verb; begun form begin; drawn be verb
drawn form draw; thrown be verb; thrown form throw; worn be verb; worn form wear; undergone be verb
undergone form undergo; arose be verb; arose form arise; arisen be verb; arisen form arise; bound be verb
bound form bind; lay be verb; lay form lie; lain be verb; lain form lie; spun be verb; spun form spin; dealt be verb
dealt form deal; sought be verb; sought form seek; withdrew be verb; withdrew form withdraw; overcame be verb
overcame form overcome; shrank be verb; shrank form shrink; sank be verb; sank form sink; sang be verb; sang form sing
rang be verb; rang form ring; bit be verb; bit form bite; bitten be verb; bitten form bite; hidden be verb
hidden form hide; stolen be verb; stolen form steal; frozen be verb; frozen form freeze; forgotten be verb
forgotten form forget; woken be verb; woken form wake; swum be verb; swum form swim; drunk be verb; drunk form drink

# ---- a noun phrase: its determiners, its modifiers, its head -- a concept turned by its modifiers
rule np =
  | d:determiner* ms:word* h:word -> concept h ms
  | p:possessive ms:word* h:word -> concept h ms

# ---- a sentence: its subject, and what it says of it -- a copula's identity, a verb's object, what its prepositions
# open; the words after what it says are let go
rule pp =
  | p:preposition o:np -> fun s v -> <@ s v@p o @>
rule vp =
  | c:copula n:denial a:adverb* o:np t* -> fun s -> [<@ s be! o @>]
  | c:copula a:adverb* v:verb ps:pp+ t* -> fun s -> map (fun f -> f s v) ps
  | a:auxiliary* n:denial x:adverb* v:verb o:np ps:pp* t* -> fun s -> [<@ s v! o @>; map (fun f -> f s v) ps]
  | a:auxiliary* x:adverb* v:verb o:np ps:pp* t* -> fun s -> [<@ s v o @>; map (fun f -> f s v) ps]
  | a:auxiliary* x:adverb* v:verb ps:pp+ t* -> fun s -> map (fun f -> f s v) ps
  | c:copula a:adverb* v:word ps:pp+ t* -> fun s -> map (fun f -> f s v) ps
  | c:copula a:adverb* o:np ps:pp* t* -> fun s -> [<@ s be o @>]
  | a:auxiliary* n:denial x:adverb* v:word o:np ps:pp* t* -> fun s -> [<@ s v! o @>; map (fun f -> f s v) ps]
  | a:auxiliary* x:adverb* v:word o:np ps:pp* t* -> fun s -> [<@ s v o @>; map (fun f -> f s v) ps]
  | a:auxiliary* x:adverb* v:word ps:pp+ t* -> fun s -> map (fun f -> f s v) ps
rule clause =
  | s:np sp:pp* v:vp -> v s
rule sentence =
  | c:clause -> c
  | p:preposition o:np c:clause -> c
  | x:conjunction c:clause -> c
  | x:adverb c:clause -> c

# ---- a question: the read its gap asks
rule qpp =
  | p:preposition o:np -> fun v -> <@ ? v@p o @>
rule question =
  | "where" c:copula s:np v:verb t* -> <@ s v@in ? @>
  | "where" a:auxiliary s:np v:verb t* -> <@ s v@in ? @>
  | w:wh a:auxiliary s:np x:adverb* v:verb p:preposition t* -> <@ s v@p ? @>
  | w:wh a:auxiliary s:np x:adverb* v:verb t* -> <@ s v ? @>
  | w:wh k:np kp:pp* v:verb o:np t* -> <@ ? v o @>
  | w:wh k:np kp:pp* v:verb ps:qpp+ t* -> map (fun f -> f v) ps
  | w:wh v:verb o:np t* -> <@ ? v o @>
  | w:wh v:verb ps:qpp+ t* -> map (fun f -> f v) ps
  | w:wh c:copula s:np v:verb t* -> <@ ? v s @>
  | a:auxiliary s:np v:verb o:np t* -> <@ s v o ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:verb o:np p:preposition k:np? w:wh t* -> <@ s v@p ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:verb p:preposition k:np? w:wh t* -> <@ s v@p ? @>
  | s:np sp:pp* c:copula x:adverb* v:verb p:preposition k:np? w:wh t* -> <@ s v@p ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:verb k:np? w:wh t* -> <@ s v ? @>
  | "where" c:copula s:np v:word t* -> <@ s v@in ? @>
  | "where" a:auxiliary s:np v:word t* -> <@ s v@in ? @>
  | w:wh a:auxiliary s:np x:adverb* v:word p:preposition t* -> <@ s v@p ? @>
  | w:wh a:auxiliary s:np x:adverb* v:word t* -> <@ s v ? @>
  | w:wh k:np kp:pp* v:word o:np t* -> <@ ? v o @>
  | w:wh k:np kp:pp* v:word ps:qpp+ t* -> map (fun f -> f v) ps
  | w:wh k:np kp:pp* c:copula a:adverb* v:word ps:qpp+ t* -> map (fun f -> f v) ps
  | w:wh c:copula a:adverb* v:word ps:qpp+ t* -> map (fun f -> f v) ps
  | w:wh c:copula a:adverb* x:np t* -> [<@ x be ? @>; <@ ? be x @>]
  | w:wh v:word o:np t* -> <@ ? v o @>
  | w:wh v:word ps:qpp+ t* -> map (fun f -> f v) ps
  | w:wh k:np c:copula a:adverb* x:np t* -> [<@ x be ? @>; <@ ? be x @>]
  | a:auxiliary s:np v:word o:np t* -> <@ s v o ? @>
  | c:copula s:np o:np t* -> <@ s be o ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:word o:np p:preposition k:np? w:wh t* -> <@ s v@p ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:word p:preposition k:np? w:wh t* -> <@ s v@p ? @>
  | s:np sp:pp* c:copula x:adverb* v:word p:preposition k:np? w:wh t* -> <@ s v@p ? @>
  | s:np sp:pp* a:auxiliary* x:adverb* v:word k:np? w:wh t* -> <@ s v ? @>
  | s:np sp:pp* c:copula x:adverb* v:word w:wh t* -> <@ s v ? @>
  | s:np c:copula k:np? w:wh t* -> [<@ s be ? @>]
rule related =
  | w:wh c:copula a:np "and" b:np "related" t* -> <@ a ?? b @>
  | w:wh c:copula a:np "related" "to" b:np t* -> <@ a ?? b @>
  | w:wh a:auxiliary x:np "relate" "to" y:np t* -> <@ x ?? y @>
)SYN";

}  // namespace synaptic::english
