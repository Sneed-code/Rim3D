// Talk scenes that film themselves (docs/design/scenes.md "Talks"): every camera sees the face it is there for, with bodies
// of every size and in every kind of place, and the sim puts people where that works.
#include "ColonySim/CityGround.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Film.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TalkScene.h"
#include "ColonySim/TalkSight.h"
#include "ColonySim/Things.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// The tests are built without exceptions, so there is no REQUIRE: the test ends here instead.
#define TALK_NEED(...)                                      \
    do {                                                    \
        const bool talkOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(talkOk);                                      \
        if (!talkOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> talkDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return defs;
}

// A few boxes on flat ground.
struct TalkBoxes : FilmSight {
    std::vector<FilmBox> boxes;
    float ceiling = 100.0f;
    bool blocked(const FilmVec& p, float r) const override {
        return p.z - r < -0.02f || p.z + r > ceiling || std::any_of(boxes.begin(), boxes.end(), [&](const FilmBox& b) {
                   return p.x + r > b.low.x && p.x - r < b.high.x && p.y + r > b.low.y && p.y - r < b.high.y && p.z + r > b.low.z && p.z - r < b.high.z;
               });
    }
    bool clear(const FilmVec& a, const FilmVec& b, float r) const override {
        for (int i = 0; i <= 60; ++i) {
            const float t = static_cast<float>(i) / 60.0f;
            if (blocked(FilmVec{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}, r)) {
                return false;
            }
        }
        return true;
    }
};

float talkTestApart(const FilmVec& p, const TalkShape& s) {
    const FilmVec d{s.b.x - s.a.x, s.b.y - s.a.y, s.b.z - s.a.z};
    const float len = d.x * d.x + d.y * d.y + d.z * d.z;
    const float t = len > 1e-8f ? std::clamp(((p.x - s.a.x) * d.x + (p.y - s.a.y) * d.y + (p.z - s.a.z) * d.z) / len, 0.0f, 1.0f) : 0.0f;
    return std::hypot(p.x - s.a.x - d.x * t, p.y - s.a.y - d.y * t, p.z - s.a.z - d.z * t) - s.r;
}

struct TalkVerdict {
    int inside = 0;   // the camera stands in something
    int hidden = 0;   // whoever speaks (or hears a voice) can't be seen
    int outside = 0;  // or isn't in the picture
    int looked = 0;
    std::string first;
};

// Another pair of eyes than the planner's: walks along every line of sight in small steps, all through the film, and asks
// whether whoever speaks at that moment is seen.
TalkVerdict talkWatch(const TalkPlan& plan, const std::vector<TalkBody>& bodies, const FilmSight& sight) {
    TalkVerdict out;
    const std::vector<TalkShape> shapes = talkShapes(bodies);
    FilmPlaces places;
    for (const TalkBody& b : bodies) {
        if (!b.key.empty()) {
            places.people.push_back(FilmPerson{b.key, b.face, b.chest});
        }
    }
    for (float at = 0.05f; at < plan.film.seconds; at += 0.25f) {
        const FilmView view = filmView(plan.film, at, FilmStage{}, places);
        ++out.looked;
        const auto tell = [&](int& count, const char* what) {
            ++count;
            if (out.first.empty()) {
                out.first = std::string(what) + " at " + std::to_string(at) + " in " + plan.film.shots[static_cast<size_t>(view.shot)].name;
            }
        };
        if (sight.blocked(view.camera, 0.12f) || std::any_of(shapes.begin(), shapes.end(), [&](const TalkShape& s) { return talkTestApart(view.camera, s) < 0.15f; })) {
            tell(out.inside, "inside something");
            continue;
        }
        // Somebody the shot is about: the last word of its name.
        const std::string& name = plan.film.shots[static_cast<size_t>(view.shot)].name;
        const std::string key = name.substr(name.rfind(' ') + 1);
        for (size_t i = 0; i < bodies.size(); ++i) {
            const TalkBody& b = bodies[i];
            if (b.key != key) {
                continue;
            }
            const float dx = view.camera.x - b.face.x;
            const float dy = view.camera.y - b.face.y;
            const float flat = std::max(0.01f, std::hypot(dx, dy));
            const FilmVec skin{b.face.x + dx / flat * 0.05f * b.height, b.face.y + dy / flat * 0.05f * b.height, b.face.z};
            bool seen = true;
            for (int k = 0; k <= 150 && seen; ++k) {
                const float t = static_cast<float>(k) / 150.0f;
                const FilmVec p{view.camera.x + (skin.x - view.camera.x) * t, view.camera.y + (skin.y - view.camera.y) * t, view.camera.z + (skin.z - view.camera.z) * t};
                seen = !sight.blocked(p, 0.0f) && std::none_of(shapes.begin(), shapes.end(), [&](const TalkShape& s) { return !(s.body == static_cast<int>(i) && s.head) && talkTestApart(p, s) < 0.0f; });
            }
            if (!seen) {
                tell(out.hidden, "hidden");
            }
            const FilmVec f{view.look.x - view.camera.x, view.look.y - view.camera.y, view.look.z - view.camera.z};
            const float far = std::hypot(f.x, f.y, f.z);
            const FilmVec d{skin.x - view.camera.x, skin.y - view.camera.y, skin.z - view.camera.z};
            const float deep = (d.x * f.x + d.y * f.y + d.z * f.z) / far;
            const float side = (d.x * f.y - d.y * f.x) / std::hypot(f.x, f.y);
            const float up = std::sqrt(std::max(0.0f, d.x * d.x + d.y * d.y + d.z * d.z - deep * deep - side * side));
            const float wide = std::tan(view.fov * 0.00872664626f);
            // However the picture leans, to either side.
            const float leanSin = std::fabs(std::sin(view.roll * 0.0174532925f));
            if (deep <= 0.0f || std::fabs(side) + up * leanSin > deep * wide || up + std::fabs(side) * leanSin > deep * wide / 2.39f) {
                tell(out.outside, "out of the picture");
            }
        }
    }
    return out;
}

TalkBody talkPerson(const char* key, float x, float y, float height, float toX, float toY) {
    TalkBody b;
    b.key = key;
    b.feet = FilmVec{x, y, 0.0f};
    b.height = height;
    b.toX = toX;
    b.toY = toY;
    poseTalkBody(b);
    return b;
}

struct TalkTrial {
    Film base;
    TalkScript script;
    TalkRules rules;
};
TalkTrial talkTrial() {
    const Def& def = *talkDefs()->find("Scenes", "TalkTrial");
    return TalkTrial{readFilm(def), readTalk(def), readTalkRules(*talkDefs())};
}

// A talk in which every technique finds its moment, and then some.
TalkScript talkAllTechniques() {
    TalkScript out;
    out.people = {"you", "them"};
    const auto say = [&](const char* who, const char* text, const char* mood, const char* answer) {
        TalkLine line;
        line.who = who;
        line.text = text;
        line.mood = mood;
        line.answer = answer;
        out.lines.push_back(line);
    };
    say("them", "You found the door, then. Good.", "warm", "");
    say("them", "Does anybody know that you came here tonight?", "plain", "");
    say("them", "There was a second ship. It never landed anywhere.", "serious", "surprised");
    say("them", "And I would forget I heard that, if I were you.", "cold", "");
    say("them", "People who remember it do not grow old. I have buried four of them.", "cold", "");
    say("them", "Something has been wrong in this house since the spring.", "uneasy", "");
    say("them", "My brother went down to look. I packed him bread for the way.", "sad", "sad");
    say("them", "You were on it! You let them die!", "angry", "afraid");
    say("them", "Do not stand there and look at me like that!", "angry", "");
    say("them", "Please. Put out the lamp. They can see the lamp.", "afraid", "");
    say("them", "You have his eyes, do you know that.", "love", "");
    say("them", "Go home now. Mind the step.", "warm", "");
    return out;
}
bool talkUsed(const TalkPlan& plan, const char* name) { return std::find(plan.used.begin(), plan.used.end(), name) != plan.used.end(); }

}  // namespace

