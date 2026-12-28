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

## MetaHuman face shapes (sneed 2026-12-04, proof)

"can't you like copy it or make it very similar ... id have it as a toggle option to avoid losing what we have". A third
tick box on the character screen, **METAHUMAN FACE SHAPES** (look value `mhShapes`, off by default), beside MetaHuman eyes
and MetaHuman expressions; any mix of the three works.

- **What**: each ARKit shape as MetaHuman's own face rig makes it, copied onto our MakeHuman head: `Face_MH_<curve>` on both
  creator bases (51 of the 52; MetaHuman's ARKit mapping has no `mouthClose`, which keeps the faceunits shape). The head
  mesh is still ours, so it always fits the skull, hair, gore, clothes and races; only how it moves changes.
- **The mouth** (`tools/makehuman/mh_mouth.py`, 2026-12-25; run it after either generator below, on the shapes and the rig):
  a fifth of our lower teeth had taken the MetaHuman's upper teeth's move, and the lining behind the lower lip came out
  through the skin in a wide smile (a red patch, on the normal head too). Tooth rows now move as hard pieces and the
  lining follows the skin in front of it. In the body build `carry_teeth` also undoes MakeHuman's own teeth fitting, which
  made every tooth up to 14 mm longer with the jaw open, in all three sets of face shapes.
- **How** (`tools/makehuman/mh_faceshapes.py`, run once in the cloud, output in Git as `assets/mh_faceshapes/<curve>.target`):
  MetaHuman's rig is read from one of Epic's MetaHuman DNA files (Ada, from the public MetaHuman-DNA-Calibration
  repository; `mh_dna.py` reads the file and evaluates the rig: controls, corrective expressions, 800+ joints, blend
  shapes, skinning) at each ARKit pose of MetaHuman's own mapping pose asset (`assets/face_mocap/mh_arkit_pose.json`).
  The MetaHuman head is lined up on MakeHuman's base mesh by the eyes and teeth, our head is wrapped onto it (non-rigid
  ICP), and each of our vertices takes MetaHuman's move at its place; teeth, tongue and eyeballs follow MetaHuman's teeth
  and eyes, lashes the lids. Each file is a MakeHuman target, so it adds on top of every face's own shape sliders like the
  faceunits do, and `creator-bodies` builds the morphs. MetaHuman's DNA files are for Unreal Engine projects only, which
  this is.
- **In the game**: the face is worked out as ARKit curves exactly as before; with the box ticked, the last step
  (`FPawnFaceMocapLibrary::ToMetaHumanShapes`) moves each `Face_AK_` weight onto `Face_MH_`, at MetaHuman's full strength
  (`mhGain`, `mhGainAll` in `arkit_map.json`, default 1: no faceunits boost). So the capture, MetaHuman's expressions, the
  made faces, the viewer and the fight faces all use the new shapes; the wrinkle maps still follow the curves.
- **Proof shots**: smoke `newgame` phases `newgame_mhshapes_<woman|man|tiny|huge|old|dark>_<ak|mh>`, the same moment of
  MetaHuman's first emotion loop on today's shapes and on MetaHuman's.
- **Not yet** (after sneed's test): MetaHuman's own wrinkle maps (its rig drives 82 wrinkle masks; ours has 4 areas),
  correctives for shapes worn together, more than ARKit's 52 (MetaHuman's 250 raw controls would need a morph each), a
  second pass on the lid margins and lip corners where the wrap creases.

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

While not talking, the mouth curves are turned down (`quiet` in the map; the actors were talking) so a quiet face
blinks, glances, frowns or half-smiles but doesn't mouth words. The fight faces (`PawnExpressions.h`) go on top, the
capture under them turned down as they come in. The skin's wrinkle maps follow the live face. `Pawns.LiveFace 0`
turns it off. Faces further away stay still (cheap).

The Debug creator drives its own faces (expressions, blink, talk) unless its Face tab's "Facial capture" emotion is set.

