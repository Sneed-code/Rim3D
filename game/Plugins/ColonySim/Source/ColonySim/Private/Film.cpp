#include "ColonySim/Film.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kFilmWidthMm = 36.0f;
constexpr float kFilmLettersPerSecond = 19.0f;  // about as fast as people read subtitles

std::string filmPath(const std::string& base, size_t index) { return base + "." + std::to_string(index); }

FilmVec filmVec(const Def& def, const std::string& path) {
    return FilmVec{static_cast<float>(def.numberAt(path.c_str(), 0, 0.0)), static_cast<float>(def.numberAt(path.c_str(), 1, 0.0)),
                   static_cast<float>(def.numberAt(path.c_str(), 2, 0.0))};
}

FilmPoint filmPoint(const Def& def, const std::string& path, const FilmPoint& fallback) {
    if (!def.has(path.c_str())) {
        return fallback;
    }
    FilmPoint p;
    const std::string beside = path + ".near";
    std::string list = path;
    if (def.has(beside.c_str())) {
        p.near = def.text(beside.c_str());
        list = path + ".at";
    }
    p.at = filmVec(def, list);
    return p;
}

bool filmKnown(const Film& film, const std::string& near) {
    return near.empty() || near == "face" || near == "you" ||
           std::any_of(film.places.begin(), film.places.end(), [&](const FilmPlace& p) { return p.name == near; });
}

FilmVec filmSpot(const Film& film, const FilmPoint& p, const FilmPlaces& places) {
    FilmVec from;
    if (p.near == "face") {
        from = places.face;
    } else if (p.near == "you") {
        from = places.you;
    }
    for (const FilmPerson& one : places.people) {
        if (p.near == one.key) {
            from = one.chest;
        } else if (p.near.size() == one.key.size() + 5 && p.near.compare(0, 5, "face:") == 0 && p.near.compare(5, std::string::npos, one.key) == 0) {
            from = one.face;
        }
    }
    for (const FilmPlace& place : film.places) {
        if (place.name == p.near) {
            from = place.at;
        }
    }
    return FilmVec{from.x + p.at.x, from.y + p.at.y, from.z + p.at.z};
}

float filmMix(float a, float b, float t) { return a + (b - a) * t; }
FilmVec filmMix(const FilmVec& a, const FilmVec& b, float t) { return FilmVec{filmMix(a.x, b.x, t), filmMix(a.y, b.y, t), filmMix(a.z, b.z, t)}; }

float filmEase(const std::string& ease, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    if (ease == "even") {
        return t;
    }
    if (ease == "settle") {
        return 1.0f - (1.0f - t) * (1.0f - t);
    }
    if (ease == "gather") {
        return t * t;
    }
    return t * t * (3.0f - 2.0f * t);
}

int filmShotAt(const Film& film, float at) {
    int found = film.shots.empty() ? -1 : 0;
    for (size_t i = 0; i < film.shots.size(); ++i) {
        if (at >= film.shots[i].start) {
            found = static_cast<int>(i);
        }
    }
    return found;
}

const FilmLine* filmLineAt(const FilmShot& shot, float into) {
    for (const FilmLine& line : shot.lines) {
        if (into >= line.at && into < line.at + line.seconds) {
            return &line;
        }
    }
    return nullptr;
}

const FilmTrack* filmTrackOf(const FilmShot& shot, const std::string& name) {
    for (const FilmTrack& track : shot.tracks) {
        if (track.name == name && !track.keys.empty()) {
            return &track;
        }
    }
    return nullptr;
}

}  // namespace

const FilmSpeaker* Film::speaker(const std::string& key) const {
    for (const FilmSpeaker& s : speakers) {
        if (s.key == key) {
            return &s;
        }
    }
    return nullptr;
}

float filmFov(float lensMm) {
    return 2.0f * std::atan(kFilmWidthMm * 0.5f / std::max(1.0f, lensMm)) * 57.2957795f;
}

