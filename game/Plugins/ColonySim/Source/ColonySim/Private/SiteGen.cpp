// The layouts of places to explore (docs/design/explore-sites.md). Each kind draws its rooms on a grid, then the same code
// furnishes them from the kind's def, sets the traps and picks the spots for loot, guards and clues, turns or mirrors the
// whole plan, and checks that all of it can be walked to.
#include "ColonySim/SiteGen.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>

namespace colony {

namespace {

constexpr int kSiteGenMargin = 3;   // cells of open land kept round every plan
constexpr int kSiteGenTries = 60;   // plans drawn before giving up on a sound one
constexpr int kSiteGenStepX[4] = {0, 1, 0, -1};  // by Rot4: north, east, south, west
constexpr int kSiteGenStepY[4] = {1, 0, -1, 0};

Rot4 siteGenTurn(Rot4 r, int quarters) { return static_cast<Rot4>((static_cast<int>(r) + quarters) & 3); }

class SiteDrawing {
public:
    SiteDrawing(const DefDatabase& defs, const Def& kind, uint64_t seed, const SitePlanWants& wants)
        : defs_(defs), kind_(kind), seed_(seed), wants_(wants), rng_(seed ^ 0x736974656765ULL) {}

    bool draw(SitePlan& out) {
        plan_ = SitePlan{};
        plan_.kind = kind_.defName();
        const std::string layout = kind_.text("layout");
        bool drawn = false;
        if (layout == "Bunker") {
            drawn = drawBunker();
        } else if (layout == "Lab") {
            drawn = drawLab();
        } else if (layout == "Ship") {
            drawn = drawShip();
        } else if (layout == "Temple") {
            drawn = drawTemple();
        }
        if (!drawn) {
            return false;
        }
        materials();
        measure();
        if (plan_.rooms.empty()) {
            return false;
        }
        if (!showUses()) {
            return false;  // drawn again
        }
        for (size_t i = 0; i < plan_.rooms.size(); ++i) {
            furnish(i, false);
        }
        outsideProps();
        spots();
        traps();
        // The "late" things: by numbers of their own, so that a line added to the data leaves the rest of a plan as it was.
        const Rng main = rng_;
        rng_ = Rng(splitMix64(seed_ ^ 0x6C617465ULL));
        for (size_t i = 0; i < plan_.rooms.size(); ++i) {
            if (plan_.rooms[i].mirrorOf < 0) {
                furnish(i, true);
            }
        }
        rng_ = main;
        turn();
        std::string why;
        if (!sitePlanSound(plan_, why)) {
            return false;
        }
        ageProps();
        lamps();
        out = std::move(plan_);
        return true;
    }

private:
    const DefDatabase& defs_;
    const Def& kind_;
    uint64_t seed_;
    const SitePlanWants& wants_;
    Rng rng_;
    SitePlan plan_;
    std::vector<uint8_t> taken_;  // by cell: 1 a prop that blocks, 2 a trap, 4 kept free (a clue, loot, a post)
    std::vector<int> steps_;      // walking distance from the entrance, -1 where none

    size_t idx(int x, int y) const { return static_cast<size_t>(y * plan_.width + x); }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < plan_.width && y < plan_.height; }
    int roll(int lo, int hi) { return hi <= lo ? lo : lo + static_cast<int>(rng_.below(static_cast<uint32_t>(hi - lo + 1))); }
    bool chance(double p) { return static_cast<double>(rng_.unit()) < p; }

