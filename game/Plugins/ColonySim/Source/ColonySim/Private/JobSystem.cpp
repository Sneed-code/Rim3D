#include "ColonySim/GlideWay.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Outland.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Areas.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Crafting.h"
#include "ColonySim/Defs.h"
#include "ColonySim/FieldCare.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Social.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wires.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Pools.h"
#include "ColonySim/TownLife.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Traits.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <utility>

namespace colony {

namespace {

constexpr float kJobsFireHeatC = 20.0f;    // a room this much hotter than outside was heated by a fire (ours, as in NeedJobs.cpp)
constexpr float kJobsDeadlyHeatC = 80.0f;  // this far past the safe range is deadly (RimWorld's Region.DangerFor)

// Names are prefixed because Unreal's unity builds merge .cpp files together.

// The steps of each job type (RimWorld's toils), run in order. A step that ends at once lets the
// next one start in the same game second.
enum class JobStepKind : uint8_t {
    Wait,
    GotoThing,
    PickUp,
    CarryToCell,  // walk to the job's cell, carrying
    Place,
    WalkToSpot,
    Eat,
    Lie,
    Rise,         // sit up in bed and get out of it (NeedJobs.cpp)
    GotoCell,     // walk to the job's cell
    Deliver,
    BuildWork,
    DeconstructWork,
    GotoTouch,   // walk to a cell beside the job's rock
    MineWork,
    PlantWork,
    DepositIngredient,
    BillWork,
    BillFinish,
    Play,  // recreation: stay for the activity's time (RecreationJobs.cpp)
    DeepWork,      // scanner or drill: one second of work (DeepJobs.cpp)
    ResearchWork,  // research: add points to the current project (ResearchJobs.cpp)
    CleanWork,
    TendMedicine,      // medicine jobs (MedicineJobs.cpp)
    TendPickUp,
    TendGotoPatient,
    TendWork,
    LiftPawn,
    CarryPawn,
    LayPawn,
    BedRestLie,
    ApparelGoto,  // walk to the clothes (none to take off a worn piece)
    ApparelWork,  // put on or take off
    StripWork,    // take the clothes and weapon off a downed or dead pawn
    ApproachAnimal,  // walk up to the job's animal (HusbandryJobs.cpp)
    HandleWork,      // tame, train, kill or feed it, standing beside it
    ExtinguishWork,  // beat the fire in the job's cell out (FireJobs.cpp)
    ApproachPrisoner,  // walk up to the job's prisoner (`site`) (PrisonerJobs.cpp)
    FeedWork,          // hand the carried food over
    ChatWork,          // talk to it
    AttendInvite,      // ask them along to a seat, or pick a chair of her own (AttendantJobs.cpp)
    AttendWork,        // look after somebody (the concubine role)
    RefuelWork,
    GearWork,          // mend the carried gear or fit a part to it, beside the bench (GearJobs.cpp)
    HuntWork,       // walk up to the job's animal and shoot it dead (HuntJobs.cpp)
    DropCorpse,     // put the carried corpse down in the job's cell
    ButcherWork,    // cut the corpse up at the butcher table
    RearmWork,      // set the job's sprung trap again (DefenseJobs.cpp)
    RepairWork,     // put a building's hit points back (RepairJobs.cpp)
    UninstallWork,  // take a building up to move it (RepairJobs.cpp)
    InstallWork,    // put the moved building down in its new place
    ButcherFinish,  // the meat and leather appear and the corpse is gone
    OperateGoto,     // operations (SurgeryJobs.cpp)
    OperatePickUp,
    OperateDeposit,
    OperateWork,
    OperateFinish,
    FollowWork,     // walk along with the player and stand by him (FollowJobs.cpp)
    PartyWork,      // stand at the party spot until it ends, gaining joy (PartyJobs.cpp)
    WarmWait,       // stay put in a warm room until the cold has let go (NeedJobs.cpp)
    ManWork,        // stand beside the gun while it is manned (ArtilleryJobs.cpp)
    LoadPodWork,    // put the carried stack into the pod (PodJobs.cpp)
    RemoveFloorWork,  // take the floor on the job's cell up (GatherJobs.cpp)
    EarthWork,        // dig or fill the job's cell (EarthJobs.cpp)
    WindowWork,       // cut, glaze or fill in the window of the wall in the job's cell (GatherJobs.cpp)
    RoofWork,         // build the roof over the job's cell or take it off (RoofJobs.cpp)
    LimbRepairWork,   // mend the patient's artificial limb (MedicineJobs.cpp, artificial-limbs.md)
    FieldButcherWork,   // cut the corpse up where it lies (HuntJobs.cpp, hunting.md "Butchering in the field")
    FieldButcherFinish, // the meat and leather go into the bag (what doesn't fit drops) and the corpse is gone
    UnloadTake,         // take the job's stack out of the bag into the hands (HuntJobs.cpp)
    UprightWork,      // stand the knocked-over building up (RepairJobs.cpp, solids.md)
    FacilityUse,      // step in, or use the building beside it (FacilityJobs.cpp)
    FacilityPut,      // put the carried body or person in
    GraveDig,         // fill the grave in, dig it up or light the pyre (BurialJobs.cpp)
    FuneralStand,     // stand at the graveside
    WireAtEnd,        // up a wire's end, fasten it, down again (WireJobs.cpp)
    WireGoTo,         // to its other end, paying it out
    FishWork,         // line in the water, or the trap up and emptied (WaterJobs.cpp)
    BoardBoat,        // into the boat and off
    StowInBoat,       // the carried stack into the hold
    LayTableWork,     // set the carried food on the table of a gathering (GatherPrepJobs.cpp)
    HangBuntingWork,  // put a pole of bunting up
    PoolScoop,        // fill the buckets at the bank (PoolJobs.cpp, pools.md)
    PoolCarry,        // to the pool's edge with them
    PoolPour,         // and empty them into it
    EggWork,          // off with the trousers, squat, and an egg (EggLaying.cpp)
    ChoreWork,        // a town's people at a chore of theirs (TownLife.cpp)
    SpecialStep       // use the item, raise or mend the machine, meditate (SpecialWork.cpp)
};

constexpr JobStepKind kJobsWaitSteps[] = {JobStepKind::Wait};
constexpr JobStepKind kJobsSeekWarmthSteps[] = {JobStepKind::WalkToSpot, JobStepKind::WarmWait};
constexpr JobStepKind kJobsEquipSteps[] = {JobStepKind::ApparelGoto, JobStepKind::ApparelWork};
constexpr JobStepKind kJobsHaulSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                          JobStepKind::Place};
constexpr JobStepKind kJobsIngestSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::WalkToSpot,
                                            JobStepKind::Eat};
constexpr JobStepKind kJobsLayDownSteps[] = {JobStepKind::WalkToSpot, JobStepKind::Lie, JobStepKind::Rise};
constexpr JobStepKind kJobsShelterSteps[] = {JobStepKind::GotoCell, JobStepKind::Wait};
constexpr JobStepKind kJobsMineSteps[] = {JobStepKind::GotoTouch, JobStepKind::MineWork};
constexpr JobStepKind kJobsPlantSteps[] = {JobStepKind::GotoTouch, JobStepKind::PlantWork};
constexpr JobStepKind kJobsRemoveFloorSteps[] = {JobStepKind::GotoTouch, JobStepKind::RemoveFloorWork};
constexpr JobStepKind kJobsEarthworksSteps[] = {JobStepKind::GotoTouch, JobStepKind::EarthWork};
constexpr JobStepKind kJobsWindowSteps[] = {JobStepKind::GotoTouch, JobStepKind::WindowWork};
constexpr JobStepKind kJobsRoofSteps[] = {JobStepKind::GotoTouch, JobStepKind::RoofWork};
constexpr JobStepKind kJobsRepairLimbSteps[] = {JobStepKind::TendGotoPatient, JobStepKind::LimbRepairWork};
constexpr JobStepKind kJobsCleanSteps[] = {JobStepKind::GotoCell, JobStepKind::CleanWork};
constexpr uint8_t kJobsHaulPickUpStep = 1;
constexpr uint8_t kJobsHaulCarryStep = 2;
constexpr JobStepKind kJobsDeliverSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                             JobStepKind::Deliver};
constexpr uint8_t kJobsDeliverPickUpStep = 1;
constexpr JobStepKind kJobsBuildSteps[] = {JobStepKind::GotoCell, JobStepKind::BuildWork};
constexpr JobStepKind kJobsDeconstructSteps[] = {JobStepKind::GotoCell, JobStepKind::DeconstructWork};
constexpr JobStepKind kJobsDoBillSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                            JobStepKind::DepositIngredient, JobStepKind::BillWork,
                                            JobStepKind::BillFinish};
static_assert(kDoBillPickUpStep == 1 && kDoBillDepositStep == 3, "the DoBill steps moved");
constexpr JobStepKind kJobsRecreateSteps[] = {JobStepKind::WalkToSpot, JobStepKind::Play};
constexpr JobStepKind kJobsResearchSteps[] = {JobStepKind::GotoCell, JobStepKind::ResearchWork};
constexpr JobStepKind kJobsDeepSteps[] = {JobStepKind::GotoCell, JobStepKind::DeepWork};
constexpr JobStepKind kJobsShackledSteps[] = {JobStepKind::WalkToSpot, JobStepKind::Wait};
constexpr JobStepKind kJobsBedRestSteps[] = {JobStepKind::WalkToSpot, JobStepKind::BedRestLie};
constexpr JobStepKind kJobsTendSteps[] = {JobStepKind::TendMedicine, JobStepKind::TendPickUp, JobStepKind::TendGotoPatient,
                                          JobStepKind::TendWork};
constexpr JobStepKind kJobsRescueSteps[] = {JobStepKind::TendGotoPatient, JobStepKind::LiftPawn, JobStepKind::CarryPawn,
                                            JobStepKind::LayPawn};

// Work types with a natural priority from here up are the emergency ones (firefight, patient, doctor, bed rest): at one
// priority level their scanners are asked before the others, whatever the distance (RimWorld asks work types in
// order; the rest of ours go nearest first). Ours.
constexpr int kJobsUrgentWorkFrom = 1100;
constexpr JobStepKind kJobsWearSteps[] = {JobStepKind::ApparelGoto, JobStepKind::ApparelWork};
constexpr JobStepKind kJobsStripSteps[] = {JobStepKind::GotoThing, JobStepKind::StripWork};
constexpr JobStepKind kJobsHandleFoodSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::ApproachAnimal,
                                                JobStepKind::HandleWork};
constexpr JobStepKind kJobsHandleSteps[] = {JobStepKind::ApproachAnimal, JobStepKind::HandleWork};
constexpr JobStepKind kJobsExtinguishSteps[] = {JobStepKind::GotoTouch, JobStepKind::ExtinguishWork};
constexpr JobStepKind kJobsRearmSteps[] = {JobStepKind::GotoTouch, JobStepKind::RearmWork};
constexpr JobStepKind kJobsRepairSteps[] = {JobStepKind::GotoCell, JobStepKind::RepairWork};
constexpr JobStepKind kJobsUprightSteps[] = {JobStepKind::GotoCell, JobStepKind::UprightWork};
constexpr JobStepKind kJobsMoveSteps[] = {JobStepKind::GotoCell, JobStepKind::UninstallWork, JobStepKind::GotoCell, JobStepKind::InstallWork};
constexpr JobStepKind kJobsFeedPrisonerSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::ApproachPrisoner,
                                                  JobStepKind::FeedWork};
constexpr JobStepKind kJobsChatSteps[] = {JobStepKind::ApproachPrisoner, JobStepKind::ChatWork};
constexpr JobStepKind kJobsAttendSteps[] = {JobStepKind::ApproachPrisoner, JobStepKind::AttendInvite, JobStepKind::GotoCell,
                                            JobStepKind::AttendWork};
constexpr JobStepKind kJobsStandBySteps[] = {JobStepKind::WalkToSpot, JobStepKind::Wait};
constexpr JobStepKind kJobsManSteps[] = {JobStepKind::GotoCell, JobStepKind::ManWork};
static_assert(kManArtilleryPostStep == 1, "the ManArtillery steps moved");
constexpr JobStepKind kJobsRefuelSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                            JobStepKind::RefuelWork};
static_assert(kRefuelPickUpStep == 1, "the Refuel steps moved");
constexpr JobStepKind kJobsLoadPodSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                             JobStepKind::LoadPodWork};
static_assert(kLoadPodPickUpStep == 1, "the LoadPod steps moved");
constexpr JobStepKind kJobsGearSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                          JobStepKind::GearWork};
static_assert(kGearPickUpStep == 1, "the RepairGear steps moved");
constexpr JobStepKind kJobsMendWornSteps[] = {JobStepKind::WalkToSpot, JobStepKind::GearWork};
constexpr JobStepKind kJobsFollowSteps[] = {JobStepKind::FollowWork};
constexpr JobStepKind kJobsPartySteps[] = {JobStepKind::WalkToSpot, JobStepKind::PartyWork};
constexpr JobStepKind kJobsHuntSteps[] = {JobStepKind::HuntWork};
constexpr JobStepKind kJobsHaulCorpseSteps[] = {JobStepKind::TendGotoPatient, JobStepKind::LiftPawn, JobStepKind::CarryPawn,
                                                JobStepKind::DropCorpse};
constexpr JobStepKind kJobsGoOverSteps[] = {JobStepKind::GotoCell};
constexpr JobStepKind kJobsSpecialSteps[] = {JobStepKind::GotoCell, JobStepKind::SpecialStep};
constexpr JobStepKind kJobsUseFacilitySteps[] = {JobStepKind::GotoCell, JobStepKind::FacilityUse};
constexpr JobStepKind kJobsStringWireSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                                JobStepKind::WireAtEnd, JobStepKind::WireGoTo, JobStepKind::WireAtEnd};
static_assert(kWireFirstEndStep == 3, "the StringWire steps moved");
constexpr JobStepKind kJobsFillPoolSteps[] = {JobStepKind::GotoCell, JobStepKind::PoolScoop, JobStepKind::PoolCarry, JobStepKind::PoolPour};
constexpr JobStepKind kJobsTownChoreSteps[] = {JobStepKind::WalkToSpot, JobStepKind::ChoreWork};
constexpr JobStepKind kJobsLayEggSteps[] = {JobStepKind::WalkToSpot, JobStepKind::EggWork};
constexpr JobStepKind kJobsWireWorkSteps[] = {JobStepKind::GotoCell, JobStepKind::WireAtEnd, JobStepKind::WireGoTo, JobStepKind::WireAtEnd};
constexpr JobStepKind kJobsFishSteps[] = {JobStepKind::GotoCell, JobStepKind::FishWork};
constexpr JobStepKind kJobsCrewBoatSteps[] = {JobStepKind::GotoCell, JobStepKind::BoardBoat};
constexpr JobStepKind kJobsLoadBoatSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                              JobStepKind::StowInBoat};
static_assert(kLoadBoatPickUpStep == 1, "the LoadBoat steps moved");
constexpr JobStepKind kJobsGraveWorkSteps[] = {JobStepKind::GotoCell, JobStepKind::GraveDig};
constexpr JobStepKind kJobsLayTableSteps[] = {JobStepKind::GotoThing, JobStepKind::PickUp, JobStepKind::CarryToCell,
                                              JobStepKind::LayTableWork};
constexpr JobStepKind kJobsHangBuntingSteps[] = {JobStepKind::GotoCell, JobStepKind::HangBuntingWork};
constexpr JobStepKind kJobsFuneralSteps[] = {JobStepKind::WalkToSpot, JobStepKind::FuneralStand};
constexpr JobStepKind kJobsCarryToFacilitySteps[] = {JobStepKind::TendGotoPatient, JobStepKind::LiftPawn, JobStepKind::CarryPawn,
                                                     JobStepKind::FacilityPut};
constexpr JobStepKind kJobsButcherFieldSteps[] = {JobStepKind::TendGotoPatient, JobStepKind::FieldButcherWork,
                                                  JobStepKind::FieldButcherFinish};
// Two take steps so the carry is at kJobsHaulCarryStep, where retargetStorage sends a stack that no longer fits.
constexpr JobStepKind kJobsUnloadBagSteps[] = {JobStepKind::UnloadTake, JobStepKind::UnloadTake, JobStepKind::CarryToCell,
                                               JobStepKind::Place};
constexpr JobStepKind kJobsButcherSteps[] = {JobStepKind::TendGotoPatient, JobStepKind::LiftPawn, JobStepKind::CarryPawn,
                                             JobStepKind::ButcherWork, JobStepKind::ButcherFinish};
constexpr JobStepKind kJobsOperateSteps[] = {JobStepKind::OperateGoto,    JobStepKind::OperatePickUp, JobStepKind::CarryToCell,
                                             JobStepKind::OperateDeposit, JobStepKind::OperateWork,   JobStepKind::OperateFinish};
static_assert(kOperatePickUpStep == 1 && kOperateDepositStep == 3, "the Operate steps moved");

// The most steps one pawn's job may run in one game second (guards against a loop of steps that
// all end at once).
constexpr int kJobsStepsPerTick = 8;
// How far from a pawn it looks for a free cell to put down what it carries, in cells.
constexpr int kJobsDropRadius = 6;

// Fallbacks when data/defs has no JobRules def (the test defs). The same values as JobRules.
constexpr double kJobsIdleSeconds = 60.0;
constexpr double kJobsAvoidSeconds = 600.0;
constexpr int kJobsMaxRepaths = 5;
// RimWorld's base carrying capacity, for pawn defs without `stats.carryingCapacity`.
constexpr double kJobsCarryingCapacity = 75.0;
// Walking speed lost at a full load (ours; RimWorld has none for carried items).
constexpr double kJobsCarrySlowdown = 0.25;

struct JobsSteps {
    const JobStepKind* steps;
    int count;
};

