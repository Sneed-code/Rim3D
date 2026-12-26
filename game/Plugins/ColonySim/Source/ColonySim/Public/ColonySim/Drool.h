#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Random.h"

#include <functional>
#include <vector>

namespace colony::drool {

// Drool that is wet, not modelled (docs/design/drool.md). Only looks: nobody in the game can tell it is there.
// A mouth has places it hangs from (tips of teeth, the chin under the lip). At each a bead fills; full, it lets itself down on a
// thread that thins as it lengthens, swings with the head, streams in the wind of a run, snaps and falls, and wets the ground.
// Where two teeth nearly meet a thread sticks to both and is drawn out as the jaw opens, until it breaks. The wetter the mouth
// (it hunts, it bites), the faster all of it goes. Metres, seconds, z up.
struct V {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct Place {
    float wet = 1.0f;    // against the other places; 0: only the other end of a thread
    float free = 9.0f;   // so far down hangs nothing in its way (a tooth over the tongue: a hand's breadth)
    int with = -1;       // the place a thread sticks to when the jaw is nearly shut
};

struct Rules {
    float flowMl = 0.170f;     // runs to a place in a second, in a mouth as wet as it gets
    float dropMl = 0.70f;      // so much hangs before it lets itself down (from half to twice that)
    float longest = 0.34f;     // a thread breaks before that, metres (from a third of it)
    float thinnest = 0.00050f; // or when it is no thicker than that, half its width
    float touches = 0.150f;    // two teeth this near have a thread between them
    float airDamp = 1.6f;      // speed lost in a second against the air
    float spray = 1.1f;        // a jaw torn open faster than this throws drops, metres a second
};

// Where a drop came down.
struct Landing {
    V at;
    float radius = 0.004f;  // of the drop, metres
};

struct Mesh {
    std::vector<V> points, normals;
    std::vector<int> triangles;
};

class COLONY_API Mouth {
public:
    using Ground = std::function<float(const V& at)>;  // how high the ground is under there
    static constexpr int kNodes = 12;

    // `size`: how big the creature is against the size its places and the rules are for.
    void begin(const std::vector<Place>& places, float size, uint64_t seed);
    bool begun() const { return !places_.empty(); }

    // One frame. `at` and `out`: each place now and which way is out of the body there (nothing hangs behind that). `wet` 0 to 1:
    // 0 a dead one, from which only falls what hangs already.
    void step(const Rules& rules, float seconds, const std::vector<V>& at, const std::vector<V>& out, float wet, const V& wind, const Ground& ground);

    // It is dead or gone from sight: all of it lets go and falls. Goes on with step() until count() says nothing falls.
    void letGo();

    // Everything there is of it, as tubes and drops with `sides` sides; adds to what the mesh has.
    void draw(Mesh& mesh, int sides) const;

    // What came down since it was last asked.
    std::vector<Landing> landed();

    struct Count {
        int hanging = 0, between = 0, falling = 0;
        int broke = 0, fell = 0, thrown = 0;  // since the beginning
        float longest = 0.0f;                 // of what hangs now, metres
    };
    Count count() const;

private:
    struct Bead {
        Place rule;
        float ml = 0.0f, full = 0.0f;
        float dryFor = 0.0f;  // no new thread to its partner before that
        V at, was, out;
    };
    struct Thread {
        int top = -1, low = -1;  // places it holds on to; neither: it falls
        float ml = 0.0f;
        float length = 0.0f;     // of its own accord, metres
        float breaks = 0.0f;     // at that length
        float grown = 1.0f;      // a new one between two teeth thickens from nothing
        float age = 0.0f;
        float seed = 0.0f;
        float stops = -1.0e9f;   // falling: the mouth's own floor is there, it wets nothing else
        bool back = false;       // it broke: what is left springs back
        bool gone = false;
        V at[kNodes], was[kNodes];
    };

    void small(const Rules& rules, float dt, float wet, const V& wind);
    void hold(Thread& t) const;
    void snap(size_t which, float share);
    float width(const Thread& t) const;
    float drop(const Thread& t) const;

    std::vector<Bead> places_;
    std::vector<Thread> threads_;
    std::vector<Landing> landings_;
    Rng rng_{1};
    float size_ = 1.0f;
    float left_ = 0.0f;
    bool placed_ = false;
    int broke_ = 0, fell_ = 0, thrown_ = 0;
};

}  // namespace colony::drool