TEST_CASE("talk: a def of lines becomes a film that fits") {
    const TalkTrial trial = talkTrial();
    CHECK(talkProblems(trial.base, trial.script, trial.rules).empty());
    const TalkBoxes open;
    const std::vector<TalkBody> bodies{talkPerson("you", 1.2f, 0.0f, 1.7f, -1.0f, 0.0f), talkPerson("them", 0.0f, 0.0f, 1.8f, 1.0f, 0.0f)};
    const TalkPlan plan = planTalk(trial.base, trial.script, bodies, open, trial.rules);
    for (const std::string& problem : filmProblems(plan.film)) {
        INFO(problem);
        CHECK(false);
    }
    CHECK(plan.unsure == 0);
    CHECK(plan.notes.empty());
    CHECK(plan.film.shots.size() >= 8);
    float end = 0.0f;
    for (const FilmShot& shot : plan.film.shots) {
        CHECK(shot.start == doctest::Approx(end));
        CHECK(shot.seconds >= 0.5f);
        end = shot.start + shot.seconds;
        if (std::getenv("TALK_PRINT") != nullptr) {
            std::printf("%5.1f %4.1fs %-16s lens %.0f  cam %.2f %.2f %.2f  %s\n", static_cast<double>(shot.start), static_cast<double>(shot.seconds), shot.name.c_str(), static_cast<double>(shot.lens),
                        static_cast<double>(shot.camera.at.x), static_cast<double>(shot.camera.at.y), static_cast<double>(shot.camera.at.z), shot.lines.empty() ? "" : shot.lines.front().text.c_str());
        }
    }
    CHECK(plan.film.seconds == doctest::Approx(end));
    // Every line is there from its first word to its last, without a gap.
    const FilmPlaces places{{}, {}, {{"you", bodies[0].face, bodies[0].chest}, {"them", bodies[1].face, bodies[1].chest}}};
    for (const TalkLine& line : trial.script.lines) {
        float shown = 0.0f;
        for (float at = 0.0f; at < plan.film.seconds; at += 0.05f) {
            const FilmView view = filmView(plan.film, at, FilmStage{}, places);
            shown += view.line != nullptr && view.line->text == line.text ? 0.05f : 0.0f;
        }
        CHECK(shown == doctest::Approx(talkLineSeconds(line, trial.rules)).epsilon(0.05));
    }
    // The camera stays on one side of the two.
    for (const FilmShot& shot : plan.film.shots) {
        CHECK(shot.camera.at.y * plan.film.shots.front().camera.at.y > 0.0f);
    }
    const TalkVerdict seen = talkWatch(plan, bodies, open);
    INFO(seen.first);
    CHECK(seen.inside + seen.hidden + seen.outside == 0);
    // The same again is the same film.
    const TalkPlan again = planTalk(trial.base, trial.script, bodies, open, trial.rules);
    TALK_NEED(again.film.shots.size() == plan.film.shots.size());
    for (size_t i = 0; i < again.film.shots.size(); ++i) {
        CHECK(again.film.shots[i].camera.at.x == plan.film.shots[i].camera.at.x);
    }
}

