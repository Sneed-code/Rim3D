// Small helpers for the bridge types: commands, events and the snapshot.
#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <cstddef>
#include <type_traits>
#include <utility>
#include <variant>

namespace colony {

namespace {

// The newest commands' names, apart from commandName's chain: MSVC stops at 128 nested blocks (C1061), and that chain
// is at the limit. New commands go here.
template <typename Type>
const char* bridgeLateCommandName() {
    if constexpr (std::is_same_v<Type, TradePersonCommand>) {
        return "TradePerson";
    } else if constexpr (std::is_same_v<Type, ScannerCommand>) {
        return "Scanner";
    } else if constexpr (std::is_same_v<Type, InventoryCommand>) {
        return "Inventory";
    } else if constexpr (std::is_same_v<Type, SetOutfitFightGearCommand>) {
        return "SetOutfitFightGear";
    } else if constexpr (std::is_same_v<Type, SetOutfitLookCommand>) {
        return "SetOutfitLook";
    } else if constexpr (std::is_same_v<Type, HideGearCommand>) {
        return "HideGear";
    } else if constexpr (std::is_same_v<Type, GearChoiceCommand>) {
        return "GearChoice";
    } else if constexpr (std::is_same_v<Type, RestoreZoneCommand>) {
        return "RestoreZone";
    } else if constexpr (std::is_same_v<Type, ShieldCommand>) {
        return "Shield";
    } else if constexpr (std::is_same_v<Type, SetWorkSquareCommand>) {
        return "SetWorkSquare";
    } else if constexpr (std::is_same_v<Type, SetDayLengthCommand>) {
        return "SetDayLength";
    } else if constexpr (std::is_same_v<Type, SleepCommand>) {
        return "Sleep";
    } else if constexpr (std::is_same_v<Type, PatchCommand>) {
        return "Patch";
    } else if constexpr (std::is_same_v<Type, SetAlertCommand>) {
        return "SetAlert";
    } else if constexpr (std::is_same_v<Type, LevelEarthCommand>) {
        return "LevelEarth";
    } else if constexpr (std::is_same_v<Type, CancelEarthworksCommand>) {
        return "CancelEarthworks";
    } else if constexpr (std::is_same_v<Type, UnstuckCommand>) {
        return "Unstuck";
    } else if constexpr (std::is_same_v<Type, PrioritizeWorkCommand>) {
        return "PrioritizeWork";
    } else if constexpr (std::is_same_v<Type, SetRepairCommand>) {
        return "SetRepair";
    } else if constexpr (std::is_same_v<Type, ThingMarkCommand>) {
        return "ThingMark";
    } else if constexpr (std::is_same_v<Type, GodModeCommand>) {
        return "GodMode";
    } else if constexpr (std::is_same_v<Type, CycloneCommand>) {
        return "Cyclone";
    } else if constexpr (std::is_same_v<Type, MountCallCommand>) {
        return "MountCall";
    } else if constexpr (std::is_same_v<Type, VolcanoCommand>) {
        return "Volcano";
    } else if constexpr (std::is_same_v<Type, DevEventCommand>) {
        return "DevEvent";
    } else if constexpr (std::is_same_v<Type, QuestTuningCommand>) {
        return "QuestTuning";
    } else if constexpr (std::is_same_v<Type, AbilityTuningCommand>) {
        return "AbilityTuning";
    } else if constexpr (std::is_same_v<Type, TravelToPointCommand>) {
        return "TravelToPoint";
    } else if constexpr (std::is_same_v<Type, ClaimPlaceCommand>) {
        return "ClaimPlace";
    } else if constexpr (std::is_same_v<Type, SetCombatOptionsCommand>) {
        return "SetCombatOptions";
    } else if constexpr (std::is_same_v<Type, GatheringCommand>) {
        return "Gathering";
    } else if constexpr (std::is_same_v<Type, WireCommand>) {
        return "Wire";
    } else if constexpr (std::is_same_v<Type, WaterOrderCommand>) {
        return "WaterOrder";
    } else if constexpr (std::is_same_v<Type, RoadCommand>) {
        return "Road";
    } else if constexpr (std::is_same_v<Type, DepartmentCommand>) {
        return "Department";
    } else if constexpr (std::is_same_v<Type, FacilityCommand>) {
        return "Facility";
    } else if constexpr (std::is_same_v<Type, SpecialOrderCommand>) {
        return "SpecialOrder";
    } else if constexpr (std::is_same_v<Type, AssaultCommand>) {
        return "Assault";
    } else if constexpr (std::is_same_v<Type, AllyCommand>) {
        return "Ally";
    } else if constexpr (std::is_same_v<Type, ConvoyCommand>) {
        return "Convoy";
    } else if constexpr (std::is_same_v<Type, TrafficCommand>) {
        return "Traffic";
    } else if constexpr (std::is_same_v<Type, CommanderCommand>) {
        return "Commander";
    } else if constexpr (std::is_same_v<Type, SquadCommand>) {
        return "Squad";
    } else if constexpr (std::is_same_v<Type, PartyCommand>) {
        return "Party";
    } else if constexpr (std::is_same_v<Type, DraftOrderCommand>) {
        return "DraftOrder";
    } else if constexpr (std::is_same_v<Type, MoveBuildingCommand>) {
        return "MoveBuilding";
    } else if constexpr (std::is_same_v<Type, OutingCommand>) {
        return "Outing";
    } else if constexpr (std::is_same_v<Type, MapCommand>) {
        return "Map";
    } else if constexpr (std::is_same_v<Type, SetRoofAreaCommand>) {
        return "SetRoofArea";
    } else if constexpr (std::is_same_v<Type, JumpCommand>) {
        return "Jump";
    } else if constexpr (std::is_same_v<Type, SlideCommand>) {
        return "Slide";
    } else if constexpr (std::is_same_v<Type, GliderCommand>) {
        return "Glider";
    } else if constexpr (std::is_same_v<Type, AbilityCommand>) {
        return "Ability";
    } else if constexpr (std::is_same_v<Type, SlaveCommand>) {
        return "SlaveOrder";
    } else if constexpr (std::is_same_v<Type, JetJumpCommand>) {
        return "JetJump";
    } else if constexpr (std::is_same_v<Type, AircraftCommand>) {
        return "Aircraft";
    } else if constexpr (std::is_same_v<Type, PilotCommand>) {
        return "Pilot";
    } else if constexpr (std::is_same_v<Type, CoverCommand>) {
        return "Cover";
    } else if constexpr (std::is_same_v<Type, ExecuteCommand>) {
        return "Execute";
    } else if constexpr (std::is_same_v<Type, BodyLiesCommand>) {
        return "BodyLies";
    } else if constexpr (std::is_same_v<Type, CarryPawnCommand>) {
        return "CarryPawn";
    } else if constexpr (std::is_same_v<Type, CoverAimCommand>) {
        return "CoverAim";
    } else if constexpr (std::is_same_v<Type, SetGaitCommand>) {
        return "SetGait";
    } else if constexpr (std::is_same_v<Type, SetWorkGroupCommand>) {
        return "SetWorkGroup";
    } else if constexpr (std::is_same_v<Type, SetGrimeCommand>) {
        return "SetGrime";
    } else if constexpr (std::is_same_v<Type, EditColonistCommand>) {
        return "EditColonist";
    } else if constexpr (std::is_same_v<Type, SetColonistTraitsCommand>) {
        return "SetColonistTraits";
    } else {
        // FocusCommand, RideCommand and SetFightResponseCommand are named before the visit (commandName).
        static_assert(std::is_same_v<Type, RerollColonistCommand> || std::is_same_v<Type, SetLandingZoneCommand> ||
                          std::is_same_v<Type, FocusCommand> || std::is_same_v<Type, RideCommand> || std::is_same_v<Type, SetFightResponseCommand>,
                      "name every command type");
        return std::is_same_v<Type, SetLandingZoneCommand> ? "SetLandingZone" : "RerollColonist";
    }
}

}  // namespace

const char* commandName(const Command& command) {
    if (std::holds_alternative<RideCommand>(command)) {
        return "Ride";  // outside the chain below (MSVC's nesting limit)
    }
    if (std::holds_alternative<FocusCommand>(command)) {
        return "Focus";
    }
    if (std::holds_alternative<SetFightResponseCommand>(command)) {
        return "SetFightResponse";
    }
    return std::visit(
        [](const auto& c) -> const char* {
            using Type = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<Type, SpawnThingCommand>) {
                return "SpawnThing";
            } else if constexpr (std::is_same_v<Type, DestroyThingCommand>) {
                return "DestroyThing";
            } else if constexpr (std::is_same_v<Type, DamagePawnCommand>) {
                return "DamagePawn";
            } else if constexpr (std::is_same_v<Type, TendPawnCommand>) {
                return "TendPawn";
            } else if constexpr (std::is_same_v<Type, SetWorkPriorityCommand>) {
                return "SetWorkPriority";
            } else if constexpr (std::is_same_v<Type, CreateStockpileCommand>) {
                return "CreateStockpile";
            } else if constexpr (std::is_same_v<Type, RemoveZoneCellsCommand>) {
                return "RemoveZoneCells";
            } else if constexpr (std::is_same_v<Type, SetStockpilePriorityCommand>) {
                return "SetStockpilePriority";
            } else if constexpr (std::is_same_v<Type, SetStockpileAllowedCommand>) {
                return "SetStockpileAllowed";
            } else if constexpr (std::is_same_v<Type, OrderHaulCommand>) {
                return "OrderHaul";
            } else if constexpr (std::is_same_v<Type, ControlPawnCommand>) {
                return "ControlPawn";
            } else if constexpr (std::is_same_v<Type, DirectMoveCommand>) {
                return "DirectMove";
            } else if constexpr (std::is_same_v<Type, SetScheduleCommand>) {
                return "SetSchedule";
            } else if constexpr (std::is_same_v<Type, AssignBedCommand>) {
                return "AssignBed";
            } else if constexpr (std::is_same_v<Type, PlaceBlueprintCommand>) {
                return "PlaceBlueprint";
            } else if constexpr (std::is_same_v<Type, CancelBuildCommand>) {
                return "CancelBuild";
            } else if constexpr (std::is_same_v<Type, DeconstructCommand>) {
                return "Deconstruct";
            } else if constexpr (std::is_same_v<Type, EquipCommand>) {
                return "Equip";
            } else if constexpr (std::is_same_v<Type, ShootCommand>) {
                return "Shoot";
            } else if constexpr (std::is_same_v<Type, SetStanceCommand>) {
                return "SetStance";
            } else if constexpr (std::is_same_v<Type, DesignateCommand>) {
                return "Designate";
            } else if constexpr (std::is_same_v<Type, CancelDesignationsCommand>) {
                return "CancelDesignations";
            } else if constexpr (std::is_same_v<Type, DraftCommand>) {
                return "Draft";
            } else if constexpr (std::is_same_v<Type, MoveOrderCommand>) {
                return "MoveOrder";
            } else if constexpr (std::is_same_v<Type, AttackOrderCommand>) {
                return "AttackOrder";
            } else if constexpr (std::is_same_v<Type, SetFactionCommand>) {
                return "SetFaction";
            } else if constexpr (std::is_same_v<Type, SetLineageCommand>) {
                return "SetLineage";
            } else if constexpr (std::is_same_v<Type, ReloadCommand>) {
                return "Reload";
            } else if constexpr (std::is_same_v<Type, AddBillCommand>) {
                return "AddBill";
            } else if constexpr (std::is_same_v<Type, RemoveBillCommand>) {
                return "RemoveBill";
            } else if constexpr (std::is_same_v<Type, SetBillCommand>) {
                return "SetBill";
            } else if constexpr (std::is_same_v<Type, HandsOnCommand>) {
                return "HandsOn";
            } else if constexpr (std::is_same_v<Type, FlickCommand>) {
                return "Flick";
            } else if constexpr (std::is_same_v<Type, PlaceFloorCommand>) {
                return "PlaceFloor";
            } else if constexpr (std::is_same_v<Type, AddFilthCommand>) {
                return "AddFilth";
            } else if constexpr (std::is_same_v<Type, SetThermostatCommand>) {
                return "SetThermostat";
            } else if constexpr (std::is_same_v<Type, TakeDrugCommand>) {
                return "TakeDrug";
            } else if constexpr (std::is_same_v<Type, SetDrugPolicyCommand>) {
                return "SetDrugPolicy";
            } else if constexpr (std::is_same_v<Type, SetDrugPolicyEntryCommand>) {
                return "SetDrugPolicyEntry";
            } else if constexpr (std::is_same_v<Type, SetRefuelCommand>) {
                return "SetRefuel";
            } else if constexpr (std::is_same_v<Type, SetBillOptionsCommand>) {
                return "SetBillOptions";
            } else if constexpr (std::is_same_v<Type, MoveBillCommand>) {
                return "MoveBill";
            } else if constexpr (std::is_same_v<Type, ClimbCommand>) {
                return "Climb";
            } else if constexpr (std::is_same_v<Type, AddOperationCommand>) {
                return "AddOperation";
            } else if constexpr (std::is_same_v<Type, RemoveOperationCommand>) {
                return "RemoveOperation";
            } else if constexpr (std::is_same_v<Type, ShortCircuitCommand>) {
                return "ShortCircuit";
            } else if constexpr (std::is_same_v<Type, SetResearchCommand>) {
                return "SetResearch";
            } else if constexpr (std::is_same_v<Type, UnlockResearchCommand>) {
                return "UnlockResearch";
            } else if constexpr (std::is_same_v<Type, ThrowCommand>) {
                return "Throw";
            } else if constexpr (std::is_same_v<Type, ExplodeCommand>) {
                return "Explode";
            } else if constexpr (std::is_same_v<Type, StartRaidCommand>) {
                return "StartRaid";
            } else if constexpr (std::is_same_v<Type, StartThreatCommand>) {
                return "StartThreat";
            } else if constexpr (std::is_same_v<Type, SoundAlarmCommand>) {
                return "SoundAlarm";
            } else if constexpr (std::is_same_v<Type, SetDefenseRoleCommand>) {
                return "SetDefenseRole";
            } else if constexpr (std::is_same_v<Type, MarkShelterCommand>) {
                return "MarkShelter";
            } else if constexpr (std::is_same_v<Type, MarkAnimalCommand>) {
                return "MarkAnimal";
            } else if constexpr (std::is_same_v<Type, MarkAnimalsInAreaCommand>) {
                return "MarkAnimalsInArea";
            } else if constexpr (std::is_same_v<Type, SetAnimalNameCommand>) {
                return "SetAnimalName";
            } else if constexpr (std::is_same_v<Type, SetTrainingCommand>) {
                return "SetTraining";
            } else if constexpr (std::is_same_v<Type, CreateAnimalZoneCommand>) {
                return "CreateAnimalZone";
            } else if constexpr (std::is_same_v<Type, RemoveAnimalZoneCellsCommand>) {
                return "RemoveAnimalZoneCells";
            } else if constexpr (std::is_same_v<Type, AssignAnimalZoneCommand>) {
                return "AssignAnimalZone";
            } else if constexpr (std::is_same_v<Type, SetBreedingCommand>) {
                return "SetBreeding";
            } else if constexpr (std::is_same_v<Type, MeleeCommand>) {
                return "Melee";
            } else if constexpr (std::is_same_v<Type, DodgeRollCommand>) {
                return "DodgeRoll";
            } else if constexpr (std::is_same_v<Type, SetOutfitCommand>) {
                return "SetOutfit";
            } else if constexpr (std::is_same_v<Type, EditOutfitCommand>) {
                return "EditOutfit";
            } else if constexpr (std::is_same_v<Type, AddOutfitCommand>) {
                return "AddOutfit";
            } else if constexpr (std::is_same_v<Type, RemoveOutfitCommand>) {
                return "RemoveOutfit";
            } else if constexpr (std::is_same_v<Type, StripCommand>) {
                return "Strip";
            } else if constexpr (std::is_same_v<Type, RepairGearCommand>) {
                return "RepairGear";
            } else if constexpr (std::is_same_v<Type, FitUpgradeCommand>) {
                return "FitUpgrade";
            } else if constexpr (std::is_same_v<Type, InteractCommand>) {
                return "Interact";
            } else if constexpr (std::is_same_v<Type, SuggestConcubineCommand>) {
                return "SuggestConcubine";
            } else if constexpr (std::is_same_v<Type, ConcubineRoleCommand>) {
                return "ConcubineRole";
            } else if constexpr (std::is_same_v<Type, SetWeatherCommand>) {
                return "SetWeather";
            } else if constexpr (std::is_same_v<Type, SpendTalentPointCommand>) {
                return "SpendTalentPoint";
            } else if constexpr (std::is_same_v<Type, RearmTrapCommand>) {
                return "RearmTrap";
            } else if constexpr (std::is_same_v<Type, CreateGrowingZoneCommand>) {
                return "CreateGrowingZone";
            } else if constexpr (std::is_same_v<Type, RemoveGrowingZoneCellsCommand>) {
                return "RemoveGrowingZoneCells";
            } else if constexpr (std::is_same_v<Type, SetGrowingZoneCropCommand>) {
                return "SetGrowingZoneCrop";
            } else if constexpr (std::is_same_v<Type, UseTalentMoveCommand>) {
                return "UseTalentMove";
            } else if constexpr (std::is_same_v<Type, AddTalentXpCommand>) {
                return "AddTalentXp";
            } else if constexpr (std::is_same_v<Type, CarryWeaponCommand>) {
                return "CarryWeapon";
            } else if constexpr (std::is_same_v<Type, SetNarratorCommand>) {
                return "SetNarrator";
            } else if constexpr (std::is_same_v<Type, FireIncidentCommand>) {
                return "FireIncident";
            } else if constexpr (std::is_same_v<Type, SwitchWeaponCommand>) {
                return "SwitchWeapon";
            } else if constexpr (std::is_same_v<Type, IgniteCommand>) {
                return "Ignite";
            } else if constexpr (std::is_same_v<Type, SetHomeAreaCommand>) {
                return "SetHomeArea";
            } else if constexpr (std::is_same_v<Type, SetMedicalCareCommand>) {
                return "SetMedicalCare";
            } else if constexpr (std::is_same_v<Type, SetPrisonerModeCommand>) {
                return "SetPrisonerMode";
            } else if constexpr (std::is_same_v<Type, SetPrisonBedCommand>) {
                return "SetPrisonBed";
            } else if constexpr (std::is_same_v<Type, ArrestCommand>) {
                return "Arrest";
            } else if constexpr (std::is_same_v<Type, StartVisitCommand>) {
                return "StartVisit";
            } else if constexpr (std::is_same_v<Type, TradeCommand>) {
                return "Trade";
            } else if constexpr (std::is_same_v<Type, AdjustGoodwillCommand>) {
                return "AdjustGoodwill";
            } else if constexpr (std::is_same_v<Type, GiftCommand>) {
                return "Gift";
            } else if constexpr (std::is_same_v<Type, PlaceUpperFloorCommand>) {
                return "PlaceUpperFloor";
            } else if constexpr (std::is_same_v<Type, StartMentalBreakCommand>) {
                return "StartMentalBreak";
            } else if constexpr (std::is_same_v<Type, CreateAreaCommand>) {
                return "CreateArea";
            } else if constexpr (std::is_same_v<Type, PaintAreaCommand>) {
                return "PaintArea";
            } else if constexpr (std::is_same_v<Type, DeleteAreaCommand>) {
                return "DeleteArea";
            } else if constexpr (std::is_same_v<Type, AssignAreaCommand>) {
                return "AssignArea";
            } else if constexpr (std::is_same_v<Type, ContractDiseaseCommand>) {
                return "ContractDisease";
            } else if constexpr (std::is_same_v<Type, EndMentalBreakCommand>) {
                return "EndMentalBreak";
            } else if constexpr (std::is_same_v<Type, StartStrategyRaidCommand>) {
                return "StartStrategyRaid";
            } else if constexpr (std::is_same_v<Type, ShipCommand>) {
                return "Ship";
            } else if constexpr (std::is_same_v<Type, StarshipCommand>) {
                return "Starship";
            } else if constexpr (std::is_same_v<Type, QuestCommand>) {
                return "Quest";
            } else if constexpr (std::is_same_v<Type, AttuneCommand>) {
                return "Attune";
            } else if constexpr (std::is_same_v<Type, LearnPowerCommand>) {
                return "LearnPower";
            } else if constexpr (std::is_same_v<Type, CastPowerCommand>) {
                return "CastPower";
            } else if constexpr (std::is_same_v<Type, SkipNightCommand>) {
                return "SkipNight";
            } else if constexpr (std::is_same_v<Type, FastTravelCommand>) {
                return "FastTravel";
            } else if constexpr (std::is_same_v<Type, CancelSkipCommand>) {
                return "CancelSkip";
            } else if constexpr (std::is_same_v<Type, CaravanCommand>) {
                return "Caravan";
            } else if constexpr (std::is_same_v<Type, ArtilleryCommand>) {
                return "Artillery";
            } else if constexpr (std::is_same_v<Type, CommsCommand>) {
                return "Comms";
            } else {
                // Nested, not one more else-if: MSVC stops at 128 nested blocks (C1061).
                if constexpr (std::is_same_v<Type, PodCommand>) {
                    return "Pod";
                } else {
                    return bridgeLateCommandName<Type>();  // its own chain: this one is at MSVC's limit
                }
            }
        },
        command);
}

