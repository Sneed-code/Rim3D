#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <queue>
#include <string>
#include <utility>
#include <vector>

#include "TribalVillage.h"

namespace {

using namespace colony::tribalvillage;

bool tvIsWaterPos(const VillageSpec& spec, double wx, double wy) {
    switch (spec.waterEdge_) {
        case WaterEdge::North:
            return wy >= static_cast<double>(spec.siteDepth_ - kWaterStripDepth);
        case WaterEdge::South:
            return wy < static_cast<double>(kWaterStripDepth);
        case WaterEdge::East:
            return wx >= static_cast<double>(spec.siteWidth_ - kWaterStripDepth);
        case WaterEdge::West:
            return wx < static_cast<double>(kWaterStripDepth);
        case WaterEdge::None:
        default:
            return false;
    }
}

bool tvIsBlockingCellPart(Part part) {
    // Doors and Gates are walkable openings; all walls, corners, railings, palisades, fences,
    // posts, fire pits, furniture, and totems block walking through that cell.
    return part != Part::Door && part != Part::Gate;
}

bool tvIsFoliagePart(Part part) {
    return part == Part::PalmTrunk || part == Part::PalmCanopy || part == Part::Crop || part == Part::Shrub;
}

void tvAssertStructuralInvariants(const Village& v) {
    const int sw = v.spec_.siteWidth_;
    const int sd = v.spec_.siteDepth_;
    const int totalCells = sw * sd;

    // 1. No two Layer::Cell pieces share a (cellX, cellY, level); every building & piece inside site;
    //    parent/support indices strictly < self; nothing in water except Water, CanoeLanding,
    //    over-water stilt FamilyHuts (deckZ >= 1.25), and pilings/stilts.
    std::vector<uint8_t> cellUsed(static_cast<std::size_t>(2 * totalCells), 0);
    std::vector<uint8_t> blockedL0(static_cast<std::size_t>(totalCells), 0);

    for (int gy = 0; gy < sd; ++gy) {
        for (int gx = 0; gx < sw; ++gx) {
            if (tvIsWaterPos(v.spec_, static_cast<double>(gx) + 0.5, static_cast<double>(gy) + 0.5)) {
                blockedL0[static_cast<std::size_t>(gy * sw + gx)] = 1;
            }
        }
    }

    // First pass over Floor bridges (decks/pier ramps/steps over water unblock water cells for walking)
    for (std::size_t bi = 0; bi < v.buildings_.size(); ++bi) {
        const Building& b = v.buildings_[bi];
        for (std::size_t pi = 0; pi < b.pieces_.size(); ++pi) {
            const Piece& p = b.pieces_[pi];
            if (p.layer_ == Layer::Floor && p.level_ == 0 &&
                (p.part_ == Part::Deck || p.part_ == Part::PierRamp || p.part_ == Part::Steps)) {
                const int cx = static_cast<int>(std::floor(p.position_.x_));
                const int cy = static_cast<int>(std::floor(p.position_.y_));
                if (cx >= 0 && cx < sw && cy >= 0 && cy < sd) {
                    blockedL0[static_cast<std::size_t>(cy * sw + cx)] = 0;
                }
            }
        }
    }

    int globalIdx = 0;
    int doorCount = 0;
    int waterHutCount = 0;
    int timberCount = 0;
    int ridgeCapCount = 0;
    std::vector<std::pair<int, int>> doorCells;

    for (std::size_t bi = 0; bi < v.buildings_.size(); ++bi) {
        const Building& b = v.buildings_[bi];
        assert(b.originX_ >= -1e-6 && b.originY_ >= -1e-6);
        assert(b.originX_ + b.width_ <= static_cast<double>(sw) + 1e-6);
        assert(b.originY_ + b.depth_ <= static_cast<double>(sd) + 1e-6);

        const bool isOverWaterHut =
            (b.kind_ == BuildingKind::FamilyHut) && (b.deckZ_ >= 1.25) &&
            tvIsWaterPos(v.spec_, b.originX_ + b.width_ * 0.5, b.originY_ + b.depth_ * 0.5);
        if (isOverWaterHut) {
            ++waterHutCount;
        }

        for (std::size_t pi = 0; pi < b.pieces_.size(); ++pi, ++globalIdx) {
            const Piece& p = b.pieces_[pi];

            // Coordinates strictly inside site
            assert(p.position_.x_ >= 0.0 && p.position_.x_ <= static_cast<double>(sw));
            assert(p.position_.y_ >= 0.0 && p.position_.y_ <= static_cast<double>(sd));

            // Quarter turns for all structures; whole degrees 0..359 allowed for foliage only
            if (tvIsFoliagePart(p.part_)) {
                assert(p.yaw_ >= 0 && p.yaw_ < 360);
            } else {
                assert(p.yaw_ == 0 || p.yaw_ == 90 || p.yaw_ == 180 || p.yaw_ == 270);
            }
            assert(p.hp_ == p.maxHp_ && p.maxHp_ > 0);

            if (p.material_ == Material::Timber) {
                ++timberCount;
            }
            if (p.part_ == Part::RidgeCap) {
                ++ridgeCapCount;
            }
            // CarvedWood is reserved strictly for carved decorative/ceremonial parts (Pass 2 rule)
            if (p.material_ == Material::CarvedWood) {
                const bool carvedAllowed = (p.part_ == Part::PostCarved) || (p.part_ == Part::EaveFascia) ||
                                           (p.part_ == Part::GableFinial) || (p.part_ == Part::Totem) ||
                                           (p.part_ == Part::Door) || (p.part_ == Part::ShrineAltar);
                assert(carvedAllowed);
            }

            // Dependency indices strictly precede child
            assert(p.parent_ < globalIdx);
            assert(p.otherSupport_ < globalIdx);
            assert(p.thirdSupport_ < globalIdx);
            assert(p.fourthSupport_ < globalIdx);

            // Nothing in the water except Water surface, CanoeLanding, over-water stilt huts, and pilings/stilts
            if (tvIsWaterPos(v.spec_, p.position_.x_, p.position_.y_)) {
                const bool allowedInWater = (b.kind_ == BuildingKind::Water) ||
                                            (b.kind_ == BuildingKind::CanoeLanding) ||
                                            isOverWaterHut ||
                                            (p.part_ == Part::Piling) ||
                                            (p.part_ == Part::Post);
                assert(allowedInWater);
            }

            const int cx = static_cast<int>(std::floor(p.position_.x_));
            const int cy = static_cast<int>(std::floor(p.position_.y_));
            assert(cx >= 0 && cx < sw && cy >= 0 && cy < sd);

            if (p.layer_ == Layer::Cell) {
                assert(p.level_ >= 0 && p.level_ <= 1);
                const std::size_t slot = static_cast<std::size_t>(p.level_ * totalCells + cy * sw + cx);
                assert(cellUsed[slot] == 0);
                cellUsed[slot] = 1;

                if (p.level_ == 0 && tvIsBlockingCellPart(p.part_)) {
                    blockedL0[static_cast<std::size_t>(cy * sw + cx)] = 1;
                }
                if (p.part_ == Part::Door || p.part_ == Part::Gate) {
                    doorCells.push_back(std::make_pair(cx, cy));
                    if (p.part_ == Part::Door) {
                        ++doorCount;
                    }
                }
            }
        }
    }

    assert(doorCount >= 2);
    assert(timberCount > 10);
    assert(ridgeCapCount >= 2);
    assert(globalIdx == totalPieceCount(v));
    if (v.spec_.waterEdge_ != WaterEdge::None) {
        assert(waterHutCount >= 1 && waterHutCount <= 3);
    }

    // 2. Every door and gate reachable from the plaza trader spot over walkable level-0 cells
    const int startIdx = v.traderY_ * sw + v.traderX_;
    assert(v.traderX_ >= 0 && v.traderX_ < sw && v.traderY_ >= 0 && v.traderY_ < sd);
    assert(blockedL0[static_cast<std::size_t>(startIdx)] == 0);

    std::vector<uint8_t> reachable(static_cast<std::size_t>(totalCells), 0);
    std::queue<int> q;
    reachable[static_cast<std::size_t>(startIdx)] = 1;
    q.push(startIdx);

    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};