JobsSteps jobsStepsOf(JobType type) {
    switch (type) {
        case JobType::None: return {nullptr, 0};
        case JobType::Wait: return {kJobsWaitSteps, static_cast<int>(std::size(kJobsWaitSteps))};
        case JobType::HaulToCell: return {kJobsHaulSteps, static_cast<int>(std::size(kJobsHaulSteps))};
        case JobType::Ingest: return {kJobsIngestSteps, static_cast<int>(std::size(kJobsIngestSteps))};
        case JobType::LayDown: return {kJobsLayDownSteps, static_cast<int>(std::size(kJobsLayDownSteps))};
        case JobType::DeliverResources: return {kJobsDeliverSteps, static_cast<int>(std::size(kJobsDeliverSteps))};
        case JobType::BuildFrame: return {kJobsBuildSteps, static_cast<int>(std::size(kJobsBuildSteps))};
        case JobType::Deconstruct: return {kJobsDeconstructSteps, static_cast<int>(std::size(kJobsDeconstructSteps))};
        case JobType::Mine: return {kJobsMineSteps, static_cast<int>(std::size(kJobsMineSteps))};
        case JobType::RemoveFloor: return {kJobsRemoveFloorSteps, static_cast<int>(std::size(kJobsRemoveFloorSteps))};
        case JobType::Earthworks: return {kJobsEarthworksSteps, static_cast<int>(std::size(kJobsEarthworksSteps))};
        case JobType::WindowWork: return {kJobsWindowSteps, static_cast<int>(std::size(kJobsWindowSteps))};
        case JobType::RepairLimb: return {kJobsRepairLimbSteps, static_cast<int>(std::size(kJobsRepairLimbSteps))};
        case JobType::CutPlant:
        case JobType::SowCrop:
        case JobType::HarvestPlant: return {kJobsPlantSteps, static_cast<int>(std::size(kJobsPlantSteps))};
        case JobType::DoBill: return {kJobsDoBillSteps, static_cast<int>(std::size(kJobsDoBillSteps))};
        case JobType::Recreate: return {kJobsRecreateSteps, static_cast<int>(std::size(kJobsRecreateSteps))};
        case JobType::SeekWarmth: return {kJobsSeekWarmthSteps, static_cast<int>(std::size(kJobsSeekWarmthSteps))};
        case JobType::EquipWeapon: return {kJobsEquipSteps, static_cast<int>(std::size(kJobsEquipSteps))};
        case JobType::Research: return {kJobsResearchSteps, static_cast<int>(std::size(kJobsResearchSteps))};
        case JobType::CleanFilth: return {kJobsCleanSteps, static_cast<int>(std::size(kJobsCleanSteps))};
        case JobType::Shackled: return {kJobsShackledSteps, static_cast<int>(std::size(kJobsShackledSteps))};
        case JobType::BedRest: return {kJobsBedRestSteps, static_cast<int>(std::size(kJobsBedRestSteps))};
        case JobType::TendPatient: return {kJobsTendSteps, static_cast<int>(std::size(kJobsTendSteps))};
        case JobType::Rescue: return {kJobsRescueSteps, static_cast<int>(std::size(kJobsRescueSteps))};
        case JobType::WearApparel: return {kJobsWearSteps, static_cast<int>(std::size(kJobsWearSteps))};
        case JobType::StripPawn: return {kJobsStripSteps, static_cast<int>(std::size(kJobsStripSteps))};
        case JobType::TameAnimal:
        case JobType::TrainAnimal:
        case JobType::FeedAnimal: return {kJobsHandleFoodSteps, static_cast<int>(std::size(kJobsHandleFoodSteps))};
        case JobType::SlaughterAnimal:
        case JobType::GatherAnimal: return {kJobsHandleSteps, static_cast<int>(std::size(kJobsHandleSteps))};
        case JobType::ExtinguishFire: return {kJobsExtinguishSteps, static_cast<int>(std::size(kJobsExtinguishSteps))};
        case JobType::CapturePrisoner: return {kJobsRescueSteps, static_cast<int>(std::size(kJobsRescueSteps))};
        case JobType::FeedPatient:
        case JobType::FeedPrisoner: return {kJobsFeedPrisonerSteps, static_cast<int>(std::size(kJobsFeedPrisonerSteps))};
        case JobType::WardenInteract: return {kJobsChatSteps, static_cast<int>(std::size(kJobsChatSteps))};
        case JobType::Attend: return {kJobsAttendSteps, static_cast<int>(std::size(kJobsAttendSteps))};
        case JobType::StandBy: return {kJobsStandBySteps, static_cast<int>(std::size(kJobsStandBySteps))};
        case JobType::Refuel: return {kJobsRefuelSteps, static_cast<int>(std::size(kJobsRefuelSteps))};
        case JobType::LoadPod: return {kJobsLoadPodSteps, static_cast<int>(std::size(kJobsLoadPodSteps))};
        case JobType::RepairGear: return {kJobsGearSteps, static_cast<int>(std::size(kJobsGearSteps))};
        case JobType::MendWorn: return {kJobsMendWornSteps, static_cast<int>(std::size(kJobsMendWornSteps))};
        case JobType::Hunt: return {kJobsHuntSteps, static_cast<int>(std::size(kJobsHuntSteps))};
        case JobType::HaulCorpse: return {kJobsHaulCorpseSteps, static_cast<int>(std::size(kJobsHaulCorpseSteps))};
        case JobType::Special: return {kJobsSpecialSteps, static_cast<int>(std::size(kJobsSpecialSteps))};
        case JobType::GoOver: return {kJobsGoOverSteps, static_cast<int>(std::size(kJobsGoOverSteps))};
        case JobType::UseFacility: return {kJobsUseFacilitySteps, static_cast<int>(std::size(kJobsUseFacilitySteps))};
        case JobType::StringWire: return {kJobsStringWireSteps, static_cast<int>(std::size(kJobsStringWireSteps))};
        case JobType::FillPool: return {kJobsFillPoolSteps, static_cast<int>(std::size(kJobsFillPoolSteps))};
        case JobType::TownChore: return {kJobsTownChoreSteps, static_cast<int>(std::size(kJobsTownChoreSteps))};
        case JobType::FollowPlayer: return {kJobsFollowSteps, static_cast<int>(std::size(kJobsFollowSteps))};
        case JobType::LayEgg: return {kJobsLayEggSteps, static_cast<int>(std::size(kJobsLayEggSteps))};
        case JobType::WireWork: return {kJobsWireWorkSteps, static_cast<int>(std::size(kJobsWireWorkSteps))};
        case JobType::Fish: return {kJobsFishSteps, static_cast<int>(std::size(kJobsFishSteps))};
        case JobType::CrewBoat: return {kJobsCrewBoatSteps, static_cast<int>(std::size(kJobsCrewBoatSteps))};
        case JobType::LoadBoat: return {kJobsLoadBoatSteps, static_cast<int>(std::size(kJobsLoadBoatSteps))};
        case JobType::LayTable: return {kJobsLayTableSteps, static_cast<int>(std::size(kJobsLayTableSteps))};
        case JobType::HangBunting: return {kJobsHangBuntingSteps, static_cast<int>(std::size(kJobsHangBuntingSteps))};
        case JobType::GraveWork: return {kJobsGraveWorkSteps, static_cast<int>(std::size(kJobsGraveWorkSteps))};
        case JobType::Funeral: return {kJobsFuneralSteps, static_cast<int>(std::size(kJobsFuneralSteps))};
        case JobType::CarryToFacility: return {kJobsCarryToFacilitySteps, static_cast<int>(std::size(kJobsCarryToFacilitySteps))};
        case JobType::Butcher: return {kJobsButcherSteps, static_cast<int>(std::size(kJobsButcherSteps))};
        case JobType::ButcherField: return {kJobsButcherFieldSteps, static_cast<int>(std::size(kJobsButcherFieldSteps))};
        case JobType::UnloadBag: return {kJobsUnloadBagSteps, static_cast<int>(std::size(kJobsUnloadBagSteps))};
        case JobType::RearmTrap: return {kJobsRearmSteps, static_cast<int>(std::size(kJobsRearmSteps))};
        case JobType::RepairBuilding: return {kJobsRepairSteps, static_cast<int>(std::size(kJobsRepairSteps))};
        case JobType::UprightBuilding: return {kJobsUprightSteps, static_cast<int>(std::size(kJobsUprightSteps))};
        case JobType::MoveBuilding: return {kJobsMoveSteps, static_cast<int>(std::size(kJobsMoveSteps))};
        case JobType::AffectRoof: return {kJobsRoofSteps, static_cast<int>(std::size(kJobsRoofSteps))};
        case JobType::Party: return {kJobsPartySteps, static_cast<int>(std::size(kJobsPartySteps))};
        case JobType::SeekShelter: return {kJobsShelterSteps, static_cast<int>(std::size(kJobsShelterSteps))};
        case JobType::Operate: return {kJobsOperateSteps, static_cast<int>(std::size(kJobsOperateSteps))};
        case JobType::DeepWork: return {kJobsDeepSteps, static_cast<int>(std::size(kJobsDeepSteps))};
        case JobType::ManArtillery: return {kJobsManSteps, static_cast<int>(std::size(kJobsManSteps))};
    }
    return {nullptr, 0};
}

// Job steps the pawn does standing still, in its working cell: nobody may push it out of it.
bool jobHoldsStill(const Job& job) {
    const JobsSteps steps = jobsStepsOf(job.type);
    if (job.type == JobType::None || job.step >= steps.count) {
        return false;
    }
    switch (steps.steps[job.step]) {
        case JobStepKind::BuildWork:
        case JobStepKind::DeconstructWork:
        case JobStepKind::MineWork:
        case JobStepKind::RemoveFloorWork:
        case JobStepKind::EarthWork:
        case JobStepKind::WindowWork:
        case JobStepKind::RoofWork:
        case JobStepKind::LimbRepairWork:
        case JobStepKind::PlantWork:
        case JobStepKind::BillWork:
        case JobStepKind::ResearchWork:
        case JobStepKind::DeepWork:
        case JobStepKind::ManWork:
        case JobStepKind::CleanWork:
        case JobStepKind::ApparelWork:
        case JobStepKind::StripWork:
        case JobStepKind::HandleWork:
        case JobStepKind::FeedWork:
        case JobStepKind::ChatWork:
        case JobStepKind::AttendWork:
        case JobStepKind::RefuelWork:
        case JobStepKind::GearWork:
        case JobStepKind::ButcherWork:
        case JobStepKind::FieldButcherWork:
        case JobStepKind::RearmWork:
        case JobStepKind::RepairWork:
        case JobStepKind::UprightWork:
        case JobStepKind::UninstallWork:
        case JobStepKind::InstallWork:
        case JobStepKind::GraveDig:
        case JobStepKind::LayTableWork:
        case JobStepKind::HangBuntingWork:
        case JobStepKind::WireAtEnd:
        case JobStepKind::FishWork:
        case JobStepKind::StowInBoat:
        case JobStepKind::ChoreWork:
        case JobStepKind::EggWork:
        case JobStepKind::PoolScoop:
        case JobStepKind::PoolPour:
        case JobStepKind::FuneralStand:
        case JobStepKind::PartyWork:
        case JobStepKind::SpecialStep:
        case JobStepKind::OperateWork:
        case JobStepKind::Eat:
        case JobStepKind::Lie:
        case JobStepKind::Rise:
        case JobStepKind::BedRestLie:
        case JobStepKind::WarmWait:
        case JobStepKind::TendWork:
            return true;
        case JobStepKind::Play:
            return job.count == 0;  // a stroll walks about
        default:
            return false;
    }
}

void jobsStartWalk(const Map& map, const Position& pos, Mover& mover) {
    std::vector<CellPos> route = std::move(mover.path);
    smoothPath(map, pos.x, pos.y, route, pos.level);
    mover.walkTo(pos.x, pos.y, std::move(route));
}

float jobsDistSq(CellPos a, CellPos b) {
    return levelDistSq(static_cast<float>(a.x - b.x), static_cast<float>(a.y - b.y), a.level - b.level);
}

// Candidates nearest first; ties by Work tab column, scanner, then target.
bool jobsCandidateAfter(const WorkCandidate& a, const WorkCandidate& b) {
    if (a.distSq != b.distSq) return a.distSq > b.distSq;
    if (a.workType != b.workType) return a.workType > b.workType;
    if (a.giver != b.giver) return a.giver > b.giver;
    const uint32_t ta = entt::to_integral(a.target.thing);
    const uint32_t tb = entt::to_integral(b.target.thing);
    if (ta != tb) return ta > tb;
    if (a.target.cell.y != b.target.cell.y) return a.target.cell.y > b.target.cell.y;
    return a.target.cell.x > b.target.cell.x;
}

// The work a pawn does by lying down: it needs no hands.
bool jobsPatientWork(const std::string& workType) { return workType == "Patient" || workType == "PatientBedRest"; }

}  // namespace

bool JobSystem::atItsPlace(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
    if (worker == nullptr || worker->job.walk == 1) {
        return false;
    }
    const Job& job = worker->job;
    const JobsSteps steps = jobsStepsOf(job.type);
    return jobHoldsStill(job) || (job.step < steps.count && steps.steps[job.step] == JobStepKind::ExtinguishWork);
}

const char* jobTypeName(JobType type) {
    switch (type) {
        case JobType::None: return "None";
        case JobType::Wait: return "Wait";
        case JobType::HaulToCell: return "HaulToCell";
        case JobType::Ingest: return "Ingest";
        case JobType::LayDown: return "LayDown";
        case JobType::DeliverResources: return "DeliverResources";
        case JobType::BuildFrame: return "BuildFrame";
        case JobType::Deconstruct: return "Deconstruct";
        case JobType::Mine: return "Mine";
        case JobType::RemoveFloor: return "RemoveFloor";
        case JobType::Earthworks: return "Earthworks";
        case JobType::WindowWork: return "WindowWork";
        case JobType::RepairBuilding: return "RepairBuilding";
        case JobType::UprightBuilding: return "UprightBuilding";
        case JobType::MoveBuilding: return "MoveBuilding";
        case JobType::AffectRoof: return "AffectRoof";
        case JobType::RepairLimb: return "RepairLimb";
        case JobType::ButcherField: return "ButcherField";
        case JobType::UnloadBag: return "UnloadBag";
        case JobType::UseFacility: return "UseFacility";
        case JobType::Special: return "Special";
        case JobType::GoOver: return "GoOver";
        case JobType::CarryToFacility: return "CarryToFacility";
        case JobType::GraveWork: return "GraveWork";
        case JobType::LayTable: return "LayTable";
        case JobType::HangBunting: return "HangBunting";
        case JobType::StringWire: return "StringWire";
        case JobType::WireWork: return "WireWork";
        case JobType::Fish: return "Fish";
        case JobType::CrewBoat: return "CrewBoat";
        case JobType::LoadBoat: return "LoadBoat";
        case JobType::FillPool: return "FillPool";
        case JobType::Funeral: return "Funeral";
        case JobType::CutPlant: return "CutPlant";
        case JobType::HarvestPlant: return "HarvestPlant";
        case JobType::DoBill: return "DoBill";
        case JobType::Recreate: return "Recreate";
        case JobType::SeekWarmth: return "SeekWarmth";
        case JobType::EquipWeapon: return "EquipWeapon";
        case JobType::Research: return "Research";
        case JobType::CleanFilth: return "CleanFilth";
        case JobType::BedRest: return "BedRest";
        case JobType::Shackled: return "Shackled";
        case JobType::TendPatient: return "TendPatient";
        case JobType::Rescue: return "Rescue";
        case JobType::WearApparel: return "WearApparel";
        case JobType::StripPawn: return "StripPawn";
        case JobType::TameAnimal: return "TameAnimal";
        case JobType::TrainAnimal: return "TrainAnimal";
        case JobType::SlaughterAnimal: return "SlaughterAnimal";
        case JobType::FeedAnimal: return "FeedAnimal";
        case JobType::GatherAnimal: return "GatherAnimal";
        case JobType::SowCrop: return "SowCrop";
        case JobType::ExtinguishFire: return "ExtinguishFire";
        case JobType::CapturePrisoner: return "CapturePrisoner";
        case JobType::FeedPrisoner: return "FeedPrisoner";
        case JobType::FeedPatient: return "FeedPatient";
        case JobType::WardenInteract: return "WardenInteract";
        case JobType::Attend: return "Attend";
        case JobType::TownChore: return "TownChore";
        case JobType::FollowPlayer: return "FollowPlayer";
        case JobType::LayEgg: return "LayEgg";
        case JobType::StandBy: return "StandBy";
        case JobType::Refuel: return "Refuel";
        case JobType::RepairGear: return "RepairGear";
        case JobType::MendWorn: return "MendWorn";
        case JobType::LoadPod: return "LoadPod";
        case JobType::Hunt: return "Hunt";
        case JobType::HaulCorpse: return "HaulCorpse";
        case JobType::Butcher: return "Butcher";
        case JobType::RearmTrap: return "RearmTrap";
        case JobType::Party: return "Party";
        case JobType::SeekShelter: return "SeekShelter";
        case JobType::Operate: return "Operate";
        case JobType::DeepWork: return "DeepWork";
        case JobType::ManArtillery: return "ManArtillery";
    }
    return "?";
}

int jobStepCount(JobType type) {
    return jobsStepsOf(type).count;
}

JobSystem::JobSystem(Map& map, Things& things, Pathfinder& pathfinder, Zones& zones, Construction& construction,
                     Plants& plants, Mineables& mineables, Designations& designations, const DefDatabase& defs,
                     HealthSystem& health, const NeedsSystem& needs, const GameTime& time, SimStats& stats,
                     std::vector<Event>& events)
    : map_(map),
      things_(things),
      pathfinder_(pathfinder),
      zones_(zones),
      construction_(construction),
      plants_(plants),
      mineables_(mineables),
      designations_(designations),
      defs_(defs),
      health_(health),
      needs_(needs),
      rules_(needs.rules()),
      time_(time),
      stats_(stats),
      events_(events),
      bills_(std::make_unique<BillSystem>(things, defs)),
      fuel_(std::make_unique<FuelSystem>(things, defs, events)),
      givers_(makeWorkGivers()) {
    bills_->setZones(&zones_);
    for (const DefId id : defs_.idsOfKind("WorkTypes")) {
        const Def& def = defs_.get(id);
        WorkType type;
        type.def = id;
        type.defName = def.defName();
        type.naturalPriority = static_cast<int>(def.integer("naturalPriority"));
        type.needsRole = def.flag("needsRole");
        for (size_t i = 0; i < def.count("workTags"); ++i) {
            type.workTags.push_back(def.textAt("workTags", i));
        }
        for (size_t i = 0; i < def.count("tasks"); ++i) {
            const std::string task = def.textAt("tasks", i);
            for (const std::unique_ptr<WorkGiver>& giver : givers_) {
                if (task == giver->task()) {
                    type.givers.push_back(giver.get());
                }
            }
        }
        workTypes_.push_back(std::move(type));
    }
    std::stable_sort(workTypes_.begin(), workTypes_.end(), [](const WorkType& a, const WorkType& b) {
        return a.naturalPriority != b.naturalPriority ? a.naturalPriority > b.naturalPriority : a.defName < b.defName;
    });

    loadStorageBuildings();
    standable_.assign(defs_.size(), 0);
    stackLimits_.assign(defs_.size(), 1);
    masses_.assign(defs_.size(), 1.0);
    foodTier_.assign(defs_.size(), -1);
    nutrition_.assign(defs_.size(), 0.0f);
    maxIngest_.assign(defs_.size(), 1);
    ingestSeconds_.assign(defs_.size(), 0.0f);
    isBed_.assign(defs_.size(), 0);
    isMedical_.assign(defs_.size(), 0);
    isTable_.assign(defs_.size(), 0);
    isChair_.assign(defs_.size(), 0);
    isHopper_.assign(defs_.size(), 0);
    pasteRaw_.assign(defs_.size(), 0);
    pasteCost_.assign(defs_.size(), 0.0f);
    pasteMeal_.assign(defs_.size(), DefId{});
    for (uint32_t i = 0; i < defs_.size(); ++i) {
        const Def& def = defs_.get(DefId{i});
        if (def.kind() != "Things") {
            continue;
        }
        standable_[i] = def.text("category") == "Building" && def.text("passability") == "Standable" ? 1 : 0;
        stackLimits_[i] = std::max(1, static_cast<int>(def.integer("stackLimit", 1)));
        masses_[i] = def.number("stats.mass", 1.0);
        isBed_[i] = def.flag("building.bed") ? 1 : 0;
        isMedical_[i] = def.flag("building.bed") && def.flag("building.medical") ? 1 : 0;
        isTable_[i] = def.flag("building.isTable") ? 1 : 0;
        isChair_[i] = def.flag("building.isSittable") ? 1 : 0;
        isHopper_[i] = def.flag("building.hopper") ? 1 : 0;
        if (def.has("building.nutritionPerMeal")) {
            pasteCost_[i] = static_cast<float>(def.number("building.nutritionPerMeal"));
            pasteMeal_[i] = defs_.idOf("Things", def.text("building.mealDef"));
        }
        const std::string foodType = def.text("ingestible.foodType");
        pasteRaw_[i] = (foodType == "VegetableOrFruit" || foodType == "Meat" || foodType == "AnimalProduct") &&
                               def.number("stats.nutrition") > 0.0 && !def.flag("humanlike")
                           ? 1
                           : 0;
        if (def.has("ingestible") && def.number("stats.nutrition") > 0.0) {
            // Food tiers, tastiest last (docs/design/needs.md). NeverForNutrition is not food.
            const std::string taste = def.text("ingestible.preferability");
            int tier = 1;
            if (taste == "NeverForNutrition") tier = -1;
            else if (taste == "DesperateOnly" || taste == "DesperateOnlyForHumanlikes") tier = 0;
            else if (taste == "RawBad") tier = 1;
            else if (taste == "RawTasty") tier = 2;
            else if (taste == "MealAwful") tier = 3;
            else if (taste == "MealSimple") tier = 4;
            else if (taste == "MealFine") tier = 5;
            else if (taste == "MealLavish") tier = 6;
            foodTier_[i] = static_cast<int8_t>(tier);
            nutrition_[i] = static_cast<float>(def.number("stats.nutrition")) * rules_.nutritionFactor(taste);  // better food fills more
            maxIngest_[i] = static_cast<uint16_t>(std::clamp<int64_t>(
                def.integer("ingestible.maxNumToIngestAtOnce", rules_.maxNumToIngestAtOnce), 1, 1000));
            ingestSeconds_[i] = static_cast<float>(def.number("ingestible.baseIngestSeconds", rules_.ingestSeconds));
        } else if (def.has("drug.high")) {
            // A drug is taken like a meal is eaten, but gives no food (DrugJobs.cpp).
            ingestSeconds_[i] = static_cast<float>(def.number("ingestible.baseIngestSeconds", rules_.ingestSeconds));
        }
    }

    recreation_ = RecreationRules::read(defs_);
    loadLeisure();

    const Def* rules = defs_.find("Rules", "JobRules");
    idleSeconds_ = static_cast<int64_t>(rules ? rules->number("idleSeconds", kJobsIdleSeconds) : kJobsIdleSeconds);
    avoidSeconds_ = static_cast<int64_t>(rules ? rules->number("avoidFailedTargetSeconds", kJobsAvoidSeconds) : kJobsAvoidSeconds);
    carrySlowdown_ = std::clamp(rules ? rules->number("carrySlowdown", kJobsCarrySlowdown) : kJobsCarrySlowdown, 0.0, 0.9);
    maxRepaths_ = static_cast<int>(rules ? rules->integer("maxRepaths", kJobsMaxRepaths) : kJobsMaxRepaths);
    defaultPriority_ = static_cast<uint8_t>(std::clamp(
        static_cast<int>(rules ? rules->integer("defaultWorkPriority", kDefaultPriority) : kDefaultPriority), 1, kMaxPriority));
    loadGatherRules();
    loadCarryRules();
}

JobSystem::~JobSystem() = default;

int64_t JobSystem::now() const {
    return time_.seconds;
}

