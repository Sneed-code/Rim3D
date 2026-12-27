#include "ColonySim/PitchedRoofs.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kPitchedRoofPi = 3.14159265358979f;

int pitchedRoofIndex(const CellRect& r, CellPos c) {
    return (c.y - r.minY) * r.sizeX + (c.x - r.minX);
}

// Touching or overlapping, on one level.
bool pitchedRoofTouches(const CellRect& r, CellPos c) {
    return c.level == r.level && c.x >= r.minX - 1 && c.y >= r.minY - 1 && c.x <= r.minX + r.sizeX && c.y <= r.minY + r.sizeY;
}

}  // namespace

bool PitchedRoof::wants(CellPos c) const {
    return rect.contains(c) && want[static_cast<size_t>(pitchedRoofIndex(rect, c))] != 0;
}

int PitchedRoof::wanted() const {
    int n = 0;
    for (const uint8_t w : want) {
        n += w != 0 ? 1 : 0;
    }
    return n;
}

PitchedRoofs::PitchedRoofs(Map& map, Things& things, Construction& construction, const DefDatabase& defs, std::vector<Event>& events)
    : map_(map), things_(things), construction_(construction), defs_(defs), events_(events) {
    if (const Def* rules = defs.find("Rules", "PitchedRoofRules")) {
        numbers_.gablePitchDeg = static_cast<float>(rules->number("gablePitchDeg", numbers_.gablePitchDeg));
        numbers_.shedPitchDeg = static_cast<float>(rules->number("shedPitchDeg", numbers_.shedPitchDeg));
        numbers_.maxRiseM = static_cast<float>(rules->number("maxRiseM", numbers_.maxRiseM));
        numbers_.collapseShare = static_cast<float>(rules->number("collapseShare", numbers_.collapseShare));
        numbers_.checkEverySteps = std::max(1, static_cast<int>(rules->number("checkEverySteps", numbers_.checkEverySteps)));
    }
    tileStyle_.assign(defs.size(), 0);
    for (uint32_t i = 0; i < defs.size(); ++i) {
        const Def& d = defs.get(DefId{i});
        if (d.has("building.pitchedRoof")) {
            tileStyle_[i] = d.text("building.pitchedRoof") == "Shed" ? 2 : 1;
        }
    }
    fittingOf_.assign(defs.size(), DefId{});
    for (uint32_t i = 0; i < defs.size(); ++i) {
        const std::string tile = defs.get(DefId{i}).text("building.pitchedRoofOf");
        const DefId id = tile.empty() ? DefId{} : defs.idOf("Things", tile);
        if (id.valid() && tileStyle_[id.value] != 0) {
            fittingOf_[i] = id;
            tileStyle_[i] = tileStyle_[id.value];
        }
    }
    upperFloorDef_ = defs.idOf("Things", "UpperFloor");
    woodDef_ = defs.idOf("Things", "WoodLog");
}

bool PitchedRoofs::isRoofTile(DefId def) const {
    return def.valid() && def.value < tileStyle_.size() && tileStyle_[def.value] != 0;
}

RoofStyle PitchedRoofs::styleOf(DefId def) const {
    return isRoofTile(def) && tileStyle_[def.value] == 2 ? RoofStyle::Shed : RoofStyle::Gable;
}

bool PitchedRoofs::isRoofFitting(DefId def) const {
    return def.valid() && def.value < fittingOf_.size() && fittingOf_[def.value].valid();
}

DefId PitchedRoofs::tileOf(DefId def) const { return isRoofFitting(def) ? fittingOf_[def.value] : def; }

float PitchedRoofs::surfaceAt(float x, float y, int level) const {
    const PitchedRoof* roof = roofAt(CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level});
    return roof == nullptr ? 0.0f : static_cast<float>(planOf(static_cast<size_t>(roof - roofs_.data())).heightAt(x, y));
}

std::string PitchedRoofs::whyNotPlace(CellPos c) const {
    if (!map_.inBounds(c) || c.level < 1 || !map_.upperFloor(c)) {
        return "a roof goes on a ceiling (build a ceiling on the walls first, then the roof on it)";
    }
    return {};
}

