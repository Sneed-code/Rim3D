# Gear choice: weapons, clothes and self-tending (sneed 2026-12-07)

What a colonist picks up and keeps for itself, and what the player can say about it. Sim: `GearChoice.h`,
`ApparelJobs.cpp` (`findLooseWeapon`, `thinkApparel`), `Apparel.cpp` (taint, ownership, salvage, upgrades),
`MedicineJobs.cpp` (`thinkSelfTend`), `SimGearChoice.cpp` (the command). Unreal: the pawn inspect box and its Gear and
Health tabs (`PanelsPawnInspect.cpp`), the outfit screen (`ColonyHudScreens.cpp`).

## Weapons

- A colonist looks for gear when it has nothing else to do (the think after its job is fully done), never on command.
- It only takes weapons and clothes lying in a **stockpile** zone. Raiders and others take what lies about.
- Every weapon has a damage per second (`CombatSystem::weaponDps`): for a gun, damage a shot (the blast's for
  explosives, times pellets for shotguns) times the burst over warm-up, cooldown and burst gaps, times its accuracy at
  medium range and its quality's accuracy and damage factors; for a melee weapon its tools' power over cooldown,
  weighted by how often each is used, times its quality's damage factor.
- A colonist takes a stockpiled weapon that deals 5% more than what it carries in that slot (rifle, sidearm, melee),
  unless a colonist with more skill for the slot (Shooting for guns, Melee for melee weapons; ties to the older pawn)
  carries worse and should have it first. So the masterwork assault rifle goes to the shooter 13, a good one to the
  shooter 9, a normal one to the shooter 7. The weapon it carried is put down where it picked up the new one (in the
  stockpile), so it trickles down to the next.
- **Locks**: a weapon picked up by hand (F) is kept. In the inspect box, the selected colonist's weapons show as icons;
  right click one to keep it (lock), let them choose again (unlock), or put it back in a stockpile (the slot stays
  empty until unlocked). A locked slot has a gold frame.
- **Weapon kinds** (Gear tab, "Weapons they may use"): pistols, SMGs, rifles, shotguns, sniper rifles, heavy guns,
  launchers, bows, thrown, blades, blunt, spears. A def's kind comes from its name (`weaponKindOf`) unless it sets
  `weaponKind`.
- The old rule that only three colonists carry guns is gone.

## Clothes

- **Tainted** (worn by a human as they died) clothes can't be worn by anyone.
- **Strip** on a dead body: tainted pieces are cut up for materials, armour a tenth and other clothes a fifth of what
  made them (`costs` and `costStuffCount` of its stuff, else its recipe's ingredients). Weapons and untainted gear
  drop as they are. A body burst into gibs can still be stripped where its trunk was.
- **Hidden owner**: clothes stripped off a living pawn of another side (a downed raider) stay its own
  (`ApparelOwner`): only it may wear them until it joins the colony or dies; then they are anyone's. Whoever of
  another side puts a piece on owns it next.
- Stripping removes the clothes from the drawn body. Severed pieces and gibs keep the clothes they were cut out of
  (they copy the drawn garments, `SeveredPieceActor.cpp`).
- **Nudists** start on the "Nudist, dressed for fights" outfit (`ApparelRules.nudistOutfit`): naked but for a hat,
  clothes and armour carried in the bag and put on only to fight.
- **Upgrades**: every outfit has "Change for better quality" and "Change for a better material" (both on). A quality
  level adds `scorePerQuality` (0.06) to a piece's score and each doubling of its material's value
  `scorePerMaterialDoubling` (0.05), so a pawn swaps a normal shirt for a masterwork one of the same kind.

## Self-tending and medicine

- A colonist on its feet tends its own wounds, any wound, as soon as it is free, whether or not it doctors. On by
  default; the Health tab's "Self-tend" button, right of Operations, switches it per pawn.
- Tending never uses medicine (doctors included). Medicine gets its own rules later.

## Saves

Section `gearChoice` 1 (`GearChoice` on pawns, `ApparelOwner` on clothes); `apparel` 5 adds the outfits' upgrade
switches; the `GearChoice` command (actions in `GearChoiceAction`).