Film readFilm(const Def& def) {
    Film film;
    film.name = def.defName();
    film.label = def.label();
    film.skipHold = static_cast<float>(def.number("skipHoldSeconds", 0.6));
    film.loose = def.flag("loose");
    film.aspect = static_cast<float>(def.number("aspect", 2.39));
    const bool talk = def.has("talk");
    for (const std::string& key : def.keys("speakers")) {
        const std::string at = "speakers." + key;
        FilmSpeaker s;
        s.key = key;
        s.name = def.text((at + ".name").c_str(), key);
        s.machine = def.flag((at + ".machine").c_str());
        s.narrator = def.flag((at + ".narrator").c_str());
        for (size_t c = 0; c < 3; ++c) {
            s.color[c] = static_cast<float>(def.numberAt((at + ".color").c_str(), c, 1.0));
        }
        film.speakers.push_back(std::move(s));
    }
    for (const std::string& name : def.keys("places")) {
        film.places.push_back(FilmPlace{name, filmVec(def, "places." + name)});
    }
    for (size_t i = 0; i < def.count("solids"); ++i) {
        film.solids.push_back(FilmBox{filmVec(def, filmPath("solids", i) + ".low"), filmVec(def, filmPath("solids", i) + ".high")});
    }
    for (size_t i = 0; i < def.count("sounds"); ++i) {
        const std::string at = filmPath("sounds", i) + ".";
        film.loops.push_back(FilmLoop{def.text((at + "name").c_str()), def.text((at + "cue").c_str()), filmVec(def, at + "at")});
    }
    for (size_t i = 0; i < def.count("actor.parts"); ++i) {
        const std::string at = filmPath("actor.parts", i) + ".";
        FilmPart part{def.text((at + "part").c_str()), def.text((at + "mesh").c_str()), def.text((at + "parent").c_str()), filmVec(def, at + "pivot"), false, false};
        part.own = def.has((at + "at").c_str());
        part.held = def.flag((at + "held").c_str());
        if (part.own) {
            part.pivot = filmVec(def, at + "at");
        }
        film.parts.push_back(std::move(part));
    }
    for (size_t i = 0; i < def.count("shots"); ++i) {
        const std::string base = filmPath("shots", i);
        const auto path = [&](const char* field) { return base + "." + field; };
        const auto number = [&](const char* field, double fallback) { return static_cast<float>(def.number(path(field).c_str(), fallback)); };
        FilmShot shot;
        shot.name = def.text(path("name").c_str(), std::to_string(i + 1));
        shot.seconds = std::max(0.1f, number("seconds", 5.0));
        shot.start = film.seconds;
        shot.any = talk;
        shot.lens = number("lens", 35.0);
        shot.lensTo = number("lensTo", static_cast<double>(shot.lens));
        shot.camera = filmPoint(def, path("camera"), FilmPoint{"", FilmVec{3.0f, 1.0f, 1.6f}});
        shot.cameraTo = filmPoint(def, path("cameraTo"), shot.camera);
        shot.look = filmPoint(def, path("look"), FilmPoint{"face", FilmVec{}});
        shot.lookTo = filmPoint(def, path("lookTo"), shot.look);
        shot.ease = def.text(path("ease").c_str(), "soft");
        shot.roll = number("roll", 0.0);
        shot.rollTo = number("rollTo", static_cast<double>(shot.roll));
        shot.fstop = number("fstop", 4.0);
        shot.focus = def.text(path("focus").c_str());
        shot.shake = number("shake", 0.0);
        for (size_t k = 0; k < def.count(path("lines").c_str()); ++k) {
            const std::string at = filmPath(path("lines"), k) + ".";
            FilmLine line;
            line.at = static_cast<float>(def.number((at + "at").c_str()));
            line.seconds = static_cast<float>(def.number((at + "for").c_str(), 3.0));
            line.who = def.text((at + "who").c_str());
            line.text = def.text((at + "text").c_str());
            line.voice = def.text((at + "voice").c_str());
            shot.lines.push_back(std::move(line));
        }
        for (size_t k = 0; k < def.count(path("cues").c_str()); ++k) {
            const std::string at = filmPath(path("cues"), k) + ".";
            shot.cues.push_back(FilmCue{static_cast<float>(def.number((at + "at").c_str())), def.text((at + "do").c_str()), def.text((at + "sound").c_str(), def.text((at + "value").c_str())), def.text((at + "who").c_str())});
        }
        for (const std::string& name : def.keys(path("tracks").c_str())) {
            const std::string at = path("tracks") + "." + name;
            FilmTrack track;
            track.name = name;
            for (size_t k = 0; k < def.count(at.c_str()); ++k) {
                const std::string key = filmPath(at, k);
                track.keys.push_back(FilmKey{static_cast<float>(def.numberAt(key.c_str(), 0, 0.0)), static_cast<float>(def.numberAt(key.c_str(), 1, 0.0))});
            }
            shot.tracks.push_back(std::move(track));
        }
        film.seconds += shot.seconds;
        film.shots.push_back(std::move(shot));
    }
    return film;
}