TEST_CASE("talk: every camera technique comes by itself when its moment does") {
    const TalkTrial trial = talkTrial();
    const TalkBoxes open;
    const std::vector<TalkBody> two{talkPerson("you", 1.2f, 0.0f, 1.7f, -1.0f, 0.0f), talkPerson("them", 0.0f, 0.0f, 1.8f, 1.0f, 0.0f)};
    const float eyes = two[1].face.z;
    const auto away = [&](const FilmVec& at, size_t who) { return std::hypot(at.x - two[who].face.x, at.y - two[who].face.y, at.z - two[who].face.z); };
    std::vector<std::string> ever;
    const auto talkOf = [&](std::vector<std::array<const char*, 4>> lines) {  // who, text, mood, answer
        TalkScript script;
        script.people = {"you", "them"};
        for (const auto& [who, text, mood, answer] : lines) {
            TalkLine line;
            line.who = who;
            line.text = text;
            line.mood = mood;
            line.answer = answer;
            script.lines.push_back(line);
        }
        TalkPlan plan = planTalk(trial.base, script, two, open, trial.rules);
        ever.insert(ever.end(), plan.used.begin(), plan.used.end());
        CHECK(filmProblems(plan.film).empty());
        CHECK(plan.unsure == 0);
        return plan;
    };
    const auto shotOf = [](const TalkPlan& plan, const char* name) {
        const std::string part = std::string(" ") + name + " ";
        const auto it = std::find_if(plan.film.shots.begin(), plan.film.shots.end(), [&](const FilmShot& s) { return s.name.find(part) != std::string::npos; });
        INFO(name);
        CHECK(it != plan.film.shots.end());
        return it == plan.film.shots.end() ? FilmShot{} : *it;
    };
    const char* mild = "The stairs are at the back of the house.";
    SUBCASE("each of them") {
        const FilmShot threat = shotOf(talkOf({{"them", mild, "", ""}, {"them", "You will leave it where it is.", "cold", ""}, {"them", mild, "", ""}}), "threat");
        CHECK(threat.camera.at.z < eyes - 0.25f);
        const TalkPlan told = talkOf({{"them", mild, "", ""}, {"them", "The ship was never lost. We sank it.", "serious", "surprised"}, {"them", mild, "", ""}});
        const FilmShot secret = shotOf(told, "secret");
        CHECK(away(secret.cameraTo.at, 1) < away(secret.camera.at, 1) * 0.88f);
        const FilmShot hit = shotOf(told, "hit");
        CHECK(hit.name.ends_with(" you"));
        CHECK(hit.seconds >= 1.5f);
        const FilmShot weak = shotOf(talkOf({{"them", mild, "", ""}, {"them", "They are still down there.", "afraid", ""}, {"them", mild, "", ""}}), "weak");
        CHECK(weak.camera.at.z > eyes + 0.2f);
        const FilmShot alone = shotOf(talkOf({{"them", mild, "", ""}, {"them", "He would have been nine in the spring.", "sad", ""}, {"them", mild, "", ""}}), "alone");
        CHECK(away(alone.cameraTo.at, 1) > away(alone.camera.at, 1) * 1.05f);
        const FilmShot crooked = shotOf(talkOf({{"them", mild, "", ""}, {"them", "That door was shut when I came in.", "uneasy", ""}, {"them", mild, "", ""}}), "crooked");
        CHECK(crooked.rollTo > 3.0f);
        CHECK(crooked.rollTo < 8.0f);
        const FilmShot quarrel = shotOf(talkOf({{"them", "You had one thing to do!", "angry", ""}, {"them", "One thing, and you slept!", "angry", ""}, {"them", mild, "", ""}}), "quarrel");
        CHECK(quarrel.shake > 1.0f);
        const FilmShot tender = shotOf(talkOf({{"them", mild, "", ""}, {"them", "I kept your coat.", "love", ""}, {"them", mild, "", ""}}), "tender");
        CHECK(tender.lens >= 85.0f);
        shotOf(talkOf({{"them", mild, "", ""}, {"them", "It is good to have you here.", "warm", ""}, {"them", mild, "", ""}}), "together");
        shotOf(talkOf({{"them", "Put it on the table.", "cold", ""}, {"them", "I did not ask for your reasons, and I have no use for them today or on any other day.", "cold", ""}, {"them", mild, "", ""}}), "apart");
        const FilmShot parting = shotOf(talkOf({{"them", mild, "", ""}, {"them", "Mind the step.", "warm", ""}}), "parting");
        CHECK(away(parting.cameraTo.at, 1) > away(parting.camera.at, 1));
        const TalkPlan grave = talkOf({{"them", mild, "", ""}, {"them", "Then may they find you first.", "serious", ""}});
        CHECK(shotOf(grave, "lastword").seconds > 3.0f);
        const FilmShot silence = shotOf(talkOf({{"them", "Did you close the gate behind you?", "", ""}, {"them", mild, "", ""}}), "silence");
        CHECK(silence.name.ends_with(" you"));
        const TalkPlan high = talkOf({{"them", mild, "", ""}, {"them", mild, "", ""}, {"them", "You were on it! You let them die!", "afraid", "afraid"}, {"them", mild, "", ""}, {"them", mild, "", ""}});
        shotOf(high, "peak");
        const FilmShot blow = shotOf(high, "blow");
        CHECK(blow.name.ends_with(" you"));
        CHECK(blow.lensTo < blow.lens * 0.95f);
        // The face stays as big while the lens goes against the move.
        CHECK(blow.lensTo / blow.lens == doctest::Approx(away(blow.cameraTo.at, 0) / away(blow.camera.at, 0)).epsilon(0.06));
        for (const TalkTechnique& t : trial.rules.techniques) {
            INFO(t.name);
            CHECK(std::find(ever.begin(), ever.end(), t.name) != ever.end());
        }
    }
    SUBCASE("other words, another film") {
        const TalkPlan before = talkOf({{"them", mild, "", ""}, {"them", "I sold your horse.", "", ""}, {"them", mild, "", ""}});
        CHECK(before.used == std::vector<std::string>{"parting"});
        CHECK(talkUsed(talkOf({{"them", mild, "", ""}, {"them", "I sold your horse.", "cold", ""}, {"them", mild, "", ""}}), "threat"));
        CHECK(talkUsed(talkOf({{"them", mild, "", ""}, {"them", "I sold your horse. Do you mind?", "", ""}, {"them", mild, "", ""}}), "silence"));
        CHECK(talkUsed(talkOf({{"them", mild, "", ""}, {"them", "I sold your horse.", "", "sad"}, {"them", mild, "", ""}}), "hit"));
    }
    SUBCASE("asked for by name") {
        TalkScript script = trial.script;
        script.lines[1].shot = "crooked";
        CHECK(talkProblems(trial.base, script, trial.rules).empty());
        CHECK(planTalk(trial.base, script, two, open, trial.rules).film.shots[2].name.find("crooked") != std::string::npos);
        script.lines[1].shot = "upside down";
        CHECK(talkProblems(trial.base, script, trial.rules).size() == 1);
    }
    SUBCASE("a voice: whoever hears it is shown, and nobody looms") {
        const TalkPlan plan = talkOf({{"radio", mild, "", ""}, {"radio", "They have found the ship.", "serious", "afraid"}, {"radio", "Stay where you are.", "cold", ""}, {"radio", mild, "", ""}});
        CHECK(shotOf(plan, "secret").name.ends_with(" you"));
        CHECK_FALSE(talkUsed(plan, "threat"));
        // One person, a voice, and nothing but grave lines: still no picture that is held for ever.
        TalkScript alone;
        alone.people = {"you"};
        for (int i = 0; i < 12; ++i) {
            TalkLine line;
            line.who = "radio";
            line.text = "They are at the gate now, and there are more of them than yesterday.";
            line.mood = "serious";
            alone.lines.push_back(line);
        }
        for (const FilmShot& shot : planTalk(trial.base, alone, {two[0]}, open, trial.rules).film.shots) {
            CHECK(shot.seconds < trial.rules.holdSeconds + 5.0f);
        }
    }
    SUBCASE("all in one talk: none wears out, none is hurried") {
        const TalkPlan plan = planTalk(trial.base, talkAllTechniques(), two, open, trial.rules);
        CHECK(filmProblems(plan.film).empty());
        for (const FilmShot& shot : plan.film.shots) {
            if (std::getenv("TALK_PRINT") != nullptr) {
                std::printf("%5.1f %4.1fs %-24s lens %.0f-%.0f  cam %.2f %.2f %.2f  %s\n", static_cast<double>(shot.start), static_cast<double>(shot.seconds), shot.name.c_str(), static_cast<double>(shot.lens),
                            static_cast<double>(shot.lensTo), static_cast<double>(shot.camera.at.x), static_cast<double>(shot.camera.at.y), static_cast<double>(shot.camera.at.z), shot.lines.empty() ? "" : shot.lines.back().text.c_str());
            }
            CHECK(std::hypot(shot.cameraTo.at.x - shot.camera.at.x, shot.cameraTo.at.y - shot.camera.at.y, shot.cameraTo.at.z - shot.camera.at.z) < 0.35f * shot.seconds);
            CHECK(shot.seconds >= 1.2f);
        }
        for (const TalkTechnique& t : trial.rules.techniques) {
            CHECK((t.most == 0 || std::count(plan.used.begin(), plan.used.end(), t.name) <= t.most));
        }
        const TalkVerdict seen = talkWatch(plan, two, open);
        INFO(seen.first);
        CHECK(seen.inside + seen.hidden + seen.outside == 0);
    }
}