int JobSystem::workTypeIndex(DefId def) const {
    for (size_t i = 0; i < workTypes_.size(); ++i) {
        if (workTypes_[i].def == def) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

WorkSettings JobSystem::defaultWorkSettings(const std::vector<std::string>& disabledWorkTags) const {
    WorkSettings settings;
    for (const WorkType& type : workTypes_) {
        const bool disabled = type.needsRole || std::any_of(type.workTags.begin(), type.workTags.end(), [&](const std::string& tag) {
            return std::find(disabledWorkTags.begin(), disabledWorkTags.end(), tag) != disabledWorkTags.end();
        });
        settings.entries.push_back(WorkPriority{type.def, disabled ? uint8_t{0} : defaultPriority_, disabled});
    }
    return settings;
}

void JobSystem::addWorker(Entity pawn, const std::vector<std::string>& disabledWorkTags, bool withNeeds) {
    entt::registry& reg = things_.registry();
    reg.emplace_or_replace<Worker>(pawn);
    reg.emplace_or_replace<WorkSettings>(pawn, defaultWorkSettings(disabledWorkTags));
    if (withNeeds && rules_.present) {
        reg.emplace_or_replace<Needs>(pawn);
        reg.emplace_or_replace<Schedule>(pawn, rules_.standardSchedule());
    }
}

// ---- Reservations ---------------------------------------------------------------------------

JobSystem::TargetKey JobSystem::keyOf(const JobTarget& target, uint8_t purpose) {
    TargetKey key;
    if (target.thing != kNoEntity) {
        key.thing = entt::to_integral(target.thing);
    } else {
        key.x = target.cell.x;
        key.y = target.cell.y;
        key.level = target.cell.level;
    }
    key.purpose = purpose;
    return key;
}

Entity JobSystem::reservedBy(const JobTarget& target) const {
    const auto it = reservations_.find(keyOf(target));
    return it == reservations_.end() ? kNoEntity : it->second;
}

bool JobSystem::reservedByOther(const JobTarget& target, Entity pawn) const {
    const Entity holder = reservedBy(target);
    return holder != kNoEntity && holder != pawn;
}

bool JobSystem::deliveryReservedByOther(Entity site, Entity pawn) const {
    const auto it = reservations_.find(keyOf(JobTarget{site, CellPos{}}, 1));
    return it != reservations_.end() && it->second != pawn;
}

JobSystem::TargetKey JobSystem::builderKey(Entity frame, int place) {
    return keyOf(JobTarget{frame, CellPos{}}, place > 0 ? static_cast<uint8_t>(kBuilderPurpose + place) : uint8_t{0});
}

int JobSystem::builderPlace(Entity frame, Entity pawn, std::vector<CellPos>* others) const {
    const entt::registry& reg = things_.registry();
    const ConstructionSite* site = reg.valid(frame) ? reg.try_get<ConstructionSite>(frame) : nullptr;
    if (site == nullptr) {
        return -1;
    }
    int open = -1;
    const int slots = construction_.builderSlots(site->rect());
    for (int i = 0; i < slots; ++i) {
        const auto it = reservations_.find(builderKey(frame, i));
        if (it == reservations_.end() || it->second == pawn) {
            open = open < 0 ? i : open;
        } else if (others != nullptr) {
            const Worker* worker = reg.valid(it->second) ? reg.try_get<Worker>(it->second) : nullptr;
            if (worker != nullptr && worker->job.type == JobType::BuildFrame) {
                others->push_back(worker->job.cell);
            }
        }
    }
    return open;
}

// What a job holds. Hauling: the item and the storage cell. Eating: the food and, if the pawn eats
// in a chair, the chair's cell. Sleeping: the bed's cell (none for the ground). Delivering: the
// item and the site (purpose 1, so the builder of the frame can hold it too). Building and taking
// down: the frame or the building.
int JobSystem::reservationsOf(const Job& job, TargetKey out[kMaxReservations]) {
    switch (job.type) {
        case JobType::HaulToCell:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            out[1] = keyOf(JobTarget{kNoEntity, job.cell});
            return 2;
        case JobType::LoadPod:
        case JobType::LoadBoat:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            return 1;
        case JobType::Ingest:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            if (job.chair != kNoEntity) {
                out[1] = keyOf(JobTarget{kNoEntity, job.cell});
                return 2;
            }
            return 1;
        case JobType::LayDown:
            if (job.thing == kNoEntity) {
                return 0;
            }
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::DeliverResources:
        case JobType::Refuel:
        case JobType::RepairGear:
        case JobType::MendWorn:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            out[1] = keyOf(JobTarget{job.site, CellPos{}}, 1);
            return 2;
        case JobType::BuildFrame:
            out[0] = builderKey(job.thing, job.count);
            return 1;
        case JobType::Deconstruct:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            return 1;
        case JobType::Mine:
        case JobType::CutPlant:
        case JobType::HarvestPlant:
        case JobType::RemoveFloor:
        case JobType::Earthworks:
        case JobType::WindowWork:
        case JobType::AffectRoof:
        case JobType::SowCrop:
        case JobType::CleanFilth:
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::DoBill: {
            // The building, the stack being fetched and the stacks still to fetch (at most
            // kMaxReservations - 1 together; the scanner never plans more).
            int n = 0;
            out[n++] = keyOf(JobTarget{job.site, CellPos{}});
            if (job.thing != kNoEntity) {
                out[n++] = keyOf(JobTarget{job.thing, CellPos{}});
            }
            for (const BillPick& pick : job.picks) {
                if (n < kMaxReservations) {
                    out[n++] = keyOf(JobTarget{pick.item, CellPos{}});
                }
            }
            return n;
        }
        case JobType::Recreate:
            // The place it plays at: a cell beside the building, the chair it sits in, or none (a stroll).
            if (job.thing == kNoEntity && job.chair == kNoEntity) {
                return 0;
            }
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::Research:
        case JobType::DeepWork:
            out[0] = keyOf(JobTarget{job.site, CellPos{}});
            return 1;
        case JobType::BedRest:
            if (job.thing == kNoEntity) {
                return 0;
            }
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::Shackled:
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::Operate: {
            // The patient, the stack being fetched and the stacks still to fetch.
            int n = 0;
            out[n++] = keyOf(JobTarget{job.site, CellPos{}});
            if (job.thing != kNoEntity) {
                out[n++] = keyOf(JobTarget{job.thing, CellPos{}});
            }
            for (const BillPick& pick : job.picks) {
                if (n < kMaxReservations) {
                    out[n++] = keyOf(JobTarget{pick.item, CellPos{}});
                }
            }
            return n;
        }
        case JobType::TendPatient: {
            int n = 0;
            out[n++] = keyOf(JobTarget{job.thing, CellPos{}});
            if (job.site != kNoEntity) {
                out[n++] = keyOf(JobTarget{job.site, CellPos{}});
            }
            return n;
        }
        case JobType::Rescue:
        case JobType::CapturePrisoner:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            out[1] = keyOf(JobTarget{kNoEntity, job.cell});
            return 2;
        case JobType::FeedPatient:
        case JobType::FeedPrisoner: {
            // The prisoner (or patient), and the food being fetched or carried to it.
            int n = 0;
            out[n++] = keyOf(JobTarget{job.site, CellPos{}});
            if (job.thing != kNoEntity) {
                out[n++] = keyOf(JobTarget{job.thing, CellPos{}});
            }
            return n;
        }
        case JobType::Attend:
            out[0] = keyOf(JobTarget{job.site, CellPos{}});
            if (job.chair == kNoEntity) {
                return 1;
            }
            out[1] = keyOf(JobTarget{kNoEntity, job.cell});  // the chair she plays on
            return 2;
        case JobType::WardenInteract:
            out[0] = keyOf(JobTarget{job.site, CellPos{}});
            return 1;
        case JobType::WearApparel:
            if (job.count == 1 || job.count == 2) {
                return 0;  // taking a worn piece off (onto the ground or into the bag) holds nothing
            }
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            return 1;
        case JobType::StripPawn:
        case JobType::EquipWeapon:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            return 1;
        case JobType::RepairLimb:
            if (job.thing == kNoEntity) {
                return 0;
            }
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            return 1;
        case JobType::SeekWarmth:
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::TameAnimal:
        case JobType::TrainAnimal:
        case JobType::SlaughterAnimal:
        case JobType::GatherAnimal:
        case JobType::FeedAnimal: {
            // The animal, and the food being fetched or carried to it.
            int n = 0;
            out[n++] = keyOf(JobTarget{job.site, CellPos{}});
            if (job.thing != kNoEntity) {
                out[n++] = keyOf(JobTarget{job.thing, CellPos{}});
            }
            return n;
        }
        case JobType::Hunt:
            out[0] = keyOf(JobTarget{job.site, CellPos{}});
            return 1;
        case JobType::HaulCorpse:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            out[1] = keyOf(JobTarget{kNoEntity, job.cell});
            return 2;
        case JobType::Special: {
            const Entity held = job.thing != kNoEntity ? job.thing : job.site;
            if (held == kNoEntity) {
                return 0;  // meditating on the ground
            }
            out[0] = keyOf(JobTarget{held, CellPos{}});
            return 1;
        }
        case JobType::UseFacility:
            out[0] = keyOf(JobTarget{job.site, CellPos{}});
            return 1;
        case JobType::CarryToFacility:
        case JobType::Butcher:
            out[0] = keyOf(JobTarget{job.site, CellPos{}});
            out[1] = keyOf(JobTarget{job.thing, CellPos{}});
            return 2;
        case JobType::ButcherField:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            return 1;
        case JobType::UnloadBag:
        case JobType::HangBunting:
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::Fish:
            out[0] = job.site != kNoEntity ? keyOf(JobTarget{job.site, CellPos{}}) : keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::LayEgg:
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            if (job.thing == kNoEntity) {
                return 1;
            }
            out[1] = keyOf(JobTarget{job.thing, CellPos{}});  // the egg, until she has picked it up
            return 2;
        case JobType::TownChore:  // the place one stands or sits at
        case JobType::CrewBoat:
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::StringWire:
        case JobType::WireWork: {
            int n = 0;
            out[n++] = keyOf(JobTarget{job.site, CellPos{}}, 1);
            if (job.thing != kNoEntity) {
                out[n++] = keyOf(JobTarget{job.thing, CellPos{}});
            }
            return n;
        }
        case JobType::RearmTrap:
        case JobType::RepairBuilding:
        case JobType::UprightBuilding:
        case JobType::MoveBuilding:
        case JobType::GraveWork:
        case JobType::LayTable:
            out[0] = keyOf(JobTarget{job.thing, CellPos{}});
            return 1;
        case JobType::ManArtillery:  // the gun's crew post: a refueller may still bring it ammunition
            out[0] = keyOf(JobTarget{job.site, CellPos{}}, 2);
            return 1;
        case JobType::Party:  // a party spot is open ground, not reserved, but a seat kept for it is
            if (job.chair == kNoEntity) {
                return 0;
            }
            out[0] = keyOf(JobTarget{kNoEntity, job.cell});
            return 1;
        case JobType::None:
        case JobType::Wait:
        case JobType::Funeral:
        case JobType::GoOver:
        case JobType::SeekShelter:
        case JobType::ExtinguishFire:  // colonists fight a fire together: nothing is reserved
        case JobType::StandBy:
        case JobType::FollowPlayer:
        case JobType::FillPool:  // several carry to one pool (PoolJobs.cpp)
            return 0;
    }
    return 0;
}

void JobSystem::reserve(Entity pawn, const Job& job) {
    TargetKey keys[kMaxReservations];
    const int n = reservationsOf(job, keys);
    for (int i = 0; i < n; ++i) {
        const auto [it, fresh] = reservations_.emplace(keys[i], pawn);
        if (!fresh && it->second != pawn) {
            contested_.insert(keys[i]);
            it->second = claimantOf(keys[i], kNoEntity, pawn, job.startedAt);
        }
    }
}

void JobSystem::release(Entity pawn, const Job& job) {
    TargetKey keys[kMaxReservations];
    const int n = reservationsOf(job, keys);
    for (int i = 0; i < n; ++i) {
        const auto it = reservations_.find(keys[i]);
        if (it == reservations_.end() || it->second != pawn) {
            continue;
        }
        // Another job on the same target gets the reservation back, as it would in a loaded game: without this a patient's bed
        // was free for the taking once somebody else's job had passed over it (the soak runs, 100 people, seed 7 day 2).
        const Entity next = contested_.count(keys[i]) != 0 ? claimantOf(keys[i], pawn, kNoEntity, 0) : kNoEntity;
        if (next != kNoEntity) {
            it->second = next;
        } else {
            reservations_.erase(it);
            contested_.erase(keys[i]);
        }
    }
}

// Who holds a target that more than one job is on: the job that started last, of two in the same second the later pawn. The
// same rule as after a load. `newcomer` is about to start a job on it, `leaving` is letting go of it.
Entity JobSystem::claimantOf(const TargetKey& key, Entity leaving, Entity newcomer, int64_t newcomerStartedAt) const {
    Entity best = newcomer;
    int64_t bestAt = newcomerStartedAt;
    for (const auto [pawn, worker] : things_.registry().view<const Worker>().each()) {
        if (pawn == leaving || pawn == newcomer) {
            continue;
        }
        const int64_t at = worker.job.startedAt;
        if (best != kNoEntity && (at < bestAt || (at == bestAt && pawn < best))) {
            continue;
        }
        TargetKey held[kMaxReservations];
        const int n = reservationsOf(worker.job, held);
        for (int i = 0; i < n; ++i) {
            if (!(held[i] < key) && !(key < held[i])) {
                best = pawn;
                bestAt = at;
                break;
            }
        }
    }
    return best;
}

// A target in deadly heat is left alone (RimWorld's Danger.Deadly: more than 80 degrees past the pawn's safe range). Without
// this people went back into a burning dining room for their meal each time they had run out of it, until it killed them (the
// soak runs, swamp 256 seed 6 day 2). As in RimWorld a fire and a downed pawn are still gone in for; ours: not by a pawn
// that already has a serious heatstroke, which goes near nothing a fire has heated past its safe range.
bool JobSystem::tooHotToWork(Entity pawn, const JobTarget& target) const {
    const entt::registry& reg = things_.registry();
    if (temperature_ == nullptr) {
        return false;
    }
    CellPos cell = target.cell;
    bool worthIt = false;
    if (target.thing != kNoEntity) {
        const Position* pos = reg.valid(target.thing) ? reg.try_get<Position>(target.thing) : nullptr;
        if (pos == nullptr) {
            return false;
        }
        cell = cellOf(*pos);
        const Health* health = reg.try_get<Health>(target.thing);
        worthIt = health != nullptr && health->downed && !health->dead;
    } else {
        worthIt = fire_ != nullptr && fire_->burning(cell);
    }
    if (!map_.inBounds(cell)) {
        return false;
    }
    float t = temperature_->temperatureAt(cell);
    if (!map_.walkable(cell)) {
        // A wall is in no room and reads as cool as the day, but it is mended or beaten out from the room beside it.
        for (const CellPos& side : {CellPos{cell.x + 1, cell.y, cell.level}, CellPos{cell.x - 1, cell.y, cell.level},
                                    CellPos{cell.x, cell.y + 1, cell.level}, CellPos{cell.x, cell.y - 1, cell.level}}) {
            if (map_.inBounds(side)) {
                t = std::max(t, temperature_->temperatureAt(side));
            }
        }
    }
    if (t <= temperature_->outdoor() + kJobsFireHeatC) {
        return false;  // only as hot as the day
    }
    float safeMin = 0.0f;
    float safeMax = 0.0f;
    if (!temperature_->safeRange(pawn, safeMin, safeMax) || t <= safeMax) {
        return false;
    }
    return (!worthIt && t > safeMax + kJobsDeadlyHeatC) || temperature_->seriousTemperatureInjury(pawn);
}

bool JobSystem::avoiding(Entity pawn, const JobTarget& target, bool wires) const {
    const Worker* worker = things_.registry().try_get<Worker>(pawn);
    if (worker == nullptr) {
        return false;
    }
    if (wires && liveWireAt(target)) {
        return true;  // a bed, a meal or a seat beside a live torn wire (power-wires.md)
    }
    if (tooHotToWork(pawn, target)) {
        return true;
    }
    // Out in the open under a cyclone or in its way (docs/design/cyclone.md): it waits until the storm is past.
    if (gale_) {
        const Position* there = target.thing != kNoEntity && things_.registry().valid(target.thing) ? things_.registry().try_get<Position>(target.thing) : nullptr;
        const CellPos at = there != nullptr ? cellOf(*there) : target.cell;
        if ((there != nullptr || target.thing == kNoEntity) && map_.inBounds(at) && gale_(at)) {
            return true;
        }
    }
    // A forbidden item or body (the player's Allow button): the colony's own pawns leave it alone.
    if (target.thing != kNoEntity && things_.registry().valid(target.thing) && things_.registry().all_of<Forbidden>(target.thing)) {
        const Faction* side = things_.registry().try_get<Faction>(pawn);
        if (side == nullptr || side->id == kPlayerFaction) {
            return true;
        }
    }
    // A town's building, bed or furniture (docs/design/town-ai.md T0): the colony's pawns leave it alone, and so do
    // other towns' workers. Anything inside a town is the town's; a town's workers keep to their own town.
    const TownWorker* townWorker = things_.registry().try_get<TownWorker>(pawn);
    // A town's beast the player ordered tamed or hunted: stealing it is the player's to decide, and the town minds (Sim.cpp).
    if (target.thing != kNoEntity && things_.registry().valid(target.thing) && things_.registry().all_of<TownOwned, AnimalCare>(target.thing)) {
        const AnimalCare& care = things_.registry().get<AnimalCare>(target.thing);
        return townWorker != nullptr || !(care.markTame || care.markHunt);
    }
    if (target.thing != kNoEntity && things_.registry().valid(target.thing)) {
        if (const TownOwned* owned = things_.registry().try_get<TownOwned>(target.thing)) {
            if (townWorker == nullptr || townWorker->town != owned->town) {
                return true;
            }
        }
    }
    if (townWorker != nullptr && target.thing != kNoEntity && things_.registry().valid(target.thing) &&
        things_.registry().all_of<ConstructionSite>(target.thing) && !things_.registry().all_of<TownOwned>(target.thing)) {
        return true;  // somebody else's plans inside the town
    }
    if (townWorker != nullptr || !townAreas_.empty()) {
        CellPos at = target.cell;
        bool placed = target.thing == kNoEntity;
        if (!placed && things_.registry().valid(target.thing)) {
            if (const Position* pos = things_.registry().try_get<Position>(target.thing)) {
                at = cellOf(*pos);
                placed = true;
            }
        }
        if (placed && townBlocks(pawn, at)) {
            return true;
        }
    }
    const TargetKey key = keyOf(target);
    for (const AvoidTarget& avoid : worker->avoid) {
        const TargetKey other = keyOf(avoid.target);
        if (!(key < other) && !(other < key) && avoid.until > now()) {
            return true;
        }
    }
    return false;
}

bool JobSystem::townBlocks(Entity pawn, CellPos cell) const {
    const TownWorker* townWorker = things_.registry().valid(pawn) ? things_.registry().try_get<TownWorker>(pawn) : nullptr;
    if (townWorker != nullptr) {
        return !townWorker->rect.contains(CellPos{cell.x, cell.y, townWorker->rect.level});
    }
    for (const CellRect& area : townAreas_) {
        if (area.contains(CellPos{cell.x, cell.y, area.level})) {
            return true;
        }
    }
    return false;
}

bool JobSystem::canReach(CellPos from, CellPos to) const {
    return map_.regions().canReach(from, to);
}

bool JobSystem::offLevel(int there, int here) const {
    return there != here && (map_.regions().air() == nullptr || (there != Map::kSkyLevel && here != Map::kSkyLevel) || (there != 0 && here != 0));
}

namespace {

// For as long as it decides for one pawn: where its wings, a glider or a craft would take it (nowhere for most).
class JobsAirScope final : public AirAsk {
public:
    JobsAirScope(Regions& regions, const std::vector<WayOver*>& ways, Entity pawn, bool tops) : regions_(regions), ways_(ways), pawn_(pawn) {
        if (tops && std::any_of(ways.begin(), ways.end(), [&](WayOver* way) { return way->has(pawn); })) {
            regions_.setAir(this);
        }
    }
    ~JobsAirScope() override { regions_.setAir(nullptr); }
    JobsAirScope(const JobsAirScope&) = delete;
    JobsAirScope& operator=(const JobsAirScope&) = delete;
    bool reaches(CellPos from, CellPos to) const override {
        return std::any_of(ways_.begin(), ways_.end(), [&](WayOver* way) { return way->has(pawn_) && way->reaches(pawn_, from, to); });
    }

private:
    Regions& regions_;
    const std::vector<WayOver*>& ways_;
    Entity pawn_;
};

}  // namespace

bool JobSystem::wayOver(Entity pawn, CellPos to) const {
    const JobsAirScope air(map_.regions(), ways_, pawn, map_.hasSkyLevel());
    return canReach(cellOf(things_.registry().get<Position>(pawn)), to);
}

bool JobSystem::underWay(Entity pawn) const {
    return std::any_of(ways_.begin(), ways_.end(), [&](const WayOver* way) { return way->busy(pawn); });
}

void JobSystem::setOut(Entity pawn, Job& job, CellPos goal) {
    const CellPos at = cellOf(things_.registry().get<Position>(pawn));
    Regions& regions = map_.regions();
    if (regions.air() != nullptr && !regions.canWalk(at, goal) && regions.canReach(at, goal)) {
        for (WayOver* way : ways_) {
            CellPos walk;
            if (!way->has(pawn) || !way->reaches(pawn, at, goal) || !way->setOut(pawn, goal, walk)) {
                continue;
            }
            if (walk == at) {
                job.path = PathTicket{};
                job.walk = 3;
                return;
            }
            goal = walk;
            break;
        }
    }
    job.path = pathfinder_.request(at, goal);
    job.walk = 1;
}

JobSystem::StepResult JobSystem::flyThere(Entity pawn, Job& job, std::string& why) {
    for (WayOver* way : ways_) {
        if (way->travel(pawn)) {
            return StepResult::Running;
        }
    }
    if (job.repaths >= maxRepaths_) {
        why = "it couldn't get up there";
        return StepResult::Failed;
    }
    ++job.repaths;
    job.walk = 0;  // down again: the step goes on from here, on foot
    return StepResult::Running;
}

// ---- Storage --------------------------------------------------------------------------------

int JobSystem::stackLimit(DefId def) const {
    return def.valid() && def.value < stackLimits_.size() ? stackLimits_[def.value] : 1;
}

// CarryRules (docs/design/inventory.md). The `lighter` entries name which items a skill makes lighter:
// "mined" is what a mineable drops or a deep drill brings up, "grown" what a plant is harvested for, "all" everything.
void JobSystem::loadCarryRules() {
    physique_ = PhysiqueRules::read(defs_);
    const Def* rules = defs_.find("Rules", "CarryRules");
    if (rules == nullptr) {
        return;
    }
    carry_.present = true;
    carry_.protagonistFactor = std::max(0.0, rules->number("protagonistFactor", carry_.protagonistFactor));
    carry_.freeFraction = std::clamp(rules->number("freeFraction", carry_.freeFraction), 0.0, 0.95);
    carry_.overloadSlowdown = std::max(0.0, rules->number("overloadSlowdown", carry_.overloadSlowdown));
    carry_.overloadMinFactor = std::clamp(rules->number("overloadMinFactor", carry_.overloadMinFactor), 0.01, 1.0);
    carry_.minFactor = std::clamp(rules->number("minFactor", carry_.minFactor), 0.01, 1.0);
    for (const std::string& trait : rules->keys("traitKg")) {
        carry_.traitKg.emplace_back(trait, rules->number(("traitKg." + trait).c_str(), 0.0));
    }
    for (const std::string& skill : rules->keys("skillKgPerLevel")) {
        carry_.skillKg.emplace_back(skill, rules->number(("skillKgPerLevel." + skill).c_str(), 0.0));
    }
    for (const std::string& skill : rules->keys("skillSlowdownCutPerLevel")) {
        carry_.skillSlowdownCut.emplace_back(skill, std::clamp(rules->number(("skillSlowdownCutPerLevel." + skill).c_str(), 0.0), 0.0, 0.05));
    }
    std::vector<uint8_t> mined(defs_.size(), 0);
    std::vector<uint8_t> grown(defs_.size(), 0);
    for (uint32_t i = 0; i < defs_.size(); ++i) {
        const Def& def = defs_.get(DefId{i});
        if (def.kind() != "Things") {
            continue;
        }
        const auto mark = [&](std::vector<uint8_t>& set, const std::string& name) {
            const DefId item = name.empty() ? DefId{} : defs_.idOf("Things", name);
            if (item.valid() && item.value < set.size()) {
                set[item.value] = 1;
            }
        };
        mark(mined, def.text("mineable.dropDef"));
        mark(grown, def.text("plant.harvestedThingDef"));
        if (def.has("deep")) {
            mined[i] = 1;
        }
    }
    for (const std::string& skill : rules->keys("lighter")) {
        CarryRules::Lighter lighter;
        lighter.skill = skill;
        const std::string base = "lighter." + skill + ".";
        lighter.perLevel = std::clamp(rules->number((base + "perLevel").c_str(), 0.0), 0.0, 1.0);
        lighter.maxLevel = static_cast<int>(rules->integer((base + "maxLevel").c_str(), 20));
        const std::string items = rules->text((base + "items").c_str(), "all");
        if (items == "mined") {
            lighter.applies = mined;
        } else if (items == "grown") {
            lighter.applies = grown;
        }
        carry_.lighter.push_back(std::move(lighter));
    }
    // What the player's colonist picks up by walking past (docs/design/inventory.md "Picking up resources"): the
    // `items` sets ("mined", "grown"), defs in the `categories`, and the `extra` defs by name; never anything heavier
    // than `maxUnitMass` kg a piece (stone chunks) or that doesn't stack.
    carry_.autoPickUpRadius = static_cast<float>(std::max(0.0, rules->number("autoPickUp.radius", 0.0)));
    carry_.autoPickUpEvery = std::max(1, static_cast<int>(rules->integer("autoPickUp.every", carry_.autoPickUpEvery)));
    carry_.autoPickUp.assign(defs_.size(), 0);
    if (carry_.autoPickUpRadius > 0.0f) {
        const double maxMass = rules->number("autoPickUp.maxUnitMass", 5.0);
        std::vector<uint8_t> wanted(defs_.size(), 0);
        for (size_t i = 0; i < rules->count("autoPickUp.items"); ++i) {
            const std::string set = rules->textAt("autoPickUp.items", i);
            const std::vector<uint8_t>& from = set == "mined" ? mined : grown;
            if (set == "mined" || set == "grown") {
                for (size_t d = 0; d < from.size(); ++d) {
                    wanted[d] = static_cast<uint8_t>(wanted[d] | from[d]);
                }
            }
        }
        std::vector<std::string> categories;
        for (size_t i = 0; i < rules->count("autoPickUp.categories"); ++i) {
            categories.push_back(rules->textAt("autoPickUp.categories", i));
        }
        for (size_t i = 0; i < rules->count("autoPickUp.extra"); ++i) {
            const DefId extra = defs_.idOf("Things", rules->textAt("autoPickUp.extra", i));
            if (extra.valid() && extra.value < wanted.size()) {
                wanted[extra.value] = 1;
            }
        }
        for (uint32_t i = 0; i < defs_.size(); ++i) {
            const Def& def = defs_.get(DefId{i});
            if (def.kind() != "Things" || def.text("category") != "Item") {
                continue;
            }
            for (size_t c = 0; c < def.count("thingCategories") && wanted[i] == 0; ++c) {
                const std::string category = def.textAt("thingCategories", c);
                wanted[i] = std::find(categories.begin(), categories.end(), category) != categories.end() ? 1 : 0;
            }
            if (wanted[i] != 0 && stackLimit(DefId{i}) > 1 && massOf(DefId{i}) <= maxMass) {
                carry_.autoPickUp[i] = 1;
            }
        }
    }
}

double JobSystem::carryCapacity(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    double capacity =
        thing ? defs_.get(thing->def).number("stats.carryingCapacity", kJobsCarryingCapacity) : kJobsCarryingCapacity;
    if (carry_.present && thing != nullptr) {
        const Colonist* colonist = reg.try_get<Colonist>(pawn);
        if (colonist != nullptr && colonist->protagonist) {
            capacity *= carry_.protagonistFactor;
        }
        if (traits_ != nullptr) {
            for (const auto& [trait, kg] : carry_.traitKg) {
                capacity += traits_->has(pawn, trait.c_str()) ? kg : 0.0;
            }
        }
        if (colonist != nullptr) {
            for (const auto& [skill, kg] : carry_.skillKg) {
                capacity += kg * std::max(0, skillLevel(pawn, skill.c_str()));
            }
        }
    }
    if (thing != nullptr) {
        capacity *= static_cast<double>(physique_.carry(reg.try_get<Needs>(pawn)));
    }
    return talents_ != nullptr ? capacity * talents_->statFactor(pawn, "carryCapacity") : capacity;
}

double JobSystem::massOf(DefId def) const {
    return def.valid() && def.value < masses_.size() ? masses_[def.value] : 1.0;
}

double JobSystem::lighterFactor(Entity pawn, DefId def) const {
    if (carry_.lighter.empty() || !things_.registry().valid(pawn) || !things_.registry().all_of<Colonist>(pawn)) {
        return 1.0;
    }
    double factor = 1.0;
    for (const CarryRules::Lighter& lighter : carry_.lighter) {
        if (!lighter.applies.empty() && (!def.valid() || def.value >= lighter.applies.size() || lighter.applies[def.value] == 0)) {
            continue;
        }
        const int level = std::clamp(skillLevel(pawn, lighter.skill.c_str()), 0, std::max(0, lighter.maxLevel));
        factor *= std::max(0.0, 1.0 - lighter.perLevel * level);
    }
    return std::max(carry_.minFactor, factor);
}

double JobSystem::massFor(Entity pawn, DefId def) const { return massOf(def) * lighterFactor(pawn, def); }

double JobSystem::itemMassFor(Entity pawn, Entity item) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(item) || !reg.all_of<Thing>(item)) {
        return 0.0;
    }
    const StackCount* stack = reg.try_get<StackCount>(item);
    return massFor(pawn, reg.get<Thing>(item).def) * (stack != nullptr ? stack->count : 1);
}

