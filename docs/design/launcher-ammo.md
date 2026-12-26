# Launcher ammo

sneed, 2026-12-26: rockets, grenade launchers and grenades have ammo. It is saved in the weapon itself, with a number beside
it, and needs reloads. Ammo is made at the base, a newly made weapon comes full (10, fewer for a rocket launcher) because
these are powerful siege weapons, it adds no weight, and crates made ahead load the weapon up.

## The rule

- **How many shots** a launcher holds stands in one place: `Rules.json` CombatRules `launcherAmmo`: `shell` 10, `rocket` 4
  (the 4 is ours until sneed says). A triple rocket launcher fires three rockets a shot, so it holds and shows 12.
- A launcher's def names its ammo and its kind: `"ammo": {"item": "Ammo_FragShell", "kind": "shell"}`. That is all a new
  launcher needs, plus an item with `"ammoItem": true` and a recipe.
- **The count is on the weapon** (`WeaponAmmo` in Combat.h, the loaded round included). It goes with the weapon when it is
  dropped, stowed, looted or saved. Without one the launcher is full, as it was made. It weighs nothing.
- **Reloads** are the ones of `reloading.md`, but only from what is left. At nought it doesn't fire or reload.
- Ordinary guns keep unlimited spare magazines. Turrets, machines and ships' guns are fed as before.
- **Hand grenades** already lie on the belt by number (`explosives.md`, 10 at most). One recipe now makes ten.

## Crates

One item per kind of shell or rocket; the number in the stack is what is in the crate (10, 12 or 4). Loading takes what the
launcher lacks, and the rest stays in the crate. Crates do weigh something while they are carried or hauled.

| Who | How |
|---|---|
| The player | F at a crate ("Load frag shell x10"), or the reload key within 2.5 m of one, or with one in the bag |
| Colony view | right click a crate: "Load frag shell" |
| Colonists by themselves | fetch from a stockpile once anything is missing, grenades of the kinds on their belt too |
| In a fight, anybody | a crate in the bag is opened when the last round is gone |

All crates and grenades go through `Sim::takeAmmo` (SimAmmo.cpp).

## Out of ammo

The AI treats an empty launcher as no gun: it switches to another weapon it carries, else enemies charge with their fists and
colonists count as unarmed. Every faction follows the same count. An empty launcher counts for nothing when a colonist looks for a better weapon,
unless there is ammo for it in store.

## Making it

Machining table (`Recipes/LauncherAmmoRecipes.json`): shells with Gunsmithing (EMP: Microelectronics), rockets with Mortars. The grenade
launcher, toxbomb launcher and both rocket launchers can now be made too. Arms traders sell all of it.

## On screen

The number stands beside the launcher in the fight box ("7 of 10 left", red at nought), the weapon switch line, the inventory
and character profile boxes, the tooltip and the label of a launcher lying about.

Models: two Poly Haven crates (`AmmoCrateShells`, `AmmoCrateRockets`), shared by all kinds.
