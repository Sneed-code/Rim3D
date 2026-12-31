// How a city district breaks (docs/design/city-breaking.md): windows, walls, balconies, trees, lamps, and whole houses that come
// down when too little of them is left. By rule and by KIND of piece (data/city/breaking.json), never by model: whatever the
// district rules place gets its damage from what it is. A pure function of the district and the hits, in the district's own metres,
// so the game, the tests and the previews all break it the same way. Nothing is kept for a piece until it is first hit.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/CityDistrict.h"

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony::district {

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

enum class BreakAct : std::uint8_t {
    None,    // stays as it is, with a reason
    Core,    // the solid inside a house: cut open where a wall goes
    Wall,    // takes holes, then goes bay by bay
    Whole,   // a house that is one model: holes, then it comes down
    Holes,   // a landmark: holes, but it stays up
    Part,    // falls to pieces
    Topple,  // falls over
};

struct BreakKind {
    std::string name;
    std::vector<std::string> match;
    std::string made;
    BreakAct act = BreakAct::None;
    float hp = 0.0f;
    float glass = 0.0f;    // its panes go first, at this much
    float tough = 1.0f;    // times the numbers of a wall
    bool house = false;    // part of the house it stands on: goes when that part of the house goes
    bool lamp = false;     // a lamp burns at it
    bool thin = false;     // shots go past it: leaves, cloth, bars
    std::string stretch;   // the axes a piece of it is stretched along: it can be cut there
    double size[3] = {0.6, 0.6, 1.0};  // where nobody measured the model
};

struct BreakMade {
    std::string chunk;     // the model of its broken bits
    float dust = 0.0f;
    float bearsPa = 1.0e9f;
    std::string sound;
};

struct BreakRules {
    std::vector<BreakKind> kinds;
    std::map<std::string, BreakMade> made;
    float pane = 20.0f;          // a window
    float wallHole = 420.0f;
    float wallGone = 1260.0f;
    float frame = 1680.0f;       // what carries one cell of a house, behind its wall
    double holeLeast = 0.55;     // radius
    double holeMost = 1.35;
    double cell = 3.0;
    double wideCell = 6.0;
    double wideStorey = 4.0;
    double roomDeep = 3.4;
    double standShare = 0.5;     // of a storey: with less of it left everything over it comes down
    int overhang = 2;            // storeys that hang on by one side
    int crush = 3;               // falling storeys that take the ones under them along
    double creak = 1.4;          // seconds of warning
    std::vector<std::string> keep;  // "standing": lots ("808") and ready-made buildings (by name) that lose pieces and cells but never come down whole
    double pileShare = 0.24;
    double pileMost = 4.5;
    double glassReach = 2.6;     // a blast breaks windows this many times further out than walls
    double mendSmall = 1.0;      // days, off screen
    double mendWall = 4.0;
    double mendHouse = 20.0;

    int kindOf(const std::string& piece) const;  // the longest name start that fits; -1: none
};
COLONY_API bool readBreaking(const std::string& json, BreakRules& rules, std::string& error);

inline constexpr int kMostBites = 6;

// A bite out of a piece, in the piece's own frame (metres before its stretching). Round ones are ragged balls, the others boxes.
struct Bite {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float rx = 0.0f, ry = 0.0f, rz = 0.0f;
    bool round = true;
};

// What is seen of it, in order: Unreal and the previews play these on the drawn district.
struct BreakOp {
    enum class What : std::uint8_t {
        Remove,   // this piece is gone; with `group` it falls with that part of its house first
        Add,      // this piece is there now, with its bites
        Burst,    // bits and dust fly from `at`, `power` metres wide, along `dir`
        Fall,     // the part of a house called `group` comes down: after `wait` seconds, `power` metres deep
        Topple,   // the piece `at` turns over along `dir` as far as `tilt` degrees
        Dark,     // lamps and cables within `power` metres of `at` go
    };
    What what = What::Remove;
    std::string mesh;            // as in Output::pieces
    Instance at{};
    std::vector<Bite> bites;
    Vec3 dir;
    float power = 0.0f;
    float tilt = 0.0f;
    float wait = 0.0f;
    int group = 0;
    std::string made;
    bool quiet = false;          // it was so already: no show
};

// One line of the list that is saved. Places, not numbers of pieces, so a save outlives a change of the city's looks.
struct BreakMark {
    std::uint8_t what = 0;       // 0 a piece, 1 a wall, 2 the frame behind it (under 0: gone), 3 a hole, 4 a heap
    std::string kind;            // of a piece
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yaw = 0.0f;            // the way the wall looks
    float taken = 0.0f;
    float size = 0.0f;           // of a hole, or how high a heap is
    std::int64_t day = 0;        // seconds of the calendar
};

// Ground that changed: Sim opens and blocks cells after it, and hurts who stands there.
struct BreakGround {
    enum class What : std::uint8_t { Gone, Opened, Falls, Landed };
    What what = What::Gone;
    // Gone: a piece with solid shapes went (`mesh`, `at`). Opened: a room behind a wall on the ground. Falls, Landed: a heap comes
    // down on this oblong, its top `high`; over nothing but its own house `inside`.
    std::string mesh;
    Instance at{};
    Vec3 middle;
    double yaw = 0.0;
    double hx = 0.0;
    double hy = 0.0;
    double high = 0.0;
    bool inside = false;
    int house = -1;
};

class COLONY_API Breaking {
public:
    // Takes the finished district. `book` and `rules.sense.boxes` hold the pieces' measured boxes.
    void set(const Output& city, const PieceBook& book, const Rules& rules, const BreakRules& how);
    bool ready() const { return !pieces_.empty(); }
    const BreakRules& rules() const { return how_; }
    const PieceBook& book() const { return book_; }
    // Something of it that takes damage stands over this spot, from the ground to as high as a man reaches.
    bool over(double x, double y) const;

    // The first thing of the city on the way from a to b; `t` its share of the way.
    bool ray(const Vec3& a, const Vec3& b, double& t) const;
    // A shot or a blow; `amount` in hit points of a building. What it took.
    float hit(const Vec3& at, const Vec3& dir, float amount);
    // A blast: so much on walls, and so much on everything else, in its middle; `edge` of it at `radius`.
    void blast(const Vec3& at, double radius, float onWalls, float onThings, float edge);
    // Wind or water pressing on everything within `radius`: what bears less than `pascals` gives way, the weakest first, at most `most`.
    int press(Vec2 at, double radius, double pascals, Vec2 dir, double low, double high, int most);
    // Falling things land. `now` in seconds of the running game.
    void step(double now);
    void setDay(std::int64_t day) { day_ = day; }

    const std::vector<BreakOp>& ops() const { return ops_; }
    std::vector<BreakGround> takeGround();
    bool falling() const { return !falls_.empty(); }

    std::vector<BreakMark> marks() const;
    // Sets a fresh district to these marks, without a show. Marks that fit nothing any more are left out.
    void restore(const std::vector<BreakMark>& marks);
    // The marks still there after nobody was looking until `day`.
    static std::vector<BreakMark> mended(const std::vector<BreakMark>& marks, const BreakRules& how, std::int64_t day);
    void reset();                // as it was built
    std::uint64_t changes() const { return changes_; }

    // The district as it looks now, for a picture.
    void apply(Output& city, std::map<std::string, std::vector<std::vector<Bite>>>* bites = nullptr) const;
    std::uint64_t epoch() const { return epoch_; }  // another one: draw the district afresh, then all of ops()

    // ---- for the tests and the checks ----
    struct House {
        double x = 0.0, y = 0.0, yaw = 0.0, c = 1.0, s = 0.0;  // the middle of its foot
        double w = 0.0, d = 0.0;
        double first = 3.6;                // height of its lowest storey
        double storey = 3.0;
        int nx = 1, ny = 1, ns = 1;
        bool wide = false;                 // raised by a rule: cells of six metres, storeys of four
        bool kept = false;                 // never comes down by its own weight (BreakRules::keep)
        int whole = -1;                    // the piece it is, when it is one model
        std::string finish;
        double top() const { return first + storey * (ns - 1); }
        double bay = 0.0;                  // its bays are this wide, in the middle of each wall; 0: they share the wall evenly
        // Where bay n of `many` begins along a wall `all` metres long, from its middle; the outermost reach the corners.
        double edge(int n, int many, double all) const {
            return n <= 0 ? -all * 0.5 : n >= many ? all * 0.5 : bay > 0.0 ? bay * (n - many * 0.5) : all * (static_cast<double>(n) / many - 0.5);
        }
        int cellAlong(double at, int many, double all) const {
            int n = 0;
            while (n + 1 < many && at >= edge(n + 1, many, all)) {
                ++n;
            }
            return n;
        }
        double floor(int k) const { return k <= 0 ? 0.0 : first + storey * (k - 1); }
    };
    const std::vector<House>& houses() const { return houses_; }
    int houseAt(double x, double y) const;
    double standing(int house) const;      // how much of it is left, 0 to 1
    std::size_t pieces() const { return pieces_.size(); }

private:
    struct Piece {
        int mesh = 0;
        int kind = -1;
        int house = -1;
        Instance at{};
        bool gone = false;
        bool fallen = false;               // lies where it fell
    };
    struct Mesh {
        std::string name;
        int kind = -1;
        double box[6] = {};
        float glass = 0.0f;                // its panes go first, at this much
        bool solid = false;
    };
    struct Face {
        float taken = 0.0f;
        bool gone = false;                 // a hole as wide as the bay; ragged pieces of it still hold on in its corners
        bool bare = false;                 // those are out too
        bool litter = false;               // bits lie at its foot
        bool heaped = false;               // and what the whole bay was made of
        std::int64_t day = 0;
        std::vector<std::pair<Vec3, double>> holes{};  // in the house's frame
    };
    struct Ruin {                          // of a house that was hit
        std::vector<std::uint8_t> state;   // by cell: bit 0 stands, bit 1 was built, bits 2 to 5 the room behind that wall is open
        std::vector<float> frame;
        std::vector<std::int64_t> day;
        std::map<int, Face> faces;         // cell * 4 + side
        std::vector<int> own;              // its pieces
        std::vector<int> cores;            // the solids it was built with
        int left = 0;
        int built = 0;
        int shown = 0;                     // rooms laid open where a part of it broke off
    };
    struct Heap {
        int house = -1;
        int i = 0, j = 0;
        double rest = 0.0;
        double high = 0.0;
    };
    struct Falling {
        double due = 0.0;
        std::vector<Heap> heaps;
        Vec3 dir;
        int house = -1;
    };
    struct Spot {                          // a wall of one cell
        int cell = -1;
        int side = 0;
    };

    float glassOf(const Piece& p) const { return meshes_[static_cast<std::size_t>(p.mesh)].glass; }
    void index(int piece);
    int seat(const Piece& p) const;                        // which house it belongs to
    void localBox(const Piece& p, double lo[3], double hi[3]) const;
    Vec3 toPiece(const Piece& p, const Vec3& at) const;
    std::vector<int> near(double x, double y, double radius, bool gone = false) const;  // `gone`: what is no more too
    std::vector<int> housesNear(double x, double y, double radius) const;
    bool rayPiece(const Piece& p, const Vec3& a, const Vec3& b, double slack, double& t) const;
    bool inHole(const Piece& p, const Vec3& at) const;
    bool cross(const Vec3& a, const Vec3& b, double& t, int& piece) const;
    int cellIndex(const House& h, int i, int j, int k) const { return (k * h.ny + j) * h.nx + i; }
    void cellOf(const House& h, int cell, int& i, int& j, int& k) const;
    Vec3 toHouse(const House& h, const Vec3& p) const;
    Vec3 fromHouse(const House& h, const Vec3& p) const;
    void cellBox(const House& h, int i, int j, int k, double lo[3], double hi[3]) const;
    Ruin& ruin(int house);
    bool stands(int house, int i, int j, int k) const;
    double plane(int house, int cell, int side) const;     // how far out the wall is, from the middle of the house
    Spot spotOf(int house, const Vec3& at, const Vec3& dir);
    Vec3 faceAt(int house, const Spot& s) const;           // the middle of that wall, in the house's frame
    std::vector<int> wallsOf(int house, const Spot& s, bool all) const;

    float hurt(int piece, const Vec3& at, const Vec3& dir, float amount);
    float hurtPiece(int piece, const Vec3& at, const Vec3& dir, float amount);
    void breakPiece(int piece, const Vec3& dir);
    float hurtWall(int house, const Spot& s, const Vec3& at, const Vec3& dir, float amount);
    void hurtFrame(int house, int cell, float amount, const Vec3& dir);
    void openRoom(int house, const Spot& s, bool wall);
    void biteWall(int house, const Spot& s, const Vec3& local, double radius);
    void wallGone(int house, const Spot& s, const Vec3& dir, bool bare);
    void crackRound(int house, const Spot& s);
    void loseCells(int house, const std::vector<int>& cells, const Vec3& dir, int group);
    void settle(int house, const Vec3& dir);
    void heap(const Heap& h);
    void land(const Falling& f);
    void bitePiece(int piece, const Bite& bite);
    void cut(int house, int piece, const double lo[3], const double hi[3], const std::string& axes, int group);
    void clear(int house, const double lo[3], const double hi[3], int group);
    int add(const std::string& mesh, const Instance& at, int house, const std::vector<Bite>& bites = {});
    int put(int house, const std::string& mesh, const Vec3& local, double yaw, double sx, double sy, double sz);
    void remove(int piece, int group);
    void redraw(int piece);
    void burst(const Vec3& at, const Vec3& dir, double power, const std::string& made);
    bool hidden(const Vec3& from, const Vec3& to) const;
    void topple(int piece, const Vec3& dir, float tilt);
    std::string look(int house) const;                     // "@finish" of its walls

    BreakRules how_;
    PieceBook book_;
    PieceBook boxes_;
    std::vector<Mesh> meshes_;
    std::map<std::string, int> meshOf_;
    std::vector<Piece> pieces_;
    std::size_t original_ = 0;                             // pieces the district came with
    std::vector<House> houses_;
    std::unordered_map<std::int64_t, std::vector<int>> cells_;   // pieces by ground square
    std::unordered_map<std::int64_t, std::vector<int>> plots_;   // houses
    std::unordered_map<int, std::pair<float, std::int64_t>> hurt_;   // pieces that were hit
    std::unordered_map<int, std::vector<Bite>> bites_;
    std::map<int, Instance> built_;                        // how fallen ones stood
    std::map<int, Ruin> ruins_;
    std::vector<BreakOp> ops_;
    std::vector<BreakGround> ground_;
    std::vector<Falling> falls_;
    std::vector<std::pair<Heap, std::int64_t>> heaps_;
    std::vector<Room> rooms_;                              // real ones: nothing is built into them
    double now_ = 0.0;
    std::int64_t day_ = 0;
    int groups_ = 0;
    bool quiet_ = false;
    std::uint64_t changes_ = 0;
    std::uint64_t epoch_ = 0;
};

}  // namespace colony::district