    while (!q.empty()) {
        const int cur = q.front();
        q.pop();
        const int cx = cur % sw;
        const int cy = cur / sw;
        for (int dir = 0; dir < 4; ++dir) {
            const int nx = cx + kDx[dir];
            const int ny = cy + kDy[dir];
            if (nx < 0 || nx >= sw || ny < 0 || ny >= sd) {
                continue;
            }
            const int nIdx = ny * sw + nx;
            if (reachable[static_cast<std::size_t>(nIdx)] != 0 || blockedL0[static_cast<std::size_t>(nIdx)] != 0) {
                continue;
            }
            reachable[static_cast<std::size_t>(nIdx)] = 1;
            q.push(nIdx);
        }
    }

    for (std::size_t di = 0; di < doorCells.size(); ++di) {
        const int dIdx = doorCells[di].second * sw + doorCells[di].first;
        assert(reachable[static_cast<std::size_t>(dIdx)] == 1);
    }

    for (std::size_t bi = 0; bi < v.buildings_.size(); ++bi) {
        const Building& b = v.buildings_[bi];
        if (b.doorApproachX_ >= 0 && b.doorApproachY_ >= 0) {
            const int aIdx = b.doorApproachY_ * sw + b.doorApproachX_;
            assert(reachable[static_cast<std::size_t>(aIdx)] == 1);
        }
    }

