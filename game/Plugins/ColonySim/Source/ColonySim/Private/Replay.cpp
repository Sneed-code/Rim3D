#include "ColonySim/Replay.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Version.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <type_traits>
#include <utility>

// The sim builds without exceptions, so the JSON library must not throw. With this defined a
// wrong-typed read aborts, so every field's type is checked before it is read.
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {

namespace {

// An outfit's look in a replay (SetOutfitLookCommand), by LookSlot.
const char* const kReplayLookKeys[kLookSlotCount][2] = {{"upper", "upperColour"}, {"lower", "lowerColour"}, {"outer", "outerColour"}};

// Names are prefixed because Unreal's unity builds merge .cpp files together.
using ReplayJson = nlohmann::json;
using ReplayOrderedJson = nlohmann::ordered_json;  // writing: keys stay in the order set

constexpr const char* kReplayFormat = "rim3d-replay";
constexpr int64_t kReplayFormatVersion = 1;

const char* const kReplayRotNames[] = {"North", "East", "South", "West"};
constexpr StoragePriority kReplayPriorities[] = {StoragePriority::Low, StoragePriority::Normal, StoragePriority::Preferred,
                                                 StoragePriority::Important, StoragePriority::Critical};

ReplayOrderedJson replayRectJson(const CellRect& r) {
    return ReplayOrderedJson::array({r.minX, r.minY, r.sizeX, r.sizeY, r.level});
}
const char* const kReplayStanceNames[] = {"Standing", "Crouching", "Prone"};

std::string replayHex(uint64_t value) {
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(value));
    return text;
}

bool replayParseHex(const ReplayJson& j, uint64_t& out) {
    if (!j.is_string()) {
        return false;
    }
    const std::string& text = j.get_ref<const std::string&>();
    if (text.empty() || text.size() > 16) {
        return false;
    }
    char* end = nullptr;
    out = std::strtoull(text.c_str(), &end, 16);
    return end == text.c_str() + text.size();
}

ReplayOrderedJson replayCommandJson(const LoggedCommand& logged) {
    ReplayOrderedJson j = ReplayOrderedJson::object();
    j["step"] = logged.step;
    j["type"] = commandName(logged.command);
    // Written before the visit: its chain is at MSVC's nesting limit (C1061).
    if (const auto* restore = std::get_if<RestoreZoneCommand>(&logged.command)) {
        j["kind"] = restore->kind;
        ReplayOrderedJson cells = ReplayOrderedJson::array();
        for (const CellPos& cell : restore->cells) {
            cells.push_back(ReplayOrderedJson::array({cell.x, cell.y, cell.level}));
        }
        j["cells"] = cells;
        j["crop"] = restore->crop;
        j["priority"] = static_cast<int>(restore->priority);
        j["disallowed"] = restore->disallowed;
        return j;
    }
    if (const auto* square = std::get_if<SetWorkSquareCommand>(&logged.command)) {
        j["half"] = square->half;
        return j;
    }
    if (const auto* talentMove = std::get_if<UseTalentMoveCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(talentMove->pawn);
        j["talent"] = talentMove->talent;
        return j;
    }
    if (const auto* talentXp = std::get_if<AddTalentXpCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(talentXp->pawn);
        j["amount"] = talentXp->amount;
        return j;
    }
    if (const auto* carry = std::get_if<CarryWeaponCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(carry->pawn);
        j["item"] = entt::to_integral(carry->item);
        return j;
    }
    if (const auto* focus = std::get_if<FocusCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(focus->pawn);
        j["target"] = entt::to_integral(focus->target);
        j["mode"] = static_cast<int>(focus->mode);
        if (focus->viewX != 0.0f || focus->viewY != 0.0f) {
            j["viewX"] = focus->viewX;
            j["viewY"] = focus->viewY;
        }
        if (focus->anySide) {
            j["anySide"] = true;
        }
        return j;
    }
    if (const auto* response = std::get_if<SetFightResponseCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(response->pawn);
        j["response"] = fightResponseName(response->response);
        return j;
    }
    if (const auto* shield = std::get_if<ShieldCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(shield->pawn);
        j["up"] = shield->up;
        j["hasDir"] = shield->hasDir;
        j["dirX"] = shield->dirX;
        j["dirY"] = shield->dirY;
        return j;
    }
    if (const auto* level = std::get_if<LevelEarthCommand>(&logged.command)) {
        j["area"] = replayRectJson(level->area);
        j["baseCm"] = level->baseCm;
        return j;
    }
    if (const auto* cancelEarth = std::get_if<CancelEarthworksCommand>(&logged.command)) {
        j["area"] = replayRectJson(cancelEarth->area);
        return j;
    }
    if (const auto* roofArea = std::get_if<SetRoofAreaCommand>(&logged.command)) {
        j["area"] = replayRectJson(roofArea->area);
        j["mark"] = roofArea->mark;
        return j;
    }
    if (const auto* onMap = std::get_if<MapCommand>(&logged.command)) {
        j["tile"] = onMap->tile;
        j["command"] = onMap->command;
        return j;
    }
    if (const auto* outing = std::get_if<OutingCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(outing->pawn);
        j["x"] = outing->x;
        j["y"] = outing->y;
        return j;
    }
    if (const auto* moveCmd = std::get_if<MoveBuildingCommand>(&logged.command)) {
        j["thing"] = entt::to_integral(moveCmd->thing);
        j["cell"] = {moveCmd->cell.x, moveCmd->cell.y, moveCmd->cell.level};
        j["rot"] = static_cast<int>(moveCmd->rot);
        j["cancel"] = moveCmd->cancel;
        return j;
    }
    if (const auto* draftOrder = std::get_if<DraftOrderCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(draftOrder->pawn);
        j["target"] = entt::to_integral(draftOrder->target);
        j["order"] = static_cast<int>(draftOrder->order);
        return j;
    }
    if (const auto* call = std::get_if<MountCallCommand>(&logged.command)) {
        j["action"] = static_cast<int>(call->action);
        j["mount"] = call->mount;
        j["tile"] = call->tile;
        j["animal"] = entt::to_integral(call->animal);
        j["craft"] = call->craft;
        j["viewX"] = call->viewX;
        j["viewY"] = call->viewY;
        return j;
    }
    if (const auto* travel = std::get_if<TravelToPointCommand>(&logged.command)) {
        j["point"] = travel->point;
        return j;
    }
    if (const auto* claim = std::get_if<ClaimPlaceCommand>(&logged.command)) {
        j["tile"] = claim->tile;
        j["cell"] = {claim->cell.x, claim->cell.y, claim->cell.level};
        return j;
    }
    if (const auto* tuning = std::get_if<QuestTuningCommand>(&logged.command)) {
        j["set"] = questTuningText(tuning->set);
        return j;
    }
    if (const auto* tuned = std::get_if<AbilityTuningCommand>(&logged.command)) {
        j["set"] = abilityTuningText(tuned->set);
        return j;
    }
    if (const auto* assault = std::get_if<AssaultCommand>(&logged.command)) {
        j["map"] = assault->map;
        j["action"] = assault->action;
        j["faction"] = assault->faction;
        return j;
    }
    if (const auto* person = std::get_if<TradePersonCommand>(&logged.command)) {
        j["visit"] = person->visit;
        j["negotiator"] = entt::to_integral(person->negotiator);
        j["pawn"] = entt::to_integral(person->pawn);
        j["buy"] = person->buy;
        if (person->map >= 0) {
            j["map"] = person->map;
        }
        return j;
    }
    if (const auto* ally = std::get_if<AllyCommand>(&logged.command)) {
        j["map"] = ally->map;
        j["action"] = ally->action;
        j["faction"] = ally->faction;
        j["pay"] = ally->pay;
        j["size"] = ally->size;
        return j;
    }
    if (const auto* traffic = std::get_if<TrafficCommand>(&logged.command)) {
        j["map"] = traffic->map;
        j["action"] = traffic->action;
        j["on"] = traffic->on;
        j["key"] = traffic->key;
        return j;
    }
    if (const auto* convoy = std::get_if<ConvoyCommand>(&logged.command)) {
        j["map"] = convoy->map;
        j["action"] = convoy->action;
        j["visit"] = convoy->visit;
        j["pawn"] = entt::to_integral(convoy->pawn);
        j["carrier"] = convoy->carrier;
        return j;
    }
    if (const auto* army = std::get_if<CommanderCommand>(&logged.command)) {
        j["action"] = static_cast<int>(army->action);
        ReplayOrderedJson pawns = ReplayOrderedJson::array();
        for (const Entity e : army->pawns) {
            pawns.push_back(entt::to_integral(e));
        }
        j["pawns"] = pawns;
        j["cell"] = {army->cell.x, army->cell.y, army->cell.level};
        j["style"] = army->style;
        j["side"] = army->side;
        return j;
    }
    if (const auto* squad = std::get_if<SquadCommand>(&logged.command)) {
        j["action"] = static_cast<int>(squad->action);
        ReplayOrderedJson pawns = ReplayOrderedJson::array();
        for (const Entity e : squad->pawns) {
            pawns.push_back(entt::to_integral(e));
        }
        j["pawns"] = pawns;
        j["goal"] = squad->goal;
        j["cell"] = {squad->cell.x, squad->cell.y, squad->cell.level};
        j["hasFacing"] = squad->hasFacing;
        j["facing"] = {squad->facing.x, squad->facing.y, squad->facing.level};
        j["radius"] = squad->radius;
        j["guard"] = entt::to_integral(squad->guard);
        j["formation"] = squad->formation;
        j["spacing"] = squad->spacing;
        j["group"] = squad->group;
        return j;
    }
    if (const auto* party = std::get_if<PartyCommand>(&logged.command)) {
        j["action"] = static_cast<int>(party->action);
        ReplayOrderedJson pawns = ReplayOrderedJson::array();
        for (const Entity e : party->pawns) {
            pawns.push_back(entt::to_integral(e));
        }
        j["pawns"] = pawns;
        j["map"] = party->map;
        j["group"] = party->group;
        j["on"] = party->on;
        return j;
    }
    if (const auto* options = std::get_if<SetCombatOptionsCommand>(&logged.command)) {
        j["recoveryTurnLock"] = options->recoveryTurnLock;
        if (options->swingMove != SwingMove::Off) {
            j["swingMove"] = static_cast<int>(options->swingMove);
        }
        if (!options->parry) {
            j["parry"] = false;
        }
        if (options->hitStop != 1.0f) {
            j["hitStop"] = options->hitStop;
        }
        if (!options->lateJump) {
            j["lateJump"] = false;
        }
        return j;
    }
    if (const auto* department = std::get_if<DepartmentCommand>(&logged.command)) {
        j["action"] = static_cast<int>(department->action);
        j["id"] = department->id;
        j["pawn"] = entt::to_integral(department->pawn);
        j["text"] = department->text;
        j["value"] = department->value;
        j["value2"] = department->value2;
        return j;
    }
    if (const auto* gathering = std::get_if<GatheringCommand>(&logged.command)) {
        j["action"] = static_cast<int>(gathering->action);
        j["id"] = gathering->id;
        j["text"] = gathering->text;
        j["other"] = gathering->other;
        j["thing"] = entt::to_integral(gathering->thing);
        j["on"] = gathering->on;
        return j;
    }
    if (const auto* wire = std::get_if<WireCommand>(&logged.command)) {
        j["action"] = static_cast<int>(wire->action);
        j["a"] = {wire->a.x, wire->a.y, wire->a.level};
        j["b"] = {wire->b.x, wire->b.y, wire->b.level};
        j["wire"] = wire->wire;
        return j;
    }
    if (const auto* water = std::get_if<WaterOrderCommand>(&logged.command)) {
        j["action"] = water->action;
        j["pawn"] = entt::to_integral(water->pawn);
        j["boat"] = water->boat;
        j["rect"] = {water->rect.minX, water->rect.minY, water->rect.sizeX, water->rect.sizeY};
        j["x"] = water->x;
        j["y"] = water->y;
        j["value"] = water->value;
        j["item"] = water->item;
        return j;
    }
    if (const auto* road = std::get_if<RoadCommand>(&logged.command)) {
        j["action"] = static_cast<int>(road->action);
        j["kind"] = road->kind;
        j["surface"] = road->surface;
        j["pavement"] = road->pavement;
        j["points"] = road->points;
        j["segment"] = road->segment;
        j["x"] = road->x;
        j["y"] = road->y;
        j["on"] = road->on;
        return j;
    }
    if (const auto* special = std::get_if<SpecialOrderCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(special->pawn);
        j["action"] = special->action;
        j["target"] = entt::to_integral(special->target);
        return j;
    }
    if (const auto* fac = std::get_if<FacilityCommand>(&logged.command)) {
        j["building"] = entt::to_integral(fac->building);
        j["action"] = fac->action;
        j["pawn"] = entt::to_integral(fac->pawn);
        return j;
    }
    if (const auto* god = std::get_if<GodModeCommand>(&logged.command)) {
        j["action"] = static_cast<int>(god->action);
        j["pawn"] = entt::to_integral(god->pawn);
        j["building"] = entt::to_integral(god->building);
        j["recipe"] = god->recipe;
        return j;
    }
    if (const auto* storm = std::get_if<CycloneCommand>(&logged.command)) {
        j["action"] = static_cast<int>(storm->action);
        j["id"] = storm->id;
        j["kind"] = storm->kind;
        j["x"] = storm->x;
        j["y"] = storm->y;
        j["dirX"] = storm->dirX;
        j["dirY"] = storm->dirY;
        j["core"] = storm->core;
        j["peak"] = storm->peak;
        j["travel"] = storm->travel;
        j["seconds"] = storm->seconds;
        j["crosses"] = storm->crosses;
        return j;
    }
    if (const auto* volcano = std::get_if<VolcanoCommand>(&logged.command)) {
        j["action"] = static_cast<int>(volcano->action);
        j["power"] = volcano->power;
        j["lava"] = volcano->lava;
        j["bombs"] = volcano->bombs;
        j["ash"] = volcano->ash;
        j["warn"] = volcano->warn;
        j["seconds"] = volcano->seconds;
        j["x"] = volcano->x;
        j["y"] = volcano->y;
        j["dirX"] = volcano->dirX;
        j["dirY"] = volcano->dirY;
        j["length"] = volcano->length;
        return j;
    }
    if (const auto* devEvent = std::get_if<DevEventCommand>(&logged.command)) {
        j["action"] = static_cast<int>(devEvent->action);
        j["key"] = devEvent->key;
        j["points"] = devEvent->points;
        j["faction"] = devEvent->wish.faction;
        j["way"] = devEvent->wish.way;
        j["edge"] = devEvent->wish.edge;
        j["here"] = devEvent->wish.hasCell;
        j["x"] = devEvent->wish.cell.x;
        j["y"] = devEvent->wish.cell.y;
        j["start"] = devEvent->start;
        j["record"] = devEvent->record;
        return j;
    }
    if (const auto* mark = std::get_if<ThingMarkCommand>(&logged.command)) {
        j["thing"] = entt::to_integral(mark->thing);
        j["mark"] = static_cast<int>(mark->mark);
        j["on"] = mark->on;
        return j;
    }
    if (const auto* setRepair = std::get_if<SetRepairCommand>(&logged.command)) {
        j["thing"] = entt::to_integral(setRepair->thing);
        j["repair"] = setRepair->repair;
        return j;
    }
    if (const auto* workHere = std::get_if<PrioritizeWorkCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(workHere->pawn);
        j["cell"] = {workHere->cell.x, workHere->cell.y, workHere->cell.level};
        if (!workHere->task.empty()) {
            j["task"] = workHere->task;
        }
        return j;
    }
    if (const auto* unstuck = std::get_if<UnstuckCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(unstuck->pawn);
        return j;
    }
    if (const auto* jump = std::get_if<JumpCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(jump->pawn);
        if (jump->charge > 0.0f) {
            j["charge"] = jump->charge;
            j["dx"] = jump->dx;
            j["dy"] = jump->dy;
            j["speed"] = jump->speed;
        }
        return j;
    }
    if (const auto* ability = std::get_if<AbilityCommand>(&logged.command)) {
        j["action"] = static_cast<int>(ability->action);
        j["pawn"] = entt::to_integral(ability->pawn);
        j["key"] = ability->key;
        j["target"] = entt::to_integral(ability->target);
        j["x"] = ability->x;
        j["y"] = ability->y;
        j["z"] = ability->z;
        j["aimX"] = ability->aimX;
        j["aimY"] = ability->aimY;
        j["aimZ"] = ability->aimZ;
        j["open"] = ability->open;
        return j;
    }
    if (const auto* glider = std::get_if<GliderCommand>(&logged.command)) {
        j["action"] = static_cast<int>(glider->action);
        j["pawn"] = entt::to_integral(glider->pawn);
        j["x"] = glider->x;
        j["y"] = glider->y;
        j["value"] = glider->value;
        j["key"] = glider->key;
        return j;
    }
    if (const auto* suggest = std::get_if<SuggestConcubineCommand>(&logged.command)) {
        j["asker"] = entt::to_integral(suggest->asker);
        j["other"] = entt::to_integral(suggest->other);
        j["end"] = suggest->end;
        return j;
    }
    if (const auto* role = std::get_if<ConcubineRoleCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(role->pawn);
        j["on"] = role->on;
        return j;
    }
    if (const auto* slave = std::get_if<SlaveCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(slave->pawn);
        j["slave"] = entt::to_integral(slave->slave);
        return j;
    }
    if (const auto* jet = std::get_if<JetJumpCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(jet->pawn);
        j["x"] = jet->x;
        j["y"] = jet->y;
        return j;
    }
    if (const auto* air = std::get_if<AircraftCommand>(&logged.command)) {
        j["action"] = static_cast<int>(air->action);
        j["def"] = air->def;
        j["id"] = air->id;
        j["pawn"] = entt::to_integral(air->pawn);
        j["x"] = air->x;
        j["y"] = air->y;
        j["yaw"] = air->yaw;
        j["faction"] = air->faction;
        if (air->action == AircraftAction::Travel) {
            j["tile"] = air->tile;
            j["map"] = air->map;
        }
        return j;
    }
    if (const auto* pilot = std::get_if<PilotCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(pilot->pawn);
        j["fx"] = pilot->fx;
        j["fy"] = pilot->fy;
        j["up"] = pilot->up;
        j["aimX"] = pilot->aimX;
        j["aimY"] = pilot->aimY;
        j["aimZ"] = pilot->aimZ;
        j["hasAim"] = pilot->hasAim;
        j["fire"] = pilot->fire;
        j["boost"] = pilot->boost;
        j["steer"] = pilot->steer;
        j["steerYaw"] = pilot->steerYaw;
        j["steerPitch"] = pilot->steerPitch;
        return j;
    }
    if (const auto* ride = std::get_if<RideCommand>(&logged.command)) {
        j["action"] = static_cast<int>(ride->action);
        j["pawn"] = entt::to_integral(ride->pawn);
        j["mount"] = entt::to_integral(ride->mount);
        j["craft"] = ride->craft;
        j["seat"] = ride->seat;
        j["on"] = ride->on;
        return j;
    }
    if (const auto* slide = std::get_if<SlideCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(slide->pawn);
        return j;
    }
    if (const auto* cover = std::get_if<CoverCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(cover->pawn);
        j["take"] = cover->take;
        return j;
    }
    if (const auto* carryPawn = std::get_if<CarryPawnCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(carryPawn->pawn);
        j["target"] = entt::to_integral(carryPawn->target);
        j["putDown"] = carryPawn->putDown;
        return j;
    }
    if (const auto* execute = std::get_if<ExecuteCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(execute->pawn);
        j["target"] = entt::to_integral(execute->target);
        j["mode"] = static_cast<int>(execute->mode);
        return j;
    }
    if (const auto* lies = std::get_if<BodyLiesCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(lies->pawn);
        j["headX"] = lies->headX;
        j["headY"] = lies->headY;
        j["onBack"] = lies->onBack;
        j["ahead"] = lies->ahead;
        j["right"] = lies->right;
        j["height"] = lies->height;
        return j;
    }
    if (const auto* gait = std::get_if<SetGaitCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(gait->pawn);
        j["gait"] = static_cast<int>(gait->gait);
        return j;
    }
    if (const auto* coverAim = std::get_if<CoverAimCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(coverAim->pawn);
        j["aiming"] = coverAim->aiming;
        return j;
    }
    if (const auto* group = std::get_if<SetWorkGroupCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(group->pawn);
        j["group"] = group->group;
        return j;
    }
    if (const auto* setGrime = std::get_if<SetGrimeCommand>(&logged.command)) {
        j["pawn"] = entt::to_integral(setGrime->pawn);
        j["dirtLegs"] = setGrime->dirtLegs;
        j["dirtBody"] = setGrime->dirtBody;
        return j;
    }
    if (const auto* reroll = std::get_if<RerollColonistCommand>(&logged.command)) {
        j["slot"] = reroll->slot;
        return j;
    }
    if (const auto* edit = std::get_if<EditColonistCommand>(&logged.command)) {
        j["slot"] = edit->slot;
        j["firstName"] = edit->firstName;
        j["nickName"] = edit->nickName;
        j["lastName"] = edit->lastName;
        j["female"] = edit->female;
        j["setCreator"] = edit->setCreator;
        j["creator"] = edit->creator;
        return j;
    }
    if (const auto* setTraits = std::get_if<SetColonistTraitsCommand>(&logged.command)) {
        j["slot"] = setTraits->slot;
        j["traits"] = setTraits->traits;
        j["randomize"] = setTraits->randomize;
        j["roll"] = setTraits->roll;
        return j;
    }
    std::visit(
        [&j](const auto& c) {
            using Type = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<Type, SpawnThingCommand>) {
                j["def"] = c.def;
                j["cell"] = {c.cell.x, c.cell.y, c.cell.level};
                j["count"] = c.count;
                j["rot"] = kReplayRotNames[static_cast<int>(c.rot)];
            } else if constexpr (std::is_same_v<Type, DestroyThingCommand>) {
                j["thing"] = entt::to_integral(c.thing);
            } else if constexpr (std::is_same_v<Type, DamagePawnCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["damageType"] = c.damageType;
                j["amount"] = c.amount;
                j["part"] = c.part;
            } else if constexpr (std::is_same_v<Type, TendPawnCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["quality"] = c.quality;
            } else if constexpr (std::is_same_v<Type, SetWorkPriorityCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["workType"] = c.workType;
                j["priority"] = c.priority;
            } else if constexpr (std::is_same_v<Type, CreateStockpileCommand>) {
                j["area"] = replayRectJson(c.area);
                j["priority"] = storagePriorityName(c.priority);
            } else if constexpr (std::is_same_v<Type, RemoveZoneCellsCommand>) {
                j["area"] = replayRectJson(c.area);
            } else if constexpr (std::is_same_v<Type, SetStockpilePriorityCommand>) {
                j["zone"] = c.zone;
                j["priority"] = storagePriorityName(c.priority);
            } else if constexpr (std::is_same_v<Type, SetStockpileAllowedCommand>) {
                j["zone"] = c.zone;
                j["def"] = c.def;
                j["allowed"] = c.allowed;
            } else if constexpr (std::is_same_v<Type, OrderHaulCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["thing"] = entt::to_integral(c.thing);
            } else if constexpr (std::is_same_v<Type, ControlPawnCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
            } else if constexpr (std::is_same_v<Type, DirectMoveCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                // A float is written as the double that holds it exactly, so it reads back the same.
                j["x"] = static_cast<double>(c.x);
                j["y"] = static_cast<double>(c.y);
            } else if constexpr (std::is_same_v<Type, SetScheduleCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["hour"] = c.hour;
                j["kind"] = scheduleKindName(c.kind);
            } else if constexpr (std::is_same_v<Type, AssignBedCommand>) {
                j["bed"] = entt::to_integral(c.bed);
                j["pawn"] = entt::to_integral(c.pawn);
            } else if constexpr (std::is_same_v<Type, PlaceBlueprintCommand>) {
                j["def"] = c.def;
                j["stuff"] = c.stuff;
                j["cell"] = {c.cell.x, c.cell.y, c.cell.level};
                j["rot"] = kReplayRotNames[static_cast<int>(c.rot)];
            } else if constexpr (std::is_same_v<Type, CancelBuildCommand>) {
                j["thing"] = entt::to_integral(c.thing);
            } else if constexpr (std::is_same_v<Type, DeconstructCommand>) {
                j["thing"] = entt::to_integral(c.thing);
            } else if constexpr (std::is_same_v<Type, EquipCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["item"] = entt::to_integral(c.item);
                if (c.dualWield) {
                    j["dualWield"] = true;
                }
            } else if constexpr (std::is_same_v<Type, ShootCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["target"] = entt::to_integral(c.target);
                j["point"] = {static_cast<double>(c.x), static_cast<double>(c.y), static_cast<double>(c.z)};
                j["player"] = c.player;
                if (c.aimPawn != kNoEntity) {  // the crosshair on a drawn body (docs/design/aiming.md)
                    j["aimPawn"] = entt::to_integral(c.aimPawn);
                    j["aimPart"] = c.aimPart;
                    j["aimSpot"] = {static_cast<double>(c.aimDx), static_cast<double>(c.aimDy), static_cast<double>(c.aimUp)};
                }
                if (c.charge > 0.0f) {  // a charged gun's held trigger
                    j["charge"] = static_cast<double>(c.charge);
                }
            } else if constexpr (std::is_same_v<Type, SetStanceCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["stance"] = kReplayStanceNames[static_cast<int>(c.stance)];
            } else if constexpr (std::is_same_v<Type, DesignateCommand>) {
                j["area"] = replayRectJson(c.area);
                j["kind"] = designationKindName(c.kind);
                if (c.treesOnly) {
                    j["treesOnly"] = true;
                }
            } else if constexpr (std::is_same_v<Type, CancelDesignationsCommand>) {
                j["area"] = replayRectJson(c.area);
                j["kind"] = designationKindName(c.kind);
            } else if constexpr (std::is_same_v<Type, DraftCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["drafted"] = c.drafted;
            } else if constexpr (std::is_same_v<Type, MoveOrderCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["cell"] = {c.cell.x, c.cell.y, c.cell.level};
            } else if constexpr (std::is_same_v<Type, AttackOrderCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["target"] = entt::to_integral(c.target);
            } else if constexpr (std::is_same_v<Type, SetFactionCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["faction"] = c.faction;
            } else if constexpr (std::is_same_v<Type, SetLineageCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["lineage"] = c.lineage;
            } else if constexpr (std::is_same_v<Type, ReloadCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
            } else if constexpr (std::is_same_v<Type, AddBillCommand>) {
                j["building"] = entt::to_integral(c.building);
                j["recipe"] = c.recipe;
                j["mode"] = billModeName(c.mode);
                j["count"] = c.count;
            } else if constexpr (std::is_same_v<Type, RemoveBillCommand>) {
                j["building"] = entt::to_integral(c.building);
                j["bill"] = c.bill;
            } else if constexpr (std::is_same_v<Type, SetBillCommand>) {
                j["building"] = entt::to_integral(c.building);
                j["bill"] = c.bill;
                j["mode"] = billModeName(c.mode);
                j["count"] = c.count;
                j["suspended"] = c.suspended;
            } else if constexpr (std::is_same_v<Type, HandsOnCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["mode"] = c.mode == HandsOnMode::Work ? "Work" : (c.mode == HandsOnMode::PutDown ? "PutDown" : "Stop");
                j["thing"] = entt::to_integral(c.thing);
                j["cell"] = {c.cell.x, c.cell.y, c.cell.level};
            } else if constexpr (std::is_same_v<Type, FlickCommand>) {
                j["thing"] = entt::to_integral(c.thing);
                j["on"] = c.on;
            } else if constexpr (std::is_same_v<Type, PlaceFloorCommand>) {
                j["area"] = replayRectJson(c.area);
                j["floor"] = c.floor;
            } else if constexpr (std::is_same_v<Type, AddFilthCommand>) {
                j["cell"] = {c.cell.x, c.cell.y, c.cell.level};
                j["kind"] = c.kind;
                j["layers"] = c.layers;
            } else if constexpr (std::is_same_v<Type, TakeDrugCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["thing"] = entt::to_integral(c.thing);
            } else if constexpr (std::is_same_v<Type, SetDrugPolicyCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["policy"] = c.policy;
            } else if constexpr (std::is_same_v<Type, SetDrugPolicyEntryCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["drug"] = c.drug;
                j["forAddiction"] = c.forAddiction;
                j["forJoy"] = c.forJoy;
                j["scheduled"] = c.scheduled;
                j["daysFrequency"] = c.daysFrequency;
                j["moodBelow"] = c.moodBelow;
                j["joyBelow"] = c.joyBelow;
            } else if constexpr (std::is_same_v<Type, SetRefuelCommand>) {
                j["building"] = entt::to_integral(c.building);
                j["autoRefuel"] = c.autoRefuel;
                j["fillNow"] = c.fillNow;
            } else if constexpr (std::is_same_v<Type, SetThermostatCommand>) {
                j["building"] = entt::to_integral(c.building);
                j["celsius"] = c.celsius;
                j["clear"] = c.clear;
            } else if constexpr (std::is_same_v<Type, SetBillOptionsCommand>) {
                j["building"] = entt::to_integral(c.building);
                j["bill"] = c.bill;
                j["skillMin"] = c.skillMin;
                j["skillMax"] = c.skillMax;
                j["radius"] = c.radius;
                j["storeZone"] = c.storeZone;
                j["countZone"] = c.countZone;
                j["unpauseAt"] = c.unpauseAt;
                j["disallowed"] = c.disallowed;
            } else if constexpr (std::is_same_v<Type, MoveBillCommand>) {
                j["building"] = entt::to_integral(c.building);
                j["bill"] = c.bill;
                j["index"] = c.index;
            } else if constexpr (std::is_same_v<Type, ClimbCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["dx"] = static_cast<double>(c.dx);
                j["dy"] = static_cast<double>(c.dy);
            } else if constexpr (std::is_same_v<Type, AddOperationCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["recipe"] = c.recipe;
                j["part"] = c.part;
            } else if constexpr (std::is_same_v<Type, RemoveOperationCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["operation"] = c.operation;
            } else if constexpr (std::is_same_v<Type, ShortCircuitCommand>) {
                j["thing"] = entt::to_integral(c.thing);
            } else if constexpr (std::is_same_v<Type, SetResearchCommand>) {
                j["project"] = c.project;
            } else if constexpr (std::is_same_v<Type, UnlockResearchCommand>) {
                j["project"] = c.project;
            } else if constexpr (std::is_same_v<Type, ThrowCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["item"] = c.item;
                j["target"] = entt::to_integral(c.target);
                j["point"] = {static_cast<double>(c.x), static_cast<double>(c.y)};
                j["player"] = c.player;
            } else if constexpr (std::is_same_v<Type, ExplodeCommand>) {
                j["point"] = {static_cast<double>(c.x), static_cast<double>(c.y)};
                j["radius"] = static_cast<double>(c.radius);
                j["damage"] = static_cast<double>(c.damage);
                j["damageType"] = c.damageType;
                j["penetration"] = static_cast<double>(c.penetration);
                if (!c.projectile.empty()) {
                    j["projectile"] = c.projectile;
                }
            } else if constexpr (std::is_same_v<Type, StartRaidCommand>) {
                j["faction"] = c.faction;
                j["points"] = static_cast<double>(c.points);
                j["edge"] = c.edge;
            } else if constexpr (std::is_same_v<Type, StartThreatCommand>) {
                j["kind"] = c.kind;
                j["points"] = static_cast<double>(c.points);
                j["edge"] = c.edge;
            } else if constexpr (std::is_same_v<Type, SoundAlarmCommand>) {
                j["on"] = c.on;
            } else if constexpr (std::is_same_v<Type, SetDefenseRoleCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["role"] = c.role;
                j["hasSpot"] = c.hasSpot;
                j["spot"] = {c.spot.x, c.spot.y, c.spot.level};
            } else if constexpr (std::is_same_v<Type, MarkShelterCommand>) {
                j["cell"] = {c.cell.x, c.cell.y, c.cell.level};
                j["clear"] = c.clear;
            } else if constexpr (std::is_same_v<Type, MarkAnimalCommand>) {
                j["animal"] = entt::to_integral(c.animal);
                j["mark"] = c.mark;
                j["on"] = c.on;
            } else if constexpr (std::is_same_v<Type, MarkAnimalsInAreaCommand>) {
                j["area"] = replayRectJson(c.area);
                j["mark"] = c.mark;
                j["on"] = c.on;
            } else if constexpr (std::is_same_v<Type, SetAnimalNameCommand>) {
                j["animal"] = entt::to_integral(c.animal);
                j["name"] = c.name;
            } else if constexpr (std::is_same_v<Type, SetTrainingCommand>) {
                j["animal"] = entt::to_integral(c.animal);
                j["trainable"] = c.trainable;
                j["wanted"] = c.wanted;
            } else if constexpr (std::is_same_v<Type, CreateAnimalZoneCommand> || std::is_same_v<Type, RemoveAnimalZoneCellsCommand>) {
                j["area"] = replayRectJson(c.area);
            } else if constexpr (std::is_same_v<Type, AssignAnimalZoneCommand>) {
                j["animal"] = entt::to_integral(c.animal);
                j["zone"] = c.zone;
            } else if constexpr (std::is_same_v<Type, SetBreedingCommand>) {
                j["animal"] = entt::to_integral(c.animal);
                j["zone"] = c.zone;
                j["allow"] = c.allow;
            } else if constexpr (std::is_same_v<Type, MeleeCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["target"] = entt::to_integral(c.target);
                j["mode"] = c.mode == MeleeMode::Attack ? "Attack" : c.mode == MeleeMode::Block ? "Block" : c.mode == MeleeMode::Parry ? "Parry" : "Release";
                if (c.heavy) {
                    j["heavy"] = true;
                }
                if (c.running) {
                    j["running"] = true;
                }
                if (c.jumping) {
                    j["jumping"] = true;
                }
                if (c.hold) {
                    j["hold"] = true;
                }
                if (c.thrust) {
                    j["thrust"] = true;
                }
                if (c.aimX != 0.0f || c.aimY != 0.0f) {
                    j["aimX"] = static_cast<double>(c.aimX);
                    j["aimY"] = static_cast<double>(c.aimY);
                }
            } else if constexpr (std::is_same_v<Type, DodgeRollCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["dx"] = static_cast<double>(c.dx);
                j["dy"] = static_cast<double>(c.dy);
            } else if constexpr (std::is_same_v<Type, SetOutfitCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["outfit"] = c.outfit;
            } else if constexpr (std::is_same_v<Type, EditOutfitCommand>) {
                j["outfit"] = c.outfit;
                j["disallowed"] = c.disallowed;
                j["hitPointsMin"] = c.hitPointsMin;
                j["hitPointsMax"] = c.hitPointsMax;
                j["qualityMin"] = c.qualityMin;
                j["qualityMax"] = c.qualityMax;
            } else if constexpr (std::is_same_v<Type, AddOutfitCommand>) {
                j["name"] = c.name;
            } else if constexpr (std::is_same_v<Type, RemoveOutfitCommand>) {
                j["outfit"] = c.outfit;
            } else if constexpr (std::is_same_v<Type, StripCommand>) {
                j["thing"] = entt::to_integral(c.thing);
                j["strip"] = c.strip;
            } else if constexpr (std::is_same_v<Type, RepairGearCommand>) {
                j["thing"] = entt::to_integral(c.thing);
                j["repair"] = c.repair;
            } else if constexpr (std::is_same_v<Type, FitUpgradeCommand>) {
                j["thing"] = entt::to_integral(c.thing);
                j["part"] = c.part;
                j["fit"] = c.fit;
            } else if constexpr (std::is_same_v<Type, InteractCommand>) {
                j["initiator"] = entt::to_integral(c.initiator);
                j["recipient"] = entt::to_integral(c.recipient);
                j["interaction"] = c.interaction;
                j["outcome"] = c.outcome;
            } else if constexpr (std::is_same_v<Type, SetWeatherCommand>) {
                j["weather"] = c.weather;
                j["hours"] = c.hours;
            } else if constexpr (std::is_same_v<Type, SpendTalentPointCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["talent"] = c.talent;
            } else if constexpr (std::is_same_v<Type, RearmTrapCommand>) {
                j["trap"] = entt::to_integral(c.trap);
            } else if constexpr (std::is_same_v<Type, CreateGrowingZoneCommand>) {
                j["area"] = replayRectJson(c.area);
                j["crop"] = c.crop;
            } else if constexpr (std::is_same_v<Type, RemoveGrowingZoneCellsCommand>) {
                j["area"] = replayRectJson(c.area);
            } else if constexpr (std::is_same_v<Type, SetGrowingZoneCropCommand>) {
                j["zone"] = c.zone;
                j["crop"] = c.crop;
            } else if constexpr (std::is_same_v<Type, SetNarratorCommand>) {
                j["narrator"] = c.narrator;
                j["difficulty"] = c.difficulty;
            } else if constexpr (std::is_same_v<Type, FireIncidentCommand>) {
                j["incident"] = c.incident;
                j["points"] = c.points;
            } else if constexpr (std::is_same_v<Type, SwitchWeaponCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["slot"] = static_cast<int>(c.slot);
            } else if constexpr (std::is_same_v<Type, IgniteCommand>) {
                j["cell"] = {c.cell.x, c.cell.y, c.cell.level};
                j["size"] = c.size;
                j["pawn"] = entt::to_integral(c.pawn);
                j["force"] = c.force;
            } else if constexpr (std::is_same_v<Type, SetHomeAreaCommand>) {
                j["area"] = replayRectJson(c.area);
                j["add"] = c.add;
            } else if constexpr (std::is_same_v<Type, SetMedicalCareCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["care"] = c.care;
            } else if constexpr (std::is_same_v<Type, SetPrisonerModeCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["mode"] = c.mode;
            } else if constexpr (std::is_same_v<Type, SetPrisonBedCommand>) {
                j["bed"] = entt::to_integral(c.bed);
                j["on"] = c.on;
            } else if constexpr (std::is_same_v<Type, ArrestCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["on"] = c.on;
            } else if constexpr (std::is_same_v<Type, PlaceUpperFloorCommand>) {
                j["area"] = replayRectJson(c.area);
                j["remove"] = c.remove;
            } else if constexpr (std::is_same_v<Type, StartMentalBreakCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["breakDef"] = c.breakDef;
            } else if constexpr (std::is_same_v<Type, CreateAreaCommand>) {
                j["name"] = c.name;
            } else if constexpr (std::is_same_v<Type, PaintAreaCommand>) {
                j["id"] = c.area;
                j["area"] = replayRectJson(c.rect);
                j["add"] = c.add;
            } else if constexpr (std::is_same_v<Type, DeleteAreaCommand>) {
                j["id"] = c.area;
            } else if constexpr (std::is_same_v<Type, AssignAreaCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["id"] = c.area;
            } else if constexpr (std::is_same_v<Type, ContractDiseaseCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["disease"] = c.disease;
                j["severity"] = c.severity;
                j["part"] = c.part;
            } else if constexpr (std::is_same_v<Type, EndMentalBreakCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
            } else if constexpr (std::is_same_v<Type, StartStrategyRaidCommand>) {
                j["faction"] = c.faction;
                j["points"] = static_cast<double>(c.points);
                j["edge"] = c.edge;
                j["strategy"] = c.strategy;
                j["hour"] = static_cast<double>(c.hour);
            } else if constexpr (std::is_same_v<Type, StartVisitCommand>) {
                j["faction"] = c.faction;
                j["kind"] = c.kind;
                j["traderKind"] = c.traderKind;
                j["edge"] = c.edge;
            } else if constexpr (std::is_same_v<Type, TradeCommand>) {
                j["visit"] = c.visit;
                j["negotiator"] = entt::to_integral(c.negotiator);
                const auto lines = [](const std::vector<TradeLine>& list) {
                    ReplayJson array = ReplayJson::array();
                    for (const TradeLine& l : list) {
                        ReplayJson line;
                        line["thing"] = l.thing;
                        line["count"] = l.count;
                        array.push_back(std::move(line));
                    }
                    return array;
                };
                j["buy"] = lines(c.buy);
                j["sell"] = lines(c.sell);
                if (c.map >= 0) {
                    j["map"] = c.map;
                }
            } else if constexpr (std::is_same_v<Type, AdjustGoodwillCommand>) {
                j["faction"] = c.faction;
                j["delta"] = c.delta;
            } else if constexpr (std::is_same_v<Type, GiftCommand>) {
                j["visit"] = c.visit;
                ReplayJson array = ReplayJson::array();
                for (const TradeLine& l : c.items) {
                    ReplayJson line;
                    line["thing"] = l.thing;
                    line["count"] = l.count;
                    array.push_back(std::move(line));
                }
                j["items"] = std::move(array);
                if (c.map >= 0) {
                    j["map"] = c.map;
                }
            } else if constexpr (std::is_same_v<Type, ShipCommand>) {
                j["action"] = c.action;
                j["thing"] = entt::to_integral(c.thing);
                j["pawn"] = entt::to_integral(c.pawn);
            } else if constexpr (std::is_same_v<Type, StarshipCommand>) {
                j["action"] = c.action;
                j["tile"] = c.tile;
                j["pawn"] = entt::to_integral(c.pawn);
            } else if constexpr (std::is_same_v<Type, QuestCommand>) {
                j["action"] = c.action;
                j["quest"] = c.quest;
                j["kind"] = c.kind;
            } else if constexpr (std::is_same_v<Type, AttuneCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["level"] = c.level;
            } else if constexpr (std::is_same_v<Type, LearnPowerCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["power"] = c.power;
            } else if constexpr (std::is_same_v<Type, CastPowerCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["power"] = c.power;
                j["target"] = entt::to_integral(c.target);
                j["cell"] = {c.cell.x, c.cell.y, c.cell.level};
                j["player"] = c.player;
            } else if constexpr (std::is_same_v<Type, FastTravelCommand>) {
                j["pawn"] = entt::to_integral(c.pawn);
                j["x"] = static_cast<double>(c.x);
                j["y"] = static_cast<double>(c.y);
            } else if constexpr (std::is_same_v<Type, SkipNightCommand> || std::is_same_v<Type, CancelSkipCommand>) {
                // no fields
            } else if constexpr (std::is_same_v<Type, CaravanCommand>) {
                j["action"] = c.action;
                j["caravan"] = c.caravan;
                j["tile"] = c.tile;
                ReplayOrderedJson pawns = ReplayOrderedJson::array();
                for (const Entity e : c.pawns) {
                    pawns.push_back(entt::to_integral(e));
                }
                j["pawns"] = pawns;
                ReplayOrderedJson items = ReplayOrderedJson::array();
                for (const Entity e : c.items) {
                    items.push_back(entt::to_integral(e));
                }
                j["items"] = items;
                j["map"] = c.map;
            } else if constexpr (std::is_same_v<Type, ArtilleryCommand>) {
                j["action"] = c.action;
                j["building"] = entt::to_integral(c.building);
                j["pawn"] = entt::to_integral(c.pawn);
                j["target"] = entt::to_integral(c.target);
                j["x"] = static_cast<double>(c.x);
                j["y"] = static_cast<double>(c.y);
            } else if constexpr (std::is_same_v<Type, CommsCommand>) {
                j["action"] = c.action;
                j["faction"] = c.faction;
                j["traderKind"] = c.traderKind;
                j["negotiator"] = entt::to_integral(c.negotiator);
            } else {
                // Nested, not one more else-if: MSVC stops at 128 nested blocks (C1061).
                if constexpr (std::is_same_v<Type, PodCommand>) {
                    j["action"] = c.action;
                    j["group"] = c.group;
                    for (const auto& [key, list] : {std::pair<const char*, const std::vector<Entity>*>{"pods", &c.pods},
                                                    std::pair<const char*, const std::vector<Entity>*>{"pawns", &c.pawns},
                                                    std::pair<const char*, const std::vector<Entity>*>{"items", &c.items}}) {
                        ReplayOrderedJson array = ReplayOrderedJson::array();
                        for (const Entity e : *list) {
                            array.push_back(entt::to_integral(e));
                        }
                        j[key] = array;
                    }
                    j["tile"] = c.tile;
                    j["arrival"] = c.arrival;
                    j["x"] = c.x;
                    j["y"] = c.y;
                } else {
                    if constexpr (std::is_same_v<Type, ScannerCommand>) {
                        j["building"] = entt::to_integral(c.building);
                        j["ore"] = c.ore;
                    } else if constexpr (std::is_same_v<Type, InventoryCommand>) {
                        j["pawn"] = entt::to_integral(c.pawn);
                        j["action"] = c.action;
                        j["item"] = entt::to_integral(c.item);
                        j["count"] = c.count;
                    } else if constexpr (std::is_same_v<Type, SetOutfitFightGearCommand>) {
                        j["outfit"] = c.outfit;
                        j["armourInBag"] = c.armourInBag;
                        j["clothesInBag"] = c.clothesInBag;
                    } else if constexpr (std::is_same_v<Type, SetOutfitLookCommand>) {
                        j["outfit"] = c.outfit;
                        j["female"] = c.female;
                        for (size_t slot = 0; slot < c.look.picks.size(); ++slot) {
                            j[kReplayLookKeys[slot][0]] = c.look.picks[slot].look;
                            j[kReplayLookKeys[slot][1]] = static_cast<int>(c.look.picks[slot].colour);
                        }
                    } else if constexpr (std::is_same_v<Type, HideGearCommand>) {
                        j["pawn"] = entt::to_integral(c.pawn);
                        j["hide"] = c.hide;
                    } else if constexpr (std::is_same_v<Type, GearChoiceCommand>) {
                        j["pawn"] = entt::to_integral(c.pawn);
                        j["action"] = static_cast<int>(c.action);
                        j["slot"] = static_cast<int>(c.slot);
                        j["value"] = c.value;
                        j["flags"] = c.flags;
                    } else if constexpr (std::is_same_v<Type, SetDayLengthCommand>) {
                        j["minutes"] = c.minutes;
                    } else if constexpr (std::is_same_v<Type, SleepCommand>) {
                        j["pawn"] = entt::to_integral(c.pawn);
                        j["bed"] = entt::to_integral(c.bed);
                        j["wake"] = c.wake;
                    } else if constexpr (std::is_same_v<Type, SetLandingZoneCommand>) {
                        j["area"] = replayRectJson(c.area);
                        j["add"] = c.add;
                    } else if constexpr (std::is_same_v<Type, PatchCommand>) {
                        j["pawn"] = entt::to_integral(c.pawn);
                    } else if constexpr (std::is_same_v<Type, SetAlertCommand>) {
                        j["pawn"] = entt::to_integral(c.pawn);
                        j["alert"] = c.alert;
                    } else {
                        // Written before the visit (MSVC nesting limit).
                        static_assert(std::is_same_v<Type, WaterOrderCommand> || std::is_same_v<Type, SuggestConcubineCommand> || std::is_same_v<Type, ConcubineRoleCommand> || std::is_same_v<Type, SetWorkSquareCommand> || std::is_same_v<Type, RerollColonistCommand> || std::is_same_v<Type, UseTalentMoveCommand> || std::is_same_v<Type, AddTalentXpCommand> || std::is_same_v<Type, CarryWeaponCommand> || std::is_same_v<Type, RestoreZoneCommand> || std::is_same_v<Type, ShieldCommand> ||
                                          std::is_same_v<Type, FocusCommand> ||
                                          std::is_same_v<Type, SetFightResponseCommand> ||
                                          std::is_same_v<Type, LevelEarthCommand> ||
                                          std::is_same_v<Type, CancelEarthworksCommand> ||
                                          std::is_same_v<Type, UnstuckCommand> ||
                                          std::is_same_v<Type, PrioritizeWorkCommand> ||
                                          std::is_same_v<Type, SetRepairCommand> || std::is_same_v<Type, GatheringCommand> || std::is_same_v<Type, WireCommand> || std::is_same_v<Type, ThingMarkCommand> || std::is_same_v<Type, GodModeCommand> || std::is_same_v<Type, DevEventCommand> || std::is_same_v<Type, CycloneCommand> || std::is_same_v<Type, MountCallCommand> || std::is_same_v<Type, VolcanoCommand> || std::is_same_v<Type, SetCombatOptionsCommand> || std::is_same_v<Type, RoadCommand> || std::is_same_v<Type, DepartmentCommand> ||
                                          std::is_same_v<Type, FacilityCommand> ||
                                          std::is_same_v<Type, SpecialOrderCommand> ||
                                          std::is_same_v<Type, ClaimPlaceCommand> ||
                                          std::is_same_v<Type, TravelToPointCommand> ||
                                          std::is_same_v<Type, QuestTuningCommand> || std::is_same_v<Type, AbilityTuningCommand> ||
                                          std::is_same_v<Type, SquadCommand> || std::is_same_v<Type, PartyCommand> ||
                                          std::is_same_v<Type, CommanderCommand> ||
                                          std::is_same_v<Type, AssaultCommand> ||
                                          std::is_same_v<Type, AllyCommand> || std::is_same_v<Type, ConvoyCommand> || std::is_same_v<Type, TrafficCommand> ||
                                          std::is_same_v<Type, TradePersonCommand> ||
                                          std::is_same_v<Type, DraftOrderCommand> ||
                                          std::is_same_v<Type, MoveBuildingCommand> ||
                                          std::is_same_v<Type, OutingCommand> || std::is_same_v<Type, MapCommand> ||
                                          std::is_same_v<Type, SetRoofAreaCommand> ||
                                          std::is_same_v<Type, JumpCommand> ||
                                          std::is_same_v<Type, SlideCommand> ||
                                          std::is_same_v<Type, JetJumpCommand> || std::is_same_v<Type, GliderCommand> || std::is_same_v<Type, AbilityCommand> ||
                                          std::is_same_v<Type, SlaveCommand> ||
                                          std::is_same_v<Type, AircraftCommand> ||
                                          std::is_same_v<Type, PilotCommand> ||
                                          std::is_same_v<Type, RideCommand> ||
                                          std::is_same_v<Type, CoverCommand> ||
                                          std::is_same_v<Type, CarryPawnCommand> ||
                                          std::is_same_v<Type, ExecuteCommand> || std::is_same_v<Type, BodyLiesCommand> ||
                                          std::is_same_v<Type, CoverAimCommand> ||
                                          std::is_same_v<Type, SetGaitCommand> ||
                                          std::is_same_v<Type, SetWorkGroupCommand> ||
                                          std::is_same_v<Type, SetGrimeCommand> ||
                                          std::is_same_v<Type, EditColonistCommand> ||
                                          std::is_same_v<Type, SetColonistTraitsCommand>,
                                      "write every command type");
                    }
                }
            }
        },
        logged.command);
    return j;
}