namespace {

// Tries each command type in turn. Prefixed because Unreal's unity builds merge .cpp files.
template <size_t I = 0>
bool bridgeCommandFromName(const std::string& name, Command& out) {
    if constexpr (I < std::variant_size_v<Command>) {
        Command blank{std::in_place_index<I>};
        if (name == commandName(blank)) {
            out = std::move(blank);
            return true;
        }
        return bridgeCommandFromName<I + 1>(name, out);
    } else {
        return false;
    }
}

}  // namespace

bool commandFromName(const std::string& name, Command& out) {
    return bridgeCommandFromName(name, out);
}

const char* eventTypeName(EventType type) {
    switch (type) {
        case EventType::PawnGlided: return "PawnGlided";
        case EventType::ThingSpawned: return "ThingSpawned";
        case EventType::ThingDespawned: return "ThingDespawned";
        case EventType::ThingDestroyed: return "ThingDestroyed";
        case EventType::CommandFailed: return "CommandFailed";
        case EventType::PawnInjured: return "PawnInjured";
        case EventType::PawnPartLost: return "PawnPartLost";
        case EventType::PawnDowned: return "PawnDowned";
        case EventType::PawnGotUp: return "PawnGotUp";
        case EventType::PawnDied: return "PawnDied";
        case EventType::JobStarted: return "JobStarted";
        case EventType::JobEnded: return "JobEnded";
        case EventType::PawnAction: return "PawnAction";
        case EventType::PawnAte: return "PawnAte";
        case EventType::PawnWokeUp: return "PawnWokeUp";
        case EventType::CellMined: return "CellMined";
        case EventType::PlantRemoved: return "PlantRemoved";
        case EventType::PlantHarvested: return "PlantHarvested";
        case EventType::DesignationsChanged: return "DesignationsChanged";
        case EventType::FrameStarted: return "FrameStarted";
        case EventType::PawnMoodBand: return "PawnMoodBand";
        case EventType::ShotFired: return "ShotFired";
        case EventType::ProjectileHit: return "ProjectileHit";
        case EventType::RecipeDone: return "RecipeDone";
        case EventType::PowerChanged: return "PowerChanged";
        case EventType::ShortCircuit: return "ShortCircuit";
        case EventType::ItemSpoiled: return "ItemSpoiled";
        case EventType::PawnPoisoned: return "PawnPoisoned";
        case EventType::ResearchDone: return "ResearchDone";
        case EventType::GrenadeThrown: return "GrenadeThrown";
        case EventType::GrenadeLanded: return "GrenadeLanded";
        case EventType::Explosion: return "Explosion";
        case EventType::PawnKnockedDown: return "PawnKnockedDown";
        case EventType::BodyThrown: return "BodyThrown";
        case EventType::BodyImpact: return "BodyImpact";
        case EventType::Mind: return "Mind";
        case EventType::ThingImpact: return "ThingImpact";
        case EventType::Spell: return "Spell";
        case EventType::Martial: return "Martial";
        case EventType::PawnDismembered: return "PawnDismembered";
        case EventType::WindowBroken: return "WindowBroken";
        case EventType::MagnetGrabbed: return "MagnetGrabbed";
        case EventType::MagnetDropped: return "MagnetDropped";
        case EventType::MagnetShock: return "MagnetShock";
        case EventType::MagnetImpact: return "MagnetImpact";
        case EventType::PodOpened: return "PodOpened";
        case EventType::PodExited: return "PodExited";
        case EventType::DomeBlocked: return "DomeBlocked";
        case EventType::DomeBroken: return "DomeBroken";
        case EventType::DomeRestored: return "DomeRestored";
        case EventType::BeltBlocked: return "BeltBlocked";
        case EventType::BeltBroken: return "BeltBroken";
        case EventType::BeltRaised: return "BeltRaised";
        case EventType::EmpBlast: return "EmpBlast";
        case EventType::MechHacked: return "MechHacked";
        case EventType::MechMoveStruck: return "MechMoveStruck";
        case EventType::FacilityNote: return "FacilityNote";
        case EventType::AnimalNuzzled: return "AnimalNuzzled";
        case EventType::SkyFallLanded: return "SkyFallLanded";
        case EventType::ClusterNoticed: return "ClusterNoticed";
        case EventType::ClusterWoke: return "ClusterWoke";
        case EventType::ClusterBeaten: return "ClusterBeaten";
        case EventType::PawnFlew: return "PawnFlew";
        case EventType::NestNews: return "NestNews";
        case EventType::ColonistStranded: return "ColonistStranded";
        case EventType::WireStrung: return "WireStrung";
        case EventType::WireBroke: return "WireBroke";
        case EventType::WireShock: return "WireShock";
        case EventType::WindowChanged: return "WindowChanged";
        case EventType::PrisonerEnslaved: return "PrisonerEnslaved";
        case EventType::SlaveSuppressed: return "SlaveSuppressed";
        case EventType::SlaveRebellion: return "SlaveRebellion";
        case EventType::SlaveEmancipated: return "SlaveEmancipated";
        case EventType::RaidArrived: return "RaidArrived";
        case EventType::RaidDeed: return "RaidDeed";
        case EventType::SquadChanged: return "SquadChanged";
        case EventType::ArmyOrder: return "ArmyOrder";
        case EventType::AlarmChanged: return "AlarmChanged";
        case EventType::PawnLeftMap: return "PawnLeftMap";
        case EventType::DropPodLanded: return "DropPodLanded";
        case EventType::SappersBreaking: return "SappersBreaking";
        case EventType::ItemStolen: return "ItemStolen";
        case EventType::PawnKidnapped: return "PawnKidnapped";
        case EventType::RoofCollapsed: return "RoofCollapsed";
        case EventType::CityBroke: return "CityBroke";
        case EventType::AnimalTamed: return "AnimalTamed";
        case EventType::AnimalReleased: return "AnimalReleased";
        case EventType::AnimalTrained: return "AnimalTrained";
        case EventType::AnimalAttemptFailed: return "AnimalAttemptFailed";
        case EventType::AnimalSlaughtered: return "AnimalSlaughtered";
        case EventType::AnimalStarved: return "AnimalStarved";
        case EventType::MeleeSwing: return "MeleeSwing";
        case EventType::MeleeHit: return "MeleeHit";
        case EventType::PawnTended: return "PawnTended";
        case EventType::PawnScarred: return "PawnScarred";
        case EventType::PawnSick: return "PawnSick";
        case EventType::PawnRecovered: return "PawnRecovered";
        case EventType::ApparelDestroyed: return "ApparelDestroyed";
        case EventType::WeatherChanged: return "WeatherChanged";
        case EventType::SeasonChanged: return "SeasonChanged";
        case EventType::TalentPoint: return "TalentPoint";
        case EventType::TalentMoveUsed: return "TalentMoveUsed";
        case EventType::AnimalMated: return "AnimalMated";
        case EventType::AnimalBorn: return "AnimalBorn";
        case EventType::EggLaid: return "EggLaid";
        case EventType::EggStrain: return "EggStrain";
        case EventType::Gaze: return "Gaze";
        case EventType::EggHatched: return "EggHatched";
        case EventType::AnimalGathered: return "AnimalGathered";
        case EventType::TrapSprung: return "TrapSprung";
        case EventType::TrapRearmed: return "TrapRearmed";
        case EventType::WeaponSwitched: return "WeaponSwitched";
        case EventType::PlantSown: return "PlantSown";
        case EventType::Letter: return "Letter";
        case EventType::SiteEntered: return "SiteEntered";
        case EventType::SiteClueRead: return "SiteClueRead";
        case EventType::SiteItemTaken: return "SiteItemTaken";
        case EventType::SiteThingUsed: return "SiteThingUsed";
        case EventType::SiteGateOpened: return "SiteGateOpened";
        case EventType::PersonaSpoke: return "PersonaSpoke";
        case EventType::SiteCleared: return "SiteCleared";
        case EventType::SiteClaimed: return "SiteClaimed";
        case EventType::QuestChoice: return "QuestChoice";
        case EventType::FireStarted: return "FireStarted";
        case EventType::FireOut: return "FireOut";
        case EventType::PawnCaughtFire: return "PawnCaughtFire";
        case EventType::PawnFireOut: return "PawnFireOut";
        case EventType::PrisonerCaptured: return "PrisonerCaptured";
        case EventType::PrisonerChatted: return "PrisonerChatted";
        case EventType::PrisonerRecruited: return "PrisonerRecruited";
        case EventType::PrisonerReleased: return "PrisonerReleased";
        case EventType::PrisonerExecuted: return "PrisonerExecuted";
        case EventType::Execution: return "Execution";
        case EventType::ArrestResisted: return "ArrestResisted";
        case EventType::OrganHarvested: return "OrganHarvested";
        case EventType::PrisonBreak: return "PrisonBreak";
        case EventType::Interaction: return "Interaction";
        case EventType::BondChanged: return "BondChanged";
        case EventType::SocialFight: return "SocialFight";
        case EventType::PowerCast: return "PowerCast";
        case EventType::OutOfFuel: return "OutOfFuel";
        case EventType::Refueled: return "Refueled";
        case EventType::FirefoamPopped: return "FirefoamPopped";
        case EventType::GearRepaired: return "GearRepaired";
        case EventType::WeaponUpgraded: return "WeaponUpgraded";
        case EventType::AnimalHunted: return "AnimalHunted";
        case EventType::AnimalButchered: return "AnimalButchered";
        case EventType::DeepDepositFound: return "DeepDepositFound";
        case EventType::OreLumpFound: return "OreLumpFound";
        case EventType::Lovin: return "Lovin";
        case EventType::PawnStaggered: return "PawnStaggered";
        case EventType::ShieldBlocked: return "ShieldBlocked";
        case EventType::DeepPortionDrilled: return "DeepPortionDrilled";
        case EventType::PawnMentalBreak: return "PawnMentalBreak";
        case EventType::PawnMentalBreakEnded: return "PawnMentalBreakEnded";
        case EventType::PawnInsulted: return "PawnInsulted";
        case EventType::PawnLeftColony: return "PawnLeftColony";
        case EventType::VisitArrived: return "VisitArrived";
        case EventType::VisitLeft: return "VisitLeft";
        case EventType::TradeDone: return "TradeDone";
        case EventType::GoodwillChanged: return "GoodwillChanged";
        case EventType::PawnTookDrug: return "PawnTookDrug";
        case EventType::PawnAddicted: return "PawnAddicted";
        case EventType::AddictionCured: return "AddictionCured";
        case EventType::DrugOverdose: return "DrugOverdose";
        case EventType::DisasterStarted: return "DisasterStarted";
        case EventType::DisasterEnded: return "DisasterEnded";
        case EventType::LightningStrike: return "LightningStrike";
        case EventType::QuestOffered: return "QuestOffered";
        case EventType::QuestAccepted: return "QuestAccepted";
        case EventType::QuestDeclined: return "QuestDeclined";
        case EventType::QuestExpired: return "QuestExpired";
        case EventType::QuestCompleted: return "QuestCompleted";
        case EventType::QuestFailed: return "QuestFailed";
        case EventType::StoryStepDone: return "StoryStepDone";
        case EventType::StoryLogFound: return "StoryLogFound";
        case EventType::StoryScene: return "StoryScene";
        case EventType::InspirationStarted: return "InspirationStarted";
        case EventType::InspirationEnded: return "InspirationEnded";
        case EventType::ShipReactorStarted: return "ShipReactorStarted";
        case EventType::ShipWave: return "ShipWave";
        case EventType::ShipReactorReady: return "ShipReactorReady";
        case EventType::ShipReactorLost: return "ShipReactorLost";
        case EventType::ShipLaunched: return "ShipLaunched";
        case EventType::StarshipSectionDone: return "StarshipSectionDone";
        case EventType::StarshipChanged: return "StarshipChanged";
        case EventType::OperationDone: return "OperationDone";
        case EventType::CaravanFormed: return "CaravanFormed";
        case EventType::CaravanMemberLost: return "CaravanMemberLost";
        case EventType::CaravanCancelled: return "CaravanCancelled";
        case EventType::CaravanDeparted: return "CaravanDeparted";
        case EventType::CaravanArrived: return "CaravanArrived";
        case EventType::CaravanEntered: return "CaravanEntered";
        case EventType::CaravanLost: return "CaravanLost";
        case EventType::DrugBinge: return "DrugBinge";
        case EventType::ChemicalDamage: return "ChemicalDamage";
        case EventType::SkipStarted: return "SkipStarted";
        case EventType::SkipEnded: return "SkipEnded";
        case EventType::OtherMapMade: return "OtherMapMade";
        case EventType::TravelPointFound: return "TravelPointFound";
        case EventType::MountCall: return "MountCall";
        case EventType::OtherMapEntered: return "OtherMapEntered";
        case EventType::OtherMapLeft: return "OtherMapLeft";
        case EventType::SiegeChanged: return "SiegeChanged";
        case EventType::PodsLoading: return "PodsLoading";
        case EventType::PodLoaded: return "PodLoaded";
        case EventType::PodPassengerDropped: return "PodPassengerDropped";
        case EventType::PodsReady: return "PodsReady";
        case EventType::PodsCancelled: return "PodsCancelled";
        case EventType::PodsLaunched: return "PodsLaunched";
        case EventType::PodsArrived: return "PodsArrived";
        case EventType::CaravanRequested: return "CaravanRequested";
        case EventType::CaravanRequestFailed: return "CaravanRequestFailed";
        case EventType::BuildingWrecked: return "BuildingWrecked";
        case EventType::PawnGibbed: return "PawnGibbed";
        case EventType::ShuttleDeparted: return "ShuttleDeparted";
        case EventType::ShuttleLanded: return "ShuttleLanded";
        case EventType::Train: return "Train";
        case EventType::FishLanded: return "FishLanded";
        case EventType::ShuttleLost: return "ShuttleLost";
        case EventType::BurrowDived: return "BurrowDived";
        case EventType::PersonTraded: return "PersonTraded";
        case EventType::BurrowEmerged: return "BurrowEmerged";
        case EventType::MissileLaunched: return "MissileLaunched";
        case EventType::ArtificialLimbBroken: return "ArtificialLimbBroken";
        case EventType::ArtificialLimbRepaired: return "ArtificialLimbRepaired";
        case EventType::AssaultStarted: return "AssaultStarted";
        case EventType::AssaultLineFell: return "AssaultLineFell";
        case EventType::AssaultArrived: return "AssaultArrived";
        case EventType::AssaultEnded: return "AssaultEnded";
        case EventType::AllyNews: return "AllyNews";
        case EventType::MoundNews: return "MoundNews";
        case EventType::TileCrossed: return "TileCrossed";
        case EventType::WildlifeNews: return "WildlifeNews";
        case EventType::ConvoyNews: return "ConvoyNews";
        case EventType::ShieldShoved: return "ShieldShoved";
        case EventType::MeleeParried: return "MeleeParried";
        case EventType::Volcano: return "Volcano";
        case EventType::QuestReturn: return "QuestReturn";
    }
    return "?";
}