void PitchedRoofs::mergeInto(PitchedRoof& into, const PitchedRoof& from) {
    const int minX = std::min(into.rect.minX, from.rect.minX);
    const int minY = std::min(into.rect.minY, from.rect.minY);
    const int maxX = std::max(into.rect.minX + into.rect.sizeX, from.rect.minX + from.rect.sizeX);
    const int maxY = std::max(into.rect.minY + into.rect.sizeY, from.rect.minY + from.rect.sizeY);
    PitchedRoof grown = into;
    grown.rect = CellRect{minX, minY, maxX - minX, maxY - minY, into.rect.level};
    grown.want.assign(static_cast<size_t>(grown.rect.sizeX * grown.rect.sizeY), 0);
    const PitchedRoof* const parts[2] = {&into, &from};
    for (const PitchedRoof* part : parts) {
        for (int y = part->rect.minY; y < part->rect.minY + part->rect.sizeY; ++y) {
            for (int x = part->rect.minX; x < part->rect.minX + part->rect.sizeX; ++x) {
                const CellPos c{x, y, part->rect.level};
                if (part->wants(c)) {
                    grown.want[static_cast<size_t>(pitchedRoofIndex(grown.rect, c))] = 1;
                }
            }
        }
    }
    grown.repair = into.repair && from.repair;
    into = std::move(grown);
}

void PitchedRoofs::noteTile(CellPos c, DefId def, DefId stuff, Rot4 rot) {
    if (!isRoofTile(def)) {
        return;
    }
    def = tileOf(def);
    // Every roof of this kind that the cell touches joins into one.
    PitchedRoof fresh;
    fresh.rect = CellRect{c.x, c.y, 1, 1, c.level};
    fresh.want.assign(1, 1);
    fresh.def = def;
    fresh.stuff = stuff;
    fresh.rot = rot;
    std::vector<size_t> touching;
    for (size_t i = 0; i < roofs_.size(); ++i) {
        if (roofs_[i].def == def && pitchedRoofTouches(roofs_[i].rect, c)) {
            touching.push_back(i);
        }
    }
    if (touching.empty()) {
        fresh.id = nextId_++;
        roofs_.push_back(std::move(fresh));
        ++changes_;
        return;
    }
    PitchedRoof& into = roofs_[touching.front()];
    if (into.wants(c) && touching.size() == 1) {
        return;  // a gap planned again
    }
    mergeInto(into, fresh);
    for (size_t k = touching.size(); k-- > 1;) {
        mergeInto(roofs_[touching.front()], roofs_[touching[k]]);
        roofs_.erase(roofs_.begin() + static_cast<std::ptrdiff_t>(touching[k]));
    }
    ++changes_;
}

void PitchedRoofs::forget(CellPos c) {
    for (size_t i = 0; i < roofs_.size(); ++i) {
        PitchedRoof& roof = roofs_[i];
        if (!roof.wants(c)) {
            continue;
        }
        roof.want[static_cast<size_t>(pitchedRoofIndex(roof.rect, c))] = 0;
        if (roof.wanted() == 0) {
            roofs_.erase(roofs_.begin() + static_cast<std::ptrdiff_t>(i));
        }
        ++changes_;
        return;
    }
}

const PitchedRoof* PitchedRoofs::roofAt(CellPos c) const {
    for (const PitchedRoof& roof : roofs_) {
        if (roof.wants(c)) {
            return &roof;
        }
    }
    return nullptr;
}

RoofPitch PitchedRoofs::pitchOf(const PitchedRoof& roof) const {
    RoofPitch p;
    p.shed = styleOf(roof.def) == RoofStyle::Shed;
    p.shedUp = roof.rot == Rot4::North ? 0 : roof.rot == Rot4::East ? 1 : roof.rot == Rot4::South ? 2 : 3;
    const float usual = p.shed ? numbers_.shedPitchDeg : numbers_.gablePitchDeg;
    const float pitch = std::clamp(static_cast<float>(defs_.get(roof.def).number("building.pitchDeg", usual)), 2.0f, 60.0f);  // sheet lies flatter
    p.slope = std::tan(pitch * kPitchedRoofPi / 180.0f);
    p.maxRise = static_cast<double>(numbers_.maxRiseM);
    return p;
}

