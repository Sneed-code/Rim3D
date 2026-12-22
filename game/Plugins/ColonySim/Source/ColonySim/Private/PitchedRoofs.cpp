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
    upperFloorDef_ = defs.idOf("Things", "UpperFloor");
    woodDef_ = defs.idOf("Things", "WoodLog");
}

bool PitchedRoofs::isRoofTile(DefId def) const {
    return def.valid() && def.value < tileStyle_.size() && tileStyle_[def.value] != 0;
}

RoofStyle PitchedRoofs::styleOf(DefId def) const {
    return isRoofTile(def) && tileStyle_[def.value] == 2 ? RoofStyle::Shed : RoofStyle::Gable;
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

PitchedRoofShape PitchedRoofs::shapeAt(CellPos c) const {
    const PitchedRoof* roof = roofAt(c);
    return roof != nullptr ? shapeOf(*roof, c) : PitchedRoofShape{};
}

PitchedRoofShape PitchedRoofs::shapeOf(const PitchedRoof& roof, CellPos c) const {
    PitchedRoofShape s;
    s.valid = true;
    s.style = styleOf(roof.def);
    const CellRect& r = roof.rect;
    if (s.style == RoofStyle::Shed) {
        // A lean-to slopes along its turn: up towards the side it faces (North is +y).
        s.slopeAlongX = roof.rot == Rot4::East || roof.rot == Rot4::West;
        const int width = s.slopeAlongX ? r.sizeX : r.sizeY;
        const int at = s.slopeAlongX ? c.x - r.minX : c.y - r.minY;
        s.rise = std::min(numbers_.maxRiseM, static_cast<float>(width) * std::tan(numbers_.shedPitchDeg * kPitchedRoofPi / 180.0f));
        const bool upHigh = roof.rot == Rot4::North || roof.rot == Rot4::East;
        const auto h = [&](int u) {
            const float share = static_cast<float>(u) / static_cast<float>(width);
            return s.rise * (upHigh ? share : 1.0f - share);
        };
        s.h0 = h(at);
        s.h1 = h(at + 1);
    } else {
        // A gable: the slopes rise across the shorter side to a ridge along the longer one.
        s.slopeAlongX = r.sizeX <= r.sizeY;
        const int width = s.slopeAlongX ? r.sizeX : r.sizeY;
        const int at = s.slopeAlongX ? c.x - r.minX : c.y - r.minY;
        const float half = static_cast<float>(width) * 0.5f;
        s.rise = std::min(numbers_.maxRiseM, half * std::tan(numbers_.gablePitchDeg * kPitchedRoofPi / 180.0f));
        const auto h = [&](int u) { return s.rise * (1.0f - std::abs(static_cast<float>(u) - half) / half); };
        s.h0 = h(at);
        s.h1 = h(at + 1);
        s.peak = (width % 2) == 1 && at == width / 2;
    }
    // The ends across the slope: where the roof stops along the ridge.
    const int along = s.slopeAlongX ? c.y : c.x;
    const int first = s.slopeAlongX ? r.minY : r.minX;
    const int count = s.slopeAlongX ? r.sizeY : r.sizeX;
    const CellPos before = s.slopeAlongX ? CellPos{c.x, c.y - 1, c.level} : CellPos{c.x - 1, c.y, c.level};
    const CellPos after = s.slopeAlongX ? CellPos{c.x, c.y + 1, c.level} : CellPos{c.x + 1, c.y, c.level};
    s.gableLow = along == first || !roof.wants(before);
    s.gableHigh = along == first + count - 1 || !roof.wants(after);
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
        const PitchedRoofShape s = shapeAt(c);
        const float u = s.slopeAlongX ? x - static_cast<float>(cx) : y - static_cast<float>(cy);
        level = lv;
        float h = s.h0 + (s.h1 - s.h0) * u;
        if (s.peak) {
            h = s.h0 + (s.rise - s.h0) * (1.0f - std::abs(2.0f * u - 1.0f));
        }
        z = map_.heightAt(x, y, lv) + (s.valid ? h : 0.0f);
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
                const bool ceilingPlanned = plan != kNoEntity && reg.get<Thing>(plan).def == upperFloorDef_;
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
                if (!copy.wants(c) || construction_.siteAt(c) != kNoEntity) {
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
