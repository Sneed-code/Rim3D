#include "ColonySim/TalkSight.h"

#include "ColonySim/Facilities.h"
#include "ColonySim/CityLife.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Genes.h"
#include "ColonySim/GearShown.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kSightWallM = 3.0f;      // a wall as tall as its level
constexpr float kSightCeilingM = 2.85f;  // the underside of a built ceiling
constexpr float kSightStepM = 0.11f;     // how closely a line of sight is felt along
constexpr float kSightStepUpM = 0.28f;   // the ground may rise this much inside a cell

}  // namespace

TalkMapSight::TalkMapSight(const Sim& sim, const StageFrame& frame, float reachM, const std::vector<Entity>& without) : frame_(frame) {
    const Map& map = sim.map();
    const Plants& plants = sim.plants();
    const int reach = static_cast<int>(std::ceil(reachM)) + 1;
    minX_ = static_cast<int>(std::floor(frame.x)) - reach;
    minY_ = static_cast<int>(std::floor(frame.y)) - reach;
    size_ = reach * 2 + 1;
    cells_.assign(static_cast<size_t>(size_) * static_cast<size_t>(size_), Cell{});
    std::vector<std::vector<int>> into(cells_.size());
    const auto slot = [&](int x, int y) { return static_cast<size_t>((y - minY_) * size_ + (x - minX_)); };
    const auto isOut = [&](Entity e) { return std::find(without.begin(), without.end(), e) != without.end(); };
    std::vector<int> platesRead;
    std::vector<Entity> measured;  // buildings that have pieces: their cells aren't boxes
    std::vector<Entity> plain;
    for (int y = minY_; y < minY_ + size_; ++y) {
        for (int x = minX_; x < minX_ + size_; ++x) {
            const CellPos c{x, y, frame.level};
            if (!map.inBounds(c)) {
                continue;
            }
            Cell& cell = cells_[slot(x, y)];
            cell.inside = true;
            cell.ground = map.heightAt(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, frame.level);
            const Roof roof = map.roof(c);
            if (roof != Roof::None) {
                cell.ceiling = cell.ground + (roof == Roof::Thick ? Map::kRockBlockM - 0.1f : kSightCeilingM);
            }
            // A raised street or a storey of the same map's ground hides nothing here: one level at a time.
            for (const int index : map.solids().platesInCell(c)) {
                const SolidPlate& plate = map.solids().plate(index);
                if (isOut(plate.building)) {
                    continue;
                }
                auto known = std::lower_bound(platesRead.begin(), platesRead.end(), index);
                if (known == platesRead.end() || *known != index) {
                    platesRead.insert(known, index);
                }
            }
            const Entity building = map.buildingAt(c);
            const uint8_t tall = map.obstacleDm(c);
            if (tall > 0 && !isOut(building)) {
                bool pieces = false;
                if (building != kNoEntity) {
                    if (std::find(measured.begin(), measured.end(), building) != measured.end()) {
                        pieces = true;
                    } else if (std::find(plain.begin(), plain.end(), building) == plain.end()) {
                        pieces = !map.solids().platesOf(building).empty();
                        (pieces ? measured : plain).push_back(building);
                    }
                }
                if (!pieces) {
                    const float high = tall < kObstacleTallDm ? 0.1f * static_cast<float>(tall) : building == kNoEntity ? map.rockHeight(c) : kSightWallM;
                    cell.top = cell.ground + high;
                }
            } else if (!map.walkable(c) && building == kNoEntity && map.passage(c) == Passage::Blocked) {
                cell.top = cell.ground + map.rockHeight(c);
            }
            // What grows there.
            if (frame.level == 0 && plants.has(c)) {
                const Def& def = sim.defs().get(plants.defAt(c));
                const float grown = 0.2f + 0.8f * plants.growth(c);
                float px = 0.0f;
                float py = 0.0f;
                Plants::stemPoint(map.index(c), x, y, px, py);
                Round leaves;
                leaves.x = px;
                leaves.y = py;
                leaves.wide = static_cast<float>(def.number("visual.crown.radius", 0.3)) * grown * 0.9f;
                const float lift = static_cast<float>(def.number("visual.crown.lift", 0.0)) * grown;
                float top = lift + static_cast<float>(def.number("visual.crown.height", 0.5)) * grown;
                const bool tree = plants.isTree(c);
                if (!tree) {
                    top = std::max(top, static_cast<float>(def.number("visual.fitHeight", 0.0)) * grown);
                }
                leaves.tall = std::max(0.05f, 0.5f * (top - lift));
                leaves.z = cell.ground + 0.5f * (top + lift);
                leaves.zMax = cell.ground + top;
                if (top > 0.45f) {  // grass hides nobody
                    rounds_.push_back(leaves);
                }
                Round trunk;
                float tallM = 0.0f;
                if (tree && plants.trunkOf(c, trunk.x, trunk.y, trunk.wide, tallM)) {
                    trunk.z = cell.ground;
                    trunk.zMax = cell.ground + std::max(tallM, lift + 0.5f);
                    rounds_.push_back(trunk);
                }
            }
        }
    }
    const auto put = [&](float lowX, float lowY, float highX, float highY, int what) {
        constexpr float kSightSkin = 0.35f;  // as thick as a lens is asked for, so that one cell's list is enough
        for (int y = std::max(minY_, static_cast<int>(std::floor(lowY - kSightSkin))); y <= std::min(minY_ + size_ - 1, static_cast<int>(std::floor(highY + kSightSkin))); ++y) {
            for (int x = std::max(minX_, static_cast<int>(std::floor(lowX - kSightSkin))); x <= std::min(minX_ + size_ - 1, static_cast<int>(std::floor(highX + kSightSkin))); ++x) {
                into[slot(x, y)].push_back(what);
            }
        }
    };
    for (const int index : platesRead) {
        const SolidPlate& plate = map.solids().plate(index);
        put(plate.minX, plate.minY, plate.maxX, plate.maxY, static_cast<int>(plates_.size()));
        plates_.push_back(plate);
        const float cx = std::clamp(0.5f * (plate.minX + plate.maxX), 0.0f, static_cast<float>(map.width()) - 0.01f);
        const float cy = std::clamp(0.5f * (plate.minY + plate.maxY), 0.0f, static_cast<float>(map.height()) - 0.01f);
        plateGround_.push_back(map.heightAt(cx, cy, frame.level));
    }
    for (size_t i = 0; i < rounds_.size(); ++i) {
        const Round& r = rounds_[i];
        put(r.x - r.wide, r.y - r.wide, r.x + r.wide, r.y + r.wide, -1 - static_cast<int>(i));
    }
    for (size_t i = 0; i < into.size(); ++i) {
        cells_[i].first = static_cast<int>(near_.size());
        cells_[i].count = static_cast<int>(into[i].size());
        near_.insert(near_.end(), into[i].begin(), into[i].end());
    }
}

