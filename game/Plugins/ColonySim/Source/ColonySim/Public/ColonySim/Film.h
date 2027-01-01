#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <string>
#include <utility>
#include <vector>

namespace colony {

// A scene the player watches (docs/design/scenes.md): a `Scenes` def read into shots, and what every moment of it looks like.
// No game state: it reads a def and answers questions about a time, so it can be tested without Unreal. Unreal's
// UFilmSubsystem plays it.
//
// The stage: metres, with the middle of the thing the scene is about at 0, 0 on the floor. x runs from it to where the
// player stands and on into the room, y to the side, z up. The side y points to is the one with more room, so a camera
// written at y = 1.7 is never put into the nearer wall.

struct FilmVec {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// Where a camera is or looks: a spot on the stage, or so far from somebody or something (`near`): "face" and "you", the
// player's own, which move, one of the def's `places`, or `face:<key>` and `<key>`, the face and chest of one of the people of a
// talk (TalkScene.h).
struct FilmPoint {
    std::string near;
    FilmVec at;
};

struct FilmLine {
    float at = 0.0f;       // seconds into its shot
    float seconds = 3.0f;
    std::string who;       // a key of the def's `speakers`
    std::string text;
    std::string voice;     // a SoundCues def once it is spoken; empty for none
    bool carried = false;  // it goes on over a cut: the same words lie in the next shot or the one before (`at` below 0) too
};

struct FilmCue {
    float at = 0.0f;
    std::string what;   // kneel, stand, hand, grip (the hand shut round something), handDown, dust, sound, feel; in a talk
                        // also talk, hush, look, gesture
    std::string value;  // the sound, the feeling, the gesture, whom to look at
    std::string who;    // one of the people of a talk; empty for the player
};

struct FilmKey {
    float at = 0.0f;
    float value = 0.0f;
};

// Something that goes up and down over a shot: light, white, fade, `sound:<name>` for a loop of the
// def's `sounds`, `pose:<part>:pitch` (yaw, roll) for a part of the def's `actor`, in degrees.
struct FilmTrack {
    std::string name;
    std::vector<FilmKey> keys;
};

struct FilmShot {
    std::string name;
    float seconds = 5.0f;
    float start = 0.0f;  // seconds into the scene, worked out
    float lens = 35.0f;  // millimetres, on a 36 mm wide film; from, to
    float lensTo = 35.0f;
    FilmPoint camera, cameraTo;
    FilmPoint look, lookTo;
    std::string ease;    // "even", "soft" (slow at both ends), "settle" (fast, then slow), "gather" (slow, then fast)
    float roll = 0.0f;   // degrees
    float rollTo = 0.0f;
    float fstop = 4.0f;  // small: soft background
    std::string focus;   // what is sharp: face, you or a place; empty for what it looks at
    float shake = 0.0f;  // 1: a camera held in the hand
    std::vector<FilmLine> lines;
    std::vector<FilmCue> cues;
    std::vector<FilmTrack> tracks;
    bool sure = false;   // worked out on the spot with a clear view (planTalk): filmKeepIn leaves its camera alone
    bool walk = false;   // the player walks to the mark while it lasts
    bool any = false;    // `near` may name people only the talk knows
};

struct FilmSpeaker {
    std::string key;
    std::string name;
    float color[3] = {1.0f, 1.0f, 1.0f};
    bool machine = false;  // the light pulses with the words
    bool narrator = false; // heard and not seen: in italics, without a name
};

struct FilmPlace {
    std::string name;
    FilmVec at;
};

struct FilmBox {  // something solid on the stage, which the camera keeps out of
    FilmVec low;
    FilmVec high;
};

struct FilmLoop {  // a sound that goes on, as loud as its track `sound:<name>`
    std::string name;
    std::string cue;
    FilmVec at;
};

// A part of somebody on the stage who isn't a pawn: a machine whose joints the tracks turn. It hangs from `parent` (or
// stands on the stage) and turns about `pivot`; its mesh is modelled in place, so with no pose everything fits together.
struct FilmPart {
    std::string name;
    std::string mesh;
    std::string parent;
    FilmVec pivot;
    bool own = false;   // its mesh is modelled about its own middle and stands at `pivot` (`at` in the def)
    bool held = false;  // it hangs from the player's right hand
};

struct Film {
    std::string name;
    std::string label;
    std::vector<FilmSpeaker> speakers;
    std::vector<FilmPlace> places;
    std::vector<FilmBox> solids;
    std::vector<FilmLoop> loops;
    std::vector<FilmPart> parts;
    std::vector<FilmShot> shots;
    float seconds = 0.0f;
    float skipHold = 0.6f;  // seconds a key is held to skip it
    bool loose = false;     // plays where the player stands, with no thing on the stage
    float aspect = 2.39f;   // the picture's shape between the black bars; 0 for none

