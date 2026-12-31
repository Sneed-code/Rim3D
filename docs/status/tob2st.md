# Fluid combat motion by Astra (2026-12-14)

Fluid combat motion by Codex Astra 6.3 high (sneed, 2026-12-14; data, sim, Blender, Unreal; tools
`tools/astra_combat`, `souls-combat.md`, `weapon-hold.md`, `shooter-feel.md`, `body-motion.md`, `smoke-tests.md`): three
Astra jobs reviewed every melee attack, every weapon hold and every gun's spray, and every hit reaction. **Melee**: 49 of
67 attack windows revised; all eight hand-keyed attacks replaced by 18 cuts of real mocap (art step `melee-clips`
remade them); light strings meet on the same frame, extra ground travel is walked by the legs, no glide. **Holds**: hands
stay on their grips (worst miss 19.6 -> 1.5 cm), no weapon through the body, smooth raise/lower and draw paths;
automatic fire settles after the first kicks (LMG 25 m spread 4.6 -> 0.8 m), minigun level; the pump shotgun stays a
single RimWorld blast. **Hits**: light hits are an upper-body flinch that never stops a swing; poise breaks take one real
stagger step (no second shove); pushes, shoves and work approaches are walked, not slid. New smoke checks: foot slide
meters in duel/hurt/fights/motion/melee/handson, attacker never frozen by a reaction, gun range `spray`. Built on #632
(settle layer, jab) and #612 (arms clear of the body). PC compile and smokes pending.
Arms never through the body (sneed, 2026-12-10; sim, Unreal, art step `melee-clips`; `weapon-hold.md` "Arms clear of the
body"): **the zeushammer's strong attack no longer hides the left arm inside the head** (it was 13 cm in, now 0), and
the same rule now holds for everyone in every animation: arms are kept out of their own chest, neck, head, hips, thighs,
breasts and a worn jump pack. Our hand-made attack clips are cleaned when they are made (the hammer heavy, the two-handed
heavy and both two-handed lunges had arms in the body); every other clip is corrected live, touching only arms that
actually clip, with the hand left where the clip put it. New recorded smoke `duel -DuelClips`.

No animation resets, a settle layer for every body (sneed, 2026-12-10: "fix the animation reset issue once and for all as
a universal rule"; sim, Unreal; `body-motion.md` "Settling"): **every change of animation now eases on from the pose the
body is really in**, moving as it was moving, instead of jumping: a clip ending with nothing after it settles into the
stance over 0.45 s, a clip starting takes the body over in 0.2 s, and any jump of a joint or of the body's place, whatever
caused it, is caught and smoothed (the hips travel over instead of popping). **Lying, sitting or knocked over**: a body
coming out of a ragdoll eases out of the pose it lay in, and gets up with the get-up for the side it really lies on (back,
front, left, right); a downed pawn that comes round now lies a moment and gets up with a get-up clip instead of standing
at once. The `motion` smoke now films eleven kinds of clip ending and a knock-out and wake and fails on any pop; `jump`
fails on a pop after the landing. Waiting for its PC test (the baseline runs on main first). Next: hits on the drawn limbs.

**Smoke checks Astra added (reaction/slide meters on other bodies, melee swing_follow/swing_flow, gun range fixed-grip
tour) report as "ASTRA CHECK (advisory)" / "REACTION CHECK (advisory)" notes for now** (2026-12-19, so the first PC
run doesn't stall the line on untuned limits); the controlled colonist's PopGuard still fails. Turn them back into
failures once a PC run shows their numbers.