TEST_CASE("talk: small to huge, winged, tailed, horned and heavy bodies are all seen") {
    const TalkTrial trial = talkTrial();
    const TalkBoxes open;
    const TalkScript all = talkAllTechniques();
    int films = 0;
    int techniques = 0;
    int unsure = 0;
    int bad = 0;
    std::string first;
    const TalkStand stand = [](FilmVec& at, float) { at.z = 0.0f; return true; };
    for (const float mine : {0.9f, 1.2f, 1.5f, 1.7f, 2.0f, 2.35f, 2.7f}) {
        for (const float theirs : {0.9f, 1.2f, 1.5f, 1.8f, 2.1f, 2.7f}) {
            for (int kind = 0; kind < 5; ++kind) {
                std::vector<TalkBody> bodies{talkPerson("you", 2.5f, 1.0f, mine, -1.0f, 0.0f), talkPerson("them", 0.0f, 0.0f, theirs, 1.0f, 0.0f)};
                TalkBody& b = bodies[static_cast<size_t>(kind % 2)];
                b.wings = kind == 1 || kind == 2;
                b.tail = kind == 1 || kind == 3;
                b.horns = kind == 2;
                b.girth = kind == 3 ? 1.6f : 1.0f;
                bodies[1].seated = bodies[1].fixed = kind == 4;
                const TalkStaged staged = stageTalk(trial.base, trial.script, bodies, open, stand, trial.rules);
                TALK_NEED(staged.ok);
                CHECK(staged.walk);
                const TalkPlan plan = planTalk(trial.base, trial.script, staged.bodies, open, trial.rules, &staged.from);
                TalkVerdict seen = talkWatch(plan, staged.bodies, open);
                if (seen.first.empty()) {
                    const TalkPlan rich = planTalk(trial.base, all, staged.bodies, open, trial.rules);
                    seen = talkWatch(rich, staged.bodies, open);
                    unsure += rich.unsure;
                    techniques += static_cast<int>(rich.used.size());
                }
                ++films;
                unsure += plan.unsure;
                if (seen.inside + seen.hidden + seen.outside > 0) {
                    ++bad;
                    first = first.empty() ? seen.first + " (" + std::to_string(mine) + " and " + std::to_string(theirs) + ", kind " + std::to_string(kind) + ")" : first;
                }
            }
        }
    }
    INFO(first);
    CHECK(films == 210);
    CHECK(techniques > 210 * 8);  // of some twelve: the bodies hardly ever rule one out
    CHECK(unsure == 0);
    CHECK(bad == 0);
}

TEST_CASE("talk: a wall, a shelf or a third person in the way sends the camera elsewhere, or the people") {
    const TalkTrial trial = talkTrial();
    const std::vector<TalkBody> two{talkPerson("you", 1.2f, 0.0f, 1.7f, -1.0f, 0.0f), talkPerson("them", 0.0f, 0.0f, 1.8f, 1.0f, 0.0f)};
    SUBCASE("a wall close on the side it would take") {
        TalkBoxes wall;
        const TalkPlan open = planTalk(trial.base, trial.script, two, wall, trial.rules);
        const float side = open.film.shots.front().camera.at.y > 0.0f ? 1.0f : -1.0f;
        wall.boxes.push_back(side > 0.0f ? FilmBox{{-5.0f, 0.5f, 0.0f}, {5.0f, 0.8f, 3.0f}} : FilmBox{{-5.0f, -0.8f, 0.0f}, {5.0f, -0.5f, 3.0f}});
        const TalkPlan plan = planTalk(trial.base, trial.script, two, wall, trial.rules);
        CHECK(plan.unsure == 0);
        CHECK(plan.film.shots.front().camera.at.y * side < 0.0f);
        const TalkVerdict seen = talkWatch(plan, two, wall);
        INFO(seen.first);
        CHECK(seen.inside + seen.hidden + seen.outside == 0);
    }
    SUBCASE("somebody stands behind a shoulder") {
        const TalkBoxes open;
        std::vector<TalkBody> crowd = two;
        for (const float y : {-0.75f, 0.75f}) {
            crowd.push_back(talkPerson("", 1.6f, y, 1.9f, -1.0f, 0.0f));
            crowd.push_back(talkPerson("", -0.5f, y, 1.9f, 1.0f, 0.0f));
        }
        const TalkPlan plan = planTalk(trial.base, trial.script, crowd, open, trial.rules);
        CHECK(plan.unsure == 0);
        const TalkVerdict seen = talkWatch(plan, crowd, open);
        INFO(seen.first);
        CHECK(seen.inside + seen.hidden + seen.outside == 0);
    }
    SUBCASE("a closet: they step out of it") {
        TalkBoxes closet;
        closet.ceiling = 2.8f;
        // Walls round 1.5 m by 1.1 m, open to the front (+x).
        closet.boxes = {{{-0.6f, -0.6f, 0.0f}, {-0.4f, 0.6f, 3.0f}}, {{-0.6f, 0.45f, 0.0f}, {1.9f, 0.65f, 3.0f}}, {{-0.6f, -0.65f, 0.0f}, {1.9f, -0.45f, 3.0f}}};
        const TalkStand stand = [&](FilmVec& at, float radius) {
            at.z = 0.0f;
            return !closet.blocked(FilmVec{at.x, at.y, 1.0f}, radius);
        };
        const TalkStaged staged = stageTalk(trial.base, trial.script, two, closet, stand, trial.rules);
        TALK_NEED(staged.ok);
        CHECK(staged.unsure == 0);
        CHECK(std::fabs(staged.bodies[1].feet.x) > 0.3f);
        const TalkPlan plan = planTalk(trial.base, trial.script, staged.bodies, closet, trial.rules);
        const TalkVerdict seen = talkWatch(plan, staged.bodies, closet);
        INFO(seen.first);
        CHECK(seen.inside + seen.hidden + seen.outside == 0);
    }
}