// Reads JSON fields with type checks. Each reader leaves `out` alone when the key is absent and
// returns false (with `error` set) when it is present with the wrong type.
class ReplayReader {
public:
    explicit ReplayReader(std::string& error) : error_(error) {}

    template <typename Int>
    bool integer(const ReplayJson& obj, const char* key, Int& out, const std::string& where) {
        const auto it = obj.find(key);
        if (it == obj.end()) {
            return true;
        }
        if (!it->is_number_integer()) {
            return fail(where + "." + key + " must be a whole number");
        }
        if constexpr (std::is_unsigned_v<Int>) {
            if (it->is_number_unsigned()) {
                out = static_cast<Int>(it->get<uint64_t>());
                return true;
            }
            return fail(where + "." + key + " must not be negative");
        } else {
            out = static_cast<Int>(it->get<int64_t>());
            return true;
        }
    }

    bool number(const ReplayJson& obj, const char* key, float& out, const std::string& where) {
        const auto it = obj.find(key);
        if (it == obj.end()) {
            return true;
        }
        if (!it->is_number()) {
            return fail(where + "." + key + " must be a number");
        }
        out = static_cast<float>(it->get<double>());
        return true;
    }

    bool flag(const ReplayJson& obj, const char* key, bool& out, const std::string& where) {
        const auto it = obj.find(key);
        if (it == obj.end()) {
            return true;
        }
        if (!it->is_boolean()) {
            return fail(where + "." + key + " must be true or false");
        }
        out = it->get<bool>();
        return true;
    }