    void sheet(int w, int h) {
        plan_.width = w;
        plan_.height = h;
        plan_.cells.assign(static_cast<size_t>(w * h), SiteCell::Outside);
        taken_.assign(static_cast<size_t>(w * h), 0);
    }
    void set(int x, int y, SiteCell c) {
        if (inside(x, y)) {
            plan_.cells[idx(x, y)] = c;
        }
    }
    void fill(int x0, int y0, int x1, int y1, SiteCell c) {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                set(x, y, c);
            }
        }
    }
    int room(int x0, int y0, int x1, int y1, const std::string& role, Rot4 inward) {
        fill(x0, y0, x1, y1, SiteCell::Floor);
        SiteRoom r;
        r.rect = CellRect{x0, y0, x1 - x0 + 1, y1 - y0 + 1, 0};
        r.role = role;
        r.inward = inward;
        plan_.rooms.push_back(r);
        return static_cast<int>(plan_.rooms.size()) - 1;
    }

    // What a quest wants used goes in before anything else: against a wall of its room, the floor before it kept clear.
    bool showUses() {
        for (const SitePlanWants::Use& use : wants_.uses) {
            struct Spot {
                CellPos cell;
                Rot4 rot;
                Fit fit;
                CellRect clear;
            };
            std::vector<Spot> spots;
            for (const SiteRoom& r : plan_.rooms) {
                for (int t = 0; t < 4 && r.role == use.room; ++t) {
                    const Rot4 rot = static_cast<Rot4>(t);
                    const Fit f = sizeOf(use.thing, rot);
                    for (int y = r.rect.minY; y + f.sizeY <= r.rect.minY + r.rect.sizeY; ++y) {
                        for (int x = r.rect.minX; x + f.sizeX <= r.rect.minX + r.rect.sizeX; ++x) {
                            const int fx = kSiteGenStepX[t];
                            const int fy = kSiteGenStepY[t];
                            const CellRect clear{fx > 0 ? x + f.sizeX : fx < 0 ? x - kSiteUseClear : x, fy > 0 ? y + f.sizeY : fy < 0 ? y - kSiteUseClear : y,
                                                 fx != 0 ? kSiteUseClear : f.sizeX, fy != 0 ? kSiteUseClear : f.sizeY, 0};
                            if (fits(x, y, f) && backed(x, y, f, rot) && allFloor(clear)) {
                                spots.push_back(Spot{CellPos{x, y, 0}, rot, f, clear});
                            }
                        }
                    }
                }
            }
            shuffle(spots);
            // Room beside it for whoever watches (a scene's camera, docs/design/scenes.md): first the places with open floor
            // to its left, where such a thing is made to be looked at from.
            std::stable_partition(spots.begin(), spots.end(), [&](const Spot& s) {
                const int fx = kSiteGenStepX[static_cast<int>(s.rot)];
                const int fy = kSiteGenStepY[static_cast<int>(s.rot)];
                const int leftX = fy;
                const int leftY = -fx;
                for (int side = 1; side <= kSiteUseClear; ++side) {
                    const int x = leftX > 0 ? s.cell.x + s.fit.sizeX - 1 + side : leftX < 0 ? s.cell.x - side : fx > 0 ? s.cell.x + s.fit.sizeX - 1 : s.cell.x;
                    const int y = leftY > 0 ? s.cell.y + s.fit.sizeY - 1 + side : leftY < 0 ? s.cell.y - side : fy > 0 ? s.cell.y + s.fit.sizeY - 1 : s.cell.y;
                    if (plan_.at(x, y) != SiteCell::Floor) {
                        return false;
                    }
                }
                return true;
            });
            bool stands = false;
            for (const Spot& spot : spots) {
                SiteProp p;
                p.def = use.thing;
                p.use = use.id;
                p.cell = spot.cell;
                p.rot = spot.rot;
                p.sizeX = spot.fit.sizeX;
                p.sizeY = spot.fit.sizeY;
                if (put(p)) {
                    take(spot.clear.minX, spot.clear.minY, Fit{spot.clear.sizeX, spot.clear.sizeY}, 4, true);
                    stands = true;
                    break;
                }
            }
            if (!stands) {
                return false;
            }
        }
        return true;
    }

    bool allFloor(const CellRect& r) const {
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                if (plan_.at(x, y) != SiteCell::Floor || taken_[idx(x, y)] != 0) {
                    return false;
                }
            }
        }
        return true;
    }

    // Splits lo..hi into rooms of at least `least` cells with one-cell walls between them.
    std::vector<std::pair<int, int>> split(int lo, int hi, int least, int most) {
        std::vector<std::pair<int, int>> out;
        int at = lo;
        while (at <= hi) {
            const int left = hi - at + 1;
            int size = roll(least, most);
            if (left - size - 1 < least) {
                size = left <= most + 2 || left < 2 * least + 1 ? left : (left - 1) / 2;
            }
            out.emplace_back(at, at + size - 1);
            at += size + 1;
        }
        return out;
    }

    // Side rooms' roles: every "must" one, then the "may" ones in a random order, over again if there are more rooms.
    std::vector<std::string> roles(size_t count) {
        std::vector<std::string> all;
        for (const SitePlanWants::Use& use : wants_.uses) {
            if (std::find(all.begin(), all.end(), use.room) == all.end()) {
                all.push_back(use.room);
            }
        }
        for (size_t i = 0; i < kind_.count("sideRooms.must"); ++i) {
            all.push_back(kind_.textAt("sideRooms.must", i));
        }
        std::vector<std::string> may;
        for (size_t i = 0; i < kind_.count("sideRooms.may"); ++i) {
            may.push_back(kind_.textAt("sideRooms.may", i));
        }
        if (!wants_.uses.empty() && all.size() > count) {
            return {};  // too small to have what the quest wants as well: drawn again
        }
        while (all.size() < count && !may.empty()) {
            shuffle(may);
            all.insert(all.end(), may.begin(), may.end());
        }
        all.resize(count, all.empty() ? std::string("stores") : all.front());
        shuffle(all);
        return all;
    }
    template <typename T>
    void shuffle(std::vector<T>& v) {
        for (size_t i = v.size(); i > 1; --i) {
            std::swap(v[i - 1], v[rng_.below(static_cast<uint32_t>(i))]);
        }
    }

    // ---- The four layouts ---------------------------------------------------------------------------------------

    // Thick walls, a blast door and an airlock, one corridor with rooms off both sides, the vault at its far end.
    bool drawBunker() {
        const int m = kSiteGenMargin;
        const int w = roll(28, 38);
        const int corridor = roll(2, 3);
        const int up = roll(4, 6);
        const int down = roll(4, 6);
        const int h = 2 + down + 1 + corridor + 1 + up + 2;
        sheet(w + 2 * m, h + 2 * m);
        const int x0 = m;
        const int x1 = m + w - 1;
        const int y0 = m;
        const int y1 = m + h - 1;
        fill(x0, y0, x1, y1, SiteCell::Wall);
        const int cy0 = y0 + 2 + down + 1;
        const int cy1 = cy0 + corridor - 1;
        const int door = roll(cy0, cy1);
        const int vault = roll(6, 8);
        const int vx0 = x1 - 1 - vault;
        // The way in: a gap in the outer skin, a door behind it, an airlock and a second door.
        set(x0, door, SiteCell::Gap);
        set(x0 + 1, door, SiteCell::Door);
        room(x0 + 2, cy0, x0 + 4, cy1, "airlock", Rot4::East);
        set(x0 + 5, roll(cy0, cy1), SiteCell::Door);
        plan_.entrance = CellPos{x0 - 1, door, 0};
        plan_.entranceSide = Rot4::West;
        room(x0 + 6, cy0, vx0 - 2, cy1, "corridor", Rot4::East);
        // The far end: one vault across it, or a command room with the vault behind it.
        if (chance(0.5)) {
            room(vx0, y0 + 2, x1 - 2, y1 - 2, "vault", Rot4::East);
            set(vx0 - 1, roll(cy0, cy1), SiteCell::Door);
        } else {
            const bool above = chance(0.5);
            const int wallAt = above ? cy1 + 1 : cy0 - 1;
            const int a = above ? room(vx0, y0 + 2, x1 - 2, wallAt - 1, "command", Rot4::East)
                                : room(vx0, wallAt + 1, x1 - 2, y1 - 2, "command", Rot4::East);
            (void)a;
            if (above) {
                room(vx0, wallAt + 1, x1 - 2, y1 - 2, "vault", Rot4::North);
            } else {
                room(vx0, y0 + 2, x1 - 2, wallAt - 1, "vault", Rot4::South);
            }
            set(vx0 - 1, roll(cy0, cy1), SiteCell::Door);
            set(roll(vx0 + 1, x1 - 3), wallAt, SiteCell::Door);
        }
        const auto top = split(x0 + 2, vx0 - 2, 5, 8);
        const auto bottom = split(x0 + 2, vx0 - 2, 5, 8);
        const std::vector<std::string> kinds = roles(top.size() + bottom.size());
        if (kinds.empty()) {
            return false;
        }
        size_t next = 0;
        std::vector<CellRect> outer;  // rooms with an outside wall a breach can open
        for (int side = 0; side < 2; ++side) {
            for (const auto& [a, b] : side == 0 ? top : bottom) {
                const int ry0 = side == 0 ? cy1 + 2 : y0 + 2;
                const int ry1 = side == 0 ? y1 - 2 : cy0 - 2;
                room(a, ry0, b, ry1, kinds[next++], side == 0 ? Rot4::North : Rot4::South);
                // Doors onto the corridor, not the airlock.
                set(roll(std::max(a, x0 + 6), b), side == 0 ? cy1 + 1 : cy0 - 1, SiteCell::Door);
                outer.push_back(CellRect{a, side == 0 ? y1 - 1 : y0, b - a + 1, 2, 0});
            }
        }
        if (chance(kind_.number("breachChance", 0.4))) {
            const CellRect& r = outer[rng_.below(static_cast<uint32_t>(outer.size()))];
            const int bw = std::min(r.sizeX, roll(2, 3));
            const int bx = roll(r.minX, r.minX + r.sizeX - bw);
            fill(bx, r.minY, bx + bw - 1, r.minY + 1, SiteCell::Gap);
        }
        return true;
    }

    // Dug into rock where there is any: a decontamination room, a ring corridor with rooms outside it, and at the middle
    // the holding room with the vault behind it.
    bool drawLab() {
        const int m = kSiteGenMargin;
        const int depth = roll(4, 5);
        const int ring = 2;
        const int coreW = roll(9, 14);
        const int coreH = roll(8, 11);
        const int inset = 1 + depth + 1 + ring + 1;  // from the outside to the core's floor
        const int w = coreW + 2 * inset;
        const int h = coreH + 2 * inset;
        sheet(w + 2 * m, h + 2 * m);
        plan_.ringOpen = false;
        const int x0 = m;
        const int x1 = m + w - 1;
        const int y0 = m;
        const int y1 = m + h - 1;
        fill(x0, y0, x1, y1, SiteCell::Wall);
        const int rx0 = x0 + 1 + depth + 1;  // the ring's outer edge
        const int rx1 = x1 - 1 - depth - 1;
        const int ry0 = y0 + 1 + depth + 1;
        const int ry1 = y1 - 1 - depth - 1;
        room(rx0, ry0, rx1, ry1, "corridor", Rot4::North);
        fill(rx0 + ring, ry0 + ring, rx1 - ring, ry1 - ring, SiteCell::Wall);
        // The core: the holding room, then the vault, across or along.
        const int cx0 = rx0 + ring + 1;
        const int cx1 = rx1 - ring - 1;
        const int cy0 = ry0 + ring + 1;
        const int cy1 = ry1 - ring - 1;
        if (chance(0.5)) {
            const int cut = cx0 + (cx1 - cx0) * 3 / 5;
            const bool east = chance(0.5);
            const int c = east ? cut : cx0 + cx1 - cut;
            room(east ? cx0 : c + 1, cy0, east ? c - 1 : cx1, cy1, "holding", east ? Rot4::East : Rot4::West);
            room(east ? c + 1 : cx0, cy0, east ? cx1 : c - 1, cy1, "vault", east ? Rot4::East : Rot4::West);
            set(c, roll(cy0, cy1), SiteCell::Door);
            set(east ? cx0 - 1 : cx1 + 1, roll(cy0, cy1), SiteCell::Door);
        } else {
            const int c = cy0 + (cy1 - cy0) * 3 / 5;
            room(cx0, cy0, cx1, c - 1, "holding", Rot4::North);
            room(cx0, c + 1, cx1, cy1, "vault", Rot4::North);
            set(roll(cx0, cx1), c, SiteCell::Door);
            const int doorX = chance(0.5) ? cx0 - 1 : cx1 + 1;
            set(doorX, roll(cy0, c - 1), SiteCell::Door);
        }
        // The way in, through the middle of the south side.
        const int dw = roll(3, 4);
        const int dx0 = (x0 + x1) / 2 - dw / 2 + roll(-2, 2);
        const int dx1 = dx0 + dw - 1;
        room(dx0, y0 + 1, dx1, ry0 - 2, "airlock", Rot4::North);
        const int in = roll(dx0, dx1);
        set(in, y0, SiteCell::Door);
        set(roll(dx0, dx1), ry0 - 1, SiteCell::Door);
        plan_.entrance = CellPos{in, y0 - 1, 0};
        plan_.entranceSide = Rot4::South;
        struct Side {
            int a0, b0, a1, b1;
            Rot4 inward;
        };
        std::vector<Side> sides;
        const auto addRow = [&](int lo, int hi, int b0, int b1, Rot4 inward) {
            for (const auto& [a, b] : split(lo, hi, 5, 9)) {
                sides.push_back(Side{a, b0, b, b1, inward});
            }
        };
        addRow(x0 + 1, dx0 - 2, y0 + 1, ry0 - 2, Rot4::South);
        addRow(dx1 + 2, x1 - 1, y0 + 1, ry0 - 2, Rot4::South);
        addRow(x0 + 1, x1 - 1, ry1 + 2, y1 - 1, Rot4::North);
        for (const auto& [a, b] : split(ry0, ry1, 5, 8)) {
            sides.push_back(Side{x0 + 1, a, rx0 - 2, b, Rot4::West});
        }
        for (const auto& [a, b] : split(ry0, ry1, 5, 8)) {
            sides.push_back(Side{rx1 + 2, a, x1 - 1, b, Rot4::East});
        }
        const std::vector<std::string> kinds = roles(sides.size());
        if (kinds.empty()) {
            return false;
        }
        for (size_t i = 0; i < sides.size(); ++i) {
            const Side& s = sides[i];
            room(s.a0, s.b0, s.a1, s.b1, kinds[i], s.inward);
            // A door onto the ring where the room lies along it, else into the room beside it.
            if (s.inward == Rot4::West) {
                set(rx0 - 1, roll(s.b0, s.b1), SiteCell::Door);
            } else if (s.inward == Rot4::East) {
                set(rx1 + 1, roll(s.b0, s.b1), SiteCell::Door);
            } else {
                const int wallY = s.inward == Rot4::North ? ry1 + 1 : ry0 - 1;
                const int lo = std::max(s.a0, rx0);
                const int hi = std::min(s.a1, rx1);
                if (lo <= hi) {
                    set(roll(lo, hi), wallY, SiteCell::Door);
                } else {
                    const int wallX = s.a1 < rx0 ? s.a1 + 1 : s.a0 - 1;
                    set(wallX, roll(s.b0, s.b1), SiteCell::Door);
                }
            }
        }
        return true;
    }

    // A long hull with a tapering nose, broken in two or three pieces that slid apart, bulkheads across each piece.
    bool drawShip() {
        const int m = kSiteGenMargin + 2;
        const int trail = roll(6, 10);  // the scraped ground behind it, where pieces of it lie
        const int half = roll(4, 6);    // the hull's half width, walls and all
        const int length = roll(34, 46);
        const int slide = 3;
        const int w = trail + length + 9 + 2 * m;
        const int h = 2 * (half + slide) + 1 + 2 * m;
        sheet(w, h);
        const int mid = h / 2;
        const int pieces = length >= 38 || chance(0.4) ? 3 : 2;
        struct Piece {
            int x0, x1, y;
        };
        std::vector<Piece> hull;
        int at = m + trail;
        int along = 0;
        for (int i = 0; i < pieces; ++i) {
            const int left = length - along;
            const int size = i == pieces - 1 ? left : left / (pieces - i) + roll(-2, 2);
            hull.push_back(Piece{at, at + size - 1, mid + (i == 0 ? 0 : roll(-slide, slide))});
            at += size + roll(2, 4);
            along += size;
        }
        const int noseEnd = hull.back().x1;
        const int taper = roll(6, 9);
        const auto halfAt = [&](int x) {
            const int fromNose = noseEnd - x;
            if (fromNose >= taper) {
                return half;
            }
            // Down to a blunt nose two cells either side.
            return std::max(2, 2 + (half - 2) * fromNose / taper);
        };
        for (const Piece& p : hull) {
            const auto in = [&](int x, int y) { return x >= p.x0 && x <= p.x1 && std::abs(y - p.y) <= halfAt(x); };
            for (int x = p.x0; x <= p.x1; ++x) {
                for (int y = p.y - half; y <= p.y + half; ++y) {
                    if (!in(x, y)) {
                        continue;
                    }
                    bool edge = false;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            edge = edge || !in(x + dx, y + dy);
                        }
                    }
                    set(x, y, edge ? SiteCell::Wall : SiteCell::Floor);
                }
            }
        }
        // Rooms across each piece, bulkheads between them.
        struct Bay {
            int piece, a, b;
        };
        std::vector<Bay> bays;
        for (size_t i = 0; i < hull.size(); ++i) {
            const Piece& p = hull[i];
            const auto parts = split(p.x0 + 1, p.x1 - 1, 5, 8);
            for (size_t k = 0; k < parts.size(); ++k) {
                bays.push_back(Bay{static_cast<int>(i), parts[k].first, parts[k].second});
                if (k + 1 < parts.size()) {
                    const int x = parts[k].second + 1;
                    const int hh = halfAt(x);
                    fill(x, p.y - hh, x, p.y + hh, SiteCell::Wall);
                    set(x, p.y + roll(-1, 1) * (hh > 2 ? 1 : 0), SiteCell::Door);
                }
            }
        }
        if (bays.size() < 5) {
            return false;  // hardly a ship: drawn again
        }
        // Aft to nose: the drive, engineering, then the hold and the people's rooms, and the bridge in the nose.
        const std::vector<std::string> kinds = roles(bays.size() - 3);
        if (kinds.empty()) {
            return false;
        }
        for (size_t i = 0; i < bays.size(); ++i) {
            const Bay& b = bays[i];
            const Piece& p = hull[static_cast<size_t>(b.piece)];
            std::string role = i == 0 ? "drive" : i == 1 ? "engineering" : i + 1 == bays.size() ? "bridge" : kinds[i - 2];
            // Its floor is the tapered part of the hull, so the room's rectangle may take in some wall.
            const int hh = std::max(halfAt(b.a), halfAt(b.b)) - 1;
            SiteRoom r;
            r.rect = CellRect{b.a, p.y - hh, b.b - b.a + 1, 2 * hh + 1, 0};
            r.role = std::move(role);
            r.inward = i == 0 || (b.piece == 0 && hull.size() > 1) ? Rot4::West : Rot4::East;
            plan_.rooms.push_back(r);
        }
        // The torn ends: what is left of the skin where the hull broke, at least the middle open.
        for (size_t i = 0; i < hull.size(); ++i) {
            const Piece& p = hull[i];
            const auto tear = [&](int x) {
                const int hh = halfAt(x);
                for (int y = p.y - hh; y <= p.y + hh; ++y) {
                    if (std::abs(y - p.y) <= 1 || (std::abs(y - p.y) < hh && chance(0.45))) {
                        set(x, y, SiteCell::Gap);
                    }
                }
            };
            if (i > 0) {
                tear(p.x0);
            }
            if (i + 1 < hull.size()) {
                tear(p.x1);
            }
        }
        // The burnt ground between the pieces, and the trail behind.
        for (size_t i = 0; i + 1 < hull.size(); ++i) {
            for (int x = hull[i].x1 + 1; x < hull[i + 1].x0; ++x) {
                const int lo = std::min(hull[i].y, hull[i + 1].y) - half + 1;
                const int hi = std::max(hull[i].y, hull[i + 1].y) + half - 1;
                fill(x, lo, x, hi, SiteCell::Gap);
            }
        }
        plan_.entrance = CellPos{(hull[0].x1 + hull[1].x0) / 2, std::min(hull[0].y, hull[1].y) - half, 0};
        plan_.entranceSide = Rot4::South;
        // A side hatch into the hold, now and then.
        if (chance(0.5)) {
            const size_t pick = bays.size() > 3 ? 2 : 1;
            const Bay& b = bays[pick];
            const int x = (b.a + b.b) / 2;
            const int y = hull[static_cast<size_t>(b.piece)].y + halfAt(x);
            if (plan_.at(x, y) == SiteCell::Wall && plan_.at(x, y - 1) == SiteCell::Floor && plan_.at(x, y + 1) == SiteCell::Outside) {
                set(x, y, SiteCell::Door);
            }
        }
        return true;
    }

    // The same on both sides of a middle line: a broken precinct wall and gate, a forecourt, the hall between its
    // chapels, the sanctum, and a treasury off it.
    bool drawTemple() {
        const int m = kSiteGenMargin;
        const int hall = 7 + 2 * roll(0, 2);
        const int chapel = roll(4, 5);
        const int court = roll(8, 12);
        const int hallLong = roll(11, 15);
        const int inner = roll(5, 7);
        const int bw = 4 + hall + 2 * chapel;
        const int w = bw + 4 + 2;  // an alley two wide each side, and the precinct wall
        const int h = 1 + court + 1 + hallLong + 1 + inner + 1 + 2 + 1;
        sheet(w + 2 * m, h + 2 * m);
        const int x0 = m;
        const int x1 = m + w - 1;
        const int y0 = m;
        const int y1 = m + h - 1;
        const int mid = (x0 + x1) / 2;
        const double broken = kind_.number("brokenWall", 0.3);
        fill(x0, y0, x1, y1, SiteCell::Gap);
        for (int x = x0; x <= x1; ++x) {
            for (int y = y0; y <= y1; ++y) {
                if ((x == x0 || x == x1 || y == y0 || y == y1) && !(y == y0 && std::abs(x - mid) <= 1) && !chance(broken)) {
                    set(x, y, SiteCell::Wall);
                }
            }
        }
        {
            SiteRoom yard;
            yard.rect = CellRect{x0 + 1, y0 + 1, w - 2, court, 0};
            yard.role = "court";
            plan_.rooms.push_back(yard);
        }
        plan_.entrance = CellPos{mid, y0 - 1, 0};
        plan_.entranceSide = Rot4::South;
        const int bx0 = x0 + 3;
        const int bx1 = x1 - 3;
        const int by0 = y0 + 1 + court;
        const int by1 = by0 + hallLong + 1 + inner + 1;
        fill(bx0, by0, bx1, by1, SiteCell::Wall);
        const int hx0 = mid - hall / 2;
        const int hx1 = mid + hall / 2;
        room(hx0, by0 + 1, hx1, by0 + hallLong, "hall", Rot4::North);
        set(mid, by0, SiteCell::Door);
        if (chance(0.5)) {  // the great doors, one leaf of them or a wider way in
            set(mid - 1, by0, SiteCell::Gap);
            set(mid + 1, by0, SiteCell::Gap);
        }
        const int sy0 = by0 + hallLong + 2;
        const int sy1 = by1 - 1;
        room(hx0, sy0, hx1, sy1, "sanctum", Rot4::North);
        set(mid, sy0 - 1, SiteCell::Door);
        // The chapels, in mirrored pairs.
        const auto rows = split(by0 + 1, by0 + hallLong, 4, 8);
        const std::vector<std::string> kinds = roles(rows.size());
        if (kinds.empty()) {
            return false;
        }
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto [a, b] = rows[i];
            const int door = roll(a, b);
            const int west = room(hx0 - 1 - chapel, a, hx0 - 2, b, kinds[i], Rot4::West);
            room(hx1 + 2, a, hx1 + 1 + chapel, b, kinds[i], Rot4::East);
            plan_.rooms.back().mirrorOf = west;
            set(hx0 - 1, door, SiteCell::Door);
            set(hx1 + 1, door, SiteCell::Door);
        }
        const bool east = chance(0.5);
        room(hx0 - 1 - chapel, sy0, hx0 - 2, sy1, east ? "vestry" : "vault", Rot4::West);
        room(hx1 + 2, sy0, hx1 + 1 + chapel, sy1, east ? "vault" : "vestry", Rot4::East);
        set(hx0 - 1, roll(sy0, sy1), SiteCell::Door);
        set(hx1 + 1, roll(sy0, sy1), SiteCell::Door);
        // Time has been at the outer walls of the building too.
        const double worn = kind_.number("wornWall", 0.06);
        for (int y = by0; y < sy0 - 1; ++y) {
            for (const int x : {bx0, bx1}) {
                if (y > by0 && plan_.at(x, y) == SiteCell::Wall && chance(worn)) {
                    set(x, y, SiteCell::Gap);
                }
            }
        }
        return true;
    }

    // ---- What it is made of, and how deep each room lies ----------------------------------------------------------

    void materials() {
        const size_t n = kind_.count("materials");
        if (n == 0) {
            plan_.wall = "AncientWall";
            plan_.door = "Door";
            plan_.doorStuff = "Steel";
            return;
        }
        const std::string base = "materials." + std::to_string(rng_.below(static_cast<uint32_t>(n))) + ".";
        plan_.wall = kind_.text((base + "wall").c_str(), "AncientWall");
        plan_.wallStuff = kind_.text((base + "wallStuff").c_str());
        plan_.door = kind_.text((base + "door").c_str(), "Door");
        plan_.doorStuff = kind_.text((base + "doorStuff").c_str());
    }

    bool open(int x, int y) const {
        const SiteCell c = plan_.at(x, y);
        return inside(x, y) && c != SiteCell::Wall && (plan_.ringOpen || c != SiteCell::Outside || (x == plan_.entrance.x && y == plan_.entrance.y));
    }

    std::vector<int> walk(uint8_t blockedBy) const {
        std::vector<int> dist(plan_.cells.size(), -1);
        std::vector<int> queue;
        const size_t start = idx(plan_.entrance.x, plan_.entrance.y);
        dist[start] = 0;
        queue.push_back(static_cast<int>(start));
        for (size_t at = 0; at < queue.size(); ++at) {
            const int x = queue[at] % plan_.width;
            const int y = queue[at] / plan_.width;
            for (int d = 0; d < 4; ++d) {
                const int nx = x + kSiteGenStepX[d];
                const int ny = y + kSiteGenStepY[d];
                if (!open(nx, ny) || dist[idx(nx, ny)] >= 0 || (taken_[idx(nx, ny)] & blockedBy) != 0) {
                    continue;
                }
                dist[idx(nx, ny)] = dist[idx(x, y)] + 1;
                queue.push_back(static_cast<int>(idx(nx, ny)));
            }
        }
        return dist;
    }

    // Everything that isn't taken can still be walked to.
    bool allReached() const {
        const std::vector<int> dist = walk(3);
        for (int y = 0; y < plan_.height; ++y) {
            for (int x = 0; x < plan_.width; ++x) {
                if (open(x, y) && (taken_[idx(x, y)] & 3) == 0 && dist[idx(x, y)] < 0) {
                    return false;
                }
            }
        }
        return true;
    }

    template <typename F>
    void eachFloor(const SiteRoom& r, F fn) const {
        for (int y = r.rect.minY; y < r.rect.minY + r.rect.sizeY; ++y) {
            for (int x = r.rect.minX; x < r.rect.minX + r.rect.sizeX; ++x) {
                if (plan_.at(x, y) == SiteCell::Floor || (r.role == "court" && plan_.at(x, y) == SiteCell::Gap)) {
                    fn(x, y);
                }
            }
        }
    }

    void measure() {
        steps_ = walk(0);
        for (SiteRoom& r : plan_.rooms) {
            int best = -1;
            eachFloor(r, [&](int x, int y) {
                const int d = steps_[idx(x, y)];
                best = d >= 0 && (best < 0 || d < best) ? d : best;
            });
            r.depth = best;
        }
        // By depth, but the vault always last: it is what the way in leads to.
        std::vector<int> order(plan_.rooms.size());
        std::iota(order.begin(), order.end(), 0);
        const auto rank = [&](int i) {
            const SiteRoom& r = plan_.rooms[static_cast<size_t>(i)];
            return r.role == "vault" ? 1000000 : r.depth;
        };
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return rank(a) < rank(b); });
        std::vector<int> now(order.size());
        for (size_t i = 0; i < order.size(); ++i) {
            now[static_cast<size_t>(order[i])] = static_cast<int>(i);
        }
        std::vector<SiteRoom> sorted;
        for (const int i : order) {
            sorted.push_back(plan_.rooms[static_cast<size_t>(i)]);
            if (sorted.back().mirrorOf >= 0) {
                sorted.back().mirrorOf = now[static_cast<size_t>(sorted.back().mirrorOf)];
            }
        }
        plan_.rooms = std::move(sorted);
    }

    // ---- Furniture --------------------------------------------------------------------------------------------------

    struct Fit {
        int sizeX = 1;
        int sizeY = 1;
    };
    Fit sizeOf(const std::string& def, Rot4 rot) const {
        const Def* d = defs_.find("Things", def);
        int sx = 1;
        int sy = 1;
        if (d != nullptr) {
            sx = std::max(1, static_cast<int>(d->numberAt("size", 0, 1.0)));
            sy = std::max(1, static_cast<int>(d->numberAt("size", 1, 1.0)));
        }
        return rot == Rot4::East || rot == Rot4::West ? Fit{sy, sx} : Fit{sx, sy};
    }

    bool fits(int x, int y, const Fit& f) const {
        for (int cy = y; cy < y + f.sizeY; ++cy) {
            for (int cx = x; cx < x + f.sizeX; ++cx) {
                const SiteCell c = plan_.at(cx, cy);
                if ((c != SiteCell::Floor && c != SiteCell::Gap && !(c == SiteCell::Outside && outsideOk_)) || !inside(cx, cy) || taken_[idx(cx, cy)] != 0) {
                    return false;
                }
                for (int d = 0; d < 4; ++d) {  // never across a doorway
                    const int nx = cx + kSiteGenStepX[d];
                    const int ny = cy + kSiteGenStepY[d];
                    if (plan_.at(nx, ny) == SiteCell::Door || (nx == plan_.entrance.x && ny == plan_.entrance.y)) {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    void take(int x, int y, const Fit& f, uint8_t how, bool on) {
        for (int cy = y; cy < y + f.sizeY; ++cy) {
            for (int cx = x; cx < x + f.sizeX; ++cx) {
                uint8_t& t = taken_[idx(cx, cy)];
                t = on ? static_cast<uint8_t>(t | how) : static_cast<uint8_t>(t & ~how);
            }
        }
    }

    // Puts it down if it fits and shuts nothing off.
    bool put(const SiteProp& prop) {
        const Fit f{prop.sizeX, prop.sizeY};
        if (!fits(prop.cell.x, prop.cell.y, f)) {
            return false;
        }
        take(prop.cell.x, prop.cell.y, f, 1, true);
        if (!allReached()) {
            take(prop.cell.x, prop.cell.y, f, 1, false);
            return false;
        }
        plan_.props.push_back(prop);
        return true;
    }

    // How well a footprint suits "against a wall, facing into the room": its back cells all have wall behind them.
    bool backed(int x, int y, const Fit& f, Rot4 rot) const {
        const int bx = -kSiteGenStepX[static_cast<int>(rot)];
        const int by = -kSiteGenStepY[static_cast<int>(rot)];
        for (int cy = y; cy < y + f.sizeY; ++cy) {
            for (int cx = x; cx < x + f.sizeX; ++cx) {
                const bool back = (bx < 0 && cx == x) || (bx > 0 && cx == x + f.sizeX - 1) || (by < 0 && cy == y) || (by > 0 && cy == y + f.sizeY - 1);
                if (back && plan_.at(cx + bx, cy + by) != SiteCell::Wall) {
                    return false;
                }
            }
        }
        return true;
    }

    int wallsRound(int x, int y, const Fit& f) const {
        int n = 0;
        for (int d = 0; d < 4; ++d) {
            const int cx = kSiteGenStepX[d] > 0 ? x + f.sizeX : kSiteGenStepX[d] < 0 ? x - 1 : x;
            const int cy = kSiteGenStepY[d] > 0 ? y + f.sizeY : kSiteGenStepY[d] < 0 ? y - 1 : y;
            n += plan_.at(cx, cy) == SiteCell::Wall ? 1 : 0;
        }
        return n;
    }

    void furnish(size_t index, bool late) {
        const SiteRoom r = plan_.rooms[index];
        if (r.mirrorOf >= 0) {
            mirrorRoom(r, plan_.rooms[static_cast<size_t>(r.mirrorOf)]);
            return;
        }
        const std::string base = "roles." + r.role + ".props";
        for (size_t i = 0; i < kind_.count(base.c_str()); ++i) {
            const std::string at = base + "." + std::to_string(i) + ".";
            if (kind_.flag((at + "late").c_str()) != late) {
                continue;
            }
            if (!chance(kind_.number((at + "chance").c_str(), 1.0))) {
                continue;
            }
            const int count = roll(static_cast<int>(kind_.integer((at + "count.0").c_str(), 1)), static_cast<int>(kind_.integer((at + "count.1").c_str(), 1)));
            const std::string where = kind_.text((at + "place").c_str(), "wall");
            const size_t choices = kind_.count((at + "things").c_str());
            for (int k = 0; k < count; ++k) {
                SiteProp p;
                p.def = choices > 0 ? kind_.textAt((at + "things").c_str(), rng_.below(static_cast<uint32_t>(choices))) : kind_.text((at + "thing").c_str());
                p.stuff = kind_.text((at + "stuff").c_str());
                p.turret = kind_.flag((at + "turret").c_str());
                p.source = kind_.flag((at + "source").c_str());
                if (where == "rows") {
                    rowsOf(r, p);
                    break;
                }
                if (where == "pair") {
                    pairOf(r, p, k);
                    continue;
                }
                place(r, p, where);
            }
        }
    }

    // Some machines are found opened up, robbed or run dry: "worn" lists, for a building, the ones that may stand in its
    // place (the same footprint). By its own number for each spot, so the rest of the plan is what it was without.
    void ageProps() {
        const double share = kind_.number("wornChance");
        for (SiteProp& p : plan_.props) {
            const std::string list = "worn." + p.def;
            const size_t choices = kind_.count(list.c_str());
            if (choices == 0) {
                continue;
            }
            Rng own(splitMix64(seed_ ^ 0x776F726EULL ^ (static_cast<uint64_t>(idx(p.cell.x, p.cell.y)) << 20)));
            if (static_cast<double>(own.unit()) < share) {
                p.def = kind_.textAt(list.c_str(), own.below(static_cast<uint32_t>(choices)));
                const Def* made = defs_.find("Things", p.def);
                if (made == nullptr || made->count("stuffCategories") == 0) {
                    p.stuff.clear();  // the worn ones are made of what they are made of
                }
            }
        }
    }

    // Lamps under the ceilings, one to about every `every` metres each way, some of them dead; over free floor only. By
    // their own numbers too, and after everything else, so they change nothing about the rest of the plan.
    void lamps() {
        const std::string lit = kind_.text("lamps.thing");
        if (lit.empty()) {
            return;
        }
        const std::string dead = kind_.text("lamps.dead", lit);
        const double deadShare = kind_.number("lamps.deadChance");
        const float every = std::max(1.0f, static_cast<float>(kind_.number("lamps.every", 5.0)));
        const std::vector<uint8_t> sky = siteOpenSky(plan_);
        std::vector<uint8_t> full(plan_.cells.size(), 0);
        for (const SiteProp& p : plan_.props) {
            for (int y = p.cell.y; y < p.cell.y + p.sizeY; ++y) {
                for (int x = p.cell.x; x < p.cell.x + p.sizeX; ++x) {
                    full[idx(x, y)] = 1;
                }
            }
        }
        for (const std::vector<CellPos>* list : {&plan_.posts, &plan_.clues, &plan_.extra, &plan_.deep}) {
            for (const CellPos& c : *list) {
                full[idx(c.x, c.y)] = 1;
            }
        }
        for (const SiteLootSpot& l : plan_.loot) {
            full[idx(l.cell.x, l.cell.y)] = 1;
        }
        for (const SiteRoom& r : plan_.rooms) {
            if (kind_.flag(("roles." + r.role + ".dark").c_str())) {
                continue;
            }
            const int nx = std::max(1, static_cast<int>(std::lround(static_cast<float>(r.rect.sizeX) / every)));
            const int ny = std::max(1, static_cast<int>(std::lround(static_cast<float>(r.rect.sizeY) / every)));
            for (int j = 0; j < ny; ++j) {
                for (int i = 0; i < nx; ++i) {
                    const int wantX = r.rect.minX + r.rect.sizeX * (2 * i + 1) / (2 * nx);
                    const int wantY = r.rect.minY + r.rect.sizeY * (2 * j + 1) / (2 * ny);
                    CellPos best{-1, -1, 0};
                    int bestFar = 1000;
                    for (int y = wantY - 1; y <= wantY + 1; ++y) {
                        for (int x = wantX - 1; x <= wantX + 1; ++x) {
                            const int away = std::abs(x - wantX) + std::abs(y - wantY);
                            if (away < bestFar && plan_.at(x, y) == SiteCell::Floor && sky[idx(x, y)] == 0 && full[idx(x, y)] == 0) {
                                best = CellPos{x, y, 0};
                                bestFar = away;
                            }
                        }
                    }
                    if (best.x < 0) {
                        continue;
                    }
                    Rng own(splitMix64(seed_ ^ 0x6C616D70ULL ^ (static_cast<uint64_t>(idx(best.x, best.y)) << 20)));
                    SiteProp p;
                    p.def = static_cast<double>(own.unit()) < deadShare ? dead : lit;
                    p.cell = best;
                    p.overhead = true;
                    p.rot = r.rect.sizeX >= r.rect.sizeY ? Rot4::North : Rot4::East;  // its length along the room
                    full[idx(best.x, best.y)] = 1;
                    plan_.props.push_back(p);
                }
            }
        }
    }

    void place(const SiteRoom& r, SiteProp& p, const std::string& where) {
        struct Option {
            CellPos cell;
            Rot4 rot;
            Fit fit;
            float score;
        };
        std::vector<Option> options;
        const float mx = static_cast<float>(r.rect.minX) + static_cast<float>(r.rect.sizeX) * 0.5f;
        const float my = static_cast<float>(r.rect.minY) + static_cast<float>(r.rect.sizeY) * 0.5f;
        const int inX = kSiteGenStepX[static_cast<int>(r.inward)];
        const int inY = kSiteGenStepY[static_cast<int>(r.inward)];
        const int turns = where == "end" ? 1 : 4;
        for (int t = 0; t < turns; ++t) {
            // At the far end a thing looks back at whoever comes in.
            const Rot4 rot = where == "end" ? siteGenTurn(r.inward, 2) : static_cast<Rot4>(t);
            const Fit f = sizeOf(p.def, rot);
            for (int y = r.rect.minY; y + f.sizeY <= r.rect.minY + r.rect.sizeY; ++y) {
                for (int x = r.rect.minX; x + f.sizeX <= r.rect.minX + r.rect.sizeX; ++x) {
                    if (!fits(x, y, f)) {
                        continue;
                    }
                    const float dx = static_cast<float>(x) + static_cast<float>(f.sizeX) * 0.5f - mx;
                    const float dy = static_cast<float>(y) + static_cast<float>(f.sizeY) * 0.5f - my;
                    float score = rng_.unit();
                    if (where == "wall") {
                        if (!backed(x, y, f, rot)) {
                            continue;
                        }
                    } else if (where == "corner") {
                        if (wallsRound(x, y, f) < 2) {
                            continue;
                        }
                        // It looks along its longer way out.
                        score += (static_cast<float>(kSiteGenStepX[t]) * -dx + static_cast<float>(kSiteGenStepY[t]) * -dy) * 0.5f;
                    } else if (where == "centre") {
                        score -= std::abs(dx) + std::abs(dy);
                    } else if (where == "end") {
                        // As far in as it goes, on the middle line.
                        score *= 0.1f;
                        score += (dx * static_cast<float>(inX) + dy * static_cast<float>(inY)) * 2.0f - std::abs(inX != 0 ? dy : dx);
                    } else if (wallsRound(x, y, f) > 0) {
                        score -= 0.3f;  // "free": anywhere, rather out in the room
                    }
                    options.push_back(Option{CellPos{x, y, 0}, rot, f, score});
                }
            }
        }
        std::stable_sort(options.begin(), options.end(), [](const Option& a, const Option& b) { return a.score > b.score; });
        for (size_t i = 0; i < options.size() && i < 24; ++i) {
            p.cell = options[i].cell;
            p.rot = options[i].rot;
            p.sizeX = options[i].fit.sizeX;
            p.sizeY = options[i].fit.sizeY;
            if (put(p)) {
                return;
            }
        }
    }

    // Rows across the room with an aisle down the middle, looking the way one walks in (pews, columns).
    void rowsOf(const SiteRoom& r, SiteProp p) {
        const bool alongY = r.inward == Rot4::North || r.inward == Rot4::South;
        p.rot = r.inward;
        const Fit f = sizeOf(p.def, p.rot);
        p.sizeX = f.sizeX;
        p.sizeY = f.sizeY;
        const int across = alongY ? r.rect.sizeX : r.rect.sizeY;
        const int length = alongY ? r.rect.sizeY : r.rect.sizeX;
        const int wide = alongY ? f.sizeX : f.sizeY;
        const int deep = alongY ? f.sizeY : f.sizeX;
        const int side = wide == 1 ? std::max(1, across / 4) : std::max(1, (across / 2 - wide) / 2 + ((across / 2 - wide) > 1 ? 1 : 0));
        for (int at = 2; at + deep + 2 <= length; at += deep + (wide == 1 ? 2 : 1)) {
            if (!chance(0.88)) {
                continue;  // one is gone
            }
            for (const int off : {side, across - side - wide}) {
                p.cell = alongY ? CellPos{r.rect.minX + off, r.rect.minY + at, 0} : CellPos{r.rect.minX + at, r.rect.minY + off, 0};
                put(p);
            }
        }
    }

    // Two of a thing, mirrored across the room's middle line, `k` pairs in from the far end.
    void pairOf(const SiteRoom& r, SiteProp p, int k) {
        const bool alongY = r.inward == Rot4::North || r.inward == Rot4::South;
        p.rot = siteGenTurn(r.inward, 2);
        const Fit f = sizeOf(p.def, p.rot);
        p.sizeX = f.sizeX;
        p.sizeY = f.sizeY;
        const int across = alongY ? r.rect.sizeX : r.rect.sizeY;
        const int length = alongY ? r.rect.sizeY : r.rect.sizeX;
        const int wide = alongY ? f.sizeX : f.sizeY;
        const int deep = alongY ? f.sizeY : f.sizeX;
        const bool up = r.inward == Rot4::North || r.inward == Rot4::East;
        const int in = 1 + k * (deep + 2);
        if (in + deep > length || across < 2 * wide + 1) {
            return;
        }
        const int along = up ? length - in - deep : in;
        const int off = std::min(1, (across - 2 * wide - 1) / 2);
        for (const int o : {off, across - off - wide}) {
            p.cell = alongY ? CellPos{r.rect.minX + o, r.rect.minY + along, 0} : CellPos{r.rect.minX + along, r.rect.minY + o, 0};
            put(p);
        }
    }

    // The east chapel is the west one in a mirror.
    void mirrorRoom(const SiteRoom& r, const SiteRoom& of) {
        const std::vector<SiteProp> all = plan_.props;
        const int sum = of.rect.minX + of.rect.sizeX - 1 + r.rect.minX;  // x mirrors to sum - x
        for (SiteProp p : all) {
            if (p.cell.x < of.rect.minX || p.cell.x >= of.rect.minX + of.rect.sizeX || p.cell.y < of.rect.minY || p.cell.y >= of.rect.minY + of.rect.sizeY) {
                continue;
            }
            p.cell.x = sum - (p.cell.x + p.sizeX - 1);
            if (p.rot == Rot4::East || p.rot == Rot4::West) {
                p.rot = siteGenTurn(p.rot, 2);
            }
            put(p);
        }
    }

    bool outsideOk_ = false;

    // Wreckage and rubble about the place, outside it and in its gaps.
    void outsideProps() {
        if (!plan_.ringOpen) {
            return;
        }
        outsideOk_ = true;
        for (size_t i = 0; i < kind_.count("outside"); ++i) {
            const std::string at = "outside." + std::to_string(i) + ".";
            const int count = roll(static_cast<int>(kind_.integer((at + "count.0").c_str(), 1)), static_cast<int>(kind_.integer((at + "count.1").c_str(), 1)));
            for (int k = 0; k < count; ++k) {
                SiteProp p;
                p.def = kind_.text((at + "thing").c_str());
                p.stuff = kind_.text((at + "stuff").c_str());
                for (int tries = 0; tries < 30; ++tries) {
                    p.rot = static_cast<Rot4>(rng_.below(4));
                    const Fit f = sizeOf(p.def, p.rot);
                    p.sizeX = f.sizeX;
                    p.sizeY = f.sizeY;
                    // The ring of cells at the very edge stays clear: it joins the site to the land.
                    p.cell = CellPos{roll(1, plan_.width - 1 - f.sizeX), roll(1, plan_.height - 1 - f.sizeY), 0};
                    if (plan_.at(p.cell.x, p.cell.y) == SiteCell::Floor) {
                        continue;
                    }
                    if (put(p)) {
                        break;
                    }
                }
            }
        }
        outsideOk_ = false;
    }

    // ---- Loot, guards, clues, traps ---------------------------------------------------------------------------------

    std::vector<CellPos> freeCells(const SiteRoom& r) const {
        std::vector<CellPos> out;
        eachFloor(r, [&](int x, int y) {
            if (taken_[idx(x, y)] == 0 && steps_[idx(x, y)] >= 0) {
                out.push_back(CellPos{x, y, 0});
            }
        });
        return out;
    }

    bool nearProp(const CellPos& c) const {
        for (int d = 0; d < 4; ++d) {
            const int x = c.x + kSiteGenStepX[d];
            const int y = c.y + kSiteGenStepY[d];
            if (inside(x, y) && (taken_[idx(x, y)] & 1) != 0) {
                return true;
            }
        }
        return false;
    }

    bool pick(const SiteRoom& r, bool byProp, CellPos& out) {
        std::vector<CellPos> cells = freeCells(r);
        if (cells.empty()) {
            return false;
        }
        shuffle(cells);
        if (byProp) {
            std::stable_partition(cells.begin(), cells.end(), [&](const CellPos& c) { return nearProp(c); });
        }
        out = cells.front();
        taken_[idx(out.x, out.y)] |= 4;
        return true;
    }

    void spots() {
        steps_ = walk(1);
        const size_t n = plan_.rooms.size();
        // What a quest hides comes first, so there is always room for it.
        std::vector<CellPos> deep = freeCells(plan_.rooms.back());
        shuffle(deep);
        std::stable_partition(deep.begin(), deep.end(), [&](const CellPos& c) { return nearProp(c); });
        const size_t keep = std::min<size_t>(deep.size() > 4 ? 4 : 1, deep.size());
        for (size_t i = 0; i < keep; ++i) {
            plan_.deep.push_back(deep[i]);
            taken_[idx(deep[i].x, deep[i].y)] |= 4;
        }
        // Something to read: near the way in, on the way, and in the deepest room.
        const int clues = std::min(static_cast<int>(n), roll(static_cast<int>(kind_.integer("clues.0", 3)), static_cast<int>(kind_.integer("clues.1", 5))));
        for (int i = 0; i < clues; ++i) {
            const size_t at = clues == 1 ? n - 1 : static_cast<size_t>(i) * (n - 1) / static_cast<size_t>(clues - 1);
            CellPos c;
            if (pick(plan_.rooms[at], true, c)) {
                plan_.clues.push_back(c);
            }
        }
        for (int i = 0; i < wants_.extraClues; ++i) {
            // Spread over all the rooms, a second round where there are more of them than rooms.
            CellPos c;
            if (pick(plan_.rooms[static_cast<size_t>(i) % n], true, c)) {
                plan_.extra.push_back(c);
            }
        }
        for (size_t i = 0; i < n; ++i) {
            const SiteRoom& r = plan_.rooms[i];
            const std::string base = "roles." + r.role + ".loot";
            for (size_t k = 0; k < kind_.count(base.c_str()); ++k) {
                const std::string at = base + "." + std::to_string(k) + ".";
                CellPos c;
                if (chance(kind_.number((at + "chance").c_str(), 1.0)) && pick(r, true, c)) {
                    plan_.loot.push_back(SiteLootSpot{kind_.text((at + "table").c_str()), c});
                }
            }
        }
        // Guards: the way in, the big rooms, and most of them near the vault.
        const int posts = static_cast<int>(kind_.integer("posts", 12));
        for (int i = 0; i < posts; ++i) {
            const size_t at = i % 3 == 0 ? n - 1 - std::min<size_t>(n - 1, static_cast<size_t>(i / 3)) : rng_.below(static_cast<uint32_t>(n));
            CellPos c;
            if (pick(plan_.rooms[at], false, c)) {
                plan_.posts.push_back(c);
            }
        }
        std::stable_sort(plan_.posts.begin(), plan_.posts.end(), [&](const CellPos& a, const CellPos& b) {
            return steps_[idx(a.x, a.y)] < steps_[idx(b.x, b.y)];
        });
    }

    // Traps lie where people walk, but there is always a way round every one of them.
    void traps() {
        const int count = roll(static_cast<int>(kind_.integer("traps.count.0", 0)), static_cast<int>(kind_.integer("traps.count.1", 0)));
        const size_t choices = kind_.count("traps.things");
        if (count <= 0 || choices == 0) {
            return;
        }
        std::vector<CellPos> cells;
        std::vector<float> score;
        std::vector<size_t> order;
        for (size_t i = 0; i < plan_.rooms.size(); ++i) {
            const SiteRoom& r = plan_.rooms[i];
            const float weight = static_cast<float>(kind_.number(("roles." + r.role + ".trapWeight").c_str(), 1.0));
            if (weight <= 0.0f) {
                continue;
            }
            for (const CellPos& c : freeCells(r)) {
                bool byDoor = false;
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        byDoor = byDoor || plan_.at(c.x + dx, c.y + dy) == SiteCell::Door;
                    }
                }
                order.push_back(cells.size());
                cells.push_back(c);
                score.push_back(rng_.unit() * weight * (byDoor ? 1.6f : 1.0f));
            }
        }
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return score[a] > score[b]; });
        int laid = 0;
        for (const size_t i : order) {
            const CellPos c = cells[i];
            if (laid >= count) {
                break;
            }
            bool crowded = false;
            for (const SiteProp& p : plan_.props) {
                crowded = crowded || (p.trap && std::abs(p.cell.x - c.x) + std::abs(p.cell.y - c.y) < 4);
            }
            if (crowded) {
                continue;
            }
            taken_[idx(c.x, c.y)] |= 2;
            if (!allReached()) {
                taken_[idx(c.x, c.y)] = 0;
                continue;
            }
            SiteProp p;
            p.def = kind_.textAt("traps.things", rng_.below(static_cast<uint32_t>(choices)));
            p.cell = c;
            p.trap = true;
            plan_.props.push_back(p);
            ++laid;
        }
    }

    // ---- Any way round ----------------------------------------------------------------------------------------------

    void turn() {
        const bool flip = chance(0.5) && wants_.uses.empty();  // the room beside a quest's thing stays on its left
        const int quarters = static_cast<int>(rng_.below(4));
        const SitePlan from = plan_;
        const int w = from.width;
        const int h = from.height;
        const bool swap = (quarters & 1) != 0;
        plan_.width = swap ? h : w;
        plan_.height = swap ? w : h;
        const auto cell = [&](CellPos c) {
            int x = flip ? w - 1 - c.x : c.x;
            int y = c.y;
            switch (quarters) {  // clockwise, as Rot4 counts
                case 1: { const int t = x; x = y; y = w - 1 - t; break; }
                case 2: x = w - 1 - x; y = h - 1 - y; break;
                case 3: { const int t = x; x = h - 1 - y; y = t; break; }
                default: break;
            }
            return CellPos{x, y, 0};
        };
        const auto facing = [&](Rot4 r) {
            return siteGenTurn(flip && (r == Rot4::East || r == Rot4::West) ? siteGenTurn(r, 2) : r, quarters);
        };
        const auto rect = [&](CellPos c, int sx, int sy) {
            const CellPos a = cell(c);
            const CellPos b = cell(CellPos{c.x + sx - 1, c.y + sy - 1, 0});
            return CellRect{std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x) + 1, std::abs(a.y - b.y) + 1, 0};
        };
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const CellPos c = cell(CellPos{x, y, 0});
                plan_.cells[idx(c.x, c.y)] = from.cells[static_cast<size_t>(y * w + x)];
            }
        }
        for (SiteRoom& r : plan_.rooms) {
            r.rect = rect(CellPos{r.rect.minX, r.rect.minY, 0}, r.rect.sizeX, r.rect.sizeY);
            r.inward = facing(r.inward);
        }
        for (SiteProp& p : plan_.props) {
            const CellRect r = rect(p.cell, p.sizeX, p.sizeY);
            p.cell = CellPos{r.minX, r.minY, 0};
            p.sizeX = r.sizeX;
            p.sizeY = r.sizeY;
            p.rot = facing(p.rot);
        }
        for (SiteLootSpot& l : plan_.loot) {
            l.cell = cell(l.cell);
        }
        for (std::vector<CellPos>* list : {&plan_.posts, &plan_.clues, &plan_.extra, &plan_.deep}) {
            for (CellPos& c : *list) {
                c = cell(c);
            }
        }
        plan_.entrance = cell(plan_.entrance);
        plan_.entranceSide = facing(plan_.entranceSide);
    }
};

}  // namespace