TEST_CASE("talk: one person and a voice, and three people") {
    const TalkTrial trial = talkTrial();
    const TalkBoxes open;
    TalkScript alone;
    alone.people = {"you"};
    for (const char* text : {"Are you there?", "Good. Then listen, because I can only say it once.", "They have found the ship."}) {
        TalkLine line;
        line.who = "radio";
        line.text = text;
        alone.lines.push_back(line);
    }
    const std::vector<TalkBody> one{talkPerson("you", 0.0f, 0.0f, 1.7f, 1.0f, 0.0f)};
    const TalkPlan plan = planTalk(trial.base, alone, one, open, trial.rules);
    CHECK(plan.unsure == 0);
    const TalkVerdict seen = talkWatch(plan, one, open);
    INFO(seen.first);
    CHECK(seen.inside + seen.hidden + seen.outside == 0);

    TalkScript three = trial.script;
    three.people = {"you", "them", "third"};
    TalkLine more;
    more.who = "third";
    more.to = "them";
    more.text = "You always say that.";
    more.mood = "cold";
    three.lines.insert(three.lines.begin() + 2, more);
    Film base = trial.base;
    base.speakers.push_back(FilmSpeaker{"third", "Third", {1.0f, 1.0f, 1.0f}, false, false});
    const TalkStand stand = [](FilmVec& at, float) { at.z = 0.0f; return true; };
    const TalkStaged staged = stageTalk(base, three, {talkPerson("you", 4.0f, 0.0f, 1.7f, -1.0f, 0.0f), talkPerson("them", 0.0f, 0.0f, 1.8f, 1.0f, 0.0f), talkPerson("third", 0.0f, 6.0f, 2.3f, 1.0f, 0.0f)}, open,
                                        stand, trial.rules);
    TALK_NEED(staged.ok);
    const TalkPlan trio = planTalk(base, three, staged.bodies, open, trial.rules);
    CHECK(trio.unsure == 0);
    const TalkVerdict all = talkWatch(trio, staged.bodies, open);
    INFO(all.first);
    CHECK(all.inside + all.hidden + all.outside == 0);
}

TEST_CASE("film: a hand-made shot with something in the way is turned until it is clear, a clear one stays") {
    Film film;
    film.solids = {};
    for (int i = 0; i < 2; ++i) {
        FilmShot shot;
        shot.name = i == 0 ? "clear" : "shut";
        shot.start = 5.0f * static_cast<float>(i);
        shot.camera = FilmPoint{"", FilmVec{i == 0 ? 3.0f : -2.0f, 0.0f, 1.6f}};
        shot.cameraTo = shot.camera;
        shot.look = shot.lookTo = FilmPoint{"face", FilmVec{}};
        film.shots.push_back(shot);
    }
    film.seconds = 10.0f;
    TalkBoxes boxes;
    boxes.boxes.push_back(FilmBox{{-1.2f, -0.4f, 0.0f}, {-0.8f, 0.4f, 2.2f}});
    FilmPlaces places;
    places.face = FilmVec{0.0f, 0.0f, 1.6f};
    FilmStage stage;
    stage.backX = -6.0f;
    const std::vector<std::string> told = mendFilm(film, stage, places, boxes);
    CHECK(told.size() == 1);
    CHECK(film.shots[0].camera.at.x == 3.0f);
    const FilmVec now = film.shots[1].camera.at;
    CHECK(boxes.clear(now, FilmVec{0.0f, 0.0f, 1.6f}, 0.03f));
    CHECK(std::hypot(now.x + 2.0f, now.y, now.z - 1.6f) < 1.5f);
    CHECK(mendFilm(film, stage, places, boxes).empty());
}

// ---- On the game's own maps -----------------------------------------------------------------------

namespace {

struct TalkMapGame {
    std::unique_ptr<Sim> home;
    Sim* sim = nullptr;
    Entity hero = kNoEntity;
    Entity other = kNoEntity;

    void people() {
        for (const auto [e, who, pos] : sim->things().registry().view<const Colonist, const Position>().each()) {
            (void)pos;
            hero = who.protagonist ? e : hero;
        }
        for (const auto [e, who, pos] : sim->things().registry().view<const Colonist, const Position>().each()) {
            (void)pos;
            other = !who.protagonist ? e : other;
        }
    }
    void put(Entity who, float x, float y, int level = 0) {
        Position& p = sim->things().registry().get<Position>(who);
        p.x = x;
        p.y = y;
        p.level = static_cast<int8_t>(level);
        Mover& m = sim->things().registry().get<Mover>(who);
        m.path.clear();
        m.next = 0;
    }
    void build(Entity who, float height, float weight, const char* lineage) {
        PawnLooks& looks = sim->things().registry().get<PawnLooks>(who);
        std::string error;
        looks.lineage = lineage;
        looks.height = height / 1.8f;
        looks.weight = weight;
    }
};

TalkMapGame talkGame(bool flat, int size, uint64_t seed) {
    TalkMapGame g;
    SimSettings s;
    s.seed = seed;
    s.mapSize = size;
    s.flatMap = flat;
    s.scenario = "Crashlanded";
    g.home = std::make_unique<Sim>(s, talkDefs());
    g.sim = g.home.get();
    g.people();
    if (flat) {
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                g.sim->plants().remove(CellPos{x, y, 0});
            }
        }
    }
    return g;
}

struct TalkTally {
    int asked = 0;
    int refused = 0;
    int unsure = 0;    // talks with a shot no clear view was found for
    int bad = 0;       // talks in which the other eyes found a fault
    int moved = 0;
    double worstMs = 0.0;
    double allMs = 0.0;
    double richMs = 0.0;  // planning once the talk with every technique
    double richWorstMs = 0.0;
    int techniques = 0;
    std::string first;
    std::string why;
};

// A talk where the two stand now, as the game does it: the sim places them, Unreal plans with the bodies there.
void talkHere(TalkMapGame& g, TalkTally& t, const std::string& where) {
    ++t.asked;
    const Position was = g.sim->things().registry().get<Position>(g.other);
    std::string error;
    const auto began = std::chrono::steady_clock::now();
    if (!g.home->startTalk("TalkTrial", {g.other}, error)) {
        ++t.refused;
        t.why = t.why.empty() ? where + ": " + error : t.why;
        return;
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    t.worstMs = std::max(t.worstMs, ms);
    t.allMs += ms;
    const Position now = g.sim->things().registry().get<Position>(g.other);
    t.moved += std::hypot(now.x - was.x, now.y - was.y) > 0.3f ? 1 : 0;
    const TalkStaging& staged = g.sim->talkStaging();
    StageFrame frame;
    frame.x = staged.markX;
    frame.y = staged.markY;
    frame.level = staged.level;
    frame.z = g.sim->map().heightAt(frame.x, frame.y, frame.level);
    std::vector<TalkBody> bodies;
    std::vector<Entity> cast;
    FilmVec from;
    for (const TalkStaging::Person& p : staged.people) {
        TalkBody b = talkBodyOf(*g.sim, p.pawn, frame, p.key);
        if (cast.empty()) {
            from = b.feet;
            b.feet = FilmVec{};
        }
        b.toX = p.toX;
        b.toY = p.toY;
        poseTalkBody(b);
        bodies.push_back(b);
        cast.push_back(p.pawn);
    }
    for (const TalkBody& b : talkBystanders(*g.sim, frame, cast)) {
        bodies.push_back(b);
    }
    const TalkTrial trial = talkTrial();
    const TalkMapSight sight(*g.sim, frame);
    const TalkPlan plan = planTalk(trial.base, trial.script, bodies, sight, trial.rules, staged.walk ? &from : nullptr);
    TalkVerdict seen = talkWatch(plan, bodies, sight);
    const auto richBegan = std::chrono::steady_clock::now();
    const TalkPlan rich = planTalk(trial.base, talkAllTechniques(), bodies, sight, trial.rules);
    const double richMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - richBegan).count();
    t.richMs += richMs;
    t.richWorstMs = std::max(t.richWorstMs, richMs);
    t.techniques += static_cast<int>(rich.used.size());
    t.unsure += plan.unsure + rich.unsure > 0 ? 1 : 0;
    if (seen.first.empty()) {
        seen = talkWatch(rich, bodies, sight);
    }
    const bool bad = seen.inside + seen.hidden + seen.outside > 0;
    t.bad += bad ? 1 : 0;
    if ((bad || plan.unsure > 0) && t.first.empty()) {
        t.first = where + ": " + (bad ? seen.first : plan.notes.empty() ? "in the one with every technique" : plan.notes.front());
    }
    if ((bad || plan.unsure > 0) && std::getenv("TALK_PRINT") != nullptr) {
        std::printf("  %s: %s | %s | staged unsure %d\n", where.c_str(), seen.first.c_str(), plan.notes.empty() ? "" : plan.notes.front().c_str(), staged.unsure);
        for (const TalkBody& b : bodies) {
            std::printf("     %-5s at %.2f, %.2f eyes %.2f to %.2f, %.2f tall %.2f%s%s\n", b.key.c_str(), b.feet.x, b.feet.y, b.face.z, b.toX, b.toY, b.height, b.seated ? " seated" : "", b.fixed ? " fixed" : "");
        }
    }
}