// The mass of the weapons a pawn carries on its body besides the one in its hands (P1). They take
// room in the load, so a pawn with a rifle and a sidearm on it hauls a little less and walks a little slower.
double JobSystem::bodyWeaponMass(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    double mass = 0.0;
    if (gear != nullptr) {
        for (const Entity item : gear->stowed) {
            mass += reg.valid(item) && reg.all_of<Thing>(item) ? massFor(pawn, reg.get<Thing>(item).def) : 0.0;
        }
    }
    return mass;
}

double JobSystem::gearMass(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    double mass = bodyWeaponMass(pawn);
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr) {
        return mass;
    }
    for (const Entity item : gear->inventory) {
        mass += itemMassFor(pawn, item);
    }
    // What it wears and the weapon in its hands are not carried: their weight slows its walk instead
    // (sneed, docs/design/armour.md, ApparelStats::moveFactor).
    return mass;
}

double JobSystem::loadMass(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    double mass = gearMass(pawn);
    const Carrying* carrying = reg.valid(pawn) ? reg.try_get<Carrying>(pawn) : nullptr;
    if (carrying != nullptr) {
        mass += itemMassFor(pawn, carrying->thing);
    }
    return mass;
}

// What the pawn's hands can take: its capacity less everything else it carries decides how many fit, whole stacks or not.
int JobSystem::carryLimit(Entity pawn, DefId def) const {
    const double mass = std::max(massFor(pawn, def), 1e-6);
    const double room = std::max(carryCapacity(pawn) - gearMass(pawn), 0.0);
    return std::max(1, static_cast<int>(std::floor(room / mass + 1e-9)));
}

float JobSystem::loadSpeedFactor(Entity pawn) const {
    const double mass = loadMass(pawn);
    if (mass <= 0.0) {
        return 1.0f;
    }
    const double fraction = mass / std::max(carryCapacity(pawn), 1e-6);
    if (fraction <= carry_.freeFraction) {
        return 1.0f;
    }
    // A strong back (Mining, sneed 2026-12-15) takes a share off the slowdown.
    double cut = 1.0;
    if (things_.registry().all_of<Colonist>(pawn)) {
        for (const auto& [skill, perLevel] : carry_.skillSlowdownCut) {
            cut *= std::max(0.0, 1.0 - perLevel * std::max(0, skillLevel(pawn, skill.c_str())));
        }
    }
    const double slowdown = carrySlowdown_ * cut;
    if (fraction <= 1.0) {
        return static_cast<float>(1.0 - slowdown * (fraction - carry_.freeFraction) / (1.0 - carry_.freeFraction));
    }
    if (!carry_.present) {
        return static_cast<float>(1.0 - slowdown);  // RimWorld's hauling never goes past a full load
    }
    // Overloaded (a wound, a lost trait): slower still, but never stuck.
    return static_cast<float>(
        std::max(carry_.overloadMinFactor, 1.0 - slowdown - carry_.overloadSlowdown * cut * (fraction - 1.0)));
}

// Stacks of the same def lying right beside the pawn that would be hauled to the same zone anyway
// join the load, up to what its hands can carry (several stacks in one trip).
void JobSystem::gatherBeside(Entity pawn, Job& job, Entity carried) {
    entt::registry& reg = things_.registry();
    const StockpileZone* zone = zones_.stockpileAt(job.cell);
    if (zone == nullptr) {
        return;
    }
    const DefId def = reg.get<Thing>(carried).def;
    const int limit = carryLimit(pawn, def);
    const CellPos here = cellOf(reg.get<Position>(pawn));
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const CellPos cell{here.x + dx, here.y + dy, here.level};
            if (!map_.inBounds(cell)) {
                continue;
            }
            const std::vector<Entity> items = things_.itemsAt(cell);
            for (const Entity other : items) {
                const int have = reg.get<StackCount>(carried).count;
                if (have >= limit) {
                    return;
                }
                if (other == carried || reg.get<Thing>(other).def != def || reservedByOther(JobTarget{other, {}}, pawn) ||
                    static_cast<int>(storedPriority(other)) >= static_cast<int>(zone->priority)) {
                    continue;
                }
                const int take = std::min(limit - have, reg.get<StackCount>(other).count);
                if (take >= reg.get<StackCount>(other).count) {
                    things_.destroy(other);
                } else {
                    reg.get<StackCount>(other).count -= take;
                }
                reg.get<StackCount>(carried).count += take;
                job.count += take;
            }
        }
    }
}

// ---- Storage buildings (docs/design/storage-buildings.md) ------------------------------------

namespace {

// Whether item def `item` is in the StorageRules group `group` (`rules` the StorageRules def).
bool jobsStoreGroupTakes(const Def& rules, const std::string& group, const Def& item) {
    const std::string base = "groups." + group;
    if (rules.flag((base + ".any").c_str())) {
        return true;
    }
    const std::string cats = base + ".categories";
    for (size_t i = 0; i < rules.count(cats.c_str()); ++i) {
        const std::string category = rules.textAt(cats.c_str(), i);
        if (category == "Apparel" && item.has("apparel")) {
            return true;
        }
        for (size_t k = 0; k < item.count("thingCategories"); ++k) {
            if (item.textAt("thingCategories", k) == category) {
                return true;
            }
        }
    }
    const std::string stuffs = base + ".stuffCategories";
    for (size_t i = 0; i < rules.count(stuffs.c_str()); ++i) {
        for (size_t k = 0; k < item.count("stuffProps.categories"); ++k) {
            if (item.textAt("stuffProps.categories", k) == rules.textAt(stuffs.c_str(), i)) {
                return true;
            }
        }
    }
    const std::string parents = base + ".parents";
    for (size_t i = 0; i < rules.count(parents.c_str()); ++i) {
        const std::string parent = rules.textAt(parents.c_str(), i);
        if (std::find(item.parents().begin(), item.parents().end(), parent) != item.parents().end()) {
            return true;
        }
    }
    const std::string names = base + ".defs";
    for (size_t i = 0; i < rules.count(names.c_str()); ++i) {
        if (rules.textAt(names.c_str(), i) == item.defName()) {
            return true;
        }
    }
    return false;
}

}  // namespace

void JobSystem::loadStorageBuildings() {
    const size_t n = defs_.size();
    storeSlots_.assign(n, 0);
    storePerCell_.assign(n, 0);
    storeTakes_.assign(n, std::vector<uint8_t>{});
    const Def* rules = defs_.find("Rules", "StorageRules");
    if (rules != nullptr) {
        const std::string priority = rules->text("buildingPriority", "Preferred");
        for (int p = static_cast<int>(StoragePriority::Low); p <= static_cast<int>(StoragePriority::Critical); ++p) {
            if (priority == storagePriorityName(static_cast<StoragePriority>(p))) {
                storeBuildingPriority_ = static_cast<StoragePriority>(p);
            }
        }
    }
    for (uint32_t i = 0; i < n; ++i) {
        const Def& def = defs_.get(DefId{i});
        if (def.kind() != "Things" || def.text("category") != "Building") {
            continue;
        }
        storeSlots_[i] = std::max(0, static_cast<int>(def.integer("building.storeShows.slots", 0)));
        storePerCell_[i] = storeSlots_[i] > 0 ? 0 : std::max(0, static_cast<int>(def.integer("building.storageStacksPerCell", 0)));
        const size_t groups = def.count("building.storeShows.stores");
        if (storeSlots_[i] + storePerCell_[i] == 0 || groups == 0 || rules == nullptr) {
            continue;
        }
        std::vector<uint8_t> takes(n, 0);
        for (uint32_t k = 0; k < n; ++k) {
            const Def& item = defs_.get(DefId{k});
            if (item.kind() != "Things" || item.text("category") != "Item") {
                continue;
            }
            for (size_t g = 0; g < groups && takes[k] == 0; ++g) {
                takes[k] = jobsStoreGroupTakes(*rules, def.textAt("building.storeShows.stores", g), item) ? 1 : 0;
            }
        }
        storeTakes_[i] = std::move(takes);
    }
}

const std::vector<Entity>& JobSystem::storageBuildings() const {
    if (!storeBuildingsFresh_) {
        storeBuildingsFresh_ = true;
        storeBuildings_.clear();
        const entt::registry& reg = things_.registry();
        for (const Entity b : reg.view<Thing, Footprint, Position>()) {
            const uint32_t d = reg.get<Thing>(b).def.value;
            if (d < storeSlots_.size() && storeSlots_[d] + storePerCell_[d] > 0 && !reg.any_of<Toppled, Unowned>(b)) {
                storeBuildings_.push_back(b);
            }
        }
        std::sort(storeBuildings_.begin(), storeBuildings_.end());
    }
    return storeBuildings_;
}

Entity JobSystem::storageBuildingAt(CellPos cell) const {
    if (!map_.inBounds(cell)) {
        return kNoEntity;
    }
    const Entity b = map_.buildingAt(cell);
    if (b == kNoEntity) {
        return kNoEntity;
    }
    const entt::registry& reg = things_.registry();
    const uint32_t d = reg.get<Thing>(b).def.value;
    return d < storeSlots_.size() && storeSlots_[d] + storePerCell_[d] > 0 && !reg.any_of<Toppled, Unowned>(b) ? b : kNoEntity;
}

bool JobSystem::storageTakes(Entity building, DefId item) const {
    const uint32_t d = things_.registry().get<Thing>(building).def.value;
    if (d >= storeTakes_.size() || storeTakes_[d].empty()) {
        return defs_.get(item).text("category") == "Item";
    }
    return item.value < storeTakes_[d].size() && storeTakes_[d][item.value] != 0;
}

bool JobSystem::storageCellTakes(CellPos cell, DefId def) const {
    const StockpileZone* zone = zones_.stockpileAt(cell);
    if (zone != nullptr && zone->allows(def)) {
        return true;
    }
    const Entity store = storageBuildingAt(cell);
    return store != kNoEntity && storageTakes(store, def);
}

int JobSystem::storageStacks(Entity building) const {
    const entt::registry& reg = things_.registry();
    const uint32_t d = reg.get<Thing>(building).def.value;
    if (d >= storeSlots_.size()) {
        return 0;
    }
    if (storeSlots_[d] > 0) {
        return storeSlots_[d];
    }
    const CellRect rect = reg.get<Footprint>(building).rect();
    return storePerCell_[d] * rect.sizeX * rect.sizeY;
}

int JobSystem::storedStackCount(Entity building, CellPos cell) const {
    const entt::registry& reg = things_.registry();
    if (storeSlots_[reg.get<Thing>(building).def.value] == 0) {
        return static_cast<int>(things_.itemsAt(cell).size());
    }
    const CellRect rect = reg.get<Footprint>(building).rect();
    int stacks = 0;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            stacks += static_cast<int>(things_.itemsAt(CellPos{x, y, rect.level}).size());
        }
    }
    return stacks;
}

Entity JobSystem::stackWithRoom(DefId def, CellPos cell) const {
    const entt::registry& reg = things_.registry();
    for (const Entity item : things_.itemsAt(cell)) {
        if (reg.get<Thing>(item).def == def && reg.get<StackCount>(item).count < stackLimit(def)) {
            return item;
        }
    }
    return kNoEntity;
}

StoragePriority JobSystem::storedPriority(Entity item) const {
    const entt::registry& reg = things_.registry();
    const Position* pos = reg.try_get<Position>(item);
    if (pos == nullptr) {
        return StoragePriority::Unstored;
    }
    const CellPos cell = cellOf(*pos);
    const DefId def = reg.get<Thing>(item).def;
    const StockpileZone* zone = zones_.stockpileAt(cell);
    StoragePriority best = zone != nullptr && zone->allows(def) ? zone->priority : StoragePriority::Unstored;
    const Entity store = storageBuildingAt(cell);
    if (store != kNoEntity && storageTakes(store, def) && static_cast<int>(storeBuildingPriority_) > static_cast<int>(best)) {
        best = storeBuildingPriority_;
    }
    return best;
}

int JobSystem::roomFor(DefId def, CellPos cell) const {
    if (!map_.walkable(cell)) {
        return 0;
    }
    const entt::registry& reg = things_.registry();
    if (const Entity store = storageBuildingAt(cell); store != kNoEntity) {
        // A shelf or rack: onto a stack of the same def with room, or a new stack while the building has a free slot.
        if (!storageTakes(store, def)) {
            return 0;
        }
        if (const Entity same = stackWithRoom(def, cell); same != kNoEntity) {
            return stackLimit(def) - reg.get<StackCount>(same).count;
        }
        const int cap = storeSlots_[reg.get<Thing>(store).def.value] > 0 ? storageStacks(store) : storePerCell_[reg.get<Thing>(store).def.value];
        return storedStackCount(store, cell) < cap ? stackLimit(def) : 0;
    }
    const Entity building = map_.buildingAt(cell);
    if (building != kNoEntity && standable_[reg.get<Thing>(building).def.value] == 0) {
        return 0;
    }
    const std::vector<Entity>& items = things_.itemsAt(cell);
    if (items.empty()) {
        return stackLimit(def);
    }
    if (items.size() == 1 && reg.get<Thing>(items[0]).def == def) {
        return std::max(0, stackLimit(def) - reg.get<StackCount>(items[0]).count);
    }
    return 0;
}

bool JobSystem::findStorageCell(DefId def, CellPos from, StoragePriority better, Entity pawn, CellPos& out) const {
    // Town storage is the town's, and a town's workers store only in their town (docs/design/town-ai.md).
    const bool townCheck = !townAreas_.empty() || (things_.registry().valid(pawn) && things_.registry().all_of<TownWorker>(pawn));
    for (int p = static_cast<int>(StoragePriority::Critical); p > static_cast<int>(better); --p) {
        bool found = false;
        float bestDist = 0.0f;
        for (const StockpileZone& zone : zones_.stockpiles()) {
            if (static_cast<int>(zone.priority) != p || !zone.allows(def)) {
                continue;
            }
            for (const CellPos& c : zone.cells) {
                const float dist = jobsDistSq(from, c);
                if (found && dist >= bestDist) {
                    continue;
                }
                if (roomFor(def, c) <= 0 || reservedByOther(JobTarget{kNoEntity, c}, pawn) || !canReach(from, c) ||
                    (townCheck && townBlocks(pawn, c))) {
                    continue;
                }
                found = true;
                bestDist = dist;
                out = c;
            }
        }
        if (static_cast<int>(storeBuildingPriority_) == p) {
            // Shelves, racks and fridges (docs/design/storage-buildings.md).
            for (const Entity store : storageBuildings()) {
                // The list is gathered once a step: a shelf destroyed since is skipped.
                if (!things_.spawned(store) || !things_.registry().all_of<Footprint>(store) || !storageTakes(store, def)) {
                    continue;
                }
                const CellRect rect = things_.registry().get<Footprint>(store).rect();
                for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
                    for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                        const CellPos c{x, y, rect.level};
                        const float dist = jobsDistSq(from, c);
                        if ((found && dist >= bestDist) || roomFor(def, c) <= 0 || reservedByOther(JobTarget{kNoEntity, c}, pawn) ||
                            !canReach(from, c) || (townCheck && townBlocks(pawn, c))) {
                            continue;
                        }
                        found = true;
                        bestDist = dist;
                        out = c;
                    }
                }
            }
        }
        if (found) {
            return true;
        }
    }
    return false;
}

bool JobSystem::findStorageCellIn(uint32_t zoneId, DefId def, CellPos from, Entity pawn, CellPos& out) const {
    const StockpileZone* zone = zones_.find(zoneId);
    if (zone == nullptr || !zone->allows(def)) {
        return false;
    }
    bool found = false;
    float bestDist = 0.0f;
    for (const CellPos& c : zone->cells) {
        const float dist = jobsDistSq(from, c);
        if (found && dist >= bestDist) {
            continue;
        }
        if (roomFor(def, c) <= 0 || reservedByOther(JobTarget{kNoEntity, c}, pawn) || !canReach(from, c)) {
            continue;
        }
        found = true;
        bestDist = dist;
        out = c;
    }
    return found;
}

