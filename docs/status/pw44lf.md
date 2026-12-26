# pw44lf: shield belts, one force field for everything (2026-12-26)

Branch `claude/project-thread-pw44lf`, on the pack atlas (8e9d1544b). For sneed (12-26). Never compiled or run in Unreal. No PR of its own.
Design: `docs/design/shield-belts.md`, `docs/design/field-bubble.md`.

- **Three shield belts** that work: hold 20, 33 or 57 ranged damage, up only without a gun in hand, 5 minutes to come back.
- **The field is a round, nearly clear bubble** round the whole person; enemy shots stop on it and light it up there. sneed turned down the first
  look (a shell close to the body, 12-26).
- **The same bubble** for the Centurion's and all other domes and the seraph's field; `AddFieldBubble` and `AddFieldRipple` are gone.
- **`Sim::shieldStops` takes a `FieldFlyer`** in place of the old `shell` bool: a branch with new flying spells clashes there (`SimSpells.cpp`).
- **Charge bar** (own, character page, selected colonist), icons, worn models fitted to any body.
- **For the PC**: project files `pw44lf/shield-belts.tar.gz` into `{codex}` (listed in `assets/pc_files.txt`); art steps `codex-models`, `codex-art`,
  `belt-art`, `wet-look`; a C++ compile; smoke `belts`, and `clusters` for the domes.
- **Sounds**: Astra's `ShieldBelt_*`, in `ro6qp7/Weapon_Sounds_2.tar.gz`, installed by art step `astra-gun-sounds` of branch ro6qp7. Pack that
  branch before or with this one; until then a plain tone plays.

- **Tests**: everything passes here (3594 unit tests, all simulated runs). The Town children test now watches until a child has played: two more
  belts to roll for reshuffled its world. `Loose joints: a heap of limbs` missed its 60 ms by 2 beside three other tests, alone it passes.

Gate (pr-lessons, `tools/pack_gate.py --base 8e9d1544b`): 1 only the ordinary belt's numbers changed, no other smoke names it. 2 the smoke's sim half ran in
the cloud (project files `mks6fz-tools/sim-halves/belts.cpp`): belts on, 4 of 4 shots stopped, breaks, Centurion's dome up. 3, 4 shots go by sim
steps, seen at least once, MaxPhaseStep 0.1. 5 ages of a flash are cosmetic, at most 0.05 s a frame. 8 new commandlet: all its pictures are in the pack,
none optional. 9 uecheck clean; the material's code compiles with Microsoft's dxc. 10 meshes and materials in UPROPERTY. 14 no parameter
collection. 18 smoke rule in `smoke_map.json`. 20 control is taken three phases after the start. 30 the bar has its own phase.
