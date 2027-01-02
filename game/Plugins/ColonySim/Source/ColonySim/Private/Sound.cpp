#include "ColonySim/Sound.h"

#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

SoundPlay soundAt(const char* cue, float x, float y, float z) {
    SoundPlay p;
    p.cue = cue;
    p.hasPos = true;
    p.x = x;
    p.y = y;
    p.z = z;
    return p;
}

SoundPlay soundAtCell(const std::string& cue, CellPos cell) {
    SoundPlay p;
    p.cue = cue;
    p.hasPos = true;
    p.x = static_cast<float>(cell.x) + 0.5f;
    p.y = static_cast<float>(cell.y) + 0.5f;
    p.z = static_cast<float>(cell.level) * Map::kLevelHeightM;
    p.cell = cell;
    return p;
}

SoundPlay soundOn(const std::string& cue, Entity entity) {
    SoundPlay p;
    p.cue = cue;
    p.entity = entity;
    return p;
}

const Def* soundDefOfEntity(const DefDatabase& db, const SoundDefOf& defOf, Entity e) {
    if (!defOf || e == kNoEntity) return nullptr;
    const DefId id = defOf(e);
    return id.valid() ? &db.get(id) : nullptr;
}

const Def* soundDef(const DefDatabase& db, DefId id) { return id.valid() ? &db.get(id) : nullptr; }

std::string soundSlotOr(const Def* def, const char* slot, const char* fallback) {
    std::string cue = def != nullptr ? soundSlot(*def, slot) : std::string();
    return cue.empty() ? std::string(fallback) : cue;
}

// What a hit on flesh sounds like: the damage type's `hit`.
std::string soundFleshCue(const DefDatabase& db, const Def* damageType) {
    (void)db;
    return soundSlotOr(damageType, "hit", "Flesh_Bullet");
}

const Def* soundDamageTypeOfProjectile(const DefDatabase& db, DefId projectile) {
    const Def* p = soundDef(db, projectile);
    if (p == nullptr) return nullptr;
    return db.find("DamageTypes", p->text("projectile.damageDef"));
}

// The work sound of a PawnAction that has one; null for the rest.
const char* soundWorkCue(PawnAction action) {
    switch (action) {
        case PawnAction::Mine: return "Work_Mine";
        case PawnAction::Cut: return "Work_Chop";
        case PawnAction::Harvest: return "Work_Harvest";
        case PawnAction::Build: return "Work_Build";
        case PawnAction::Deconstruct: return "Work_Deconstruct";
        case PawnAction::Repair: return "Work_Repair";
        case PawnAction::Rearm: return "Trap_Rearm";
        case PawnAction::Operate:
        case PawnAction::Patch: return "Work_Tend";
        case PawnAction::Drill:
        case PawnAction::Scan: return "Work_Drill";
        case PawnAction::DropCorpse: return "Body_Fall_Soft";
        case PawnAction::LieDown: return "Bed_Creak";
        case PawnAction::Cook: return "Work_Cook";
        case PawnAction::Research: return "Work_Research";
        case PawnAction::Clean: return "Work_Clean";
        case PawnAction::Tend: return "Work_Tend";
        case PawnAction::Butcher: return "Work_Butcher";
        case PawnAction::Refuel: return "Work_Refuel";
        case PawnAction::Handle:
        case PawnAction::Slaughter: return "Work_Handle";
        case PawnAction::Chat:
        case PawnAction::FeedPawn: return "Work_Chat";
        case PawnAction::Extinguish: return "Work_Extinguish";
        case PawnAction::Eat: return "Work_Eat";
        case PawnAction::PickUp: return "Item_PickUp";
        case PawnAction::PutDown: return "Item_PutDown";
        case PawnAction::Dodge:
        case PawnAction::Roll: return "Dodge";
        default: return nullptr;
    }
}

// Cutting a plant by its size (sneed 2026-12-03): grass and brambles snip, bushes and crops rustle, bamboo and the
// like hack. By RimWorld's harvestWork: under 100 small, over 600 large.
const char* soundPlantCutCue(const Def& plant) {
    const double work = plant.number("plant.harvestWork", 288.0);
    return work < 100.0 ? "Work_PlantCut_Small" : work > 600.0 ? "Work_PlantCut_Large" : "Work_PlantCut_Medium";
}

// The building sound for a frame's building (or plan): its build menu category and material.
std::string soundBuildCue(const DefDatabase& db, const Def* building, DefId stuff) {
    const Def* made = building != nullptr ? db.find("Things", building->text("frameOf")) : nullptr;
    const Def* b = made != nullptr ? made : building;
    if (b != nullptr) {
        const std::string category = b->text("designationCategory");
        if (category == "Power" || b->has("comps.power") || b->number("power.consumption", 0.0) != 0.0) return "Work_Build_Electric";
        if (category == "Furniture" || category == "Joy") return "Work_Build_Furniture";
    }
    std::string material = soundMaterialOf(db, stuff);
    if (material.empty() && b != nullptr) material = soundMaterialOf(db, b->id());
    if (material.empty() && b == nullptr) return "Work_Build";
    if (material == "Steel") return "Work_Build_Steel";
    if (material == "Stone") return "Work_Build_Stone";
    return "Work_Build_Wood";
}

void soundPawnAction(const DefDatabase& db, const Event& e, const SoundDefOf& defOf, std::vector<SoundPlay>& out) {
    if (e.action == PawnAction::Reload || e.action == PawnAction::Switch) {
        const char* slot = e.action == PawnAction::Reload ? "reload" : "switch";
        const char* fallback = e.action == PawnAction::Reload ? "Gun_Reload" : "Gun_Switch";
        out.push_back(soundOn(soundSlotOr(soundDefOfEntity(db, defOf, e.target), slot, fallback), e.thing));
        return;
    }
    if (e.action == PawnAction::Alert) {
        // Stealth (docs/design/stealth.md): a sting when a fighter grows suspicious and a sharper one when it is
        // alerted by what it saw, heard or was called to. Calming down, an order and a whole site raised are silent.
        const std::string& why = e.message;
        if (why == "calm" || why == "lost them" || why == "ordered" || why == "site raised") return;
        if (e.amount >= 1.5f) out.push_back(soundOn("Alert_Spotted", e.thing));
        else if (e.amount >= 0.5f) out.push_back(soundOn("Alert_Suspicious", e.thing));
        return;
    }
    if (e.action == PawnAction::Patch && e.message != "patching") return;  // the bandage sounds once, as it starts
    if (e.action == PawnAction::LieDown && e.target == kNoEntity) return;  // the ground does not creak
    const char* cue = soundWorkCue(e.action);
    if (cue == nullptr) return;
    std::string name = cue;
    // Plant work by the plant (`struckDef`): a tree is chopped with an axe, the rest cut; its `visual.sound.cut` says
    // otherwise. Sowing (`message` "sow") digs the soil.
    if (e.action == PawnAction::Cut) {
        const Def* plant = soundDef(db, e.struckDef);
        const char* fallback = plant != nullptr && !plant->flag("plant.isTree") ? soundPlantCutCue(*plant) : "Work_Chop";
        name = soundSlotOr(plant, "cut", fallback);
    } else if (e.action == PawnAction::Harvest && e.message == "sow") {
        name = "Work_Sow";
    } else if (e.action == PawnAction::Build) {
        // Building by what goes up (sneed 2026-12-03): earthworks dig, wiring buzzes, steel clanks and welds, furniture
        // is sawn and sanded, the rest hammered by its material.
        name = e.message == "earth" ? std::string("Work_Earthworks") : soundBuildCue(db, soundDefOfEntity(db, defOf, e.target), e.stuff);
        // A kit piece names its own building sound (the star port: concrete poured, steel bolted, glass set).
        if (const Def* site = soundDefOfEntity(db, defOf, e.target); site != nullptr && e.message != "earth") {
            const Def* made = db.find("Things", site->text("frameOf"));
            const std::string own = soundSlot(made != nullptr ? *made : *site, "build");
            if (!own.empty() && db.find("SoundCues", own) != nullptr) name = own;
        }
    }
    if (e.action == PawnAction::Eat) name = soundSlotOr(soundDefOfEntity(db, defOf, e.target), "eat", cue);  // a beer is drunk
    if (db.find("SoundCues", name) == nullptr) name = cue;
    // A bench names its own work sound ("work"): a smithy rings, a stove sizzles.
    if (e.action == PawnAction::Cook || e.action == PawnAction::Research || e.action == PawnAction::Butcher) {
        name = soundSlotOr(soundDefOfEntity(db, defOf, e.target), "work", cue);
    }
    if (e.action == PawnAction::Mine || e.action == PawnAction::Cut || e.action == PawnAction::Harvest ||
        e.action == PawnAction::Extinguish || e.action == PawnAction::DropCorpse) {
        // At the cell worked, naming the worker too: Unreal repeats a cue with a `repeat` while that pawn keeps at it.
        SoundPlay p = soundAtCell(name, e.cell);
        p.entity = e.thing;
        out.push_back(p);
    } else {
        out.push_back(soundOn(name, e.thing));
    }
}

}  // namespace