std::vector<std::string> filmProblems(const Film& film) {
    std::vector<std::string> out;
    if (film.shots.empty()) {
        out.push_back("the scene has no shots");
    }
    static const char* const kDoing[] = {"kneel", "stand", "hand", "grip", "handDown", "dust", "sound", "feel", "talk", "hush", "look", "gesture"};
    static const char* const kEases[] = {"even", "soft", "settle", "gather"};
    for (const FilmShot& shot : film.shots) {
        const auto tell = [&](const std::string& what) { out.push_back("shot \"" + shot.name + "\": " + what); };
        if (shot.lens < 10.0f || shot.lens > 300.0f || shot.lensTo < 10.0f || shot.lensTo > 300.0f) {
            tell("a lens is between 10 and 300 mm");
        }
        if (std::none_of(std::begin(kEases), std::end(kEases), [&](const char* e) { return shot.ease == e; })) {
            tell("there is no ease \"" + shot.ease + "\"");
        }
        for (const FilmPoint* p : {&shot.camera, &shot.cameraTo, &shot.look, &shot.lookTo}) {
            if (!shot.any && !filmKnown(film, p->near)) {
                tell("nothing is called \"" + p->near + "\" on the stage");
            }
        }
        if (!shot.any && !filmKnown(film, shot.focus)) {
            tell("nothing is called \"" + shot.focus + "\" on the stage");
        }
        float free = 0.0f;
        for (const FilmLine& line : shot.lines) {
            const std::string said = "\"" + line.text.substr(0, 24) + "\"";
            if (film.speaker(line.who) == nullptr) {
                tell(said + " is said by \"" + line.who + "\", who isn't one of the speakers");
            }
            if (line.at < free - 0.001f && !line.carried) {
                tell(said + " starts before the line in front of it is over");
            }
            free = line.at + line.seconds;
            if (free > shot.seconds + 0.001f && !line.carried) {
                tell(said + " runs over the end of the shot");
            }
            if (static_cast<float>(line.text.size()) > line.seconds * kFilmLettersPerSecond) {
                tell(said + " is too long to read in the time it has");
            }
        }
        for (const FilmCue& cue : shot.cues) {
            if (cue.at < 0.0f || cue.at > shot.seconds) {
                tell("the cue \"" + cue.what + "\" is outside the shot");
            }
            if (std::none_of(std::begin(kDoing), std::end(kDoing), [&](const char* w) { return cue.what == w; })) {
                tell("there is no cue \"" + cue.what + "\"");
            }
        }
        for (const FilmTrack& track : shot.tracks) {
            const std::string part = track.name.rfind("pose:", 0) == 0 ? track.name.substr(5, track.name.rfind(':') - 5) : std::string();
            const std::string loop = track.name.rfind("sound:", 0) == 0 ? track.name.substr(6) : std::string();
            const bool known = !part.empty()   ? std::any_of(film.parts.begin(), film.parts.end(), [&](const FilmPart& p) { return p.name == part; })
                               : !loop.empty() ? std::any_of(film.loops.begin(), film.loops.end(), [&](const FilmLoop& l) { return l.name == loop; })
                                               : track.name == "light" || track.name == "white" || track.name == "fade";
            if (track.keys.empty()) {
                tell("the track \"" + track.name + "\" has nothing in it");
            }
            if (!known) {
                tell("there is no track \"" + track.name + "\"");
            }
            for (size_t k = 1; k < track.keys.size(); ++k) {
                if (track.keys[k].at < track.keys[k - 1].at) {
                    tell("the track \"" + track.name + "\" goes back in time");
                }
            }
        }
    }
    return out;
}

FilmVec filmKeepIn(const Film& film, const FilmVec& camera, const FilmStage& stage) {
    const auto between = [](float v, float lo, float hi) { return lo > hi ? (lo + hi) * 0.5f : std::clamp(v, lo, hi); };
    const float m = stage.margin;
    const auto indoors = [&](const FilmVec& v) {
        return FilmVec{between(v.x, stage.backX + m, stage.frontX - m), between(v.y, stage.nearY + m, stage.openY - m), between(v.z, 0.12f, stage.height - 0.1f)};
    };
    const auto within = [](const FilmVec& v, const FilmBox& b, float gap) {
        return v.x > b.low.x - gap && v.x < b.high.x + gap && v.y > b.low.y - gap && v.y < b.high.y + gap && v.z > b.low.z - gap && v.z < b.high.z + gap;
    };
    FilmVec out = indoors(camera);
    const float gap = 0.12f;
    // Out of what is solid, the shortest way that leads to free air.
    for (int round = 0; round < 3; ++round) {
        const auto in = std::find_if(film.solids.begin(), film.solids.end(), [&](const FilmBox& b) { return within(out, b, gap); });
        if (in == film.solids.end()) {
            break;
        }
        const float away = gap + 0.01f;
        FilmVec best = out;
        float least = 1.0e9f;
        for (const FilmVec& way : {FilmVec{in->high.x + away, out.y, out.z}, FilmVec{in->low.x - away, out.y, out.z}, FilmVec{out.x, in->high.y + away, out.z},
                                   FilmVec{out.x, in->low.y - away, out.z}, FilmVec{out.x, out.y, in->high.z + away}}) {
            const FilmVec there = indoors(way);
            const float far = std::hypot(there.x - out.x, there.y - out.y, there.z - out.z);
            const bool clear = std::none_of(film.solids.begin(), film.solids.end(), [&](const FilmBox& b) { return within(there, b, gap); });
            if (const float cost = far + (clear ? 0.0f : 100.0f); cost < least) {
                least = cost;
                best = there;
            }
        }
        out = best;
    }
    return out;
}

