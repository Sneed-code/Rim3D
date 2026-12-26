# Focus, and an action bar whose keys can be changed (branch hku3qo, 2026-12-26)

On top of qnecy8 (four more spells, mana; holds every spell). sneed asked for it on 2026-12-26. How it works: [talents.md](../design/talents.md) "Focus",
[controls.md](../design/controls.md) "The action bar".

- Done: focus (biology, key 5): the world 80% slower while a gun or bow is aimed, 25% of the charge a second, full again in 30 s. sneed also wrote "up to 2 sec"; built at 4 s, `toggle.drain`
  0.5 in `data/defs/Talents/Talents.json` makes it 2.
- Done: fourteen slots with keys that can be changed, things can be moved between slots. Night vision went from 5 to ]. All other keys are as they were.
- The psy talent called "focus" is shown as "still mind" now (its def is still `Focus`).
- One place for slowed time, `SlowTime.h`; the knell uses it too now.
- Shared files changed: `KeyBindings` (actions `ActionSlot1..14` instead of `TalentMove1..4`, `NightVision`, `Ability0..12`), `AbilitySubsystem`, `SpellSubsystem`, `TalentMovesSubsystem`, `Talents`, `Commands`
  (`AbilityAction::EndMove`, last), `Snapshot` (`TalentMoveView`), `Save` (section `talents` at 4), `ProtagonistPawn`, `PawnActor`, `WeaponDrawSubsystem`, `FightSubsystem`, `check_defs.py`.
  **A branch with a new ability**: give its def a `bar` slot and read its key with `Rim3DBar::ActionOf`; no new key action.
- **Never compiled or seen in Unreal.** Look at first: whether the view and the gun keep up with the mouse while the world is slow; how strong the picture and the deeper sound are (whether music bends too).
- All cloud tests pass (3524 unit, 48 others).
- No art step. Smokes: `mind` (new phase `mind_focus`), `profile`, `spells`, `hud`.
