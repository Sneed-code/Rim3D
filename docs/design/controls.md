# Controls

sneed, 2026-11-17. Every key the player uses when playing as a pawn can be changed, and the keys are saved with the
settings. Defaults below; **Settings > Controls (change keys)** shows them all, click one and press the new key (Esc
cancels; "Reset all keys to default" puts them back). Code reads keys only through `Rim3DKeys` in
`game/Source/Rim3D/KeyBindings.h` (saved in `GameUserSettings.ini`, section `[Rim3D.Keys]`); a new player key is a new
`ERim3DAction` with a row in `KeyBindings.cpp`, never a fixed `EKeys` value.

## Playing as a pawn (defaults)

| Key | Does |
| --- | --- |
| W A S D | walk, relative to the camera |
| ` (the key left of 1) | **walk / run, on / off** (sneed 2026-11-29, [gait.md](gait.md)): walking is 40% of the old pace with the walk animation, running 140%. Was hold Left Alt to walk slowly. The Unreal console moved to Insert |
| Left Ctrl | **take cover** at the nearest wall, sandbags or other cover in reach, or leave it; in cover right mouse leans out round the side to aim, holding a way out of it for 2 s, a roll or Left Ctrl again leaves ([take-cover.md](take-cover.md)) |
| Left Shift | **sprint on / off**: 210% of the old pace with the sprint animation, draining 10 stamina a second, and no stamina back for a third of the sprint's time after it ([gait.md](gait.md)). It stays on until pressed again or the stamina runs out, also when you take over another colonist |
| Space | **dive** (the dodge roll; sneed 2026-11-29, was the mouse wheel click). **Held in mid-air**: open a glider from the bag, held again: fold it; under it W A D steer, S brakes, sprint held dives ([gliders.md](gliders.md)) |
| T | **jump** (sneed 2026-11-29, was Space) |
| Mouse wheel click | the melee **thrust** (sneed 2026-11-29, its own thread) |
| F (hold) | **interact**: pick up, mine, chop, harvest, build, sleep in a bed, and take a weapon lying in reach into your hands. Work reaches two cells; held on, it goes on to the next of the same kind in reach ([handson.md](handson.md)) |
| X | beside a downed enemy, with any melee weapon or bare hands: execute (again: stop). Anywhere else: put down what you hold |
| E | take the nearest weapon (within 8 m) |
| Q | switch weapon |
| R | reload |
| C / Z | crouch / prone, on and off. **C while sprinting slides** (stops at whatever is in the way, [parkour.md](parkour.md) "More moves") |
| G | throw a grenade: in third person while locked on, at the target at once; otherwise hold G to see the arc and the blast ring, let go to throw where the crosshair is (sneed 2026-11-19) |
| R | the next kind of grenade on the belt (frag, molotov...) |
| left mouse | shoot or swing |
| right mouse (hold) | aim a gun, or block with a melee weapon or shield |
| Tab | focus the next enemy (lock-on focus, its own task) |
| V | lock on / let go (lock-on focus; Tab shuffles targets; was T until 2026-11-29, when T became the jump). Unreal's F-key debug views are cleared in DefaultInput.ini |
| N | sleep here at night |
| I | inventory (as your main character: your profile) |
| Enter | your own character's full-screen profile (was P until 2027-01-01, when P became the party) |
| P | **party** ([party.md](party.md)): the people selected (any way you like), or the one you look at while walking, join your party, or leave it when they are all in it. With nobody selected or looked at: the party window (groups, wait, send home) |
| Shift+P | at home: the party comes to you and stays near, or goes back to its own work |
| B | the build screen: the overseer's bar over this view with Build open, the mouse places plans; B or Esc back ([handson.md](handson.md)) |
| F4 | fly anywhere through everything, and back to your colonist (sneed 2026-12-23, [fly-mode.md](fly-mode.md)) |
| O | overseer view and back (in the overseer view it takes control of the selected colonist). Was Tab, which is now focus |
| B (overseer) | open or close the Build tab (sneed 2026-12-07) |
| Y (overseer) | plans as see-through blue ghosts (at the start) or plain white outlines (sneed 2026-12-07) |
| T (overseer) | Build copy: another of the selected building in hand, same material (sneed 2026-12-07) |
| Esc (overseer) | puts down a tool, then closes an open bar window (Build, Work...), then deselects, then opens the game menu |
| R (over a downed friend) | **rescue**: lift a downed friend you stand over and carry them (sneed 2026-12-07, was U; reload and next grenade wait while you're over one) |
| U | overseer view: **resource outlines** on / off (off at the start): blue for ore showing on a rock face and geysers, red for useful loose things outside your stockpiles (components, steel...), yellow for guns, clothes and crafted things, seen through jungle and walls (sneed 2026-12-07) |
| \ | overseer view: show or hide roofs, ceilings and upper floors (off at the start: cut away as before; their shade and shelter stay either way). Shown, the roof over the room a selected colonist is in stays off so you can see in (sneed 2026-12-06) |
| Middle mouse drag / Q E / Ctrl+W S | overseer view: turn and tilt the camera (sneed 2026-12-07: the drag reads Slate's own cursor and buttons, as the player controller missed them under the panels); tilt goes from 8 to 89 degrees, low enough to look out at the horizon and the sky; Home resets. The camera may pan 10 km out past the map's edge |
| Y | take over the colonist you look at |
| H | patch a bleeding wound (body health) |
| Caps Lock | **first person** on or off, with any weapon ([first-person.md](first-person.md)) |
| Insert | **powers and machines** window: resonance, items to use, the colony's machines ([resonance.md](resonance.md), [binders.md](binders.md)) |
| ; | the quest list on the right side, show or hide (both views): main quest first, then side quests |
| 1 to 9, 0, -, =, [ and ] | **the action bar**, below. While nothing learned sits on them, 1 to 3 set the game speed (F3 and the numpad always do) |
| Left Alt | use the chosen resonance power at the crosshair |
| , | next resonance power |
| J | free hand mode on / off (H was taken by patching); while on, the mouse moves the hand, left mouse grips (takes hold of loose things with physics), right mouse looks, the wheel sets the reach (`free-hand.md`) |

The page also has the **Lock-on focus** on / off setting for the focus task (`Rim3DKeys::IsLockOnFocusEnabled`).

**Resources are picked up by walking past them**: no key. Every 10 game seconds (a third of a real second) any
resource stack within 1.5 m of your colonist goes into your bag, as much as fits under the carry limit
([inventory.md](inventory.md) "Picking up resources"). Things in a stockpile, stone chunks and food are left alone.

## The action bar

sneed, 2026-12-26: what is used with a key sits on a bar whose keys start at 1 2 3 4 5 and can be changed in the settings.

Thirty-six slots, each with a key of its own. **Settings > Controls**, "Action bar", changes a slot's key and what sits in it.

| Slot | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 | 25 | 26 | 27 | 28 | 29 | 30 | 31 | 32 | 33 | 34 | 35 | 36 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Key | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 0 | - | = | [ | ] | / | ' | Backspace | Delete | End | Num 4 | Num 5 | Num 6 | Num 7 | Num 8 | Num 9 | Num 1 | Num 2 | Num 3 | Num 0 | Num . | Num / | Num * | Num - | Num + | Pause | Scroll Lock |
| Holds | Overclock | Adrenal Surge | Force Wave | Field Barrier | steady hand | blink | cone of cold | fireball | thunderbolt | telekinesis | knell | frostbolt | starless maw | night vision | twister | chain lightning | flight | singularity | psychic scream | time stop | shockwave | blastwave | dragon's breath | entangling roots | meteor | dash | heroic leap | whirlwind | steel wind strike | dimensional door | blizzard | shadowbolt | frost nova | flurry of blows | guard | crushing wave |

- **One key, one job on foot.** A slot never shares a key with another slot or with anything else you do while walking about: give it a
  key that is taken and the two swap. (Keys for riding, free hand mode and the overseer's outlines may be the same: they are read at other times.)
- **What is on the bar wins.** While something you can use sits on a key, no fixed key of the game (speed, pause) acts on it.
- A def names its first slot with `bar` (`Talents`, `Abilities`); `check_defs.py` wants one, and each its own. A new one that finds its slot
  taken goes into the first free one, and what the player placed is never moved. Past thirty-six: raise `kBarSlots` and add actions.
- Code: `ColonySim/ActionBar.h` (who sits where), `Rim3DBar` in `ActionBar.h` (keys, saving, the page). To read a thing's key:
  `Rim3DBar::ActionOf(TEXT("ability:Fireball"))`. The places are saved with the keys, not with a game.

**Period** calls your own mount, or sends it away; held, it lets you choose; the Mounts tab has them all ([mount-calls.md](mount-calls.md)).
Paused, it steps the game as before.

## AI pawns and sprinting

AI pawns go at RimWorld's normal pace at work, run in a fight and **sprint only in a fight, fleeing or an emergency**, at
GaitRules' 140% and 210% since 2026-11-29 ([gait.md](gait.md); before, FighterRules `sprintSpeedFactor`, 4/3). Fighters sprint when they flee or fall back from enemies they
know of, head for a shelter, or charge into melee from 3 to 30 m (`FighterSystem::sprinting`, [focus.md](focus.md));
they also sprint carrying a downed friend to cover, and colonists sprint to rescue a downed colonist or beat out a fire
(`Sim::pawnSprinting`). Visitors and traders never hurry; animals keep their own speeds. The player's
colonist follows the sprint toggle above instead.