The creator's Looks tab plays any made or captured expression on a loop (`FPawnFacePreview`, `new-game.md`).

## Next

- Lip sync from speech audio when pawns get voices (BEAT has the takes' audio; NVIDIA Audio2Face makes ARKit curves from
  any audio).
- Head nods from the capture's timing (the eye look curves move the eyes through the face shapes now).
- More takes and people from BEAT (30 speakers) if the variety shows repeats.

## Face shapes on by default, a still skull, more MetaHuman faces (sneed 2026-12-10)

"i like the metahuman shapes expressions these are now on by default and used for all pawns spawned from now on keep
old stuff": **METAHUMAN FACE SHAPES is on unless unticked** (`Look.Get("mhShapes", 1)` in `CreatorLookPerson`, the tick
box's default in `ColonyHudNewGame`): every person without the key (random or made) gets `Face_MH_`; an explicit 0 keeps
the faceunits `Face_AK_` shapes. Eyes and MetaHuman expressions stay off unless ticked.

**Surprised showed a bald strip and a deformed skull** (both shape sets): the brow raises (`browInnerUp`,
`browOuterUp*`) lift the forehead and the whole crown with it (MetaHuman's 3.8 mm, the faceunits' more), but the hair
doesn't follow face morphs (StrandHair leaves `Face_` out, so hair can't pulse with a face), so the scalp came out through
it. `scalp_follow.py` now fades every `Face_` morph's change out over the hair-covered scalp (`pin`, `Frame.pin_weight`:
none from 3 degrees under the hairline up, the unit's own from 11 degrees under it); brows and forehead still move, the
skull stays put. Tested in `tools/tests/test_scalp_pin.py`. Art step `creator-bodies` reruns.

**13 more MetaHuman faces** in the viewer after the six loops (with METAHUMAN EXPRESSIONS ticked): MetaHuman's held peak
poses (`Facial_Poses`: furious, terrified, joyful, grieving, astonished) and faces from its range-of-motion take
(`FaceROM`: laughing, smiling, smirking, kiss, scowling, disgusted, sceptical, wincing), each solved to ARKit weights
and held for 3 s with one blink (`mh_expressions.py` `HELD`, emotions `mh_fury` ... in `mh_clips.json`; the tongue's
controls are left out of the solve, which otherwise read a resting tongue as tongueOut). MetaHuman has no other emotion
animations.

## Angry and the viewer (sneed 2026-12-03)

"Angry isn't quite right, makes her look like a cave man": brows pulled fully down (1.0, with the gain a heavy ridge over
the eyes), lips pressed and rolled in with the jaw pushed forward (the mouth and chin stuck out). Now one angry face for
fights and the viewer (`PawnExpressionAngry`, FACS 4+5+7+10+23): brows down 0.6, upper lids up 0.3, lower lids 0.22,
nostrils 0.3, lips pressed 0.4 with the upper lip lifted 0.22 at the sides and the corners a little down; no roll, no jaw.
The expression viewer no longer lists the captured emotions ("remove the (captured by actor) varieties, they talk"):
only the 13 made expressions. Pawns still show captured emotions by mood in play.

## Full MetaHuman face rig (sneed 2026-12-14)

sneed: "copy as much as you can for face rigging to get the most expression we can", keeping the MetaHuman face shapes
as the default, with the new rig a tick box on the character screen to compare. Tick box **FULL METAHUMAN FACE RIG**
(look value `mhRig`, off unless ticked; it wins over the face shapes tick when both are on).

The face shapes above are 51 whole ARKit faces laid on top of each other. MetaHuman's rig does more: it works in its own
175 face controls (`CTRL_expressions.*`: lip press, lip roll, nasolabial deepen, lips towards teeth and many more that
ARKit has no shape for) and, when controls act together, adds **corrective expressions** (RigLogic's PSDs: the product
of the controls that make them). `tools/makehuman/mh_facerig.py` bakes that rig onto our head with the same reader and
wrap as the face shapes (`mh_dna.py`, `mh_faceshapes.Transfer`):