    // 3. Bed count fits population
    assert(countBeds(v) >= v.spec_.population_);
}

void tvTestDeterminism() {
    VillageSpec spec{};
    spec.seed_ = 123456789ULL;
    spec.clan_ = ClanKind::Fierce;
    spec.population_ = 18;
    spec.waterEdge_ = WaterEdge::North;
    spec.slopeX_ = 0.015;
    spec.slopeY_ = -0.010;

    const Village v1 = generate(spec);
    const Village v2 = generate(spec);
    assert(toJson(v1) == toJson(v2));
    assert(totalPieceCount(v1) == totalPieceCount(v2));
    assert(totalPieceCount(v1) > 100);

    VillageSpec specDiff = spec;
    specDiff.seed_ = 987654321ULL;
    const Village v3 = generate(specDiff);
    assert(toJson(v1) != toJson(v3));
}

void tvTestAllConfigurations() {
    static constexpr ClanKind kClans[3] = {ClanKind::Gentle, ClanKind::Fierce, ClanKind::Savage};
    static constexpr WaterEdge kWaters[5] = {
        WaterEdge::None, WaterEdge::North, WaterEdge::South, WaterEdge::East, WaterEdge::West};
    static constexpr int kPops[4] = {8, 14, 22, 30};

    uint64_t seedCounter = 1001ULL;
    for (int ci = 0; ci < 3; ++ci) {
        for (int wi = 0; wi < 5; ++wi) {
            for (int pi = 0; pi < 4; ++pi) {
                VillageSpec spec{};
                spec.seed_ = seedCounter++;
                spec.clan_ = kClans[ci];
                spec.population_ = kPops[pi];
                spec.waterEdge_ = kWaters[wi];
                spec.siteWidth_ = 44;
                spec.siteDepth_ = 44;
                if ((seedCounter % 3) == 0) {
                    spec.slopeX_ = 0.02;
                    spec.slopeY_ = -0.015;
                }
                const Village v = generate(spec);
                tvAssertStructuralInvariants(v);
            }
        }
    }
}

void tvTestLarge56x56Pop30() {
    static constexpr ClanKind kClans[3] = {ClanKind::Gentle, ClanKind::Fierce, ClanKind::Savage};
    static constexpr WaterEdge kWaters[3] = {WaterEdge::None, WaterEdge::South, WaterEdge::East};

    uint64_t seedCounter = 5601ULL;
    for (int ci = 0; ci < 3; ++ci) {
        for (int wi = 0; wi < 3; ++wi) {
            VillageSpec spec{};
            spec.seed_ = seedCounter++;
            spec.clan_ = kClans[ci];
            spec.population_ = 30;
            spec.waterEdge_ = kWaters[wi];
            spec.siteWidth_ = 56;
            spec.siteDepth_ = 56;
            const Village v = generate(spec);
            tvAssertStructuralInvariants(v);
            assert(countBeds(v) >= 30);
            assert(v.buildings_.size() >= 18);
        }
    }
}