    COLONY_API const FilmSpeaker* speaker(const std::string& key) const;
};

// The room round it, in stage metres: the camera keeps out of the walls.
struct FilmStage {
    float backX = -1.0f;    // the wall behind the machine
    float frontX = 5.0f;    // the wall behind the player
    float openY = 3.0f;     // the wall on the side with more room
    float nearY = -3.0f;    // and the other, a negative number
    float height = 2.8f;
    float margin = 0.3f;    // the camera stays this far from all of them
};

// Where the player's character is right now, in stage metres.
struct FilmPerson {
    std::string key;
    FilmVec face;
    FilmVec chest;
};
struct FilmPlaces {
    FilmVec face{1.5f, 0.0f, 1.6f};
    FilmVec you{1.5f, 0.0f, 1.2f};
    std::vector<FilmPerson> people;  // the others of a talk
};

// What stands on the stage, asked by whoever places a camera (stage metres). The sim's own shapes answer (TalkMapSight); Unreal
// adds what only it knows.
class FilmSight {
public:
    virtual ~FilmSight() = default;
    // Something is within `r` of the point: a wall, the ground, a ceiling, furniture, leaves.
    virtual bool blocked(const FilmVec& at, float r) const = 0;
    // Nothing stands between the two points, for something as thick as `r` either way.
    virtual bool clear(const FilmVec& a, const FilmVec& b, float r) const = 0;
};

struct FilmView {
    int shot = -1;
    float into = 0.0f;       // seconds into the shot
    FilmVec camera;
    FilmVec look;
    float fov = 60.0f;       // degrees across
    float roll = 0.0f;
    float fstop = 4.0f;
    float focus = 2.0f;      // metres from the camera
    float shake = 0.0f;
    const FilmLine* line = nullptr;  // what is being said
};

COLONY_API Film readFilm(const Def& def);
// What is wrong with it, in words sneed can act on: a line that runs over the end of its shot, too much to read in the time.
COLONY_API std::vector<std::string> filmProblems(const Film& film);
// The picture `at` seconds into the scene; the last frame holds after its end.
COLONY_API FilmView filmView(const Film& film, float at, const FilmStage& stage, const FilmPlaces& places);
// A track's value: between its keys in a straight line, held outside them, and carried on through shots that don't have it.
COLONY_API float filmTrack(const Film& film, const char* name, float at, float before = 0.0f);
// 0 to 1: how loud a speaker marked `machine` is speaking right now, a beat for every word.
COLONY_API float filmWords(const Film& film, float at);
// The cues after `from` and up to `to` (from -1 to have those at 0).
COLONY_API std::vector<const FilmCue*> filmCues(const Film& film, float from, float to);
// The camera, kept inside the walls and out of what is solid.
COLONY_API FilmVec filmKeepIn(const Film& film, const FilmVec& camera, const FilmStage& stage);
COLONY_API float filmFov(float lensMm);
// Shots set by hand, looked at where they are about to be filmed: one whose camera stands in something, or sees something
// other than what it looks at, is turned, brought nearer or lifted until it is clear. A shot that is clear stays as written. Gives
// a line for each that was changed or that no try could clear.
COLONY_API std::vector<std::string> mendFilm(Film& film, const FilmStage& stage, const FilmPlaces& places, const FilmSight& sight);

}  // namespace colony
