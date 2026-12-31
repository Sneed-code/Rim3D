#include "ColonySim/Loose.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Where a loose thing bends, read from its own skeleton (docs/design/loose-things.md, "Joints").
namespace colony::loose {

namespace {

V3 limbLess(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float limbDot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 limbCross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float limbLong(const V3& a) { return std::sqrt(limbDot(a, a)); }
V3 limbUnit(const V3& a, const V3& otherwise) {
    const float l = limbLong(a);
    return l > 1e-5f ? V3{a.x / l, a.y / l, a.z / l} : otherwise;
}

// "LeftForeArm_01" is "left", "fore", "arm"; and the whole of it without its marks, for the long words.
struct LimbName {
    std::vector<std::string> words;
    std::string all;
};
LimbName limbName(const std::string& bone) {
    LimbName name;
    std::string word;
    const auto end = [&name, &word]() {
        if (!word.empty()) name.words.push_back(word);
        word.clear();
    };
    for (size_t i = 0; i < bone.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(bone[i]);
        if (std::isalpha(c) == 0) {
            end();
            continue;
        }
        if (std::isupper(c) != 0 && i > 0 && std::islower(static_cast<unsigned char>(bone[i - 1])) != 0) end();
        const char small = static_cast<char>(std::tolower(c));
        word += small;
        name.all += small;
    }
    end();
    return name;
}

const JointKind* limbKind(const std::string& bone, const Rules& rules) {
    const LimbName name = limbName(bone);
    for (const JointKind& kind : rules.joints) {
        for (const std::string& word : kind.words) {
            // A short word must stand alone ("ear" is not in "forearm"), a long one may be part of another.
            if (word.size() >= 5 ? name.all.find(word) != std::string::npos : std::find(name.words.begin(), name.words.end(), word) != name.words.end()) {
                return &kind;
            }
        }
    }
    return nullptr;
}

// A body in a robe: what its bones hold is part flesh, part cloth that lies loosely about it, and a leg nobody ever sees may have no
// flesh at all. For how it falls it is what is in the robe: the skin near its bone, and a plain rod where there is none.
void limbUndress(const std::vector<Bone>& bones, const std::vector<uint8_t>& drapes, const std::vector<const JointKind*>& kinds, std::vector<std::vector<V3>>& skins) {
    const size_t n = bones.size();
    for (size_t i = 0; i < n; ++i) {
        if (drapes[i] != 0) continue;
        std::vector<V3>& skin = skins[i];
        if (skin.size() < 12) {
            // The next bone of the limb, a good way on.
            for (size_t k = i + 1; k < n; ++k) {
                const V3 way = limbLess(bones[k].at, bones[i].at);
                const float l = limbLong(way);
                if (bones[k].parent != static_cast<int>(i) || drapes[k] != 0 || kinds[i] == nullptr || kinds[i]->way == JointKind::Way::Fixed || l < 0.2f) continue;
                const V3 side = limbUnit(limbCross(way, std::fabs(way.z) > 0.7f * l ? V3{1.0f, 0.0f, 0.0f} : V3{0.0f, 0.0f, 1.0f}), {1.0f, 0.0f, 0.0f});
                const V3 over = limbUnit(limbCross(way, side), {0.0f, 1.0f, 0.0f});
                for (int end = 0; end < 2; ++end) {
                    for (int turn = 0; turn < 8; ++turn) {
                        const float a = 0.785398f * static_cast<float>(turn);
                        const float x = std::cos(a) * l * (end == 0 ? 0.18f : 0.13f);
                        const float y = std::sin(a) * l * (end == 0 ? 0.18f : 0.13f);
                        const float t = end == 0 ? 0.08f : 0.95f;
                        skin.push_back({bones[i].at.x + way.x * t + side.x * x + over.x * y, bones[i].at.y + way.y * t + side.y * x + over.y * y,
                                        bones[i].at.z + way.z * t + side.z * x + over.z * y});
                    }
                }
                break;
            }
            continue;
        }
        V3 middle;
        for (const V3& p : skin) {
            const float share = 1.0f / static_cast<float>(skin.size());
            middle = {middle.x + p.x * share, middle.y + p.y * share, middle.z + p.z * share};
        }
        const V3 along = limbUnit(limbLess(middle, bones[i].at), {0.0f, 0.0f, 1.0f});
        const auto off = [&](const V3& p) {
            const V3 from = limbLess(p, middle);
            const float t = limbDot(from, along);
            return limbLong({from.x - along.x * t, from.y - along.y * t, from.z - along.z * t});
        };
        std::vector<float> far;
        far.reserve(skin.size());
        for (const V3& p : skin) far.push_back(off(p));
        std::vector<float> sorted = far;
        const auto half = sorted.begin() + static_cast<std::ptrdiff_t>(sorted.size() * 2 / 5);
        std::nth_element(sorted.begin(), half, sorted.end());
        const float most = 1.25f * *half;
        size_t kept = 0;
        for (size_t p = 0; p < skin.size(); ++p) {
            if (far[p] <= most) skin[kept++] = skin[p];
        }
        skin.resize(kept);
    }
}

}  // namespace

Limbs readLimbs(const std::vector<Bone>& bones, const Rules& rules, int most) {
    Limbs limbs;
    const size_t n = bones.size();
    limbs.partOf.assign(n, 0);
    limbs.drapes.assign(n, 0);
    if (n == 0) return limbs;

    // Which bones move as one. Each group is known by its first bone.
    std::vector<size_t> head(n);
    std::vector<const JointKind*> kinds(n);
    std::vector<std::vector<V3>> skins(n);
    for (size_t i = 0; i < n; ++i) {
        head[i] = i;
        kinds[i] = limbKind(bones[i].name, rules);
        // Cloth holds nothing up and is no part of the body's shape. Whatever hangs from it is cloth too.
        const int up = bones[i].parent;
        limbs.drapes[i] = (kinds[i] != nullptr && kinds[i]->way == JointKind::Way::Drape) || (up >= 0 && static_cast<size_t>(up) < i && limbs.drapes[static_cast<size_t>(up)] != 0) ? 1 : 0;
        if (limbs.drapes[i] == 0) skins[i] = bones[i].skin;
    }
    const auto parentOf = [&](size_t group) -> size_t {
        const int p = bones[group].parent;
        return p < 0 || static_cast<size_t>(p) >= group ? group : head[static_cast<size_t>(p)];
    };
    const auto merge = [&](size_t from, size_t to) {
        for (size_t& h : head) h = h == from ? to : h;
        skins[to].insert(skins[to].end(), skins[from].begin(), skins[from].end());
        skins[from].clear();
    };
    const auto extent = [](const std::vector<V3>& points) {
        if (points.size() < 4) return 0.0f;
        V3 lo = points[0], hi = points[0];
        for (const V3& p : points) {
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        return limbLong(limbLess(hi, lo));
    };
    if (std::find(limbs.drapes.begin(), limbs.drapes.end(), uint8_t{1}) != limbs.drapes.end()) limbUndress(bones, limbs.drapes, kinds, skins);
    std::vector<V3> everything;
    for (const auto& s : skins) everything.insert(everything.end(), s.begin(), s.end());
    if (everything.empty() && std::find(limbs.drapes.begin(), limbs.drapes.end(), uint8_t{1}) != limbs.drapes.end()) {
        // Nothing but cloth (an empty robe): it is a thing like any other.
        std::fill(limbs.drapes.begin(), limbs.drapes.end(), uint8_t{0});
        for (size_t i = 0; i < n; ++i) {
            skins[i] = bones[i].skin;
            everything.insert(everything.end(), skins[i].begin(), skins[i].end());
        }
    }
    if (everything.empty()) return limbs;
    const float whole = extent(everything);

    // More than one root: they are one piece all the same.
    for (size_t i = 1; i < n; ++i) {
        if (parentOf(i) == i) merge(i, 0);
    }
    // The bones of twists and helpers bend nothing.
    for (size_t i = 1; i < n; ++i) {
        if (limbs.drapes[i] != 0 || (kinds[i] != nullptr && kinds[i]->way == JointKind::Way::Fixed)) merge(i, parentOf(i));
    }
    // The fingers of a hand curl as one.
    const auto finger = [&](size_t i) { return kinds[i] != nullptr && kinds[i]->way == JointKind::Way::Finger; };
    for (size_t i = 1; i < n; ++i) {
        if (head[i] != i || !finger(i)) continue;
        const size_t up = parentOf(i);
        if (up != 0 && finger(up)) {
            merge(i, up);
            continue;
        }
        for (size_t k = 1; k < i; ++k) {
            if (head[k] == k && finger(k) && parentOf(k) == up) {
                merge(i, k);
                break;
            }
        }
    }
    // What has no skin of its own, or is small for the size of the thing, goes with its parent.
    const auto groups = [&]() {
        std::vector<size_t> now;
        for (size_t i = 0; i < n; ++i) {
            if (head[i] == i) now.push_back(i);
        }
        return now;
    };
    for (;;) {
        const std::vector<size_t> now = groups();
        if (now.size() < 2) break;
        size_t least = 0;
        float size = 1e9f;
        for (const size_t g : now) {
            if (g == 0) continue;
            const float e = extent(skins[g]);
            if (e < size) {
                size = e;
                least = g;
            }
        }
        const float root = extent(skins[0]);
        if (root < std::max(0.12f * whole, 0.02f)) {
            // A root with no flesh on it (an animal's "Armature"): it is one with the biggest thing on it.
            size_t big = 0;
            float bigger = -1.0f;
            for (const size_t g : now) {
                if (g != 0 && parentOf(g) == 0 && extent(skins[g]) > bigger) {
                    bigger = extent(skins[g]);
                    big = g;
                }
            }
            if (big == 0) break;
            merge(big, 0);
            continue;
        }
        if (static_cast<int>(now.size()) <= std::max(most, 1) && size >= std::max(0.09f * whole, 0.02f)) break;
        merge(least, parentOf(least));
    }

    // One part each, parents first.
    const std::vector<size_t> now = groups();
    std::vector<int> number(n, 0);
    for (size_t i = 0; i < now.size(); ++i) number[now[i]] = static_cast<int>(i);
    for (size_t i = 0; i < n; ++i) limbs.partOf[i] = number[head[i]];
    std::vector<V3> middles(now.size());
    std::vector<V3> starts(now.size());
    for (size_t i = 0; i < now.size(); ++i) {
        const std::vector<V3>& skin = skins[now[i]];
        for (const V3& p : skin) {
            const float share = 1.0f / static_cast<float>(skin.size());
            middles[i] = {middles[i].x + p.x * share, middles[i].y + p.y * share, middles[i].z + p.z * share};
        }
        // Fingers side by side turn about the middle of their knuckles.
        int count = 0;
        V3 sum;
        const size_t up = parentOf(now[i]);
        for (size_t b = 0; b < n; ++b) {
            if (head[b] != now[i] || bones[b].parent < 0 || (i > 0 && head[static_cast<size_t>(bones[b].parent)] != up)) continue;
            sum = {sum.x + bones[b].at.x, sum.y + bones[b].at.y, sum.z + bones[b].at.z};
            ++count;
        }
        starts[i] = count > 0 && i > 0 ? V3{sum.x / static_cast<float>(count), sum.y / static_cast<float>(count), sum.z / static_cast<float>(count)} : bones[now[i]].at;
    }
    for (size_t i = 0; i < now.size(); ++i) {
        const size_t g = now[i];
        Part part;
        part.shape = std::make_shared<Shape>(makeShape(skins[g].data(), skins[g].size()));
        if (i > 0) {
            Joint& joint = part.joint;
            joint.parent = number[parentOf(g)];
            const size_t up = static_cast<size_t>(joint.parent);
            joint.at = starts[i];
            // Which way it runs: to the biggest thing that hangs on it, else to the middle of its own skin.
            V3 to = middles[i];
            float bigger = 0.0f;
            for (size_t k = i + 1; k < now.size(); ++k) {
                const float e = extent(skins[now[k]]);
                if (parentOf(now[k]) == g && e > bigger) {
                    bigger = e;
                    to = starts[k];
                }
            }
            const V3 along = limbUnit(limbLess(to, starts[i]), {0.0f, 0.0f, 1.0f});
            const V3 before = limbUnit(up == 0 && limbLong(limbLess(starts[i], starts[0])) < 1e-3f ? limbLess(starts[i], middles[0]) : limbLess(starts[i], starts[up]), along);
            const V3 pin = limbCross(before, along);
            const float bent = std::atan2(limbLong(pin), limbDot(before, along));
            const JointKind* kind = kinds[g];
            // A joint nobody named that is clearly bent as it stands (a hock) goes that way too.
            const bool hinge = kind != nullptr ? kind->way != JointKind::Way::Ball : bent > 0.45f;
            const float bend = kind != nullptr ? kind->bend : hinge ? std::min(bent + 0.9f, 2.4f) : 0.5f;
            if (kind != nullptr && kind->way == JointKind::Way::Finger) {
                // Toes are drawn at any angle to their foot: they curl a little back and a good way in.
                joint.axis = limbUnit(pin, {0.0f, 0.0f, 1.0f});
                joint.low = -std::clamp(bent, 0.15f, 0.6f);
                joint.high = std::clamp(bend - bent, 0.4f, 1.4f);
                joint.swing = 0.1f;
            } else if (hinge && limbLong(pin) > 0.03f && bent < 2.0f) {
                // From straight, never past it, to as far as it goes. It stands bent already by `bent`.
                joint.axis = limbUnit(pin, {0.0f, 0.0f, 1.0f});
                joint.low = -std::min(bent, 2.6f);
                joint.high = std::max(bend - bent, 0.1f);
                joint.swing = 0.07f;
            } else {
                joint.axis = along;
                joint.swing = hinge ? std::min(bend, 0.6f) : bend;
                joint.high = kind != nullptr ? kind->twist : 0.25f;
                joint.low = -joint.high;
            }
        }
        limbs.parts.push_back(std::move(part));
    }
    return limbs;
}

std::array<int, 2> hangWay(const std::string& shape, const Rules& rules) {
    const std::string all = limbName(shape).all;
    for (size_t k = 0; k < rules.hangs.size(); ++k) {
        for (size_t w = 0; w < rules.hangs[k].ways.size(); ++w) {
            for (const std::string& word : rules.hangs[k].ways[w].words) {
                if (all.find(word) != std::string::npos) return {static_cast<int>(k), static_cast<int>(w)};
            }
        }
    }
    return {-1, 0};
}

Hangs readHangs(const std::vector<ShapeMove>& shapes, const Rules& rules) {
    Hangs found;
    found.of.assign(shapes.size(), {-1, 0});
    std::vector<int> number(rules.hangs.size(), -1);
    std::vector<std::array<int, 2>> named;
    for (const ShapeMove& shape : shapes) named.push_back(hangWay(shape.name, rules));
    for (size_t k = 0; k < rules.hangs.size(); ++k) {
        const HangKind& kind = rules.hangs[k];
        Hang hang;
        std::vector<std::array<int, 2>> mine;  // the shape, and its way
        float farthest = 0.0f;
        const ShapeMove* biggest = nullptr;
        for (size_t w = 0; w < kind.ways.size(); ++w) {
            Hang::Way way;
            way.kind = kind.ways[w];
            bool any = false;
            for (size_t i = 0; i < shapes.size(); ++i) {
                const float far = limbLong(shapes[i].moves);
                if (named[i][0] != static_cast<int>(k) || named[i][1] != static_cast<int>(w) || far < 1e-4f) continue;
                // Shapes that show one way together add up; its tip is what the biggest of them moves most.
                way.moves = {way.moves.x + shapes[i].moves.x, way.moves.y + shapes[i].moves.y, way.moves.z + shapes[i].moves.z};
                if (far > farthest) {
                    farthest = far;
                    hang.tip = shapes[i].tip;
                    hang.part = shapes[i].part;
                    biggest = &shapes[i];
                }
                mine.push_back({static_cast<int>(i), static_cast<int>(hang.ways.size())});
                any = true;
            }
            if (any) hang.ways.push_back(std::move(way));
        }
        if (hang.ways.empty()) continue;
        if (biggest != nullptr && !biggest->skin.empty()) {
            // Its outermost points every way round.
            for (int x = -1; x <= 1; ++x) {
                for (int y = -1; y <= 1; ++y) {
                    for (int z = -1; z <= 1; ++z) {
                        const std::array<V3, 2>* out = nullptr;
                        float most = -1e9f;
                        for (const auto& p : biggest->skin) {
                            const float far = p[0].x * static_cast<float>(x) + p[0].y * static_cast<float>(y) + p[0].z * static_cast<float>(z);
                            if (far > most && limbLong(p[1]) > 0.5f * farthest) {
                                most = far;
                                out = &p;
                            }
                        }
                        if (out != nullptr && (x != 0 || y != 0 || z != 0)) hang.edges.push_back(*out);
                    }
                }
            }
        }
        for (size_t o = 0; o < k; ++o) {
            if (!kind.on.empty() && rules.hangs[o].name == kind.on) hang.on = number[o];
        }
        if (hang.on >= 0) hang.carried = found.hangs[static_cast<size_t>(hang.on)].ways[0].moves;
        number[k] = static_cast<int>(found.hangs.size());
        for (const auto& m : mine) found.of[static_cast<size_t>(m[0])] = {number[k], m[1]};
        found.hangs.push_back(std::move(hang));
    }
    return found;
}

V3 openingAxis(const V3& hinge, const V3& jawMiddle, const V3& headMiddle) {
    return limbUnit(limbCross(limbLess(headMiddle, hinge), limbLess(jawMiddle, hinge)), {0.0f, 1.0f, 0.0f});
}

}  // namespace colony::loose
