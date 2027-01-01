#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/JobType.h"

#include <cstdint>
#include <string>

namespace colony {

// Sim to Unreal: what happened during one step, for sounds, effects, animations and UI messages.
// Positions and states are in the snapshot; events say what changed. See docs/design/bridge.md.
enum class EventType : uint8_t {
    ThingSpawned,    // a thing appeared on the map (made, or put down)
    ThingDespawned,  // a thing left the map but still exists (e.g. picked up to carry)
    ThingDestroyed,  // a thing stopped existing; forget its id (a ThingDespawned comes first if it was on the map)
    CommandFailed,   // a command could not be applied
    PawnInjured,     // a pawn got an injury (docs/design/health.md)
    PawnPartLost,    // a pawn lost a body part (a PawnInjured does not come with it)
    PawnDowned,      // a pawn can no longer act (pain shock, unconscious, or can't move)
    PawnGotUp,       // a downed pawn recovered enough to act again
    PawnDied,
    PawnAction,      // a pawn did something with its hands that Unreal animates (picked up, put down)
    JobStarted,      // a pawn took a job (docs/design/jobs.md)
    JobEnded,        // a pawn's job ended: `message` says "done", "failed: why" or "interrupted: why"
    PawnAte,         // a pawn finished eating (docs/design/needs.md); `part` 1 if the meal had human flesh in it
    PawnWokeUp,      // a pawn got up after sleeping
    FrameStarted,    // a blueprint got its first materials and is a frame now (docs/design/construction.md)
    PawnMoodBand,    // a pawn's mood crossed a mental break threshold (docs/design/mood.md)
    CellMined,       // a rock or ore cell was dug out (docs/design/mining.md)
    PlantRemoved,    // a plant was felled or cut down
    PlantHarvested,  // a plant was picked and stays, grown back to a lower stage
    DesignationsChanged,  // marks were added, removed or finished: read the snapshot's designations
    ShotFired,       // a pawn fired a projectile (docs/design/combat.md)
    ProjectileHit,   // a projectile stopped: it hit something, or flew off the map or too long
    RecipeDone,      // a pawn finished one run of a bill (docs/design/bills.md)
    PowerChanged,    // a building gained or lost power (docs/design/power.md)
    ShortCircuit,    // a short circuit emptied a net's batteries (docs/design/power.md)
    ItemSpoiled,     // food rotted away or an item wore out in the open (docs/design/spoilage.md)
    PawnPoisoned,    // a pawn ate a poisoned meal and got food poisoning
    ResearchDone,    // a research project was finished (docs/design/research.md)
    GrenadeThrown,   // a pawn released a grenade (docs/design/explosives.md)
    GrenadeLanded,   // a thrown grenade came to rest; its fuse is running
    Explosion,       // a blast went off
    PawnKnockedDown, // a blast threw a pawn to the ground
    RaidArrived,     // a raid walked in (docs/design/raids.md)
    SquadChanged,    // a raid squad's morale changed
    AlarmChanged,    // the colony alarm went on or off
    PawnLeftMap,     // a pawn walked off the map and is gone (a ThingDestroyed follows)
    AnimalTamed,     // a wild animal became the colony's (docs/design/husbandry.md)
    AnimalReleased,  // a tame animal went wild again
    AnimalTrained,   // one successful training attempt: a step towards a trick
    AnimalAttemptFailed,  // a taming or training attempt did not work
    AnimalSlaughtered,    // a colonist killed a tame animal
    AnimalStarved,        // a tame animal died of hunger
    MeleeSwing,      // a pawn began a melee swing: the hit comes `amount` steps later (docs/design/melee.md)
    MeleeHit,        // the hit moment of a swing: `message` says "hit", "deflected", "blocked", "parried", "dodged" or "missed"
    PawnTended,      // a doctor finished tending a patient (docs/design/medicine.md)
    PawnScarred,     // a healed injury left a scar or an old wound (docs/design/medicine.md)
    PawnSick,        // a pawn caught a disease, or a wound turned infected (docs/design/diseases.md)
    PawnRecovered,   // a pawn's disease ran its course (docs/design/diseases.md)
    ApparelDestroyed,  // a worn piece wore out or was shot to pieces: `thing` the wearer, `def` the piece's def (docs/design/apparel.md)
    WeatherChanged,  // the weather began to change into another kind (docs/design/weather.md)
    SeasonChanged,   // a new season began
    TalentPoint,     // the protagonist earned a talent point (docs/design/talents.md)
    TalentMoveUsed,  // she used a talent move: `def` the Talents def, `amount` its reach in metres (0 for none), `count` steps it lasts
    AnimalMated,     // a male mated with a female (docs/design/breeding.md)
    AnimalBorn,      // a tame animal was born to a mother, or hatched
    EggLaid,         // a hen, or a woman of a race that does, laid an egg
    EggHatched,      // a fertilized egg hatched into a young animal
    AnimalGathered,  // a colonist milked or sheared an animal
    TrapSprung,      // a pawn set off a trap (docs/design/defense.md)
    TrapRearmed,     // a sprung trap was set again
    WeaponSwitched,  // a pawn finished switching weapons (P1, docs/design/weapons.md): `thing` the pawn, `def` the weapon now in its hands, `target` that weapon
    PlantSown,       // a colonist sowed a crop in a growing zone: `cell`, `def` the crop (docs/design/farming.md)
    Letter,          // the narrator sent an incident (docs/design/narrator.md): `def` the Incidents def, `message` the
                     // letter's text, `count` its LetterKind, `amount` its threat points, `cell` where (if it has a
                     // place), `squad` a raid's squad
    FireStarted,     // a fire began in a cell (docs/design/fire.md)
    FireOut,         // a fire went out: burnt out, rained out or beaten out
    PawnCaughtFire,  // a pawn is on fire
    PawnFireOut,     // a pawn is no longer on fire
    Interaction,     // one colonist talked to another (C20, docs/design/social.md): `thing` the talker, `target` the one spoken to, `message` the Interactions def, `count` 1 if it worked, 0 if refused, `amount` the listener's opinion of the talker after
    BondChanged,     // a stored bond formed or ended: `thing` and `target` the two, `message` the bond kind ("Lover", "Spouse", "ExLover", "ExSpouse"), `count` 1 formed, 0 ended
    SocialFight,     // a fight with fists began or ended: `thing` and `target` the two, `message` "started" or "ended: why"
    PowerCast,       // a resonance power went off (docs/design/resonance.md): `thing` the caster, `def` the Powers def, `target` the pawn it
                     // was used on, `cell` where a jump took it, (x, y, z) where the target is now, `amount` the caster's strain now,
                     // `count` the steps the effect lasts (0 for a jump)
    PrisonerCaptured,   // a downed enemy was laid in a prison bed: `thing` the prisoner, `target` the warden (docs/design/prisoners.md)
    PrisonerChatted,    // a warden finished a talk with a prisoner: `thing` the warden, `target` the prisoner, `amount` its resistance now, `message` "reduced", "recruit failed" or "no change"
    PrisonerRecruited,  // a prisoner joined the colony: `thing` the new colonist, `target` the warden
    PrisonerReleased,   // a prisoner was set free and walks off the map: `thing` the pawn, `target` the warden (none for a dev command)
    PrisonBreak,        // prisoners broke out (the hook for T3): `count` how many, `message` the cause
    OutOfFuel,       // a building's fuel ran out (docs/design/fuel.md)
    Refueled,        // a pawn put fuel into a building
    RoofCollapsed,   // a roof or an upper floor fell (M3, docs/design/roofs.md): `cell`, `message` "roof" (a built roof), "mountain" (the thick roof of a mined-out cell) or "floor" (an upper floor), `count` how many things and pawns it hit
    FirefoamPopped,     // a firefoam popper went off (docs/design/fire.md): `thing` the popper (destroyed right after), `def` its def, `cell` its cell, `amount` the foam radius
    GearRepaired,       // a pawn mended a piece of gear at a bench (docs/design/repair.md): `thing` the pawn, `target` the gear, `def` its def, `cell` where the pawn stood, `amount` the hit points restored
    WeaponUpgraded,     // a pawn fitted an upgrade part to a gun: `thing` the pawn, `target` the gun, `def` the part's def, `cell` where the pawn stood
    AnimalHunted,       // a hunter's target died (docs/design/hunting.md): `thing` the animal (a corpse now), `target` the hunter, `cell` where
    AnimalButchered,    // a corpse was cut up (docs/design/hunting.md): `thing` the butcher, `def` the animal's def, `target` the table, `cell` where, `amount` the meat, `part` the leather
    PawnMentalBreak,       // a colonist snapped: a mental break began (docs/design/mental-breaks.md)
    PawnMentalBreakEnded,  // it ended: `message` says how ("recovered", "downed", "died", "stopped")
    PawnInsulted,          // a pawn in an insulting spree insulted another
    PawnLeftColony,        // a pawn gave up and walked off the map for good
    VisitArrived,          // visitors, a trade caravan or an orbital trader came (C23, docs/design/trade.md): `squad` the visit id, `thing` the trader pawn (none for visitors and a ship), `amount` the VisitKind (0 visitors, 1 caravan, 2 orbital), `message` the Factions defName
    VisitLeft,             // a visit is over and gone: `squad` the visit id, `amount` its VisitKind, `message` the faction
    TradeDone,             // the colony traded: `squad` the visit id, `thing` the trader, `amount` the silver the colony got (minus: paid), `message` the faction (and what was given free)
    GoodwillChanged,       // a faction's goodwill moved: `amount` by how much, `message` the Factions defName
    PawnTookDrug,          // a pawn took a dose of a drug (docs/design/drugs.md): `thing` the pawn, `def` the drug's Things def, `amount` the high's severity now, `cell` where
    PawnAddicted,          // it became addicted: `thing` the pawn, `def` the Chemicals def, `message` its defName, `amount` the need
    AddictionCured,        // an addiction healed away: the same fields
    DrugOverdose,          // a dose took the overdose past minor (0.5), major (0.75) or fatal (1): `thing` the pawn, `def` the drug, `amount` the severity, `message` "minor", "major" or "fatal"
    DisasterStarted,       // a disaster condition began (T3, docs/design/disasters.md): `message` its name ("solar flare", "toxic fallout", "volcanic winter", "flashstorm", "psychic drone", "psychic soothe"), `count` its DisasterKind, `amount` its length in game hours, `cell` a flashstorm's centre
    DisasterEnded,         // it is over (same fields)
    LightningStrike,       // a flashstorm's bolt hit `cell` at (x, y, z); the blast and fires that follow are their own events
    QuestOffered,          // a quest was offered (docs/design/quests.md): `count` its id, `def` its Quests def, `message` the def's name
    QuestAccepted,         // the player accepted it
    QuestDeclined,         // the player declined it
    QuestExpired,          // nobody answered in time (or, once accepted, the raid could not be sent): `message` says which
    QuestCompleted,        // it was done and paid: `message` says how ("joined", "delivered", "the raid is over", "no raid came"); `squad` the raid
    QuestFailed,           // it went wrong: `message` says why
    DropPodLanded,         // a raider's pod came down (F12, docs/design/raid-strategies.md): `thing` the raider, `cell` where, `squad`
    SappersBreaking,       // raiders began digging through a wall (F12): `cell` the wall, `squad`, `count` how many dig
    ItemStolen,            // a thief lifted loose items (F12): `thing` the thief, `target` the item it carries, `def` its def, `count`
    PawnKidnapped,         // a raider lifted a downed colonist (F12): `thing` the kidnapper, `target` the colonist. `message` "left the map" when it got away with it
    InspirationStarted,    // a colonist became inspired (docs/design/inspirations.md): `thing` the pawn, `message` the Inspirations defName, `amount` its days
    InspirationEnded,      // it ended: `message` "why:defName" (used, expired, dismissed), `amount` how many game seconds it lasted
    ShipReactorStarted,    // the ship reactor began its activation (docs/design/ship.md): `thing` the reactor, `amount` days it takes
    ShipWave,              // a wave of raiders came because of the reactor: `amount` the wave number (the raid's own events follow)
    ShipReactorReady,      // the activation finished: the ship can launch
    ShipReactorLost,       // the reactor was destroyed or taken down: the activation is lost, `message` says which
    StarshipSectionDone,   // a section of the starship is whole (docs/design/starship.md): `message` its label, `count` its number
    StarshipChanged,       // `message` "laid down", "finished", "reactor started" (`amount` days), "wave" and "last siege" (`amount` the number), "ready",
                           // "out of fuel", "limping down", "in orbit" (`amount` people aboard), "coming down" or "jumped" (`amount` people gone); `count` its StarshipStage
    ShipLaunched,          // the ship left and the game is won: `amount` how many pawns went (a PawnLeftMap each)
    PrisonerExecuted,      // a warden executed a prisoner (docs/design/prisoners.md): `thing` the prisoner (dead), `target` the warden, `message` "guilty" or "innocent"
    Execution,             // an execution (docs/design/executions.md): `thing` the killer, `target` the victim, `def` the weapon (invalid: fists or a gun's butt),
                           // `message` what happens: "begin", "plead" or "defy", "grab", a beat of the move ("throat", "sever", "stab"...), "died", "done",
                           // "cut" (its end skipped) or "broken" (off before the kill); (x, y) where, `count` 1 a long one, +2 for revenge
    OrganHarvested,        // an organ was taken from a living pawn: `thing` the victim, `target` the surgeon, `part` the body part, `message` "colonist" or "prisoner" (anyone who is not one of ours)
    OperationDone,      // a doctor finished an operation (H3, docs/design/surgery.md): `thing` the doctor, `target` the patient, `def` the Recipes def, `part` the body part, `amount` the success chance, `message` "success", "failed" or "the patient died"
    DrugBinge,             // a pawn started (`message` "start", `amount` hours) or ended ("end") a drug binge: `thing` the pawn, `def` the Chemicals def
    ChemicalDamage,        // heavy use hurt an organ for good: `thing` the pawn, `def` the Chemicals def (invalid: a major overdose), `message` the part ("liver", "heart"...), `amount` hit points lost
    DeepDepositFound,      // a scanner found deep resources (docs/design/deep-mining.md): `def` the item, `cell` the middle of the lump, `count` its cells, `thing` the scanner (none for the long-range hook)
    DeepPortionDrilled,    // a deep drill finished a portion: `thing` the drill, `def` what came up (a rock chunk if nothing is under it), `amount` how many, `cell` where it was taken from
    // Caravans (docs/design/caravans.md): `count` is the caravan's id in all of them.
    CaravanFormed,         // a caravan was formed: its members walk to `cell`, the exit at the map edge; `amount` how many
    CaravanMemberLost,     // `thing` left the caravan: `message` why ("can't walk", "left behind", "died", "mental break"...)
    CaravanCancelled,      // a forming caravan was given up (`message` why); its members stay on the map
    CaravanDeparted,       // the last member stepped off the map and the caravan set out; `amount` the tile
    CaravanArrived,        // it reached the end of its path: `amount` the tile, `message` the settlement's name there, if any
    CaravanEntered,        // it came back onto the map at `cell`; `amount` how many pawns
    CaravanLost,           // nobody in it can walk any more: it is gone with all it carried (`message` why)
    SkipStarted,           // a night skip or fast travel began (P5, docs/design/skip-travel.md): `message` "night" or "travel", `thing` the colonist, `amount` the game seconds it will run
    SkipEnded,             // it ended: `message` "night: why" or "travel: why" (morning, arrived, cancelled, or the threat), `thing` the colonist (take control again), `amount` the game seconds skipped, (x, y) where the colonist is
    // Other maps (W5, docs/design/other-maps.md): `amount` is the tile, `message` its place name (the settlement's, else the biome's).
    OtherMapMade,          // a visited tile's map was made (`count` its cells per side)
    OtherMapEntered,       // the caravan `count` walked onto that map (`thing` none: its pawns are that map's things now)
    OtherMapLeft,          // a caravan set out from that map; it is this sim's caravan `count` now
    SiegeChanged,          // a siege moved on (docs/design/sieges.md): `squad`, `cell` its camp, `count` its members, `message` "camp" (it got there and its shells dropped in), "shelling" (its mortars are up) or "assault: why" (losses, time, no mortars, out of shells)
    // Transport pods (docs/design/transport-pods.md): `count` is the pod group's id, or the flight's for the last two.
    PodsLoading,           // loading began: `amount` how many pods, `cell` the first pod's
    PodLoaded,             // `thing` (a stack or a passenger) went into a pod at `cell`
    PodPassengerDropped,   // `thing` won't ride: `message` why ("can't walk", "can't reach the pods", "went to fight"...)
    PodsReady,             // everything that could get in is in: `amount` how many passengers
    PodsCancelled,         // the loading was given up (`message` why); what was in came out beside the pods
    PodsLaunched,          // the pods flew off: `amount` the tile, `message` the arrival (Land, Caravan, Gift)
    PodsArrived,           // they came down: `amount` the tile, `message` what happened ("landed", "caravan", "gift", "lost"), `cell` where they landed, `part` the new caravan's id
    // The comms console (docs/design/comms-console.md).
    CaravanRequested,      // `thing` asked the faction `message` for a trade caravan over the comms console; it comes in `amount` days
    CaravanRequestFailed,  // an asked-for caravan could not come: `message` "faction: why"
    // The long-range mineral scanner (docs/design/mineral-scanner.md).
    OreLumpFound,          // `thing` the scanner found a lump of ore on the surface: `def` the ore (a Mineable def), `cell` its middle, `count` its cells
    // Lovin (docs/design/lovin.md): abstract, the couple lies in its bed a while.
    Lovin,                 // `thing` and `target` the partners; `message` "started" (`amount` its seconds), "done" or "interrupted"
    PawnStaggered,         // a bullet staggered `thing` (AN1, docs/design/combat.md "Stagger"): it walks slowly for `amount` steps; (x, y) where
    ShieldBlocked,         // a hit landed on `thing`'s raised shield `target` (docs/design/shields.md): `amount` it took off, `message` "stopped" (all of it) or "softened"; (x, y) where
    // Dismemberment (docs/design/body-health.md part F).
    PawnDismembered,       // the blow that killed `thing` took a piece off it: `part` the body part that went (a PawnPartLost came just before), `amount` the damage beyond what the zone had left, `message` "left forearm", "right arm", "left lower leg", "right leg" or "head"; a torso that comes apart sends one for the head and each limb it still had
    // Windows (docs/design/windows.md).
    WindowBroken,          // the glass of the window in wall `thing` broke at (x, y, z), in `cell`: `target` the shooter or thrower, if known
    WindowChanged,         // a builder cut a window in wall `thing` at `cell` (`message` "added"), glazed a broken one ("glazed") or filled one in ("removed")
    // Slavery (docs/design/prisoners.md, Slaves).
    PrisonerEnslaved,      // a prisoner whose will was worn down became the colony's slave: `thing` the slave, `target` the warden
    SlaveSuppressed,       // a warden suppressed a slave: `thing` the warden, `target` the slave, `amount` its suppression now (0 to 1)
    SlaveRebellion,        // slaves rose up and run for the map edge: `count` how many, `thing` the one who started it
    SlaveEmancipated,      // a slave was freed and joined the colony as a colonist: `thing` the pawn
    BuildingWrecked,  // a building was shot, blown or battered to pieces (docs/design/destruction.md): `thing` the building
                      // (a ThingDestroyed follows; forget its id), `def` its def, `cell` its footprint origin, `count` and
                      // `part` its footprint size (rotation applied), (x, y, z) its middle on the ground in metres,
                      // `message` its stuff's defName ("" if none), `amount` 1 if it was finished, 0 a frame;
                      // `action` Deconstruct if a builder took it down (it falls apart, but leaves no rubble)
    PawnGibbed,       // a corpse with nothing left on it but the trunk burst into gibs (docs/design/body-health.md part F,
                      // "Trunks burst"): `thing` the body (it stays as a record; Unreal hides it and throws the gibs),
                      // `amount` the damage piled past 0 that burst it, `cell` where it lay
    ArrestResisted,   // a pawn on its feet failed the arrest roll (docs/design/prisoners.md): `thing` the pawn, `target` the one
                      // arresting it, `message` "berserk" (a colonist) or "broke free" (a visitor)
    ShuttleDeparted,  // a flying machine on a trip left its map (outland.md step 3): `count` how many rode in it, `amount` the
                      // tile it flies to, `message` the place
    ShuttleLanded,    // it landed on the map of tile `amount` and let `count` out at `cell`; `message` the place (-1: home)
    ShuttleLost,      // it was shot down or lost before it left or landed; those inside got out at `cell`
    BurrowDived,      // a burrower began to dig in at (x, y, z) (docs/design/monsters.md "Burrowers"): `thing` the creature,
                      // `def` its def; it leaves the map when its dive is over (ThingDespawned)
    BurrowEmerged,    // it burst up out of the ground at (x, y, z), back on the map (ThingSpawned came first): `count` how
                      // many it threw off their feet
    MissileLaunched,  // a cruise missile left its launcher (or was fired at the map from far away: `thing` none): `target` the
                      // missile's shell, (x, y) where it will land, `amount` the steps until it does (docs/design/artillery.md)
    // Artificial limbs (docs/design/artificial-limbs.md).
    ArtificialLimbBroken,  // a blow that would have taken a living pawn's limb off broke its artificial limb instead: `thing` the
                           // pawn, `part` the body part it is fitted on, `def` its Hediffs def, `count` its LimbTier
    ArtificialLimbRepaired,  // `thing` repaired `target`'s artificial limb (`part`), `amount` the hit points it took off the damage
    // The magnet gauntlets (docs/design/magnet-gauntlets.md).
    MagnetGrabbed,   // `thing` the wearer took hold of `target` (an item, off the map now), `def` its def, `count` how many, `amount`
                     // its weight in kg; (x, y, z) where it lay
    MagnetDropped,   // `thing` let go of `target` (it lies at `cell` again): put away, downed or swapped weapons
    MagnetShock,     // `thing` shocked `target` at arm's reach, (x, y, z) the spot; `count` 1 if it stunned a machine, 2 if the
                     // machine had adapted (no stun), 0 for flesh; `amount` the damage
    MagnetImpact,    // a flung `target` (item, `def`) came down at (x, y, z) = `cell`: `amount` its momentum (kg m/s), `message`
                     // what it is made of for the sound ("metal", "stone", "wood", "soft", "crate"), `count` 1 if it struck a pawn
    // The crash-landing start (docs/design/crash-landing.md).
    PodOpened,       // the landing pod `thing` blew its hatch open at `cell`
    PodExited,       // `thing` stepped out of the pod `target` and is the player's to order now
    // War machines' domes, EMP and hacking (docs/design/mech-warfare.md, MechWarfare.h).
    DomeBlocked,     // `thing`'s dome stopped a shot at (x, y, z): `amount` the damage it soaked, `count` its hit points left
    DomeBroken,      // `thing`'s dome collapsed (soaked out, or an EMP); (x, y, z) its centre
    DomeRestored,    // `thing`'s dome is back up; (x, y, z) its centre
    EmpBlast,        // an EMP burst at (x, y, z), `amount` its radius: `thing` the machine that pulsed (or none for a shell or
                     // grenade), `count` how many machines and turrets it shut down
    MechHacked,      // `thing` locked its beam onto `target` (a machine or turret) and shut it down for `amount` seconds
    MechMoveStruck,  // `thing`'s own move struck (docs/design/mech-moves.md): `message` its clip, `count` its MechMoveKind, (x, y, z)
                     // where, `amount` its reach in metres (a brood: how many came out)
    // Buildings with an effect of their own (docs/design/facilities.md, Facilities.h).
    FacilityNote,    // `thing` the building (or machine), `target` the person it is about or none, `message` what happened, one sentence
    // The main story (docs/design/story.md).
    StoryStepDone,   // a step of the story quest `count` is done: `def` its Quests def, `amount` the step's number (from 0), `message` its label
    StoryLogFound,   // the player found something written: `def` its StoryLogs def, `message` its label
    PersonaSpoke,    // the ship's persona said something (docs/design/persona.md): `def` its Personas def, `message` the id of its words there
                     // (personaWords), `count` 1 when it spoke up by itself, 0 when it was asked
    StoryScene,      // a scene of the story starts where the main character `thing` stands: `def` its Scenes def (docs/design/scenes.md)
    // Places to explore (docs/design/explore-sites.md, Sites.h): `def` the SiteKinds def, `message` the key of the quest that
    // asked for the site (empty for one nobody asked for). The colony's sim has them even when the site is on another map;
    // `cell` is then 0, 0.
    SiteEntered,     // one of the player's people walked in, the first time
    SiteClueRead,    // a record was read: `message` the key, "/" and the quest's clue id (only the key for the site's own)
    SiteItemTaken,   // what a quest hid there was taken: `message` the key, "/" and its id
    SiteThingUsed,   // the main character used a quest's thing there: `thing` it, `target` who, `message` the key, "/" and its id
    SiteGateOpened,  // a gate of a place went up: `message` the key, "/" and the gate's id, `cell` where it stood
    SiteCleared,     // the deepest room was reached and no guard is left standing
    SiteClaimed,     // the player made it the colony's own (ClaimPlaceCommand)
    // Quests that use the world (docs/design/world-quests.md).
    QuestChoice,     // the quest `count` waits for an answer: `def` its Quests def, `message` its title
    // The colony attacking a settlement (docs/design/assault.md). On the settlement's map, and passed on to the colony's
    // events: `amount` the settlement's world tile, `cell` its middle.
    AssaultStarted,   // the colony's people attack it: `count` its able defenders, `message` the defenders' Factions defName
    AssaultLineFell,  // the defenders fall back: `count` the line they hold now (1 inner ring, 2 keep, 3 routed), `message`
                      // "thinned" (too many down), "breached" (attackers inside in strength) or "routed" (the rest run)
    AssaultArrived,   // a group walked in: `count` its pawns, `message` "reinforcements: <faction>" or "allies: <faction>"
    AssaultEnded,     // `message` the outcome: "taken" (razed on the world map), "repelled" or "withdrawn"; `count` the
                      // defenders it started with
    ArmyOrder,        // a commander (docs/design/commander.md) gave its army an order: `squad` its raid (0 for none), `message` the
                      // order in plain words ("sending in reserves"), `count` its fighters on their feet, `cell` where
    AllyNews,         // those who came to help (docs/design/allies.md): `message` a whole sentence for the player ("The Concord are
                      // going home."), `squad` their raid squad (0 before they are here), `count` how many came, `cell` where, `amount` -1 when
                      // they are the colony's enemies now, else 0
    AnimalNuzzled,   // the tame animal `thing` came to `target` to be petted, at `cell` (docs/design/animal-ways.md)
    MoundNews,        // a brood mound's nest (docs/design/monsters.md): `message` "stirred" (some come to look at a noise), "angry" (all
                     // of them come), "digging" (insects are tunnelling up at `cell`), "arrived" (they are out, `count` of
                     // them), "destroyed" (a mound is gone, `count` how many are left on the map)
    BodyThrown,   // a body was flung (thrown-bodies.md): `thing` it, `target` by whom, `amount` metres a second, `message`
                  // "beast", "vehicle" or "rider"
    BodyImpact,   // it struck something: `message` "wall" (`target` the building), "ground", "pawn" (`target`), "vehicle"
                  // or "beast" ran into it (`target` the driver or the beast); in a beast's jaws "jaws", "shake", "dropped"; "snap" a beast's jaws closing on
                  // air (`thing` the beast); `amount` metres a second (jaws, shake: the damage); (x, y, z) where
    PersonTraded,    // `thing` was bought by the colony or sold by it (`message` "bought" or "sold") for `amount` silver; `squad` the visit
                     // (docs/design/slave-market.md); none for `thing` when it was sold away from home
    // Remnant clusters (docs/design/mech-clusters.md). SkyFallLanded: `thing` (a `def`; none if it broke up) struck the ground at
    // (x, y, z), `amount` metres from its middle to its edge, `count` 1 if it rode down on another piece. ClusterNoticed: the
    // sensor `thing` saw `target`; ClusterWoke: at `cell`, `message` why; ClusterBeaten. `count` is the cluster's id in those three.
    SkyFallLanded,
    ClusterNoticed,
    ClusterWoke,
    ClusterBeaten,
    TravelPointFound,  // the player's character can fast travel here from now on (docs/design/fast-travel.md): `message` the
                       // place, `count` the TravelPoint's id, `amount` its world tile (-1 the colony's own map)
    // On its own wings (docs/design/flight.md): `thing` the flyer, `target` whom it is after or has, `message` "take off", "landed",
    // "dive", "dive to grab", "dive with weapon", "miss", "dodged", "lifted", "dropped", "kicked free", "let go", "stone" or
    // "falls"; "wing hurt" and "wing off" (`part` 0 left, 1 right, `amount` the damage, `def` its type); `amount` metres up (or a second, "lifted"); (x, y, z) where its feet are.
    PawnFlew,
    // Under a glider or a parachute (docs/design/gliders.md): `thing` who, `target` and `def` the glider, `message` "jumps", "opens",
    // "folds", "bump", "torn", "gives way", "lets go", "nothing to open", "falls", "slips", "water" or "landed"; `amount` metres up
    // (metres a second for "bump", "water" and "landed", holes for "torn"); (x, y, z) where its feet are.
    PawnGlided,
    // Nests (docs/design/harpies.md "Nests"): `thing` who, `cell` the nest, `count` its id, `message` "roused" (its flock came
    // out at somebody), "captive" (`thing` was brought to it) or "freed".
    NestNews,
    ColonistStranded,  // `thing` is on a floating rock at `cell` with no way down (docs/design/sky-rocks.md "Stranded")
    TileCrossed,     // one connected world (docs/design/joined-world.md): the pawn that was `target` on the map of tile `count` (-1 the
                     // colony's) walked on as `thing` on the map of tile `amount`, at `cell`; the same person, in stride
    // A train on this map (docs/design/railway.md): `message` "comes" (onto the map or near it), "stands" (at the station) or
    // "leaves"; `cell` where its middle is.
    Train,
    // Hanging wires (docs/design/power-wires.md). `count` is the wire's id, (x, y, z) where. WireStrung: `amount` its length.
    // WireBroke: `message` why, `amount` 1 if it was live. WireShock: `thing` was burnt and stunned by a live torn end,
    // `message` "touch" or "water".
    WireStrung,
    WireBroke,
    WireShock,
    RaidDeed,        // a raid with a goal of its own did something about it (docs/design/factions.md): `squad`, `thing` who, `target` to what,
                     // `def` its def, `cell` where, `message` "spotted", "charge", "blown", "ate", "scouted" or "done"
    FishLanded,      // the player's own line brought something up (docs/design/fishing.md): `thing` the pawn, `count` of `message` (a def)
    WildlifeNews,    // how a kind of wild animal is doing round here (docs/design/wildlife.md): `def` the kind, `count` heads left, `message`
                     // "gone", "nearly gone", "few left", "back", "herds coming", "herds going" or "in the crops" (`cell` where)
    Mind,            // an ability at work (docs/design/abilities.md): `thing` who, `target` what they hold, `def` its def, (x, y, z) where,
                     // `count` its weight in kilograms, `message` "strain", "lift", "throw" (`amount` metres a second), "lower", "down",
                     // "drop" (let go on purpose), "spent" (held as long as it can be) or "broken" (concentration lost)
    ThingImpact,     // a flung thing struck something: `thing` it, `def` its def, `target` what, `amount` metres a second, `count` its weight
                     // in kilograms, (x, y, z) where, `message` "ground", "wall", "pawn", "loose", "roof", "water" or "rest" (it lies
                     // still), `part` what it is made of (FlungStuff)
    ConvoyNews,      // goods on the road (docs/design/convoys.md): `message` a whole sentence for the player, `squad` the convoy's visit,
                     // `thing` who walks in front, `cell` where, `amount` below 0 bad news, above it good, `count` silver paid
    ShieldShoved,  // `thing` leans its raised shield into `target` and drives it back: once when they meet, not again while they stay pressed
    Spell,           // a spell at work (docs/design/abilities.md "Spells"): `thing` who, `def` the ability, (x, y, z) where, `message` "cast" (`amount`
                     // seconds until it is ready), "charge" (something is in the hand now), "full", "throw" (the arm swings), "away" (`amount`
                     // metres a second), "burst" (`amount` its power, 0 to 1), "strike", "blast" (icy wind goes, `amount` its reach), "out" (thought better of it) or "broken" (concentration
                     // lost). Freezing (Frost.h): "frozen", "shatter" (harm broke the ice, `amount` of it, `thing` whose blow) and "thaw", all with
                     // `target` and `def` what is in the ice. Chain lightning: "chain" (from the hand), "shock" (each it runs through), "ground" (nobody
                     // there). Flight (Levitate.h): "rises", "warns", "sinks", "lands" and "falls" (knocked senseless in the air)
    EggStrain,  // `thing` bears down on an egg at `cell`, for the `amount`th time (docs/design/egg-laying.md)
    // Shield belts (docs/design/shield-belts.md): `thing` the wearer, `target` the belt, `def` its def.
    BeltBlocked,  // the field stopped something at (x, y, z): `amount` the damage, `count` the % of charge left
    BeltBroken,   // it ran out, or an EMP or lightning burst it; (x, y, z) what did it
    BeltRaised,   // the field came up: the hands are free of guns again, or it is charged again; `amount` how full, 0 to 1
    Gaze,       // a look that hurts (docs/design/onlooker.md): `thing` who looks, `count` which of its eyes, `part` the RayKind (Gaze.h), (x, y, z) where
                // the line ends, `message` "aim" (`amount` real seconds until it burns), "beam" (`amount` how long), "land" (on something solid) or "hit" (`target`)
    MountCall,  // the player's own mount (docs/design/mount-calls.md): `thing` who called, `target` the animal, `count` its CallRecord::id, `message` in
                // words, `part` 0 called and on its way, 1 it is here, 2 it can't get here, 3 sent away, 4 it is the player's now, 5 it died
    Volcano,    // docs/design/volcano.md: `message` "restless" (`amount` game hours until it erupts), "erupts" (`amount` its power), "waning", "quiet",
                // "fissure" (the ground cracks open, `amount` metres long), "bomb" (a glowing rock comes down, `amount` its radius), "splash" or "steam"; (x, y, z) where
    Martial,    // a martial art (docs/design/martial-arts.md): `thing` who, `def` the ability, (x, y, z) where, `message` "begin" (`amount` seconds it takes,
                // `target` whom it is aimed at), "go", "through" and "shove" (dashed into `target`), "stopped" (`amount` metres a second), "land" (`amount` its
                // radius), "swing" (once round), "clang" (the blade on something built), "flash" (off to `target`, `amount` metres), "cut" (at the `amount`th) or "broken"
    MeleeParried,  // a blow met by a timed parry (docs/design/parry.md), just before its MeleeHit ("parried", or "hit" when only softened): `thing` who
                   // parried, `target` whose blow, `def` and `stuff` the parrying weapon, `struckDef` and `struckStuff` the weapon (or the body)
                   // it met, (x, y, z) where they met, `amount` the damage kept off, `count` 1 if the blow was too strong and only softened
    CityBroke,  // something of the big city broke at (x, y, z) (docs/design/city-breaking.md): `message` what it is made of (data/city/breaking.json
                // "made"), `amount` how wide it flies; "topple" (`amount` metres tall), "falls" (part of a house gives way) or "down" (it lies; `count` hurt)
    QuestReturn,  // everybody is brought home at a quest's end (docs/design/fast-travel.md "The way home"): `message` "begins", "home" (all stand
                  // at the colony, `count` how many came) or "over" (the picture is back)
};

// What stopped a projectile (ProjectileHit).
enum class ProjectileHitKind : uint8_t {
    None,      // (trace only) nothing in the way
    Ground,    // the ground
    Rock,      // a rock cell (mountain)
    Building,  // a building (`target`); it lost `amount` hit points
    Pawn,      // a pawn (`target`) in the body part `part`; health events follow
    Armor,     // a pawn's armor stopped it (`target`, `part`)
    Gone,      // flew off the map or for too long, hitting nothing
    Plant,     // a tree's trunk in `cell`; it lost `amount` hit points (docs/design/structure-damage.md)
    Field,     // a pawn's magnetic field (the remnant seraph's, `target`) turned it aside: no damage
};

// What a PawnAction event's pawn did. Later jobs add theirs (chop, mine, build, eat); Unreal plays
// an animation for each, and a short default one for any it doesn't know.
enum class PawnAction : uint8_t {
    PickUp,   // took `target` off the map to carry it
    PutDown,  // put the carried `target` down (it gets a ThingSpawned too), or the stack it was added to
    Eat,      // started eating the carried `target`
    LieDown,  // lay down to sleep in the bed `target`, or on the ground (no target)
    GetUp,    // got up from sleeping
    Build,    // started work on `target`, a frame (once per job; the work itself takes game seconds)
    Deconstruct,  // started taking down `target`, a building
    Mine,     // swung the pick at the rock in `cell`: once for every hit, for sounds and dust
    Cut,      // started cutting down or felling the plant in `cell`; the work goes on until its JobEnded
    Harvest,  // started picking from the plant in `cell`
    Reload,   // started reloading the gun `target` (docs/design/aiming.md); it is ready again when shotReadyIn is 0
    Dodge,    // sidestepped into `cell` out of the way of the projectile `target`
    Cook,         // started work on a bill at `target`, a work building (once per run of the bill)
    Research,     // started research at `target`, a research bench (once per job)
    Clean,        // started cleaning the filth in `cell`; a layer comes off every few seconds until its JobEnded
    Throw,        // started winding up a throw (docs/design/explosives.md); the release is a GrenadeThrown event
    Dive,         // ran or dived toward `cell` to get away from the grenade `target`
    Handle,       // started taming, training or feeding `target`, an animal; goes on until its JobEnded
    Slaughter,    // started to kill `target`, a tame animal
    Block,        // raised its melee weapon against the swing of `target` (none: the player's own block)
    Switch,       // started switching weapons (P1): `target` the weapon coming to the hands, `amount` the steps it takes
    Roll,         // started a dodge roll (P2): `cell` where it began, (x, y) the unit direction, `amount` the steps from start-up to the end of recovery
    Extinguish,   // started beating out the fire in `cell`; goes on until its JobEnded (docs/design/fire.md)
    Tend,         // started tending `target`, a patient (once per job; the work takes game seconds)
    LiftPawn,     // lifted `target`, a downed pawn, to carry it (its position follows this pawn's until LayPawn)
    LayPawn,      // laid the carried `target` down in a bed (or where it stood, if the bed was lost)
    Cast,         // started the warm-up of a resonance power (X2) at `target` (a jump: to `cell`); `amount` the steps until it goes off
    Chat,         // started talking to `target`, a prisoner (once per job; the talk takes game seconds)
    FeedPawn,     // started handing food to `target`, a prisoner
    Refuel,       // started putting fuel into `target`, a building (once per refuel job; the work goes on until its JobEnded)
    Repair,       // started mending gear or fitting a part at `target`, a bench (once per RepairGear job; the work goes on until its JobEnded)
    Butcher,      // started cutting up `target`, a corpse (once per job; the work goes on until its JobEnded)
    DropCorpse,   // put the carried `target`, a corpse, down in `cell`
    Rearm,        // started setting the sprung trap `target` again (once per job; the work goes on until its JobEnded)
    Punch,        // swung a fist at `target`, a pawn or a thing (a tantrum or berserk break: docs/design/mental-breaks.md)
    Operate,      // started an operation on `target`, a patient in bed (once per job; the work goes on until its JobEnded)
    Scan,         // started working a ground-penetrating scanner `target` (once per job; the work goes on until its JobEnded)
    Drill,        // started working a deep drill `target` (once per job; the work goes on until its JobEnded)
    Man,          // took its post at `target`, a mortar or rocket launcher (once per ManArtillery job; it stays until its JobEnded)
    Cornered,     // a routed raider turned to fight to the death: `message` "walled in" or "caught" (real-time-combat.md)
    TakeCover,    // a working colonist hurt by `target` dropped its job: `message` "fights back" or "runs" (real-time-combat.md)
    Patch,        // patching a bleeding body zone itself (body-health.md): `part` the zone, `message` "patching" (`amount` steps
                  // it takes) or "patched" (`count` 1)
    Alert,        // a fighter's alert state changed (stealth.md): `amount` 0 unaware, 1 suspicious, 2 alerted; `message` why
                  // ("saw", "glimpsed", "heard steps", "heard a shot", "called", "site raised", "calm"...); (x, y) where it
                  // noticed something, if it did
    Callout,      // a fighter shouted to its friends (team-play.md): `amount` the Callout, `message` the words ("suppressing",
                  // "flanking left", "pushing", "falling back", "man down", "enemy down"), `target` whom it is about
};

// One flat struct for every event type; each type uses only the fields named for it.
struct Event {
    EventType type = EventType::ThingSpawned;
    Entity thing = kNoEntity;  // ThingSpawned, ThingDespawned, ThingDestroyed; PawnAction, Job*: the pawn
    DefId def;                 // ThingSpawned, ThingDespawned, ThingDestroyed; Job*: the pawn's def
    CellPos cell;              // ThingSpawned: its cell (for a building, the footprint origin); Job*: the job's cell
    JobType job = JobType::None;  // JobStarted, JobEnded
    uint64_t command = 0;      // CommandFailed: the id Sim::submit returned
    std::string message;       // CommandFailed: why, in plain words; PawnDied: the cause ("blood loss"), and `amount` 0 if it was up, 1 downed and awake, 2 downed and knocked out; JobEnded: how it ended
    PawnAction action = PawnAction::PickUp;  // PawnAction
    Entity target = kNoEntity;               // PawnAction: the thing it was done to; Job*: what the job is about, if any
    // PawnInjured: `def` is the injury's Hediffs def; PawnPartLost: the Hediffs def is MissingBodyPart.
    // `thing` is the pawn, `cell` where it stands, `part` the index of the body part in its Bodies
    // def (depth-first, torso 0), `amount` the hit points of damage dealt to it.
    int part = -1;
    // PawnAte: `thing` the pawn, `def` the food's Things def, `amount` the nutrition gained, `cell`
    // where it stood and `message` "table" (in a chair at a table), "ground" or "bag" (the protagonist ate from its
    // bag on the go, NeedJobs.cpp autoEatFromBag). PawnWokeUp: `thing`
    // the pawn, `target` the bed it slept in or none, `message` "bed" or "ground", `amount` its rest.
    // PawnMoodBand: `thing` the pawn, `message` the new band ("stable", "minor", "major", "extreme"),
    // `amount` its mood.
    // CellMined: `cell` the cell, `def` the rock or ore's Things def, `amount` its hit points. The
    // chunk or ore it left comes as a ThingSpawned. PlantRemoved, PlantHarvested: `cell`, `def` the
    // plant's Things def, `amount` how many items it gave (they come as a ThingSpawned); `message`
    // "felled" (a tree) or "cut" for removed, "picked" for harvested; "broken" for a plant killed by blows, shots or a blast.
    // A tree that falls ("felled", "broken") also has (x, y) the unit vector it falls along (away from the one who cut it,
    // the blow, the shot or the blast), `count` its growth in millionths and, felled, `thing` the pawn: Unreal topples it
    // (docs/design/structure-damage.md "Falling trees"); (0, 0) for anything that doesn't fall. A plant "cut" (or "harvested"
    // away) also has `count` its growth in millionths: Unreal breaks a cut grass or bush up into clippings that fade. PawnAction Mine, Cut, Harvest:
    // `thing` the pawn, `cell` the cell worked on, `def` the pawn's def.
    // RecipeDone: `thing` the pawn, `def` the Recipes def, `target` the work building, `cell` where the
    // pawn stood, `amount` how many products were made, `message` "bill finished" if that was the
    // bill's last run (a "Do X times" bill that reached 0, which is removed), else empty.
    // PowerChanged: `thing` the building (a generator, consumer or battery; not conduits), `def` its
    // def, `cell` its origin, `message` "on" (in a net that works and switched on) or "off".
    // ResearchDone: `thing` the pawn who finished it (none if a dev command did), `message` the Research
    // def's defName, `amount` its cost in points.
    // PawnTended: `thing` the doctor, `target` the patient, `def` the medicine used (none if there was none),
    // `amount` the tend quality (0 to 1.3), `message` "medicine" or "no medicine", "self" if the doctor tended itself.
    // PawnScarred: `thing` the pawn, `def` the Scar or OldWound hediff, `part` the body part, `amount` its severity.
    // PawnSick: `thing` the pawn, `def` the Disease hediff, `part` the wound's body part for an infection (-1 otherwise),
    // `amount` its severity. PawnRecovered: `thing` the pawn, `def` the disease, `part` as above.
    // AnimalTamed, AnimalReleased, AnimalSlaughtered, AnimalStarved: `thing` the animal, `target` the colonist
    // (none for a release or a starving), `cell` where. AnimalTrained: also `message` the trick (Trainable name),
    // `amount` the steps it has now and `part` the steps it needs. AnimalAttemptFailed: `message` "tame" or the
    // trick, `amount` the chance the attempt had.
    // AnimalMated: `thing` the male, `target` the female, `def` their def, `cell` where; `message` "pregnant" (she carries young
    // now) or "fertilized" (a hen's next egg is), else empty. AnimalBorn: `thing` the young animal, `target` its mother (none
    // when it hatched), `amount` the litter size. EggLaid: `thing` the egg item (the stack it joined), `target` the hen, `def` the
    // egg, `message` "fertilized" or empty, `amount` the eggs laid. EggHatched: `thing` the young animal, `def` the egg's def.
    // AnimalGathered: `thing` the animal, `target` the colonist, `def` the product, `amount` how many, `message` "milk" or "wool".
    // TrapSprung: `thing` the trap (it may be gone: an IED always is), `def` its def, `target` the pawn that set it off,
    // `cell` its cell, (x, y, z) where. The hurt come as PawnInjured and the blast as Explosion. TrapRearmed: `thing`,
    // `def`, `cell`. A turret's shots are ShotFired with `thing` the turret and `def` its gun's Things def.
    // FireStarted: `cell`, `amount` its size. FireOut: `cell`, `message` "burnt out" (nothing left) or "beaten" (a colonist put
    // it out); rain and snow end fires as "burnt out". PawnCaughtFire, PawnFireOut: `thing` the pawn, `cell` where it stands.
    // Things the fire destroys come as ThingDestroyed, a plant as PlantRemoved with `message` "burnt".
    // TalentPoint: `thing` the protagonist, `def` its def, `amount` the points it can spend now.
    // ShortCircuit: `thing` the building it happened at, `cell` its origin, `amount` the energy
    // released from the net's batteries, Wd.
    // ItemSpoiled: `thing` the item (it is destroyed right after; forget its id), `def` its def, `cell` where it
    // lay, `message` "rotted" or "weathered". PawnPoisoned: `thing` the pawn, `def` the meal's def, `target` the
    // meal, `cell` where the pawn stands.
    // WeatherChanged: `def` the new Weathers def, `message` its label, `amount` the outdoor temperature.
    // SeasonChanged: `message` the season's name, `amount` its number (0 spring to 3 winter).
    // OutOfFuel: `thing` the building, `def` its Things def, `cell` the cell of its position. Refueled: the same, and
    // `amount` how many items went in. PawnAction Refuel: `thing` the pawn, `target` the building.
    // PawnMentalBreak: `thing` the pawn, `message` the MentalBreaks defName, `amount` its mood.
    // PawnMentalBreakEnded: `thing` the pawn, `message` how it ended, `amount` how many game seconds it lasted.
    // PawnInsulted: `thing` the one insulting, `target` the one insulted. PawnLeftColony: `thing` the pawn (a
    // ThingDestroyed for it and what it took comes with the event), `message` the break. PawnAction Punch:
    // `target` the pawn or thing hit.
    float amount = 0.0f;
    // PawnAction Roll: see there.
    // GrenadeThrown: `thing` the thrower, `def` the grenade's Things def, `target` the grenade entity
    // (it is in the snapshot's projectiles), (x, y, z) where it left the hand, `amount` the steps until
    // it lands. GrenadeLanded: `thing` the grenade entity, `def` its Projectiles def, (x, y, z) where it
    // lies, `amount` the fuse in steps. Explosion: `thing` the grenade entity (none for a dev blast),
    // `target` who threw it, `def` the damage type's DamageTypes def, `amount` the radius, (x, y, z) the
    // centre, `cell` its cell; hurt pawns and destroyed buildings follow as their own events.
    // PawnKnockedDown: `thing` the pawn, `amount` the steps it stays down, (x, y, z) where it landed.
    // ShotFired: `thing` the shooter, `def` its gun's Things def, `target` the projectile, (x, y, z)
    // the muzzle, `amount` how far a charged gun was charged (0 to 1). ProjectileHit: `thing` the projectile (forget its id), `def` its Projectiles def,
    // `hit` what stopped it, `target` the pawn or building hit, `part` the body part hit (index as
    // above), `amount` the damage dealt after armor, (x, y, z) where. Metres, z above sea level.
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    ProjectileHitKind hit = ProjectileHitKind::None;
    // MeleeHit, for its sound (docs/design/sound.md "Melee by material"): `stuff` what the weapon is made of (invalid for
    // fists, teeth or a weapon of no stuff, whose def then says), and what the blow struck when it was not flesh: the
    // parrying weapon, the raised shield, the armour piece that turned it or the building, as `struckDef` and its
    // `struckStuff` (invalid when it has none). A blow into natural rock has `hit` Rock and neither.
    // The same two on a ProjectileHit on a Building (the wall and its stuff), on an Explosion (`struckDef` the projectile
    // or grenade def that burst), and on a PawnAction Cut or Harvest (`struckDef` the plant; `message` "sow" for sowing).
    DefId stuff;
    DefId struckDef;
    DefId struckStuff;
    // MeleeSwing: `thing` the attacker, `target` whom it swings at (none: straight ahead), `def` its
    // melee weapon's Things def (or its own def for fists, teeth...), `message` the tool ("blade",
    // "left fist"), `amount` steps to the hit moment, `cell` where it stands. MeleeHit: the same
    // `thing` and `def`; `target` the pawn struck (or the one aimed at if none was), `hit` Pawn, Armor
    // (deflected), Building or None, `part` and `amount` as for ProjectileHit, (x, y, z) where the
    // strike ended. Health events follow a hit. MeleeSwing `count`: 1 a heavy blow, 2 an execution (sneed 2026-12-01),
    // else 0; MeleeHit `count` 3: the execution's blow (it kills; the head comes off), 4: a critical blow (a riposte, a backstab, a
    // stab at one on the ground) or one that downed or killed whom it struck.
    // RaidArrived: `squad` its id, `message` the Factions def, `count` its pawns, `amount` its raid
    // points, `cell` where it walked in. SquadChanged: `squad`, `message` the new state ("Advance",
    // "Hold", "FallBack", "Rout", or "gave up" for a rout because time ran out), `count` its pawns.
    // AlarmChanged: `message` "on: why" or "off: why". PawnLeftMap: `thing` the pawn, `cell` where
    // it left, `squad` its raid squad.
    uint32_t squad = 0;
    int count = 0;
    // MeleeHit on a guard, a raised shield or armour that turned it ("blocked" or "deflected"): the damage the blow would
    // have done to the body (sneed 2026-11-29: a blocked hit shows the damage it would have done, not "blocked").
    float stopped = 0.0f;
};

COLONY_API const char* eventTypeName(EventType type);
COLONY_API const char* pawnActionName(PawnAction action);
COLONY_API const char* projectileHitKindName(ProjectileHitKind kind);

}  // namespace colony
