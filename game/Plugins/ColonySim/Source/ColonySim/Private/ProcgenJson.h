#pragma once

// How the map generators (forests, ruins, caves, interiors) read their rule files: from the def database's text in the
// game, from a file on disk in their command line tools. A def file is an array of defs, so the one wanted is picked by
// its defName.

// The sim builds without exceptions, so the JSON library must not throw.
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>
#include <string>

namespace colony {
namespace procgen {

inline bool readFile(const std::string& path, std::string& text) {
    std::ifstream in(path, std::ios::in | std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::ostringstream all;
    all << in.rdbuf();
    text = all.str();
    return true;
}

// The object in `text`: the text itself, or the def of that name in an array of defs. Discarded when there is none.
inline nlohmann::json parseDef(const std::string& text, const char* defName) {
    nlohmann::json root = nlohmann::json::parse(text, nullptr, false);
    if (root.is_array()) {
        for (nlohmann::json& def : root) {
            if (def.is_object() && def.contains("defName") && def["defName"].is_string() && def["defName"].get<std::string>() == defName) {
                nlohmann::json found = std::move(def);
                return found;
            }
        }
    }
    return root.is_object() ? root : nlohmann::json(nlohmann::json::value_t::discarded);
}

}  // namespace procgen
}  // namespace colony