const TalkMapSight::Cell* TalkMapSight::cellAt(int x, int y) const {
    if (x < minX_ || y < minY_ || x >= minX_ + size_ || y >= minY_ + size_) {
        return nullptr;
    }
    const Cell& cell = cells_[static_cast<size_t>((y - minY_) * size_ + (x - minX_))];
    return cell.inside ? &cell : nullptr;
}

bool TalkMapSight::hitsAt(float x, float y, float z, float r) const {
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    const Cell* here = cellAt(cx, cy);
    if (here == nullptr) {
        return true;  // off the map, or further off than was read
    }
    // The ground as it slopes: between the cells' middles.
    const float fx = x - 0.5f - std::floor(x - 0.5f);
    const float fy = y - 0.5f - std::floor(y - 0.5f);
    const int gx = static_cast<int>(std::floor(x - 0.5f));
    const int gy = static_cast<int>(std::floor(y - 0.5f));
    const auto groundOf = [&](int ox, int oy) {
        const Cell* c = cellAt(gx + ox, gy + oy);
        return c != nullptr ? c->ground : here->ground;
    };
    const float ground = (groundOf(0, 0) * (1.0f - fx) + groundOf(1, 0) * fx) * (1.0f - fy) + (groundOf(0, 1) * (1.0f - fx) + groundOf(1, 1) * fx) * fy;
    if (z - r < ground + (r > 0.05f ? 0.0f : -0.02f)) {
        return true;
    }
    const int lowX = static_cast<int>(std::floor(x - r));
    const int highX = static_cast<int>(std::floor(x + r));
    const int lowY = static_cast<int>(std::floor(y - r));
    const int highY = static_cast<int>(std::floor(y + r));
    for (int oy = lowY; oy <= highY; ++oy) {
        for (int ox = lowX; ox <= highX; ++ox) {
            const Cell* cell = cellAt(ox, oy);
            if (cell == nullptr || z - r < cell->top || z + r > cell->ceiling) {
                return true;
            }
        }
    }
    for (int i = 0; i < here->count; ++i) {
        const int what = near_[static_cast<size_t>(here->first + i)];
        if (what >= 0) {
            const SolidPlate& plate = plates_[static_cast<size_t>(what)];
            const float floor = plateGround_[static_cast<size_t>(what)];
            if (z + r > floor + plate.zMin && z - r < floor + plate.zMax && x + r > plate.minX && x - r < plate.maxX && y + r > plate.minY && y - r < plate.maxY &&
                solidCircleOverlaps(plate, x, y, std::max(r, 0.005f))) {
                return true;
            }
            continue;
        }
        const Round& one = rounds_[static_cast<size_t>(-1 - what)];
        const float dx = x - one.x;
        const float dy = y - one.y;
        const float wide = one.wide + r;
        if (one.tall <= 0.0f) {
            if (z - r < one.zMax && dx * dx + dy * dy < wide * wide) {
                return true;
            }
            continue;
        }
        const float tall = one.tall + r;
        const float dz = (z - one.z) / tall;
        if ((dx * dx + dy * dy) / (wide * wide) + dz * dz < 1.0f) {
            return true;
        }
    }
    return false;
}