- `Face_MR_<control>`: each control alone at 1 (175 that move our head; every rig output is linear in RigLogic's
  inputs, so a control's or a PSD's own share of the face is the rig with only it at 1).
- `Face_MC_<n>`: each corrective the controls can make (397 that move our head by at least 0.5 mm, of 474).
- Arcs: MetaHuman's jaw, lids and lip corners turn on joints, morphs only slide. `Face_MI_<control>` in-betweens (13,
  weight 4x(1-x)) for controls whose half-way point is off by 0.5 mm or more, and `Face_MX_<a>_<b>` cross shapes (15,
  weight x_a x_b) for pairs turning the same joint that our faces use together (99th percentile over MetaHuman's takes
  and the capture).
- `assets/face_mocap/mh_rig.json`: controls, what each ARKit curve sets them to (MetaHuman's mapping pose asset), PSD
  inputs and weights, cross pairs. `mh_rig_clips.json`: for each of MetaHuman's own expression takes (mh_clips.json),
  per frame, the controls the 52 curves lost (rms 0.16 of a control's range), a signed byte per control.

In the game (`FPawnFaceMocapLibrary::ToMetaHumanRig`, called where the face shapes' ToMetaHumanShapes was): the face's
ARKit weights become controls, plus the take's lost controls while a MetaHuman take plays (`FPawnFacePlayer::AddRig`,
and the viewer), clamped 0..1 as RigLogic does, then every control's shape, in-between, corrective and cross shape is set.
Fight faces go the same way. `mouthClose` (no pose in MetaHuman's mapping) keeps its faceunits shape.

Measured against MetaHuman's own rig evaluated on our head (mixed faces, largest miss): jaw half open 0.0 vs 1.7 mm with
the face shapes; smile with jaw open 1.2 vs 3.0 mm; lips pressed with jaw half open 2.7 vs 5.0 mm; funnel and pucker
with the jaw a little open 1.2 vs 6.6 mm; brows up and frown 0.2 vs 2.4 mm; blink with squint 4.6 vs 7.1 mm (the
lids' rotations combined, the one case still notably off).

**Bodies**: about 600 more morphs per creator base. Each as a Blender build would add about an hour to every
`creator-bodies` run, so all but the 16 that move the teeth or tongue are marked `"linear"` in creator.json and laid on
by `tools/makehuman/linear_morphs.py` (makehuman.md, "Linear face morphs"). Smoke: `newgame_mhshapes_<face>_rig` beside
`_ak` and `_mh` (checks the rig's controls and at least three correctives move, the face shapes stay still).

## Lip sync (sneed 2026-12-14)

Any voice clip a pawn plays moves its mouth: sneed's own screams, grunts, moans, lovin, and any spoken line added
later. Unreal 5.8's own audio-to-face (MetaHuman Animator's Speech2Face, and the realtime speech-to-animation node) runs
only in the editor, not in the game, so the game reads the sound itself, the way a lip reader would
(`ColonySim/LipSync.h`, cosmetic, in the sim plugin so it is tested without Unreal):

- Every 10 ms: loudness against the clip's loud parts (and its own noise floor), whether it is voiced (pitch by
  autocorrelation), the share of hiss above 2.5 kHz and where it is centred, and the first two formants (linear
  prediction at ~11 kHz, order 12, roots by Durand-Kerner), scaled to the speaker (a woman's sit ~15% higher).
- Vowels: the first formant and loudness open the jaw (with lower lip down, upper lip up); a low second formant rounds
  the lips (funnel, and pucker when the jaw is nearly shut: o, u); a high one spreads them (stretch, a little smile: i, e).
- Hiss: s and z spread with the teeth together; sh, ch, j push forward and round; f, v and th tuck the lower lip.
- Lips shut for p, b and m: a quiet 20 to 200 ms dip under the speech on both sides that is not hiss, or a nasal hum.
  Whether it is the lips or the tongue (t, d, k, n) shows in how the second formant bends into the vowels beside it,
  so tongue closures only bring the lips part way. The jaw comes up and mouthClose is sized to the jaw left, so the
  lips meet.
- Movement: curves eased both ways in time (35 ms rise, 60 ms fall; closures 12/20 ms), and the mouth runs 30 ms
  ahead of the sound, as real lips do.

In Unreal (`PawnLipSync.h`): `USoundSubsystem::GetPawnVoiceClip` gives the clip a pawn is saying and how far in,
heard or not (a pawn out of hearing has its sound dropped but still moves its lips; the dead do not); each clip is read once (about 8 ms per second of sound) and kept; while it plays, the live face replaces its own
jaw and lip curves with the track's (smile and stretch keep the larger, so a happy face keeps smiling), easing over
150 ms at either end. It goes in after the fight faces, before the face mode turns the curves into morphs, so it works
with our ARKit shapes, MetaHuman's face shapes and the full rig alike. `Pawns.LipSync 0` turns it off.
**Test line**: `Voice_TestSpeech` (8 s of LibriSpeech, CC BY 4.0), F10 > Developer options > "Say a test line (lip
sync)" makes the pawn you control read it. Smoke `newgame_lipsync_<ak|mh|rig|closed>`: close-up of your mouth while
it reads the line in each face mode (pictures at an open vowel and at a b), checks the jaw opens and shuts with the
sound and the lips close at least once.

## The tick boxes, more emotions (sneed 2026-12-08)

"the metahuman emotions don't change anything toggled ... what face is rigged?" What each box does:
- **METAHUMAN FACE SHAPES** changes the rig: the head is always our MakeHuman head (it fits the skull, hair, clothes and
  gore); ticked, every expression moves it with MetaHuman's own shapes copied onto it (`Face_MH_`) instead of MakeHuman's
  ARKit shapes (`Face_AK_`). That is why it looks subtler: MetaHuman's rig at its own strength, no faceunits boost.
- **METAHUMAN EXPRESSIONS** changes which animations moods play in play (MetaHuman's six loops: calm, angry, afraid, happy,
  sad, surprised, instead of the recorded actors). Before, the viewer always listed both, so the box changed nothing on
  the character screen. Now the viewer follows it: ticked, MetaHuman's loops come first ("Calm (MetaHuman)" is its idle),
  then the made ones; unticked, only the made ones (`CreatorPeople::ExpressionCount(bMetaHuman)`).
- **METAHUMAN EYES** only changes the eyeballs' material: MetaHuman's own eye (`MetaHumanEyes` commandlet, art step
  `metahuman-eyes`, `MI_MH_EyeReal`), its texture coordinates moved from MakeHuman's eye layout to MetaHuman's. The first
  version moved only the explicit coordinate nodes; seven texture samples that read UV 0 by themselves (the refraction's
  mid-plane displacement and eye direction maps, the baked sclera and others) still read MakeHuman's layout, which made
  the eyes pink and blank (eyes1). Now they get the moved coordinates too. MakeHuman's eye also has a cornea shell over
  the eyeball, its coordinates on the blue disc in the texture's corner; MetaHuman's eye draws its own cornea, and on the
  shell it painted solid white over the iris. The material sinks that shell 1.5 cm inside the eyeball (a world position
  offset through its material attributes), so the iris and pupil show. The eye shader compiles for minutes the first time;
  until then the engine shows a grey eye.
- The three boxes sit one per line (side by side, the second label folded a letter at a time and left a big gap).
- 13 more made expressions (`PawnExpressions.h`, `CreatorExpressions`): laugh, smirk, contempt, wink, kiss, confused,
  suspicious, bored, tired, determined, shocked, flirty, crying. MetaHuman ships only those six loops, so new emotions are
  made ones (ARKit curves, so they play on either set of shapes).