void talkTell(const char* name, const TalkTally& t) {
    if (std::getenv("TALK_PRINT") != nullptr) {
        std::printf("%-22s %3d talks, %d refused (%s), %d with an unsure shot, %d seen wrong, %d moved, %.0f ms usual, %.0f ms worst; %.1f techniques a talk, %.0f ms, %.0f worst; %s\n", name, t.asked, t.refused, t.why.c_str(), t.unsure, t.bad,
                    t.moved, t.allMs / std::max(1, t.asked), t.worstMs, static_cast<double>(t.techniques) / std::max(1, t.asked), t.richMs / std::max(1, t.asked), t.richWorstMs, t.first.c_str());
    }
}

struct TalkBuild {
    float height;
    float weight;
    const char* lineage;
};
constexpr TalkBuild kTalkBuilds[] = {{1.7f, 0.0f, "Baseline"}, {0.95f, 0.0f, "Baseline"}, {2.7f, 0.9f, "Baseline"}, {1.75f, 0.0f, "Serpentrix"}, {1.9f, 0.4f, "Harpy"}, {1.5f, -0.6f, "Baseline"}};

}  // namespace

TEST_CASE("talk: a map's walls, tables, trees and ceilings are in the way as they stand") {
    TalkMapGame g = talkGame(true, 64, 7);
    TALK_NEED(g.other != kNoEntity);
    g.sim->things().spawn("Wall", CellPos{20, 20, 0});
    g.sim->things().spawn("Table2x2", CellPos{24, 20, 0});
    TALK_NEED(g.sim->plants().place(CellPos{20, 26, 0}, talkDefs()->idOf("Things", "Plant_TreeOak"), 1.0f));
    StageFrame frame;
    frame.x = 22.0f;
    frame.y = 22.0f;
    const TalkMapSight sight(*g.sim, frame);
    const auto at = [&](float x, float y, float z) { return frame.toStage(x, y, z); };
    CHECK(sight.blocked(at(20.5f, 20.5f, 1.5f), 0.1f));
    CHECK_FALSE(sight.clear(at(19.0f, 20.5f, 1.6f), at(22.5f, 20.5f, 1.6f), 0.03f));
    CHECK(sight.clear(at(19.0f, 19.5f, 1.6f), at(22.5f, 19.5f, 1.6f), 0.03f));
    CHECK(sight.blocked(at(24.9f, 20.9f, 0.5f), 0.1f));
    CHECK_FALSE(sight.blocked(at(24.9f, 20.9f, 1.5f), 0.1f));
    float tx = 0.0f;
    float ty = 0.0f;
    float radius = 0.0f;
    TALK_NEED(g.sim->map().trunkAt(CellPos{20, 26, 0}, tx, ty, radius));
    CHECK_FALSE(sight.clear(at(tx - 1.0f, ty, 1.0f), at(tx + 1.0f, ty, 1.0f), 0.03f));
    CHECK(sight.blocked(at(tx, ty, 3.4f), 0.1f));
    CHECK(sight.blocked(at(23.0f, 23.0f, -0.1f), 0.1f));
    // The frame there and back, turned and mirrored.
    StageFrame turned{10.0f, 12.0f, 1.0f, 0, 0.6f, 0.8f, -1.0f};
    const FilmVec back = turned.toMap(turned.toStage(13.0f, 9.0f, 2.5f));
    CHECK(back.x == doctest::Approx(13.0f));
    CHECK(back.y == doctest::Approx(9.0f));
    CHECK(back.z == doctest::Approx(2.5f));
}

TEST_CASE("talk: rooms of every size, bare and furnished, with bodies of every size") {
    TalkTally tally;
    struct Room {
        int w;
        int h;
        int kind;  // 0 bare, 1 furnished
    };
    int seed = 0;
    for (const Room room : {Room{2, 2, 0}, Room{3, 3, 0}, Room{2, 9, 0}, Room{1, 9, 0}, Room{4, 4, 1}, Room{5, 6, 1}, Room{7, 7, 1}, Room{9, 5, 1}}) {
        TalkMapGame g = talkGame(true, 64, 7);
        Things& things = g.sim->things();
        const int x0 = 30;
        const int y0 = 30;
        for (int x = -1; x <= room.w; ++x) {
            for (int y = -1; y <= room.h; ++y) {
                if (x == -1 || y == -1 || x == room.w || y == room.h) {
                    things.spawn(x == 0 && y == -1 ? "Door" : "Wall", CellPos{x0 + x, y0 + y, 0});
                }
            }
        }
        if (room.kind == 1) {
            Rng rng(static_cast<uint64_t>(room.w * 100 + room.h), 5);
            things.spawn("Table2x2", CellPos{x0 + room.w / 2, y0 + room.h / 2, 0});
            for (const char* what : {"Shelf", "Bed", "StandingLamp", "DiningChair", "PlantPot"}) {
                for (int tries = 0; tries < 12; ++tries) {
                    const CellPos c{x0 + static_cast<int>(rng.below(static_cast<uint32_t>(room.w))), y0 + static_cast<int>(rng.below(static_cast<uint32_t>(room.h))), 0};
                    if (g.sim->map().buildingAt(c) == kNoEntity && things.spawn(what, c) != kNoEntity) {
                        break;
                    }
                }
            }
        }
        g.sim->stepMany(4);
        for (size_t i = 0; i < std::size(kTalkBuilds); ++i) {
            const TalkBuild& mine = kTalkBuilds[i];
            const TalkBuild& theirs = kTalkBuilds[(i * 5 + static_cast<size_t>(seed++)) % std::size(kTalkBuilds)];
            g.build(g.hero, mine.height, mine.weight, mine.lineage);
            g.build(g.other, theirs.height, theirs.weight, theirs.lineage);
            // Wherever in the room one can stand.
            std::vector<CellPos> open;
            for (int x = 0; x < room.w; ++x) {
                for (int y = 0; y < room.h; ++y) {
                    if (g.sim->map().walkable(CellPos{x0 + x, y0 + y, 0})) {
                        open.push_back(CellPos{x0 + x, y0 + y, 0});
                    }
                }
            }
            const CellPos a = open[i % open.size()];
            const CellPos b = open[(i * 3 + 1) % open.size()];
            g.put(g.hero, static_cast<float>(a.x) + 0.5f, static_cast<float>(a.y) + 0.5f);
            g.put(g.other, static_cast<float>(b.x) + 0.5f, static_cast<float>(b.y) + (a == b ? 0.9f : 0.5f));
            talkHere(g, tally, std::to_string(room.w) + " x " + std::to_string(room.h) + (room.kind == 1 ? " furnished" : " bare") + ", " + std::to_string(mine.height) + " and " + std::to_string(theirs.height));
        }
    }
    talkTell("rooms", tally);
    INFO(tally.first << " " << tally.why);
    CHECK(tally.refused == 0);
    CHECK(tally.bad == 0);
    CHECK(tally.unsure == 0);
}