bool soundHardGround(const std::string& step) {
    if (step.rfind("FT_Step_", 0) == 0) return step != "FT_Step_Straw";
    return step == "Step_Stone" || step == "Step_Tile" || step == "Step_Concrete" || step == "Step_Asphalt" || step == "Step_Wood" ||
           step == "SP_Step_Pad";
}

bool soundOlderTake(const std::string& cue, uint64_t source, double share) {
    uint64_t h = 1469598103934665603ull;
    for (const char c : cue.substr(0, cue.find('_'))) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    h ^= source * 0x9E3779B97F4A7C15ull;
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
    h ^= h >> 31;
    return static_cast<double>(h >> 11) / 9007199254740992.0 < share;
}

std::string soundFeetCue(const DefDatabase& db, const Def& walker, const std::string& step) {
    const std::string feet = soundSlot(walker, "feet");
    if (feet.empty()) return step;
    if (feet == "None") return {};
    if (step == "Step_Water" || step == "Step_Mud" || step == "Step_Snow") return step;
    const std::string cue = "Step_" + feet;
    if (db.find("SoundCues", cue) != nullptr) return cue;
    const std::string byGround = cue + (soundHardGround(step) ? "_Hard" : "_Soft");
    return db.find("SoundCues", byGround) != nullptr ? byGround : step;
}

std::string soundMaterialOf(const DefDatabase& db, DefId def) {
    const Def* d = soundDef(db, def);
    if (d == nullptr) return {};
    const std::string said = d->text("visual.sound.material");
    if (!said.empty()) return said;
    for (size_t i = 0; i < d->count("stuffProps.categories"); ++i) {
        const std::string c = d->textAt("stuffProps.categories", i);
        if (c == "Metallic" || c == "Composite") return "Steel";
        if (c == "Woody") return "Wood";
        if (c == "Stony") return "Stone";
        if (c == "Fabric" || c == "Leathery") return "Flesh";  // cloth and leather give like a body
    }
    const std::string surface = d->text("visual.surface");
    if (surface == "wood") return "Wood";
    if (surface == "steel" || surface == "plasteel" || surface == "uranium") return "Steel";
    if (!surface.empty()) return "Stone";
    return {};
}

namespace {
std::string soundFirstCue(const DefDatabase& db, std::initializer_list<std::string> cues);
std::string soundSteelWallCue(const DefDatabase& db, DefId wall, DefId stuff, const char* what);
double soundEventRoll(const Event& e, uint64_t salt);
}  // namespace

std::string soundMeleeCue(const DefDatabase& db, const Event& e) {
    const std::string& m = e.message;
    // A blow into a wall or rock comes as "missed" (no pawn was struck) with `hit` Building or Rock.
    if (m == "missed" && e.hit != ProjectileHitKind::Building && e.hit != ProjectileHitKind::Rock &&
        e.hit != ProjectileHitKind::Plant && e.hit != ProjectileHitKind::Ground)
        return {};
    if (m == "dodged") return "Dodge";
    // The weapon's material (its stuff, else its def), wood or steel: a stone club rings hard like steel, a cloth one is wood.
    std::string weapon = soundMaterialOf(db, e.stuff);
    if (weapon.empty()) weapon = soundMaterialOf(db, e.def);
    if (weapon == "Stone") weapon = "Steel";
    if (weapon == "Flesh") weapon = "Wood";
    const bool flesh = m == "hit" && e.hit == ProjectileHitKind::Pawn;
    const Def* weaponDef = soundDef(db, e.def);
    const std::string slot = weaponDef != nullptr ? soundSlot(*weaponDef, "hit") : std::string();
    if (flesh) {
        // A light blade (sneed 2026-11-28: one-handed swords, knives, dual blades, scythe arms) has its own set for
        // flesh and plain clothes (its `flesh` cue, one of the folder's files at random).
        if (weaponDef != nullptr) {
            if (std::string own = soundSlot(*weaponDef, "flesh"); !own.empty() && db.find("SoundCues", own) != nullptr) return own;
        }
        // A blade sounds like itself in flesh (its `hit`: Flesh_Cut, Flesh_Stab); a blunt blow by what it is made of.
        if (!slot.empty() && slot != "Flesh_Blunt") return slot;
        // sneed 2026-12-07: a club, mace or hammer in flesh makes a really meaty noise (Hit_Blunt_Flesh, six made varieties).
        if (slot == "Flesh_Blunt" && db.find("SoundCues", "Hit_Blunt_Flesh") != nullptr) return "Hit_Blunt_Flesh";
        if (!weapon.empty() && !slot.empty()) return "Hit_" + weapon + "_Flesh";
        if (!slot.empty()) return slot;
        return weaponDef != nullptr && weaponDef->text("race.intelligence") == "Humanlike" ? "Punch" : "Flesh_Bite";
    }
    // A blow taken on a raised shield (sneed 2026-11-28: "get rid of the ringing noise in the duel"): a short dull knock on
    // the boards or the plate, not the long ring of two blades meeting.
    if (m == "blocked") {
        const Def* struck = soundDef(db, e.struckDef);
        if (struck != nullptr && struck->has("gear.shield")) {
            if (std::string knock = soundFirstCue(db, {"Block_Shield"}); !knock.empty()) return knock;
        }
    }
    // A steel wall rings under a club, screeches under an edge (Codex Astra 6.3's sounds).
    if (e.hit == ProjectileHitKind::Building) {
        const bool edge = slot == "Flesh_Cut" || slot == "Flesh_Stab";
        if (std::string steel = soundSteelWallCue(db, e.struckDef, e.struckStuff, edge ? "Blade" : "Blunt"); !steel.empty()) return steel;
    }
    // Struck something else: the parrying weapon, a shield, armour, a wall, or rock.
    std::string surface = soundMaterialOf(db, e.struckStuff);
    if (surface.empty()) surface = soundMaterialOf(db, e.struckDef);
    if (surface.empty()) {
        if (e.hit == ProjectileHitKind::Rock) surface = "Stone";
        else if (e.hit == ProjectileHitKind::Plant) surface = "Wood";  // a tree trunk
        else if (e.hit == ProjectileHitKind::Ground) surface = "Dirt";  // the earth under a body
        else if (e.hit == ProjectileHitKind::Building) surface = "Stone";
        else if (m == "deflected" || e.hit == ProjectileHitKind::Armor) surface = "Steel";  // plate turns a blow
        else if (m == "blocked") surface = "Steel";
    }
    if (weapon.empty() || slot.empty()) {
        // Fists, teeth and claws.
        return surface == "Steel" || surface == "Stone" ? "Melee_Clang" : "Punch";
    }
    if (surface.empty()) return {};
    // A weapon that sounds the same on everything (the plasma sword's `hitAll`).
    if (const std::string all = soundSlot(*weaponDef, "hitAll"); !all.empty()) return all;
    // sneed 2026-11-23: an edge sounds sharp on every surface, a club or hammer blunt, whatever it is made of
    // (Hit_Sharp_<surface>, Hit_Blunt_<surface>); the older weapon-material pairs are the fallback.
    const bool sharp = slot == "Flesh_Cut" || slot == "Flesh_Stab";
    return soundFirstCue(db, {std::string(sharp ? "Hit_Sharp_" : "Hit_Blunt_") + surface, "Hit_" + weapon + "_" + surface});
}

std::string soundSurfaceOfStep(const std::string& step) {
    if (step == "Step_Sand") return "Sand";
    if (step == "Step_Water") return "Water";
    if (step == "Step_Stone" || step == "Step_Tile") return "Stone";
    if (step == "Step_Wood") return "Wood";
    if (step == "Step_Metal") return "Steel";
    return "Dirt";  // grass, soil, carpet, leaves, mud, snow
}

namespace {

// The first of the cues the defs have; empty if none.
std::string soundFirstCue(const DefDatabase& db, std::initializer_list<std::string> cues) {
    for (const std::string& c : cues) {
        if (!c.empty() && db.find("SoundCues", c) != nullptr) return c;
    }
    return {};
}

// A steel wall (a linked wall def made of steel, sneed 2026-12-14: Codex Astra 6.3's steel wall sounds): its cue for
// `what` (SteelWall_Bullet, _Ricochet, _Pierce, _Blunt, _Blade, _Collapse), empty for any other building or if the cue isn't in the defs.
std::string soundSteelWallCue(const DefDatabase& db, DefId wall, DefId stuff, const char* what) {
    const Def* d = soundDef(db, wall);
    if (d == nullptr || !d->has("visual.link")) return {};
    std::string m = soundMaterialOf(db, stuff);
    if (m.empty()) m = soundMaterialOf(db, wall);
    if (m != "Steel") return {};
    return soundFirstCue(db, {std::string("SteelWall_") + what});
}

}  // namespace

