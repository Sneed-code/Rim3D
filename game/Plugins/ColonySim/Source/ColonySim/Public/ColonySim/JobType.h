#pragma once

#include "ColonySim/Api.h"

#include <cstdint>

namespace colony {

// What a job is (docs/design/jobs.md). Here rather than in Jobs.h so the snapshot and events can
// name a job without the job system. New job types go at the end: saves store the number.
enum class JobType : uint8_t {
    None,        // no job: the pawn thinks at its next step
    Wait,        // stand still until a game second (idle)
    HaulToCell,  // carry an item to a storage cell
    Ingest,      // fetch food, take it to a chair at a table (or eat where it lies) and eat it
    LayDown,     // go to a bed (or lie on the ground) and sleep
    DeliverResources,  // carry materials to a blueprint or frame (construction.md)
    BuildFrame,        // work on a frame whose materials are all there
    Deconstruct,       // take down a building marked for it
    Mine,          // walk next to a designated rock or ore cell and dig it out (docs/design/mining.md)
    CutPlant,      // walk to a designated plant and cut it down (a tree gives wood)
    HarvestPlant,  // walk to a designated plant and pick what it gives
    DoBill,            // fetch ingredients to a work building, work, make the product (bills.md)
    Recreate,          // walk to a place and play, sit or stroll for a while, for joy (recreation.md)
    Research,          // walk to a research bench and add points to the current project (research.md)
    CleanFilth,        // walk to a cell with filth and clean it, a layer at a time (docs/design/room-stats.md)
    WearApparel,       // walk to clothes lying on the map and put them on, or take off a worn piece (apparel.md)
    StripPawn,         // walk to a downed or dead pawn marked for it and take its clothes and weapon (apparel.md)
    TameAnimal,        // fetch animal food, walk to a marked wild animal, feed it and try to tame it (docs/design/husbandry.md)
    TrainAnimal,       // the same for one training attempt on a tame animal
    SlaughterAnimal,   // walk to a marked tame animal and kill it
    FeedAnimal,        // fetch animal food and carry it to a hungry tame animal
    GatherAnimal,      // walk to a tame animal with full milk or wool and milk or shear it (docs/design/breeding.md)
    SowCrop,           // walk next to a cell of a growing zone and sow the zone's crop (docs/design/farming.md)
    ExtinguishFire,    // walk next to a fire and beat it out (docs/design/fire.md)
    BedRest,           // go to a bed and lie in it until the injuries have healed (docs/design/medicine.md)
    TendPatient,       // fetch medicine, walk to a patient and tend its injuries (docs/design/medicine.md)
    Rescue,            // carry a downed colonist to a bed (docs/design/medicine.md)
    CapturePrisoner,   // carry a downed enemy to a prison bed and make it a prisoner (docs/design/prisoners.md)
    FeedPrisoner,      // fetch food, walk to a hungry prisoner and hand it over
    WardenInteract,    // walk to a prisoner and talk to it: resistance, recruiting or release
    Refuel,            // carry fuel to a building and put it in (fuel.md)
    Hunt,              // walk up to a wild animal marked for the hunt and shoot it dead (docs/design/hunting.md)
    HaulCorpse,        // carry a hunted or slaughtered animal's corpse to a stockpile (docs/design/hunting.md)
    Butcher,           // carry a corpse to a butcher table and cut it up into meat and leather (docs/design/hunting.md)
    RearmTrap,         // walk next to a sprung trap and set it again (docs/design/defense.md)
    SeekShelter,       // walk to a place with a safe temperature and stay a while (docs/design/temperature.md)
    Operate,           // fetch the part to fit and a medicine, walk to a patient in bed and do a planned operation (docs/design/surgery.md)
    Party,             // walk to a party spot and stay for the party, gaining joy (docs/design/social.md)
    StandBy,           // a Medic or Firefighter on duty walks to its place behind the line and waits (docs/design/field-care.md)
    DeepWork,          // work a ground-penetrating scanner until it finds a deposit, or a deep drill for one portion (docs/design/deep-mining.md)
    RepairGear,        // carry a marked piece of gear to a bench and mend it, or fit an upgrade part to a gun (repair.md)
    SeekWarmth,        // walk to a warm room and stay until the cold has let go of the pawn (docs/design/temperature.md)
    EquipWeapon,       // walk to a weapon lying on the map and pick it up (docs/design/weapons.md)
    FeedPatient,       // fetch food, walk to a hungry downed colonist and feed it (docs/design/medicine.md)
    MendWorn,          // walk to a tailor bench and mend a piece of one's own clothes while wearing it (apparel-durability.md)
    ManArtillery,      // walk beside a mortar or rocket launcher and man it until ordered off (docs/design/artillery.md)
    LoadPod,           // carry a stack the player named into a transport pod (docs/design/transport-pods.md)
    RemoveFloor,       // walk next to a cell marked to have its floor taken up and take it up (docs/design/build-menu.md)
    Earthworks,        // walk to ground planned flat and dig or fill it (docs/design/earthworks.md)
    WindowWork,        // walk next to a wall marked for a window and cut it, glaze it or fill it in (docs/design/windows.md)
    RepairBuilding,    // walk beside a damaged building and put its hit points back (docs/design/construction.md "Repair")
    MoveBuilding,      // uninstall a building the player is moving, walk to its new place and install it there ("Moving")
    AffectRoof,        // walk to a cell in a roof area and build the roof over it, or take it off (docs/design/roofs.md "Roof areas")
    RepairLimb,        // walk to a colonist (or stay, for one's own) and mend its damaged artificial limb (docs/design/artificial-limbs.md)
    UprightBuilding,   // walk beside a knocked-over building marked Upright and stand it up (docs/design/solids.md)
    ButcherField,      // walk up to a dead animal and cut it up where it lies, meat and leather into the bag (docs/design/hunting.md)
    UnloadBag,         // take meat or leather out of the bag and put it in a stockpile (docs/design/hunting.md)
    UseFacility,       // walk to a pod, supercharger, scanner or lectern and use it (docs/design/facilities.md)
    CarryToFacility,   // carry a body to a grave or cage, or a downed person to a pod (docs/design/facilities.md)
    GraveWork,         // fill a grave in, dig it up, or light a pyre (docs/design/burials.md)
    Funeral,           // stand at a graveside while the funeral lasts (docs/design/burials.md)
    Special,           // use a resonance or binder item, raise or mend a machine, meditate (SpecialWork.h; Job::bill says which)
    GoOver,            // go over to a place between the ground and a floating top: home, or up to fetch somebody (docs/design/sky-rocks.md)
    StringWire,        // fetch copper, fasten a hanging wire at one end and pull it tight at the other (docs/design/power-wires.md)
    WireWork,          // mend, finish or take down a hanging wire
    Fish,              // fish from a bank or a jetty, or empty a fish trap or a set net (docs/design/fishing.md)
    CrewBoat,          // walk to a boat and take it out fishing (docs/design/boats.md)
    LoadBoat,          // carry goods the player named into a boat's hold
    LayTable,          // carry meals or drink to the table of a gathering (docs/design/gatherings.md)
    HangBunting,       // put up one of its poles
    Attend,            // walk to somebody and look after them for a while (docs/design/concubines.md "The role")
    FillPool,          // carry water by hand from a river or lake to a pool (docs/design/pools.md)
    TownChore,         // one of a town's people at something of their own: the anvil, the doorstep, a talk (docs/design/town-ai.md)
    LayEgg,            // squat by the bed and lay an egg (docs/design/egg-laying.md)
    FollowPlayer,      // goes along with the player's character (docs/design/party.md): walks to where it belongs, stands there
    Shackled,          // a prisoner walks to the wall shackles or frame of its cell and hangs in them (docs/design/captives.md)
    Last = Shackled  // the newest (saves and defs check against it): move it when one is added
};

COLONY_API const char* jobTypeName(JobType type);

}  // namespace colony