TEST_CASE("talk: jungle, slopes, rock and water of a made map") {
    TalkTally tally;
    for (const uint64_t seed : {3u, 11u}) {
        TalkMapGame g = talkGame(false, 160, seed);
        TALK_NEED(g.other != kNoEntity);
        Rng rng(seed, 9);
        const Position home = g.sim->things().registry().get<Position>(g.hero);
        for (int n = 0; n < 40;) {
            const CellPos a{static_cast<int>(rng.below(140)) + 10, static_cast<int>(rng.below(140)) + 10, 0};
            const CellPos b{a.x + static_cast<int>(rng.below(7)) - 3, a.y + static_cast<int>(rng.below(7)) - 3, 0};
            const Map& map = g.sim->map();
            if (a == b || !map.walkable(a) || !map.walkable(b) || !g.sim->regions().canWalk(cellOf(home), a) || !g.sim->regions().canWalk(a, b)) {
                continue;
            }
            const TalkBuild& mine = kTalkBuilds[static_cast<size_t>(n) % std::size(kTalkBuilds)];
            const TalkBuild& theirs = kTalkBuilds[static_cast<size_t>(n / 3 + 1) % std::size(kTalkBuilds)];
            g.build(g.hero, mine.height, mine.weight, mine.lineage);
            g.build(g.other, theirs.height, theirs.weight, theirs.lineage);
            g.put(g.hero, static_cast<float>(a.x) + 0.5f, static_cast<float>(a.y) + 0.5f);
            g.put(g.other, static_cast<float>(b.x) + 0.5f, static_cast<float>(b.y) + 0.5f);
            talkHere(g, tally, "seed " + std::to_string(seed) + " at " + std::to_string(a.x) + ", " + std::to_string(a.y));
            ++n;
        }
    }
    talkTell("jungle", tally);
    INFO(tally.first << " " << tally.why);
    CHECK(tally.bad == 0);
    CHECK(tally.unsure * 20 <= tally.asked);
    CHECK(tally.refused * 20 <= tally.asked);
}

TEST_CASE("talk: upstairs, under a low ceiling") {
    TalkMapGame g = talkGame(true, 64, 7);
    for (int x = 28; x < 38; ++x) {
        for (int y = 28; y < 36; ++y) {
            const bool edge = x == 28 || y == 28 || x == 37 || y == 35;
            if (edge) {
                g.sim->things().spawn("Wall", CellPos{x, y, 0});
            }
            g.sim->editMap().setUpperFloor(CellPos{x, y, 1}, true);
            g.sim->editMap().setUpperFloor(CellPos{x, y, 2}, true);
            if (edge) {
                g.sim->things().spawn("Wall", CellPos{x, y, 1});
            }
        }
    }
    g.sim->things().spawn("Table2x2", CellPos{32, 31, 1});
    g.sim->stepMany(4);
    TalkTally tally;
    for (const TalkBuild& mine : kTalkBuilds) {
        for (const TalkBuild& theirs : kTalkBuilds) {
            g.build(g.hero, mine.height, mine.weight, mine.lineage);
            g.build(g.other, theirs.height, theirs.weight, theirs.lineage);
            g.put(g.hero, 30.5f, 30.5f, 1);
            g.put(g.other, 35.5f, 33.5f, 1);
            talkHere(g, tally, std::to_string(mine.height) + " and " + std::to_string(theirs.height));
            CHECK(g.sim->talkStaging().level == 1);
        }
    }
    talkTell("upstairs", tally);
    INFO(tally.first << " " << tally.why);
    CHECK(tally.refused == 0);
    CHECK(tally.bad == 0);
    CHECK(tally.unsure == 0);
}

TEST_CASE("talk: the big city, in its streets and rooms") {
    TalkMapGame g;
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    g.home = std::make_unique<Sim>(s, talkDefs());
    TALK_NEED(g.home->world() != nullptr);
    const int tile = cityTile(*g.home->world(), *talkDefs());
    for (const auto& [action, text] : std::vector<std::pair<GodModeAction, std::string>>{{GodModeAction::SafeOn, ""}, {GodModeAction::PeaceOn, ""}, {GodModeAction::Travel, std::to_string(tile)}}) {
        GodModeCommand c;
        c.action = action;
        c.recipe = text;
        g.home->submit(c);
        g.home->step();
    }
    g.sim = g.home->otherMap(tile);
    TALK_NEED(g.sim != nullptr);
    g.home->stepMany(16);
    g.people();
    TALK_NEED(g.hero != kNoEntity);
    TalkTally tally;
    // With whoever is about: people at their posts and in the streets, all over the city.
    std::vector<Entity> folk;
    for (const auto [e, looks, pos] : g.sim->things().registry().view<const PawnLooks, const Position>().each()) {
        (void)looks;
        if (e != g.hero && pos.level == 0) {
            folk.push_back(e);
        }
    }
    std::sort(folk.begin(), folk.end());
    const size_t step = std::max<size_t>(1, folk.size() / 60);
    for (size_t i = 0; i < folk.size(); i += step) {
        g.other = folk[i];
        const TalkBody them = talkBodyOf(*g.sim, g.other, StageFrame{}, "them");
        // The nearest place in front of them or beside them where one can stand.
        float x = 0.0f;
        float y = 0.0f;
        bool stands = false;
        for (float far = 1.0f; far < 5.0f && !stands; far += 0.5f) {
            for (const auto& [ahead, aside] : {std::pair{1.0f, 0.0f}, std::pair{0.8f, 0.6f}, std::pair{0.8f, -0.6f}, std::pair{0.3f, 0.95f}, std::pair{0.3f, -0.95f}}) {
                x = them.feet.x + (them.toX * ahead - them.toY * aside) * far;
                y = them.feet.y + (them.toY * ahead + them.toX * aside) * far;
                const Map& map = g.sim->map();
                stands = map.walkable(CellPos{static_cast<int>(x), static_cast<int>(y), 0}) && !map.solids().hits(x, y, 0.3f, 0);
                if (stands) {
                    break;
                }
            }
        }
        if (!stands) {
            continue;
        }
        g.put(g.hero, x, y);
        const TalkBuild& mine = kTalkBuilds[i / step % std::size(kTalkBuilds)];
        g.build(g.hero, mine.height, mine.weight, mine.lineage);
        talkHere(g, tally, "person " + std::to_string(i) + " at " + std::to_string(them.feet.x) + ", " + std::to_string(them.feet.y) + (them.seated ? " seated" : them.fixed ? " at a post" : ""));
    }
    talkTell("city", tally);
    INFO(tally.first << " " << tally.why);
    CHECK(tally.asked > 20);
    CHECK(tally.bad == 0);
}