// ---- Thinking -------------------------------------------------------------------------------

void JobSystem::step() {
    entt::registry& reg = things_.registry();
    order_.clear();
    storeBuildingsFresh_ = false;
    for (const Entity pawn : reg.view<Worker, Position, Mover>()) {
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    freeBedsOfTheDead();
    markEarthTrees();  // trees in the way of earthworks are marked to be cut (EarthJobs.cpp)

    // The think list, in order. Later tasks put theirs in place: emergencies first (downed, on
    // fire: F1 and later), then the defense plan (F6), urgent needs and the schedule (C6), work
    // and finally idling. Player orders don't wait for a think: the command starts them.
    static constexpr ThinkNode kThinkList[] = {&JobSystem::thinkEmergency, &JobSystem::thinkSelfTend, &JobSystem::thinkEggs, &JobSystem::thinkNeeds, &JobSystem::thinkComeDown, &JobSystem::thinkTemperature, &JobSystem::thinkDrugs,
                                               &JobSystem::thinkTownFirst, &JobSystem::thinkSchedule, &JobSystem::thinkApparel, &JobSystem::thinkFacility, &JobSystem::thinkSpecial,
                                               &JobSystem::thinkWork, &JobSystem::thinkJoy, &JobSystem::thinkTownAfter, &JobSystem::thinkHome, &JobSystem::thinkIdle};

    for (const Entity pawn : order_) {
        // An earlier pawn's job this step may have taken this one off the map or destroyed it (a corpse lifted or butchered).
        if (!reg.valid(pawn) || !reg.all_of<Worker, Position, Mover>(pawn)) {
            continue;
        }
        const JobsAirScope air(map_.regions(), ways_, pawn, map_.hasSkyLevel());
        reg.get<Mover>(pawn).hold = false;
        autoEatFromBag(pawn);  // the protagonist snacks from its bag, steered or not
        // It is being carried to a prison bed by a warden (an arrest): the warden's job moves it.
        if (const ArrestOrder* arrest = reg.try_get<ArrestOrder>(pawn); arrest != nullptr && arrest->by != kNoEntity) {
            continue;
        }
        // The player walks this one (U9): no think, until control is let go. Its only job is a
        // hands-on one the player started (U10), done in place.
        if (reg.all_of<PlayerControl>(pawn)) {
            reg.remove<ForcedWork>(pawn);
            if (reg.get<Worker>(pawn).job.type != JobType::None && !(pauseGate_ && pauseGate_(pawn))) {
                tickJob(pawn);
            }
            continue;
        }
        // It is in a mental break (C19): the break system walks it, until the break is over.
        if (const MentalBreaker* breaker = reg.try_get<MentalBreaker>(pawn); breaker != nullptr && breaker->active) {
            continue;
        }
        // It walks off the map with its caravan (W4), or to its transport pod: that system walks it.
        // Or out past the map's edge, walked there and back (outland.md), or standing out there.
        if (reg.all_of<CaravanMember>(pawn) || reg.all_of<PodPassenger>(pawn) || reg.all_of<Outing>(pawn) ||
            !map_.inBounds(cellOf(reg.get<Position>(pawn)))) {
            // What it was doing here is over: a doctor sent out in the middle of a bandage held the patient still for hours.
            if (reg.get<Worker>(pawn).job.type != JobType::None) {
                endJob(pawn, JobEnd::Interrupted, "it leaves the map");
            }
            continue;
        }
        // It fights (drafted, or another faction's: F4): no think, no job, until it is undrafted; except a job the player gave
        // it while drafted (orderDraftJob), run here until it ends, when it holds where it stands.
        if (Fighter* fighter = reg.try_get<Fighter>(pawn)) {
            reg.remove<ForcedWork>(pawn);  // a "work here" order ends when it is drafted
            if (fighter->onJob) {
                if (reg.get<Worker>(pawn).job.type != JobType::None && health_.incapacitated(pawn)) {
                    endJob(pawn, JobEnd::Interrupted, "downed");
                    dropCarried(pawn);
                } else if (reg.get<Worker>(pawn).job.type != JobType::None) {
                    tickJob(pawn);
                }
                Fighter* after = reg.try_get<Fighter>(pawn);
                if (after != nullptr && after->onJob && reg.get<Worker>(pawn).job.type == JobType::None) {
                    after->onJob = false;
                    after->anchor = cellOf(reg.get<Position>(pawn));
                    after->moveOrdered = false;
                    after->nextPlan = now();
                }
            }
            continue;
        }
        // It is in a fight with fists with a pawn it quarrelled with (C20): the social system acts for it.
        if (reg.all_of<SocialFight>(pawn)) {
            continue;
        }
        // Downed or dead (F1): the job ends, what it carried is put down, and it doesn't think.
        if (health_.incapacitated(pawn)) {
            if (reg.get<Worker>(pawn).job.type != JobType::None) {
                endJob(pawn, JobEnd::Interrupted, reg.get<Health>(pawn).dead ? "died" : "downed");
            }
            dropCarried(pawn);  // the player's colonist may carry something with no job (U10)
            restUnderPawn(pawn);
            continue;
        }
        // On fire: it runs about in panic, thinking of nothing else (docs/design/fire.md). A pawn who can't (no panic) thinks as usual.
        if (fire_ != nullptr && reg.all_of<Burning>(pawn) && fire_->panicStep(pawn, time_.steps)) {
            if (reg.get<Worker>(pawn).job.type != JobType::None) {
                endJob(pawn, JobEnd::Interrupted, "it is on fire");
            }
            continue;
        }
        if (Health* health = reg.try_get<Health>(pawn)) {
            // Only lying in a bed heals faster: a pawn that got up, or was downed in one, goes back to the ground.
            const Job& lying = reg.get<Worker>(pawn).job;
            if (health->rest != RestKind::Ground && !jobIsLyingDown(lying) &&
                !(lying.type == JobType::BedRest && lying.step >= 1)) {
                health->rest = RestKind::Ground;
            }
        }
        // Stunned or winding up a power (X2): the job waits where it is.
        if (pauseGate_ && pauseGate_(pawn)) {
            reg.get<Mover>(pawn).hold = true;
            continue;
        }
        // Beside a live torn wire: off it first (docs/design/power-wires.md).
        if (liveWire_ && stepOffWire(pawn)) {
            if (reg.get<Worker>(pawn).job.type != JobType::None) {
                endJob(pawn, JobEnd::Interrupted, "it steps off a live wire");
            }
            continue;
        }
        // A prisoner sleeps and rests in its cell and does nothing else (PrisonerJobs.cpp).
        if (reg.all_of<Prisoner>(pawn)) {
            stepPrisoner(pawn);
            if (reg.get<Worker>(pawn).job.type != JobType::None) {
                tickJob(pawn);
                reg.get<Mover>(pawn).hold = jobHoldsStill(reg.get<Worker>(pawn).job);
            }
            continue;
        }
        // An animal that hauls works only while it is awake, fed and unhurt.
        if (animalGate_ && reg.all_of<Animal>(pawn) && !animalGate_(pawn)) {
            if (reg.get<Worker>(pawn).job.type != JobType::None) {
                endJob(pawn, JobEnd::Interrupted, "it can't work now");
            }
            continue;
        }
        Worker& worker = reg.get<Worker>(pawn);
        const int64_t t = now();
        worker.avoid.erase(std::remove_if(worker.avoid.begin(), worker.avoid.end(),
                                          [t](const AvoidTarget& a) { return a.until <= t; }),
                           worker.avoid.end());
        // It goes along with the player (docs/design/party.md).
        if (party_ != nullptr && partyWith(reg, pawn)) {
            partyStep(pawn);
            continue;
        }
        if (worker.job.type == JobType::FollowPlayer) {
            endJob(pawn, JobEnd::Interrupted, "no longer with the player");
        }
        // A Medic or Firefighter while the alarm is on (F10): its duty instead of the think list.
        if (fieldCare_ != nullptr) {
            if (const int duty = fieldCare_->dutyWorkType(pawn); duty >= 0) {
                dutyStep(pawn, duty);
                continue;
            }
            if (worker.job.type == JobType::StandBy) {
                endJob(pawn, JobEnd::Interrupted, "off duty");  // the alarm is over
            }
        }
        if (worker.job.type != JobType::None) {
            interruptForNeeds(pawn);
            interruptForCold(pawn);
            interruptForEmergency(pawn);
        }
        // Its hands or its head gave out over the work (frozen stiff, both arms gone, poisoned to the brink): it lets go instead of standing there at no speed.
        if (const Job& job = reg.get<Worker>(pawn).job;
            job.type != JobType::None && job.workType.valid() && reg.all_of<Colonist>(pawn) && !fitToWork(pawn) &&
            !jobsPatientWork(defs_.get(job.workType).defName())) {
            endJob(pawn, JobEnd::Interrupted, canUseHands(pawn) ? "it is too ill to work" : "it can't use its hands");
        }
        // Up in the air with no errand there (its job ended on the way): down first, then it thinks.
        if (!ways_.empty() && (reg.get<Worker>(pawn).job.type == JobType::None || reg.get<Worker>(pawn).job.walk != 3)) {
            const auto way = std::find_if(ways_.begin(), ways_.end(), [&](const WayOver* w) { return w->busy(pawn); });
            if (way != ways_.end()) {
                (*way)->comeDown(pawn);
                continue;
            }
        }
        if (CellPos to; calls_ && map_.regions().air() != nullptr && reg.get<Worker>(pawn).job.type != JobType::GoOver && calls_(pawn, to)) {
            if (reg.get<Worker>(pawn).job.type != JobType::None) {
                endJob(pawn, JobEnd::Interrupted, "it was called");
                dropCarried(pawn);
            }
            Job over;
            over.type = JobType::GoOver;
            over.cell = to;
            startJob(pawn, std::move(over));
        }
        if (reg.get<Worker>(pawn).job.type == JobType::None) {
            const bool machine = reg.all_of<ColonyMech>(pawn);  // no wants of its own
            for (const ThinkNode node : kThinkList) {
                if (machine && node != &JobSystem::thinkWork && node != &JobSystem::thinkIdle) {
                    continue;
                }
                Job job;
                if ((this->*node)(pawn, job)) {
                    startJob(pawn, std::move(job));
                    break;
                }
            }
        }
        if (reg.get<Worker>(pawn).job.type != JobType::None) {
            tickJob(pawn);
            reg.get<Mover>(pawn).hold = jobHoldsStill(reg.get<Worker>(pawn).job);
        }
    }
    // A patient on its feet stands still for the doctor at work on it, whatever it was walking to: it used to walk off in the
    // middle and be followed until the doctor gave up. One that fights or is steered by the player goes where it likes.
    for (const Entity pawn : order_) {
        const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
        if (worker == nullptr || worker->job.type != JobType::TendPatient || worker->job.walk != 2 || !jobHoldsStill(worker->job)) {
            continue;
        }
        const Entity patient = worker->job.thing;
        if (reg.valid(patient) && reg.all_of<Mover>(patient) && !reg.any_of<PlayerControl, Fighter>(patient)) {
            reg.get<Mover>(patient).hold = true;
        }
    }
}

bool JobSystem::thinkWork(Entity pawn, Job& out) {
    entt::registry& reg = things_.registry();
    if (const ForcedWork* forced = reg.try_get<ForcedWork>(pawn)) {
        const ForcedWork order = *forced;
        if (thinkForcedWork(pawn, order, out)) {
            return true;
        }
        reg.remove<ForcedWork>(pawn);  // that work is all done: back to the Work tab
    }
    return thinkWorkPass(pawn, out, false);
}

namespace {

constexpr float kJobsFlightFar = 60.0f * 60.0f;  // square metres: how much further off work counts that has to be flown to (ours)

int jobsCandidateLevel(const entt::registry& reg, const WorkCandidate& c) {
    const Position* pos = c.target.thing != kNoEntity && reg.valid(c.target.thing) ? reg.try_get<Position>(c.target.thing) : nullptr;
    return pos != nullptr ? pos->level : c.target.cell.level;
}

}  // namespace

bool JobSystem::thinkWorkPass(Entity pawn, Job& out, bool urgentOnly, int dutyWork, int onlyWork) {
    entt::registry& reg = things_.registry();
    // RimWorld's work needs working hands and a clear head: without them the job would stand at no speed for good.
    const bool unfit = reg.all_of<Colonist>(pawn) && !fitToWork(pawn);
    const WorkSettings* settings = reg.try_get<WorkSettings>(pawn);
    if (settings == nullptr) {
        return false;
    }
    const int here = reg.get<Position>(pawn).level;
    for (int priority = 1; priority <= kMaxPriority; ++priority) {
        // Every scanner of every work type at this priority offers its targets; the nearest wins,
        // whichever work type it is (game design doc: within a priority, closer jobs first), except that
        // the emergency work types (doctor, patient...) are asked first.
        for (int pass = 0; pass < (urgentOnly ? 1 : 2); ++pass) {
            candidates_.clear();
            for (size_t w = 0; w < settings->entries.size() && w < workTypes_.size(); ++w) {
                const WorkPriority& entry = settings->entries[w];
                const bool wanted = dutyWork >= 0
                                        ? static_cast<int>(w) == dutyWork && priority == 1 && pass == 0
                                        : entry.priority == priority && (workTypes_[w].naturalPriority >= kJobsUrgentWorkFrom) == (pass == 0);
                if (entry.disabled || !wanted || (onlyWork >= 0 && static_cast<int>(w) != onlyWork) ||
                    (unfit && !jobsPatientWork(workTypes_[w].defName))) {
                    continue;
                }
                for (size_t g = 0; g < workTypes_[w].givers.size(); ++g) {
                    const size_t first = candidates_.size();
                    workTypes_[w].givers[g]->scan(*this, pawn, candidates_);
                    for (size_t i = first; i < candidates_.size(); ++i) {
                        if (map_.regions().air() != nullptr && jobsCandidateLevel(reg, candidates_[i]) != here) {
                            candidates_[i].distSq += kJobsFlightFar;  // what lies on its own level first
                        }
                        candidates_[i].workType = static_cast<uint16_t>(w);
                        candidates_[i].giver = static_cast<uint16_t>(g);
                    }
                }
            }
            if (pickCandidate(pawn, out, dutyWork)) {
                return true;
            }
        }
    }
    return false;
}

// Work beside an enemy far from home waits until the enemy is gone or the player orders it. Without this a colony of 100 went
// 140 m, one or two at a time, to fetch the bodies, bows and stone that lay in front of a temple's guards, and most who went
// were killed there (soak, 384 seed 7 day 1). Work on a living creature (hunting, taming) is not held back.
bool JobSystem::workInFarDanger(Entity pawn, const WorkCandidate& c) const {
    const entt::registry& reg = things_.registry();
    if (!farDanger_) {
        return false;
    }
    if (const Faction* side = reg.try_get<Faction>(pawn); side != nullptr && side->id != kPlayerFaction) {
        return false;
    }
    if (c.target.thing != kNoEntity) {
        if (const Health* health = reg.try_get<Health>(c.target.thing); health != nullptr && !health->dead) {
            return false;
        }
    }
    CellPos cell = c.target.cell;
    if (c.target.thing != kNoEntity) {
        const Position* pos = reg.try_get<Position>(c.target.thing);
        if (pos == nullptr) {
            return false;
        }
        cell = cellOf(*pos);
    }
    return farDanger_(Position{static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, cell.level});
}

namespace {

bool jobsWireJob(JobType type) { return type == JobType::StringWire || type == JobType::WireWork; }  // done with insulated gloves

}  // namespace

bool JobSystem::onLiveWire(const Job& job) const {
    if (jobsWireJob(job.type)) {
        return false;
    }
    // Where its thing lies, where it is brought and where the pawn stands. A delivery to a frame beside a wire was taken again and
    // again until it killed (soak, home map 500 seed 504 day 2).
    return liveWireAt(JobTarget{job.thing, job.cell}) || (job.site != kNoEntity && liveWireAt(JobTarget{job.site, job.cell}));
}

bool JobSystem::liveWireAt(const JobTarget& target) const {
    if (!liveWire_) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position* at = target.thing != kNoEntity && reg.valid(target.thing) ? reg.try_get<Position>(target.thing) : nullptr;
    return (at != nullptr && liveWire_(*at)) ||
           (target.cell.x >= 0 && (at == nullptr || target.cell != CellPos{}) &&
            liveWire_(Position{static_cast<float>(target.cell.x) + 0.5f, static_cast<float>(target.cell.y) + 0.5f, target.cell.level}));
}

void JobSystem::shockedByWire(Entity pawn) {
    const Worker* worker = things_.registry().valid(pawn) ? things_.registry().try_get<Worker>(pawn) : nullptr;
    if (worker == nullptr || worker->job.type == JobType::None || worker->job.type == JobType::Rescue || worker->job.forced || worker->job.handsOn != 0 ||
        jobsWireJob(worker->job.type)) {
        return;
    }
    endJob(pawn, JobEnd::Failed, "a live wire shocked it");
}

// Somebody who stands still beside a live wire walks to the nearest ground clear of it. Who only passes goes on: there may be no other way.
bool JobSystem::stepOffWire(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    Mover* mover = reg.try_get<Mover>(pawn);
    const Job& job = reg.get<Worker>(pawn).job;
    if (mover == nullptr || jobsWireJob(job.type) || !liveWire_(pos)) {
        return false;
    }
    if (!mover->arrived() && !mover->hold) {
        return job.type == JobType::None;  // on its way: off the wire, or past it to its job
    }
    mover->hold = false;
    constexpr size_t kMostCells = 200;
    const CellPos here = cellOf(pos);
    std::vector<CellPos> open{here};
    std::vector<size_t> from{0};
    for (size_t head = 0; head < open.size() && open.size() < kMostCells; ++head) {
        const CellPos c = open[head];
        if (head > 0 && !liveWire_(Position{static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level})) {
            mover->path.clear();
            for (size_t i = head; i > 0; i = from[i]) {
                mover->path.push_back(open[i]);
            }
            std::reverse(mover->path.begin(), mover->path.end());
            mover->next = 0;
            mover->fromX = pos.x;
            mover->fromY = pos.y;
            return true;
        }
        for (const CellPos& n : {CellPos{c.x + 1, c.y, c.level}, CellPos{c.x - 1, c.y, c.level}, CellPos{c.x, c.y + 1, c.level}, CellPos{c.x, c.y - 1, c.level}}) {
            if (map_.inBounds(n) && map_.walkable(n) && std::find(open.begin(), open.end(), n) == open.end()) {
                open.push_back(n);
                from.push_back(head);
            }
        }
    }
    return false;
}

bool JobSystem::pickCandidate(Entity pawn, Job& out, int dutyWork, bool ordered) {
    entt::registry& reg = things_.registry();
    const CellPos at = cellOf(reg.get<Position>(pawn));
    std::make_heap(candidates_.begin(), candidates_.end(), jobsCandidateAfter);
    while (!candidates_.empty()) {
        std::pop_heap(candidates_.begin(), candidates_.end(), jobsCandidateAfter);
        const WorkCandidate c = candidates_.back();
        candidates_.pop_back();
        if ((!c.shared && reservedByOther(c.target, pawn)) || avoiding(pawn, c.target, false)) {
            continue;
        }
        if (dutyWork >= 0 &&
            !fieldCare_->dutyAllows(pawn, c.target, c.target.thing != kNoEntity ? cellOf(reg.get<Position>(c.target.thing)) : c.target.cell)) {
            continue;  // under fire: not now
        }
        if (!ordered && dutyWork < 0 && workInFarDanger(pawn, c)) {
            continue;
        }
        const CellPos targetCell = c.hasReach ? c.reach
                                   : c.target.thing != kNoEntity ? cellOf(reg.get<Position>(c.target.thing))
                                                                 : c.target.cell;
        // Rock can't be walked into: the pawn works from a cell next to it.
        if (nearOnly_.r > 0.0f && std::hypot(static_cast<float>(targetCell.x) + 0.5f - nearOnly_.x, static_cast<float>(targetCell.y) + 0.5f - nearOnly_.y) > nearOnly_.r) {
            continue;  // the party works round the player
        }
        // The player's own order may lie outside the work square, not outside the pawn's area.
        if (areas_ != nullptr && !(ordered ? areas_->allows(pawn, targetCell) : areas_->allowsWork(pawn, targetCell))) {
            continue;
        }
        CellPos stand;
        if (map_.walkable(targetCell) ? !canReach(at, targetCell) : !touchCell(at, targetCell, stand)) {
            continue;
        }
        Job job;
        if (workTypes_[c.workType].givers[c.giver]->makeJob(*this, pawn, c, job)) {
            if (!ordered && liveWire_ && job.type != JobType::Rescue && onLiveWire(job)) {
                continue;
            }
            job.workType = workTypes_[c.workType].def;
            out = std::move(job);
            candidates_.clear();
            return true;
        }
    }
    return false;
}

namespace {

// Where a work candidate is: the thing's cell, or the target cell.
CellPos jobsCandidateCell(const entt::registry& reg, const WorkCandidate& c) {
    return c.target.thing != kNoEntity && reg.valid(c.target.thing) && reg.all_of<Position>(c.target.thing)
               ? cellOf(reg.get<Position>(c.target.thing))
               : c.target.cell;
}

// The def of the thing a candidate works on (none for a cell).
DefId jobsCandidateDef(const entt::registry& reg, const WorkCandidate& c) {
    if (c.target.thing == kNoEntity || !reg.valid(c.target.thing)) {
        return DefId{};
    }
    const Thing* info = reg.try_get<Thing>(c.target.thing);
    return info != nullptr ? info->def : DefId{};
}

constexpr float kJobsPreferBonus = 1.0e7f;  // squared metres: the preferred kind of item comes before any other

}  // namespace

bool JobSystem::thinkForcedWork(Entity pawn, const ForcedWork& forced, Job& out) {
    entt::registry& reg = things_.registry();
    const WorkSettings* settings = reg.try_get<WorkSettings>(pawn);
    if (settings == nullptr) {
        return false;
    }
    int w = -1;
    for (size_t i = 0; i < workTypes_.size() && i < settings->entries.size(); ++i) {
        if (workTypes_[i].def == forced.workType && !settings->entries[i].disabled) {
            w = static_cast<int>(i);
        }
    }
    if (w < 0 || (reg.all_of<Colonist>(pawn) && !fitToWork(pawn) && !jobsPatientWork(workTypes_[static_cast<size_t>(w)].defName))) {
        return false;  // too ill for it by now: the step would end the job again at once, every second for hours
    }
    candidates_.clear();
    const WorkType& type = workTypes_[static_cast<size_t>(w)];
    for (size_t g = 0; g < type.givers.size(); ++g) {
        const size_t first = candidates_.size();
        type.givers[g]->scan(*this, pawn, candidates_);
        for (size_t i = first; i < candidates_.size(); ++i) {
            candidates_[i].workType = static_cast<uint16_t>(w);
            candidates_[i].giver = static_cast<uint16_t>(g);
        }
    }
    // Only the work around the clicked cell (or in the growing zone clicked); the clicked kind of item first.
    const float r2 = kForcedWorkRadius * kForcedWorkRadius;
    size_t kept = 0;
    for (size_t i = 0; i < candidates_.size(); ++i) {
        WorkCandidate c = candidates_[i];
        const CellPos cell = jobsCandidateCell(reg, c);
        const float dx = static_cast<float>(cell.x - forced.anchor.x);
        const float dy = static_cast<float>(cell.y - forced.anchor.y);
        const bool inZone = forced.growingZone != 0 && farming_ != nullptr && farming_->zoneAt(cell) == forced.growingZone;
        if (dx * dx + dy * dy > r2 && !inZone) {
            continue;
        }
        if (forced.prefer.valid() && jobsCandidateDef(reg, c) == forced.prefer) {
            c.distSq -= kJobsPreferBonus;
        }
        candidates_[kept++] = c;
    }
    candidates_.resize(kept);
    return pickCandidate(pawn, out, -1, true);
}

void JobSystem::collectWorkHere(Entity pawn, CellPos cell, const std::string& task, std::vector<WorkCandidate>& found) {
    // Every work the pawn can do (whatever its priority) that sits on the clicked cell or right beside it.
    entt::registry& reg = things_.registry();
    found.clear();
    const WorkSettings& settings = reg.get<WorkSettings>(pawn);
    for (size_t w = 0; w < settings.entries.size() && w < workTypes_.size(); ++w) {
        if (settings.entries[w].disabled) {
            continue;
        }
        for (size_t g = 0; g < workTypes_[w].givers.size(); ++g) {
            if (!task.empty() && task != workTypes_[w].givers[g]->task()) {
                continue;
            }
            candidates_.clear();
            workTypes_[w].givers[g]->scan(*this, pawn, candidates_);
            for (WorkCandidate c : candidates_) {
                const CellPos at = jobsCandidateCell(reg, c);
                const int dx = at.x - cell.x;
                const int dy = at.y - cell.y;
                const int reach = c.target.thing != kNoEntity ? 2 : 1;  // a building's cell is its middle
                if (std::abs(dx) > reach || std::abs(dy) > reach || avoiding(pawn, c.target, false)) {
                    continue;  // too far from the click, or forbidden
                }
                c.workType = static_cast<uint16_t>(w);
                c.giver = static_cast<uint16_t>(g);
                c.distSq = static_cast<float>(dx * dx + dy * dy);
                found.push_back(c);
            }
        }
    }
    candidates_.clear();
}

std::string JobSystem::workTypeOfTask(const std::string& task) const {
    for (const WorkType& type : workTypes_) {
        for (const WorkGiver* giver : type.givers) {
            if (task == giver->task()) {
                return type.defName;
            }
        }
    }
    return std::string();
}

int JobSystem::waitingWork(size_t workType, Entity pawn, int most, CellPos& at) {
    entt::registry& reg = things_.registry();
    if (workType >= workTypes_.size() || !reg.valid(pawn) || !reg.all_of<Worker, Position, Mover, WorkSettings>(pawn)) {
        return 0;
    }
    int found = 0;
    for (WorkGiver* giver : workTypes_[workType].givers) {
        candidates_.clear();
        giver->scan(*this, pawn, candidates_);
        for (const WorkCandidate& c : candidates_) {
            if (found >= most) {
                break;
            }
            if (reservedByOther(c.target, kNoEntity)) {
                continue;
            }
            if (found++ == 0) {
                at = jobsCandidateCell(reg, c);
            }
        }
    }
    candidates_.clear();
    return found;
}

std::vector<JobSystem::WorkHereOption> JobSystem::workHereOptions(Entity pawn, CellPos cell) {
    std::vector<WorkHereOption> options;
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Worker, Position, Mover, WorkSettings>(pawn) || health_.incapacitated(pawn) ||
        reg.all_of<PlayerControl>(pawn) || reg.all_of<Fighter>(pawn)) {
        return options;
    }
    std::vector<WorkCandidate> found;
    collectWorkHere(pawn, cell, std::string(), found);
    std::sort(found.begin(), found.end(), [](const WorkCandidate& a, const WorkCandidate& b) { return jobsCandidateAfter(b, a); });
    // One line per task (the closest target of each), in the order of how close it is to the click.
    for (const WorkCandidate& c : found) {
        const std::string task = workTypes_[c.workType].givers[c.giver]->task();
        if (std::any_of(options.begin(), options.end(), [&](const WorkHereOption& o) { return o.task == task; })) {
            continue;
        }
        WorkHereOption o;
        o.workType = workTypes_[c.workType].def;
        o.task = task;
        o.target = c.target.thing;
        o.targetDef = jobsCandidateDef(reg, c);
        o.cell = jobsCandidateCell(reg, c);
        options.push_back(std::move(o));
    }
    // Ammo for a launcher it carries, or grenades with room on the belt: "Load ..." (docs/design/launcher-ammo.md).
    if (ammoRoom_ && map_.inBounds(cell)) {
        for (const Entity item : things_.itemsAt(cell)) {
            const Thing* thing = reg.try_get<Thing>(item);
            if (thing == nullptr || ammoRoom_(pawn, thing->def) <= 0) {
                continue;
            }
            WorkHereOption o;
            o.task = std::string(kLoadTask) + " " + defs_.get(thing->def).defName();
            if (std::any_of(options.begin(), options.end(), [&](const WorkHereOption& had) { return had.task == o.task; })) {
                continue;
            }
            o.target = item;
            o.targetDef = thing->def;
            o.cell = cell;
            options.push_back(std::move(o));
        }
    }
    // Clothes and armour lying there: "Wear ..." (forced apparel).
    if (apparel_ != nullptr && map_.inBounds(cell)) {
        for (const Entity item : things_.itemsAt(cell)) {
            const Thing* thing = reg.try_get<Thing>(item);
            if (thing == nullptr || !apparel_->stats().isApparel(thing->def) || !apparel_->wearableBy(pawn, item)) {
                continue;
            }
            WorkHereOption o;
            o.task = std::string(kWearTask) + " " + defs_.get(thing->def).defName();
            if (std::any_of(options.begin(), options.end(), [&](const WorkHereOption& had) { return had.task == o.task; })) {
                continue;
            }
            o.target = item;
            o.targetDef = thing->def;
            o.cell = cell;
            options.push_back(std::move(o));
        }
    }
    return options;
}