std::vector<uint8_t> siteOpenSky(const SitePlan& plan) {
    std::vector<uint8_t> sky(plan.cells.size(), 0);
    std::vector<CellPos> queue;
    const auto reach = [&](int x, int y) {
        const SiteCell c = plan.at(x, y);
        if (x < 0 || y < 0 || x >= plan.width || y >= plan.height || c == SiteCell::Wall || c == SiteCell::Door) {
            return;
        }
        uint8_t& there = sky[static_cast<size_t>(y * plan.width + x)];
        if (there == 0) {
            there = 1;
            queue.push_back(CellPos{x, y, 0});
        }
    };
    for (int y = 0; y < plan.height; ++y) {
        for (int x = 0; x < plan.width; ++x) {
            const SiteCell c = plan.at(x, y);
            const bool edge = x == 0 || y == 0 || x == plan.width - 1 || y == plan.height - 1;
            if (c == SiteCell::Outside || (edge && c != SiteCell::Wall && c != SiteCell::Door)) {
                reach(x, y);
            }
        }
    }
    for (size_t at = 0; at < queue.size(); ++at) {
        const CellPos from = queue[at];
        for (int d = 0; d < 4; ++d) {
            reach(from.x + kSiteGenStepX[d], from.y + kSiteGenStepY[d]);
        }
    }
    return sky;
}