FilmView filmView(const Film& film, float at, const FilmStage& stage, const FilmPlaces& places) {
    FilmView view;
    view.shot = filmShotAt(film, at);
    if (view.shot < 0) {
        return view;
    }
    const FilmShot& shot = film.shots[static_cast<size_t>(view.shot)];
    view.into = std::clamp(at - shot.start, 0.0f, shot.seconds);
    const float t = filmEase(shot.ease, view.into / shot.seconds);
    view.camera = filmMix(filmSpot(film, shot.camera, places), filmSpot(film, shot.cameraTo, places), t);
    if (!shot.sure) {
        view.camera = filmKeepIn(film, view.camera, stage);
    }
    view.look = filmMix(filmSpot(film, shot.look, places), filmSpot(film, shot.lookTo, places), t);
    view.fov = filmFov(filmMix(shot.lens, shot.lensTo, t));
    view.roll = filmMix(shot.roll, shot.rollTo, t);
    view.fstop = shot.fstop;
    view.shake = shot.shake;
    const FilmVec sharp = shot.focus.empty() ? view.look : filmSpot(film, FilmPoint{shot.focus, FilmVec{}}, places);
    view.focus = std::max(0.2f, std::hypot(sharp.x - view.camera.x, sharp.y - view.camera.y, sharp.z - view.camera.z));
    view.line = filmLineAt(shot, view.into);
    return view;
}

float filmTrack(const Film& film, const char* name, float at, float before) {
    float value = before;
    for (const FilmShot& shot : film.shots) {
        if (shot.start > at) {
            break;
        }
        const FilmTrack* track = filmTrackOf(shot, name);
        if (track == nullptr) {
            continue;
        }
        const float into = std::min(at - shot.start, shot.seconds);
        const std::vector<FilmKey>& keys = track->keys;
        // Before its first key the value is still what the shot before left, so a track may begin in the middle of a shot.
        for (size_t k = 0; k < keys.size() && into >= keys[k].at; ++k) {
            value = keys[k].value;
            if (k + 1 < keys.size() && into < keys[k + 1].at) {
                value = filmMix(keys[k].value, keys[k + 1].value, (into - keys[k].at) / (keys[k + 1].at - keys[k].at));
            }
        }
    }
    return value;
}

float filmWords(const Film& film, float at) {
    const int index = filmShotAt(film, at);
    if (index < 0 || at >= film.seconds) {
        return 0.0f;
    }
    const FilmShot& shot = film.shots[static_cast<size_t>(index)];
    const float into = at - shot.start;
    const FilmLine* line = filmLineAt(shot, into);
    const FilmSpeaker* who = line != nullptr ? film.speaker(line->who) : nullptr;
    if (who == nullptr || !who->machine || line->text.empty()) {
        return 0.0f;
    }
    // Said evenly over the line's time but for a breath at its end; a beat where a word starts, dying away over it.
    const float letters = static_cast<float>(line->text.size());
    const float place = (into - line->at) / std::max(0.1f, line->seconds * 0.92f) * letters;
    if (place >= letters) {
        return 0.0f;
    }
    const size_t here = static_cast<size_t>(place);
    const size_t space = here == 0 ? std::string::npos : line->text.rfind(' ', here - 1);
    const float start = space == std::string::npos ? 0.0f : static_cast<float>(space + 1);
    const float since = std::max(0.0f, place - start);
    return std::min(1.0f, since * 1.5f) * std::exp(-since * 0.22f);
}

std::vector<const FilmCue*> filmCues(const Film& film, float from, float to) {
    std::vector<const FilmCue*> out;
    for (const FilmShot& shot : film.shots) {
        for (const FilmCue& cue : shot.cues) {
            const float at = shot.start + cue.at;
            if (at > from && at <= to) {
                out.push_back(&cue);
            }
        }
    }
    return out;
}