bool TalkMapSight::blocked(const FilmVec& at, float r) const {
    const FilmVec p = frame_.toMap(at);
    return hitsAt(p.x, p.y, p.z, r);
}

bool TalkMapSight::clear(const FilmVec& a, const FilmVec& b, float r) const {
    const FilmVec from = frame_.toMap(a);
    const FilmVec to = frame_.toMap(b);
    const FilmVec d{to.x - from.x, to.y - from.y, to.z - from.z};
    const float far = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    const int steps = std::max(1, static_cast<int>(std::ceil(far / kSightStepM)));
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        if (hitsAt(from.x + d.x * t, from.y + d.y * t, from.z + d.z * t, r)) {
            return false;
        }
    }
    return true;
}

TalkBody talkBodyOf(const Sim& sim, Entity pawn, const StageFrame& frame, const std::string& key) {
    TalkBody b;
    b.key = key;
    const entt::registry& reg = sim.things().registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return b;
    }
    Position at = reg.get<Position>(pawn);
    float faceX = 1.0f;
    float faceY = 0.0f;
    if (const Posture* posture = reg.try_get<Posture>(pawn)) {
        faceX = posture->facingX;
        faceY = posture->facingY;
    }
    if (const Job* job = reg.try_get<Job>(pawn); job != nullptr && job->chair != kNoEntity && (job->type == JobType::Ingest || job->type == JobType::Recreate) && job->step + 1 == jobStepCount(job->type)) {
        b.seated = true;
    }
    if (CityPose pose; sim.cityLife().pose(pawn, pose) || sim.storyPose(pawn, pose)) {  // one of the city's or the story's, at their post
        b.fixed = true;
        b.seated = pose.seatM > 0.0f;
        at.x = pose.x;
        at.y = pose.y;
        faceX = pose.faceX;
        faceY = pose.faceY;
    }
    b.fixed = b.fixed || b.seated;
    b.height = sim.bodyHeightM(pawn);
    if (const PawnLooks* looks = reg.try_get<PawnLooks>(pawn)) {
        b.girth = (1.0f + 0.3f * std::clamp(looks->weight, -0.3f, 1.0f)) * (looks->body == BodyType::Hulk ? 1.3f : looks->body == BodyType::Fat ? 1.2f : 1.0f);
        if (const Def* lineage = sim.defs().find("Lineages", looks->lineage)) {
            const ExtraGenes* extra = reg.try_get<ExtraGenes>(pawn);
            b.wings = lineageHasWings(sim.defs(), *lineage) || (extra != nullptr && ownWings(sim.defs(), *extra));
            b.tail = lineageGeneWith(sim.defs(), *lineage, "visual.kin") != nullptr || lineageGeneWith(sim.defs(), *lineage, "visual.catParts") != nullptr ||
                     lineageGeneWith(sim.defs(), *lineage, "visual.tail") != nullptr;
            b.horns = lineageGeneWith(sim.defs(), *lineage, "visual.horns") != nullptr;
        }
    }
    const float far = std::sqrt(faceX * faceX + faceY * faceY);
    faceX = far > 1.0e-4f ? faceX / far : 1.0f;
    faceY = far > 1.0e-4f ? faceY / far : 0.0f;
    b.feet = frame.toStage(at.x, at.y, sim.map().heightAt(at.x, at.y, at.level));
    const FilmVec ahead = frame.toStage(frame.x + faceX, frame.y + faceY, frame.z);
    b.toX = ahead.x;
    b.toY = ahead.y;
    poseTalkBody(b);
    return b;
}

std::vector<TalkBody> talkBystanders(const Sim& sim, const StageFrame& frame, const std::vector<Entity>& cast, float reachM) {
    std::vector<TalkBody> out;
    const entt::registry& reg = sim.things().registry();
    std::vector<Entity> near;
    for (const auto [pawn, mover, pos] : reg.view<const Mover, const Position>().each()) {
        (void)mover;
        if (pos.level == frame.level && std::fabs(pos.x - frame.x) < reachM && std::fabs(pos.y - frame.y) < reachM && std::find(cast.begin(), cast.end(), pawn) == cast.end()) {
            near.push_back(pawn);
        }
    }
    std::sort(near.begin(), near.end());
    for (const Entity pawn : near) {
        TalkBody b = talkBodyOf(sim, pawn, frame, "");
        b.fixed = true;
        out.push_back(std::move(b));
    }
    return out;
}

}  // namespace colony
