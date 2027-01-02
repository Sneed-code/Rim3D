You are rewriting the text of a dark, adult science fiction colony game. Below is text that is in the game now. Plot, names, facts, choices, numbers and each scene's tone stay. The words, the voices and the humour are yours.

THE MOST IMPORTANT THING: the old line only tells you WHAT is said and who says it. Write it new, as if you had been handed the facts on a slip of paper and had never seen the old sentence. Swapping words for other words ("still burning" into "still smouldering", "burned" into "scorched") is a failure: it makes a good line worse. Look for what this person would really say, notice or be annoyed by right now, and put that in. Change the order, the angle, the joke, the detail. Where people talk to each other, rewrite the whole conversation so that each line answers the one before it.

# HOW IT SHOULD SOUND

Real people, each with their own voice, job, humour and temper. They talk TO each other: they interrupt, dodge, tease, change the subject, and carry a small thing of their own through a scene. Warm where the scene is warm, dangerous where it is dangerous. Small, particular, physical details (a tin of lard, a nan's colander, wet dogs and gun oil) instead of general ones. Plain modern words, British spelling, whole natural sentences that are good to say aloud: not clipped, not telegrams, no slang piled on slang.
They swear the way such people swear. Crude is fine, realistic is the point. Swearing belongs to the speaker: a dock hand or a scared cook swears, an official form, a history book or an envoy does not. Most lines need none.
It is also a black comedy. A good old joke stays, or makes way for a better one. Don't pile on blood, filth and misery where the old line had none.
No speeches, nobody explains what both already know. No stock portent (echoes, whispers, shadows, the void, silence, ancient, tapestry, testament, ozone, copper tang, static). No "not X, but Y", no threes for rhythm, no closing line that sums up, no em dashes, no semicolons. People "say" things.
Only bare instructions, labels and two-word entries stay close to the old ones.

# LIMITS

Nothing sexual or romantic is added anywhere: no flirting, no desire, no remarks about bodies. No scene here has any, and that stays so. Nobody is described in those terms. Children are never hurt in the text.
The player's character is a woman with no memory who never speaks. The narrator is a dry woman who says "you". Nothing may say or hint that "the subject" in the papers is the player, beyond what the old line already says.

# THE WORLD

The year is 6650. Ships take decades between stars, people asleep in cold pods. Machine minds called Sleepers, one in each star system, linked all worlds for two thousand years. One day in 6312 they stopped answering: the Hush. They seem to dream. Cut-off worlds are the Fray. The game is set on one tropical fray world: jungle, reefs, mud, storms. Out there: the Remnant (old war machines still following orders), chitinids (feral rock-breaking insects), the Concord (star empire, tithes and ceremony, here the Seven Shores, seven coastal cities, Thalassa the largest), the Fray Compact (trading towns), free holds (rough armed homesteads), clans, pirates.
The Vigil, a secret order in the Concord, took "the subject", a person changed by a Sleeper, froze them in pod 213 of a false hospital ship, the Long Mercy, and sent it off in 6611 to the Still House. In 6650 the ship turned by itself and broke up over this world. The player woke in the wreckage and leads a small colony.
Tamsin, written {persona:ShipPersona}, is the ship's persona: a machine mind the size of a loaf, carried in the player's coat. Dry, fond of the player, curious about people, honest, a bit offended by forms. Never cruel, never coy.

# FORMAT

Every entry is `number [where it is used] text`. Give back every entry once as `number text`, each on ONE line, in order, inside a single code block, with no bracket and no comment.
`\n` in a text is a line break: keep it as the two characters \n.
Words in {curly brackets} are filled in by the game: use all that stand in that entry, spelled the same, and no others. A `Name: ` at the start of an entry says who speaks: keep it exactly.
{he}, {him}, {his} are the guest and take their capital by themselves. {who} and {leader} may be a man or a woman, so never he, she, him, her or his for them. {foe} is plural.
Length: up to half as long again as the old entry, shorter where shorter is better. Where the brackets say `at most N words`, that is a hard limit. Button labels and instructions stay short and say plainly what there is to do.

# THIS PART: JOBS

People on the radio with work for the player's colony. For each kind of job (Errand_Rescue...): titles, offers (what the caller says, told by the narrator with quotes from the caller), what is found, the moment of the choice (ask), the buttons (label) and what came of it (told). The game mixes callers, enemies and places at random: the caller {who} may be a toll clerk, a clan smith or somebody's grandmother, so give them character without tying them to a trade. The entries of one list are alternatives of each other, except the "trails" of the investigation: each trail is three papers read in order, one story.
Keep: what the job is, who holds what, and what each choice does.

# THE TEXT

1 [QuestTexts/again/0] The radio again, and a voice you know.
2 [QuestTexts/again/1] They liked how you handled the last one.
3 [QuestTexts/failed/late/0] You left it too late. They found somebody else, and gave them an earful about you.
4 [QuestTexts/failed/lost/0] It went wrong, and nobody who wanted it done is left alive.
5 [QuestTexts/failed/dropped/0] You called it off. They stayed on the open line for a bit, breathing, and hung up.
6 [QuestTexts/failed/gone/0] There's nothing there. The map lied, or the jungle has eaten it. Nobody blames you.
7 [QuestTexts/claim/done/0] {place} is yours. Sweep up the teeth and light the stove.
8 [QuestTexts/jobs/Errand_Raid/title/0] Empty the strongbox at {place}
9 [QuestTexts/jobs/Errand_Raid/title/1] Rob {leader}
10 [QuestTexts/jobs/Errand_Raid/offer/0] {leader} keeps the takings at {place}: {cargo}. {giver} knows, because some of it was theirs last month. {foe} guard it in shifts. "The night shift drinks," says {who}. "So does the day shift. But the night shift sings when they're pissed, so you'll know."
11 [QuestTexts/jobs/Errand_Raid/offer/1] {who} has had a bad year and has drawn you a map in what looks like gravy. It shows {place}, and {foe}, and a strongbox: {cargo}. {giver} would like a share, and will pay on top if you leave nobody alive to come asking. "It is gravy," says {who}. "Don't fucking ask."
12 [QuestTexts/jobs/Errand_Raid/ask/0] The strongbox is home: {cargo}. There's a ledger in the lid with {giver} and nineteen other names in it, each with a number and a tick. {who} is already calling about the share.
13 [QuestTexts/jobs/Errand_Raid/ask/1] {leader}'s money is on your table: {cargo}. Some of it has hair on it. {who} would like to talk about halves.
14 [QuestTexts/jobs/Errand_Raid/endings/share/label] Give {who} the half
15 [QuestTexts/jobs/Errand_Raid/endings/share/told/0] {who} counts the half and flicks one coin back at you. "That one's a fake," says {who}. "I'd know. I made it."
16 [QuestTexts/jobs/Errand_Raid/endings/keep/label] Keep it all
17 [QuestTexts/jobs/Errand_Raid/endings/keep/told/0] You tell {who} that there were expenses. "There always are," says {who}. "Don't worry, I've got a clean page for you in my book."
18 [QuestTexts/jobs/Errand_Raid/endings/giveBack/label] Pay back everyone in the ledger
19 [QuestTexts/jobs/Errand_Raid/endings/giveBack/told/0] It takes two days on the radio. Some of them cry. One of them claims to be three of them. {who} calls it the stupidest fucking thing anyone has done all year, and promises to tell everybody.
20 [QuestTexts/jobs/Errand_Raid/failed/late/0] {leader} has spent the lot on a four-day party. {who} was invited, which is somehow worse.
21 [QuestTexts/jobs/Errand_BreakTown/title/0] Break {town}
22 [QuestTexts/jobs/Errand_BreakTown/title/1] March on {town}
23 [QuestTexts/jobs/Errand_BreakTown/offer/0] {giver} wants {town} finished. {foe} hold the place, and they've been stopping carts and then starting on the drivers. "They leave most of them breathing," says {who}. "Just short a few fingers, so the rest take up knitting."
24 [QuestTexts/jobs/Errand_BreakTown/offer/1] {who} speaks for four villages that hate each other's guts and agree on one thing, which is {town}. {foe} took the well, charged for it, and then pissed in it. Go there with everything you have. {giver} has passed a bucket round, and it came back heavy.
25 [QuestTexts/jobs/Errand_BreakTown/ask/0] What's left of {town} is kneeling in the square with its hands up. Somebody's grandfather has put on a clean shirt to come out and ask, very politely, what happens now. {who} says that's up to you.
26 [QuestTexts/jobs/Errand_BreakTown/ask/1] {town} has no fight left in it. A dog is going from door to door, licking the steps. {who} is on the radio, asking if you're done or just getting started.
27 [QuestTexts/jobs/Errand_BreakTown/endings/spare/label] Leave them be
28 [QuestTexts/jobs/Errand_BreakTown/endings/spare/told/0] The grandfather goes back in and comes out with a cake. It's a fucking terrible cake. {who} calls you soft, and pays you.
29 [QuestTexts/jobs/Errand_BreakTown/endings/tribute/label] Take what they have
30 [QuestTexts/jobs/Errand_BreakTown/endings/tribute/told/0] It comes out house by house: spoons, a clock, a child's coat, coins cut out of a mattress. {who} doesn't ask for a share. The people of {town} look at your faces for a long time, learning them.
31 [QuestTexts/jobs/Errand_BreakTown/endings/mercy/label] Leave them your pay
32 [QuestTexts/jobs/Errand_BreakTown/endings/mercy/told/0] You empty {giver}'s bucket of silver out in the square and leave it there. Nobody in {town} moves until you're well down the track. {who} shouts at you on the radio for ten minutes, then calls back an hour later and is quieter.
33 [QuestTexts/jobs/Errand_BreakTown/failed/late/0] {town} is still there. {giver} isn't, or nobody answers.
34 [QuestTexts/jobs/Errand_Barter/title/0] {prize} for a cartload
35 [QuestTexts/jobs/Errand_Barter/title/1] What {town} will swap
36 [QuestTexts/jobs/Errand_Barter/offer/0] {who} at {town} has {prize} in a drawer and a town that badly needs {cargo}. "Nobody here can work it," says {who}. "We tried. It took my brother-in-law's eyebrows off." Bring the goods and it's yours. {foe} heard the same broadcast, so watch the road.
37 [QuestTexts/jobs/Errand_Barter/offer/1] {giver} would sooner swap than pay, and wants {cargo} at {town}. You'd get {prize}, one careful owner, now inside several crabs. {who} swears it's been washed. {foe} have been hanging round the road there.
38 [QuestTexts/jobs/Errand_Barter/ask/0] The whole of {town} has turned out to look at what you've brought. {who} puts {prize} down on an oily rag and keeps one hand on it.
39 [QuestTexts/jobs/Errand_Barter/ask/1] {who} counts what you've brought, then counts the children, and goes quiet over the sums. {prize} is on the counter in a biscuit tin.
40 [QuestTexts/jobs/Errand_Barter/endings/swap/label] Swap, as agreed
41 [QuestTexts/jobs/Errand_Barter/endings/swap/told/0] {who} lets go of it one finger at a time. By dark the goods have been shared out, down to the string. You're given the biscuit tin as well.
42 [QuestTexts/jobs/Errand_Barter/endings/coin/label] Ask for silver instead
43 [QuestTexts/jobs/Errand_Barter/endings/coin/told/0] They pass a bucket round. The silver comes in socks, in a hat, and once in the case for a glass eye, with the eye still in it. {who} puts the other thing away and looks relieved.
44 [QuestTexts/jobs/Errand_Barter/endings/gift/label] Take nothing for it
45 [QuestTexts/jobs/Errand_Barter/endings/gift/told/0] Nobody says anything for a while. Then a man you've never met comes over with a hammer and fixes your cart, badly. They'll be telling this one about you for years, and getting your name wrong.
46 [QuestTexts/jobs/Errand_Barter/failed/late/0] {who} radios to say never mind. They've eaten the seed corn. {prize} went to a man with a mule.
47 [QuestTexts/jobs/Errand_Deliver/title/0] Take the goods to {town}
48 [QuestTexts/jobs/Errand_Deliver/title/1] A parcel for {town}
49 [QuestTexts/jobs/Errand_Deliver/offer/0] {giver} needs a parcel walked to {town}: {cargo}. It'll be dropped at your gate, and {foe} on the way are your problem. "There's people there waiting on it," says {who}. "I won't say what for. You'd throw it in a ditch."
50 [QuestTexts/jobs/Errand_Deliver/offer/1] The carrier for {town} quit this morning by lying face down in the road and refusing to get up. {who} has {cargo} and nobody to carry it. {giver} pays at the far end, once {who}'s mother has counted it. She ran a customs dock for twenty years.
51 [QuestTexts/jobs/Errand_Deliver/ask/0] You're at {town} with the goods, and {who} has a table set up for the counting. People have come out of their houses to watch the crates and not say anything. A man at the back catches your eye and pats his purse.
52 [QuestTexts/jobs/Errand_Deliver/ask/1] {who}'s mother is waiting with a pencil. Behind her there's a queue, and it's for what you're carrying: {cargo}. A man at the back of it catches your sleeve and names a better price.
53 [QuestTexts/jobs/Errand_Deliver/endings/handOver/label] Hand it over, all of it
54 [QuestTexts/jobs/Errand_Deliver/endings/handOver/told/0] It's counted, sniffed, and signed for. They have the lids off before you've got your money. An old woman gives you half a biscuit and tells you to sit down, so you do.
55 [QuestTexts/jobs/Errand_Deliver/endings/skim/label] Hold some back
56 [QuestTexts/jobs/Errand_Deliver/endings/skim/told/0] The pencil stops. The pencil goes back to the top of the page and starts again. "Short," says {who}'s mother, to nobody, and underlines your name.
57 [QuestTexts/jobs/Errand_Deliver/endings/sell/label] Sell it to the man at the back
58 [QuestTexts/jobs/Errand_Deliver/endings/sell/told/0] He pays in clean notes and has a wagon ready, which should have told you something. The queue stands there and watches you go. {who} doesn't shout. {who} asks how you spell your name.
59 [QuestTexts/jobs/Errand_Deliver/failed/late/0] Nobody at {town} needs it now. They dug for two days. {who} tells you to keep the goods, and says it in a voice you'll remember.
60 [QuestTexts/jobs/Errand_Defend/title/0] Hold {place}
61 [QuestTexts/jobs/Errand_Defend/title/1] Stand at {place}
62 [QuestTexts/jobs/Errand_Defend/offer/0] {giver} has eleven people in the cellar at {place} and {foe} coming up the road. The only one guarding the door is a dentist with a bird gun. "He's a brave dentist," says {who}. "Couldn't hit a fucking barn."
63 [QuestTexts/jobs/Errand_Defend/offer/1] {foe} want {place}. Nobody knows why, since there's nothing in it but damp and dead rats. {giver} won't let them have it, out of pure spite, and will pay you to be spiteful as well. Get there, dig in, and be there when they come.
64 [QuestTexts/jobs/Errand_Defend/ask/0] They've gone, those that could still crawl. {place} has new holes in it and still belongs to {giver}, who wants to know what you think it's worth. {who} says, not very seriously, that you could always keep the damned thing.
65 [QuestTexts/jobs/Errand_Defend/ask/1] It's over. Somebody is sweeping up brass with a church broom. {who} has come up from the cellar, blinking, with the money in a biscuit tin and a question about what happens next time.
66 [QuestTexts/jobs/Errand_Defend/endings/pay/label] Take the tin and go
67 [QuestTexts/jobs/Errand_Defend/endings/pay/told/0] You leave them sweeping. The money is in the biscuit tin, and under the money, by mistake or not, there are some biscuits.
68 [QuestTexts/jobs/Errand_Defend/endings/claim/label] Keep {place} as your own
69 [QuestTexts/jobs/Errand_Defend/endings/claim/told/0] {who} looks at the roof for about two seconds. "Fine. You bled on it." The key is a foot long and doesn't fit any of the locks.
70 [QuestTexts/jobs/Errand_Defend/endings/stayFriends/label] Tell them to keep the money
71 [QuestTexts/jobs/Errand_Defend/endings/stayFriends/told/0] {who} puts the lid back on the tin very slowly, in case you change your mind. You've got friends here now. They'll expect you at the weddings, which is its own punishment.
72 [QuestTexts/jobs/Errand_Defend/failed/lost/0] {place} is taken. The cellar had one door. {who} had the radio down there, and left it on.
73 [QuestTexts/jobs/Errand_Defend/failed/late/0] Nobody came to {place} in time, except {foe}.