namespace {

// How much of the shot is spoilt, looked at in five moments of it: 0 for none.
float filmSpoilt(const Film& film, const FilmShot& shot, const FilmStage& stage, const FilmPlaces& places, const FilmSight& sight) {
    constexpr int kFilmLooks = 5;
    constexpr float kFilmLensRadius = 0.14f;
    constexpr float kFilmAround = 0.45f;  // what is looked at may itself be solid
    Film one;
    one.places = film.places;
    one.solids = film.solids;
    one.shots.push_back(shot);
    one.shots.front().start = 0.0f;
    float bad = 0.0f;
    for (int i = 0; i < kFilmLooks; ++i) {
        const FilmView view = filmView(one, shot.seconds * static_cast<float>(i) / static_cast<float>(kFilmLooks - 1), stage, places);
        const FilmVec d{view.look.x - view.camera.x, view.look.y - view.camera.y, view.look.z - view.camera.z};
        const float far = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        bad += sight.blocked(view.camera, kFilmLensRadius) ? 2.0f : 0.0f;
        if (far > kFilmAround + 0.05f) {
            const float t = (far - kFilmAround) / far;
            bad += sight.clear(view.camera, FilmVec{view.camera.x + d.x * t, view.camera.y + d.y * t, view.camera.z + d.z * t}, 0.05f) ? 0.0f : 1.0f;
        }
    }
    return bad;
}

}  // namespace

std::vector<std::string> mendFilm(Film& film, const FilmStage& stage, const FilmPlaces& places, const FilmSight& sight) {
    // Turned about what it looks at, as cosine and sine; the smallest change that works is taken.
    static constexpr float kTurns[][2] = {{1.0f, 0.0f}, {0.9396926f, 0.3420201f}, {0.9396926f, -0.3420201f}, {0.7660444f, 0.6427876f}, {0.7660444f, -0.6427876f},
                                          {0.5f, 0.8660254f}, {0.5f, -0.8660254f}, {0.0f, 1.0f}, {0.0f, -1.0f}};
    static constexpr float kNearer[] = {1.0f, 0.8f, 0.62f, 0.45f};
    static constexpr float kLifts[] = {0.0f, 0.3f, -0.3f, 0.6f};
    std::vector<std::string> told;
    for (FilmShot& shot : film.shots) {
        if (shot.sure) {
            continue;
        }
        const float before = filmSpoilt(film, shot, stage, places, sight);
        if (before <= 0.0f) {
            continue;
        }
        FilmShot best = shot;
        float left = before;
        float least = before * 10.0f;
        const auto moved = [&](const FilmPoint& camera, const FilmPoint& look, const float* turn, float near, float lift) {
            const FilmVec c = filmSpot(film, camera, places);
            const FilmVec l = filmSpot(film, look, places);
            const float dx = (c.x - l.x) * near;
            const float dy = (c.y - l.y) * near;
            const FilmVec to{l.x + dx * turn[0] - dy * turn[1], l.y + dx * turn[1] + dy * turn[0], l.z + (c.z - l.z) * near + lift};
            return FilmPoint{camera.near, FilmVec{camera.at.x + to.x - c.x, camera.at.y + to.y - c.y, camera.at.z + to.z - c.z}};
        };
        for (size_t t = 0; t < std::size(kTurns); ++t) {
            for (size_t n = 0; n < std::size(kNearer); ++n) {
                for (size_t h = 0; h < std::size(kLifts); ++h) {
                    const float change = static_cast<float>((t + 1) / 2) + static_cast<float>(n) * 0.8f + static_cast<float>(h) * 0.5f;
                    if (change >= least) {
                        continue;
                    }
                    FilmShot next = shot;
                    next.camera = moved(shot.camera, shot.look, kTurns[t], kNearer[n], kLifts[h]);
                    next.cameraTo = moved(shot.cameraTo, shot.lookTo, kTurns[t], kNearer[n], kLifts[h]);
                    const float bad = filmSpoilt(film, next, stage, places, sight);
                    if (bad * 10.0f + change < least) {
                        least = bad * 10.0f + change;
                        left = bad;
                        best = next;
                    }
                }
            }
        }
        if (left < before) {
            shot = best;
        }
        told.push_back("shot \"" + shot.name + "\": " + (left <= 0.0f ? "something was in the way, moved" : left < before ? "something is in the way, moved as well as it goes" : "something is in the way and no try was clear"));
    }
    return told;
}

}  // namespace colony
