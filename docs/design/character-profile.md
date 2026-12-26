# The main character's profile

sneed, 2026-12-22: "when you look at your main character it opens up like cyberpunk profile full screen and pauses game as
it manages everything from wear inventory etc." The idea of the layout is from there; the look is our own Canopy (sneed
picked it over a neon, a paper-file and a white version the same day), so it matches every other window.

Code: `CharacterProfileSubsystem.{h,cpp}` (the pages), `CharacterProfileCanvas.h` (drawing
helpers), `CharacterProfileWorkshop.cpp` (the Workshop page), `CharacterProfilePortrait.cpp` (the live picture). Smoke: `profile`
(`SmokeTestProfile.cpp`). Icon of the tab: `assets/ui/icons/tab_character.png`, put together from our own painted helmet and
flak jacket icons.

## Opening it

- The **Character** tab on the bottom bar, right of Blueprint.
- **P** (`ERim3DAction::CharacterProfile`, rebindable; not in the gun range, where P calls a drone), or **I** as the main
  character. Colonists keep the small inventory box.
- The Gear and Health tabs of the main character's own box in the overseer view.
- Console: `Profile.Open [gear|workshop|health|skills|talents|persona]`, `Profile.Close`, `Profile.UI 0|1`.

Opening pauses the game, frees the mouse and blocks the walking keys. Closing (P, Esc, the button) gives back the speed it
had. Things done on the screen happen at once: a command is sent and the sim takes one step while paused.

## Pages

Everything is laid out on a 1920 x 1080 page scaled to the screen (`FCpCanvas`) and centred on wider ones.

- **Gear**: worn pieces by body part, the character itself (drag to turn), health, food, blood and protection, the three
  weapons, the bag (six across, five rows, more scrolls) and what lies within 2 m. Drag between them, or click. A weapon put in hand from the bag leaves one of another slot carried (a rifle goes on the
  back when the pistol comes up); one of the same slot still drops what it replaces (`ApparelSystem::wearFromBag`).
- **Workshop**: repair and upgrades for your gear and the colony's ([workshop-screen.md](workshop-screen.md)).
- **Health**: the body zone by zone, wounds, capacities, which medicine is allowed, self-tending.
- **Skills**: the twelve skills out of 20. The main character starts with 0 in all of them.
- **Talents**: one panel for each of the four trees, side by side (`talents.md`). A tree that grows wider than two branches or
  deeper than four steps scrolls inside its own panel; talents stand where their `column` and `row` say. A story talent says "You don't remember this yet". The wide card at
  the bottom of each panel is the tree's move, with its key and how often it can be used.
- **Tamsin** (or whoever the persona is; the tab isn't there before it is found): what it says to do next, everything it has said, and
  what it can be asked ([persona.md](persona.md)), `CharacterProfilePersona.cpp`.

## Room for later

- Other resources (mana and so on): the gauges under Condition on the Gear page are a list, one line each.
- More talents or trees: only data (`data/defs/Talents`, `TalentRules.trees`).

## Drawing details

- `ColonyHud::CoverScreen()` keeps the page in front of every other ImGui box and drops what others draw on top.
- Clicks are queued while the page is drawn (`Clicked`) and sent after, because a step rewrites the snapshot being read.
- The picture is a second pawn actor in a small studio far from the map, with the same clothes and looks, like the mugshots.
