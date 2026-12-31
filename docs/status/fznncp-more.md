# fznncp-more: the long-game fixes on the newest pack (12-25)

mks6fz-more adee4b14 with all fixes of `fznncp-sky.md` (1 to 45), their clashes resolved, and what the newest pack itself turned up:

46. and 47. Tall walls whose lowest part goes, and a steam geyser lost on loading: `fznncp-storeys.md` (both also in main).
48. How deep a water is was measured anew on loading, after digging or filling had changed it, so its fish grew back at another pace than
    in the game that went on. The measured depths are saved now (section `waters` 2).
49. Of two places to meditate exactly as far off, a loaded game could pick the other one. The older one now.
50. Somebody walking home from past the map's edge took the nearest open edge cell, also one in a small gap that rock shuts off from
    the rest, and starved there (jungle 400 m, day 1). They come in now where the others can be reached. Somebody hungry or tired already
    shut in at the edge walks out over it and round (`OutlandSystem::leavePockets`).
51. Somebody starving with bruises (nothing bleeding) tended all of them first, twenty minutes and more of game time a go, and starved
    over it with a meal in the bag. Eats first now; a bleeding wound still comes before food.
52. Somebody bleeding who got hungry while idle or hauling went to eat before stopping its own bleeding (it did look after a bleeding
    friend first). It tends itself first now (`JobSystem::interruptForNeeds`).
53. The developer menu's glider jump put a new glider in the bag at every press; after two hundred the pawn crawled home and starved.
    One of the kind is enough now (`SimWings.cpp`).
54. A kill too small for the whole pack fed the mates in the order they are kept in, another one after loading (jungle 400 m, day 3).
    By id now (`AnimalSystem::feastStep`).
55. A herd frightened by a hit on one of it shared out its dice in that order too (`AnimalSystem::hurt`). By id now.
56. Who is an ally isn't saved, and a loaded game worked it out only at the end of its first step: friends who came in that step went for
    the colonists as raiders do (swamp 350 m, day 8). Worked out on loading and at each step's end now (`Sim::refreshAllies`).
57. Somebody sent past a side of the map that is all rock left by another side, but went from there in a straight line, back across the
    map, and stood before the rock until it starved (tundra 300 m, day 2). Over the edge first and round outside now; somebody starving
    or dead tired on the way out turns round (`OutlandSystem::walkOut`, `step`).

Checked besides: all events of the developer menu in random mixes, each followed by save, load and compare (27 mixes clean); 160
rounds of 25 random things and people removed at once, each followed by the same (clean after 46 and 47).
