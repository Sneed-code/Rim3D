// Filmed scenes (docs/design/scenes.md): reading a Scenes def, the camera, the tracks, what is said when.
#include "ColonySim/Defs.h"
#include "ColonySim/Film.h"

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

Film filmOrdo() {
    const Def* def = filmDefs().find("Scenes", "OrdoHistoria");
    return def != nullptr ? readFilm(*def) : Film{};
}

}  // namespace

TEST_CASE("film: every scene in the data can be played: lines fit, are readable, and name what exists") {
    int scenes = 0;
    for (const DefId id : filmDefs().idsOfKind("Scenes")) {
        ++scenes;
        const Film film = readFilm(filmDefs().get(id));
        for (const std::string& problem : filmProblems(film)) {
            INFO(film.name << ", " << problem);
            CHECK(false);
        }
    }
    CHECK(scenes >= 1);
    const Film film = filmOrdo();
    CHECK(film.shots.size() == 11);
    CHECK(film.seconds == doctest::Approx(157.0f));
    // The player's character says nothing (sneed 2026-12-24).
    CHECK(film.speakers.size() == 2);
    CHECK(film.speaker("you") == nullptr);
}

TEST_CASE("film: the camera stays in the room and out of her, whatever the room") {
    const Film film = filmOrdo();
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

TEST_CASE("film: the same picture twice, a camera that drops with her, light that goes out in the middle of a word") {
    const Film film = filmOrdo();
    const FilmStage stage;
    const auto start = [&](size_t shot) { return film.shots[shot].start; };
    const FilmView third = filmView(film, start(2) + 0.01f, stage, FilmPlaces{});
    const FilmView fifth = filmView(film, start(4) + 0.01f, stage, FilmPlaces{});
    CHECK(third.camera.x == doctest::Approx(fifth.camera.x).epsilon(0.001));
    CHECK(third.fov == doctest::Approx(fifth.fov));
    CHECK(third.fov == doctest::Approx(23.9f).epsilon(0.01));

    FilmPlaces down;
    down.face.z = 1.0f;
    CHECK(filmView(film, start(7) + 5.0f, stage, down).camera.z < filmView(film, start(7) + 5.0f, stage, FilmPlaces{}).camera.z - 0.5f);

    // Counting: she stops dead, and two seconds later it all comes back.
    CHECK(filmTrack(film, "light", start(3) + 12.0f) > 0.6f);
    CHECK(filmTrack(film, "light", start(3) + 13.0f) == doctest::Approx(0.0f));
    CHECK(filmTrack(film, "light", start(3) + 16.9f) > 0.6f);
    CHECK(filmTrack(film, "sound:notes", start(7) + 3.0f) == doctest::Approx(1.0f));
    CHECK(filmTrack(film, "sound:notes", start(8) + 6.0f) == doctest::Approx(0.0f));
    CHECK(filmTrack(film, "sound:notes", film.seconds) == doctest::Approx(0.0f));  // carried on through the shots after
    CHECK(filmTrack(film, "fade", film.seconds) == doctest::Approx(1.0f));
    CHECK(filmTrack(film, "nothing", 5.0f, 0.4f) == doctest::Approx(0.4f));
    CHECK(filmView(film, film.seconds + 50.0f, stage, FilmPlaces{}).shot == 10);
}

TEST_CASE("film: words beat while she speaks, not for the narrator; cues come once each") {
    const Film film = filmOrdo();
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
    Film film = filmOrdo();
    film.shots[0].lines[0].seconds = 60.0f;
    film.shots[1].lines[0].who = "nobody";
    film.shots[2].look.near = "moon";
    film.shots[3].cues[0].what = "explode";
    film.shots[4].lines[1].seconds = 0.3f;
    const std::vector<std::string> problems = filmProblems(film);
    CHECK(problems.size() == 5);
    CHECK(std::any_of(problems.begin(), problems.end(), [](const std::string& p) { return p.find("runs over the end") != std::string::npos; }));
    CHECK(std::any_of(problems.begin(), problems.end(), [](const std::string& p) { return p.find("moon") != std::string::npos; }));
}