bool sitePlanSound(const SitePlan& plan, std::string& why) {
    const size_t n = plan.cells.size();
    if (plan.width <= 0 || plan.height <= 0 || n != static_cast<size_t>(plan.width * plan.height) || plan.rooms.empty()) {
        why = "the plan is empty";
        return false;
    }
    const auto at = [&](int x, int y) { return static_cast<size_t>(y * plan.width + x); };
    const auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < plan.width && y < plan.height; };
    std::vector<uint8_t> blocked(n, 0);
    for (size_t i = 0; i < n; ++i) {
        const bool outside = plan.cells[i] == SiteCell::Outside;
        blocked[i] = plan.cells[i] == SiteCell::Wall || (outside && !plan.ringOpen) ? 1 : 0;
    }
    if (!inside(plan.entrance.x, plan.entrance.y) || plan.cells[at(plan.entrance.x, plan.entrance.y)] == SiteCell::Wall) {
        why = "the entrance is shut";
        return false;
    }
    blocked[at(plan.entrance.x, plan.entrance.y)] = 0;
    for (const SiteProp& p : plan.props) {
        for (int y = p.cell.y; y < p.cell.y + p.sizeY; ++y) {
            for (int x = p.cell.x; x < p.cell.x + p.sizeX; ++x) {
                if (!inside(x, y) || blocked[at(x, y)] != 0 || plan.cells[at(x, y)] == SiteCell::Door) {
                    why = p.def + " stands in a wall, a door or another thing";
                    return false;
                }
                blocked[at(x, y)] = p.overhead ? 0 : 1;
            }
        }
    }
    std::vector<uint8_t> seen(n, 0);
    std::vector<CellPos> queue{plan.entrance};
    seen[at(plan.entrance.x, plan.entrance.y)] = 1;
    for (size_t i = 0; i < queue.size(); ++i) {
        for (int d = 0; d < 4; ++d) {
            const int x = queue[i].x + kSiteGenStepX[d];
            const int y = queue[i].y + kSiteGenStepY[d];
            if (inside(x, y) && blocked[at(x, y)] == 0 && seen[at(x, y)] == 0) {
                seen[at(x, y)] = 1;
                queue.push_back(CellPos{x, y, 0});
            }
        }
    }
    for (size_t i = 0; i < n; ++i) {
        if (blocked[i] == 0 && seen[i] == 0) {
            why = "a cell inside can't be walked to";
            return false;
        }
    }
    const auto reached = [&](const std::vector<CellPos>& cells) {
        return std::all_of(cells.begin(), cells.end(), [&](const CellPos& c) { return inside(c.x, c.y) && seen[at(c.x, c.y)] != 0; });
    };
    if (plan.deep.empty() || plan.clues.empty() || !reached(plan.deep) || !reached(plan.clues) || !reached(plan.extra) || !reached(plan.posts)) {
        why = "a spot for a guard, a clue or a quest's thing can't be walked to";
        return false;
    }
    for (const SiteLootSpot& l : plan.loot) {
        if (!inside(l.cell.x, l.cell.y) || seen[at(l.cell.x, l.cell.y)] == 0) {
            why = "loot can't be walked to";
            return false;
        }
    }
    return true;
}

SitePlan makeSitePlan(const DefDatabase& defs, const Def& kind, uint64_t seed, const SitePlanWants& wants) {
    SitePlan plan;
    for (int i = 0; i < kSiteGenTries; ++i) {
        SiteDrawing drawing(defs, kind, splitMix64(seed + static_cast<uint64_t>(i) * 0x9E3779B97F4A7C15ULL), wants);
        if (drawing.draw(plan)) {
            return plan;
        }
    }
    return SitePlan{};
}

}  // namespace colony