const RoofPlan& PitchedRoofs::planOf(size_t index) const {
    if (plansAt_ != changes_ || plans_.size() != roofs_.size()) {
        plansAt_ = changes_;
        plans_.assign(roofs_.size(), RoofPlan{});
        planned_.assign(roofs_.size(), 0);
    }
    if (planned_[index] == 0) {
        const PitchedRoof& roof = roofs_[index];
        plans_[index].build(roof.rect.minX, roof.rect.minY, roof.rect.sizeX, roof.rect.sizeY, roof.want, pitchOf(roof));
        planned_[index] = 1;
    }
    return plans_[index];
}

bool PitchedRoofs::wallAt(CellPos c) const {
    if (!map_.inBounds(c)) {
        return false;
    }
    const Entity there = map_.buildingAt(c);
    const entt::registry& reg = things_.registry();
    return there != kNoEntity && reg.valid(there) && reg.all_of<Thing>(there) && defs_.get(reg.get<Thing>(there).def).flag("building.holdsRoof");
}

RoofPitchedInput PitchedRoofs::shellOf(const PitchedRoof& roof) const {
    RoofPitchedInput in;
    const CellRect& r = roof.rect;
    // Two cells round it: the ring of walls it may reach over, and an empty one.
    in.grid.reset(r.minX - 2, r.minY - 2, r.sizeX + 4, r.sizeY + 4);
    for (int y = r.minY - 2; y < r.minY + r.sizeY + 2; ++y) {
        for (int x = r.minX - 2; x < r.minX + r.sizeX + 2; ++x) {
            const CellPos c{x, y, r.level};
            uint8_t bits = 0;
            if (roof.wants(c)) {
                const Entity tile = map_.inBounds(c) ? map_.buildingAt(c) : kNoEntity;
                const bool built = tile != kNoEntity && isRoofTile(things_.registry().get<Thing>(tile).def);
                bits = static_cast<uint8_t>(RoofCell::kCovered | (built ? 0 : RoofCell::kMissing));
            } else if (wallAt(c)) {
                bits = RoofCell::kWallBeside;
            }
            if (r.level > 0 && wallAt(CellPos{x, y, r.level - 1})) {
                bits = static_cast<uint8_t>(bits | RoofCell::kWallBelow);
            }
            in.grid.add(x, y, bits);
        }
    }
    in.pitch = pitchOf(roof);
    in.groundDrop = static_cast<float>(r.level) * Map::kLevelHeightM;
    bool stony = false;
    if (roof.stuff.valid()) {
        const Def& stuff = defs_.get(roof.stuff);
        for (size_t i = 0; i < stuff.count("stuffProps.categories"); ++i) {
            stony = stony || stuff.textAt("stuffProps.categories", i) == "Stony";
        }
    }
    if (defs_.get(roof.def).text("building.roofCover") == "Sheet") {
        in.cover = RoofCover::sheet();
    } else if (stony) {
        in.cover = RoofCover::tiles();
    }
    return in;
}

PitchedRoofShape PitchedRoofs::shapeAt(CellPos c) const {
    PitchedRoofShape s;
    const PitchedRoof* roof = roofAt(c);
    if (roof == nullptr) {
        return s;
    }
    const RoofPlan& plan = planOf(static_cast<size_t>(roof - roofs_.data()));
    s.valid = true;
    s.style = styleOf(roof->def);
    s.rise = static_cast<float>(plan.rise());
    // Along the steeper way over the cell's middle.
    const double x = c.x + 0.5;
    const double y = c.y + 0.5;
    // At the cell's own edges, from just inside: over the edge the roof may end or turn.
    constexpr double in = 0.0001;
    const auto edge = [&](double dx, double dy) {
        const double close = 0.5 - in, closer = 0.5 - 2.0 * in;
        return 2.0 * plan.heightAt(x + dx * close, y + dy * close) - plan.heightAt(x + dx * closer, y + dy * closer);
    };
    const double mid = plan.heightAt(x, y);
    const auto steep = [&](double a, double b) { return std::abs(a - mid) + std::abs(b - mid); };
    const double w = edge(-1.0, 0.0), e = edge(1.0, 0.0);
    const double so = edge(0.0, -1.0), n = edge(0.0, 1.0);
    s.slopeAlongX = steep(w, e) > steep(so, n);
    s.h0 = static_cast<float>(s.slopeAlongX ? w : so);
    s.h1 = static_cast<float>(s.slopeAlongX ? e : n);
    s.peak = mid > static_cast<double>(std::max(s.h0, s.h1)) + 0.01;
    // The ends across the slope: where the roof stops along the ridge.
    const CellPos before = s.slopeAlongX ? CellPos{c.x, c.y - 1, c.level} : CellPos{c.x - 1, c.y, c.level};
    const CellPos after = s.slopeAlongX ? CellPos{c.x, c.y + 1, c.level} : CellPos{c.x + 1, c.y, c.level};
    s.gableLow = !roof->wants(before);
    s.gableHigh = !roof->wants(after);
    return s;
}