// What a worn piece is made of, for its hit sound: its own words, else armour with no stuff (a flak vest, a marine
// helmet: steel and plasteel plates) is steel, other clothes cloth.
namespace {
std::string soundGearMaterial(const DefDatabase& db, DefId def) {
    const Def* d = soundDef(db, def);
    if (d == nullptr) return {};
    std::string m = soundMaterialOf(db, def);
    if (!m.empty()) return m;
    if (d->text("gear.kind") == "Armour") return "Steel";
    const std::string costs = d->has("costs.Plasteel") || d->has("costs.Steel") ? "Steel" : "";
    if (!costs.empty() && d->count("stuffCategories") == 0) return costs;
    return "Flesh";
}
}  // namespace

std::string soundImpactCue(const DefDatabase& db, const Event& e, const SoundStepAt& stepAt) {
    const Def* projectile = soundDef(db, e.def);
    std::string set = projectile != nullptr ? soundSlot(*projectile, "impactSet") : std::string();
    if (set.empty()) set = "Impact";
    std::string surface;
    std::string old;  // the general cue from before surfaces, the last fallback
    switch (e.hit) {
        case ProjectileHitKind::Pawn: {
            // Worn gear met first (sneed 2026-12-07: "when I shoot someone wearing a helmet it shouldn't make a flesh
            // noise"): a metal or composite piece rings like steel, wood like wood; cloth and leather still give like a body.
            std::string worn = soundMaterialOf(db, e.struckStuff);
            if (worn.empty()) worn = soundGearMaterial(db, e.struckDef);
            if (worn == "Steel" || worn == "Stone" || worn == "Wood") {
                surface = worn == "Wood" ? "Wood" : "Steel";
                old = "Impact_Armor";
                break;
            }
            const std::string flesh = soundFleshCue(db, soundDamageTypeOfProjectile(db, e.def));
            return set == "Impact" ? flesh : soundFirstCue(db, {set + "_Flesh", flesh});
        }
        case ProjectileHitKind::Armor: {
            std::string worn = soundMaterialOf(db, e.struckStuff);
            if (worn.empty()) worn = soundGearMaterial(db, e.struckDef);
            surface = worn == "Wood" ? "Wood" : worn == "Flesh" ? "Dirt" : "Steel";  // a vest of cloth thuds
            old = "Impact_Armor";
            break;
        }
        case ProjectileHitKind::Rock: surface = "Stone"; old = "Impact_Rock"; break;
        case ProjectileHitKind::Building: {
            // A building with its own struck sound (`visual.sound.hit`: the street props' poles, sign plates, cast iron).
            if (const Def* struck = soundDef(db, e.struckDef); struck != nullptr && set == "Impact") {
                const std::string own = soundSlot(*struck, "hit");
                if (!own.empty() && db.find("SoundCues", own) != nullptr) return own;
            }
            // A steel wall (Codex Astra 6.3's sounds): an arrow or pila glances, a bullet clangs, now and then whines off,
            // a heavy round punches through the 2 cm sheet.
            const char* steelHit = set == "Impact" ? (e.amount >= 25.0f ? "Pierce" : soundEventRoll(e, 0x57574c4cull) < 0.2 ? "Ricochet" : "Bullet") : "Blade";
            if (std::string steel = soundSteelWallCue(db, e.struckDef, e.struckStuff, steelHit); !steel.empty()) return steel;
            std::string m = soundMaterialOf(db, e.struckStuff);
            if (m.empty()) m = soundMaterialOf(db, e.struckDef);
            surface = m == "Wood" ? "Wood" : m == "Steel" ? "Steel" : m == "Flesh" ? "Dirt" : "Stone";  // sandbags thud like earth
            old = "Impact_Building";
            break;
        }
        case ProjectileHitKind::Plant: surface = "Wood"; old = "Impact_Building"; break;  // a tree trunk
        case ProjectileHitKind::Ground:
            surface = soundSurfaceOfStep(stepAt ? stepAt(e.cell) : std::string("Step_Dirt"));
            old = "Impact_Ground";
            break;
        default: return {};
    }
    // An arrow has fewer recordings: steel rings like stone, sand and water like... sand and water, else the ground.
    if (set == "Arrow") {
        const std::string arrow = surface == "Steel" ? "Stone" : surface == "Sand" ? "Dirt" : surface;
        return soundFirstCue(db, {set + "_" + surface, set + "_" + arrow, "Impact_" + surface, old});
    }
    // A pila (sneed 2026-12-07: "a steel tip pila hitting a clanker") has its own steel and flesh strikes; elsewhere it lands
    // like a heavy arrow.
    if (set == "Pila") {
        const std::string arrow = surface == "Steel" ? "Stone" : surface == "Sand" ? "Dirt" : surface;
        return soundFirstCue(db, {set + "_" + surface, "Arrow_" + surface, "Arrow_" + arrow, "Impact_" + surface, old});
    }
    return soundFirstCue(db, {set + "_" + surface, "Impact_" + surface, old});
}

