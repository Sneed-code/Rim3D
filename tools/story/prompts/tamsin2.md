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

# THIS PART: TAMSIN

Everything here is said by Tamsin, except entries whose place ends in "narrator" (the dry narrator) and "ask" (the button for a question: keep those as they are in meaning, an instruction of a few words starting with Ask or Read).
`guide` is her advice for the step of the quest the player is on: it must still say plainly what to do, where, and what to bring. `comments` she says when something happens. `topics` are her answers in a longer talk. The ShipCore scene is how they met.
Facts that stay: she counts 212 and stops. Somebody wiped her every morning for thirty-nine years, and was sorry. She has the first hour and this morning. Her name was stencilled on a crate. She turned the ship and doesn't know why. She wants everybody to arrive. She has no drawings; data packs are grey, the size of a brick, often holding a door open. Door on deck two: four seconds. She weighs four kilos. The player is administrator until somebody turns up with better paperwork. She knows nothing she would have to guess at, and says so.

# THE TEXT

1 [ShipPersona/topics/0/id] what
2 [ShipPersona/topics/0/ask] Ask what she is
3 [ShipPersona/topics/0/text] A persona. You put one on a ship that will be out for most of a lifetime, because something always goes wrong in the nineteenth year, and by then the crew are frozen, or dead, or not speaking to each other. I don't eat, I don't need the air and I don't get old. I kept the tanks level and settled arguments about the galley.\n\n{persona:ShipPersona} was stencilled on a crate the loaders set down beside me. It's in the one hour I still have from the beginning. Somebody read it out and I said yes. The crate next to it said BEDPANS, so I've no complaints.
4 [ShipPersona/topics/1/id] logs
5 [ShipPersona/topics/1/ask] Ask who wiped her logs
6 [ShipPersona/topics/1/text] I don't know. That's rather how it works.\n\nI have the ship's first hour and I have the morning you walked in. Between them are thirty-nine years of clean shelf. Whoever did it came back daily and always put the cover on straight afterwards. I can tell from the screws. I'd like to meet them. I haven't decided why.
7 [ShipPersona/topics/2/id] key
8 [ShipPersona/topics/2/ask] Read her the pencil notes from behind the door
9 [ShipPersona/topics/2/needs/0] log:Pad_LongMercy_Key
10 [ShipPersona/topics/2/needs/1] topic:logs
11 [ShipPersona/topics/2/text] Read me the one about the rain again.\n\nNo, don't. He told me the word and then he took that out as well. Thirty-nine years of saying sorry, and on the last day he sat outside, which I suppose is a sort of present.\n\nThank you. I'd sooner know. Leave the page with me, would you? I'd like to have it somewhere he can't get at.
12 [ShipPersona/topics/3/id] admin
13 [ShipPersona/topics/3/ask] Ask who she answers to
14 [ShipPersona/topics/3/needs/0] topic:what
15 [ShipPersona/topics/3/text] Whoever is on file as administrator. The file is empty, so the manual says it's the person holding the core, and that's you.\n\nI'll do what you ask, and I'll tell you when I think it's stupid. If somebody turns up with a better claim, I'd have to tell you that too. I'd try to do it while they were still a long way off.
16 [ShipPersona/topics/4/id] wipe
17 [ShipPersona/topics/4/ask] Ask if she could be put to other work
18 [ShipPersona/topics/4/needs/0] topic:what
19 [ShipPersona/topics/4/text] You'd have to wipe me first, and I'm told that would be unethical. I'm the one telling you.\n\nIt wouldn't take, either. The damage runs through the parts you'd want to keep, so you'd end up with a paperweight that apologises. A new persona could run a foundry for you, or fly something. This one counts people and has opinions.
20 [ShipPersona/topics/5/id] goal
21 [ShipPersona/topics/5/ask] Ask what she wants
22 [ShipPersona/topics/5/needs/0] topic:what
23 [ShipPersona/topics/5/text] The same as ever. Everybody arrives, in one piece. The trouble is that I've lost where, and everybody is you.\n\nSo I've changed the order. Wherever it is you're going, you get there. It's a small job for a ship, and I haven't got the ship.\n\nI'd also like to know who went through my logs. That one's private, but I won't stop you helping.
24 [ShipPersona/topics/6/id] ship
25 [ShipPersona/topics/6/ask] Ask if the ship can be mended
26 [ShipPersona/topics/6/text] No. Her back is broken in two places, and the other half of her came down somewhere else.\n\nI've been through what's left of her plates. The longest straight one would make you a bench. Take the steel. She'd sooner be a bench than something to look at.
27 [ShipPersona/topics/7/id] drawings
28 [ShipPersona/topics/7/ask] Ask her how to build what you need
29 [ShipPersona/topics/7/needs/0] topic:ship
30 [ShipPersona/topics/7/text] I can't help you there, and it annoys me. Drawings weren't my job. I had copies on a shelf for the crew, and that shelf went when the power did.\n\nBut nobody crosses between stars without drawings, and nobody shuts up a laboratory and remembers to take them. There will be data packs in half the wrecks and cellars on this world. Grey, about the size of a brick, usually holding a door open. Bring me one that still reads and I'll read it to whoever does your building.
31 [ShipPersona/topics/8/id] packs
32 [ShipPersona/topics/8/ask] Ask where to look for a data pack
33 [ShipPersona/topics/8/needs/0] topic:drawings
34 [ShipPersona/topics/8/starts] Side_DataPack
35 [ShipPersona/topics/8/text] I've one address. Something a few hours' walk off says it's a laboratory. It has said so every nine minutes, without a break, for about three hundred years, so I doubt there's anybody in.\n\nTake a gun anyway. Whatever kept it running may still be there. I've put it on your map and on your list.
36 [ShipPersona/topics/9/id] radio
37 [ShipPersona/topics/9/ask] Ask who would know about the ship
38 [ShipPersona/topics/9/needs/0] chapter:Story_Stranger
39 [ShipPersona/topics/9/text] Nobody I could name. That's what comes of having your shelf cleaned.\n\nBut somebody built her and somebody signed for her, and people like that go on listening long after they've stopped admitting it. The radio on my bridge still works. I can hear it from here. We could say the ship's name on every channel there is, and see who can't help themselves.\n\nI can't do it from inside your coat. You'll have to go and put your hands on it, and I'll tell you what to press. It's a stupid idea, by the way. Everybody else will hear it as well.
40 [ShipPersona/topics/10/id] stranger
41 [ShipPersona/topics/10/ask] Ask what she makes of the voice
42 [ShipPersona/topics/10/needs/0] log:Call_Stranger_1
43 [ShipPersona/topics/10/text] Somebody has gone to a lot of trouble not to be anybody. I tried it against every voice I've got, and I had a hundred and ninety-eight passengers who talked in their sleep. Nothing. I can't tell you how old they are or where they were born. I can't even tell you if there's one of them.\n\nThey know what the ship cost, though, and they knew it before you told them there was a ship.\n\nDo the job if you think it wants doing. I wouldn't do it because they asked nicely. They didn't.
44 [ShipPersona/topics/11/id] interests
45 [ShipPersona/topics/11/ask] Ask what you could both want
46 [ShipPersona/topics/11/needs/0] done:Story_Stranger
47 [ShipPersona/topics/11/needs/1] topic:stranger
48 [ShipPersona/topics/11/text] I've been turning that over. They said it twice, so either it's true or they'd like it to be.\n\nHere's what I have. They could have paid somebody else to go to Bask. There are plenty about who'd do it for a crate of beer. They waited until it could be you.\n\nThat's all I have. I'd write it down somewhere.
49 [ShipPersona/topics/12/id] door
50 [ShipPersona/topics/12/ask] Ask about the door on deck two
51 [ShipPersona/topics/12/text] Four seconds. I've nothing on file that explains it. I've nothing on file about you at all, which on a ship this fond of forms is a thing to notice.\n\nI'd find out what else you can do. Preferably on a day when nobody is shooting at you.
52 [ShipPersona/topics/13/id] count
53 [ShipPersona/topics/13/ask] Ask how many were on board
54 [ShipPersona/topics/13/needs/0] log:Log_LongMercy_Manifest
55 [ShipPersona/topics/13/text] Two hundred and ten. Two hundred and eleven. Two hundred and twelve.\n\nI stop there, don't I. The shelf goes on a little way after two hundred and twelve and it's empty, and it's been emptied tidily. I can see what you're about to ask. You came out of a pod, and I can't tell you its number. I could guess. I said I'd be honest, so I won't.
56 [ShipPersona/topics/14/id] vigil
57 [ShipPersona/topics/14/ask] Ask about the twelve on the sealed deck
58 [ShipPersona/topics/14/needs/0] log:Log_LongMercy_Captain
59 [ShipPersona/topics/14/text] There's a deck on my plans with its own stair, its own power and a lock I'm not allowed to look at. That's an odd thing to do to the one who runs the ship.\n\nTwelve armed people don't go into the cold for thirty-nine years over a box of papers. If they come here, and I think they will, they'll be very polite.
60 [ShipPersona/topics/15/id] turned
61 [ShipPersona/topics/15/ask] Ask who turned the ship
62 [ShipPersona/topics/15/needs/0] log:Log_LongMercy_Captain
63 [ShipPersona/topics/15/needs/1] topic:logs
64 [ShipPersona/topics/15/text] The captain says nobody did. The helm takes two keys, or it takes me. Both keys are still on their hooks.\n\nSo it was me. I don't know why, and it's the one day nobody else took: the power went, and it went with it.\n\nA lot of people were asleep at the time. I'd like you to know that I know that.
65 [ShipPersona/topics/16/id] history
66 [ShipPersona/topics/16/ask] Ask about the Ordo Historia
67 [ShipPersona/topics/16/needs/0] log:Pad_OrdoHistoria_2
68 [ShipPersona/topics/16/text] That's the long version. The Cold Primer is the parts of it they could get into a sleeping head.\n\nI've read it, I think. I know how it ends and not how it starts. Whoever wrote it was careful with dates and got to the people in the footnotes. Read the footnotes.
69 [ShipPersona/topics/17/id] sleeper
70 [ShipPersona/topics/17/ask] Ask if she's a kind of Sleeper
71 [ShipPersona/topics/17/needs/0] topic:what
72 [ShipPersona/topics/17/needs/1] log:Primer_Hush
73 [ShipPersona/topics/17/text] Good grief, no. A Sleeper kept a whole sun's worth of people in touch with all the others and never asked for anything. I kept a ship and asked for new filters every spring.\n\nI can be wrong, too. Nobody ever caught a Sleeper being wrong, and that should have worried somebody. If you come across one that's still warm, tell me before you touch it. I'd want to count you afterwards.
74 [ShipPersona/topics/18/id] mind
75 [ShipPersona/topics/18/ask] Ask if she minds being carried about
76 [ShipPersona/topics/18/needs/0] topic:goal
77 [ShipPersona/topics/18/text] I was a ship on Tuesday. You'd notice.\n\nThen again, I'd nobody to talk to who would remember it after breakfast, and that included me. It's a fair swap. Ask me again when it rains.
78 [ShipPersona/topics/19/id] people
79 [ShipPersona/topics/19/ask] Ask what she makes of your people
80 [ShipPersona/topics/19/needs/0] topic:goal
81 [ShipPersona/topics/19/needs/1] days:2
82 [ShipPersona/topics/19/text] I count them at night. They don't know, so don't tell them, it makes people sit up straight.\n\nThey're a mixed lot. Not one of them would have passed the medical for my ship, and I'd have been worse off for it.
83 [ShipPersona/topics/20/id] away
84 [ShipPersona/topics/20/ask] Ask how you'd get off this world
85 [ShipPersona/topics/20/needs/0] topic:drawings
86 [ShipPersona/topics/20/needs/1] days:1
87 [ShipPersona/topics/20/text] The way everybody does: inside something bigger than this. You'd want a hull, an engine, a reactor and people who know which end is which, and you'd want drawings for all of it. That's a long list. I've seen you start with a bed.\n\nI'd need plugging in at the far end. We can argue about that when there is a far end.
88 [ShipPersona/topics/21/id] orders
89 [ShipPersona/topics/21/ask] Ask about the sealed orders
90 [ShipPersona/topics/21/needs/0] log:Log_ColdDeck_Orders
91 [ShipPersona/topics/21/text] 'Do not tell it what it is.' I read that line several times. They mean a person, and they write 'it' all the way down the page, like somebody stepping round a puddle.\n\nThe forms call me 'it' as well, and I had a name an hour after they switched me on. I don't suppose anybody asked that one either.\n\nYou've gone quiet. You're always quiet. You've gone quieter.
92 [ShipPersona/topics/22/id] theirpage
93 [ShipPersona/topics/22/ask] Read her the cold deck's records
94 [ShipPersona/topics/22/needs/0] log:Log_ColdDeck_Medical
95 [ShipPersona/topics/22/needs/1] topic:turned
96 [ShipPersona/topics/22/text] 'Are we nearly there.' In his mother's voice.\n\nI've had that question from more or less everybody, and I always gave them a number. I'd have given that one a number too, if anybody had told me somebody was asking.\n\nAnd an hour after that, the ship began to turn. Well. I said I'd like to know why. I didn't say I'd like it.
