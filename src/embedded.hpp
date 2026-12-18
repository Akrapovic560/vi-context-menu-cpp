// Data files carried inside the DLL (see cmake_embed.cmake).
#pragma once
#include <string_view>

namespace embedded {
struct File {
    const char* data;
    size_t size;
    std::string_view text() const { return {data, size}; }
};
extern const File vehicles;
extern const File peds;
extern const File sale_values;
extern const File weapons;
extern const File wardrobe;
extern const File inter_regular;
extern const File inter_semibold;
}  // namespace embedded
