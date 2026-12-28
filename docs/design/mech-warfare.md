# War machines: domes, EMP, hacking and the Astra remake

sneed 2026-12-15: the 11 Remnant machines remade by Codex Astra 6.3 (medium) from sneed's concept screenshots, with
staggers, stomps on the downed, swivelling guns, damage stages, wrecks, varied sounds, shields that block shots and a
new machine that shuts down electronics. Briefs and runner: `tools/astra_mechs/`.

## Sim (MechWarfare.h, SimMechWarfare.cpp)

- **Energy dome** (`energyShield {radius, hp, rechargeSeconds}` on a Things def): a sphere round the machine, centred
  on the ground under it. A projectile flying in from outside stops on it (CombatSystem shield test; a rocket bursts
  there); the dome soaks the shot's damage from its hit points. At 0 it collapses (`DomeBroken`) and comes back full
  after `rechargeSeconds` (`DomeRestored`). Shots from inside go out. A stunned or downed owner's dome drops.
  Remnant bastion (RimWorld centurion): 300 hp, 6 m (RimWorld's 6-tile bubble). Remnant sentinel (legionary): 200 hp
  broadshield, 2.5 m (radius ours). Recharge 20 s is ours.
- **EMP**: an explosion def with `explosion.emp` (EMP shell, EMP grenade, EMP IED) stuns every machine and turret in its
  radius for `explosion.empStunSeconds` (default 8 s, ours) and collapses their domes (RimWorld: EMP stuns mechanoids
  and turrets). People are untouched. Stunned turrets hold fire.
- **Remnant disruptor** (`Mech_Disruptor`, ours, sneed's idea): `empPulse {triggerRange 8, radius 8, stunSeconds 8,
  cooldownSeconds 25}` stuns enemy machines and turrets round it when an enemy comes within 8 m; `hack {range 25,
  stunSeconds 10, cooldownSeconds 15}` shuts the nearest enemy machine or turret down. No gun: forelegs and arc prongs.
- Events: `DomeBlocked`, `DomeBroken`, `DomeRestored`, `EmpBlast`, `MechHacked`. View: `stunned`, `domeRadius`,
  `domeFill`, `domeUp`, `hackTarget`, `pulseWait`. Saved in section `mechWarfare`.

## Unreal

- Every clip Astra made is imported by its role (`assets/animal_art.json` `clips`) and loaded as `Extra` clips.
  AnimalActor plays: `Idle_Alert` while fighting, `Aggro` on first spotting a foe, `Hit_Front/Back/Left/Right` by the
  foe's side, `Stagger_Front/Back` on a heavy hit (6%+ health at once), `Stunned` loop and `Stunned_Recover`,
  `Stomp_Downed` / `Crush_Downed` / `Execute_Downed` for a blow at a body on the ground (`meleeLow`), the dome's
  raise/break clips, the disruptor's EMP clip (Shoot role) and `Hack_Beam`.
- Damage effects come from the model's `Fx_Spark_n` / `Fx_Smoke_n` / `Fx_Leak_n` / `Fx_Fire_n` bones as health falls;
  parts shed at Astra's health stages (`rig.shed`).
- Sounds: `assets/mech_sounds.json` (made by `tools/astra_mechs/wire_mechs.py` from the manifests): clip sounds at their
  frames from their bones (steps, servos, shots, impacts) and state cues (aggro, stagger, short circuit, reboot, core
  blast, wreck crash). The sim plays hurt / downed / death / idle call / dome / EMP / hack from the def's
  `visual.sound` slots. Cue defs `data/defs/SoundCues/MechsAstra.json`; WAVs in
  `game/Content/ThirdParty/Sounds/astra/<Cue>/` (art step `astra-mechs`, not in Git).
- Loops (`ASimAnimalActor::UpdateMechLoops`, 2026-12-20): held each frame from the sim's view, faded out when no
  longer wanted, only within 60 m of the ears. `idleLoop` while awake; `stunned` while an EMP or hack holds it;
  `domeLoop` while its dome is up; `sparks` once hurt below 45% whole health (louder the worse), `leak`
  past 35% of the way down, `fire` past 65% (the same steps as the `Fx_` damage points); the
  disruptor's `hackLoop` on itself and `interference` on the machine it hacks. The remnants smoke fails an awake Astra
  machine with no hum.
- The dome itself, hits on it, its collapse and return: [field-bubble.md](field-bubble.md). BlastFx: arcs as a dome collapses, an EMP ring, arcs on a hacked target; the
  hack beam is drawn by the actor while it lasts.

## Not yet

The disruptor's arc zap and the special melee clips (slam, grab-throw, ram, kick, parry, dodges, deploy) are imported but
the sim has no moves that pick them yet; Turn_L90/R90 clips are unused (machines turn with their walk).