    bool text(const ReplayJson& obj, const char* key, std::string& out, const std::string& where) {
        const auto it = obj.find(key);
        if (it == obj.end()) {
            return true;
        }
        if (!it->is_string()) {
            return fail(where + "." + key + " must be text");
        }
        out = it->get<std::string>();
        return true;
    }

    // A list of thing ids (absent: empty).
    bool entities(const ReplayJson& obj, const char* key, std::vector<Entity>& out, const std::string& where) {
        const auto it = obj.find(key);
        if (it == obj.end()) {
            return true;
        }
        if (!it->is_array()) {
            return fail(where + "." + key + " must be a list of thing ids");
        }
        for (const ReplayJson& id : *it) {
            if (!id.is_number_unsigned()) {
                return fail(where + "." + key + " must be a list of thing ids");
            }
            out.push_back(static_cast<Entity>(id.get<uint32_t>()));
        }
        return true;
    }

    bool hash(const ReplayJson& obj, const char* key, uint64_t& out, bool& present, const std::string& where) {
        const auto it = obj.find(key);
        present = it != obj.end();
        if (present && !replayParseHex(*it, out)) {
            return fail(where + "." + key + " must be a hash in hex, e.g. \"00ff12ab34cd56ef\"");
        }
        return true;
    }

    bool fail(std::string message) {
        error_ = std::move(message);
        return false;
    }

private:
    std::string& error_;
};