bool JobSystem::orderWorkHere(Entity pawn, CellPos cell, std::string& error, const std::string& task) {
    if (isWearTask(task)) {
        return orderWear(pawn, cell, task, error);
    }
    if (isLoadTask(task)) {
        return orderLoad(pawn, cell, task, error);
    }
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Worker, Position, Mover, WorkSettings>(pawn)) {
        error = "that isn't a pawn who works";
        return false;
    }
    if (!takesOrders(pawn, error)) {
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "the pawn can't work now (downed or dead)";
        return false;
    }
    if (reg.all_of<PlayerControl>(pawn) || reg.all_of<Fighter>(pawn)) {
        error = "that pawn is drafted or steered";
        return false;
    }
    const JobsAirScope air(map_.regions(), ways_, pawn, map_.hasSkyLevel());
    // The closest work to the click wins (only the chosen task's, when the menu named one).
    std::vector<WorkCandidate> found;
    collectWorkHere(pawn, cell, task, found);
    if (found.empty()) {
        candidates_.clear();
        error = "there is no work there this pawn can do";
        return false;
    }
    // The kind of work and item of the closest one; the job is the first of those the pawn can take.
    const auto best = std::min_element(found.begin(), found.end(), [](const WorkCandidate& a, const WorkCandidate& b) {
        return jobsCandidateAfter(b, a);
    });
    ForcedWork forced;
    forced.anchor = cell;
    forced.workType = workTypes_[best->workType].def;
    if (best->target.thing != kNoEntity && reg.valid(best->target.thing) && reg.all_of<StackCount>(best->target.thing)) {
        forced.prefer = jobsCandidateDef(reg, *best);  // an item: that kind first
    }
    forced.growingZone = farming_ != nullptr ? farming_->zoneAt(cell) : 0;
    const uint16_t workType = best->workType;
    candidates_.clear();
    for (const WorkCandidate& c : found) {
        if (c.workType == workType) {
            candidates_.push_back(c);
        }
    }
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "ordered to work here");
    }
    Job job;
    if (!pickCandidate(pawn, job, -1, true)) {
        error = "the pawn can't get to that work (or someone else has it)";
        return false;
    }
    reg.emplace_or_replace<ForcedWork>(pawn, forced);
    startJob(pawn, std::move(job));
    return true;
}

bool JobSystem::orderDraftJob(Entity pawn, Entity target, JobType type, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Worker, Position, Mover>(pawn)) {
        error = "that isn't a pawn who works";
        return false;
    }
    if (!takesOrders(pawn, error)) {
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "the pawn can't do that now (downed or dead)";
        return false;
    }
    const WorkSettings* settings = reg.try_get<WorkSettings>(pawn);
    std::vector<WorkCandidate> found;
    for (size_t w = 0; w < workTypes_.size(); ++w) {
        if (settings != nullptr && w < settings->entries.size() && settings->entries[w].disabled) {
            continue;
        }
        for (size_t g = 0; g < workTypes_[w].givers.size(); ++g) {
            candidates_.clear();
            workTypes_[w].givers[g]->scan(*this, pawn, candidates_);
            for (WorkCandidate c : candidates_) {
                if (c.target.thing == target) {
                    c.workType = static_cast<uint16_t>(w);
                    c.giver = static_cast<uint16_t>(g);
                    found.push_back(c);
                }
            }
        }
    }
    candidates_.clear();
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "given an order");
    }
    for (const WorkCandidate& c : found) {
        Job job;
        if (workTypes_[c.workType].givers[c.giver]->makeJob(*this, pawn, c, job) && job.type == type) {
            startJob(pawn, std::move(job));
            return true;
        }
    }
    error = found.empty() ? "there is nothing this pawn can do for that one now" : "this pawn can't do that for that one now";
    return false;
}

// Nothing left to do up on a floating top: home, while there is a way.
bool JobSystem::thinkHome(Entity pawn, Job& out) {
    const entt::registry& reg = things_.registry();
    const CellPos at = cellOf(reg.get<Position>(pawn));
    CellPos home;
    if (!home_ || at.level != Map::kSkyLevel || map_.regions().air() == nullptr || !reg.all_of<Colonist>(pawn) || !home_(pawn, home) ||
        home.level == at.level || !canReach(at, home)) {
        return false;
    }
    out = Job{};
    out.type = JobType::GoOver;
    out.cell = home;
    return true;
}

bool JobSystem::thinkComeDown(Entity pawn, Job& out) {
    const int level = things_.registry().get<Position>(pawn).level;
    return level >= 1 && level < Map::kLevels && cutOff_ && cutOff_(pawn) && thinkIdle(pawn, out);
}

bool JobSystem::thinkIdle(Entity, Job& out) {
    out = Job{};
    out.type = JobType::Wait;
    out.until = now() + idleSeconds_;
    return true;
}

// ---- Running jobs ---------------------------------------------------------------------------

void JobSystem::startJob(Entity pawn, Job job) {
    job.startedAt = now();
    if (job.handsOn == 0) {
        job.step = 0;  // a hands-on job may start part-way (a delivery starts with the material in hand)
    }
    job.walk = 0;
    job.repaths = 0;
    job.path = PathTicket{};
    reserve(pawn, job);
    Worker& worker = things_.registry().get<Worker>(pawn);
    worker.job = std::move(job);
    jobEvent(pawn, worker.job, true, std::string());
}

void JobSystem::tickJob(Entity pawn) {
    entt::registry& reg = things_.registry();
    for (int guard = 0; guard < kJobsStepsPerTick; ++guard) {
        Job& job = reg.get<Worker>(pawn).job;
        std::string why;
        if (job.handsOn != 0 && !handsOnInReach(pawn, job)) {
            endJob(pawn, JobEnd::Interrupted, "out of reach");
            return;
        }
        if (!failCheck(pawn, job, why)) {
            endJob(pawn, JobEnd::Failed, why);
            return;
        }
        const StepResult result = runStep(pawn, job, why);
        if (result == StepResult::Running) {
            return;
        }
        if (result == StepResult::Failed) {
            endJob(pawn, JobEnd::Failed, why);
            return;
        }
        Job& still = reg.get<Worker>(pawn).job;
        if (result == StepResult::Repeat) {
            still.step = 0;
            still.walk = 0;
            continue;
        }
        ++still.step;
        still.walk = 0;
        if (still.step >= jobStepCount(still.type)) {
            endJob(pawn, JobEnd::Done, std::string());
            return;
        }
    }
}

