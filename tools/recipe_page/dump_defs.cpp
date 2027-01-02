// Prints every def exactly as the game loads it (parents merged, tuning and the plastic rule applied), one JSON object a line.
// Built and run by make.py.
#include "ColonySim/Defs.h"

#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    colony::DefDatabase defs;
    std::vector<std::string> errors;
    if (argc < 2 || !colony::DefDatabase::loadDirectory(argv[1], defs, errors)) {
        for (const std::string& error : errors) {
            std::fprintf(stderr, "%s\n", error.c_str());
        }
        return 1;
    }
    for (uint32_t i = 0; i < defs.size(); ++i) {
        const colony::Def& def = defs.get(colony::DefId{i});
        std::printf("{\"kind\":\"%s\",\"def\":%s}\n", def.kind().c_str(), def.json("").c_str());
    }
    for (const char* name : {"work.constructionSpeed", "work.craftingSpeed", "pace.life"}) {
        std::printf("{\"kind\":\"tuning\",\"def\":{\"defName\":\"%s\",\"value\":%.9g}}\n", name, defs.tuning(name));
    }
    return 0;
}
