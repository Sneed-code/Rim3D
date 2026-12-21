#pragma once

// Shop fronts, signs and street paint for city streets (sneed 2026-12-21: "signs, shop fronts and graffiti so city
// streets don't repeat"; docs/design/shop-fronts.md).
//
// The city generator hands over the ground-floor frontages of a tile (one per shop unit or blank wall, in order along
// each street). dress() gives each one a trade, a name, a front (shutter, glazed window, stall...), an awning, a colour
// scheme, its signs (text, font, size, mount, light) and the paint on its walls (tags, throw-ups, crew marks, slogans,
// stencils, posters, Concord notices, stickers and painted-over patches). Everything comes from the defs in
// data/defs/ShopTrades, SignStyles, ShopFronts, Graffiti and SignWords, so new trades or sign kinds are data only.
//
// Rules that stop streets repeating: no trade twice in a row on a street (market trades may pair), a cap on any one
// trade per street, every shop name unique in the call, colour schemes and main sign kinds differ from both
// neighbours, and graffiti belongs to the crew whose turf (a grid of turfCellM cells) the wall stands in, so one block
// reads as one crew's ground and the next block as another's.
//
// Deterministic: same frontages, defs, seed and hour give the same result (colony::Rng only). The result is cosmetic
// dressing plus shop names and opening hours; it has no other sim state, so a save keeps only the seed.

#include "ColonySim/Api.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;

namespace shopfronts {

// One ground-floor frontage. Local frame: x runs along the frontage from its left end (seen from the street), z is up
// from the pavement, "out" is towards the street. The facade faces the frame's local -Y (citygen INTERFACE.md).
struct Frontage {
    std::string id;           // stable address, e.g. "C4.HA.L15.f2"
    std::string street;       // street id; neighbours are frontages of the same street
    std::string district;     // district code: PA CC HA NA HG ST FU DC GB
    float x = 0.0f;           // world position of the left end at pavement level, metres
    float y = 0.0f;
    float z = 0.0f;
    float yawDeg = 0.0f;
    float widthM = 6.0f;
    float groundStoreyM = 3.6f;
    int storeys = 3;
    int order = 0;            // position along the street
    std::string use = "shop"; // shop (may still turn out a blank wall by the district's shop share) | blank
};

struct Sign {
    std::string style;        // SignStyles defName
    std::string mount;        // fascia, fasciaStrip, projecting, hanging, pier, wall, window, lanterns, banner, awning, ground, wallHigh
    float x = 0.0f;           // centre, local frame
    float z = 0.0f;
    float out = 0.0f;         // centre distance from the wall towards the street
    float w = 1.0f;
    float h = 0.5f;
    float d = 0.05f;
    float yawDeg = 0.0f;      // 0 flat on the facade, 90 sticking out (projecting, hanging)
    bool vertical = false;    // letters stacked top to bottom
    std::vector<std::string> lines;
    std::string font;         // font family name (tools/signs/fonts.json maps it to a free font file)
    std::string fg;           // text colour
    std::string bg;           // board colour, or "" for none
    std::string background;   // palette, none, dark, brass, paper, cloth, scrap, chalk, paint
    std::string light;        // none, backlit, halo, neon, bulbs, led, lantern, spot
    bool lit = false;
    float flicker = 0.0f;     // 0 steady .. 1 failing
    int deadLetters = 0;      // letters that stay dark when lit
    float wear = 0.0f;        // 0 new .. 1 faded, rusted, peeling
    uint32_t seed = 0;        // for the texture baker's grain, rust and drips
};

struct Paint {
    std::string kind;         // Graffiti defName (Tag, ThrowUp, Piece, Stencil, Slogan, CrewMark, Scratch, PasteUp, Notice, Stickers, Buff)
    std::string surface;      // wall, shutter, door, pier, glass
    float x = 0.0f;           // centre, local frame (on the wall, out = 0)
    float z = 0.0f;
    float w = 1.0f;
    float h = 0.3f;
    float rotDeg = 0.0f;      // slight tilt
    std::string text;         // may hold several lines split by '|'
    std::string font;
    std::vector<std::string> colours;
    std::string crew;         // turf owner (tags, throw-ups, pieces, crew marks)
    std::string paint;        // marker, bubble, piece, stencil, roller, scratch, paper, sticker, buff
    float age = 0.0f;         // 0 fresh .. 1 faded nearly away
    bool drips = false;
    int layers = 1;           // posters pasted over each other, stickers in a cluster
    uint32_t seed = 0;
};

struct ShopFront {
    std::string frontageId;
    std::string trade;        // ShopTrades defName, "" for a blank wall
    std::string name;
    std::string tagline;
    std::string front;        // ShopFronts front defName ("" for a blank wall)
    std::string frontMaterial;// a free scan id (Poly Haven) for the front's main surface
    std::string awning;       // ShopFronts awning defName ("None" for none)
    std::string awningMaterial;
    float awningDepthM = 0.0f;
    float awningDropM = 0.0f;
    std::string awningColour;
    std::string awningStripe; // second stripe colour, "" when plain
    std::string palette;      // ShopFronts palette defName
    std::vector<std::string> colours;  // base, trim, text, accent
    bool open = false;        // open at the hour asked for
    float shutter = 0.0f;     // 0 up .. 1 fully down
    int openHour = 0;
    int closeHour = 0;        // may pass 24 (open past midnight)
    std::vector<Sign> signs;
    std::vector<Paint> paint;
};

// The defs, read once.
struct COLONY_API Rules {
    bool loaded = false;
    std::vector<std::string> errors;
    struct Impl;
    std::unique_ptr<Impl> impl;
    Rules();
    ~Rules();
    Rules(const Rules&) = delete;
    Rules& operator=(const Rules&) = delete;
    bool load(const DefDatabase& defs);
};

COLONY_API std::vector<ShopFront> dress(const std::vector<Frontage>& frontages, const Rules& rules, uint64_t seed, int hour = 20);

// Frontages from JSON (an array of objects with the Frontage field names), for simrun and tools. False on bad JSON.
COLONY_API bool frontagesFromJson(const std::string& text, std::vector<Frontage>& out);
// A test street: `count` frontages of a district along one straight street (simrun and previews).
COLONY_API std::vector<Frontage> testStreet(const std::string& district, int count, uint64_t seed);
COLONY_API std::string toJson(const std::vector<Frontage>& frontages, const std::vector<ShopFront>& fronts, uint64_t seed, int hour);

}  // namespace shopfronts
}  // namespace colony
