# vd8uyh: remake 11 mechs with Codex Astra 6.3 medium (sneed 2026-12-15)

- Machines (sneed's 4 screenshots): reaper (Scyther), striker (Lancer), dragoon (Pikeman), centroid (Centipede),
  trooper (Militor), scorcher, borer (Termite; the segmented crawler in screenshot 2), juggernaut, sentinel
  (Legionary), bastion (Centurion; the shield dome) and the NEW remnant disruptor (big EMP/hacking quad).
- Briefs and runner: tools/astra_mechs/ (_mech_common.md + briefs/ from mechs.py + make_mech_briefs.py; SA3 sound
  takes prompts_mechs.py/gen_mechs.py; mechs_job.ps1 -> run_mechs.sh, 3 at a time). PC outputs
  Rim3D_Codex\_mechs\<Model>\.
- Done in this PR: sim domes/EMP/hack + Mech_Disruptor (docs/design/mech-warfare.md, tests MechWarfareTests.cpp);
  all Astra clips wired by role (wire_mechs.py -> animal_art.json, mech_sounds.json, SoundCues/MechsAstra.json);
  actor plays alert/aggro/directional hits/staggers/stun/stomp-downed/dome/EMP/hack clips, Fx-bone damage effects,
  frame-keyed sounds; art step astra-mechs installs models + WAVs.
- Next: PC test (build, art steps, mech smoke), merge, update.

## Log

- PC 2026-12-15 18:05: Astra mech runs finished (exit 0). Done: Mech_Juggernaut, Mech_Disruptor, Mech_Centurion, Mech_Centroid, Mech_Reaper, Mech_Termite, Mech_Dragoon, Mech_Legionary, Mech_Lancer, Mech_Scorcher, Mech_Militor. Missing: . Cost: Mech_Juggernaut model=gpt-6.3-astra effort=medium minutes=107 tokens=140,067 exit=0; Mech_Centurion model=gpt-6.3-astra effort=medium minutes=107 tokens=102,781 exit=0; Mech_Disruptor model=gpt-6.3-astra effort=medium minutes=108 tokens=121,272 exit=0; Mech_Reaper model=gpt-6.3-astra effort=medium minutes=17 tokens=109,513 exit=0; Mech_Centroid model=gpt-6.3-astra effort=medium minutes=20 tokens=82,033 exit=0; Mech_Termite model=gpt-6.3-astra effort=medium minutes=19 tokens=81,340 exit=0; Mech_Legionary model=gpt-6.3-astra effort=medium minutes=21 tokens=89,879 exit=0; Mech_Lancer model=gpt-6.3-astra effort=medium minutes=20 tokens=94,102 exit=0; Mech_Dragoon model=gpt-6.3-astra effort=medium minutes=23 tokens=95,330 exit=0; Mech_Scorcher model=gpt-6.3-astra effort=medium minutes=13 tokens=79,047 exit=0; Mech_Militor model=gpt-6.3-astra effort=medium minutes=14 tokens=78,942 exit=0

PC test fix (2026-12-20): the line's mechs smoke failed on two things. (1) The Breacher's blow came 0.103 s off the sim's hit
at 35 fps: the clip time is read once a frame, so the 0.1 s limit now adds the longest frame seen (at most 0.1 s more); the
smoke no longer needs a fast PC. (2) The new Disruptor's wreck stayed up on its four straight legs (tilt 5 deg after 3
collapse steps). Collapse steps now push the feet out from under a wreck and the body down, and from the second step its
leg joints go fully slack; a wreck whose chassis sank 35% of its height (belly down) counts as fallen, in the game and in
the smoke (reported as "sank N%").
Second try (2026-12-20): the Disruptor still stood (sank 8%): its 4.2 t weight held its feet by friction, so slack legs
never splayed. While a standing wreck is helped down its slab now has no grip (a zero-friction material), so its feet slide
out and it sinks onto its belly; the grip returns once it no longer stands (or 1 s before the latest sleep).