bool JobSystem::failCheck(Entity pawn, Job& job, std::string& why) {
    if (jobIsGather(job.type) || job.type == JobType::SowCrop) {
        return failCheckGather(pawn, job, why);
    }
    if (job.type == JobType::Ingest) {
        return failCheckIngest(pawn, job, why);
    }
    if (job.type == JobType::LayDown) {
        return failCheckLayDown(pawn, job, why);
    }
    if (job.type == JobType::DoBill) {
        return failCheckDoBill(pawn, job, why);
    }
    if (job.type == JobType::Recreate) {
        return failCheckRecreate(pawn, job, why);
    }
    if (job.type == JobType::Research) {
        return failCheckResearch(pawn, job, why);
    }
    if (job.type == JobType::DeepWork) {
        return failCheckDeepWork(pawn, job, why);
    }
    if (job.type == JobType::CleanFilth) {
        return failCheckClean(pawn, job, why);
    }
    if (job.type == JobType::TendPatient) {
        return failCheckTend(pawn, job, why);
    }
    if (job.type == JobType::Operate) {
        return failCheckOperate(pawn, job, why);
    }
    if (job.type == JobType::RepairLimb) {
        return failCheckRepairLimb(pawn, job, why);
    }
    if (job.type == JobType::Rescue) {
        return failCheckRescue(pawn, job, why);
    }
    if (job.type == JobType::CapturePrisoner || job.type == JobType::FeedPrisoner || job.type == JobType::WardenInteract ||
        job.type == JobType::FeedPatient) {
        return failCheckPrisoner(pawn, job, why);
    }
    if (job.type == JobType::TownChore) {
        return townLife_ != nullptr && townLife_->fits(pawn, job, why);
    }
    if (job.type == JobType::LayEgg) {
        const Position& stands = things_.registry().get<Position>(pawn);
        why = "danger near";
        return eggs_ != nullptr && !dangerAt(stands);
    }
    if (job.type == JobType::Attend) {
        return failCheckAttend(pawn, job, why);
    }
    if (job.type == JobType::Shackled) {
        why = "nothing holds it there any more";
        return things_.spawned(job.thing) && things_.registry().all_of<Prisoner>(pawn);
    }
    if (job.type == JobType::BedRest) {
        return failCheckBedRest(pawn, job, why);
    }
    if (job.type == JobType::ExtinguishFire) {
        return failCheckExtinguish(pawn, job, why);
    }
    if (job.type == JobType::StandBy) {
        return failCheckStandBy(pawn, job, why);
    }
    if (job.type == JobType::WearApparel || job.type == JobType::StripPawn || job.type == JobType::EquipWeapon) {
        return failCheckApparel(pawn, job, why);
    }
    if (jobIsHandling(job.type)) {
        return failCheckHandle(pawn, job, why);
    }
    if (job.type == JobType::Refuel) {
        return failCheckRefuel(pawn, job, why);
    }
    if (job.type == JobType::LoadPod) {
        return failCheckLoadPod(pawn, job, why);
    }
    if (job.type == JobType::Earthworks) {
        return failCheckEarth(pawn, job, why);
    }
    if (job.type == JobType::RepairGear || job.type == JobType::MendWorn) {
        return failCheckGear(pawn, job, why);
    }
    if (job.type == JobType::Hunt) {
        return failCheckHunt(pawn, job, why);
    }
    if (job.type == JobType::HaulCorpse) {
        return failCheckHaulCorpse(pawn, job, why);
    }
    if (job.type == JobType::Special) {
        return failCheckSpecial(pawn, job, why);
    }
    if (job.type == JobType::UseFacility || job.type == JobType::CarryToFacility) {
        return failCheckFacility(pawn, job, why);
    }
    if (job.type == JobType::Fish || job.type == JobType::CrewBoat || job.type == JobType::LoadBoat) {
        return failCheckWater(pawn, job, why);
    }
    if (job.type == JobType::StringWire || job.type == JobType::WireWork) {
        return failCheckWire(pawn, job, why);
    }
    if (job.type == JobType::LayTable || job.type == JobType::HangBunting) {
        return failCheckGatherPrep(pawn, job, why);
    }

    if (job.type == JobType::FillPool) {
        return failCheckFillPool(pawn, job, why);
    }
    if (job.type == JobType::GraveWork) {
        return failCheckGrave(pawn, job, why);
    }
    if (job.type == JobType::Funeral) {
        return failCheckFuneral(pawn, job, why);
    }
    if (job.type == JobType::Butcher) {
        return failCheckButcher(pawn, job, why);
    }
    if (job.type == JobType::ButcherField) {
        return failCheckButcherField(pawn, job, why);
    }
    if (job.type == JobType::UnloadBag) {
        return failCheckUnloadBag(pawn, job, why);
    }
    if (job.type == JobType::RearmTrap) {
        return failCheckRearm(pawn, job, why);
    }
    if (job.type == JobType::RepairBuilding) {
        return failCheckRepair(pawn, job, why);
    }
    if (job.type == JobType::UprightBuilding) {
        return failCheckUpright(pawn, job, why);
    }
    if (job.type == JobType::MoveBuilding) {
        return failCheckMove(pawn, job, why);
    }
    if (job.type == JobType::AffectRoof) {
        return failCheckRoof(pawn, job, why);
    }
    if (job.type == JobType::ManArtillery) {
        return failCheckMan(pawn, job, why);
    }
    if (job.type == JobType::Party) {
        return failCheckParty(pawn, job, why);
    }
    entt::registry& reg = things_.registry();
    if (job.type == JobType::DeliverResources) {
        const ConstructionSite* site = reg.valid(job.site) ? reg.try_get<ConstructionSite>(job.site) : nullptr;
        if (site == nullptr) {
            why = "the building plan is gone";
            return false;
        }
        if (job.step <= kJobsDeliverPickUpStep) {
            if (!things_.spawned(job.thing)) {
                why = "the material is gone";
                return false;
            }
        } else {
            const Carrying* carrying = reg.try_get<Carrying>(pawn);
            if (carrying == nullptr || carrying->thing != job.thing || !reg.valid(job.thing)) {
                why = "it lost what it carried";
                return false;
            }
        }
        const DefId def = reg.get<Thing>(job.thing).def;
        const bool needed = std::any_of(site->materials.begin(), site->materials.end(),
                                        [def](const MaterialCount& m) { return m.item == def && m.have < m.needed; });
        if (!needed) {
            why = "the site needs no more of that";
            return false;
        }
        return true;
    }
    if (job.type == JobType::BuildFrame) {
        const ConstructionSite* site = reg.valid(job.thing) ? reg.try_get<ConstructionSite>(job.thing) : nullptr;
        if (site == nullptr || !construction_.canWork(*site, reg.get<Thing>(job.thing).def)) {
            why = "the frame is gone or is missing materials";
            return false;
        }
        return true;
    }
    if (job.type == JobType::Deconstruct) {
        // Marked, or a wall under a door's plan that replaces it (docs/design/construction.md "Doors over walls").
        if (!things_.spawned(job.thing) ||
            (!reg.all_of<MarkedForDeconstruct>(job.thing) && construction_.replacedBy(job.thing) == kNoEntity)) {
            why = "the building is gone or no longer marked";
            return false;
        }
        return true;
    }
    if (job.type != JobType::HaulToCell) {
        return true;
    }
    if (job.step <= kJobsHaulPickUpStep) {
        if (!things_.spawned(job.thing)) {
            why = "the item is gone";
            return false;
        }
        const DefId def = reg.get<Thing>(job.thing).def;
        if ((job.site == kNoEntity && !storageCellTakes(job.cell, def)) || roomFor(def, job.cell) <= 0) {  // (`site`: only off that bed, EggLaying::clearBed)
            why = "the stockpile can't take it any more";
            return false;
        }
        return true;
    }
    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    if (carrying == nullptr || carrying->thing != job.thing || !reg.valid(job.thing)) {
        why = "it lost what it carried";
        return false;
    }
    const DefId def = reg.get<Thing>(job.thing).def;
    if (((job.site == kNoEntity && !storageCellTakes(job.cell, def)) || roomFor(def, job.cell) <= 0) && !retargetStorage(pawn, job)) {
        why = "no stockpile can take it any more";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::runStep(Entity pawn, Job& job, std::string& why) {
    const JobsSteps steps = jobsStepsOf(job.type);
    if (job.step >= steps.count) {
        return StepResult::Next;
    }
    if (job.walk == 3) {
        return flyThere(pawn, job, why);
    }
    switch (steps.steps[job.step]) {
        case JobStepKind::Wait:
            return now() >= job.until ? StepResult::Next : StepResult::Running;
        case JobStepKind::GotoThing:
            return walkTo(pawn, job, cellOf(things_.registry().get<Position>(job.thing)), why);
        case JobStepKind::PickUp:
            return pickUp(pawn, job, why);
        case JobStepKind::CarryToCell: {
            const StepResult walked = walkTo(pawn, job, job.cell, why);
            if (walked == StepResult::Failed && job.type == JobType::DeliverResources && job.repaths < maxRepaths_) {
                // The cell beside the plan may have been walled in since the job began: try another side.
                const entt::registry& reg = things_.registry();
                const ConstructionSite* site = reg.valid(job.site) ? reg.try_get<ConstructionSite>(job.site) : nullptr;
                CellPos stand;
                if (site != nullptr && construction_.workCell(site->rect(), cellOf(reg.get<Position>(pawn)), stand) &&
                    !(stand == job.cell)) {
                    job.cell = stand;
                    job.walk = 0;
                    ++job.repaths;
                    why.clear();
                    return StepResult::Running;
                }
            }
            return walked;
        }
        case JobStepKind::Place:
            return place(pawn, job, why);
        case JobStepKind::WalkToSpot:
            // Already there (a pawn eating where the food lay, sleeping where it stands): no walk.
            return cellOf(things_.registry().get<Position>(pawn)) == job.cell ? StepResult::Next : walkTo(pawn, job, job.cell, why);
        case JobStepKind::Eat:
            return eat(pawn, job, why);
        case JobStepKind::Lie:
            return lie(pawn, job, why);
        case JobStepKind::Rise:
            return rise(pawn, job);
        case JobStepKind::GotoCell:
            return job.handsOn != 0 ? StepResult::Next : walkTo(pawn, job, job.cell, why);
        case JobStepKind::Deliver:
            return deliver(pawn, job, why);
        case JobStepKind::BuildWork:
            return buildWork(pawn, job, why);
        case JobStepKind::DeconstructWork:
            return deconstructWork(pawn, job, why);
        case JobStepKind::GotoTouch:
            return goToTouch(pawn, job, why);
        case JobStepKind::MineWork:
            return mineRock(pawn, job, why);
        case JobStepKind::RemoveFloorWork:
            return removeFloorWork(pawn, job, why);
        case JobStepKind::EarthWork:
            return earthWork(pawn, job, why);
        case JobStepKind::WindowWork:
            return windowWork(pawn, job, why);
        case JobStepKind::RoofWork:
            return roofWork(pawn, job, why);
        case JobStepKind::LimbRepairWork:
            return limbRepairWork(pawn, job, why);
        case JobStepKind::PlantWork:
            return plantWork(pawn, job, why);
        case JobStepKind::DepositIngredient:
            return depositIngredient(pawn, job, why);
        case JobStepKind::BillWork:
            return billWork(pawn, job, why);
        case JobStepKind::RefuelWork:
            return refuelWork(pawn, job, why);
        case JobStepKind::FishWork:
            return fishWork(pawn, job, why);
        case JobStepKind::BoardBoat:
            return boardBoat(pawn, job, why);
        case JobStepKind::StowInBoat:
            return stowInBoat(pawn, job, why);
        case JobStepKind::LoadPodWork:
            return loadPodWork(pawn, job, why);
        case JobStepKind::GearWork:
            return gearWork(pawn, job, why);
        case JobStepKind::OperateGoto:
            return operateGoto(pawn, job, why);
        case JobStepKind::OperatePickUp:
            return operatePickUp(pawn, job, why);
        case JobStepKind::OperateDeposit:
            return operateDeposit(pawn, job, why);
        case JobStepKind::OperateWork:
            return operateWork(pawn, job, why);
        case JobStepKind::OperateFinish:
            return operateFinish(pawn, job, why);
        case JobStepKind::BillFinish:
            return billFinish(pawn, job, why);
        case JobStepKind::Play:
            return play(pawn, job, why);
        case JobStepKind::WarmWait:
            return warmWait(pawn, job, why);
        case JobStepKind::ResearchWork:
            return researchWork(pawn, job, why);
        case JobStepKind::DeepWork:
            return deepWork(pawn, job, why);
        case JobStepKind::ManWork:
            return manWork(pawn, job, why);
        case JobStepKind::CleanWork:
            return cleanWork(pawn, job, why);
        case JobStepKind::TendMedicine:
            return walkToMedicine(pawn, job, why);
        case JobStepKind::TendPickUp:
            return pickUpMedicine(pawn, job, why);
        case JobStepKind::TendGotoPatient:
            return walkToPatient(pawn, job, why);
        case JobStepKind::TendWork:
            return tendWork(pawn, job, why);
        case JobStepKind::LiftPawn:
            return liftPawn(pawn, job, why);
        case JobStepKind::CarryPawn:
            return carryPawn(pawn, job, why);
        case JobStepKind::LayPawn:
            return layPawn(pawn, job, why);
        case JobStepKind::BedRestLie:
            return bedRest(pawn, job, why);
        case JobStepKind::ApparelGoto:
            return apparelGoto(pawn, job, why);
        case JobStepKind::ApparelWork:
            return apparelWork(pawn, job, why);
        case JobStepKind::StripWork:
            return stripWork(pawn, job, why);
        case JobStepKind::ApproachAnimal:
            return approachAnimal(pawn, job, why);
        case JobStepKind::HandleWork:
            return handleWork(pawn, job, why);
        case JobStepKind::ExtinguishWork:
            return extinguishWork(pawn, job, why);
        case JobStepKind::RearmWork:
            return rearmWork(pawn, job, why);
        case JobStepKind::RepairWork:
            return repairWork(pawn, job, why);
        case JobStepKind::UprightWork:
            return uprightWork(pawn, job, why);
        case JobStepKind::UninstallWork:
            return uninstallWork(pawn, job, why);
        case JobStepKind::InstallWork:
            return installWork(pawn, job, why);
        case JobStepKind::ApproachPrisoner:
            return approachPrisoner(pawn, job, why);
        case JobStepKind::FeedWork:
            return feedPrisonerWork(pawn, job, why);
        case JobStepKind::ChatWork:
            return chatWork(pawn, job, why);
        case JobStepKind::ChoreWork:
            return townChoreWork(pawn, job);
        case JobStepKind::EggWork:
            return eggWork(pawn, job);
        case JobStepKind::AttendInvite:
            return attendInvite(pawn, job, why);
        case JobStepKind::AttendWork:
            return attendWork(pawn, job, why);
        case JobStepKind::HuntWork:
            return huntWork(pawn, job, why);
        case JobStepKind::DropCorpse:
            return dropCorpse(pawn, job, why);
        case JobStepKind::ButcherWork:
            return butcherWork(pawn, job, why);
        case JobStepKind::ButcherFinish:
            return butcherFinish(pawn, job, why);
        case JobStepKind::FieldButcherWork:
            return fieldButcherWork(pawn, job, why);
        case JobStepKind::FieldButcherFinish:
            return fieldButcherFinish(pawn, job, why);
        case JobStepKind::UnloadTake:
            return unloadTake(pawn, job, why);
        case JobStepKind::SpecialStep:
            return specialWork(pawn, job, why);
        case JobStepKind::FacilityUse:
            return facilityUse(pawn, job, why);
        case JobStepKind::FacilityPut:
            return facilityPut(pawn, job, why);
        case JobStepKind::WireAtEnd:
            return wireWork(pawn, job, why);
        case JobStepKind::WireGoTo:
            return wireGoTo(pawn, job, why);
        case JobStepKind::LayTableWork:
            return layTableWork(pawn, job, why);
        case JobStepKind::HangBuntingWork:
            return hangBuntingWork(pawn, job, why);
        case JobStepKind::PoolScoop:
        case JobStepKind::PoolPour:
            return poolBuckets(job, steps.steps[job.step] == JobStepKind::PoolPour);
        case JobStepKind::PoolCarry:
            return poolCarry(pawn, job, why);
        case JobStepKind::GraveDig:
            return graveWork(pawn, job, why);
        case JobStepKind::FuneralStand:
            return funeralWork(pawn, job, why);
        case JobStepKind::FollowWork:
            return followWork(pawn, job);
        case JobStepKind::PartyWork:
            return partyWork(pawn, job, why);
    }
    return StepResult::Failed;
}

JobSystem::StepResult JobSystem::walkTo(Entity pawn, Job& job, CellPos goal, std::string& why) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(pawn);
    switch (job.walk) {
        case 0:
            setOut(pawn, job, goal);
            return StepResult::Running;
        case 1: {
            if (pathfinder_.status(job.path) == PathStatus::Queued) {
                return StepResult::Running;
            }
            mover.next = 0;
            const bool found = pathfinder_.takePath(job.path, mover.path);
            job.path = PathTicket{};
            if (!found && job.repaths < maxRepaths_ && canReach(cellOf(reg.get<Position>(pawn)), goal)) {
                // The ground was being dug while the path was worked out, and there is a way again: asked once more.
                ++job.repaths;
                job.walk = 0;
                return StepResult::Running;
            }
            if (!found) {
                why = "it found no way there";
                return StepResult::Failed;
            }
            if (glideWay_ != nullptr && job.repaths < maxRepaths_ && mover.path.size() > 12 && mover.path.back() == goal && glideWay_->has(pawn)) {
                // From up here a glide may be quicker than the way round and down (gliders.md section 4).
                float metres = 0.0f;
                for (size_t i = 1; i < mover.path.size(); ++i) {
                    metres += std::hypot(static_cast<float>(mover.path[i].x - mover.path[i - 1].x), static_cast<float>(mover.path[i].y - mover.path[i - 1].y));
                }
                const CellPos at = cellOf(reg.get<Position>(pawn));
                CellPos edge;
                if (glideWay_->shortcut(pawn, goal, metres, mover.pace * 30.0f, edge)) {
                    Mover& still = reg.get<Mover>(pawn);
                    still.path.clear();
                    still.next = 0;
                    job.path = edge == at ? PathTicket{} : pathfinder_.request(at, edge);
                    job.walk = edge == at ? 3 : 1;
                    return StepResult::Running;
                }
            }
            jobsStartWalk(map_, reg.get<Position>(pawn), mover);
            job.walk = 2;
            return StepResult::Running;
        }
        default:
            if (mover.gaveUp) {
                // Held up for good (a pawn or a wall in the way of its line): a new path from here.
                mover.gaveUp = false;
                if (job.repaths >= maxRepaths_) {
                    why = "it was held up for good";
                    return StepResult::Failed;
                }
                ++job.repaths;
                ++stats_.repaths;
                setOut(pawn, job, goal);
                return StepResult::Running;
            }
            if (!mover.arrived()) {
                return StepResult::Running;
            }
            if (cellOf(reg.get<Position>(pawn)) != goal && job.repaths < maxRepaths_) {
                // At the end of its path but not on the goal (pushed off it by another pawn on the way in): one more
                // walk from here, so the next step doesn't fail for want of a cell (C25's moved landing found it).
                ++job.repaths;
                ++stats_.repaths;
                setOut(pawn, job, goal);
                return StepResult::Running;
            }
            return StepResult::Next;
    }
}

JobSystem::StepResult JobSystem::pickUp(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(job.thing)) != cellOf(reg.get<Position>(pawn))) {
        if (job.repaths < maxRepaths_) {
            // The stack was moved while the pawn walked (a wall went up under it): walk to where it is now.
            ++job.repaths;
            ++stats_.repaths;
            return StepResult::Repeat;
        }
        why = "the item isn't where the pawn stands";
        return StepResult::Failed;
    }
    const int stack = reg.get<StackCount>(job.thing).count;
    const int count = std::min(job.count, stack);
    Entity carried = job.thing;
    if (count < stack) {
        carried = things_.splitOff(job.thing, count);
        if (carried == kNoEntity) {
            why = "it couldn't take part of the stack";
            return StepResult::Failed;
        }
    } else {
        things_.despawn(job.thing);
    }
    release(pawn, job);
    job.thing = carried;
    job.count = count;
    reserve(pawn, job);
    reg.emplace_or_replace<Carrying>(pawn, Carrying{carried});
    if (job.type == JobType::HaulToCell) {
        gatherBeside(pawn, job, carried);
    }
    pawnDid(pawn, PawnAction::PickUp, carried);
    return StepResult::Next;
}

JobSystem::StepResult JobSystem::place(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn isn't at the stockpile cell";
        return StepResult::Failed;
    }
    const Entity carried = job.thing;
    const DefId def = reg.get<Thing>(carried).def;
    const int count = reg.get<StackCount>(carried).count;
    const int room = roomFor(def, job.cell);
    // The stack to add to: the one of this def with room (a shelf cell may hold several stacks); none: a new stack.
    const Entity onto = stackWithRoom(def, job.cell);
    const bool fresh = onto == kNoEntity;
    if (fresh && room >= count) {
        reg.remove<Carrying>(pawn);
        things_.spawnAt(carried, job.cell);
        pawnDid(pawn, PawnAction::PutDown, carried);
    } else if (fresh && room > 0) {
        // More than one cell takes (a load of several stacks): fill this cell, the rest goes on.
        const Entity part = things_.splitOff(carried, room);
        if (part != kNoEntity) {
            things_.spawnAt(part, job.cell);
            pawnDid(pawn, PawnAction::PutDown, part);
        }
    } else if (!fresh && room > 0) {
        // Onto the stack already there; what doesn't fit stays in the pawn's hands.
        const int put = std::min(room, count);
        const Entity stack = onto;
        things_.addToStack(stack, carried, put);
        pawnDid(pawn, PawnAction::PutDown, stack);
        if (put == count) {
            reg.remove<Carrying>(pawn);
            things_.destroy(carried);
        } else {
            reg.get<StackCount>(carried).count -= put;
        }
    }
    if (reg.all_of<Carrying>(pawn)) {
        // Some or all of it didn't fit after all: on to another cell, or put it down here.
        if (retargetStorage(pawn, job)) {
            return StepResult::Running;
        }
        dropCarried(pawn);
    }
    ++stats_.hauls;
    return StepResult::Next;
}

// Construction (docs/design/construction.md). Work steps use `job.walk` as "started": 0 until the
// pawn's first second of work, which sends the PawnAction.

float JobSystem::talentFactor(Entity pawn, const char* stat) const {
    return talents_ != nullptr ? static_cast<float>(talents_->statFactor(pawn, stat)) : 1.0f;
}

float JobSystem::constructionSpeed(Entity pawn, const char* skillName) const {
    const float talent = talentFactor(pawn, "buildSpeed");
    return construction_.skillSpeed(pawn, skillName) * health_.capacityValue(pawn, "Manipulation") * workFactor(pawn) * talent *
           static_cast<float>(gather_.constructionSpeed) * static_cast<float>(toolkitFactor(pawn));
}

ToolkitTool JobSystem::toolkitTool(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Worker* worker = workTools_.loaded && reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
    if (worker == nullptr || worker->job.type == JobType::None || worker->job.walk == 1) {
        return ToolkitTool::None;
    }
    const Job& job = worker->job;
    const JobsSteps steps = jobsStepsOf(job.type);
    if (job.step >= steps.count || carriedToolkit(things_, defs_, pawn) == kNoEntity) {
        return ToolkitTool::None;
    }
    switch (steps.steps[job.step]) {
        case JobStepKind::BuildWork:
        case JobStepKind::DeconstructWork:
        case JobStepKind::RepairWork:
        case JobStepKind::RemoveFloorWork:
        case JobStepKind::EarthWork:
        case JobStepKind::WindowWork:
        case JobStepKind::TendWork:
        case JobStepKind::ButcherWork:
        case JobStepKind::OperateWork:
            return workTools_.toolkitForJob(jobTypeName(job.type));
        case JobStepKind::PlantWork: {
            if (job.type == JobType::SowCrop) {
                // Seeds in from the sowing bag, then the watering can over them.
                const ToolkitTool first = workTools_.toolkitForJob("SowCrop");
                const DefId crop = farming_ != nullptr ? farming_->cropAt(job.cell) : DefId{};
                const double work = crop.valid() ? defs_.get(crop).number("plant.sowWork", 1.0) : 1.0;
                const bool late = workTools_.toolkitSowSecond != ToolkitTool::None && first != ToolkitTool::None &&
                                  static_cast<double>(job.progress) >= workTools_.toolkitSowSecondFrom * work;
                return late ? workTools_.toolkitSowSecond : first;
            }
            // A tree goes by the work tool (the toolkit's hatchet is one of them); grass, bushes and crops by the sickle.
            const DefId plant = plants_.defAt(job.cell);
            if (plant.valid() && defs_.get(plant).flag("plant.isTree") && job.type == JobType::CutPlant) {
                return ToolkitTool::None;
            }
            return workTools_.toolkitForJob(jobTypeName(job.type));
        }
        case JobStepKind::BillWork: {
            if (!reg.valid(job.site) || !reg.all_of<Thing>(job.site)) {
                return ToolkitTool::None;
            }
            return workTools_.toolkitForBench(defs_.get(reg.get<Thing>(job.site).def).defName());
        }
        default: return ToolkitTool::None;
    }
}

double JobSystem::toolkitFactor(Entity pawn) const {
    return toolkitTool(pawn) != ToolkitTool::None ? workTools_.toolkitFactor : 1.0;
}

JobSystem::StepResult JobSystem::deliver(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (job.handsOn == 0 && cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn isn't beside the building plan";
        return StepResult::Failed;
    }
    const Entity carried = job.thing;
    const DefId def = reg.get<Thing>(carried).def;
    const int count = reg.get<StackCount>(carried).count;
    const int taken = construction_.deliver(job.site, def, count);
    if (taken <= 0) {
        why = "the building plan needs no more of that";
        return StepResult::Failed;
    }
    pawnDid(pawn, PawnAction::PutDown, job.site);
    if (taken == count) {
        reg.remove<Carrying>(pawn);
        things_.destroy(carried);
    } else {
        reg.get<StackCount>(carried).count -= taken;  // the rest is put down when the job ends
    }
    return StepResult::Next;
}

JobSystem::StepResult JobSystem::buildWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (job.handsOn == 0 && cellOf(reg.get<Position>(pawn)) != job.cell) {
        // Shoved off its place (a body pushing past, a frame rising where it stood): it goes back, or to another
        // side of the frame if its place can't be stood on now, a few times at most.
        if (job.repaths < maxRepaths_) {
            const ConstructionSite* site = reg.valid(job.thing) ? reg.try_get<ConstructionSite>(job.thing) : nullptr;
            CellPos stand;
            if (site != nullptr && construction_.workCell(site->rect(), cellOf(reg.get<Position>(pawn)), stand)) {
                release(pawn, job);
                job.cell = stand;
                reserve(pawn, job);
                ++job.repaths;
                return StepResult::Repeat;
            }
        }
        why = "the pawn left its place beside the frame";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Build, job.thing);
    }
    ConstructionSite& site = reg.get<ConstructionSite>(job.thing);
    const bool art = construction_.isArt(reg.get<Thing>(job.thing).def);
    const char* skillName = art ? "Artistic" : "Construction";
    // First the earthworks under the footprint, planned with it and dug only now (docs/design/earthworks.md).
    if (const CellRect rect = site.rect(); rect.level == 0 && map_.earthUnits(rect) > 0) {
        job.progress += constructionSpeed(pawn, "Construction") * static_cast<float>(construction_.numbers().buildWorkPerSecond);
        learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
        const float perUnit = static_cast<float>(std::max(construction_.numbers().earthWorkPerUnit, 1.0));
        while (job.progress >= perUnit) {
            job.progress -= perUnit;
            int corner = -1;
            for (int y = rect.minY; y < rect.minY + rect.sizeY && corner < 0; ++y) {
                for (int x = rect.minX; x < rect.minX + rect.sizeX && corner < 0; ++x) {
                    const CellPos c{x, y, 0};
                    if (plants_.has(c)) {
                        plants_.remove(c);  // whatever grew on the footprint goes with the first spadeful
                    }
                    corner = map_.digEarth(c);
                }
            }
            if (corner < 0) {
                break;
            }
            earthMoved(corner, false);
        }
        if (map_.earthUnits(rect) > 0) {
            return StepResult::Running;
        }
        job.progress = 0.0f;
    }
    const float before = site.workDone;
    site.workDone += constructionSpeed(pawn, skillName) * static_cast<float>(construction_.numbers().buildWorkPerSecond);
    learnSkill(pawn, skillName, gather_.constructionXpPerSecond * gather_.constructionSpeed);
    if (site.workDone < site.workTotal) {
        // Built in stages (docs/design/glass-houses.md): the frame is up and the glazing waits for its glass.
        if (const float cap = construction_.workCap(site, reg.get<Thing>(job.thing).def); site.workDone >= cap) {
            site.workDone = cap;
            return StepResult::Next;
        }
        // Round a big part as it goes up: at each share of the work, whoever passes it walks to another side.
        const CellRect round = site.rect();
        const float shares = static_cast<float>(construction_.numbers().moveOnTimes + 1);
        if (job.handsOn == 0 && round.sizeX * round.sizeY >= 4 &&
            std::floor(before / site.workTotal * shares) < std::floor(site.workDone / site.workTotal * shares)) {
            std::vector<CellPos> others;
            CellPos next;
            builderPlace(job.thing, pawn, &others);
            if (construction_.buildCell(job.thing, job.cell, others, true, next)) {
                job.cell = next;
                job.step = 0;
                job.walk = 0;
                job.repaths = 0;
            }
        }
        return StepResult::Running;
    }
    // It is done: the others working on it look for something else.
    std::vector<Entity> helpers;
    reg.view<const Worker>().each([&](Entity other, const Worker& worker) {
        if (other != pawn && worker.job.type == JobType::BuildFrame && worker.job.thing == job.thing) {
            helpers.push_back(other);
        }
    });
    std::sort(helpers.begin(), helpers.end());
    for (const Entity other : helpers) {
        endJob(other, JobEnd::Interrupted, "the others finished it");
    }
    if (site.floor.valid()) {
        // A floor plan: the frame becomes the floor on its cell (docs/design/construction.md "Floors").
        const CellPos cell = site.origin;
        const DefId floor = site.floor;
        release(pawn, job);
        construction_.complete(job.thing);
        if (construction_.floors() == nullptr || construction_.floors()->at(cell) != floor) {
            why = "the floor can't be laid there any more";
            return StepResult::Failed;
        }
        return StepResult::Next;
    }
    if (construction_.isUpperFloor(reg.get<Thing>(job.thing).def)) {
        // An upper floor: the frame becomes the floor (docs/design/levels.md).
        const CellPos cell = site.origin;
        release(pawn, job);
        construction_.complete(job.thing);
        if (!map_.upperFloor(cell)) {
            why = "the floor can't be held up there any more";
            return StepResult::Failed;
        }
        return StepResult::Next;
    }
    const Entity building = construction_.complete(job.thing);
    if (building == kNoEntity) {
        why = "the building can't stand there any more";
        return StepResult::Failed;
    }
    // A window planned on the wall while it was a plan (docs/design/windows.md): cut as the wall goes up, no more work.
    if (const CellPos cell = cellOf(reg.get<Position>(building));
        windows_ != nullptr && designations_.at(cell) == DesignationKind::AddWindow && windows_->add(cell)) {
        designations_.set(cell, DesignationKind::None);
        Event done;
        done.type = EventType::WindowChanged;
        done.thing = building;
        done.cell = cell;
        done.message = "added";
        events_.push_back(std::move(done));
        Event changed;
        changed.type = EventType::DesignationsChanged;
        events_.push_back(std::move(changed));
    }
    if (art && crafting_ != nullptr) {
        // A sculpture has the quality its sculptor's Artistic skill rolls (RimWorld's table, as for crafting).
        const int quality = crafting_->rollQuality(skillLevel(pawn, "Artistic"));
        reg.emplace_or_replace<Quality>(building, Quality{static_cast<uint8_t>(quality)});
    }
    release(pawn, job);
    job.thing = building;
    reserve(pawn, job);
    return StepResult::Next;
}

