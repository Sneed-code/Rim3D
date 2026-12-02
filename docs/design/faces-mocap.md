# Live faces from facial motion capture

sneed (2026-11-26): "add all the motion capture facial expressions i want realism". Cosmetic, Unreal side only
(`PawnFaceMocap.*`, `ASimPawnActor::UpdateLiveFace`).

## The capture

The BEAT dataset (Liu et al. 2022, "BEAT: A Large-Scale Semantic and Emotional Multi-Modal Dataset for Conversational
Gestures Synthesis"; CC BY-NC 4.0: free, credit, non-commercial, so fine for this private game): actors telling stories
in eight emotions (neutral, happiness, anger, sadness, contempt, surprise, fear, disgust), their faces recorded with an
iPhone's face tracking as Apple ARKit's blendshape curves at 60 fps. We took two women and two men, four takes of each
emotion (about two hours; the raw files stay on sneed's PC in `Rimworld3D\facemocap\beat`, not in Git).
`tools/face_mocap.py` turns them into `assets/face_mocap/clips.json`: resampled to 30 fps, lightly smoothed, at most
40 s from a take and 150 s of each emotion, taken round-robin from the four people, cut into 6 to 14 s clips at quiet
moments (eyes open, mouth nearly shut), each curve a byte a frame. BEAT has 51 curves (no tongue) and no head motion.

## The face shapes

sneed (2026-12-01): "can you rig up the faces so we have meta-human level of emotions? the facial emotions we have are
bad". The capture is ARKit's 52 curves, and MetaHuman faces are driven the same way, so each creator base now carries
ARKit's own 52 shapes, one morph per curve: `Face_AK_<curve>` (`docs/design/makehuman.md` "Facial expressions"; MakeHuman's
CC0 `faceunits01` pack, made on the MakeHuman base mesh for this standard, built by the `creator-bodies` art step like
every other creator morph, so the eyes, lashes, brows, teeth and tongue follow). One-time and universal: every pawn is one
of the two bases, so every face, old saves included, gets them on the next update.

Every face is worked out as ARKit curves and then laid on the body (`FPawnFaceMocapLibrary::CurvesToMorphs`): on a body
with the shapes, each curve drives its own shape one to one (the capture's curves first times `captureGain` 1.4, then
every curve times `gainAll` 1.5 and its own `gain`, up to `maxWeight` 1.6: at 1 the faces read too weak in the PC's first
close-ups; blinks and eye turns stay near 1, the smile a little under), so eye glances,
jaw sideways, lip rolls, presses, dimples, sneers, cheek squints and the tongue all show as the actor made them; on a body
built before, through the old `map` onto MakeHuman's units (below). The made faces are curves too (`PawnExpressions.h`):
pain (FACS 4+6+7+9+10+43), angry (4+5+7+23+24), dead, asleep, and an ARKit version of each of the creator's expressions
(smile, smile with teeth, grin, frown, sad, angry, surprised, afraid, disgusted, in pain, pout, sip, asleep), shown by the
expression viewer and the Debug creator on a body with the shapes. The skin's wrinkle maps follow the curves
(`FPawnFaceMocapLibrary::Wrinkles`: forehead from the brows up, furrow from the brows down, smile lines from the corners,
cheeks and upper lip, nose from a sneer).

## On the face (bodies built before the face shapes)

`assets/face_mocap/arkit_map.json` says how much of each MakeHuman morph each ARKit curve drives: MakeHuman's 34
expression units (`Face_<Unit>`), left and right halves of the mouth units (`Face_<Unit>L/R`: `creator.json` one-sided
morphs, `mh_common.add_morphs` keeps a unit's change on one side of the middle line with a 1.5 cm blend, so a lopsided
smile or sneer comes through) and `Face_CheekPuff`. Eye look, jaw sideways and tongue drive nothing yet (the eyes have no
bones of their own). Tuning a mapping needs no build: the file is read when the game starts.

Each pawn within `Pawns.LiveFaceMetres` (15 m) of the camera plays clips of the emotion the sim gives it, a new take of
the same emotion when one ends (from a random point the first time, so two people never move together), eased (80 ms,
0.35 s just after a change). The emotion, strongest first:
- dead: slack, lids half down, jaw a little open (no capture);
- asleep or knocked out: eyes shut;
- a mental break, a fist fight or melee (the angry fight face): anger;
- awake while downed, the pain face, or much pain: fear (talking while downed: moaning and begging);
- talking (an interaction showing): happiness when its mood is high, sadness when low, contempt for an insult (a failed
  talk), else neutral, mouth in full;
- mood under 25 or a break risk band of 2+: sadness; over 75: happiness (softer); else neutral.

While not talking, a face doesn't play the capture as it is. sneed (2026-12-02): "the actor ones - they basically talk
and distort the face. find better ones that only convey the emotions". BEAT's actors talk all through every take, and
their emotions barely show apart from the talking (a speaker's neutral takes smile as much as their happy ones), so
filtering the talk out leaves almost nothing. A quiet face is a living face instead
(`FPawnFaceMocapLibrary::EmotionFrame`): the emotion's made expression (`PawnEmotionExpression`: happiness the smile,
anger angry, sadness sad, fear afraid, surprise surprised, disgust disgusted, contempt a one-sided smirk, neutral a calm
face), breathing 10% either way over 4.3 s, with the take's own blinks and glances and half its brows' movement about
their resting height. No lips move. Talking still plays the actor's whole face.

The fight faces (`PawnExpressions.h`) go on top, the
capture under them turned down as they come in. The skin's wrinkle maps follow the live face. `Pawns.LiveFace 0`
turns it off. Faces further away stay still (cheap).

The Debug creator drives its own faces (expressions, blink, talk) unless its Face tab's "Facial capture" emotion is set.

The creator's Looks tab plays any made expression or living face ("Happiness (living)": a new take's blinks and glances each time round) on a loop (`FPawnFacePreview`, `new-game.md`).

## Next

- Emotion-only capture (no talking) to replace the made expressions under the living faces: Express4D (Aloni et al.
  2025; 1,205 ARKit takes of 18 people reacting, no speech, 60 fps) is free but behind a sign-up form.
- Lip sync from speech audio when pawns get voices (BEAT has the takes' audio; NVIDIA Audio2Face makes ARKit curves from
  any audio).
- Head nods from the capture's timing (the eye look curves move the eyes through the face shapes now).
- More takes and people from BEAT (30 speakers) if the variety shows repeats.
