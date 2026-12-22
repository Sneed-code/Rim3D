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

A move or attack order given to a machine makes it guard there until told otherwise. War machines are always on duty: no draft, no
waiting behind cover for the others; guarding, they go at most 15 m after an enemy (`machineLeash`).

## Worker machines

A machine with `race.worker` works instead of standing guard (`Facilities::worksAt`, `JobSystem::setMachineWorker`). It is a
worker of the normal job system with only its own work types on, thinks of nothing but work, and has no needs, moods, clothes,
doctor or talents. All are grown in the machine gestator, take charge and bandwidth like any machine, work at skill 10 and at the
speed below (RimWorld's numbers).

| Ours | RimWorld | Work | Speed | Move | Bandwidth | Costs | Research |
| --- | --- | --- | --- | --- | --- | --- | --- |
| hauler `Machine_Hauler` | lifter | hauling | | 2.8 m/s | 1 | basic subcore, 50 steel | basic mechtech |
| builder `Machine_Builder` | constructoid | construction, repair | 25% | 3.4 m/s | 1 | same | same |
| farmhand `Machine_Farmhand` | agrihand | growing, plant cutting | 40% | 3.4 m/s | 1 | same | same |
| sweeper `Machine_Sweeper` | cleansweeper | cleaning, snow | 50% | 3.4 m/s | 1 | same | same |
| breacher `Mech_Tunneler` | tunneler | mining | 150% | 1.9 m/s | 3 | standard subcore, 150 steel, 75 plasteel, 4 components | standard mechtech |

- The standing orders guard and follow leave them at work; recharge sends them too. An order of its own (or drafting it) takes one
  off its work: it stands guard, follows, moves and fights like a war machine. "Work" (`machine:all`) or undrafting sends it back.
- Under 5% energy it goes to a free recharger by itself, then back to work. At 0% it shuts down.
- Out of control it stops working.
- **Models needed:** hauler, builder, farmhand and sweeper borrow the trooper's model, scaled (`stand_in` in
  `assets/animal_art.json`), so their work shows no tool of their own. The breacher has its own model but no mining animation.
- With a fitting body from the growth vat in storage the gestator takes half the time ([facilities.md](facilities.md)).
- Not made: RimWorld's fabricor (crafting) and paramedic (doctoring).

## On screen

The window (Caps Lock) shows bandwidth, every machine with its energy and orders, Mend, and the dead machines to raise. In the
overseer view machines are selected by click or drag box together with colonists, and right click moves them or sets them on an
enemy.

## Where links come from

The quest `BinderLinkRelic`, exotic goods traders and ancient ruins ([sources.md](sources.md)).

## Saves

Section `binders` v1; `Snapshot::binders`. In `Sim::stateHash`.