// "area": [minX, minY, sizeX, sizeY, level]
bool replayReadRect(ReplayReader& r, const ReplayJson& j, const std::string& where, CellRect& out) {
    const auto area = j.find("area");
    if (area == j.end() || !area->is_array() || area->size() != 5) {
        return r.fail(where + ".area must be [minX, minY, sizeX, sizeY, level]");
    }
    int v[5] = {};
    for (size_t i = 0; i < 5; ++i) {
        if (!(*area)[i].is_number_integer()) {
            return r.fail(where + ".area must be [minX, minY, sizeX, sizeY, level]");
        }
        v[i] = (*area)[i].get<int>();
    }
    if (v[2] < 0 || v[3] < 0) {
        return r.fail(where + ".area must not have a negative size");
    }
    out = CellRect{v[0], v[1], v[2], v[3], v[4]};
    return true;
}

// "priority": "Low", "Normal" (the default), "Preferred", "Important" or "Critical"
bool replayReadPriority(ReplayReader& r, const ReplayJson& j, const std::string& where, StoragePriority& out) {
    std::string name = storagePriorityName(StoragePriority::Normal);
    if (!r.text(j, "priority", name, where)) {
        return false;
    }
    for (const StoragePriority p : kReplayPriorities) {
        if (name == storagePriorityName(p)) {
            out = p;
            return true;
        }
    }
    return r.fail(where + ".priority must be Low, Normal, Preferred, Important or Critical");
}


// "kind": "Mine", "CutPlant", "HarvestPlant", "RemoveFloor", "AddWindow", "RemoveWindow" or "RemoveCeiling"; "None" (cancelling only) means every kind.
bool replayReadDesignation(ReplayReader& r, const ReplayJson& j, const std::string& where, DesignationKind& out) {
    std::string name = designationKindName(out);
    if (!r.text(j, "kind", name, where)) {
        return false;
    }
    for (const DesignationKind k : {DesignationKind::None, DesignationKind::Mine, DesignationKind::CutPlant, DesignationKind::HarvestPlant, DesignationKind::RemoveFloor,
                                    DesignationKind::AddWindow, DesignationKind::RemoveWindow, DesignationKind::RemoveCeiling}) {
        if (name == designationKindName(k)) {
            out = k;
            return true;
        }
    }
    return r.fail(where + ".kind must be None, Mine, CutPlant, HarvestPlant, RemoveFloor, AddWindow, RemoveWindow or RemoveCeiling");
}

// "mode": "Count" (the default), "UntilHave" or "Forever"
bool replayReadBillMode(ReplayReader& r, const ReplayJson& j, const std::string& where, BillMode& out) {
    std::string name = billModeName(BillMode::Count);
    if (!r.text(j, "mode", name, where)) {
        return false;
    }
    for (const BillMode m : {BillMode::Count, BillMode::UntilHave, BillMode::Forever}) {
        if (name == billModeName(m)) {
            out = m;
            return true;
        }
    }
    return r.fail(where + ".mode must be Count, UntilHave or Forever");
}

bool replayReadCellAndRot(ReplayReader& r, const ReplayJson& j, const std::string& where, CellPos& cellOut, Rot4& rotOut) {
    std::string rot = kReplayRotNames[0];
    if (!r.text(j, "rot", rot, where)) {
        return false;
    }
    const auto cell = j.find("cell");
    if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
        !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer()) {
        return r.fail(where + ".cell must be [x, y, level]");
    }
    cellOut = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
    for (int i = 0; i < 4; ++i) {
        if (rot == kReplayRotNames[i]) {
            rotOut = static_cast<Rot4>(i);
            return true;
        }
    }
    return r.fail(where + ".rot must be North, East, South or West");
}

// A cell as [x, y, level]; left alone when the key is absent.
bool replayCell(ReplayReader& r, const ReplayJson& j, const char* key, CellPos& out, const std::string& where) {
    const auto cell = j.find(key);
    if (cell == j.end()) {
        return true;
    }
    if (!cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() || !(*cell)[1].is_number_integer() ||
        !(*cell)[2].is_number_integer()) {
        return r.fail(where + "." + key + " must be [x, y, level]");
    }
    out = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
    return true;
}

