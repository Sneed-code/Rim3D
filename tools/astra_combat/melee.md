# Area A: every melee attack animation, every weapon

## Goal

Review **every melee attack clip and every moveset** the game plays (fists, knife, one-hand blunt and sharp, two-hand
sharp and blunt, the zeushammer sledge slam, spear/pike thrust and impale, pila throw, dual wield even though it is off
by default, shield-and-sword, running lunges, jump attacks, the Thrust, guard counters, executions, downed-target low
blows) and make every one **fluid and natural, with no resets, no pops, no foot sliding, and good-looking motion**.
sneed: "some are OK, some are not": find which, by measuring, and fix the bad ones. A good clip has a readable wind-up,
a fast committed blow whose weight goes through the hips and feet, a follow-through, and a recovery that flows into the
next blow of its string or back to the stance; feet plant and push, never skate; the weapon's edge leads the swing.

## You own

- Melee attack entries in `data/defs/MotionClips/MotionClips.json` (everything that is an attack: Club, OneHand,
  TwoHand, SS_, Hammer_, Heavy_, Lunge_, Dual_, Spear_, Knife_, Unarmed_, Pila_, ComboA/B, LowCut ...). Not the
  Flinch/Stagger/Knockdown/GetUp entries (area C owns those).
- `data/defs/Rules/SoulsRules.json` `movesets` and the attack `kinds` timing fields (speed, chain/cancel/string shares,
  string blend steps, advance). Keep sneed's stamina and poise numbers.
- `tools/makehuman/melee_clips.py` (hand-keyed clips) and any new clip-making script, plus their art steps.
- Sim melee timing/motion: `Souls.h/.cpp`, `Melee.h` and the melee parts of `Combat.cpp` / `Fighters.cpp` (how a blow
  advances the attacker, warps to the target, cancels and chains), with tests.
- Unreal: only the attack-clip playback path (how an attack montage is picked, started, chained, held and ended) in
  `PawnActor.cpp` / `PawnAnimInstance.cpp`, plus `MeleePose.h`, `SmokeTestDuel*.cpp`, `SmokeTestMelee.cpp`.

## Do

1. Inventory: list every attack clip reachable from every moveset and weapon kind (follow SoulsRules movesets, the
   lunge classes, `soulsSetFor`, the AI's choices). For each: source take, window, hit time, root path, stance it is
   entered from and left to, and what plays before/after it in its string.
2. Measure each in Blender on the shared rig: (a) planted-foot slide (world speed of a foot while it is low and should
   be planted, cm per second), (b) sim root vs the clip's own hips travel (the drawn feet slide by the difference),
   (c) pose jump at every boundary (start vs entering pose, end vs next pose; cm per bone for hands, feet, hips, head),
   (d) whether the window cuts the take mid-motion (a clip that ends mid-swing snaps when it stops), (e) hit time vs
   the frame the weapon is fastest / meets the target line, (f) arm and weapon vs own body clearance, (g) how it looks
   (contact sheet).
3. Fix the bad ones, best tool first: a better window of the same take; a better take from the library (543 Mixamo
   clips: Great Sword, Sword and Shield, Melee Axe, Fighting, Melee categories, plus KatanaCuts, KendoStrikes,
   SwordSwings, StaffCombo, SpearGuard, HeavySwing, BoxVsSword, FencingAttacks, PunchCombo, Kick ... folders); an
   in-place or root-corrected version (`inplace_clip.py` pattern) where the take steps too far. The hand-keyed clips
   now in the game (Mixamo/Melee/A_*: the blunt lunges, Heavy_Dual, Heavy_TwoHand, Dual_Combo1-3, HammerSledgeSlam,
   from `melee_clips.py`) were judged failures by sneed: replace each with the best real mocap take (or a touched-up
   mocap take), keeping what it was for (e.g. the zeushammer's strong attack slams the hammer head into the ground in
   front, stepping forward; strong attacks pull back 0.3-0.4 s then swipe fast with the edge leading). Re-measure
   root and hit time for anything you change.
4. Strings and chaining: each blow of a light string must flow into the next (end pose of n ~ start pose of n+1, or a
   blend long enough to hide the difference without a pop), heavies and lunges must recover into the stance or the
   next blow without a snap, and an attack cut early (cancel, hit, stagger, dodge) must not yank the body back. Check
   the sim side: the advance step and warp-to-target must follow the clip's own travel (no slide), and the recovery
   window must let the next action start without waiting for a frozen pose.
5. Add checks the PC smoke run can prove (duel recorder `-DuelLunges`/`-DuelClips` modes, PopGuard, a foot-slide meter
   if there is none: planted foot world motion while the clip's foot is planted), and doctest tests for sim changes.

## Read also

`docs/design/souls-combat.md`, `melee.md`, `melee-draw.md`, `body-motion.md`, `lock-on.md`, `fights.md`;
`tools/makehuman/melee_clips.py`, `inplace_clip.py`, `mixamo_prep.py`, `mixamo_extra.py`.