JobSystem::StepResult JobSystem::deconstructWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place beside the building";
        return StepResult::Failed;
    }
    const float work = construction_.deconstructWork(job.thing);
    HitPoints* hp = reg.try_get<HitPoints>(job.thing);
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Deconstruct, job.thing);
        // Taken apart, it loses its hit points as the work goes (sneed 2026-12-11: its damage shows): one already part
        // way down carries on from there instead of starting over.
        if (hp != nullptr && hp->max > 0 && work > 0.0f) {
            job.progress = work * (1.0f - std::clamp(static_cast<float>(hp->current) / static_cast<float>(hp->max), 0.0f, 1.0f));
        }
    }
    job.progress += constructionSpeed(pawn) * static_cast<float>(construction_.numbers().deconstructWorkPerSecond);
    learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
    if (hp != nullptr && hp->max > 0 && work > 0.0f) {
        const float left = std::max(0.0f, 1.0f - job.progress / work);
        hp->current = std::min(hp->current, std::max(1, static_cast<int>(std::ceil(static_cast<float>(hp->max) * left))));
    }
    if (job.progress < work) {
        return StepResult::Running;
    }
    if (beforeDeconstruct_) {
        beforeDeconstruct_(job.thing);
    }
    if (!construction_.deconstruct(job.thing)) {
        why = "it couldn't take the building down";
        return StepResult::Failed;
    }
    return StepResult::Next;
}

bool JobSystem::retargetStorage(Entity pawn, Job& job) {
    entt::registry& reg = things_.registry();
    const DefId def = reg.get<Thing>(job.thing).def;
    CellPos cell;
    if (!findStorageCell(def, cellOf(reg.get<Position>(pawn)), StoragePriority::Unstored, pawn, cell)) {
        return false;
    }
    release(pawn, job);
    if (job.walk == 1) {
        pathfinder_.cancel(job.path);
        job.path = PathTicket{};
    }
    job.cell = cell;
    job.step = kJobsHaulCarryStep;
    job.walk = 0;
    reserve(pawn, job);
    return true;
}

void JobSystem::dropCarried(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    if (carrying == nullptr) {
        return;
    }
    const Entity thing = carrying->thing;
    if (!reg.valid(thing)) {
        reg.remove<Carrying>(pawn);
        return;
    }
    const CellPos at = cellOf(reg.get<Position>(pawn));
    // A load of several stacks (gatherBeside) goes down as that many piles, each on the nearest cell that takes it whole:
    // in one piece no cell had room for it, and it lay there as one pile above the stack limit.
    const DefId def = reg.get<Thing>(thing).def;
    const int limit = stackLimit(def);
    while (reg.all_of<StackCount>(thing) && reg.get<StackCount>(thing).count > limit) {
        const Entity part = things_.splitOff(thing, limit);
        if (part == kNoEntity) {
            break;
        }
        CellPos to = at;
        bool found = false;
        for (int r = 0; r <= kJobsDropRadius && !found; ++r) {
            for (int y = at.y - r; y <= at.y + r && !found; ++y) {
                for (int x = at.x - r; x <= at.x + r && !found; ++x) {
                    const CellPos c{x, y, at.level};
                    if ((std::abs(x - at.x) == r || std::abs(y - at.y) == r) && map_.inBounds(c) && roomFor(def, c) >= limit &&
                        !reservedByOther(JobTarget{kNoEntity, c}, pawn)) {
                        to = c;
                        found = true;
                    }
                }
            }
        }
        things_.spawnAt(part, to);
        pawnDid(pawn, PawnAction::PutDown, part);
    }
    // The nearest cell, ring by ring, with room for all of it and no other pawn's claim.
    for (int r = 0; r <= kJobsDropRadius; ++r) {
        for (int y = at.y - r; y <= at.y + r; ++y) {
            for (int x = at.x - r; x <= at.x + r; ++x) {
                if ((std::abs(x - at.x) == r || std::abs(y - at.y) == r) && placeCarriedAt(pawn, CellPos{x, y, at.level})) {
                    return;
                }
            }
        }
    }
    reg.remove<Carrying>(pawn);
    things_.spawnAt(thing, at);  // nowhere better: on top of whatever is here
    pawnDid(pawn, PawnAction::PutDown, thing);
}

bool JobSystem::placeCarriedAt(Entity pawn, CellPos c) {
    entt::registry& reg = things_.registry();
    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    if (carrying == nullptr || !reg.valid(carrying->thing)) {
        return false;
    }
    const Entity thing = carrying->thing;
    const DefId def = reg.get<Thing>(thing).def;
    const int count = reg.get<StackCount>(thing).count;
    if (!map_.inBounds(c) || roomFor(def, c) < count || reservedByOther(JobTarget{kNoEntity, c}, pawn)) {
        return false;
    }
    reg.remove<Carrying>(pawn);
    const Entity stack = stackWithRoom(def, c);
    if (stack == kNoEntity) {
        things_.spawnAt(thing, c);
        pawnDid(pawn, PawnAction::PutDown, thing);
    } else {
        things_.addToStack(stack, thing, count);
        pawnDid(pawn, PawnAction::PutDown, stack);
        things_.destroy(thing);
    }
    return true;
}

void JobSystem::endJob(Entity pawn, JobEnd end, const std::string& why) {
    entt::registry& reg = things_.registry();
    const Job job = reg.get<Worker>(pawn).job;
    release(pawn, job);
    if (end != JobEnd::Done && wires_ != nullptr) {
        // Off a pole or a ladder half-way: down, by its hands or like a stone.
        if (const WirePose pose = wirePose(pawn); pose.at && pose.lift > 0.3f && offPole_) {
            offPole_(pawn, pose);
        }
    }
    if (job.handsOn == 2 && jobIsGather(job.type) && designations_.at(job.cell) != DesignationKind::None) {
        // The player made this mark just to work by hand; if the work didn't finish, it goes again.
        designations_.set(job.cell, DesignationKind::None);
        Event changed;
        changed.type = EventType::DesignationsChanged;
        events_.push_back(std::move(changed));
    }
    if (job.walk == 1) {
        pathfinder_.cancel(job.path);
    }
    if (end != JobEnd::Done) {
        Mover& mover = reg.get<Mover>(pawn);
        mover.path.clear();
        mover.next = 0;
    }
    dropCarried(pawn);
    reg.remove<Swim>(pawn);  // called out of the water: it walks or swims off as anyone does
    if ((job.type == JobType::DoBill || job.type == JobType::Operate) && end != JobEnd::Done) {
        returnIngredients(pawn, job);
    }
    if (jobIsLyingDown(job) || job.type == JobType::BedRest) {
        wakeUp(pawn, job);
    }
    Worker& worker = reg.get<Worker>(pawn);
    if (end == JobEnd::Failed) {
        if (job.type != JobType::TendPatient) {
            ++stats_.failedJobs;  // a doctor giving up on a patient who keeps walking (a fight) is not a broken job
        }
        for (const Entity target : {job.thing, job.site}) {
            if (target != kNoEntity) {
                worker.avoid.push_back(AvoidTarget{JobTarget{target, CellPos{}}, now() + avoidSeconds_});
                if (worker.avoid.size() > kMaxAvoid) {
                    worker.avoid.erase(worker.avoid.begin());
                }
            }
        }
        // A job at a cell (gathering, cleaning): the cell is kept away from as a thing would be. Without it a cleaner whose path
        // to a filthy cell kept failing took the same job again two steps later, for game days (year run, seed 7).
        if (jobIsGather(job.type) || job.type == JobType::CleanFilth) {
            worker.avoid.push_back(AvoidTarget{JobTarget{kNoEntity, job.cell}, now() + avoidSeconds_});
            if (worker.avoid.size() > kMaxAvoid) {
                worker.avoid.erase(worker.avoid.begin());
            }
        }
    }
    worker.job = Job{};
    jobEvent(pawn, job, false,
             end == JobEnd::Done ? std::string("done")
                                 : (end == JobEnd::Failed ? "failed: " : "interrupted: ") + why);
}

void JobSystem::jobEvent(Entity pawn, const Job& job, bool started, const std::string& message) {
    Event event;
    event.type = started ? EventType::JobStarted : EventType::JobEnded;
    event.thing = pawn;
    event.def = things_.registry().get<Thing>(pawn).def;
    event.job = job.type;
    event.target = jobIsHandling(job.type) || job.type == JobType::Hunt ? job.site : job.thing;
    event.cell = job.cell;
    event.message = message;
    events_.push_back(std::move(event));
}

void JobSystem::pawnDid(Entity pawn, PawnAction action, Entity target) {
    Event event;
    event.type = EventType::PawnAction;
    event.thing = pawn;
    event.def = things_.registry().get<Thing>(pawn).def;
    event.action = action;
    event.target = target;
    // What the building worked on is made of (for its sound: a steel frame clanks, a wooden one is hammered).
    const entt::registry& reg = things_.registry();
    if (target != kNoEntity && reg.valid(target)) {
        if (const ConstructionSite* site = reg.try_get<ConstructionSite>(target)) {
            event.stuff = site->stuff;
        } else if (const BuiltOf* built = reg.try_get<BuiltOf>(target)) {
            event.stuff = built->stuff;
        }
    }
    events_.push_back(std::move(event));
}

// ---- Commands and outside changes -------------------------------------------------------------

bool JobSystem::setPriority(Entity pawn, DefId workType, int priority, std::string& error) {
    entt::registry& reg = things_.registry();
    WorkSettings* settings = reg.valid(pawn) ? reg.try_get<WorkSettings>(pawn) : nullptr;
    if (settings == nullptr) {
        error = "that pawn doesn't work";
        return false;
    }
    const int index = workTypeIndex(workType);
    if (index < 0 || static_cast<size_t>(index) >= settings->entries.size()) {
        error = "no such work type";
        return false;
    }
    if (priority < 0 || priority > kMaxPriority) {
        error = "a work priority is 0 (off) or 1 to 4";
        return false;
    }
    WorkPriority& entry = settings->entries[static_cast<size_t>(index)];
    if (entry.disabled && priority > 0) {
        error = "that pawn can't do " + workTypes_[static_cast<size_t>(index)].defName + " work";
        return false;
    }
    entry.priority = static_cast<uint8_t>(priority);
    return true;
}

bool JobSystem::takesOrders(Entity pawn, std::string& why) const {
    const entt::registry& reg = things_.registry();
    if (const MentalBreaker* breaker = reg.try_get<MentalBreaker>(pawn); breaker != nullptr && breaker->active) {
        why = "they are having a mental break";
    } else if (reg.all_of<SocialFight>(pawn)) {
        why = "they are in a fist fight";
    } else if (reg.all_of<Prisoner>(pawn)) {
        why = "a prisoner takes no orders";
    } else if (reg.any_of<CaravanMember, PodPassenger, Outing>(pawn)) {
        why = "they are on their way off the map";
    } else {
        return true;
    }
    return false;
}

bool JobSystem::orderHaul(Entity pawn, Entity thing, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Worker, Position, Mover>(pawn)) {
        error = "that isn't a pawn who works";
        return false;
    }
    if (!takesOrders(pawn, error)) {
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "the pawn can't work now (downed or dead)";
        return false;
    }
    if (reg.all_of<PlayerControl>(pawn)) {
        error = "the player is controlling that pawn";
        return false;
    }
    if (!things_.spawned(thing) || !reg.all_of<StackCount>(thing)) {
        error = "that isn't an item on the map";
        return false;
    }
    if (reservedByOther(JobTarget{thing, CellPos{}}, pawn)) {
        error = "another pawn is already using it";
        return false;
    }
    const JobsAirScope air(map_.regions(), ways_, pawn, map_.hasSkyLevel());
    if (!canReach(cellOf(reg.get<Position>(pawn)), cellOf(reg.get<Position>(thing)))) {
        error = "the pawn can't reach it";
        return false;
    }
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "ordered to haul");
    }
    Job job;
    if (!makeHaulJob(*this, pawn, thing, job)) {
        error = "no stockpile has room for it";
        return false;
    }
    job.forced = true;
    startJob(pawn, std::move(job));
    return true;
}

void JobSystem::interrupt(Entity pawn, const std::string& why) {
    const entt::registry& reg = things_.registry();
    if (reg.valid(pawn) && reg.all_of<Worker>(pawn) && reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, why);
    }
}

void JobSystem::forget(Entity thing) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(thing)) {
        return;
    }
    // The pawn carrying it ends its job; what it carried is gone, so there is nothing to drop.
    std::vector<Entity> carriers;
    for (const auto [pawn, carrying] : reg.view<const Carrying>().each()) {
        if (carrying.thing == thing) {
            carriers.push_back(pawn);
        }
    }
    std::sort(carriers.begin(), carriers.end());
    for (const Entity pawn : carriers) {
        reg.remove<Carrying>(pawn);
        if (reg.all_of<Worker>(pawn) && reg.get<Worker>(pawn).job.type != JobType::None) {
            endJob(pawn, JobEnd::Interrupted, "what it carried is gone");
        }
    }
    // A pawn that goes ends its job and puts down what it carries.
    if (reg.all_of<Worker, Mover>(thing) && reg.get<Worker>(thing).job.type != JobType::None) {
        if (reg.all_of<Position>(thing)) {
            endJob(thing, JobEnd::Interrupted, "the pawn is gone");
        } else {
            release(thing, reg.get<Worker>(thing).job);
        }
    }
}

bool JobSystem::afterLoad(std::string& error) {
    entt::registry& reg = things_.registry();
    reservations_.clear();
    contested_.clear();
    std::vector<Entity> workers;
    for (const Entity pawn : reg.view<Worker>()) {
        workers.push_back(pawn);
    }
    std::sort(workers.begin(), workers.end());
    for (const Entity pawn : workers) {
        const Job& job = reg.get<Worker>(pawn).job;
        TargetKey held[kMaxReservations];
        const int heldCount = reservationsOf(job, held);
        for (int i = 0; i < heldCount; ++i) {
            // Two jobs on one target can happen in play (reserve() lets the later one take over), so a file with
            // two is not a bad file: the job that started later keeps the reservation, as it did.
            const auto placed = reservations_.emplace(held[i], pawn);
            if (!placed.second && placed.first->second != pawn) {
                contested_.insert(held[i]);
            }
            if (!placed.second && reg.get<Worker>(placed.first->second).job.startedAt <= job.startedAt) {
                placed.first->second = pawn;
            }
        }
        if (job.type == JobType::Ingest) {
            const Carrying* carrying = reg.try_get<Carrying>(pawn);
            const bool carries = carrying != nullptr && carrying->thing == job.thing;
            if (job.thing == kNoEntity || (job.step > kIngestPickUpStep) != carries) {
                error = "the save has an eating job that doesn't match what the pawn carries";
                return false;
            }
        }
        if (job.type == JobType::DoBill) {
            const Carrying* carrying = reg.try_get<Carrying>(pawn);
            const bool carries = carrying != nullptr && carrying->thing == job.thing && job.thing != kNoEntity;
            const bool shouldCarry = job.step > kDoBillPickUpStep && job.step <= kDoBillDepositStep;
            if (job.site == kNoEntity || job.bill == 0 || shouldCarry != carries ||
                (job.step <= kDoBillDepositStep && job.thing == kNoEntity) ||
                job.picks.size() + 1 > static_cast<size_t>(kMaxReservations)) {
                error = "the save has a bill job that doesn't match what the pawn carries";
                return false;
            }
        }
        if (job.type == JobType::Operate) {
            const Carrying* carrying = reg.try_get<Carrying>(pawn);
            const bool carries = carrying != nullptr && carrying->thing == job.thing && job.thing != kNoEntity;
            const bool shouldCarry = job.step > kOperatePickUpStep && job.step <= kOperateDepositStep && job.thing != kNoEntity;
            if (job.site == kNoEntity || job.bill == 0 || shouldCarry != carries ||
                job.picks.size() + 1 > static_cast<size_t>(kMaxReservations)) {
                error = "the save has an operation job that doesn't match what the pawn carries";
                return false;
            }
        }
        if (job.type == JobType::HaulToCell || job.type == JobType::DeliverResources || job.type == JobType::Refuel ||
            job.type == JobType::RepairGear || job.type == JobType::LoadPod || job.type == JobType::LoadBoat || job.type == JobType::LayTable) {
            const Carrying* carrying = reg.try_get<Carrying>(pawn);
            const bool carries = carrying != nullptr && carrying->thing == job.thing;
            const uint8_t pickUpStep = job.type == JobType::HaulToCell        ? kJobsHaulPickUpStep
                                       : job.type == JobType::DeliverResources ? kJobsDeliverPickUpStep
                                                                               : job.type == JobType::Refuel || job.type == JobType::LayTable ? kRefuelPickUpStep
                                                                               : job.type == JobType::LoadPod ? kLoadPodPickUpStep
                                                                               : job.type == JobType::LoadBoat ? kLoadBoatPickUpStep
                                                                                                              : kGearPickUpStep;
            if (job.thing == kNoEntity || (job.step > pickUpStep) != carries) {
                error = "the save has a carrying job that doesn't match what the pawn carries";
                return false;
            }
        }
        if (job.type == JobType::StringWire) {
            const Carrying* carrying = reg.try_get<Carrying>(pawn);
            const bool carries = carrying != nullptr && carrying->thing == job.thing;
            if ((job.step <= kRefuelPickUpStep && (carries || job.thing == kNoEntity)) ||
                (job.step == kRefuelPickUpStep + 1 && !carries) || (job.step >= kWireFirstEndStep && job.thing != kNoEntity && !carries)) {
                error = "the save has a wire job that doesn't match what the pawn carries";
                return false;
            }
        }
        if ((job.type == JobType::BuildFrame || job.type == JobType::Deconstruct) && job.thing == kNoEntity) {
            error = "the save has a building job with nothing to work on";
            return false;
        }
        if ((job.type == JobType::DeliverResources || job.type == JobType::Refuel || job.type == JobType::RepairGear ||
             job.type == JobType::MendWorn || job.type == JobType::LayTable) &&
            job.site == kNoEntity) {
            error = "the save has a delivery with nowhere to deliver";
            return false;
        }
        if (job.type != JobType::None && !reg.all_of<Mover>(pawn)) {
            error = "the save has a job on something that can't walk";
            return false;
        }
        if (job.walk == 1 && pathfinder_.status(job.path) == PathStatus::Unknown) {
            error = "the save has a pawn waiting for a path nobody is looking for";
            return false;
        }
    }
    return true;
}

Entity JobSystem::carryingPawn(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
    if (worker == nullptr) {
        return kNoEntity;
    }
    const Job& job = worker->job;
    const JobsSteps steps = jobsStepsOf(job.type);
    if (job.step >= steps.count || !reg.valid(job.thing)) {
        return kNoEntity;
    }
    const JobStepKind kind = steps.steps[job.step];
    // A timed lift (once it has started) and lay count too: the body is on its way up or down (pawn-carry.md).
    if (kind == JobStepKind::CarryPawn || (kind == JobStepKind::LiftPawn && job.progress > 0.0f && liftSteps_ > 0) ||
        (kind == JobStepKind::LayPawn && laySteps_ > 0)) {
        return job.thing;
    }
    return kNoEntity;
}

CarryView JobSystem::carryView(Entity pawn) const {
    CarryView v;
    if (carryingPawn(pawn) == kNoEntity) {
        return v;
    }
    const Job& job = things_.registry().get<Worker>(pawn).job;
    const JobStepKind kind = jobsStepsOf(job.type).steps[job.step];
    v.front = job.count == 1 && (job.type == JobType::Rescue || job.type == JobType::CapturePrisoner);
    if (kind == JobStepKind::LiftPawn) {
        v.phase = CarryPhase::Lift;
        v.share = std::clamp(job.progress / static_cast<float>(std::max(1, v.front ? frontLiftSteps_ : liftSteps_)), 0.0f, 1.0f);
    } else if (kind == JobStepKind::LayPawn) {
        v.phase = CarryPhase::Lay;
        v.share = std::clamp(job.progress / static_cast<float>(std::max(1, v.front ? frontLaySteps_ : laySteps_)), 0.0f, 1.0f);
        v.toX = static_cast<float>(job.cell.x) + 0.5f;
        v.toY = static_cast<float>(job.cell.y) + 0.5f;
        v.toBed = things_.spawned(job.chair);
    } else {
        v.phase = CarryPhase::Carry;
        v.share = 1.0f;
    }
    return v;
}

}  // namespace colony