bool PitchedRoofs::coverAt(float x, float y, int fromLevel, int& level, float& z) const {
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    for (int lv = Map::kLevels - 1; lv >= std::max(1, fromLevel); --lv) {
        const CellPos c{cx, cy, lv};
        if (!map_.inBounds(c)) {
            continue;
        }
        const Entity tile = map_.buildingAt(c);
        if (tile == kNoEntity || !isRoofTile(things_.registry().get<Thing>(tile).def)) {
            continue;
        }
        const PitchedRoof* roof = roofAt(c);
        level = lv;
        const float h = roof == nullptr ? 0.0f : static_cast<float>(planOf(static_cast<size_t>(roof - roofs_.data())).heightAt(x, y));
        z = map_.heightAt(x, y, lv) + h;
        return true;
    }
    return false;
}

void PitchedRoofs::collapse(size_t index) {
    const PitchedRoof roof = roofs_[index];
    roofs_.erase(roofs_.begin() + static_cast<std::ptrdiff_t>(index));
    int fallen = 0;
    for (int y = roof.rect.minY; y < roof.rect.minY + roof.rect.sizeY; ++y) {
        for (int x = roof.rect.minX; x < roof.rect.minX + roof.rect.sizeX; ++x) {
            const CellPos c{x, y, roof.rect.level};
            if (!roof.wants(c)) {
                continue;
            }
            if (const Entity plan = construction_.siteAt(c); plan != kNoEntity && isRoofTile(things_.registry().get<Thing>(plan).def)) {
                std::string ignored;
                construction_.cancel(plan, ignored);
            }
            const Entity tile = map_.buildingAt(c);
            if (tile != kNoEntity && isRoofTile(things_.registry().get<Thing>(tile).def)) {
                things_.destroy(tile);
                ++fallen;
            }
        }
    }
    Event e;
    e.type = EventType::RoofCollapsed;
    e.cell = CellPos{roof.rect.minX + roof.rect.sizeX / 2, roof.rect.minY + roof.rect.sizeY / 2, roof.rect.level};
    e.message = "pitched roof";
    e.count = fallen;
    events_.push_back(std::move(e));
    ++collapses_;
    ++changes_;
}

