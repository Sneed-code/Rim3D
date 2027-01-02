// Filmed scenes (docs/design/scenes.md): reading a Scenes def, the camera, the tracks, what is said when.
#include "ColonySim/Defs.h"
#include "ColonySim/Film.h"
#include "ColonySim/TalkScene.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

const DefDatabase& filmDefs() {
    static const std::unique_ptr<DefDatabase> defs = [] {
        auto db = std::make_unique<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return *defs;
}

Film filmCore() {
    const Def* def = filmDefs().find("Scenes", "ShipCore");
    return def != nullptr ? readFilm(*def) : Film{};
}

}  // namespace

TEST_CASE("film: every scene in the data can be played: lines fit, are readable, and name what exists") {
    int scenes = 0;
    for (const DefId id : filmDefs().idsOfKind("Scenes")) {
        ++scenes;
        const Def& def = filmDefs().get(id);
        const Film film = readFilm(def);
        std::vector<std::string> wrong;
        if (hasTalk(def)) {  // its shots are made when it is played; any of its own are there for a line to ask for
            wrong = talkProblems(film, readTalk(def), readTalkRules(filmDefs()));
        }
        if (!hasTalk(def) || !film.shots.empty()) {
            const std::vector<std::string> shots = filmProblems(film);
            wrong.insert(wrong.end(), shots.begin(), shots.end());
        }
        for (const std::string& problem : wrong) {
            INFO(film.name << ", " << problem);
            CHECK(false);
        }
    }
    CHECK(scenes >= 3);
    const Film film = filmCore();
    CHECK(film.shots.size() == 9);
    CHECK(film.seconds == doctest::Approx(104.0f));
    // The player's character says nothing (sneed 2026-12-24).
    CHECK(film.speakers.size() == 3);
    CHECK(film.speaker("you") == nullptr);
}

TEST_CASE("film: the camera stays in the room and out of the machine, whatever the room") {
    const Film film = filmCore();
    for (const FilmStage& stage : {FilmStage{}, FilmStage{-1.0f, 3.2f, 1.5f, -1.4f, 2.8f, 0.3f}, FilmStage{-1.0f, 8.0f, 6.0f, -1.0f, 2.6f, 0.3f}}) {
        for (float at = 0.0f; at < film.seconds; at += 0.1f) {
            const FilmView view = filmView(film, at, stage, FilmPlaces{});
            CAPTURE(at);
            CHECK(view.camera.x >= stage.backX + 0.29f);
            CHECK(view.camera.x <= stage.frontX - 0.29f);
            CHECK(view.camera.y >= stage.nearY + 0.29f);
            CHECK(view.camera.y <= stage.openY - 0.29f);
            CHECK(view.fov > 10.0f);
            CHECK(view.fov < 100.0f);
            CHECK(std::hypot(view.look.x - view.camera.x, view.look.y - view.camera.y, view.look.z - view.camera.z) > 0.25f);
            if (stage.openY > 2.0f) {
                for (const FilmBox& b : film.solids) {
                    CHECK_FALSE((view.camera.x > b.low.x && view.camera.x < b.high.x && view.camera.y > b.low.y && view.camera.y < b.high.y &&
                                 view.camera.z > b.low.z && view.camera.z < b.high.z));
                }
            }
        }
    }
}

TEST_CASE("film: a camera that drops with her, light that goes out and stays out, a core that is lifted and then gone") {
    const Film film = filmCore();
    const FilmStage stage;
    const auto start = [&](size_t shot) { return film.shots[shot].start; };
    CHECK(filmView(film, start(5) + 0.01f, stage, FilmPlaces{}).fov == doctest::Approx(23.9f).epsilon(0.01));
    FilmPlaces down;
    down.face.z = 1.0f;
    CHECK(filmView(film, start(5) + 5.0f, stage, down).camera.z < filmView(film, start(5) + 5.0f, stage, FilmPlaces{}).camera.z - 0.5f);

    // The shutters stand open and the core is up before anybody reaches for it.
    CHECK(filmTrack(film, "pose:Core:rise", start(6)) == doctest::Approx(0.0f));
    CHECK(filmTrack(film, "pose:Core:rise", start(6) + 10.0f) == doctest::Approx(0.17f));
    CHECK(filmTrack(film, "pose:LidL:roll", start(6) + 10.0f) > 90.0f);
    CHECK(filmTrack(film, "pose:Core:out", start(6) + 11.9f) == doctest::Approx(0.0f));
    // Then it is hers: gone from the housing, and the housing is dead.
    CHECK(filmTrack(film, "pose:Core:out", start(7) + 0.1f) > 50.0f);
    CHECK(filmTrack(film, "light", start(6) + 10.0f) > 0.9f);
    CHECK(filmTrack(film, "light", start(7) + 1.0f) == doctest::Approx(0.0f));
    CHECK(filmTrack(film, "light", film.seconds) == doctest::Approx(0.0f));  // carried on through the shot after
    CHECK(filmTrack(film, "fade", film.seconds) == doctest::Approx(1.0f));
    CHECK(filmTrack(film, "nothing", 5.0f, 0.4f) == doctest::Approx(0.4f));
    CHECK(filmView(film, film.seconds + 50.0f, stage, FilmPlaces{}).shot == 8);
}