namespace {

// A hash of the event's place and amount, 0 to 1, for sound choices that must not touch the game's random numbers.
double soundEventRoll(const Event& e, uint64_t salt);

void soundMeleeHit(const DefDatabase& db, const Event& e, std::vector<SoundPlay>& out) {
    std::string cue = soundMeleeCue(db, e);
    if (cue.empty()) return;
    if (db.find("SoundCues", cue) == nullptr) {
        // A pairing with no cue of its own falls back to the old general sounds.
        const std::string& m = e.message;
        cue = m == "blocked" ? "Melee_Block" : (m == "deflected" || e.hit == ProjectileHitKind::Armor) ? "Melee_Clang"
              : e.hit == ProjectileHitKind::Building || e.hit == ProjectileHitKind::Plant ? "Impact_Building" : "Flesh_Blunt";
    }
    out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
}

// A weapon's own sound on top of every blow that lands on something (its `hitExtra` slot: the zeushammer's electric
// burst, sneed 2026-11-23), `hitExtraMech` instead on a mechanoid (a far bigger discharge).
void soundMeleeExtra(const DefDatabase& db, const SoundDefOf& defOf, const Event& e, std::vector<SoundPlay>& out) {
    const bool landed = e.message == "hit" || e.message == "blocked" || e.message == "deflected" ||
                        (e.message == "missed" && e.hit != ProjectileHitKind::None);
    const Def* weapon = landed ? soundDef(db, e.def) : nullptr;
    if (weapon == nullptr) return;
    std::string cue;
    if (e.hit == ProjectileHitKind::Pawn || e.hit == ProjectileHitKind::Armor) {
        const Def* target = soundDefOfEntity(db, defOf, e.target);
        if (target != nullptr && target->text("race.intelligence") == "Mechanoid") cue = soundSlot(*weapon, "hitExtraMech");
    }
    if (e.count == 3) cue = soundSlot(*weapon, "execute");  // an execution's blow: the weapon's own finishing crash
    if (cue.empty()) cue = soundSlot(*weapon, "hitExtra");
    if (!cue.empty() && db.find("SoundCues", cue) != nullptr) out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
}

// Whether the pawn struck is a machine (a mechanoid): its hits sound like steel, not flesh.
bool soundMachineStruck(const DefDatabase& db, const SoundDefOf& defOf, Entity target) {
    const Def* d = soundDefOfEntity(db, defOf, target);
    return d != nullptr && d->text("race.intelligence") == "Mechanoid";
}

// The voice slot of a pawn's gender ("femaleHit"), or null when it has no voice.
const char* soundVoiceSlot(SoundGender gender, SoundVoice voice) {
    if (gender == SoundGender::Female) return voice == SoundVoice::Hit ? "femaleHit" : "femaleScream";
    if (gender == SoundGender::Male) return voice == SoundVoice::Hit ? "maleHit" : "maleScream";
    return nullptr;
}

uint64_t soundFloatBits(float f) {
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    return bits;
}

double soundEventRoll(const Event& e, uint64_t salt) {
    const uint64_t roll = splitMix64(salt ^ static_cast<uint64_t>(e.target) ^ (soundFloatBits(e.amount) << 32) ^
                                     splitMix64(soundFloatBits(e.x) ^ (soundFloatBits(e.y) << 32)));
    return static_cast<double>(roll >> 11) * 0x1.0p-53;
}

// The Voices def that speaks for a lineage, or the one of its variants this person has; null when there are none (the test defs).
const Def* soundVoiceDef(const DefDatabase& db, const std::string& lineage, uint64_t id = 0) {
    const Def* voice = nullptr;
    if (const Def* race = lineage.empty() ? nullptr : db.find("Lineages", lineage); race != nullptr) {
        const std::string named = race->text("voice");
        voice = db.find("Voices", named.empty() ? lineage : named);
    }
    if (voice == nullptr) return db.find("Voices", "Baseline");
    uint64_t others = 0;
    while (!voice->text(("variants." + std::to_string(others)).c_str()).empty()) ++others;
    if (others == 0 || id == 0) return voice;
    const uint64_t pick = splitMix64(id ^ 0x5641524945ull) % (others + 1);
    const Def* variant = pick == 0 ? voice : db.find("Voices", voice->text(("variants." + std::to_string(pick - 1)).c_str()));
    return variant != nullptr ? variant : voice;
}

// Whether a pawn is a person who cries out in the voice of its race (docs/design/voices.md), or, a child, not at all: then
// none of the general cries (Pawn_Hurt, Pawn_Death) nor its body def's own voice slots are for it.
bool soundRaceVoice(const DefDatabase& db, const SoundGenderOf& genderOf, const SoundPersonOf& personOf, Entity pawn) {
    if (!genderOf || !personOf || pawn == kNoEntity || genderOf(pawn) == SoundGender::Unknown) return false;
    const SoundPerson person = personOf(pawn);
    return person.child || !soundRaceCue(db, person.lineage, genderOf(pawn), "Hurt", person.id).empty();
}

// The pawn's voice cue for this kind of cry; empty if it has none.
std::string soundVoiceCue(const DefDatabase& db, const SoundDefOf& defOf, const SoundGenderOf& genderOf, Entity pawn,
                          SoundVoice voice) {
    if (!genderOf || pawn == kNoEntity) return {};
    const char* slot = soundVoiceSlot(genderOf(pawn), voice);
    const Def* def = soundDefOfEntity(db, defOf, pawn);
    if (slot == nullptr || def == nullptr) return {};
    return soundSlot(*def, slot);
}

SoundPlay soundVoiceOn(const std::string& cue, Entity pawn, SoundVoice voice, float x, float y, float z, bool hasPos) {
    SoundPlay p = soundOn(cue, pawn);
    p.voice = voice;
    p.hasPos = hasPos;
    p.x = x;
    p.y = y;
    p.z = z;
    return p;
}

// A grunt from the one struck by a hard hit (melee or shot), some of the time.
void soundHitVoice(const DefDatabase& db, const Event& e, const SoundDefOf& defOf, const SoundGenderOf& genderOf,
                   const SoundPersonOf& personOf, std::vector<SoundPlay>& out) {
    // A melee blow that landed ("hit"), or a bullet, arrow or shard that struck the pawn (ProjectileHit on a Pawn).
    // People with the voice of their race cry out at the wound itself, whatever made it (soundWoundVoice).
    if (e.hit != ProjectileHitKind::Pawn || soundRaceVoice(db, genderOf, personOf, e.target)) return;
    if (e.type == EventType::MeleeHit && e.message != "hit") return;
    const std::string cue = soundVoiceCue(db, defOf, genderOf, e.target, SoundVoice::Hit);
    const Def* cueDef = cue.empty() ? nullptr : db.find("SoundCues", cue);
    if (cueDef == nullptr || e.amount <= static_cast<float>(cueDef->number("minDamage", 3.0))) return;
    const uint64_t roll = splitMix64(static_cast<uint64_t>(e.target) ^ (soundFloatBits(e.amount) << 32) ^
                                     splitMix64(soundFloatBits(e.x) ^ (soundFloatBits(e.y) << 32)));
    const double chance = cueDef->number("chance", 0.5);
    if (static_cast<double>(roll >> 11) * 0x1.0p-53 >= chance) return;
    out.push_back(soundVoiceOn(cue, e.target, SoundVoice::Hit, e.x, e.y, e.z, true));
}

// A wound (PawnInjured, PawnPartLost): a bad one is cried out at, a light one grunted at, in the voice of the race.
void soundWoundVoice(const DefDatabase& db, const Event& e, const SoundGenderOf& genderOf, const SoundPersonOf& personOf,
                     std::vector<SoundPlay>& out) {
    const SoundPerson person = personOf(e.thing);
    const Def* voice = soundVoiceDef(db, person.lineage, person.id);
    if (person.child || voice == nullptr) return;
    const bool bad = e.type == EventType::PawnPartLost || e.amount >= static_cast<float>(voice->number("badHit", 14.0));
    const std::string cue = soundRaceCue(db, person.lineage, genderOf(e.thing), bad ? "Pain" : "Hurt", person.id);
    const Def* cueDef = cue.empty() ? nullptr : db.find("SoundCues", cue);
    if (cueDef == nullptr || (!bad && e.amount <= static_cast<float>(cueDef->number("minDamage", 3.0)))) return;
    const uint64_t roll = splitMix64(static_cast<uint64_t>(e.thing) ^ (soundFloatBits(e.amount) << 32) ^
                                     splitMix64(static_cast<uint64_t>(e.part + 1) ^ (static_cast<uint64_t>(static_cast<uint32_t>(e.cell.x)) << 20) ^
                                                (static_cast<uint64_t>(static_cast<uint32_t>(e.cell.y)) << 40)));
    if (static_cast<double>(roll >> 11) * 0x1.0p-53 >= cueDef->number("chance", 0.5)) return;
    out.push_back(soundVoiceOn(cue, e.thing, SoundVoice::Hit, 0.0f, 0.0f, 0.0f, false));
}

// A grunt, a shout or a gasp: who, which kind, and how often (Unreal rolls: an event says too little to hash).
void soundMoodVoice(const DefDatabase& db, const SoundGenderOf& genderOf, const SoundPersonOf& personOf, Entity pawn,
                    SoundVoice voice, const char* kind, bool always, std::vector<SoundPlay>& out) {
    if (!genderOf || !personOf || pawn == kNoEntity) return;
    const SoundPerson person = personOf(pawn);
    if (person.child) return;
    const std::string cue = soundRaceCue(db, person.lineage, genderOf(pawn), kind, person.id);
    if (cue.empty()) return;
    SoundPlay p = soundOn(cue, pawn);
    p.voice = voice;
    p.chance = always ? 1.0f : static_cast<float>(db.find("SoundCues", cue)->number("chance", 1.0));
    out.push_back(p);
}

// What a pawn's action says about its temper: spotting an enemy or being cornered is met with a shout, a run for cover or a
// dive from a grenade with a gasp.
void soundActionVoice(const DefDatabase& db, const Event& e, const SoundGenderOf& genderOf, const SoundPersonOf& personOf,
                      std::vector<SoundPlay>& out) {
    const std::string& why = e.message;
    const bool alerted = e.action == PawnAction::Alert && e.amount >= 1.5f && why != "calm" && why != "lost them" &&
                         why != "ordered" && why != "site raised";
    if (alerted || e.action == PawnAction::Cornered || (e.action == PawnAction::TakeCover && why == "fights back")) {
        soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Anger, "Anger", e.action == PawnAction::Cornered, out);
    } else if (e.action == PawnAction::Dive || (e.action == PawnAction::TakeCover && why == "runs")) {
        soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Fear, "Fear", false, out);
    }
}