TEST_CASE("talk: the sim starts one, holds the other while she walks in, and says no when it can't be") {
    TalkMapGame g = talkGame(true, 64, 7);
    TALK_NEED(g.other != kNoEntity);
    g.put(g.hero, 34.5f, 30.5f);
    g.put(g.other, 30.5f, 30.5f);
    g.sim->submit(ControlPawnCommand{g.hero});
    g.sim->step();
    QuestCommand ask;
    ask.action = "talk";
    ask.quest = entt::to_integral(g.other);
    ask.kind = "TalkTrial";
    g.sim->submit(ask);
    g.sim->step();
    const auto told = std::find_if(g.sim->events().begin(), g.sim->events().end(), [](const Event& e) { return e.type == EventType::StoryScene; });
    TALK_NEED(told != g.sim->events().end());
    CHECK(told->thing == g.hero);
    CHECK(told->target == g.other);
    CHECK(told->message == "TalkTrial");
    const TalkStaging& staged = g.sim->talkStaging();
    TALK_NEED(staged.people.size() == 2);
    CHECK(staged.walk);
    const Position start = g.sim->things().registry().get<Position>(g.hero);
    const float far = std::hypot(start.x - staged.markX, start.y - staged.markY);
    CHECK(far > 1.5f);
    const Position them = g.sim->things().registry().get<Position>(g.other);
    CHECK(std::hypot(them.x - staged.markX, them.y - staged.markY) == doctest::Approx(1.2f).epsilon(0.35));
    // She walks in, as Unreal has her do it; the other one waits.
    int steps = 0;
    for (; steps < 200; ++steps) {
        const Position at = g.sim->things().registry().get<Position>(g.hero);
        const float dx = staged.markX - at.x;
        const float dy = staged.markY - at.y;
        const float left = std::hypot(dx, dy);
        if (left < 0.02f) {
            break;
        }
        const float go = std::min(left, 1.35f / 30.0f);
        g.sim->submit(DirectMoveCommand{g.hero, at.x + dx / left * go, at.y + dy / left * go});
        g.sim->step();
        if (std::getenv("TALK_PRINT") != nullptr && steps % 10 == 0) {
            const Position& now = g.sim->things().registry().get<Position>(g.hero);
            std::printf("  %d: left %.3f went %.4f of %.4f\n", steps, left, std::hypot(now.x - at.x, now.y - at.y), go);
        }
    }
    CHECK(static_cast<float>(steps) / 30.0f == doctest::Approx(far / 1.35f).epsilon(0.1));
    const Position still = g.sim->things().registry().get<Position>(g.other);
    CHECK(still.x == them.x);
    CHECK(still.y == them.y);
    // No such talk; nobody near.
    std::string error;
    CHECK_FALSE(g.sim->startTalk("ShipCore", {g.other}, error));
    g.put(g.other, 60.5f, 60.5f);
    CHECK_FALSE(g.sim->startTalk("TalkTrial", {g.other}, error));
    CHECK(error == "go closer first");
}

TEST_CASE("film: a scene shot by hand stays as written where nothing is in the way, and is turned where something is") {
    TalkMapGame g = talkGame(true, 64, 7);
    StageFrame frame;
    frame.x = 32.5f;
    frame.y = 32.5f;
    const FilmStage stage;
    for (const char* name : {"ShipCore", "TheChip", "TheRadio"}) {
        CAPTURE(name);
        const Film written = readFilm(talkDefs()->get(talkDefs()->idOf("Scenes", name)));
        TALK_NEED(written.shots.size() > 1);
        Film film = written;
        const std::vector<std::string> told = mendFilm(film, stage, FilmPlaces{}, TalkMapSight(*g.sim, frame));
        INFO((told.empty() ? std::string() : told.front()));
        CHECK(told.empty());
        for (size_t i = 0; i < film.shots.size(); ++i) {
            CHECK(film.shots[i].camera.at.x == written.shots[i].camera.at.x);
            CHECK(film.shots[i].camera.at.y == written.shots[i].camera.at.y);
            CHECK(film.shots[i].camera.at.z == written.shots[i].camera.at.z);
        }
    }
    // Somebody has put a wall on the spot of one of the cameras: that shot moves, and is clear then.
    Film film = readFilm(talkDefs()->get(talkDefs()->idOf("Scenes", "TheChip")));
    const Film written = film;
    size_t which = film.shots.size();
    CellPos cell{};
    for (size_t i = 0; i < film.shots.size() && which == film.shots.size(); ++i) {
        const FilmView view = filmView(film, film.shots[i].start + 0.01f, stage, FilmPlaces{});
        const FilmVec at = frame.toMap(view.camera);
        const FilmVec her = frame.toMap(FilmPlaces{}.face);
        const FilmVec look = frame.toMap(view.look);
        if (at.z < 2.3f && std::hypot(at.x - her.x, at.y - her.y) > 1.6f && std::hypot(at.x - look.x, at.y - look.y) > 1.6f) {
            which = i;
            cell = CellPos{static_cast<int>(at.x), static_cast<int>(at.y), 0};
        }
    }
    TALK_NEED(which < film.shots.size());
    g.sim->things().spawn("Wall", cell);
    const TalkMapSight sight(*g.sim, frame);
    const std::vector<std::string> told = mendFilm(film, stage, FilmPlaces{}, sight);
    CHECK_FALSE(told.empty());
    for (const float share : {0.0f, 0.5f, 0.99f}) {
        const FilmView view = filmView(film, film.shots[which].start + film.shots[which].seconds * share, stage, FilmPlaces{});
        CHECK_FALSE(sight.blocked(view.camera, 0.12f));
    }
    CHECK(film.shots.size() == written.shots.size());
}