void PitchedRoofs::step(int64_t now) {
    if (roofs_.empty() || now % numbers_.checkEverySteps != 0) {
        return;
    }
    const entt::registry& reg = things_.registry();
    for (size_t i = roofs_.size(); i-- > 0;) {
        PitchedRoof& roof = roofs_[i];
        int wanted = 0;
        int missing = 0;
        int built = 0;
        bool repair = true;
        for (int y = roof.rect.minY; y < roof.rect.minY + roof.rect.sizeY; ++y) {
            for (int x = roof.rect.minX; x < roof.rect.minX + roof.rect.sizeX; ++x) {
                const CellPos c{x, y, roof.rect.level};
                if (!roof.wants(c)) {
                    continue;
                }
                ++wanted;
                // A ceiling still planned under it (a roof dragged straight onto walls) is not missing: it is coming.
                const Entity plan = map_.upperFloor(c) ? kNoEntity : construction_.buildingSiteAt(c);
                const bool ceilingPlanned = (plan != kNoEntity && construction_.isUpperFloor(reg.get<Thing>(plan).def)) || construction_.deferredAt(c);
                missing += map_.upperFloor(c) || ceilingPlanned ? 0 : 1;
                const Entity tile = map_.buildingAt(c);
                built += tile != kNoEntity && isRoofTile(reg.get<Thing>(tile).def) ? 1 : 0;
                if (tile != kNoEntity && reg.all_of<NoRepair>(tile)) {
                    repair = false;
                }
            }
        }
        if (wanted == 0) {
            roofs_.erase(roofs_.begin() + static_cast<std::ptrdiff_t>(i));
            ++changes_;
            continue;
        }
        if (static_cast<float>(missing) >= numbers_.collapseShare * static_cast<float>(wanted)) {
            if (built == 0) {
                // Only ever a plan (its ceilings' plans were cancelled): nothing stood to fall, it is just dropped.
                roofs_.erase(roofs_.begin() + static_cast<std::ptrdiff_t>(i));
                ++changes_;
                continue;
            }
            collapse(i);
            continue;
        }
        roof.repair = repair;
        if (!repair) {
            continue;
        }
        // Gaps: the ceiling first (worked from under it), then the tile (worked standing on the roof).
        const PitchedRoof copy = roof;  // placing plans may touch roofs_
        for (int y = copy.rect.minY; y < copy.rect.minY + copy.rect.sizeY; ++y) {
            for (int x = copy.rect.minX; x < copy.rect.minX + copy.rect.sizeX; ++x) {
                const CellPos c{x, y, copy.rect.level};
                if (!copy.wants(c) || construction_.siteAt(c) != kNoEntity || construction_.deferredAt(c)) {
                    continue;
                }
                std::string error;
                if (!map_.upperFloor(c)) {
                    if (upperFloorDef_.valid()) {
                        const DefId stuff = construction_.stuffFits(upperFloorDef_, copy.stuff) ? copy.stuff : woodDef_;
                        construction_.placeBlueprint(upperFloorDef_, stuff, c, Rot4::North, error);
                    }
                    continue;
                }
                const Entity there = map_.buildingAt(c);
                if (there == kNoEntity) {
                    construction_.placeBlueprint(copy.def, copy.stuff, c, copy.rot, error);
                } else if (!isRoofTile(reg.get<Thing>(there).def)) {
                    forget(c);  // something else was built there
                }
            }
        }
    }
}

std::vector<PitchedRoofSaved> PitchedRoofs::state() const {
    std::vector<PitchedRoofSaved> out;
    for (const PitchedRoof& roof : roofs_) {
        PitchedRoofSaved s;
        s.id = roof.id;
        s.rect = roof.rect;
        for (const uint8_t w : roof.want) {
            s.want.push_back(w != 0 ? '1' : '0');
        }
        s.def = roof.def.valid() ? defs_.get(roof.def).defName() : std::string();
        s.stuff = roof.stuff.valid() ? defs_.get(roof.stuff).defName() : std::string();
        s.rot = static_cast<uint8_t>(roof.rot);
        s.repair = roof.repair;
        out.push_back(std::move(s));
    }
    return out;
}

bool PitchedRoofs::restore(const std::vector<PitchedRoofSaved>& saved) {
    roofs_.clear();
    nextId_ = 1;
    for (const PitchedRoofSaved& s : saved) {
        PitchedRoof roof;
        roof.id = s.id;
        roof.rect = s.rect;
        roof.def = defs_.idOf("Things", s.def);
        roof.stuff = s.stuff.empty() ? DefId{} : defs_.idOf("Things", s.stuff);
        roof.rot = static_cast<Rot4>(std::min<uint8_t>(s.rot, 3));
        roof.repair = s.repair;
        if (!isRoofTile(roof.def) || s.rect.sizeX <= 0 || s.rect.sizeY <= 0 ||
            s.want.size() != static_cast<size_t>(s.rect.sizeX) * static_cast<size_t>(s.rect.sizeY)) {
            continue;  // a def that went away: the tiles stay as plain buildings
        }
        for (const char ch : s.want) {
            roof.want.push_back(ch == '1' ? 1 : 0);
        }
        nextId_ = std::max(nextId_, roof.id + 1);
        roofs_.push_back(std::move(roof));
    }
    ++changes_;
    return true;
}

void PitchedRoofs::hashState(StateHasher& h) const {
    if (roofs_.empty() && collapses_ == 0) {
        return;  // older hashes stay
    }
    h.add(static_cast<uint64_t>(roofs_.size()));
    for (const PitchedRoof& roof : roofs_) {
        h.add(roof.id);
        h.add(roof.rect.minX);
        h.add(roof.rect.minY);
        h.add(roof.rect.sizeX);
        h.add(roof.rect.sizeY);
        h.add(roof.rect.level);
        h.add(static_cast<uint32_t>(roof.def.value));
        h.add(roof.wanted());
        h.add(roof.repair);
    }
    h.add(collapses_);
}

}  // namespace colony
