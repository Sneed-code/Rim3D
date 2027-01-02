// District rules: turns a city tile (tools/citygen, exported JSON) into a dense, dressed street district.
// The city generator decides where streets, plots, landmarks and highways are; this layer packs continuous
// street walls along every street, runs the market lane, composes each facade from kit pieces and dresses the
// ground. Plain C++20, no engine code; everything is a pure function of the input and the seed.
// Design: docs/design/city-district-rules.md
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Solids.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace colony::district {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

// ---- input: what the city generator already decided ----

struct Street {
    std::string id;
    std::string kind;      // Lane, Street, Avenue, Expressway, Market
    std::string district;
    double width = 8.0;
    std::vector<Vec2> points;
};

struct Plot {
    std::string id;
    std::string type;
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double d = 0.0;
    double yaw = 0.0;      // degrees; the facade looks along local -Y
    int storeys = 0;
    std::string access;
    double freeWidth = 0.0;  // market plots: clear walkway
};

struct DeckSpan {          // a piece of raised road; nothing tall may stand under it
    double x = 0.0;
    double y = 0.0;
    double yaw = 0.0;      // degrees, along the road
    double length = 0.0;
    double width = 0.0;
    double z = 0.0;
    std::string route;
    bool ramp = false;     // comes down to the ground
};

struct Venue {             // one big place on its own ground, by the rules of ColonySim/CityVenues.h
    std::string id;
    std::string type;
    double x = 0.0;            // the middle of its ground
    double y = 0.0;
    double yaw = 0.0;          // degrees; its front looks along local -Y
    std::string preset;        // type "Preset": the blueprint that stands there as a real building (data/blueprints), and its own box
    double wide = 0.0;
    double deep = 0.0;
    double street = 0.0;       // open ground before its front
    std::string over;          // type "Preset": what rises above its roof, a rule of districts.json `buildings`; empty for nothing
    int overStoreys = 0;
    double overWide = 0.0;     // its box, the middle `overY` metres behind the middle of the ground, its foot `overZ` high
    double overDeep = 0.0;
    double overY = 0.0;
    double overZ = 0.0;
};

struct Ground {            // an oblong of open ground
    double x = 0.0;
    double y = 0.0;
    double yaw = 0.0;
    double halfLength = 0.0;
    double halfWidth = 0.0;
};

struct Commons {           // open ground under a raised road at the end of a market lane
    std::string id;
    double x = 0.0;            // centre
    double y = 0.0;
    double yaw = 0.0;          // degrees, along the lane
    double halfLength = 0.0;
    double halfWidth = 0.0;
    double hallDepth = 0.0;    // at the far end
    // Ringway commons only: open ground inside a bend of a raised road. x, y is then the spot under the deck where one
    // walks out onto it, yaw looks across to the hall, and `inner` says which side the bend curls to.
    bool ringway = false;
    double inner = -1.0;       // +1 left, -1 right
    double hallAhead = 0.0;
    double hallAside = 0.0;    // towards the inner side
    std::vector<Ground> ground;
    std::vector<Vec2> edge;    // building line on the inner side
};

// What the exporter measured about each kit piece (data/city/district_pieces.json): its convex solids, corners as x, y, z.
struct PieceInfo {
    std::vector<std::vector<float>> solids;
    float box[6] = {};             // min x, y, z, max x, y, z
    float foot[6] = {};            // of what stands on the ground: a lamp's post without its arm
    bool nanite = false;
    bool wears = true;             // one of its materials is the wall finish of the house it is on
    int fitted = -1;               // a shop or a hall fitted out as a whole: it wears this finish whatever the house is made of
};
using PieceBook = std::map<std::string, PieceInfo>;  // by mesh name, without the "@finish"

// A second floor for people on foot over the streets (CityDistrictLayers.cpp, docs/design/city-layers.md). Its squares lie on a grid of
// kRaisedTile metres along the axes; where a building stands taller, or a hole is asked for, there is none.
inline constexpr double kRaisedTile = 6.0;
inline constexpr double kRaisedZ = 9.0;  // three of the map's levels up

struct RaisedStair {           // a straight stair of kRaisedStairLong metres from the street up to that floor
    double x = 0.0;            // its middle
    double y = 0.0;
    double yaw = 0.0;          // degrees, a multiple of 90; it climbs along its local +Y
    std::string piece;
};
inline constexpr double kRaisedStairLong = 15.0;
COLONY_API double raisedStairHeight(double along);  // over the street, so many metres from its foot; two landings (NC_DeckStair)

struct RaisedPlan {
    std::vector<std::array<double, 4>> floors;  // x0, y0, x1, y1
    std::vector<std::array<double, 4>> holes;
    std::vector<RaisedStair> stairs;
};

struct Input {
    RaisedPlan raised;
    double mainSigns = 0.0;        // how much of the rules' street signs this district gets
    std::vector<Street> streets;
    std::vector<Commons> commons;  // filled in by the rules
    std::vector<Venue> venues;
    std::vector<Plot> plots;
    std::vector<DeckSpan> decks;
    std::vector<DeckSpan> tracks;  // the maglev's beam: houses keep clear of it, the road rules don't count it
    std::vector<DeckSpan> deckEnds;  // where a raised road breaks off at the line to the next district: a wall goes across it here
    std::vector<Vec2> piers;
    std::vector<std::vector<Vec2>> water;
    PieceBook sizes;               // with a railway over the streets: every piece's box (no solids), so that none reaches into its way
};

// ---- what a district builds (data/city/districts.json, docs/design/city-estates.md) ----

struct Choice {                // one of several, by weight
    std::string name;
    double weight = 1.0;
};

// A tall building is a stack of rings. Every side of a ring is a row of bay pieces, in courses one above the other.
struct SignRule {              // hangs on a building's walls
    std::vector<Choice> what;
    double share = 0.5;            // of the bays
    double low = 4.0;              // metres over the ring's foot, from and to
    double high = 4.0;
    double out = 0.0;              // before the wall
    double each = 0.0;             // again every so many metres up the ring; 0: once
    bool edge = false;             // between two bays, not in the middle of one
    bool once = false;             // one for the whole side, in its middle
    bool top = false;              // stands on the ledge over the ring (`low` counts from there; `out` below 0: back from the edge)
    std::string light;             // what it throws on the street: a kind of lamp (Light::kind)
    double watts = 40.0;
};

struct MainSigns {             // signs hung on the older houses along the main streets, fewer in the side streets near them
    std::vector<SignRule> rules;   // `share` of the three metre bays of a front on a main street
    std::vector<std::string> streets;  // the kinds of street that count as main
    double fade = 90.0;            // metres from a main street after which there are none
    double side = 0.35;            // of the share, just round the corner
};

struct BuildingRing {
    double high = 12.0;            // one course, metres
    int least = 1;                 // courses; `most` 0 means as many as the plot's storeys still ask for
    int most = 1;
    double inset = 0.0;            // steps back this far from the ring below
    double side = 0.0;             // never wider or deeper than this; 0 as the ring below
    double cut = 0.0;              // corners: cut off by this much, in so many steps (half a side in 3 steps makes it round)
    int cutSteps = 1;
    double deep = 0.4;             // how far its pieces reach back; the solid core starts there
    std::vector<Choice> faces;
    std::vector<Choice> seams;     // what the columns between the main ones are; none: another of the faces
    bool braid = false;            // the first two faces by turns, along and up (a lattice of two halves)
    std::string corner;            // stands at every corner, 3 m high, stretched
    double cornerHigh = 0.0;       // or this high, one to a course
    std::string turn;              // the covered walk's bay at a free corner: this name with 0 (corner at its left) or 1
    std::vector<Choice> rims;      // along its top, where the building steps back or ends
    std::vector<SignRule> signs;
};

struct BuildingRule {
    std::string id;
    double bay = 6.0;              // metres
    double storey = 4.0;
    int leastStoreys = 4;          // whatever the plan says
    bool afloat = false;           // may stand in the water
    double front = 0.0;            // metres of its plot kept open before it, laid out as the ground `forecourt`
    std::string forecourt;
    double grow = 0.0;             // its plot grows towards the streets by up to this much on each side
    std::vector<int> finishes;
    bool open = false;             // no roof of its own: the raised floor lies on it
    bool oneFront = false;         // the same front from bottom to top: rings with the same faces share their main one, and nobody built it otherwise
    double vary = 0.0;             // one stands up to this much taller than the next, as a share of its height
    std::vector<BuildingRing> rings;
    std::vector<Choice> roof;      // what stands on top, in the middle
    int roofMost = 4;              // how many of them
    std::vector<std::string> roofGreen;  // shrubs and small trees between it
};

// What makes one district unlike another. An empty one (Harbourside) means the packed, patched houses of the first rules.
// Something that stands along a street or on open ground again and again (data/city/districts.json "things", "edge", "fill", "set").
struct Dressing {
    std::vector<Choice> what;
    double least = 10.0;           // metres from one to the next
    double most = 10.0;
    std::string from = "kerb";     // what `at` is measured from: the kerb, the house wall, the middle of the road
    double at = 1.2;
    double x = 0.0;                // "set" only: where on the ground, from -1 to 1
    double y = 0.0;
    double z = 0.0;
    double room = 1.0;             // free metres it needs either way
    double turn = 0.0;             // degrees; 0 faces the road, or out of the ground
    bool spin = false;             // any way round
    double share = 1.0;            // how many of the places are used
    double small = 1.0;            // size, from and to
    double large = 1.0;
    double narrowest = 0.0;        // width of the streets that have it
    double widest = 1000.0;
    double reach = 1.0;            // of the radius that is built in full
    bool lit = false;
    std::string light;             // kind of lamp in it
    double lightZ = 3.0;
    double lightOut = 0.0;         // towards the road
    double kelvin = 2900.0;
    double watts = 60.0;
    double tree = 0.0;             // on a raised floor: a tree of the district's own grows in it, its soil this high
    std::vector<std::string> by;   // on a raised floor: only beside these (beginnings of names), `at` metres from their middle; it has a cause
    bool before = false;           // `by` is a wall with a door in it: straight before that wall, `at` metres out and `side` metres to its right
    double side = 0.0;
    double along = 0.0;            // half its length, where it is longer than `room` either way
    bool flat = false;             // it lies in the floor: people walk over it
    std::string planted;           // a piece that grows in it, at the height `soil`, in the size `plantedSize`
    double soil = 0.0;
    std::array<double, 3> plantedSize{1.0, 1.0, 1.0};
    std::string on;                // "land" or "water" when it must stand there
    double apart = 6.0;            // "rows" only: metres from one row to the next
    std::vector<std::string> people;
};

// A stall one race keeps (district-wide list "keepers" by piece name): wherever the piece stands, its own lamp burns and somebody of that race has
// a place behind it. Loose goods have a race only.
struct StallKeeper {
    std::string race;              // a Lineages def
    Vec2 at{0.0, 0.0};             // where the keeper stands, in the piece's own metres; customers are at its -y
    std::array<double, 3> lamp{0.0, 0.0, 0.0};   // height 0: none
    std::array<double, 3> steam{0.0, 0.0, 0.0};
    int from = 0;                  // the hours it is kept; both 0: always
    int to = 0;
};

// The goods of other races on a share of the counters of a market lane (CityDistrictDress.cpp).
struct MarketTraders {
    double share = 0.0;
    std::vector<Choice> what;      // one of these chooses whose counter it is; all of that race's are laid out
};

// A better piece for old ones, wherever the rules put those (CityDistrictFurniture.cpp).
struct Better {
    std::vector<std::string> old;
    std::string by;
    std::vector<Choice> any;       // or one of these, by weight, when they are not all to be alike
    double x = 0.0;                // its origin against the old one's
    double y = 0.0;
    double z = 0.0;
    double turn = 0.0;
    double each = 0.0;             // the length of one, where the old piece is a wall stretched to any length
    double above = -100.0;         // only those that stand at least this high: on a raised road
    double share = 1.0;
    std::string with;              // and what is fixed to some of them
    double withShare = 0.0;
    double withY = 0.0;
    double withZ = 0.0;
    double withTurn = 0.0;
};

// Open ground of one kind: a farmyard, a container yard, a garden.
struct GroundRule {
    std::string floor;             // "commons", "paving" or a name of district_materials.json; empty: bare ground
    double inset = 1.5;            // from the ground's edge to the middle of what stands round it
    bool barrier = false;          // an arm at its gate
    double gate = 6.0;             // left open in the front of the edge
    std::vector<Dressing> set;        // once, at its place
    std::vector<Dressing> edge;       // round the edge, one after another
    std::vector<Dressing> rows;       // in straight rows that fill it, `least` metres apart in a row
    std::vector<Dressing> fill;       // scattered, `least` metres apart
    double folk = 0.0;             // people on a hundred square metres
};

// What the raised floor is made of, and what stands on it.
struct RaisedRule {
    std::vector<Choice> slabs;
    std::vector<Choice> rails;     // along its edge, one to a square's side, the edge along x and outside at -Y
    std::string corner;
    std::vector<Choice> columns;   // under it, from the street up
    std::vector<Dressing> fill;    // scattered, `least` metres apart
    std::vector<Dressing> rim;     // just inside the railing, facing in
    std::vector<Choice> hung;      // under it, over the street: on every so many squares
    double hungShare = 0.0;
    double folk = 0.0;             // people on a hundred square metres
};

struct Character {
    RaisedRule raised;
    std::string id;
    std::map<std::string, std::string> plots;  // plot type to building; types not named here stay with the packed houses
    std::vector<Choice> rows;      // buildings that close the streets between the plots
    int rowLeast = 6;              // storeys of those
    int rowMost = 9;
    int rowDeep = 12;
    double pavement = 0.0;         // width; 0 keeps the rules' own
    double alleyChance = -1.0;
    std::string street;            // "avenue": trees, lamps, beds; empty: poles, wires and clutter
    std::string road;              // the roadway's surface, a name of district_materials.json; empty: asphalt
    std::vector<std::string> trees;
    std::vector<Dressing> things;     // along its streets; empty: the avenue's own trees, lamps and beds
    std::vector<Choice> cars;      // what drives and parks; empty: the avenue's
    double traffic = 1.0;          // how many of them
    double rowShare = 1.0;         // how much of the street wall is built; 0 leaves the plots alone on their ground
    double folk = 1.0;             // people on the pavements
    std::vector<Dressing> shore;      // along the water's edge, facing it; `at` is metres inland
    std::string base;              // the bare ground between everything, a name of district_materials.json; empty: concrete
    std::vector<Choice> bridge;    // a covered way, 6 m a piece, between tall buildings that face one another
    std::map<std::string, GroundRule> grounds;
};

// How a part of the city looks from far off (tools/citygen/district/estate_far.py): rows of its picture for square and round buildings.
struct FarLook {
    std::vector<int> square;
    std::vector<int> round;
    double roundChance = 0.0;
};

// ---- rules (defaults follow docs/design/city-district-rules.md) ----

// A way people take through a district: everything within `reach` metres of it is built as fully as round the focus.
struct DetailWay {
    std::vector<Vec2> points;
    double reach = 45.0;
};

// ---- rooms one can go into (CityRooms.cpp, docs/design/city-rooms.md) ----

struct RoomFront {             // a closed ground floor bay that can be opened
    std::string open;          // the piece that takes its place
    std::string style;         // of the room behind it: which floor, walls and ceiling
    double wide = 3.0;         // one bay, metres
    double back = 0.25;        // where the room begins behind the front's own plane
    double high = 3.2;         // of the room
    double doorX = 0.0;        // the way in, from the bay's middle, and half its width
    double halfDoor = 1.1;
    bool whole = false;        // not a bay but a small house with walls, floor and roof of its own: the rule only furnishes it
    double deep = 0.0;         // whole: how far its room goes in; `wide` is the room's too, `back` counts from the house's middle
    double porch = 0.0;        // whole: how far its boards reach before the door
    double shift = 0.0;        // whole: the room's middle, across, from the house's
    std::vector<std::string> trades;  // what may be behind it; empty: anything
    std::string gang;          // whole: it stands in water; this piece, three metres long, leads to the nearest of `walks`
    std::vector<std::string> walks;
};

struct RoomCast {              // somebody of the story has their place in a room (docs/design/story.md "People in a city")
    std::string who;           // the key a quest's `cast` knows them by
    double x = 0.0;            // from the room's middle, metres; or as `from` says
    double y = 0.0;            // in from the front of this part of it; negative: out from its back wall
    double yaw = 0.0;
    double seat = 0.0;
    std::string act;           // as RoomUse::act
    std::string from;          // "left", "right": x in from that wall; "way": from the doorway in its back wall towards the middle
};

struct RoomPiece {             // a piece with a fixed place in a room, where RoomPart's rows would put it anywhere
    std::string what;
    double x = 0.0;            // both as RoomCast
    double y = 0.0;
    double yaw = 0.0;
    std::string from;
    bool uses = false;         // with who has something to do at it
};

struct RoomPart {              // what stands in a room, or in the one behind it
    std::vector<std::string> backRow;  // along the back wall in this order, the rest of the wall as `back` says
    std::vector<std::string> sideRow;  // the first along either side wall: a home wants its kitchen
    std::vector<Choice> back;  // along the back wall, one every `kRoomCell` metres
    std::vector<Choice> side;  // along both side walls
    std::vector<Choice> hang;  // on every stretch of side wall where nothing stands
    std::vector<Choice> high;  // and, where the room is tall, above everything
    std::vector<std::string> counter;  // one after the other in a line before the back wall
    double counterOut = 2.0;   // this far from it; who works there stands behind
    std::vector<Choice> middle;        // what stands free on the floor, on a grid
    double step = 3.0;
    std::vector<std::string> guests;   // what people come to do there
    int staff = 1;             // who stands behind the counter; without a counter only what stands there says who is there (Rules::roomUses)
    std::vector<RoomCast> cast;        // `who` with a ~ before it: nobody of the story, only somebody who does that there
    std::vector<RoomPiece> place;
};

struct RoomTrade : RoomPart {  // what is in one
    double wide = 5.0;         // the least room it takes
    double deep = 5.5;
    std::string sign;          // hangs over the door
    std::string floor;         // its own instead of the house's plain one, and its walls: one kind for all of a room
    std::vector<std::string> walls;
    std::string part;          // likewise the wall between the two rooms
    double watts = 0.0;        // of each lamp; 0: as the house has them
    bool spread = false;       // all over the district, not the nearest to its square first
    bool late = false;         // opened after all the others, so that they stay where they are without it
    std::string lot;           // only in a house raised by this building rule ("palace"); empty: anywhere
    double apart = 0.0;        // its door from the next one; 0: as the district's rooms have it
    bool innerDoor = true;     // a door in the back wall leads on into the house
    int from = 8;              // the hours somebody works there
    int to = 20;
    double behindDeep = 0.0;   // a second room behind a wall with a doorway, at least this deep; 0: none
    RoomPart behind;
};

struct RoomUse {               // somebody has something to do at a piece that stands in a room
    double x = 0.0;            // from the piece's middle, metres
    double y = 0.0;
    double yaw = 0.0;
    double seat = 0.0;         // the height one sits or lies at; 0: standing
    std::string who;           // work (somebody's job), home (who lives there), else what a passer-by does there
    std::string act;           // Motions act; Sleep: lies there
    int from = 0;              // the hours of it; both 0: as the trade has them
    int to = 0;
};

struct RoomAsk {
    std::string trade;
    int count = 1;
};

// ---- what makes a street believable (CityDistrictStory.cpp, CityDistrictTidy.cpp, docs/design/city-sense.md) ----

struct SenseRules {
    std::string mix = "street";    // of `mixes`: how well this district is kept
    std::map<std::string, std::array<double, 4>> mixes;  // of a hundred: well kept, used, worn, damaged (assets/condition.json)
    std::array<std::array<double, 2>, 4> wear{{{0.0, 0.04}, {0.18, 0.34}, {0.52, 0.72}, {0.88, 1.0}}};  // how much wear each of the four gets
    std::vector<std::vector<int>> families;  // wall finishes that go together: every side of a street draws one
    std::vector<int> raw;                 // finishes nobody ever painted: the poor's more often than the rich's
    std::map<std::string, std::vector<std::array<double, 5>>> glass;  // each facade piece's panes: x0, z0, x1, z1, y
    PieceBook boxes;               // measured boxes of borrowed pieces, which the piece book does not list
};

inline constexpr double kRoomCell = 3.0;  // floors, walls and ceilings come in squares of this side

struct Rules {
    MainSigns mainSigns;
    Vec2 focus;                    // full facades near here, simple shells further out
    double detailRadius = 170.0;
    double wholeTile = 0.0;        // half the side of a square round the focus that is built in full too; 0: only the circle
    std::vector<DetailWay> ways;   // and these
    double packRadius = 900.0;     // no packed street walls beyond this
    double ringRadius = 1500.0;    // looser rows of houses out to here
    double pavement = 2.5;
    double alleyChance = 0.10;
    double marketStallDepth = 2.5;
    double marketServiceGap = 1.8; // between the stalls and the shop fronts
    double commonsLength = 118.0;  // forecourt past a market lane's mouth, reaching under and beyond the raised road
    double commonsHallDepth = 17.0;  // its far end is closed by the old market hall
    double commonsHalfWidth = 21.0;
    double spireStorey = 3.55;  // height of a storey in a spire, metres: taller than in a house
    double bendTurn = 98.0;          // a ringway commons wants this much bend ahead of where one enters it, degrees
    double hallWidth = 49.0;
    bool slaveMarket = true;         // one slave market on a street this far from the square (docs/design/slave-market.md)
    double slaveMarketNear = 45.0;
    double slaveMarketFar = 130.0;
    int lotMin = 6;
    int lotMax = 13;
    Character character;
    std::vector<Dressing> underRail;    // what is set up under the world railway's viaduct, on both sides of its middle
    std::vector<Better> better;
    std::map<std::string, StallKeeper> keepers;  // by piece
    MarketTraders traders;
    std::vector<Dressing> furniture;    // along every kerb of this district, after everything else; empty: no signs and lights either
    std::map<std::string, BuildingRule> buildings;
    std::map<std::string, RoomFront> roomFronts;  // by the closed piece
    std::map<std::string, RoomTrade> roomTrades;
    std::map<std::string, std::vector<RoomUse>> roomUses;  // by the piece
    std::vector<RoomAsk> roomAsks;     // what this district opens, the most important first
    double roomReach = 75.0;           // no further from the square, so that its people come there
    double roomSpread = 330.0;         // and those that are spread over the district
    double roomApart = 16.0;           // from the door of one to the next
    SenseRules sense;
    std::map<std::string, FarLook> looks;  // by the two letters that name a part of the city; the others keep the patched houses
};

// ---- output ----

enum class LotKind : std::uint8_t { Market, Frame, Walkup, Far, Office, Estate };  // Office: no shops on the ground floor; Estate: by a BuildingRule

enum class Kept : std::uint8_t { Well, Used, Worn, Damaged };
enum class Cause : std::uint8_t { None, Years, Leak, Fight, Empty };  // why it is worn or broken

struct Story {                 // who has a building, and what became of it: everything about its looks follows from this
    float wealth = 0.5f;       // 0 poor .. 1 rich; the houses round it are about as rich
    float age = 0.5f;          // 0 new .. 1 old
    Kept kept = Kept::Well;
    Cause cause = Cause::None;
    float wear = 0.0f;         // what its walls show of that, 0 to 1
    float tone = 0.5f;         // a shade lighter or darker, warmer or cooler than others of its finish
    float tall = 0.0f;         // of BuildingRule::vary
    int paint = 0;             // the colour of its sheet iron, shutters and awnings
    int rail = 0;              // its balconies' kind of railing
    int rhythm = 0;            // where the bays stand that differ from the rest
    std::vector<std::string> mains;    // by ring: the bay it is made of; a packed house has one: loggia, balcony or window
    std::vector<std::string> accents;  // and the one that breaks the row
    bool enclosed = false;     // nobody gets to its foot from the street: its way in is through the house before it
};

struct Lot {
    std::string id;
    std::string street;
    LotKind kind = LotKind::Frame;
    double x = 0.0;                // front left corner as seen from the street
    double y = 0.0;
    double yaw = 0.0;              // degrees; facade looks along local -Y
    int w = 8;
    int d = 12;
    int storeys = 4;
    int finish = 0;
    bool joinLeft = false;         // shares a wall with the next lot on that side
    bool joinRight = false;
    int order = 0;
    std::string building;          // Estate: which rule
    double walk = 0.0;             // Estate: the covered walk round its foot is this deep; the ground inside it is solid
    int coverLeft = 0;             // storeys the house next door hides of each side wall
    int coverRight = 0;
    bool streetLeft = false;       // that side looks on a street: a corner house has two fronts
    bool streetRight = false;
    Story story;
    double height() const;
};

struct Block {                 // a building raised by a rule on a plot of its own (the rows' are among the lots): its foot
    std::string id;
    double x = 0.0;            // the middle
    double y = 0.0;
    double yaw = 0.0;
    double w = 0.0;
    double d = 0.0;
    Story story;
    double high = 0.0;         // of what was built
    std::string rule = {};     // the BuildingRule's name
};

struct Room {                  // a room one can walk into: its floor, on the ground
    std::string trade;
    std::string style;
    std::string house;         // the lot or block it is in
    double x = 0.0;            // the middle of its open front, inside the wall
    double y = 0.0;
    double yaw = 0.0;          // degrees; it looks out along local -Y, the room goes in along +Y
    double w = 0.0;
    double d = 0.0;
    double h = 0.0;
    double doorX = 0.0;        // the way in
    double halfDoor = 1.1;
    double front = 0.0;        // how far before it the street begins
    double split = 0.0;        // where the wall to the room behind stands; 0: one room
    bool bare = false;         // the walls are the house's own (RoomFront::whole)
};

struct Instance {
    float x, y, z, yaw, pitch, roll, sx, sy, sz;
    float seed;                    // 0..1 random, for tint and lit windows
    float style;                   // colour index, piece specific
    float lit;                     // 0 off .. 1 on
    float tone = 0.5f;             // its building's shade (Story::tone); a loose thing has its own
    float wear = -1.0f;            // 0 as new .. 1 broken; under 0: not dealt yet
};

struct Cable {
    float ax, ay, az, bx, by, bz, sag, radius;
};

struct Person {
    float x, y, z, yaw;
    std::string action;            // keeper and work (work in a room), home (lives in one), cast:<key> (the story's), walk, browse, vendor, sit, chat, lean, stand; at the slave market captive, dealer, warden
    std::uint32_t seed = 0;
    float seat = 0.0f;             // the height of what one sits or lies on just there; 0: on one's feet
    std::string act = {};          // what one is seen doing (RoomUse::act)
    int from = 0;                  // the hours it is somebody's place; both 0: always
    int to = 0;
    std::string race = {};         // the Lineages def whoever keeps this stall has; empty: anybody
};

struct Light {
    float x, y, z, kelvin, watts;
    std::string kind;              // bulb, lantern, basket, lamp, tube, sign
};

struct Ribbon {                    // ground strip
    std::string material;          // asphalt, paving
    float width = 0.0f;
    int order = 0;
    std::vector<Vec2> points;
};

struct Frontage {                  // ground floor for ColonySim/ShopFronts
    std::string id, street, district;
    double x, y, z, yaw;
    float width;
    int storeys, order;
};

// The slave market's plot: gate in the middle of its front. `lot` is its front left corner, as for a house.
inline constexpr double kSlaveYardWide = 34.0;
inline constexpr double kSlaveYardDeep = 29.0;
struct SlaveYard {
    bool built = false;
    Lot lot;
};

// A stair or a ledge people walk on above the street: a straight strip whose height goes evenly from za at a to zb at b.
struct Slope {
    Vec2 a;
    Vec2 b;
    double za = 0.0;
    double zb = 0.0;
    double half = 1.0;  // half its width
};

// Ground of a venue that isn't for everybody (docs/design/garrison.md): an oblong, x and y its middle.
struct GuardedArea {
    std::string name;  // command, cells, armoury, bunks
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double d = 0.0;
    double yaw = 0.0;
};

struct Output {
    SlaveYard slaveMarket;
    std::vector<GuardedArea> guarded;
    std::vector<Lot> lots;
    std::vector<Block> blocks;
    std::vector<Room> rooms;
    std::vector<Lot> gardens;               // plots whose house is gone: overgrown, nothing built on them
    std::map<std::string, std::vector<Instance>> pieces;
    std::vector<Cable> cables;
    std::vector<Person> people;
    std::vector<Light> lights;
    std::vector<Ribbon> ribbons;
    std::vector<Frontage> frontages;
    std::vector<Commons> commons;
    std::vector<std::string> closedRoutes;  // ramps that gave way to a commons
    std::string base = "YARD";              // surface of the ground nothing else lies on
    std::vector<Vec2> raised;               // the middles of the squares of the raised floor
    std::vector<RaisedStair> stairs;        // and the ways up to it
    std::vector<Slope> slopes;              // where the ground people walk on is higher than the street (CityGround.cpp)
};

// Adds a layout tile of the city generator (streets, plots, water) to the input; false when the text is not one.
COLONY_API bool readLayoutTile(const std::string& json, Input& in);
// Adds the decks, ramps and piers of the highways module's output.
COLONY_API bool readHighway(const std::string& json, Input& in);

// A scene file (tools/citygen/district/scene.py): tile and highway in one, with where to look and the seed.
COLONY_API bool readScene(const std::string& json, Input& in, Rules& rules, std::uint64_t& seed);
// The character the scene asks for and all buildings, from data/city/districts.json; call it after readScene. True when the
// scene asks for none. False when the text is damaged or lacks what is asked for.
COLONY_API bool readDistricts(const std::string& json, Rules& rules);

COLONY_API Output build(const Input& in, const Rules& rules, std::uint64_t seed);

// How far a point is from what is built in full, as if that were the circle round the focus: under `detailRadius` it is inside.
COLONY_API double detailAway(const Rules& rules, double x, double y);

// ---- the world's roads and railways at a district's edge (CityDistrictLinks.cpp) ----

inline constexpr const char* kLinkRoadId = "world.road.";  // how the streets begin that a world road is laid as
inline constexpr const char* kLinkRailId = "world.rail";    // the route of the world railway's beams (Links::beams)
inline constexpr double kSeamWide = 14.0;  // the boulevard where two districts meet, half of it in each
inline constexpr int kLinkPierEvery = 8;  // points of a line (2 m each) from one pier of the viaduct to the next

inline constexpr double kLinkRampM = 4.9; // rails lower than this over the street: nobody goes under them

struct LinkAsk {
    struct Road {
        int dir = 0;           // the side, 0..7 as World::kNeighbourDx/Dy
        double cross = 0.5;    // how far along that side, 0..1 (west to east, or by rising y)
        double width = 9.0;
    };
    struct Line {
        int from = -1;
        int to = -1;
        double fromCross = 0.5;
        double toCross = 0.5;
        bool station = false;  // `from` is no side: it comes from the city's own station, whose rails lie in the street
        Vec2 middle{};         // of that station, and which way its rails go (degrees)
        double yaw = 0.0;
    };
    struct Next {              // a district on the tile beside this one; both are whole tiles, `size` a side
        int tile = -1;
        double x = 0.0;        // its middle, from the focus: a whole tile east or west, or half a one over and a whole one up or down
        double y = 0.0;
    };
    double size = 384.0;       // the map's side, its middle at the rules' focus
    bool lean = false;         // of the tile only the circle, the boulevards and the ways to them are built in full
    double railHigh = 9.0;     // the rails over the streets
    double railOver = 7.5;     // and over a raised road's surface
    double railSlope = 0.04;
    double railWidth = 10.0;
    std::vector<Road> roads;
    std::vector<Line> rails;
    std::vector<Next> next;
};

struct Links {
    struct Line {
        int from = -1;
        int to = -1;
        int ownFrom = 0;           // the points before it are the same as an earlier line's
        std::vector<Vec2> points;  // every 2 m
        std::vector<double> z;     // the top of the rails, over the district's ground
        std::vector<int> piers;    // the points its own piers stand under, kLinkPierEvery apart or a multiple of it
        bool station = false;      // begins on the station's rails, `out` metres from its middle, ahead or (`back`) behind
        bool back = false;
        double out = 0.0;
    };
    std::vector<Street> roads;
    std::vector<Line> lines;
    std::vector<DeckSpan> beams;   // the viaduct, for the houses
    std::vector<Vec2> piers;       // and its piers, for the traffic
    std::vector<Vec2> ramp;        // where it is too low to go under
    PieceBook sizes;               // Input::sizes
    std::vector<LinkAsk::Next> next;
    double size = 0.0;             // of the tiles, when there are any beside it or this one is walked from side to side
    double wholeTile = 0.0;        // Rules::wholeTile and Rules::ways
    std::vector<DetailWay> ways;
    std::vector<std::string> presets;  // whose blueprints are there: only those venues are built (CityGround.cpp)
};
COLONY_API Links planLinks(const Input& in, const Rules& rules, const LinkAsk& ask, const PieceBook& book);
COLONY_API void addLinks(Input& in, Rules& rules, const Links& links);  // before build

struct GroundPatch {           // of the bare ground under everything, from the focus, metres
    double x0 = 0.0;
    double y0 = 0.0;
    double x1 = 0.0;
    double y1 = 0.0;
    int next = -1;             // in Links::next when it lies on that tile
};
COLONY_API std::vector<GroundPatch> groundPatches(const Links& links);
// What a district shows of the tiles beside it is only a backdrop: their own maps have the real thing. Takes out of `city` all that
// lies in the square of `next` and returns it, so that it can be left out as soon as that map is there to be seen (after placeHighway).
COLONY_API Output takeBeyond(Output& city, const Links& links, const LinkAsk::Next& next, Vec2 focus);
// The tall buildings of the district on that tile, with their big names and screens, where they really stand (data/city/skylines/<scene>.json, made by
// tools/citygen/district/skyline.py): added to what `takeBeyond` gave, in place of the simple houses there. False if the text is no skyline.
COLONY_API bool addSkyline(const std::string& text, const LinkAsk::Next& next, Vec2 focus, Output& theirs);

// Rows of real house walls for tools/citygen/district/far_kit.py to photograph: the far city's houses wear those pictures. One row
// per finish, 60 m apart along Y and all alike: 24 m of frame house, 15 m of market house, 12 m of walk-up, 12 m of a free side and
// 12 m of a back, all looking along -Y.
COLONY_API Output wallSheet(std::uint64_t seed);

// Adds the raised road's own pieces to the output, with the cars on it: not on closed ramps, and not the piers a commons
// has its own kind for. `json` is the highways module's output.
COLONY_API bool placeHighway(const std::string& json, std::uint64_t seed, Output& out);

enum class Quality { Low, Medium, High, Ultra };
// Takes away what a graphics setting does not show. Structure always stays; the same seed always loses the same pieces.
// Drops what a setting does not show. With a reach (metres from the focus that a player can stand), also what nobody could ever
// come close enough to see.
COLONY_API void applyDetail(Output& out, Quality quality, Vec2 focus = {}, double reach = 0.0);
// How far a piece is drawn, in metres; 0 = as far as one can see.
COLONY_API float viewDistance(const std::string& mesh, Quality quality);
// Real lights near the player; the rest only glow.
COLONY_API int lightBudget(Quality quality);

COLONY_API bool readPieceBook(const std::string& json, PieceBook& book);
// The solid shapes of all placed pieces within `radius` of a point, where walkers and physics meet them.
COLONY_API std::vector<SolidPlate> placedSolids(const Output& out, const PieceBook& book, Vec2 at, double radius);

// True when two lots' floor plans overlap by more than a hair; exposed for the tests.
COLONY_API bool lotsOverlap(const Lot& a, const Lot& b, double slack = 0.05);

}  // namespace colony::district
