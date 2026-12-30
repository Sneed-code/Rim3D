#include "ColonySim/ClothVec.h"
#include "ColonySim/GlideCloth.h"

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../Source/ColonySim/Private/ProcgenJson.h"

using namespace colony::cloth;

namespace {

SailRest sailFile(const std::string& name) {
    std::ifstream in(std::string(COLONY_DATA_DIR) + "/gliders/" + name + ".json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const nlohmann::json json = nlohmann::json::parse(text.str(), nullptr, false);
    SailRest rest;
    if (!json.is_object()) {
        return rest;
    }
    rest.rows = json["rows"].get<int>();
    rest.columns = json["columns"].get<int>();
    rest.kind = json["kind"].get<std::string>() == "Poled" ? SailKind::Poled : json["kind"].get<std::string>() == "Wing" ? SailKind::Wing : SailKind::Round;
    rest.fabric = json["fabric"].get<std::string>();
    rest.battens = json["battens"].get<std::vector<float>>();
    const std::vector<float> p = json["points"].get<std::vector<float>>();
    for (size_t n = 0; n + 2 < p.size(); n += 3) {
        rest.points.push_back({p[n], p[n + 1], p[n + 2]});
    }
    return rest;
}

Fabric sailFabric(const std::string& name) {
    std::ifstream in(std::string(COLONY_DATA_DIR) + "/defs/Rules/ClothRules.json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    Rules rules;
    std::string error;
    CHECK(readRules(text.str(), rules, error));
    const Fabric* fabric = rules.fabric(name);
    CHECK(fabric != nullptr);
    return fabric ? *fabric : Fabric{};
}

const char* const kSailNames[] = {"Glider_Cloth", "Glider_Patched", "Glider_Delta", "Glider_Canopy", "Parachute_Round"};

struct SailRun {
    SailRest rest;
    Sail sail;
    SailPose pose;
    explicit SailRun(const std::string& name) : rest(sailFile(name)) {
        CHECK(rest.valid());
        sail.start(rest, sailFabric(rest.fabric), 7);
        pose.air = {0.0f, 8.0f, 2.5f};
        pose.seconds = 1.0f / 60.0f;
    }
    void open(float seconds) {
        for (float t = 0.0f; t < seconds; t += pose.seconds) {
            const float open = std::min(1.0f, t / 0.6f);
            const float spread = 0.1f + 0.9f * (1.0f - (1.0f - open) * (1.0f - open));
            pose.span = spread;
            sail.fly(pose, open);
        }
        pose.span = 1.0f;
    }
    // The furthest any drawn point is from where it lies at rest.
    float off() const {
        float most = 0.0f;
        for (size_t n = 0; n < rest.points.size(); ++n) {
            most = std::max(most, distance(sail.points()[n], rest.points[n]));
        }
        return most;
    }
    bool sound() const {
        for (const Vec& p : sail.points()) {
            if (!std::isfinite(p.x + p.y + p.z) || length(p) > 12.0f) {
                return false;
            }
        }
        for (const Vec& n : sail.normals()) {
            if (std::fabs(length(n) - 1.0f) > 1e-3f) {
                return false;
            }
        }
        return true;
    }
};

}  // namespace

TEST_CASE("glider cloth: it unfolds as real cloth, fills out, and then only ripples") {
    for (const char* name : kSailNames) {
        CAPTURE(name);
        SailRun run(name);
        run.open(0.25f);
        CHECK(run.sail.real());
        CHECK(run.sound());
        CHECK(run.off() > 0.4f);  // still half folded
        run.open(1.0f);
        CHECK(run.sail.real());
        CHECK(run.off() < 0.35f);
        for (int n = 0; n < 60; ++n) {
            run.sail.fly(run.pose, 1.0f);
        }
        CHECK_FALSE(run.sail.real());
        CHECK(run.off() < 0.06f);
        CHECK(run.sail.rips().empty());
    }
}

TEST_CASE("glider cloth: shot through it rips from its free edge, and the edges part") {
    for (const char* name : kSailNames) {
        CAPTURE(name);
        SailRun run(name);
        run.open(2.6f);
        const int whole = run.sail.version();
        const size_t triangles = run.sail.triangles().size();
        run.pose.torn = 0.5f;
        run.sail.fly(run.pose, 1.0f);
        const float first = run.sail.rips().front().down ? run.sail.rips().front().to - run.sail.rips().front().from : 0.0f;
        for (int n = 0; n < 60; ++n) {
            run.sail.fly(run.pose, 1.0f);
        }
        CHECK(run.sail.version() > whole);
        CHECK(run.sail.triangles().size() > triangles);
        CHECK(run.sail.rips().size() >= 3);
        CHECK(run.sail.rips().front().to - run.sail.rips().front().from > first + 0.1f);  // it ran, it was not just there
        CHECK(run.sail.real());
        CHECK(run.sound());
        // The two edges of the first rip, at the free end: apart by more than a hand.
        const size_t grid = run.rest.points.size();
        const size_t end = run.rest.kind == SailKind::Wing ? 0U : static_cast<size_t>(run.rest.columns - 1);
        float widest = 0.0f;
        for (size_t t = 0; t < 3; ++t) {
            const size_t edge = grid + t * 2U * static_cast<size_t>(run.rest.columns) + end;
            widest = std::max(widest, distance(run.sail.points()[edge], run.sail.points()[edge + static_cast<size_t>(run.rest.columns)]));
        }
        CHECK(widest > 0.05f);
        CHECK(run.off() < 1.6f);
        // Far away only the ripple is left, but it stays torn.
        run.pose.real = false;
        for (int n = 0; n < 60; ++n) {
            run.sail.fly(run.pose, 1.0f);
        }
        CHECK_FALSE(run.sail.real());
        CHECK(run.sail.rips().size() >= 3);
        CHECK(run.sound());
    }
}

TEST_CASE("glider cloth: put away on the ground it folds, stays above the ground and ends in the bag") {
    for (const char* name : kSailNames) {
        CAPTURE(name);
        SailRun run(name);
        run.open(2.6f);
        run.pose.air = {1.0f, 2.0f, 0.0f};
        run.pose.ground = -1.9f;
        const float seconds = foldSeconds(run.rest.kind);
        float lowest = 10.0f, highestLate = -10.0f, widestLate = 0.0f;
        for (float t = 0.0f; t < seconds; t += run.pose.seconds) {
            const float part = t / seconds;
            const FoldPose fold = foldPose(run.rest.kind, part);
            run.pose.span = fold.span;
            run.pose.chord = fold.chord;
            run.pose.high = fold.high;
            run.sail.fold(run.pose, part);
            CHECK(run.sound());
            for (const Vec& p : run.sail.points()) {
                lowest = std::min(lowest, p.z);
                if (part > 0.6f && part < 0.65f) {
                    highestLate = std::max(highestLate, p.z);
                    widestLate = std::max(widestLate, std::fabs(p.x));
                }
            }
        }
        CHECK(lowest > -1.96f);
        if (run.rest.kind == SailKind::Poled) {
            CHECK(widestLate < 1.0f);  // folded together
        } else {
            float top = 0.0f;
            for (const Vec& p : run.rest.points) {
                top = std::max(top, p.z);
            }
            CHECK(highestLate < top - 1.5f);  // it came down
        }
        run.sail.fold(run.pose, 1.0f);
        for (const Vec& p : run.sail.points()) {
            CHECK(length(p) < 1.0f);
        }
    }
}

TEST_CASE("glider cloth: the drawn sheet has no holes when whole and its torn edges take their pictures from beside them") {
    for (const char* name : kSailNames) {
        CAPTURE(name);
        SailRun run(name);
        run.sail.fly(run.pose, 1.0f);
        const size_t cells = static_cast<size_t>((run.rest.rows - 1) * (run.rest.columns - 1));
        CHECK(run.sail.triangles().size() == cells * 6);
        for (size_t n = 0; n < run.sail.points().size(); ++n) {
            CHECK(run.sail.source()[n] >= 0);
            CHECK(run.sail.source()[n] < run.rest.rows * run.rest.columns);
            CHECK(run.sail.aside()[n] >= 0.0f);
            CHECK(run.sail.aside()[n] < 1.0f);
        }
    }
    SailRun chute("Parachute_Round");
    chute.open(1.0f);
    CHECK(chute.sail.lineEnds().size() == 28);
    const size_t last = chute.rest.points.size() - static_cast<size_t>(chute.rest.columns);
    CHECK(distance(chute.sail.points()[0], chute.sail.points()[last]) < 1e-3f);  // it closes round
}
