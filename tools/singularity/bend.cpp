// The game's own rule for what leans to a singularity (GravityWell.h), for film.py:
//   g++ -std=c++20 -O2 -shared -fPIC -I game/Plugins/ColonySim/Source/ColonySim/Public -I game/Plugins/ColonySim/ThirdParty/entt tools/singularity/bend.cpp -o bend.so
#include "ColonySim/GravityWell.h"

// well: x y z reach peak; piece: soft limber x y low high foot; out: how far its middle moves, how it tilts.
extern "C" void lean(const float* well, float strong, float seconds, const float* piece, float* out) {
    colony::GravityWell w;
    w.x = well[0]; w.y = well[1]; w.z = well[2]; w.reach = well[3]; w.peak = well[4];
    const colony::gravity::Lean l = colony::gravity::leanOf(w, strong, piece[0], piece[1], piece[2], piece[3], piece[4], piece[5], piece[6], seconds);
    out[0] = l.by.x; out[1] = l.by.y; out[2] = l.by.z; out[3] = l.tiltX; out[4] = l.tiltY;
}
extern "C" float recoil(float seconds) { return colony::gravity::recoil(seconds); }