TEST_CASE("film: words beat while it speaks, not for the narrator; cues come once each") {
    const Film film = filmCore();
    float most = 0.0f;
    float narrator = 0.0f;
    for (float at = 0.0f; at < film.seconds; at += 0.02f) {
        const FilmView view = filmView(film, at, FilmStage{}, FilmPlaces{});
        const float words = filmWords(film, at);
        CHECK(words >= 0.0f);
        CHECK(words <= 1.0f);
        if (view.line != nullptr && view.line->who == "narrator") {
            narrator = std::max(narrator, words);
        }
        most = std::max(most, words);
    }
    CHECK(most > 0.5f);
    CHECK(narrator == doctest::Approx(0.0f));
    size_t told = 0;
    size_t written = 0;
    for (const FilmShot& shot : film.shots) {
        written += shot.cues.size();
    }
    for (float at = -1.0f; at < film.seconds; at += 0.37f) {
        told += filmCues(film, at, at + 0.37f).size();
    }
    CHECK(told == written);
}

TEST_CASE("film: what is wrong with a scene is said in words") {
    Film film = filmCore();
    film.shots[0].lines[0].seconds = 60.0f;
    film.shots[1].lines[0].who = "nobody";
    film.shots[2].look.near = "moon";
    film.shots[4].cues[0].what = "explode";
    film.shots[3].lines[1].seconds = 0.3f;
    const std::vector<std::string> problems = filmProblems(film);
    CHECK(problems.size() == 5);
    CHECK(std::any_of(problems.begin(), problems.end(), [](const std::string& p) { return p.find("runs over the end") != std::string::npos; }));
    CHECK(std::any_of(problems.begin(), problems.end(), [](const std::string& p) { return p.find("moon") != std::string::npos; }));
}

TEST_CASE("film: a scene that plays wherever she stands: what she holds is in front of her, and its trap opens on the word") {
    const Def* def = filmDefs().find("Scenes", "TheChip");
    CHECK(def != nullptr);
    if (def == nullptr) {
        return;
    }
    const Film film = readFilm(*def);
    CHECK(film.loose);
    CHECK_FALSE(filmCore().loose);
    CHECK(film.parts.size() == 3);
    CHECK(film.speaker("you") == nullptr);
    for (const FilmPart& part : film.parts) {
        CHECK(part.own);
        CHECK(part.held == part.parent.empty());
        CHECK(part.pivot.x > 0.3f);  // between her and the middle of the stage: she stands at 1.5
        CHECK(part.pivot.x < 1.5f);
    }
    // The chip is in the head until she presses, and in her hand after.
    CHECK(filmTrack(film, "pose:Slot:rise", film.shots[4].start + 4.0f) == doctest::Approx(0.0f));
    CHECK(filmTrack(film, "pose:Slot:rise", film.shots[4].start + 10.0f) > 0.01f);
    CHECK(filmTrack(film, "pose:Chip:out", film.shots[4].start) > 50.0f);
    CHECK(filmTrack(film, "pose:Chip:out", film.shots[5].start + 0.1f) == doctest::Approx(0.0f));
    CHECK(filmTrack(film, "pose:Head:out", film.shots[5].start + 0.1f) > 50.0f);
    CHECK(filmTrack(film, "fade", film.seconds) == doctest::Approx(1.0f));
}
