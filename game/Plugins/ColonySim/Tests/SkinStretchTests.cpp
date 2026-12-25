#include "ColonySim/SkinStretch.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace colony::stretch;

namespace {

constexpr float kFrame = 1.0f / 30.0f;

Path stretchStraight() { return Path::through({{0, 0, 0}, {0, 0, 0.2f}, {0, 0, 0.4f}, {0, 0, 0.6f}}, 32); }

Load stretchEgg(float at, float speed) { return {at, 0.068f, 0.053f, 0.1f, speed}; }

// The egg goes down the whole path at 8 cm a second; what the skin did at each frame is handed to `look`.
template <class Look>
Tube stretchRun(const Skin& skin, Look&& look, float to = 0.75f) {
    Tube tube(0.6f);
    for (float at = -0.1f; at < to; at += 0.08f * kFrame) {
        const Load egg = stretchEgg(at, 0.08f);
        tube.step(kFrame, {egg}, skin);
        look(tube, egg);
    }
    return tube;
}

}  // namespace

TEST_CASE("stretching skin: the bulge goes along with the thing and never lets it through") {
    const Skin skin;
    const Path path = stretchStraight();
    bool through = false, late = false;
    stretchRun(skin, [&](const Tube& tube, const Load& egg) {
        float most = 0.0f, where = 0.0f;
        for (float s = 0.0f; s <= 0.6f; s += 0.005f) {
            if (tube.swell(s) > most) {
                most = tube.swell(s);
                where = s;
            }
            // Skin 3 cm from the path at rest, right over the egg.
            const Moved m = tube.move({0.03f, 0, s}, 1.0f, path, skin);
            const float slim = egg.radiusAt(m.p.z);
            through = through || m.p.x < slim;
        }
        late = late || (egg.at > 0.1f && egg.at < 0.5f && std::fabs(where - egg.at) > 0.03f);
    });
    CHECK_FALSE(through);
    CHECK_FALSE(late);
}

TEST_CASE("stretching skin: the flesh keeps its volume, so near skin moves far and far skin little") {
    Skin skin;
    skin.keep = 1.0f;
    const Path path = stretchStraight();
    Tube tube(0.6f);
    for (int i = 0; i < 60; ++i) {
        tube.step(kFrame, {stretchEgg(0.3f, 0.0f)}, skin);
    }
    const float r = tube.swell(0.3f);
    const auto out = [&](float x) { return tube.move({x, 0, 0.3f}, 1.0f, path, skin).p.x; };
    CHECK(r >= 0.052f);
    // The ring between 3 and 9 cm has the area it had.
    CHECK(out(0.09f) * out(0.09f) - out(0.03f) * out(0.03f) == doctest::Approx(0.09f * 0.09f - 0.03f * 0.03f).epsilon(0.02));
    CHECK(out(0.03f) - 0.03f > 2.5f * (out(0.12f) - 0.12f));
}

TEST_CASE("stretching skin: it springs back past its rest, then lies still and costs nothing") {
    const Skin skin;
    float lowest = 0.0f;
    Tube tube = stretchRun(skin, [&](const Tube& t, const Load&) {
        for (const float r : t.swells()) {
            lowest = std::min(lowest, r);
        }
    }, 0.66f);
    CHECK(lowest < -0.003f);
    CHECK_FALSE(tube.still());
    int frames = 0;
    while (!tube.still() && frames < 300) {
        tube.step(kFrame, {}, skin);
        ++frames;
    }
    CHECK(frames > 5);
    CHECK(frames < 90);
    const V3 p{0.03f, 0.01f, 0.3f};
    const Moved m = tube.move(p, 1.0f, stretchStraight(), skin);
    CHECK(m.p.x == p.x);
    CHECK(m.p.y == p.y);
    CHECK(m.p.z == p.z);
    CHECK(m.round == 1.0f);
}

TEST_CASE("stretching skin: the stretch it reports is the stretch there is") {
    const Skin skin;
    const Path path = stretchStraight();
    Tube tube(0.6f);
    for (int i = 0; i < 40; ++i) {
        tube.step(kFrame, {stretchEgg(0.2f + 0.08f * kFrame * static_cast<float>(i), 0.08f)}, skin);
    }
    const auto far = [](const V3& a, const V3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); };
    for (float s = 0.15f; s < 0.45f; s += 0.03f) {
        const V3 p{0.04f, 0, s}, up{0.04f, 0, s + 0.001f}, round{0.04f * std::cos(0.02f), 0.04f * std::sin(0.02f), s};
        const Moved m = tube.move(p, 1.0f, path, skin);
        CHECK(m.along == doctest::Approx(far(m.p, tube.move(up, 1.0f, path, skin).p) / far(p, up)).epsilon(0.04));
        CHECK(m.round == doctest::Approx(far(m.p, tube.move(round, 1.0f, path, skin).p) / far(p, round)).epsilon(0.04));
    }
}

TEST_CASE("stretching skin: the same at 20 and at 60 frames a second") {
    const Skin skin;
    std::vector<float> ends;
    for (const int fps : {20, 60}) {
        Tube tube(0.6f);
        for (int i = 0; i < 4 * fps; ++i) {
            tube.step(1.0f / static_cast<float>(fps), {stretchEgg(0.05f + 0.08f * static_cast<float>(i + 1) / static_cast<float>(fps), 0.08f)}, skin);
        }
        ends.push_back(tube.swell(0.25f));
        ends.push_back(tube.swell(0.45f));
    }
    CHECK(std::fabs(ends[0] - ends[2]) < 0.002f);
    CHECK(std::fabs(ends[1] - ends[3]) < 0.002f);
}

TEST_CASE("stretching skin: lips are laid on the thing, and a jaw opens no further than it must") {
    const Path path = stretchStraight();
    const Load egg = stretchEgg(0.3f, 0.0f);
    const V3 in = outOf({0.02f, 0.01f, 0.32f}, egg, path, 0.004f);
    CHECK(std::sqrt(in.x * in.x + in.y * in.y) >= egg.radiusAt(in.z));
    const V3 clear = outOf({0.08f, 0, 0.3f}, egg, path, 0.004f);
    CHECK(clear.x == 0.08f);
    const float open = openFor([](float o) { return o >= 0.37f; });
    CHECK(open >= 0.37f);
    CHECK(open < 0.38f);
    CHECK(openFor([](float) { return true; }) == 0.0f);
}