bool replayReadCommand(ReplayReader& r, const ReplayJson& j, const std::string& where, LoggedCommand& out) {
    if (!j.is_object()) {
        return r.fail(where + " must be an object");
    }
    if (!j.contains("step") || !j.contains("type")) {
        return r.fail(where + " needs \"step\" and \"type\"");
    }
    std::string type;
    if (!r.integer(j, "step", out.step, where) || !r.text(j, "type", type, where)) {
        return false;
    }
    if (out.step < 0) {
        return r.fail(where + ".step must not be negative");
    }
    if (type == "SpawnThing") {
        SpawnThingCommand c;
        std::string rot = kReplayRotNames[0];
        if (!r.text(j, "def", c.def, where) || !r.integer(j, "count", c.count, where) || !r.text(j, "rot", rot, where)) {
            return false;
        }
        const auto cell = j.find("cell");
        if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
            !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer()) {
            return r.fail(where + ".cell must be [x, y, level]");
        }
        c.cell = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
        bool rotFound = false;
        for (int i = 0; i < 4; ++i) {
            if (rot == kReplayRotNames[i]) {
                c.rot = static_cast<Rot4>(i);
                rotFound = true;
            }
        }
        if (!rotFound) {
            return r.fail(where + ".rot must be North, East, South or West");
        }
        out.command = std::move(c);
    } else if (type == "DestroyThing") {
        uint32_t thing = entt::to_integral(kNoEntity);
        if (!r.integer(j, "thing", thing, where)) {
            return false;
        }
        out.command = DestroyThingCommand{static_cast<Entity>(thing)};
    } else if (type == "ControlPawn") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        out.command = ControlPawnCommand{static_cast<Entity>(pawn)};
    } else if (type == "DirectMove") {
        DirectMoveCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        for (const auto& [key, field] : {std::pair<const char*, float*>{"x", &c.x}, std::pair<const char*, float*>{"y", &c.y}}) {
            const auto it = j.find(key);
            if (it == j.end() || !it->is_number()) {
                return r.fail(where + "." + key + " must be a number");
            }
            *field = static_cast<float>(it->get<double>());
        }
        out.command = c;
    } else if (type == "SetLineage") {
        SetLineageCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "lineage", c.lineage, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "DamagePawn") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        DamagePawnCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "damageType", c.damageType, where) ||
            !r.number(j, "amount", c.amount, where) || !r.integer(j, "part", c.part, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "TendPawn") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        TendPawnCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.number(j, "quality", c.quality, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "SetWorkPriority") {
        SetWorkPriorityCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "workType", c.workType, where) ||
            !r.integer(j, "priority", c.priority, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "CreateStockpile") {
        CreateStockpileCommand c;
        if (!replayReadRect(r, j, where, c.area) || !replayReadPriority(r, j, where, c.priority)) {
            return false;
        }
        out.command = c;
    } else if (type == "RemoveZoneCells") {
        RemoveZoneCellsCommand c;
        if (!replayReadRect(r, j, where, c.area)) {
            return false;
        }
        out.command = c;
    } else if (type == "SetStockpilePriority") {
        SetStockpilePriorityCommand c;
        if (!r.integer(j, "zone", c.zone, where) || !replayReadPriority(r, j, where, c.priority)) {
            return false;
        }
        out.command = c;
    } else if (type == "SetStockpileAllowed") {
        SetStockpileAllowedCommand c;
        if (!r.integer(j, "zone", c.zone, where) || !r.text(j, "def", c.def, where) ||
            !r.flag(j, "allowed", c.allowed, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "OrderHaul") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t thing = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "thing", thing, where)) {
            return false;
        }
        out.command = OrderHaulCommand{static_cast<Entity>(pawn), static_cast<Entity>(thing)};
    } else if (type == "SetSchedule") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        SetScheduleCommand c;
        std::string kind = scheduleKindName(c.kind);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "hour", c.hour, where) || !r.text(j, "kind", kind, where)) {
            return false;
        }
        bool known = false;
        for (const ScheduleKind k : {ScheduleKind::Anything, ScheduleKind::Work, ScheduleKind::Joy, ScheduleKind::Sleep}) {
            if (kind == scheduleKindName(k)) {
                c.kind = k;
                known = true;
            }
        }
        if (!known) {
            return r.fail(where + ".kind must be Anything, Work, Joy or Sleep");
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "AssignBed") {
        uint32_t bed = entt::to_integral(kNoEntity);
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "bed", bed, where) || !r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        out.command = AssignBedCommand{static_cast<Entity>(bed), static_cast<Entity>(pawn)};
    } else if (type == "PlaceBlueprint") {
        PlaceBlueprintCommand c;
        if (!r.text(j, "def", c.def, where) || !r.text(j, "stuff", c.stuff, where) ||
            !replayReadCellAndRot(r, j, where, c.cell, c.rot)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "CancelBuild" || type == "Deconstruct") {
        uint32_t thing = entt::to_integral(kNoEntity);
        if (!r.integer(j, "thing", thing, where)) {
            return false;
        }
        if (type == "CancelBuild") {
            out.command = CancelBuildCommand{static_cast<Entity>(thing)};
        } else {
            out.command = DeconstructCommand{static_cast<Entity>(thing)};
        }
    } else if (type == "Equip") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t item = entt::to_integral(kNoEntity);
        bool dual = false;
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "item", item, where) || !r.flag(j, "dualWield", dual, where)) {
            return false;
        }
        out.command = EquipCommand{static_cast<Entity>(pawn), static_cast<Entity>(item), dual};
    } else if (type == "Shoot") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t target = entt::to_integral(kNoEntity);
        ShootCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "target", target, where) ||
            !r.flag(j, "player", c.player, where)) {
            return false;
        }
        const auto point = j.find("point");
        if (point != j.end()) {
            if (!point->is_array() || point->size() != 3 || !(*point)[0].is_number() || !(*point)[1].is_number() ||
                !(*point)[2].is_number()) {
                return r.fail(where + ".point must be [x, y, z]");
            }
            c.x = (*point)[0].get<float>();
            c.y = (*point)[1].get<float>();
            c.z = (*point)[2].get<float>();
        }
        uint32_t aimPawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "aimPawn", aimPawn, where) || !r.integer(j, "aimPart", c.aimPart, where)) {
            return false;
        }
        const auto spot = j.find("aimSpot");
        if (spot != j.end()) {
            if (!spot->is_array() || spot->size() != 3 || !(*spot)[0].is_number() || !(*spot)[1].is_number() ||
                !(*spot)[2].is_number()) {
                return r.fail(where + ".aimSpot must be [dx, dy, up]");
            }
            c.aimDx = (*spot)[0].get<float>();
            c.aimDy = (*spot)[1].get<float>();
            c.aimUp = (*spot)[2].get<float>();
        }
        if (const auto charge = j.find("charge"); charge != j.end()) {
            if (!charge->is_number()) {
                return r.fail(where + ".charge must be a number");
            }
            c.charge = charge->get<float>();
        }
        c.aimPawn = static_cast<Entity>(aimPawn);
        c.pawn = static_cast<Entity>(pawn);
        c.target = static_cast<Entity>(target);
        out.command = c;
    } else if (type == "SetStance") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        std::string stance = kReplayStanceNames[0];
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "stance", stance, where)) {
            return false;
        }
        SetStanceCommand c;
        c.pawn = static_cast<Entity>(pawn);
        bool found = false;
        for (int i = 0; i < 3; ++i) {
            if (stance == kReplayStanceNames[i]) {
                c.stance = static_cast<Stance>(i);
                found = true;
            }
        }
        if (!found) {
            return r.fail(where + ".stance must be Standing, Crouching or Prone");
        }
        out.command = c;
    } else if (type == "Designate") {
        DesignateCommand c;
        if (!replayReadRect(r, j, where, c.area) || !replayReadDesignation(r, j, where, c.kind)) {
            return false;
        }
        if (c.kind == DesignationKind::None) {
            return r.fail(where + ".kind must be Mine, CutPlant, HarvestPlant, RemoveFloor, AddWindow, RemoveWindow or RemoveCeiling");
        }
        if (const auto trees = j.find("treesOnly"); trees != j.end()) {
            if (!trees->is_boolean()) {
                return r.fail(where + ".treesOnly must be true or false");
            }
            c.treesOnly = trees->get<bool>();
        }
        out.command = c;
    } else if (type == "CancelDesignations") {
        CancelDesignationsCommand c;
        if (!replayReadRect(r, j, where, c.area) || !replayReadDesignation(r, j, where, c.kind)) {
            return false;
        }
        out.command = c;
    } else if (type == "Draft") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        DraftCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.flag(j, "drafted", c.drafted, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "MoveOrder") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        const auto cell = j.find("cell");
        if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
            !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer()) {
            return r.fail(where + ".cell must be [x, y, level]");
        }
        out.command = MoveOrderCommand{static_cast<Entity>(pawn),
                                       CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()}};
    } else if (type == "AttackOrder") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t target = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "target", target, where)) {
            return false;
        }
        out.command = AttackOrderCommand{static_cast<Entity>(pawn), static_cast<Entity>(target)};
    } else if (type == "SetFaction") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        SetFactionCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "faction", c.faction, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "Reload") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        out.command = ReloadCommand{static_cast<Entity>(pawn)};
    } else if (type == "AddBill") {
        AddBillCommand c;
        uint32_t building = entt::to_integral(kNoEntity);
        if (!r.integer(j, "building", building, where) || !r.text(j, "recipe", c.recipe, where) ||
            !replayReadBillMode(r, j, where, c.mode) || !r.integer(j, "count", c.count, where)) {
            return false;
        }
        c.building = static_cast<Entity>(building);
        out.command = std::move(c);
    } else if (type == "RemoveBill") {
        RemoveBillCommand c;
        uint32_t building = entt::to_integral(kNoEntity);
        if (!r.integer(j, "building", building, where) || !r.integer(j, "bill", c.bill, where)) {
            return false;
        }
        c.building = static_cast<Entity>(building);
        out.command = c;
    } else if (type == "SetBill") {
        SetBillCommand c;
        uint32_t building = entt::to_integral(kNoEntity);
        if (!r.integer(j, "building", building, where) || !r.integer(j, "bill", c.bill, where) ||
            !replayReadBillMode(r, j, where, c.mode) || !r.integer(j, "count", c.count, where) ||
            !r.flag(j, "suspended", c.suspended, where)) {
            return false;
        }
        c.building = static_cast<Entity>(building);
        out.command = c;
    } else if (type == "SetBillOptions") {
        SetBillOptionsCommand c;
        uint32_t building = entt::to_integral(kNoEntity);
        if (!r.integer(j, "building", building, where) || !r.integer(j, "bill", c.bill, where) ||
            !r.integer(j, "skillMin", c.skillMin, where) || !r.integer(j, "skillMax", c.skillMax, where) ||
            !r.number(j, "radius", c.radius, where) || !r.integer(j, "storeZone", c.storeZone, where) ||
            !r.integer(j, "unpauseAt", c.unpauseAt, where) || !r.integer(j, "countZone", c.countZone, where)) {
            return false;
        }
        const auto list = j.find("disallowed");
        if (list != j.end()) {
            if (!list->is_array()) {
                return r.fail(where + ".disallowed must be a list of def names");
            }
            for (const ReplayJson& name : *list) {
                if (!name.is_string()) {
                    return r.fail(where + ".disallowed must be a list of def names");
                }
                c.disallowed.push_back(name.get<std::string>());
            }
        }
        c.building = static_cast<Entity>(building);
        out.command = std::move(c);
    } else if (type == "MoveBill") {
        MoveBillCommand c;
        uint32_t building = entt::to_integral(kNoEntity);
        if (!r.integer(j, "building", building, where) || !r.integer(j, "bill", c.bill, where) ||
            !r.integer(j, "index", c.index, where)) {
            return false;
        }
        c.building = static_cast<Entity>(building);
        out.command = c;
    } else if (type == "TakeDrug") {
        TakeDrugCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t thing = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "thing", thing, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        c.thing = static_cast<Entity>(thing);
        out.command = c;
    } else if (type == "SetDrugPolicy") {
        SetDrugPolicyCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "policy", c.policy, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "SetDrugPolicyEntry") {
        SetDrugPolicyEntryCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "drug", c.drug, where) || !r.flag(j, "forAddiction", c.forAddiction, where) ||
            !r.flag(j, "forJoy", c.forJoy, where) || !r.flag(j, "scheduled", c.scheduled, where) ||
            !r.number(j, "daysFrequency", c.daysFrequency, where) || !r.number(j, "moodBelow", c.moodBelow, where) ||
            !r.number(j, "joyBelow", c.joyBelow, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "AddOperation") {
        AddOperationCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "recipe", c.recipe, where) || !r.integer(j, "part", c.part, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "RemoveOperation") {
        RemoveOperationCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "operation", c.operation, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "SetRefuel") {
        SetRefuelCommand c;
        uint32_t building = entt::to_integral(kNoEntity);
        if (!r.integer(j, "building", building, where) || !r.flag(j, "autoRefuel", c.autoRefuel, where) ||
            !r.flag(j, "fillNow", c.fillNow, where)) {
            return false;
        }
        c.building = static_cast<Entity>(building);
        out.command = c;
    } else if (type == "SetThermostat") {
        SetThermostatCommand c;
        uint32_t building = entt::to_integral(kNoEntity);
        if (!r.integer(j, "building", building, where) || !r.number(j, "celsius", c.celsius, where) ||
            !r.flag(j, "clear", c.clear, where)) {
            return false;
        }
        c.building = static_cast<Entity>(building);
        out.command = c;
    } else if (type == "HandsOn") {
        HandsOnCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t thing = entt::to_integral(kNoEntity);
        std::string mode = "Work";
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "thing", thing, where) || !r.text(j, "mode", mode, where)) {
            return false;
        }
        if (mode == "Work") {
            c.mode = HandsOnMode::Work;
        } else if (mode == "PutDown") {
            c.mode = HandsOnMode::PutDown;
        } else if (mode == "Stop") {
            c.mode = HandsOnMode::Stop;
        } else {
            return r.fail(where + ".mode must be Work, PutDown or Stop");
        }
        const auto cell = j.find("cell");
        if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
            !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer()) {
            return r.fail(where + ".cell must be [x, y, level]");
        }
        c.pawn = static_cast<Entity>(pawn);
        c.thing = static_cast<Entity>(thing);
        c.cell = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
        out.command = c;
    } else if (type == "Flick") {
        uint32_t thing = entt::to_integral(kNoEntity);
        FlickCommand c;
        if (!r.integer(j, "thing", thing, where) || !r.flag(j, "on", c.on, where)) {
            return false;
        }
        c.thing = static_cast<Entity>(thing);
        out.command = c;
    } else if (type == "SetOutfit") {
        SetOutfitCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "outfit", c.outfit, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "EditOutfit") {
        EditOutfitCommand c;
        if (!r.integer(j, "outfit", c.outfit, where) || !r.number(j, "hitPointsMin", c.hitPointsMin, where) ||
            !r.number(j, "hitPointsMax", c.hitPointsMax, where) || !r.integer(j, "qualityMin", c.qualityMin, where) ||
            !r.integer(j, "qualityMax", c.qualityMax, where)) {
            return false;
        }
        const auto list = j.find("disallowed");
        if (list != j.end()) {
            if (!list->is_array()) {
                return r.fail(where + ".disallowed must be a list of def names");
            }
            for (const ReplayJson& name : *list) {
                if (!name.is_string()) {
                    return r.fail(where + ".disallowed must be a list of def names");
                }
                c.disallowed.push_back(name.get<std::string>());
            }
        }
        out.command = std::move(c);
    } else if (type == "AddOutfit") {
        AddOutfitCommand c;
        if (!r.text(j, "name", c.name, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "RemoveOutfit") {
        RemoveOutfitCommand c;
        if (!r.integer(j, "outfit", c.outfit, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "Strip") {
        StripCommand c;
        uint32_t thing = entt::to_integral(kNoEntity);
        if (!r.integer(j, "thing", thing, where) || !r.flag(j, "strip", c.strip, where)) {
            return false;
        }
        c.thing = static_cast<Entity>(thing);
        out.command = c;
    } else if (type == "RepairGear") {
        RepairGearCommand c;
        uint32_t thing = entt::to_integral(kNoEntity);
        if (!r.integer(j, "thing", thing, where) || !r.flag(j, "repair", c.repair, where)) {
            return false;
        }
        c.thing = static_cast<Entity>(thing);
        out.command = c;
    } else if (type == "FitUpgrade") {
        FitUpgradeCommand c;
        uint32_t thing = entt::to_integral(kNoEntity);
        if (!r.integer(j, "thing", thing, where) || !r.text(j, "part", c.part, where) || !r.flag(j, "fit", c.fit, where)) {
            return false;
        }
        c.thing = static_cast<Entity>(thing);
        out.command = c;
    } else if (type == "Interact") {
        InteractCommand c;
        uint32_t initiator = entt::to_integral(kNoEntity);
        uint32_t recipient = entt::to_integral(kNoEntity);
        int64_t outcome = -1;
        if (!r.integer(j, "initiator", initiator, where) || !r.integer(j, "recipient", recipient, where) ||
            !r.text(j, "interaction", c.interaction, where) || !r.integer(j, "outcome", outcome, where)) {
            return false;
        }
        c.initiator = static_cast<Entity>(initiator);
        c.recipient = static_cast<Entity>(recipient);
        c.outcome = static_cast<int>(outcome);
        out.command = std::move(c);
    } else if (type == "ShortCircuit") {
        uint32_t thing = entt::to_integral(kNoEntity);
        if (!r.integer(j, "thing", thing, where)) {
            return false;
        }
        out.command = ShortCircuitCommand{static_cast<Entity>(thing)};
    } else if (type == "Throw") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t target = entt::to_integral(kNoEntity);
        ThrowCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "item", c.item, where) || !r.integer(j, "target", target, where) ||
            !r.flag(j, "player", c.player, where)) {
            return false;
        }
        const auto point = j.find("point");
        if (point != j.end()) {
            if (!point->is_array() || point->size() != 2 || !(*point)[0].is_number() || !(*point)[1].is_number()) {
                return r.fail(where + ".point must be [x, y]");
            }
            c.x = (*point)[0].get<float>();
            c.y = (*point)[1].get<float>();
        }
        c.pawn = static_cast<Entity>(pawn);
        c.target = static_cast<Entity>(target);
        out.command = c;
    } else if (type == "Explode") {
        ExplodeCommand c;
        if (!r.number(j, "radius", c.radius, where) || !r.number(j, "damage", c.damage, where) ||
            !r.text(j, "damageType", c.damageType, where) || !r.number(j, "penetration", c.penetration, where)) {
            return false;
        }
        const auto point = j.find("point");
        if (point == j.end() || !point->is_array() || point->size() != 2 || !(*point)[0].is_number() || !(*point)[1].is_number()) {
            return r.fail(where + ".point must be [x, y]");
        }
        c.x = (*point)[0].get<float>();
        c.y = (*point)[1].get<float>();
        if (const auto shell = j.find("projectile"); shell != j.end() && shell->is_string()) {
            c.projectile = shell->get<std::string>();
        }
        out.command = c;
    } else if (type == "Climb") {
        ClimbCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        for (const auto& [key, field] : {std::pair<const char*, float*>{"dx", &c.dx}, std::pair<const char*, float*>{"dy", &c.dy}}) {
            const auto it = j.find(key);
            if (it == j.end() || !it->is_number()) {
                return r.fail(where + "." + key + " must be a number");
            }
            *field = static_cast<float>(it->get<double>());
        }
        out.command = c;
    } else if (type == "DodgeRoll") {
        DodgeRollCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        for (const auto& [key, field] : {std::pair<const char*, float*>{"dx", &c.dx}, std::pair<const char*, float*>{"dy", &c.dy}}) {
            const auto it = j.find(key);
            if (it == j.end() || !it->is_number()) {
                return r.fail(where + "." + key + " must be a number");
            }
            *field = static_cast<float>(it->get<double>());
        }
        out.command = c;
    } else if (type == "SetResearch" || type == "UnlockResearch") {
        std::string project;
        if (!r.text(j, "project", project, where)) {
            return false;
        }
        if (type == "SetResearch") {
            out.command = SetResearchCommand{project};
        } else {
            out.command = UnlockResearchCommand{project};
        }
    } else if (type == "MarkAnimal") {
        MarkAnimalCommand c;
        uint32_t animal = entt::to_integral(kNoEntity);
        if (!r.integer(j, "animal", animal, where) || !r.text(j, "mark", c.mark, where) || !r.flag(j, "on", c.on, where)) {
            return false;
        }
        c.animal = static_cast<Entity>(animal);
        out.command = std::move(c);
    } else if (type == "SetTraining") {
        SetTrainingCommand c;
        uint32_t animal = entt::to_integral(kNoEntity);
        if (!r.integer(j, "animal", animal, where) || !r.text(j, "trainable", c.trainable, where) ||
            !r.flag(j, "wanted", c.wanted, where)) {
            return false;
        }
        c.animal = static_cast<Entity>(animal);
        out.command = std::move(c);
    } else if (type == "MarkAnimalsInArea") {
        MarkAnimalsInAreaCommand c;
        if (!replayReadRect(r, j, where, c.area) || !r.text(j, "mark", c.mark, where) || !r.flag(j, "on", c.on, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "SetAnimalName") {
        SetAnimalNameCommand c;
        uint32_t animal = entt::to_integral(kNoEntity);
        if (!r.integer(j, "animal", animal, where) || !r.text(j, "name", c.name, where)) {
            return false;
        }
        c.animal = static_cast<Entity>(animal);
        out.command = std::move(c);
    } else if (type == "CreateAnimalZone") {
        CreateAnimalZoneCommand c;
        if (!replayReadRect(r, j, where, c.area)) {
            return false;
        }
        out.command = c;
    } else if (type == "RemoveAnimalZoneCells") {
        RemoveAnimalZoneCellsCommand c;
        if (!replayReadRect(r, j, where, c.area)) {
            return false;
        }
        out.command = c;
    } else if (type == "AssignAnimalZone") {
        AssignAnimalZoneCommand c;
        uint32_t animal = entt::to_integral(kNoEntity);
        if (!r.integer(j, "animal", animal, where) || !r.integer(j, "zone", c.zone, where)) {
            return false;
        }
        c.animal = static_cast<Entity>(animal);
        out.command = c;
    } else if (type == "SetBreeding") {
        SetBreedingCommand c;
        uint32_t animal = entt::to_integral(kNoEntity);
        if (!r.integer(j, "animal", animal, where) || !r.integer(j, "zone", c.zone, where) || !r.flag(j, "allow", c.allow, where)) {
            return false;
        }
        c.animal = static_cast<Entity>(animal);
        out.command = c;
    } else if (type == "UseTalentMove") {
        UseTalentMoveCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "talent", c.talent, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "SpendTalentPoint") {
        SpendTalentPointCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "talent", c.talent, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "CreateGrowingZone") {
        CreateGrowingZoneCommand c;
        if (!replayReadRect(r, j, where, c.area) || !r.text(j, "crop", c.crop, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "RemoveGrowingZoneCells") {
        RemoveGrowingZoneCellsCommand c;
        if (!replayReadRect(r, j, where, c.area)) {
            return false;
        }
        out.command = c;
    } else if (type == "SetNarrator") {
        SetNarratorCommand c;
        if (!r.text(j, "narrator", c.narrator, where) || !r.text(j, "difficulty", c.difficulty, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "RerollColonist") {
        RerollColonistCommand c;
        if (!r.integer(j, "slot", c.slot, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "FireIncident") {
        FireIncidentCommand c;
        if (!r.text(j, "incident", c.incident, where) || !r.number(j, "points", c.points, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "SetGrowingZoneCrop") {
        SetGrowingZoneCropCommand c;
        if (!r.integer(j, "zone", c.zone, where) || !r.text(j, "crop", c.crop, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "RearmTrap") {
        RearmTrapCommand c;
        uint32_t trap = entt::to_integral(kNoEntity);
        if (!r.integer(j, "trap", trap, where)) {
            return false;
        }
        c.trap = static_cast<Entity>(trap);
        out.command = std::move(c);
    } else if (type == "Attune") {
        AttuneCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "level", c.level, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "LearnPower") {
        LearnPowerCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "power", c.power, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "CastPower") {
        CastPowerCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t target = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "power", c.power, where) || !r.integer(j, "target", target, where) ||
            !replayCell(r, j, "cell", c.cell, where) || !r.flag(j, "player", c.player, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        c.target = static_cast<Entity>(target);
        out.command = std::move(c);
    } else if (type == "CarryWeapon") {
        CarryWeaponCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t item = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "item", item, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        c.item = static_cast<Entity>(item);
        out.command = std::move(c);
    } else if (type == "SwitchWeapon") {
        SwitchWeaponCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t slot = 0;
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "slot", slot, where)) {
            return false;
        }
        if (slot >= static_cast<uint32_t>(kWeaponSlotCount)) {
            return r.fail(where + ".slot must be 0 (Primary), 1 (Sidearm) or 2 (Melee)");
        }
        c.pawn = static_cast<Entity>(pawn);
        c.slot = static_cast<WeaponSlot>(slot);
        out.command = std::move(c);
    } else if (type == "AddTalentXp") {
        AddTalentXpCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "amount", c.amount, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "SetMedicalCare") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        SetMedicalCareCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "care", c.care, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "CreateArea") {
        CreateAreaCommand c;
        if (!r.text(j, "name", c.name, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "PaintArea") {
        PaintAreaCommand c;
        if (!r.integer(j, "id", c.area, where) || !replayReadRect(r, j, where, c.rect) || !r.flag(j, "add", c.add, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "DeleteArea") {
        DeleteAreaCommand c;
        if (!r.integer(j, "id", c.area, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "AssignArea") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        AssignAreaCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "id", c.area, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "ContractDisease") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        ContractDiseaseCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "disease", c.disease, where) ||
            !r.number(j, "severity", c.severity, where) || !r.integer(j, "part", c.part, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "SetPrisonerMode") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        SetPrisonerModeCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "mode", c.mode, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "SetPrisonBed") {
        uint32_t bed = entt::to_integral(kNoEntity);
        SetPrisonBedCommand c;
        if (!r.integer(j, "bed", bed, where) || !r.flag(j, "on", c.on, where)) {
            return false;
        }
        c.bed = static_cast<Entity>(bed);
        out.command = std::move(c);
    } else if (type == "Arrest") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        ArrestCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.flag(j, "on", c.on, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "PlaceUpperFloor") {
        PlaceUpperFloorCommand c;
        if (!replayReadRect(r, j, where, c.area) || !r.flag(j, "remove", c.remove, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "PlaceFloor") {
        PlaceFloorCommand c;
        if (!replayReadRect(r, j, where, c.area) || !r.text(j, "floor", c.floor, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "AddFilth") {
        AddFilthCommand c;
        if (!r.text(j, "kind", c.kind, where) || !r.integer(j, "layers", c.layers, where)) {
            return false;
        }
        const auto cell = j.find("cell");
        if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
            !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer()) {
            return r.fail(where + ".cell must be [x, y, level]");
        }
        c.cell = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
        out.command = std::move(c);
    } else if (type == "Ignite") {
        IgniteCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.number(j, "size", c.size, where) || !r.integer(j, "pawn", pawn, where) || !r.flag(j, "force", c.force, where)) {
            return false;
        }
        const auto cell = j.find("cell");
        if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
            !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer()) {
            return r.fail(where + ".cell must be [x, y, level]");
        }
        c.cell = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "SetHomeArea") {
        SetHomeAreaCommand c;
        if (!replayReadRect(r, j, where, c.area) || !r.flag(j, "add", c.add, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "StartRaid") {
        StartRaidCommand c;
        if (!r.text(j, "faction", c.faction, where) || !r.number(j, "points", c.points, where) ||
            !r.integer(j, "edge", c.edge, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "StartThreat") {
        StartThreatCommand c;
        if (!r.text(j, "kind", c.kind, where) || !r.number(j, "points", c.points, where) ||
            !r.integer(j, "edge", c.edge, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "SoundAlarm") {
        SoundAlarmCommand c;
        if (!r.flag(j, "on", c.on, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "SetDefenseRole") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        SetDefenseRoleCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "role", c.role, where) || !r.flag(j, "hasSpot", c.hasSpot, where) ||
            !replayCell(r, j, "spot", c.spot, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "MarkShelter") {
        MarkShelterCommand c;
        if (!replayCell(r, j, "cell", c.cell, where) || !r.flag(j, "clear", c.clear, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "Melee") {
        MeleeCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t target = entt::to_integral(kNoEntity);
        std::string mode = "Attack";
        if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "target", target, where) || !r.text(j, "mode", mode, where)) {
            return false;
        }
        if (mode == "Attack") {
            c.mode = MeleeMode::Attack;
        } else if (mode == "Block") {
            c.mode = MeleeMode::Block;
        } else if (mode == "Release") {
            c.mode = MeleeMode::Release;
        } else if (mode == "Parry") {
            c.mode = MeleeMode::Parry;
        } else {
            return r.fail(where + ".mode must be Attack, Block, Release or Parry");
        }
        if (!r.flag(j, "heavy", c.heavy, where) || !r.flag(j, "running", c.running, where) || !r.flag(j, "jumping", c.jumping, where) ||
            !r.flag(j, "hold", c.hold, where) || !r.flag(j, "thrust", c.thrust, where) || !r.number(j, "aimX", c.aimX, where) ||
            !r.number(j, "aimY", c.aimY, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        c.target = static_cast<Entity>(target);
        out.command = c;
    } else if (type == "SetWeather") {
        SetWeatherCommand c;
        if (!r.text(j, "weather", c.weather, where) || !r.number(j, "hours", c.hours, where)) {
            return false;
        }
        out.command = c;
    } else if (type == "StartMentalBreak") {
        StartMentalBreakCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "breakDef", c.breakDef, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "StartVisit") {
        StartVisitCommand c;
        if (!r.text(j, "faction", c.faction, where) || !r.text(j, "kind", c.kind, where) || !r.text(j, "traderKind", c.traderKind, where) ||
            !r.integer(j, "edge", c.edge, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "Trade") {
        TradeCommand c;
        uint32_t negotiator = entt::to_integral(kNoEntity);
        if (!r.integer(j, "visit", c.visit, where) || !r.integer(j, "negotiator", negotiator, where) ||
            (j.contains("map") && !r.integer(j, "map", c.map, where))) {
            return false;
        }
        c.negotiator = static_cast<Entity>(negotiator);
        for (const char* key : {"buy", "sell"}) {
            const auto list = j.find(key);
            if (list == j.end() || !list->is_array()) {
                return r.fail(where + "." + key + " must be a list of {thing, count}");
            }
            std::vector<TradeLine>& into = std::string(key) == "buy" ? c.buy : c.sell;
            for (const ReplayJson& item : *list) {
                TradeLine line;
                if (!item.is_object() || !r.text(item, "thing", line.thing, where) || !r.integer(item, "count", line.count, where)) {
                    return false;
                }
                into.push_back(std::move(line));
            }
        }
        out.command = std::move(c);
    } else if (type == "TradePerson") {
        TradePersonCommand c;
        uint32_t negotiator = entt::to_integral(kNoEntity);
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "visit", c.visit, where) || !r.integer(j, "negotiator", negotiator, where) ||
            !r.integer(j, "pawn", pawn, where) || !r.flag(j, "buy", c.buy, where) ||
            (j.contains("map") && !r.integer(j, "map", c.map, where))) {
            return false;
        }
        c.negotiator = static_cast<Entity>(negotiator);
        c.pawn = static_cast<Entity>(pawn);
        out.command = c;
    } else if (type == "AdjustGoodwill") {
        AdjustGoodwillCommand c;
        if (!r.text(j, "faction", c.faction, where) || !r.number(j, "delta", c.delta, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "Gift") {
        GiftCommand c;
        if (!r.integer(j, "visit", c.visit, where) || (j.contains("map") && !r.integer(j, "map", c.map, where))) {
            return false;
        }
        const auto list = j.find("items");
        if (list == j.end() || !list->is_array()) {
            return r.fail(where + ".items must be a list of {thing, count}");
        }
        for (const ReplayJson& item : *list) {
            TradeLine line;
            if (!item.is_object() || !r.text(item, "thing", line.thing, where) || !r.integer(item, "count", line.count, where)) {
                return false;
            }
            c.items.push_back(std::move(line));
        }
        out.command = std::move(c);
    } else if (type == "EndMentalBreak") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        out.command = EndMentalBreakCommand{static_cast<Entity>(pawn)};
    } else if (type == "StartStrategyRaid") {
        StartStrategyRaidCommand c;
        if (!r.text(j, "faction", c.faction, where) || !r.number(j, "points", c.points, where) ||
            !r.integer(j, "edge", c.edge, where) || !r.text(j, "strategy", c.strategy, where) ||
            !r.number(j, "hour", c.hour, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "Ship") {
        uint32_t thing = entt::to_integral(kNoEntity);
        uint32_t pawn = entt::to_integral(kNoEntity);
        ShipCommand c;
        if (!r.text(j, "action", c.action, where) || !r.integer(j, "thing", thing, where) || !r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        c.thing = static_cast<Entity>(thing);
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "Starship") {
        StarshipCommand c;
        uint32_t pawn = entt::to_integral(kNoEntity);
        if (!r.text(j, "action", c.action, where) || !r.integer(j, "tile", c.tile, where) || !r.integer(j, "pawn", pawn, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "Quest") {
        QuestCommand c;
        if (!r.text(j, "action", c.action, where) || !r.integer(j, "quest", c.quest, where) || !r.text(j, "kind", c.kind, where)) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "Caravan") {
        CaravanCommand c;
        if (!r.text(j, "action", c.action, where) || !r.integer(j, "caravan", c.caravan, where) ||
            !r.integer(j, "tile", c.tile, where) || !r.entities(j, "pawns", c.pawns, where) ||
            !r.entities(j, "items", c.items, where) || (j.contains("map") && !r.integer(j, "map", c.map, where))) {
            return false;
        }
        out.command = std::move(c);
    } else if (type == "SkipNight") {
        out.command = SkipNightCommand{};
    } else if (type == "FastTravel") {
        uint32_t pawn = entt::to_integral(kNoEntity);
        FastTravelCommand c;
        if (!r.integer(j, "pawn", pawn, where) || !r.number(j, "x", c.x, where) || !r.number(j, "y", c.y, where)) {
            return false;
        }
        c.pawn = static_cast<Entity>(pawn);
        out.command = std::move(c);
    } else if (type == "CancelSkip") {
        out.command = CancelSkipCommand{};
    } else if (type == "Artillery") {
        ArtilleryCommand c;
        uint32_t building = entt::to_integral(kNoEntity);
        uint32_t pawn = entt::to_integral(kNoEntity);
        uint32_t target = entt::to_integral(kNoEntity);
        if (!r.text(j, "action", c.action, where) || !r.integer(j, "building", building, where) || !r.integer(j, "pawn", pawn, where) ||
            !r.integer(j, "target", target, where) || !r.number(j, "x", c.x, where) || !r.number(j, "y", c.y, where)) {
            return false;
        }
        c.building = static_cast<Entity>(building);
        c.pawn = static_cast<Entity>(pawn);
        c.target = static_cast<Entity>(target);
        out.command = std::move(c);
    } else if (type == "Comms") {
        CommsCommand c;
        uint32_t negotiator = entt::to_integral(kNoEntity);
        if (!r.text(j, "action", c.action, where) || !r.text(j, "faction", c.faction, where) ||
            !r.text(j, "traderKind", c.traderKind, where) || !r.integer(j, "negotiator", negotiator, where)) {
            return false;
        }
        c.negotiator = static_cast<Entity>(negotiator);
        out.command = std::move(c);
    } else {
        // Nested, not one more else-if: MSVC stops at 128 nested blocks (C1061).
        if (type == "LevelEarth") {
            LevelEarthCommand c;
            if (!replayReadRect(r, j, where, c.area) || !r.integer(j, "baseCm", c.baseCm, where)) {
                return false;
            }
            out.command = c;
            return true;
        }
        if (type == "CancelEarthworks") {
            CancelEarthworksCommand c;
            if (!replayReadRect(r, j, where, c.area)) {
                return false;
            }
            out.command = c;
            return true;
        }
        if (type == "Ability") {
            AbilityCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t target = entt::to_integral(kNoEntity);
            int action = 0;
            if (!r.integer(j, "action", action, where) || !r.integer(j, "pawn", pawn, where) || !r.text(j, "key", c.key, where) ||
                !r.integer(j, "target", target, where) || !r.number(j, "x", c.x, where) || !r.number(j, "y", c.y, where) || !r.number(j, "z", c.z, where) ||
                !r.number(j, "aimX", c.aimX, where) || !r.number(j, "aimY", c.aimY, where) || !r.number(j, "aimZ", c.aimZ, where) ||
                !r.flag(j, "open", c.open, where)) {
                return false;
            }
            if (!abilityActionOk(action)) {
                return r.fail(where + " has a bad ability action");
            }
            c.action = static_cast<AbilityAction>(action);
            c.pawn = static_cast<Entity>(pawn);
            c.target = static_cast<Entity>(target);
            out.command = std::move(c);
            return true;
        }
        if (type == "Glider") {
            GliderCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            int action = 0;
            if (!r.integer(j, "action", action, where) || !r.integer(j, "pawn", pawn, where) || !r.number(j, "x", c.x, where) ||
                !r.number(j, "y", c.y, where) || !r.number(j, "value", c.value, where) || !r.text(j, "key", c.key, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(GliderAction::Tune)) {
                return r.fail(where + " has a bad glider action");
            }
            c.action = static_cast<GliderAction>(action);
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "ConcubineRole") {
            ConcubineRoleCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.flag(j, "on", c.on, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "SuggestConcubine") {
            SuggestConcubineCommand c;
            uint32_t asker = entt::to_integral(kNoEntity);
            uint32_t other = entt::to_integral(kNoEntity);
            if (!r.integer(j, "asker", asker, where) || !r.integer(j, "other", other, where) || !r.flag(j, "end", c.end, where)) {
                return false;
            }
            c.asker = static_cast<Entity>(asker);
            c.other = static_cast<Entity>(other);
            out.command = c;
            return true;
        }
        if (type == "SlaveOrder") {
            SlaveCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t slave = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "slave", slave, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            c.slave = static_cast<Entity>(slave);
            out.command = c;
            return true;
        }
        if (type == "JetJump") {
            JetJumpCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.number(j, "x", c.x, where) || !r.number(j, "y", c.y, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "Aircraft") {
            AircraftCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            int action = 0;
            if (!r.integer(j, "action", action, where) || !r.text(j, "def", c.def, where) || !r.integer(j, "id", c.id, where) ||
                !r.integer(j, "pawn", pawn, where) || !r.number(j, "x", c.x, where) || !r.number(j, "y", c.y, where) ||
                !r.number(j, "yaw", c.yaw, where) || !r.integer(j, "faction", c.faction, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(AircraftAction::WorkUse)) {
                return r.fail(where + ".action is not an aircraft action");
            }
            if ((j.contains("tile") && !r.integer(j, "tile", c.tile, where)) || (j.contains("map") && !r.integer(j, "map", c.map, where))) {
                return false;
            }
            c.action = static_cast<AircraftAction>(action);
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "Pilot") {
            PilotCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.number(j, "fx", c.fx, where) || !r.number(j, "fy", c.fy, where) ||
                !r.number(j, "up", c.up, where) || !r.number(j, "aimX", c.aimX, where) || !r.number(j, "aimY", c.aimY, where) ||
                !r.number(j, "aimZ", c.aimZ, where) || !r.flag(j, "hasAim", c.hasAim, where) || !r.flag(j, "fire", c.fire, where) ||
                !r.flag(j, "boost", c.boost, where) || !r.flag(j, "steer", c.steer, where) || !r.number(j, "steerYaw", c.steerYaw, where) ||
                !r.number(j, "steerPitch", c.steerPitch, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "Ride") {
            RideCommand c;
            int action = 0;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t mount = entt::to_integral(kNoEntity);
            if (!r.integer(j, "action", action, where) || !r.integer(j, "pawn", pawn, where) || !r.integer(j, "mount", mount, where) ||
                !r.integer(j, "craft", c.craft, where) || !r.integer(j, "seat", c.seat, where) || !r.flag(j, "on", c.on, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(RideAction::AutoTrips)) {
                return r.fail(where + ".action is not a riding action");
            }
            c.action = static_cast<RideAction>(action);
            c.pawn = static_cast<Entity>(pawn);
            c.mount = static_cast<Entity>(mount);
            out.command = c;
            return true;
        }
        if (type == "Slide") {
            SlideCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "Execute") {
            ExecuteCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t target = entt::to_integral(kNoEntity);
            int mode = 0;
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "target", target, where) || !r.integer(j, "mode", mode, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            c.target = static_cast<Entity>(target);
            c.mode = static_cast<ExecuteMode>(std::clamp(mode, 0, 2));
            out.command = c;
            return true;
        }
        if (type == "BodyLies") {
            BodyLiesCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.number(j, "headX", c.headX, where) || !r.number(j, "headY", c.headY, where) ||
                !r.flag(j, "onBack", c.onBack, where) || !r.number(j, "ahead", c.ahead, where) ||
                !r.number(j, "right", c.right, where) || !r.number(j, "height", c.height, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "CarryPawn") {
            CarryPawnCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t target = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "target", target, where) || !r.flag(j, "putDown", c.putDown, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            c.target = static_cast<Entity>(target);
            out.command = c;
            return true;
        }
        if (type == "Cover") {
            CoverCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.flag(j, "take", c.take, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "SetGait") {
            SetGaitCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            int gait = 1;
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "gait", gait, where)) {
                return false;
            }
            if (gait < 0 || gait >= static_cast<int>(kGaitCount)) {
                return r.fail(where + ": gait must be 0, 1 or 2");
            }
            c.pawn = static_cast<Entity>(pawn);
            c.gait = static_cast<Gait>(gait);
            out.command = c;
            return true;
        }
        if (type == "CoverAim") {
            CoverAimCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.flag(j, "aiming", c.aiming, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "Jump") {
            JumpCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where)) {
                return false;
            }
            if (j.contains("charge") && (!r.number(j, "charge", c.charge, where) || !r.number(j, "dx", c.dx, where) ||
                                         !r.number(j, "dy", c.dy, where) || !r.number(j, "speed", c.speed, where))) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "Map") {
            MapCommand c;
            if (!r.integer(j, "tile", c.tile, where) || !r.text(j, "command", c.command, where)) {
                return false;
            }
            out.command = c;
            return true;
        }
        if (type == "Outing") {
            OutingCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.number(j, "x", c.x, where) || !r.number(j, "y", c.y, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "MoveBuilding") {
            MoveBuildingCommand c;
            uint32_t thing = entt::to_integral(kNoEntity);
            int rot = 0;
            if (!r.integer(j, "thing", thing, where) || !r.integer(j, "rot", rot, where) || !r.flag(j, "cancel", c.cancel, where)) {
                return false;
            }
            const auto cell = j.find("cell");
            if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
                !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer() || rot < 0 || rot > 3) {
                return r.fail(where + ".cell must be [x, y, level] and rot 0 to 3");
            }
            c.thing = static_cast<Entity>(thing);
            c.cell = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
            c.rot = static_cast<Rot4>(rot);
            out.command = c;
            return true;
        }
        if (type == "SetRoofArea") {
            SetRoofAreaCommand c;
            int mark = 1;
            if (!replayReadRect(r, j, where, c.area) || !r.integer(j, "mark", mark, where)) {
                return false;
            }
            if (mark < 0 || mark > 2) {
                return r.fail(where + ".mark must be 0 to 2");
            }
            c.mark = static_cast<uint8_t>(mark);
            out.command = std::move(c);
            return true;
        }
        if (type == "DraftOrder") {
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t target = entt::to_integral(kNoEntity);
            int order = 0;
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "target", target, where) || !r.integer(j, "order", order, where)) {
                return false;
            }
            if (order < 0 || order > static_cast<int>(DraftOrder::Arrest)) {
                return r.fail(where + ".order must be 0 to 3");
            }
            out.command = DraftOrderCommand{static_cast<Entity>(pawn), static_cast<Entity>(target), static_cast<DraftOrder>(order)};
            return true;
        }
        if (type == "Department") {
            DepartmentCommand c;
            int action = 0;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "action", action, where) || !r.integer(j, "id", c.id, where) || !r.integer(j, "pawn", pawn, where) ||
                !r.text(j, "text", c.text, where) || !r.integer(j, "value", c.value, where) || !r.integer(j, "value2", c.value2, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(DepartmentAction::Ratio)) {
                return r.fail(where + ".action must be 0 to " + std::to_string(static_cast<int>(DepartmentAction::Ratio)));
            }
            c.action = static_cast<DepartmentAction>(action);
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "Gathering") {
            GatheringCommand c;
            int action = 0;
            uint32_t thing = entt::to_integral(kNoEntity);
            if (!r.integer(j, "action", action, where) || !r.integer(j, "id", c.id, where) || !r.text(j, "text", c.text, where) ||
                !r.text(j, "other", c.other, where) || !r.integer(j, "thing", thing, where) || !r.flag(j, "on", c.on, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(GatheringAction::Now)) {
                return r.fail(where + " has a bad gathering action");
            }
            c.action = static_cast<GatheringAction>(action);
            c.thing = static_cast<Entity>(thing);
            out.command = std::move(c);
            return true;
        }
        if (type == "Wire") {
            WireCommand c;
            int action = 0;
            if (!r.integer(j, "action", action, where) || !replayCell(r, j, "a", c.a, where) || !replayCell(r, j, "b", c.b, where) ||
                !r.integer(j, "wire", c.wire, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(WireAction::Keep)) {
                return r.fail(where + ".action must be 0 to 2");
            }
            c.action = static_cast<WireAction>(action);
            out.command = c;
            return true;
        }
        if (type == "WaterOrder") {
            WaterOrderCommand c;
            uint32_t pawn = 0;
            if (!r.text(j, "action", c.action, where) || !r.integer(j, "pawn", pawn, where) || !r.integer(j, "boat", c.boat, where) ||
                !r.number(j, "x", c.x, where) || !r.number(j, "y", c.y, where) || !r.integer(j, "value", c.value, where) ||
                !r.text(j, "item", c.item, where)) {
                return false;
            }
            const auto rect = j.find("rect");
            if (rect == j.end() || !rect->is_array() || rect->size() != 4 ||
                !std::all_of(rect->begin(), rect->end(), [](const auto& n) { return n.is_number_integer(); })) {
                return r.fail(where + ".rect must be four whole numbers");
            }
            c.pawn = static_cast<Entity>(pawn);
            c.rect = CellRect{(*rect)[0].template get<int>(), (*rect)[1].template get<int>(), (*rect)[2].template get<int>(), (*rect)[3].template get<int>(), 0};
            out.command = std::move(c);
            return true;
        }
        if (type == "Road") {
            RoadCommand c;
            int action = 0;
            if (!r.integer(j, "action", action, where) || !r.text(j, "kind", c.kind, where) || !r.text(j, "surface", c.surface, where) ||
                !r.text(j, "pavement", c.pavement, where) || !r.integer(j, "segment", c.segment, where) || !r.number(j, "x", c.x, where) ||
                !r.number(j, "y", c.y, where) || !r.flag(j, "on", c.on, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(RoadAction::AutoRepair)) {
                return r.fail(where + ".action must be 0 to 4");
            }
            const auto points = j.find("points");
            if (points == j.end() || !points->is_array()) {
                return r.fail(where + ".points must be a list of numbers");
            }
            for (const ReplayJson& v : *points) {
                if (!v.is_number()) {
                    return r.fail(where + ".points must be a list of numbers");
                }
                c.points.push_back(v.get<float>());
            }
            c.action = static_cast<RoadAction>(action);
            out.command = std::move(c);
            return true;
        }
        if (type == "GodMode") {
            GodModeCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t building = entt::to_integral(kNoEntity);
            int action = 0;
            if (!r.integer(j, "action", action, where) || !r.integer(j, "pawn", pawn, where) || !r.integer(j, "building", building, where) ||
                !r.text(j, "recipe", c.recipe, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(GodModeAction::Arm)) {
                return r.fail(where + ".action must be 0 (on) to 8 (arm)");
            }
            c.action = static_cast<GodModeAction>(action);
            c.pawn = static_cast<Entity>(pawn);
            c.building = static_cast<Entity>(building);
            out.command = std::move(c);
            return true;
        }
        if (type == "MountCall") {
            MountCallCommand c;
            int action = 0;
            uint32_t animal = entt::to_integral(kNoEntity);
            if (!r.integer(j, "action", action, where) || !r.integer(j, "mount", c.mount, where) || !r.integer(j, "tile", c.tile, where) ||
                !r.integer(j, "animal", animal, where) || !r.integer(j, "craft", c.craft, where) || !r.number(j, "viewX", c.viewX, where) ||
                !r.number(j, "viewY", c.viewY, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(MountCallAction::Forget)) {
                return r.fail(where + ".action must be 0 (call), 1 (send away), 2 (pick) or 3 (forget)");
            }
            c.action = static_cast<MountCallAction>(action);
            c.animal = static_cast<Entity>(animal);
            out.command = c;
            return true;
        }
        if (type == "Cyclone") {
            CycloneCommand c;
            int action = 0;
            if (!r.integer(j, "action", action, where) || !r.integer(j, "id", c.id, where) || !r.integer(j, "kind", c.kind, where) ||
                !r.number(j, "x", c.x, where) || !r.number(j, "y", c.y, where) || !r.number(j, "dirX", c.dirX, where) || !r.number(j, "dirY", c.dirY, where) ||
                !r.number(j, "core", c.core, where) || !r.number(j, "peak", c.peak, where) || !r.number(j, "travel", c.travel, where) ||
                !r.number(j, "seconds", c.seconds, where) || !r.flag(j, "crosses", c.crosses, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(CycloneAction::End)) {
                return r.fail(where + ".action must be 0 (make), 1 (change) or 2 (end)");
            }
            c.action = static_cast<CycloneAction>(action);
            out.command = c;
            return true;
        }
        if (type == "Volcano") {
            VolcanoCommand c;
            int action = 0;
            if (!r.integer(j, "action", action, where) ||
                !r.number(j, "power", c.power, where) ||
                !r.number(j, "lava", c.lava, where) ||
                !r.number(j, "bombs", c.bombs, where) ||
                !r.number(j, "ash", c.ash, where) ||
                !r.number(j, "warn", c.warn, where) ||
                !r.number(j, "seconds", c.seconds, where) ||
                !r.number(j, "x", c.x, where) ||
                !r.number(j, "y", c.y, where) ||
                !r.number(j, "dirX", c.dirX, where) ||
                !r.number(j, "dirY", c.dirY, where) ||
                !r.number(j, "length", c.length, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(VolcanoAction::Freeze)) {
                return r.fail(where + ".action must be 0 (erupt) to 4 (freeze)");
            }
            c.action = static_cast<VolcanoAction>(action);
            out.command = c;
            return true;
        }
        if (type == "DevEvent") {
            DevEventCommand c;
            int action = 0;
            if (!r.integer(j, "action", action, where) || !r.text(j, "key", c.key, where) || !r.number(j, "points", c.points, where) ||
                !r.text(j, "faction", c.wish.faction, where) || !r.text(j, "way", c.wish.way, where) || !r.integer(j, "edge", c.wish.edge, where) ||
                !r.flag(j, "here", c.wish.hasCell, where) || !r.integer(j, "x", c.wish.cell.x, where) || !r.integer(j, "y", c.wish.cell.y, where) ||
                !r.flag(j, "start", c.start, where) || !r.integer(j, "record", c.record, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(DevEventAction::ClearEnemies)) {
                return r.fail(where + ".action must be 0 (fire), 1 (clear) or 2 (clear enemies)");
            }
            c.action = static_cast<DevEventAction>(action);
            out.command = std::move(c);
            return true;
        }
        if (type == "ThingMark") {
            ThingMarkCommand c;
            uint32_t thing = entt::to_integral(kNoEntity);
            int mark = 0;
            if (!r.integer(j, "thing", thing, where) || !r.integer(j, "mark", mark, where) || !r.flag(j, "on", c.on, where)) {
                return false;
            }
            if (mark < 0 || mark > static_cast<int>(ThingMark::DestroyNest)) {
                return r.fail(where + ".mark must be 0 (forbid) or 1 (haul)");
            }
            c.thing = static_cast<Entity>(thing);
            c.mark = static_cast<ThingMark>(mark);
            out.command = c;
            return true;
        }
        if (type == "SetRepair") {
            SetRepairCommand c;
            uint32_t thing = entt::to_integral(kNoEntity);
            if (!r.integer(j, "thing", thing, where) || !r.flag(j, "repair", c.repair, where)) {
                return false;
            }
            c.thing = static_cast<Entity>(thing);
            out.command = c;
            return true;
        }
        if (type == "PrioritizeWork") {
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where)) {
                return false;
            }
            const auto cell = j.find("cell");
            if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
                !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer()) {
                return r.fail(where + ".cell must be [x, y, level]");
            }
            PrioritizeWorkCommand c{static_cast<Entity>(pawn), CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()}, {}};
            if (const auto task = j.find("task"); task != j.end() && task->is_string()) {
                c.task = task->get<std::string>();
            }
            out.command = c;
            return true;
        }
        if (type == "Unstuck") {
            UnstuckCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = c;
            return true;
        }
        if (type == "Scanner") {
            ScannerCommand c;
            uint32_t building = entt::to_integral(kNoEntity);
            if (!r.integer(j, "building", building, where) || !r.text(j, "ore", c.ore, where)) {
                return false;
            }
            c.building = static_cast<Entity>(building);
            out.command = std::move(c);
            return true;
        }
        if (type == "Inventory") {
            InventoryCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t item = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "action", c.action, where) ||
                !r.integer(j, "item", item, where) || !r.integer(j, "count", c.count, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            c.item = static_cast<Entity>(item);
            out.command = std::move(c);
            return true;
        }
        if (type == "SetOutfitFightGear") {
            SetOutfitFightGearCommand c;
            if (!r.integer(j, "outfit", c.outfit, where) || !r.flag(j, "armourInBag", c.armourInBag, where) ||
                !r.flag(j, "clothesInBag", c.clothesInBag, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "SetOutfitLook") {
            SetOutfitLookCommand c;
            if (!r.integer(j, "outfit", c.outfit, where) || !r.flag(j, "female", c.female, where)) {
                return false;
            }
            for (size_t slot = 0; slot < c.look.picks.size(); ++slot) {
                int colour = 0;
                if (!r.text(j, kReplayLookKeys[slot][0], c.look.picks[slot].look, where) || !r.integer(j, kReplayLookKeys[slot][1], colour, where)) {
                    return false;
                }
                if (colour < 0 || colour > 255) {
                    return r.fail(where + " has a bad clothing colour");
                }
                c.look.picks[slot].colour = static_cast<uint8_t>(colour);
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "RestoreZone") {
            RestoreZoneCommand c;
            int priority = static_cast<int>(StoragePriority::Normal);
            if (!r.integer(j, "kind", c.kind, where) || !r.text(j, "crop", c.crop, where) || !r.integer(j, "priority", priority, where)) {
                return false;
            }
            if (c.kind < 0 || c.kind > 2 || priority < 0 || priority > static_cast<int>(StoragePriority::Critical)) {
                return r.fail(where + " has a bad zone kind or priority");
            }
            c.priority = static_cast<StoragePriority>(priority);
            const auto cells = j.find("cells");
            if (cells == j.end() || !cells->is_array()) {
                return r.fail(where + ".cells must be a list of [x, y, level]");
            }
            for (const ReplayJson& cell : *cells) {
                if (!cell.is_array() || cell.size() != 3 || !cell[0].is_number_integer() || !cell[1].is_number_integer() || !cell[2].is_number_integer()) {
                    return r.fail(where + ".cells must be a list of [x, y, level]");
                }
                c.cells.push_back(CellPos{cell[0].get<int>(), cell[1].get<int>(), cell[2].get<int>()});
            }
            const auto names = j.find("disallowed");
            if (names != j.end()) {
                if (!names->is_array()) {
                    return r.fail(where + ".disallowed must be a list of def names");
                }
                for (const ReplayJson& name : *names) {
                    if (!name.is_string()) {
                        return r.fail(where + ".disallowed must be a list of def names");
                    }
                    c.disallowed.push_back(name.get<std::string>());
                }
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "GearChoice") {
            GearChoiceCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t action = 0;
            uint32_t slot = 0;
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "action", action, where) || !r.integer(j, "slot", slot, where) ||
                !r.integer(j, "value", c.value, where) || !r.integer(j, "flags", c.flags, where)) {
                return false;
            }
            if (action >= static_cast<uint32_t>(kGearChoiceActionCount) || slot >= static_cast<uint32_t>(kWeaponSlotCount)) {
                return r.fail(where + " has a bad gear choice action or slot");
            }
            c.pawn = static_cast<Entity>(pawn);
            c.action = static_cast<GearChoiceAction>(action);
            c.slot = static_cast<WeaponSlot>(slot);
            out.command = std::move(c);
            return true;
        }
        if (type == "HideGear") {
            HideGearCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.flag(j, "hide", c.hide, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "Sleep") {
            SleepCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t bed = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "bed", bed, where) || !r.flag(j, "wake", c.wake, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            c.bed = static_cast<Entity>(bed);
            out.command = std::move(c);
            return true;
        }
        if (type == "SetLandingZone") {
            SetLandingZoneCommand c;
            if (!replayReadRect(r, j, where, c.area) || !r.flag(j, "add", c.add, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "EditColonist") {
            EditColonistCommand c;
            if (!r.integer(j, "slot", c.slot, where) || !r.text(j, "firstName", c.firstName, where) ||
                !r.text(j, "nickName", c.nickName, where) || !r.text(j, "lastName", c.lastName, where) ||
                !r.integer(j, "female", c.female, where) || !r.flag(j, "setCreator", c.setCreator, where) ||
                !r.text(j, "creator", c.creator, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "SetColonistTraits") {
            SetColonistTraitsCommand c;
            if (!r.integer(j, "slot", c.slot, where) || !r.text(j, "traits", c.traits, where) ||
                !r.flag(j, "randomize", c.randomize, where) || !r.integer(j, "roll", c.roll, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "SetGrime") {
            SetGrimeCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.number(j, "dirtLegs", c.dirtLegs, where) ||
                !r.number(j, "dirtBody", c.dirtBody, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "SetWorkGroup") {
            SetWorkGroupCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "group", c.group, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "Focus") {
            FocusCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t target = entt::to_integral(kNoEntity);
            int mode = 0;
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "target", target, where) || !r.integer(j, "mode", mode, where)) {
                return false;
            }
            if (mode < 0 || mode > static_cast<int>(FocusMode::Right)) {
                return r.fail(where + ": bad focus mode");
            }
            if ((j.contains("viewX") && !r.number(j, "viewX", c.viewX, where)) || (j.contains("viewY") && !r.number(j, "viewY", c.viewY, where)) ||
                (j.contains("anySide") && !r.flag(j, "anySide", c.anySide, where))) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            c.target = static_cast<Entity>(target);
            c.mode = static_cast<FocusMode>(mode);
            out.command = std::move(c);
            return true;
        }
        if (type == "SetFightResponse") {
            SetFightResponseCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            std::string response;
            if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "response", response, where)) {
                return false;
            }
            if (!fightResponseFromName(response, c.response)) {
                return r.fail(where + ": no fight response \"" + response + "\"");
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "SetAlert") {
            SetAlertCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t alert = 0;
            if (!r.integer(j, "pawn", pawn, where) || !r.integer(j, "alert", alert, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            c.alert = static_cast<uint8_t>(std::min<uint32_t>(alert, 255));
            out.command = std::move(c);
            return true;
        }
        if (type == "Patch") {
            PatchCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "SpecialOrder") {
            SpecialOrderCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            uint32_t target = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.text(j, "action", c.action, where) || !r.integer(j, "target", target, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            c.target = static_cast<Entity>(target);
            out.command = std::move(c);
            return true;
        }
        if (type == "Facility") {
            FacilityCommand c;
            uint32_t building = entt::to_integral(kNoEntity);
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "building", building, where) || !r.text(j, "action", c.action, where) ||
                !r.integer(j, "pawn", pawn, where)) {
                return false;
            }
            c.building = static_cast<Entity>(building);
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "TravelToPoint") {
            TravelToPointCommand c;
            if (!r.integer(j, "point", c.point, where)) {
                return false;
            }
            out.command = c;
            return true;
        }
        if (type == "ClaimPlace") {
            ClaimPlaceCommand c;
            if (!r.integer(j, "tile", c.tile, where) || !replayCell(r, j, "cell", c.cell, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "AbilityTuning") {
            AbilityTuningCommand c;
            std::string set;
            std::string why;
            if (!r.text(j, "set", set, where)) {
                return false;
            }
            if (!abilityTuningRead(set, c.set, why)) {
                return r.fail(where + ": " + why);
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "QuestTuning") {
            QuestTuningCommand c;
            std::string set;
            std::string why;
            if (!r.text(j, "set", set, where)) {
                return false;
            }
            if (!questTuningRead(set, c.set, why)) {
                return r.fail(where + ": " + why);
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "Commander") {
            CommanderCommand c;
            int action = 0;
            const auto cell = j.find("cell");
            if (!r.integer(j, "action", action, where) || !r.entities(j, "pawns", c.pawns, where) || !r.text(j, "style", c.style, where) ||
                !r.integer(j, "side", c.side, where)) {
                return false;
            }
            if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() || !(*cell)[1].is_number_integer() ||
                !(*cell)[2].is_number_integer() || action < 0 || action > static_cast<int>(CommanderAction::PlansOff)) {
                return r.fail(where + " has a bad commander action or cell");
            }
            c.action = static_cast<CommanderAction>(action);
            c.cell = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
            out.command = std::move(c);
            return true;
        }
        if (type == "Party") {
            PartyCommand c;
            int action = 0;
            if (!r.integer(j, "action", action, where) || !r.entities(j, "pawns", c.pawns, where) || !r.integer(j, "map", c.map, where) ||
                !r.integer(j, "group", c.group, where) || !r.flag(j, "on", c.on, where)) {
                return false;
            }
            if (action < 0 || action > static_cast<int>(PartyAction::SendHome)) {
                return r.fail(where + " has a bad party action");
            }
            c.action = static_cast<PartyAction>(action);
            out.command = std::move(c);
            return true;
        }
        if (type == "Squad") {
            SquadCommand c;
            int action = 0;
            int goal = 0;
            int formation = 0;
            uint32_t guard = entt::to_integral(kNoEntity);
            if (!r.integer(j, "action", action, where) || !r.entities(j, "pawns", c.pawns, where) || !r.integer(j, "goal", goal, where) ||
                !r.flag(j, "hasFacing", c.hasFacing, where) || !r.number(j, "radius", c.radius, where) ||
                !r.integer(j, "guard", guard, where) || !r.integer(j, "formation", formation, where) ||
                !r.number(j, "spacing", c.spacing, where) || !r.integer(j, "group", c.group, where)) {
                return false;
            }
            for (const auto& [key, cellOut] : {std::pair<const char*, CellPos*>{"cell", &c.cell}, std::pair<const char*, CellPos*>{"facing", &c.facing}}) {
                const auto cell = j.find(key);
                if (cell == j.end() || !cell->is_array() || cell->size() != 3 || !(*cell)[0].is_number_integer() ||
                    !(*cell)[1].is_number_integer() || !(*cell)[2].is_number_integer()) {
                    return r.fail(where + "." + key + " must be [x, y, level]");
                }
                *cellOut = CellPos{(*cell)[0].get<int>(), (*cell)[1].get<int>(), (*cell)[2].get<int>()};
            }
            if (action < 0 || action > static_cast<int>(SquadAction::SetGroup) || goal < 0 || goal > 5 || formation < 0 || formation > 4) {
                return r.fail(where + " has a bad squad action, goal or formation");
            }
            c.action = static_cast<SquadAction>(action);
            c.goal = static_cast<uint8_t>(goal);
            c.formation = static_cast<uint8_t>(formation);
            c.guard = static_cast<Entity>(guard);
            out.command = std::move(c);
            return true;
        }
        if (type == "Ally") {
            AllyCommand c;
            if (!r.integer(j, "map", c.map, where) || !r.text(j, "action", c.action, where) || !r.text(j, "faction", c.faction, where) ||
                !r.text(j, "pay", c.pay, where) || !r.integer(j, "size", c.size, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "Convoy") {
            ConvoyCommand c;
            uint32_t pawn = 0;
            if (!r.integer(j, "map", c.map, where) || !r.text(j, "action", c.action, where) || !r.integer(j, "visit", c.visit, where) ||
                !r.integer(j, "pawn", pawn, where) || !r.integer(j, "carrier", c.carrier, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type == "Traffic") {
            TrafficCommand c;
            if (!r.integer(j, "map", c.map, where) || !r.text(j, "action", c.action, where) || !r.flag(j, "on", c.on, where) ||
                !r.integer(j, "key", c.key, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "Assault") {
            AssaultCommand c;
            if (!r.integer(j, "map", c.map, where) || !r.text(j, "action", c.action, where) ||
                (j.contains("faction") && !r.text(j, "faction", c.faction, where))) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "SetCombatOptions") {
            SetCombatOptionsCommand c;
            int swingMove = 0;
            if (!r.flag(j, "recoveryTurnLock", c.recoveryTurnLock, where) || !r.integer(j, "swingMove", swingMove, where) ||
                !r.flag(j, "parry", c.parry, where) || !r.number(j, "hitStop", c.hitStop, where) || !r.flag(j, "lateJump", c.lateJump, where)) {
                return false;
            }
            if (swingMove < 0 || swingMove > static_cast<int>(SwingMove::Free)) {
                return r.fail(where + ".swingMove must be 0 (off), 1 (slow) or 2 (free)");
            }
            c.swingMove = static_cast<SwingMove>(swingMove);
            out.command = std::move(c);
            return true;
        }
        if (type == "SetWorkSquare") {
            SetWorkSquareCommand c;
            if (!r.integer(j, "half", c.half, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "SetDayLength") {
            SetDayLengthCommand c;
            if (!r.integer(j, "minutes", c.minutes, where)) {
                return false;
            }
            out.command = std::move(c);
            return true;
        }
        if (type == "Shield") {
            ShieldCommand c;
            uint32_t pawn = entt::to_integral(kNoEntity);
            if (!r.integer(j, "pawn", pawn, where) || !r.flag(j, "up", c.up, where) || !r.flag(j, "hasDir", c.hasDir, where) ||
                !r.number(j, "dirX", c.dirX, where) || !r.number(j, "dirY", c.dirY, where)) {
                return false;
            }
            c.pawn = static_cast<Entity>(pawn);
            out.command = std::move(c);
            return true;
        }
        if (type != "Pod") {
            return r.fail(where + ".type: unknown command '" + type + "'");
        }
        PodCommand c;
        if (!r.text(j, "action", c.action, where) || !r.integer(j, "group", c.group, where) || !r.entities(j, "pods", c.pods, where) ||
            !r.entities(j, "pawns", c.pawns, where) || !r.entities(j, "items", c.items, where) ||
            !r.integer(j, "tile", c.tile, where) || !r.text(j, "arrival", c.arrival, where) || !r.integer(j, "x", c.x, where) ||
            !r.integer(j, "y", c.y, where)) {
            return false;
        }
        out.command = std::move(c);
    }
    return true;
}

}  // namespace

Replay recordReplay(const Sim& sim) {
    Replay replay;
    replay.simVersion = kSimVersion;
    replay.defsHash = sim.defs().contentHash();
    replay.settings = sim.settings();
    replay.commands = sim.commandLog();
    replay.checkpoints = sim.checkpoints();
    replay.endStep = sim.time().ran();
    replay.hasEndHash = true;
    replay.endHash = sim.stateHash();
    return replay;
}

std::string writeReplay(const Replay& replay) {
    const SimSettings& s = replay.settings;
    ReplayOrderedJson settings = ReplayOrderedJson::object();
    settings["seed"] = s.seed;
    settings["mapSize"] = s.mapSize;
    settings["pawns"] = s.pawns;
    settings["items"] = s.items;
    settings["flatMap"] = s.flatMap;
    settings["pawnDef"] = s.pawnDef;
    settings["haulItemDef"] = s.haulItemDef;
    settings["checkpointEvery"] = s.checkpointEvery;
    settings["pathBudget"] = s.pathBudget;
    if (!s.scenario.empty()) {
        settings["scenario"] = s.scenario;
    }
    if (s.wildAnimals != 0) {
        settings["wildAnimals"] = s.wildAnimals;
    }
    if (s.dayMinutes != kBaseDayMinutes) {
        settings["dayMinutes"] = s.dayMinutes;
    }
    if (s.world.enabled) {
        ReplayOrderedJson world = ReplayOrderedJson::object();
        world["seed"] = s.world.seed;
        world["width"] = s.world.width;
        world["height"] = s.world.height;
        world["startTile"] = s.world.startTile;
        world["generator"] = s.world.generator;
        if (s.world.joined) {
            world["joined"] = 1;
        }
        settings["world"] = world;
    }

    // One command and one checkpoint per line, so files diff and read well.
    std::string out = "{\n";
    out += "  \"format\": \"" + std::string(kReplayFormat) + "\",\n";
    out += "  \"version\": " + std::to_string(kReplayFormatVersion) + ",\n";
    out += "  \"simVersion\": " + ReplayJson(replay.simVersion).dump() + ",\n";
    out += "  \"defsHash\": \"" + replayHex(replay.defsHash) + "\",\n";
    out += "  \"settings\": " + settings.dump() + ",\n";
    if (replay.endStep >= 0) {
        out += "  \"endStep\": " + std::to_string(replay.endStep) + ",\n";
    }
    if (replay.hasEndHash) {
        out += "  \"endHash\": \"" + replayHex(replay.endHash) + "\",\n";
    }
    out += "  \"commands\": [";
    for (size_t i = 0; i < replay.commands.size(); ++i) {
        out += (i == 0 ? "\n    " : ",\n    ") + replayCommandJson(replay.commands[i]).dump();
    }
    out += replay.commands.empty() ? "],\n" : "\n  ],\n";
    out += "  \"checkpoints\": [";
    for (size_t i = 0; i < replay.checkpoints.size(); ++i) {
        const Checkpoint& c = replay.checkpoints[i];
        out += (i == 0 ? "\n    " : ",\n    ");
        out += "{\"step\": " + std::to_string(c.step) + ", \"hash\": \"" + replayHex(c.hash) + "\"}";
    }
    out += replay.checkpoints.empty() ? "]\n" : "\n  ]\n";
    out += "}\n";
    return out;
}

bool readReplay(const std::string& text, Replay& out, std::string& error) {
    out = Replay();
    ReplayReader r(error);
    const ReplayJson root = ReplayJson::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return r.fail("not a JSON object");
    }
    std::string format;
    int64_t version = 0;
    if (!r.text(root, "format", format, "replay") || format != kReplayFormat) {
        return r.fail("not a replay: \"format\" must be \"" + std::string(kReplayFormat) + "\"");
    }
    if (!r.integer(root, "version", version, "replay") || version != kReplayFormatVersion) {
        return r.fail("replay format version " + std::to_string(version) + " is not supported (this build reads " +
                      std::to_string(kReplayFormatVersion) + ")");
    }
    bool hasDefsHash = false;
    if (!r.text(root, "simVersion", out.simVersion, "replay") ||
        !r.hash(root, "defsHash", out.defsHash, hasDefsHash, "replay") ||
        !r.integer(root, "endStep", out.endStep, "replay") ||
        !r.hash(root, "endHash", out.endHash, out.hasEndHash, "replay")) {
        return false;
    }

    const auto settings = root.find("settings");
    if (settings == root.end() || !settings->is_object()) {
        return r.fail("replay needs a \"settings\" object");
    }
    SimSettings& s = out.settings;
    const std::string where = "settings";
    if (!r.integer(*settings, "seed", s.seed, where) || !r.integer(*settings, "mapSize", s.mapSize, where) ||
        !r.integer(*settings, "pawns", s.pawns, where) || !r.integer(*settings, "items", s.items, where) ||
        !r.flag(*settings, "flatMap", s.flatMap, where) || !r.text(*settings, "pawnDef", s.pawnDef, where) ||
        !r.text(*settings, "haulItemDef", s.haulItemDef, where) ||
        !r.integer(*settings, "checkpointEvery", s.checkpointEvery, where) ||
        !r.integer(*settings, "pathBudget", s.pathBudget, where) || !r.text(*settings, "scenario", s.scenario, where) ||
        !r.integer(*settings, "wildAnimals", s.wildAnimals, where) || !r.integer(*settings, "dayMinutes", s.dayMinutes, where)) {
        return false;
    }
    if (!dayMinutesValid(s.dayMinutes)) {
        return r.fail("settings: dayMinutes must be 48 to 120");
    }
    if (s.mapSize <= 0 || s.mapSize > 4096 || s.pawns < 0 || s.items < 0 || s.checkpointEvery < 0 ||
        s.pathBudget <= 0 || s.wildAnimals < 0) {
        return r.fail(
            "settings: mapSize must be 1 to 4096; pawns, items, checkpointEvery and wildAnimals not negative; pathBudget above 0");
    }
    // "world": {"seed", "width", "height", "startTile"} plays the game on a world (W2); absent, no world.
    if (const auto world = settings->find("world"); world != settings->end()) {
        if (!world->is_object()) {
            return r.fail("settings.world must be an object");
        }
        const std::string at = "settings.world";
        s.world.enabled = true;
        s.world.generator = World::kNoiseGenerator;  // replays from before the planet generator do not say
        if (!r.integer(*world, "seed", s.world.seed, at) || !r.integer(*world, "width", s.world.width, at) ||
            !r.integer(*world, "height", s.world.height, at) || !r.integer(*world, "startTile", s.world.startTile, at) ||
            !r.integer(*world, "generator", s.world.generator, at)) {
            return false;
        }
        int joined = 0;
        if (!r.integer(*world, "joined", joined, at)) {
            return false;
        }
        s.world.joined = joined != 0;
        if (!worldSettingsValid(s.world)) {
            return r.fail("settings.world: width 0 to 1000, height 0 to 500, generator 0 to 4, startTile -1 or a tile of the world");
        }
    }

    if (const auto commands = root.find("commands"); commands != root.end()) {
        if (!commands->is_array()) {
            return r.fail("\"commands\" must be an array");
        }
        for (size_t i = 0; i < commands->size(); ++i) {
            LoggedCommand logged;
            const std::string at = "commands[" + std::to_string(i) + "]";
            if (!replayReadCommand(r, (*commands)[i], at, logged)) {
                return false;
            }
            if (!out.commands.empty() && logged.step < out.commands.back().step) {
                return r.fail(at + ".step is earlier than the command before it");
            }
            out.commands.push_back(std::move(logged));
        }
    }
    if (const auto checkpoints = root.find("checkpoints"); checkpoints != root.end()) {
        if (!checkpoints->is_array()) {
            return r.fail("\"checkpoints\" must be an array");
        }
        for (size_t i = 0; i < checkpoints->size(); ++i) {
            const ReplayJson& j = (*checkpoints)[i];
            const std::string at = "checkpoints[" + std::to_string(i) + "]";
            Checkpoint c;
            bool hasHash = false;
            if (!j.is_object() || !j.contains("step") || !r.integer(j, "step", c.step, at) ||
                !r.hash(j, "hash", c.hash, hasHash, at) || !hasHash) {
                return r.fail(at + " must be {\"step\": N, \"hash\": \"...\"}");
            }
            if (!out.checkpoints.empty() && c.step <= out.checkpoints.back().step) {
                return r.fail(at + ".step must be later than the checkpoint before it");
            }
            out.checkpoints.push_back(c);
        }
    }
    error.clear();
    return true;
}

bool loadReplayFile(const std::string& path, Replay& out, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = path + ": cannot read file";
        return false;
    }
    std::ostringstream text;
    text << in.rdbuf();
    if (!readReplay(text.str(), out, error)) {
        error = path + ": " + error;
        return false;
    }
    return true;
}

bool saveReplayFile(const std::string& path, const Replay& replay, std::string& error) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    const std::string text = writeReplay(replay);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file) {
        error = path + ": cannot write file";
        return false;
    }
    return true;
}

void ReplayFeeder::submitDue(Sim& sim) {
    while (next_ < replay_.commands.size() && replay_.commands[next_].step <= sim.time().ran()) {
        sim.submit(replay_.commands[next_].command);
        ++next_;
    }
}

void playReplay(const Replay& replay, Sim& sim, int64_t endStep) {
    ReplayFeeder feeder(replay);
    while (sim.time().ran() < endStep) {
        feeder.submitDue(sim);
        sim.step();
    }
}

ReplayCheck checkReplay(const Replay& expected, const Sim& sim) {
    ReplayCheck check;
    const std::vector<Checkpoint>& got = sim.checkpoints();
    size_t g = 0;
    for (const Checkpoint& want : expected.checkpoints) {
        while (g < got.size() && got[g].step < want.step) {
            ++g;
        }
        if (g == got.size() || got[g].step != want.step) {
            continue;  // the run didn't record this one (shorter run or other checkpointEvery)
        }
        ++check.compared;
        if (got[g].hash != want.hash) {
            check.firstMismatch = want.step;
            return check;
        }
    }
    if (expected.hasEndHash && expected.endStep == sim.time().ran()) {
        ++check.compared;
        if (sim.stateHash() != expected.endHash) {
            check.firstMismatch = expected.endStep;
        }
    }
    return check;
}

std::string commandToText(const Command& command) {
    return replayCommandJson(LoggedCommand{0, command}).dump();
}

bool commandFromText(const std::string& text, Command& out, std::string& error) {
    const ReplayJson j = ReplayJson::parse(text, nullptr, false);
    if (j.is_discarded()) {
        error = "not JSON";
        return false;
    }
    ReplayReader r(error);
    LoggedCommand logged;
    if (!replayReadCommand(r, j, "command", logged)) {
        return false;
    }
    out = std::move(logged.command);
    return true;
}

}  // namespace colony