const char* pawnActionName(PawnAction action) {
    switch (action) {
        case PawnAction::PickUp: return "PickUp";
        case PawnAction::PutDown: return "PutDown";
        case PawnAction::Eat: return "Eat";
        case PawnAction::LieDown: return "LieDown";
        case PawnAction::GetUp: return "GetUp";
        case PawnAction::Mine: return "Mine";
        case PawnAction::Cut: return "Cut";
        case PawnAction::Harvest: return "Harvest";
        case PawnAction::Build: return "Build";
        case PawnAction::Deconstruct: return "Deconstruct";
        case PawnAction::Reload: return "Reload";
        case PawnAction::Dodge: return "Dodge";
        case PawnAction::Roll: return "Roll";
        case PawnAction::Cast: return "Cast";
        case PawnAction::Switch: return "Switch";
        case PawnAction::Extinguish: return "Extinguish";
        case PawnAction::Cook: return "Cook";
        case PawnAction::Research: return "Research";
        case PawnAction::Clean: return "Clean";
        case PawnAction::Throw: return "Throw";
        case PawnAction::Dive: return "Dive";
        case PawnAction::Handle: return "Handle";
        case PawnAction::Slaughter: return "Slaughter";
        case PawnAction::Block: return "Block";
        case PawnAction::Tend: return "Tend";
        case PawnAction::LiftPawn: return "LiftPawn";
        case PawnAction::LayPawn: return "LayPawn";
        case PawnAction::Chat: return "Chat";
        case PawnAction::FeedPawn: return "FeedPawn";
        case PawnAction::Refuel: return "Refuel";
        case PawnAction::Repair: return "Repair";
        case PawnAction::Butcher: return "Butcher";
        case PawnAction::DropCorpse: return "DropCorpse";
        case PawnAction::Rearm: return "Rearm";
        case PawnAction::Punch: return "Punch";
        case PawnAction::Operate: return "Operate";
        case PawnAction::Scan: return "Scan";
        case PawnAction::Drill: return "Drill";
        case PawnAction::Man: return "Man";
        case PawnAction::Cornered: return "Cornered";
        case PawnAction::TakeCover: return "TakeCover";
        case PawnAction::Patch: return "Patch";
        case PawnAction::Alert: return "Alert";
        case PawnAction::Callout: return "Callout";
    }
    return "?";
}

const char* projectileHitKindName(ProjectileHitKind kind) {
    switch (kind) {
        case ProjectileHitKind::None: return "None";
        case ProjectileHitKind::Ground: return "Ground";
        case ProjectileHitKind::Rock: return "Rock";
        case ProjectileHitKind::Building: return "Building";
        case ProjectileHitKind::Pawn: return "Pawn";
        case ProjectileHitKind::Armor: return "Armor";
        case ProjectileHitKind::Gone: return "Gone";
        case ProjectileHitKind::Plant: return "Plant";
        case ProjectileHitKind::Field: return "Field";
    }
    return "?";
}

const ThingView* Snapshot::find(Entity id) const {
    const auto it = std::lower_bound(things.begin(), things.end(), id,
                                     [](const ThingView& view, Entity value) { return view.id < value; });
    return it != things.end() && it->id == id ? &*it : nullptr;
}

}  // namespace colony