// Someone put to death where they lie (Executions.h): each moment of the move has its sounds (ExecutionRules `sounds`), the
// weapon adds its own, and the victim begs, defies, cries out or goes with a last breath, in the voice of its race.
void soundExecution(const DefDatabase& db, const Event& e, const SoundGenderOf& genderOf, const SoundPersonOf& personOf, bool canSpeak,
                    std::vector<SoundPlay>& out) {
    const Def* rules = db.find("Rules", "ExecutionRules");
    if (rules == nullptr) return;
    const float z = static_cast<float>(e.cell.level) * Map::kLevelHeightM;
    const std::string list = "sounds." + e.message;
    for (size_t i = 0; i < rules->count(list.c_str()); ++i) {
        const std::string cue = rules->textAt(list.c_str(), i);
        if (db.find("SoundCues", cue) != nullptr) out.push_back(soundAt(cue.c_str(), e.x, e.y, z));
    }
    const auto among = [&](const char* name) {
        for (size_t i = 0; i < rules->count(name); ++i) {
            if (rules->textAt(name, i) == e.message) return true;
        }
        return false;
    };
    const Def* weapon = soundDef(db, e.def);
    if (weapon != nullptr && e.message == "swing") {
        const std::string cue = soundSlot(*weapon, "swing");
        if (!cue.empty() && db.find("SoundCues", cue) != nullptr) out.push_back(soundAt(cue.c_str(), e.x, e.y, z));
    }
    const bool blow = among("blows");
    if (weapon != nullptr && blow) {
        const bool kills = (e.count & 4) != 0;
        for (const char* slot : {"hit", kills ? "execute" : "hitExtra"}) {
            const std::string cue = soundSlot(*weapon, slot);
            if (!cue.empty() && db.find("SoundCues", cue) != nullptr) out.push_back(soundAt(cue.c_str(), e.x, e.y, z));
        }
    }
    if (!genderOf || !personOf || e.target == kNoEntity) return;
    const SoundPerson person = personOf(e.target);
    if (person.child) return;
    const SoundGender gender = genderOf(e.target);
    const auto cry = [&](SoundVoice voice, const char* kind, const char* orElse) {
        std::string cue = soundRaceCue(db, person.lineage, gender, kind, person.id);
        if (cue.empty()) cue = soundRaceCue(db, person.lineage, gender, orElse, person.id);
        if (!cue.empty()) out.push_back(soundVoiceOn(cue, e.target, voice, e.x, e.y, z, true));
    };
    if (e.message == "plead") {
        cry(SoundVoice::Scream, "Plead", "Fear");
    } else if (e.message == "defy") {
        cry(SoundVoice::Scream, "Anger", "Hurt");
    } else if (e.message == "fear") {
        cry(SoundVoice::Scream, "Fear", "Hurt");  // it sees who is coming
    } else if ((e.count & 4) != 0) {
        if (!among("mute")) cry(SoundVoice::Scream, "Last", "Death");  // a head that is gone makes no sound
    } else if (e.message == "wake") {
        cry(SoundVoice::Scream, "Hurt", "Pain");  // it comes to with a gasp
    } else if ((e.count & 8) == 0 && canSpeak && among("cries")) {
        // Women are the louder on the whole, and each person is more or less so than another, the same all through.
        const double own = static_cast<double>(splitMix64(static_cast<uint64_t>(e.target) ^ 0x455845435259ull) >> 11) * 0x1.0p-53;
        const double chance = rules->number(gender == SoundGender::Female ? "criesFemale" : "criesMale", 0.8) * (0.7 + 0.6 * own);
        if (soundEventRoll(e, 0x435259ull) < chance) cry(SoundVoice::Scream, "Pain", "Hurt");
    }
}

}  // namespace

std::string soundRaceCue(const DefDatabase& db, const std::string& lineage, SoundGender gender, const char* kind, uint64_t id) {
    const Def* voice = soundVoiceDef(db, lineage, id);
    if (voice == nullptr || gender == SoundGender::Unknown) return {};
    const std::string cue = "Voice_" + voice->defName() + (gender == SoundGender::Female ? "_F_" : "_M_") + kind;
    return db.find("SoundCues", cue) != nullptr ? cue : std::string();
}

float soundVoicePitch(const DefDatabase& db, const std::string& lineage, SoundGender gender, float height, uint64_t id) {
    const Def* voice = soundVoiceDef(db, lineage);
    if (voice == nullptr || gender == SoundGender::Unknown || height <= 0.0f) return 1.0f;
    double usual = gender == SoundGender::Female ? 0.94 : 1.0;
    if (const Def* looks = db.find("Rules", "LooksRules"); looks != nullptr) {
        const std::string range = gender == SoundGender::Female ? "heightFemale" : "heightMale";
        const double lo = looks->number((range + ".0").c_str(), usual);
        const double hi = looks->number((range + ".1").c_str(), usual);
        usual = 0.5 * (lo + hi);
    }
    const double size = std::pow(usual / static_cast<double>(height), voice->number("sizePower", 0.7));
    const double roll = static_cast<double>(splitMix64(id ^ 0x564f494345ull) >> 11) * 0x1.0p-53;
    const double own = 1.0 + voice->number("personal", 0.05) * (2.0 * roll - 1.0);
    return static_cast<float>(std::clamp(size, 0.8, 1.25) * own);
}

std::string soundDownedVoice(const DefDatabase& db, const Def& pawnDef, SoundGender gender, const SoundPerson& person) {
    if (person.child) return {};
    const std::string human = soundDownedVoice(pawnDef, gender);
    if (human.empty()) return {};  // a body with no voice (an animal, a machine)
    const std::string own = soundRaceCue(db, person.lineage, gender, "Downed", person.id);
    return own.empty() ? human : own;
}

std::string soundDownedVoice(const Def& pawnDef, SoundGender gender) {
    if (gender == SoundGender::Female) return soundSlot(pawnDef, "femaleDowned");
    if (gender == SoundGender::Male) return soundSlot(pawnDef, "maleDowned");
    return {};
}

std::string soundLovinCue(SoundGender a, SoundGender b) {
    const int women = (a == SoundGender::Female ? 1 : 0) + (b == SoundGender::Female ? 1 : 0);
    const int men = (a == SoundGender::Male ? 1 : 0) + (b == SoundGender::Male ? 1 : 0);
    if (women == 1 && men == 1) return "Voice_LovinCouple";
    if (women >= 1 && men == 0) return "Voice_LovinFem";
    return {};
}

bool soundViolentDeath(const std::string& cause) {
    return cause == "a vital part destroyed" || cause == "organ failure" || cause == "executed" || cause == "blood loss" ||
           cause == "wounds" || cause == "slaughtered";
}

std::string soundSlot(const Def& def, const char* slot) {
    return def.text((std::string("visual.sound.") + slot).c_str());
}

std::string soundStepCue(const DefDatabase& db, DefId terrain) {
    return soundSlotOr(soundDef(db, terrain), "step", "Step_Dirt");
}

namespace {

// A body going down: how heavy, on what. Small animals make no thud, machines have falls of their own (MachineRig).
void soundBodyFall(const DefDatabase& db, const SoundDefOf& defOf, const SoundStepAt& stepAt, Entity body, CellPos cell,
                   std::vector<SoundPlay>& out) {
    const Def* d = soundDefOfEntity(db, defOf, body);
    if (d == nullptr || soundMachineStruck(db, defOf, body)) return;
    const double size = d->number("race.baseBodySize", 1.0);
    if (size < 0.4) return;
    const char* cue = size >= 3.0 ? "Body_Fall_Giant" : soundHardGround(stepAt ? stepAt(cell) : std::string()) ? "Body_Fall_Hard" : "Body_Fall_Soft";
    SoundPlay p = soundOn(cue, body);
    p.delay = 0.45f;  // the knees give first
    out.push_back(p);
}

// Whether a building has a motor that is heard running up and down: its `loop` cue says so (`motor`).
bool soundHasMotor(const DefDatabase& db, const Def* building) {
    const std::string loop = building != nullptr ? soundSlot(*building, "loop") : std::string();
    const Def* cue = loop.empty() ? nullptr : db.find("SoundCues", loop);
    return cue != nullptr && cue->flag("motor");
}

// News on paper (docs/design/sound.md "Letters"): by how good or bad it is, or the def's own `sound` ("none": silent).
std::string soundLetterCue(const DefDatabase& db, const Event& e) {
    const Def* letter = soundDef(db, e.def);
    if (const std::string own = letter != nullptr ? letter->text("sound") : std::string(); !own.empty()) return own == "none" ? std::string() : own;
    switch (static_cast<LetterKind>(e.count)) {
        case LetterKind::ThreatBig: return "Letter_Threat";
        case LetterKind::NegativeEvent: return "Letter_Bad";
        case LetterKind::PositiveEvent: return "Letter_Good";
        default: return "Letter_Plain";
    }
}

}  // namespace

