# Binders: machines that fight for the colony

Code: `ColonySim/Binders.h` (`BinderSystem`), `SpecialWork.h` (the work done by hand), `Private/SimBinders.cpp`; on screen
`PowersPanelSubsystem.cpp`. Data: `Rules/BinderRules.json`, `Things/Resonance.json` (the link), `race.bandwidth` in
`Things/Mechanoids.json`. Tests: `Tests/BinderTests.cpp`; smoke `binders`. It stands on the machine workshop
([facilities.md](facilities.md)): growing machines, energy, rechargers, band nodes and the standing order are described there.

A **binder** (RimWorld: mechanitor) is a colonist who has used a **binder link** (mechlink). The colony's machines
(`ColonyMech`) are the workshop's or raised by a binder; both kinds are the same afterwards.

## Bandwidth

| Source | Bandwidth |
| --- | --- |
| each living binder | 6 |
| airwire headset, mechcommander helmet worn by a binder | 3, 6 (`gear.bandwidth`) |
| band node | 1 |

Each machine takes its `race.bandwidth`. When there is too little, the machines that joined last are **out of control**: they
take no orders and only guard. After a day of that a machine may turn on everyone (mean time 10 days, RimWorld's feral machines).
More bandwidth takes it back at once until then.

## Raising and mending

- **Raise** (`"raise"`): a binder works two real minutes at 100% speed beside a dead Remnant machine whose core is still in it.
  Steel from storage: 25 light, 50 medium, 100 heavy, 150 superheavy (RimWorld's resurrection costs; by hand on the spot is ours).
  It stands up healed with 25% energy.
- **Mend** (`"mend"`): takes the machine's own energy, by class 66%, 33%, 20% or 33% per 100 hit points. Idle binders do it by
  themselves.
- Speed is 80% + 10% per Crafting level, at most 280%.

## Orders

`SpecialOrderCommand{pawn, action, target}`:

| Action | Does |
| --- | --- |
| `use`, `raise`, `mend`, `meditate`, `stop` | work by `pawn`; the colonist being walked must stand beside the target, others walk there |
| `machine:guard`, `:follow`, `:recharge`, `:all` | the target machine's own order; `all` puts it back under the standing order |
| `machines:guard`, `:follow`, `:recharge` | the standing order, for all of them |

A move or attack order given to a machine makes it guard there until told otherwise. Machines are always on duty: no draft, no
waiting behind cover for the others; guarding, they go at most 15 m after an enemy (`machineLeash`).

## On screen

The window (Caps Lock) shows bandwidth, every machine with its energy and orders, Mend, and the dead machines to raise. In the
overseer view machines are selected by click or drag box together with colonists, and right click moves them or sets them on an
enemy.

## Where links come from

The quest `BinderLinkRelic`, exotic goods traders and ancient ruins ([sources.md](sources.md)).

## Saves

Section `binders` v1; `Snapshot::binders`. In `Sim::stateHash`.
