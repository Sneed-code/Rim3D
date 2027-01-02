# Goblins

sneed, 2 January 2027: goblins like Baldur's Gate 3's, **adults only, no children**, made by rules, in neither game for now. So nothing of the game names them: shapes and
sheets lie in `assets/races_waiting/goblin/`, rules in `tools/races/goblin/`. Faces are our own, built on real scanned people; no character was copied.

## What they are
- The same body mesh, bones and points as everybody (docs/design/races.md), so clips, clothes, hair and expressions are shared.
- About 1.3 m (men) and 1.1 m (women), six heads tall, wiry, long arms, short legs, big hands and feet, ears straight out to the sides.
- Four men's faces (Hook, Squash, Bulb, Wedge), four women's (Hook, Broad, Crone, Wedge), each on a different mix of the 24 ways scanned faces differ.
- Skin: green most, then yellow, ashen green, rust (`hide.KINDS`). Creases, grain, low warts, veins on the arms; no dirt, scars or paint. Women wear the same relief.
- Eyes yellow, amber, ember red or pale green (`extras.IRISES`); small sharp lower teeth over the lip, dark pointed nails.

## Rules that hold on every run of goblin.py
- **Grown up** (`GROWN`): low skull, long nose, small eye for the face, wide mouth, at least 5.4 heads tall. A face outside these stops the run's "all well".
- Eyes look straight (under 1 mm), lids hide the ball at the full blink and a tenth past it. Each face has its own `blink<n>` on top of everybody's blink.
- Heads and ears move nothing below the neck. The body keeps its form at chest and groin (size and form against the plain body are printed); nothing is removed or smoothed.
- Pictures show dressed people only: `scene.py` measures that chest and hips lie behind cloth from four sides, and stops if not.

## Make them again
```
python3 tools/races/goblin/goblin.py <work>/mh      shapes and checks, 7 s
python3 tools/races/goblin/hide.py <work>/mh        the two sheets, about 1.5 min
python3 tools/races/goblin/scene.py <work> px=560   pictures of all eight, 3 min (only=[0,1] for some)
```

## Switching them on later
1. Move the shapes to `assets/mh_races/` as the orcs' are, and add them **at the end** of `creator.json` (names must not begin with `Face_` or `Shape`, or the body smoothing skips them).
2. `RaceKinds`: number **8** (elf 9, dwarf 10, skaven 11); `ECreatorKind::Goblin` right after Buteos.
3. `RaceArt.h` row: `HEIGHT`, `BUILD`, colours from `hide.COLOURS`; `RaceHasHide` true (own relief). `RaceFaces.json`: faces, skins and irises with their shares.
4. Parts: `extras.teeth` and `extras.nails` into `tools/races/parts.py` (`make`), with the goblin's own skin.
5. Eyes and plain skin are the shared pieces on purpose: the accepted human eyes and skin come along by themselves.
6. Lineage, factions, towns, spawning, names (`naming.md`) and smokes are not begun. One body run on the PC.

## Not checked
Never seen in Unreal. Clothes were looked at in still pictures only (collars stand off a little when the arms hang). Jaw opening wide with the lower teeth, hair with the big ears in motion, and
helmets over the ears are not looked at.