void soundForEvent(const DefDatabase& db, const Event& e, const SoundDefOf& defOf, std::vector<SoundPlay>& out,
                   const SoundGenderOf& genderOf, const SoundStepAt& stepAt, const SoundAliveOf& aliveOf,
                   const SoundPersonOf& personOf) {
    const auto voiced = [&](Entity pawn) { return !aliveOf || pawn == kNoEntity || aliveOf(pawn); };
    const auto everywhere = [&](const char* cue) {
        SoundPlay p;
        p.cue = cue;
        out.push_back(p);
    };
    switch (e.type) {
        case EventType::ShotFired: {
            const Def* gun = soundDef(db, e.def);
            std::string cue = soundSlotOr(gun, "shot", "Shot_Pistol");
            // A charged gun let go early (under half a charge) has its own smaller shot, `shotTap`.
            if (const std::string tap = gun != nullptr ? soundSlot(*gun, "shotTap") : std::string();
                !tap.empty() && e.amount < 0.5f && db.find("SoundCues", tap) != nullptr) {
                cue = tap;
            }
            out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
            // A firearm throws its spent case, which tinkles on the ground half a second later (the gun's `shell`).
            const std::string shell = gun != nullptr ? soundSlot(*gun, "shell") : std::string();
            if (!shell.empty() && e.thing != kNoEntity) {
                SoundPlay p = soundOn(shell, e.thing);
                p.delay = 0.45f;
                out.push_back(p);
            }
            // A pump gun is racked after each shot (its `pump`, sneed 2026-11-24: "pump shotguns don't have the shotgun sounds").
            const std::string pump = gun != nullptr ? soundSlot(*gun, "pump") : std::string();
            if (!pump.empty() && e.thing != kNoEntity && db.find("SoundCues", pump) != nullptr) {
                SoundPlay p = soundOn(pump, e.thing);
                p.delay = 0.35f;
                out.push_back(p);
            }
            break;
        }
        case EventType::ProjectileHit: {
            // A machine struck rings like the steel it is (sneed 2026-12-03: "sparks, clunks etc matching what hits
            // them"): a bullet on a mechanoid sounds as one on plate, whining off now and then.
            const bool onMachine = e.hit == ProjectileHitKind::Pawn && soundMachineStruck(db, defOf, e.target);
            Event metal = e;
            if (onMachine) metal.hit = ProjectileHitKind::Armor;
            std::string cue = soundImpactCue(db, onMachine ? metal : e, stepAt);
            // A building that names its own `hit` (the star port's concrete and steel panels) sounds as that.
            if (e.hit == ProjectileHitKind::Building) {
                if (const Def* struck = soundDef(db, e.struckDef); struck != nullptr) {
                    if (const std::string own = soundSlot(*struck, "hit"); !own.empty() && db.find("SoundCues", own) != nullptr) cue = own;
                }
            }
            if (!cue.empty()) out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
            if (e.hit == ProjectileHitKind::Pawn && voiced(e.target)) soundHitVoice(db, e, defOf, genderOf, personOf, out);
            if (onMachine || e.hit == ProjectileHitKind::Rock || e.hit == ProjectileHitKind::Armor ||
                (e.hit == ProjectileHitKind::Building && cue.find("_Wood") == std::string::npos && cue.rfind("SteelWall_", 0) != 0)) {
                // A bullet off stone or steel whines away now and then (a quarter of the time, by a hash of the hit).
                const Def* projectile = soundDef(db, e.def);
                const bool bullet = projectile == nullptr || soundSlot(*projectile, "impactSet").empty();
                if (bullet && db.find("SoundCues", "Ricochet") != nullptr && soundEventRoll(e, 0x52494343ull) < 0.25) {
                    SoundPlay p = soundAt("Ricochet", e.x, e.y, e.z);
                    p.delay = 0.05f;
                    out.push_back(p);
                }
            }
            break;
        }
        case EventType::MeleeSwing: {
            // A heavy blow or an execution (`count` 1 or 2) winds up with the weapon's `swingHeavy` too (the zeushammer's
            // charge whine, sneed 2026-12-01).
            const Def* weapon = soundDef(db, e.def);
            const std::string cue = weapon != nullptr ? soundSlot(*weapon, "swing") : std::string();
            // A creature with a strain of its own in every blow (`effort`: the Guess).
            if (const std::string own = soundSlotOr(soundDefOfEntity(db, defOf, e.thing), "effort", ""); !own.empty()) out.push_back(soundOn(own, e.thing));
            if (!cue.empty()) out.push_back(soundOn(cue, e.thing));
            const std::string heavy = weapon != nullptr && e.count >= 1 ? soundSlot(*weapon, "swingHeavy") : std::string();
            if (!heavy.empty() && db.find("SoundCues", heavy) != nullptr) out.push_back(soundOn(heavy, e.thing));
            // Its own grunt: a light blow, a strong one, or the roar of an execution (sneed 2026-12-24).
            soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Effort, e.count >= 2 ? "Vicious" : e.count == 1 ? "Strong" : "Attack", false, out);
            break;
        }
        case EventType::MeleeHit:
            if (e.message == "parried") break;  // MeleeParried sounds
            if (e.hit == ProjectileHitKind::Pawn && e.message == "hit" && soundMachineStruck(db, defOf, e.target)) {
                // A blow on a machine: the blade screeches on plate, a club or hammer clangs (Hit_Sharp_Steel,
                // Hit_Blunt_Steel), with a deep clunk under it.
                Event metal = e;
                metal.hit = ProjectileHitKind::Armor;
                soundMeleeHit(db, metal, out);
                if (db.find("SoundCues", "Melee_Clang") != nullptr) {
                    SoundPlay p = soundAt("Melee_Clang", e.x, e.y, e.z);
                    p.delay = 0.02f;
                    out.push_back(p);
                }
            } else {
                soundMeleeHit(db, e, out);
            }
            soundMeleeExtra(db, defOf, e, out);
            if (voiced(e.target)) soundHitVoice(db, e, defOf, genderOf, personOf, out);
            // A critical blow, or one that fells its victim, is roared at; one caught on a guard is grunted at behind it.
            if (e.count == 4) soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Effort, "Vicious", false, out);
            if (e.message == "blocked" && voiced(e.target)) soundMoodVoice(db, genderOf, personOf, e.target, SoundVoice::Guard, "Block", false, out);
            break;
        // A timed parry (docs/design/parry.md): the clash of the two weapons, or a duller knock when it met a fist, a claw or a horn.
        case EventType::MeleeParried: {
            const Def* met = soundDef(db, e.struckDef);
            const bool armed = met != nullptr && !met->has("race");
            const Def* mine = soundDef(db, e.def);
            const bool wood = armed && (soundSlot(*met, "material") == "Wood" || (mine != nullptr && soundSlot(*mine, "material") == "Wood"));
            const std::string cue = wood ? soundFirstCue(db, {"Parry_Wood", "Hit_Blunt_Wood", "Melee_Block"}) : armed ? soundFirstCue(db, {"Parry_Clash", "Hit_Sharp_Steel", "Melee_Clang"}) : soundFirstCue(db, {"Parry_Body", "Melee_Block"});
            if (!cue.empty()) out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
            if (voiced(e.thing)) soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Guard, "Block", false, out);
            break;
        }
        case EventType::ShieldShoved: soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Guard, "Block", false, out); break;
        // A hit softened by a raised shield (docs/design/shields.md); one it stopped already sounds as a blocked blow or an
        // armour impact.
        // A steel wall battered to pieces tears and comes down with a long crash (Codex Astra 6.3's sounds); a wall still
        // standing but badly holed groans first.
        case EventType::BuildingWrecked: {
            const DefId stuff = e.message.empty() ? DefId{} : db.idOf("Things", e.message);
            const std::string fall = soundSteelWallCue(db, e.def, stuff, "Collapse");
            if (!fall.empty()) {
                if (std::string tear = soundSteelWallCue(db, e.def, stuff, "Tear"); !tear.empty()) out.push_back(soundAt(tear.c_str(), e.x, e.y, e.z + 1.5f));
                SoundPlay p = soundAt(fall.c_str(), e.x, e.y, e.z + 1.0f);
                p.delay = 0.15f;
                out.push_back(p);
                break;
            }
            // A building that names how it breaks (`break`, then its pieces landing, `debris`): the star port's kit.
            const Def* wrecked = soundDef(db, e.def);
            if (wrecked == nullptr) break;
            if (const std::string cue = soundSlot(*wrecked, "break"); !cue.empty() && db.find("SoundCues", cue) != nullptr) {
                out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z + 1.0f));
            }
            if (const std::string cue = soundSlot(*wrecked, "debris"); !cue.empty() && db.find("SoundCues", cue) != nullptr) {
                SoundPlay p = soundAt(cue.c_str(), e.x, e.y, e.z);
                p.delay = 0.7f;
                out.push_back(p);
            }
            // A street prop's own breaking sound (`visual.sound.wrecked`: a lamp head bursting, a shelter's glass, a
            // hydrant), played at its middle.
            if (const std::string own = soundSlot(*wrecked, "wrecked"); !own.empty() && db.find("SoundCues", own) != nullptr) out.push_back(soundAt(own.c_str(), e.x, e.y, e.z));
            break;
        }
        case EventType::ShieldBlocked:
            if (e.message == "softened") {
                out.push_back(soundOn("Melee_Block", e.thing));
                soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Guard, "Block", false, out);
            }
            break;
        case EventType::Explosion: {
            // The grenade, shell or rocket's own `explosion` (EMP, smoke, a mortar shell); else a big blast (radius 4.5 m
            // and more: the doomsday rocket) `Explosion_Large`; else the damage type's (a frag's crack, fire's whoosh).
            const Def* damage = soundDef(db, e.def);
            std::string cue = soundSlotOr(soundDef(db, e.struckDef), "explosion", "");
            const std::string byType = soundSlotOr(damage, "explosion", "Explosion_Blast");
            if (cue.empty() && byType == "Explosion_Blast" && e.amount >= 4.5f) cue = soundFirstCue(db, {"Explosion_Large"});
            if (cue.empty()) cue = byType;
            out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
            // Earth and stones rain down after a real blast (2.5 m and more), not after fire, smoke or EMP.
            const bool blast = cue == "Explosion_Blast" || cue == "Explosion_Large" || cue == "Explosion_Mortar";
            if (blast && e.amount >= 2.5f && db.find("SoundCues", "Explosion_Debris") != nullptr) {
                SoundPlay p = soundAt("Explosion_Debris", e.x, e.y, e.z);
                p.delay = 0.6f;
                out.push_back(p);
            }
            break;
        }
        // Lightning near by, called or from a storm: the crack and what rolls after it; far off only the roll (the cue's `far`).
        case EventType::LightningStrike: out.push_back(soundAt("Lightning_Strike", e.x, e.y, e.z)); break;
        case EventType::TalentMoveUsed: {
            const Def* talent = soundDef(db, e.def);
            const std::string cue = talent != nullptr ? talent->text(talent->has("toggle") ? "toggle.sound" : "move.sound") : std::string();
            if (!cue.empty() && db.find("SoundCues", cue) != nullptr) out.push_back(soundOn(cue, e.thing));
            break;
        }
        case EventType::GrenadeThrown: out.push_back(soundAt("Grenade_Throw", e.x, e.y, e.z)); break;
        case EventType::GrenadeLanded: {
            // The Projectiles def's `landed` (a molotov's bottle shatters), else a grenade's clunk.
            const std::string cue = soundSlotOr(soundDef(db, e.def), "landed", "Grenade_Landed");
            out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
            break;
        }
        case EventType::TrapSprung: out.push_back(soundAt(soundSlotOr(soundDef(db, e.def), "spring", "Trap_Spring").c_str(), e.x, e.y, e.z)); break;
        case EventType::TrapRearmed: out.push_back(soundAtCell("Trap_Rearm", e.cell)); break;
        case EventType::WindowBroken: {
            // The wall's `break` (a glass house pane), else a window's shatter.
            const std::string cue = soundSlotOr(soundDefOfEntity(db, defOf, e.thing), "break", "Window_Shatter");
            out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
            break;
        }
        // The magnet gauntlets (magnet-gauntlets.md): the weapon's grab and shock slots, a flung thing's impact by what it is.
        case EventType::MagnetGrabbed: out.push_back(soundOn("Magnet_Grab", e.thing)); break;
        case EventType::MagnetShock: out.push_back(soundAt("Magnet_Shock", e.x, e.y, e.z)); break;
        case EventType::MagnetImpact: {
            const std::string m = e.message.empty() ? std::string("crate") : e.message;
            const std::string cue = std::string("MagnetHit_") + static_cast<char>(m[0] - 'a' + 'A') + m.substr(1);
            out.push_back(soundAt(db.find("SoundCues", cue) != nullptr ? cue.c_str() : "MagnetHit_Crate", e.x, e.y, e.z));
            break;
        }
        case EventType::PodOpened: out.push_back(soundAt("Pod_Hatch", e.x, e.y, e.z + 1.0f)); break;
        case EventType::RecipeDone: {
            // A recipe that names its finish (`doneSound`: a flying machine powering up on the star port's pad).
            const Def* recipe = soundDef(db, e.def);
            if (const std::string cue = recipe != nullptr ? recipe->text("doneSound") : std::string(); !cue.empty() &&
                db.find("SoundCues", cue) != nullptr) {
                out.push_back(soundOn(cue, e.target));
            } else if (e.amount > 0.0f) {
                out.push_back(soundOn("Work_Done", e.thing));  // the finished piece is set down
            }
            break;
        }
        // War machines' domes, EMP pulses and hacks (mech-warfare.md): the machine's own slots (wire_mechs.py).
        case EventType::DomeBlocked:
        case EventType::DomeBroken:
        case EventType::DomeRestored:
        case EventType::EmpBlast:
        case EventType::MechHacked: {
            if (e.thing == kNoEntity) break;  // a shell's or grenade's EMP: its explosion sound already plays
            const char* slot = e.type == EventType::DomeBlocked    ? "domeHit"
                               : e.type == EventType::DomeBroken   ? "domeDown"
                               : e.type == EventType::DomeRestored ? "domeUp"
                               : e.type == EventType::EmpBlast     ? "empPulse"
                                                                   : "hack";
            const std::string cue = soundSlotOr(soundDefOfEntity(db, defOf, e.thing), slot, "");
            if (cue.empty()) break;
            if (e.type == EventType::DomeBlocked) {
                out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
            } else {
                out.push_back(soundOn(cue, e.thing));
            }
            break;
        }
        // A shield belt's bubble (shield-belts.md): the belt's own slots.
        case EventType::BeltBlocked:
        case EventType::BeltBroken:
        case EventType::BeltRaised: {
            const char* slot = e.type == EventType::BeltBlocked ? "fieldHit" : e.type == EventType::BeltBroken ? "fieldDown" : "fieldUp";
            const std::string cue = soundSlotOr(soundDef(db, e.def), slot, "");
            if (cue.empty()) break;
            if (e.type == EventType::BeltBlocked) {
                out.push_back(soundAt(cue.c_str(), e.x, e.y, e.z));
            } else {
                out.push_back(soundOn(cue, e.thing));
            }
            break;
        }
        case EventType::PawnAction:
            soundPawnAction(db, e, defOf, out);
            soundActionVoice(db, e, genderOf, personOf, out);
            break;
        case EventType::PawnMentalBreak:
            if (e.message == "Berserk" || e.message == "Tantrum") soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Anger, "Anger", true, out);
            break;
        case EventType::Spell:
            if (e.message == "shout") soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Anger, "Anger", true, out);
            break;
        case EventType::Gaze: {  // an eye that hurts with a look (onlooker.md)
            static constexpr const char* kLooks[] = {"Gaze_Burn", "Gaze_Cold", "Gaze_Shove", "Gaze_Rot"};
            if (e.message == "aim") {
                out.push_back(soundOn("Gaze_Aim", e.thing));
            } else if (e.message == "beam" && e.part >= 0 && e.part < 4) {
                out.push_back(soundOn(kLooks[e.part], e.thing));
            } else if (e.message == "hit" || e.message == "land") {
                out.push_back(soundAt("Gaze_Hit", e.x, e.y, e.z));
            }
            break;
        }
        case EventType::EggStrain: soundMoodVoice(db, genderOf, personOf, e.thing, SoundVoice::Hit, "Strain", true, out); break;
        case EventType::EggLaid: soundMoodVoice(db, genderOf, personOf, e.target, SoundVoice::Hit, "Relief", true, out); break;
        case EventType::WeaponSwitched: break;  // the PawnAction Switch already sounded
        case EventType::PawnInjured:
        case EventType::PawnPartLost: {
            const Def* pawn = soundDefOfEntity(db, defOf, e.thing);
            const std::string cue = soundSlotOr(pawn, "hurt", "");
            if (voiced(e.thing) && soundRaceVoice(db, genderOf, personOf, e.thing)) {
                soundWoundVoice(db, e, genderOf, personOf, out);
            } else if (!cue.empty() && voiced(e.thing)) {
                out.push_back(soundOn(cue, e.thing));
            }
            if (e.type == EventType::PawnPartLost) {
                // Gore (sneed, 2026-11-20): a limb comes off with a wet tear and a crack of bone, a head with a heavier
                // chop; the piece slaps down on the ground a moment later. Mechanoids (a `gore` slot of "none") don't.
                const std::string gore = soundSlotOr(pawn, "gore", "");
                if (gore != "none") {
                    const bool head = e.message == "Head" || e.message == "Neck";
                    const std::string sever = soundFirstCue(db, {head ? "Gore_Decap" : "Gore_Sever", "Gore_Sever"});
                    if (!sever.empty()) out.push_back(soundOn(sever, e.thing));
                    if (db.find("SoundCues", "Gore_Splat") != nullptr) {
                        SoundPlay p = soundOn("Gore_Splat", e.thing);
                        p.delay = 0.5f;
                        out.push_back(p);
                    }
                }
            }
            break;
        }
        case EventType::PawnGibbed: {
            // The trunk bursts (sneed, 2026-11-22): its tear came with the PawnPartLost; the chunks slap down round about
            // over the next second.
            if (db.find("SoundCues", "Gore_Splat") != nullptr && soundSlotOr(soundDefOfEntity(db, defOf, e.thing), "gore", "") != "none") {
                for (const float delay : {0.35f, 0.6f, 0.9f}) {
                    SoundPlay p = soundOn("Gore_Splat", e.thing);
                    p.delay = delay;
                    out.push_back(p);
                }
            }
            break;
        }
        case EventType::PlantRemoved:
            if (e.message == "felled") {
                const std::string fall = soundSlotOr(soundDef(db, e.def), "fall", "Tree_Fall");
                if (db.find("SoundCues", fall) != nullptr) out.push_back(soundAtCell(fall, e.cell));
            }
            break;
        case EventType::PawnDowned:
        case EventType::PawnDied: {
            const char* slot = e.type == EventType::PawnDied ? "death" : "downed";
            const std::string cue = soundSlotOr(soundDefOfEntity(db, defOf, e.thing), slot, "");
            const bool died = e.type == EventType::PawnDied;
            const bool raceVoice = soundRaceVoice(db, genderOf, personOf, e.thing);
            if (!cue.empty() && !(died && raceVoice)) out.push_back(soundOn(cue, e.thing));
            if (!died || e.amount <= 0.0f) soundBodyFall(db, defOf, stepAt, e.thing, e.cell, out);  // who lay downed lies there already
            // A woman screams every time she goes down, and every time a fight kills her: outright, or again while she
            // lies downed (sneed, 2026-11-17: "when downed - they will scream again if killed"). Cold, hunger or illness: no.
            const bool screams = e.type == EventType::PawnDowned || soundViolentDeath(e.message);
            if (screams) {
                std::string scream = soundVoiceCue(db, defOf, genderOf, e.thing, SoundVoice::Scream);
                if (raceVoice) {
                    // Going down is a cry of pain, or what the voice's `fall` names (humans scream as they do when killed).
                    const SoundPerson person = personOf(e.thing);
                    const Def* voice = soundVoiceDef(db, person.lineage, person.id);
                    const std::string fall = voice != nullptr ? voice->text("fall") : std::string();
                    const std::string kind = died ? "Death" : fall.empty() ? "Pain" : fall;
                    scream = person.child ? std::string() : soundRaceCue(db, person.lineage, genderOf(e.thing), kind.c_str(), person.id);
                }
                if (!scream.empty()) out.push_back(soundVoiceOn(scream, e.thing, SoundVoice::Scream, static_cast<float>(e.cell.x) + 0.5f,
                                                      static_cast<float>(e.cell.y) + 0.5f,
                                                      static_cast<float>(e.cell.level) * Map::kLevelHeightM, true));
            }
            break;
        }
        case EventType::Execution: soundExecution(db, e, genderOf, personOf, voiced(e.target), out); break;
        case EventType::PawnCaughtFire:
        case EventType::PawnFireOut: {
            SoundPlay p = soundOn(soundSlotOr(soundDefOfEntity(db, defOf, e.thing), "burning", "Pawn_Burning"), e.thing);
            p.mode = e.type == EventType::PawnCaughtFire ? SoundMode::LoopStart : SoundMode::LoopStop;
            out.push_back(p);
            break;
        }
        case EventType::FireStarted: {
            out.push_back(soundAtCell("Fire_Ignite", e.cell));
            SoundPlay p = soundAtCell("Fire_Burning", e.cell);
            p.mode = SoundMode::LoopStart;
            out.push_back(p);
            break;
        }
        case EventType::FireOut: {
            SoundPlay p = soundAtCell("Fire_Burning", e.cell);
            p.mode = SoundMode::LoopStop;
            out.push_back(p);
            out.push_back(soundAtCell("Fire_Out", e.cell));
            break;
        }
        case EventType::PowerChanged: {
            // A gun mount wakes, a machine with a motor runs up or down, the rest is a switch and a relay.
            const Def* building = soundDefOfEntity(db, defOf, e.thing);
            const bool on = e.message == "on";
            const std::string wake = on ? soundSlotOr(building, "wake", "") : std::string();
            out.push_back(soundOn(!wake.empty()                    ? wake
                                  : soundHasMotor(db, building) ? (on ? "Mach_StartUp" : "Mach_WindDown")
                                                                 : (on ? "Power_On" : "Power_Off"),
                                  e.thing));
            break;
        }
        case EventType::OutOfFuel:
            if (soundHasMotor(db, soundDef(db, e.def))) out.push_back(soundOn("Mach_OutOfFuel", e.thing));
            break;
        case EventType::CellMined: out.push_back(soundAtCell("Rock_Break", e.cell)); break;
        case EventType::FirefoamPopped: out.push_back(soundAtCell("Foam_Pop", e.cell)); break;
        case EventType::PawnKnockedDown: soundBodyFall(db, defOf, stepAt, e.thing, e.cell, out); break;
        case EventType::PawnTookDrug: out.push_back(soundOn(soundSlotOr(soundDef(db, e.def), "take", "Drug_Pill"), e.thing)); break;
        case EventType::AnimalGathered: out.push_back(soundOn(e.message == "milk" ? "Milk_Pail" : "Hide_Shear", e.thing)); break;
        case EventType::ApparelDestroyed: out.push_back(soundOn("Gear_Off", e.thing)); break;
        case EventType::JobEnded:
            if (e.message != "done") break;
            if (e.job == JobType::StripPawn) out.push_back(soundOn("Gear_Off", e.thing));
            if (e.job == JobType::WearApparel) {
                // Plate and vests are buckled on; the rest is pulled over the head.
                const Def* piece = soundDefOfEntity(db, defOf, e.target);
                const bool armour = piece != nullptr && piece->text("gear.kind") == "Armour";
                out.push_back(soundOn(armour ? "Gear_On" : "Cloth_On", e.thing));
            }
            break;
        case EventType::FacilityNote: {
            // Pods and caskets: the lid opens for whoever goes in or comes out, and shuts again.
            const Def* pod = soundDefOfEntity(db, defOf, e.thing);
            const std::string opens = soundSlotOr(pod, "enter", "");
            if (opens.empty()) break;
            out.push_back(soundOn(opens, e.thing));
            if (const std::string shuts = soundSlotOr(pod, "shut", ""); !shuts.empty()) {
                SoundPlay p = soundOn(shuts, e.thing);
                p.delay = 2.5f;
                out.push_back(p);
            }
            break;
        }
        // The player's own news: no place, quiet, short (no fanfares: sneed wants no stingers).
        case EventType::Letter:
            if (const std::string cue = soundLetterCue(db, e); !cue.empty()) everywhere(cue.c_str());
            break;
        case EventType::QuestOffered: everywhere("Quest_New"); break;
        case EventType::QuestCompleted: everywhere("Quest_Done"); break;
        case EventType::QuestFailed: everywhere("Quest_Failed"); break;
        case EventType::TalentPoint: everywhere("Level_Up"); break;
        case EventType::WireBroke: out.push_back(soundAtCell(e.amount > 0.0f ? "Short_Circuit" : "Shards_Metal", e.cell)); break;
        case EventType::WireShock: out.push_back(soundAtCell("Electric_Sparks", e.cell)); break;
        case EventType::ShortCircuit: out.push_back(soundAtCell("Short_Circuit", e.cell)); break;
        case EventType::RoofCollapsed: out.push_back(soundAtCell("Roof_Collapse", e.cell)); break;
        case EventType::CityBroke: {  // city-breaking.md
            const bool big = e.amount > 1.2f;
            const std::string& m = e.message;
            out.push_back(soundAtCell(m == "topple" ? "Tree_Fall" : m == "falls" ? "Roof_Collapse" : m == "down" ? "Roof_Collapse" : m == "glass" ? (big ? "Glass_BlastShatter" : "Glass_BulletBreak")
                                      : m == "metal" || m == "sheet" ? "Shards_Metal" : m == "wood" || m == "tree" || m == "leaf" || m == "plastic" ? "Shards_Wood"
                                      : m == "cloth" ? "Cloth_On" : big ? "Roof_Collapse" : "Shards_Stone", e.cell));
            break;
        }
        case EventType::ResearchDone: {
            SoundPlay p;
            p.cue = "Research_Done";
            out.push_back(p);
            break;
        }
        case EventType::MoundNews:
            // The queen calls her hive to her (docs/design/insect-lair.md "The queen").
            if (e.message == "queencall") {
                out.push_back(soundOn("Queen_Call", e.thing));
            }
            break;
        case EventType::RaidArrived: {
            SoundPlay p;
            p.cue = "Raid_Horn";
            out.push_back(p);
            break;
        }
        // The colony alarm makes no sound (sneed 2026-11-28: the looping siren was the "school drill alarm" heard in the
        // sword and shield range, where the practice foe counts as a raid). The alarm still drafts and the music knows.
        default: break;
    }
}

}  // namespace colony
