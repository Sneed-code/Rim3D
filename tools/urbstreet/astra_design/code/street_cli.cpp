#include "UrbStreet.h"
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string_view>
#include <system_error>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fputs("usage: street_cli <seed> <out.json>\n", stderr);
        return 2;
    }
    std::uint64_t seed = 0;
    std::string_view arg = argv[1];
    const char* end = arg.data() + arg.size();
    auto result = std::from_chars(arg.data(), end, seed);
    if (result.ec != std::errc{} || result.ptr != end) {
        std::fputs("Expected unsigned decimal 64-bit seed\n", stderr);
        return 2;
    }
    std::ofstream file(argv[2], std::ios::binary);
    if (file) file << colony::urbstreet::toJson(seed) << '\n';
    file.close();
    if (!file) {
        std::fputs("Cannot write street JSON\n", stderr);
        return 1;
    }
    return 0;
}