void tvTestPostCollapseAndDamageSaveRestore() {
    VillageSpec spec{};
    spec.seed_ = 7777ULL;
    spec.clan_ = ClanKind::Gentle;
    spec.population_ = 16;
    spec.waterEdge_ = WaterEdge::South;

    Village v = generate(spec);
    const int total = totalPieceCount(v);
    assert(total > 100);

    int postGlobalIdx = -1;
    int targetBldgIdx = -1;
    int cursor = 0;
    for (std::size_t bi = 0; bi < v.buildings_.size(); ++bi) {
        const Building& b = v.buildings_[bi];
        const bool isStiltHouse =
            (b.kind_ == BuildingKind::FamilyHut || b.kind_ == BuildingKind::Longhouse) && b.deckZ_ > 0.5;
        for (std::size_t pi = 0; pi < b.pieces_.size(); ++pi, ++cursor) {
            if (isStiltHouse && postGlobalIdx < 0 && b.pieces_[pi].part_ == Part::Post &&
                b.pieces_[pi].layer_ == Layer::Substructure) {
                postGlobalIdx = cursor;
                targetBldgIdx = static_cast<int>(bi);
            }
        }
    }
    assert(postGlobalIdx >= 0 && targetBldgIdx >= 0);

    const std::vector<int> partialBroken = hit(v, postGlobalIdx, 20);
    assert(partialBroken.empty());

    const std::vector<int> broken = hit(v, postGlobalIdx, 500);
    assert(broken.size() >= 4);

    bool roofCollapsed = false;
    const Building& tb = v.buildings_[static_cast<std::size_t>(targetBldgIdx)];
    for (std::size_t pi = 0; pi < tb.pieces_.size(); ++pi) {
        if (tb.pieces_[pi].layer_ == Layer::Roof && tb.pieces_[pi].hp_ == 0) {
            roofCollapsed = true;
            break;
        }
    }
    assert(roofCollapsed);

    int partialIdx = -1;
    cursor = 0;
    for (std::size_t bi = 0; bi < v.buildings_.size() && partialIdx < 0; ++bi) {
        if (static_cast<int>(bi) == targetBldgIdx) {
            cursor += static_cast<int>(v.buildings_[bi].pieces_.size());
            continue;
        }
        for (std::size_t pi = 0; pi < v.buildings_[bi].pieces_.size(); ++pi, ++cursor) {
            if (v.buildings_[bi].pieces_[pi].hp_ > 30 && v.buildings_[bi].pieces_[pi].maxHp_ < 1000) {
                partialIdx = cursor;
                break;
            }
        }
    }
    assert(partialIdx >= 0);
    const std::vector<int> noBreak = hit(v, partialIdx, 15);
    assert(noBreak.empty());

    const Save saved = save(v);
    assert(!saved.damage_.empty());
    assert(static_cast<int>(saved.damage_.size()) < total);
    for (std::size_t i = 1; i < saved.damage_.size(); ++i) {
        assert(saved.damage_[i].index_ > saved.damage_[i - 1].index_);
    }

    Village restored{};
    assert(restore(saved, restored));
    assert(toJson(v) == toJson(restored));

    Save badIdx = saved;
    badIdx.damage_.push_back(Damage{total + 5, 0});
    Village guard = restored;
    assert(!restore(badIdx, guard));
    assert(toJson(guard) == toJson(restored));

    Save unsorted = saved;
    if (unsorted.damage_.size() >= 2) {
        const Damage tmp = unsorted.damage_[0];
        unsorted.damage_[0] = unsorted.damage_[1];
        unsorted.damage_[1] = tmp;
        assert(!restore(unsorted, guard));
    }
}

void tvTestFireAndJson() {
    const Village v = generate(42ULL, ClanKind::Savage, 20, WaterEdge::East);

    int thatchIdx = -1;
    int firePitIdx = -1;
    int cursor = 0;
    for (std::size_t bi = 0; bi < v.buildings_.size(); ++bi) {
        const auto& pieces = v.buildings_[bi].pieces_;
        for (std::size_t pi = 0; pi < pieces.size(); ++pi, ++cursor) {
            if (thatchIdx < 0 && pieces[pi].material_ == Material::Thatch) {
                thatchIdx = cursor;
                assert(flammability(pieces[pi]) > 1.5);
            }
            if (firePitIdx < 0 && pieces[pi].part_ == Part::FirePit) {
                firePitIdx = cursor;
                assert(flammability(pieces[pi]) == 0.0);
            }
        }
    }
    assert(thatchIdx >= 0);
    assert(firePitIdx >= 0);

    const std::vector<int> targets = fireTargets(v, thatchIdx);
    assert(!targets.empty());
    assert(fireTargets(v, firePitIdx).empty());

    const std::string js = toJson(v);
    assert(js.rfind("{\"buildings\":[", 0) == 0);
    assert(js.find("nan") == std::string::npos);
    assert(js.find("inf") == std::string::npos);
    assert(js.find("\"mesh\":\"TV_") != std::string::npos);
    assert(js.find("\"material\":\"TV_Timber\"") != std::string::npos);

    int braceDepth = 0;
    int bracketDepth = 0;
    for (std::size_t i = 0; i < js.size(); ++i) {
        if (js[i] == '{') {
            ++braceDepth;
        } else if (js[i] == '}') {
            --braceDepth;
            assert(braceDepth >= 0);
        } else if (js[i] == '[') {
            ++bracketDepth;
        } else if (js[i] == ']') {
            --bracketDepth;
            assert(bracketDepth >= 0);
        }
    }
    assert(braceDepth == 0 && bracketDepth == 0);
}

}  // namespace

int main() {
    tvTestDeterminism();
    tvTestAllConfigurations();
    tvTestLarge56x56Pop30();
    tvTestPostCollapseAndDamageSaveRestore();
    tvTestFireAndJson();
    std::printf("All TribalVillage tests passed.\n");
    return 0;
}
