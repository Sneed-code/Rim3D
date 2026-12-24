// The gas files of tools/spellfx/gas.cpp made ready for a preview, as the art step does it for the game (SpellGas.h):
//   gas_look in.gas out.rgba frame [frame ...]      each frame: its box (4 floats), then its cells, 4 bytes each
#include "../../game/Source/Rim3DEditor/SpellGas.h"

#include <cstdio>
#include <cstdlib>
#include <zlib.h>

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    FILE* f = fopen(argv[1], "rb");
    if (!f) return 1;
    spellgas::Head h;
    if (fread(&h, sizeof h, 1, f) != 1) return 1;
    std::vector<spellgas::Box> boxes(static_cast<size_t>(h.Frames));
    if (fread(boxes.data(), sizeof(spellgas::Box), boxes.size(), f) != boxes.size()) return 1;
    std::vector<uint8_t> packed;
    for (int c; (c = fgetc(f)) != EOF;) packed.push_back(static_cast<uint8_t>(c));
    fclose(f);
    const size_t cells = static_cast<size_t>(h.X) * static_cast<size_t>(h.Y) * static_cast<size_t>(h.Z), all = cells * static_cast<size_t>(h.Frames);
    std::vector<uint8_t> raw(all * 2);
    uLongf n = static_cast<uLongf>(raw.size());
    if (uncompress(raw.data(), &n, packed.data(), static_cast<uLong>(packed.size())) != Z_OK || n != raw.size()) return 1;
    FILE* o = fopen(argv[2], "wb");
    if (!o) return 1;
    for (int a = 3; a < argc; ++a) {
        const size_t k = static_cast<size_t>(std::clamp(atoi(argv[a]), 0, h.Frames - 1));
        std::vector<uint8_t> out;
        spellgas::Light(h, boxes[k], &raw[k * cells], &raw[all + k * cells], out);
        fwrite(&boxes[k], sizeof(spellgas::Box), 1, o);
        fwrite(out.data(), 1, out.size(), o);
    }
    fclose(o);
    return 0;
}
