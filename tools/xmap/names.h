// What the addresses of a build are called, when its PDB is there (GOG's game comes with them): read from the text that
// "llvm-pdbutil dump -publics -globals -symbols" writes, which tools\xmap.ps1 makes. Only to check an answer by eye: the
// matching does not use the names.
#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

#include "image.h"

namespace xmap {

class Names {
public:
    Names() = default;
    Names(const Image& image, const std::filesystem::path& dump);   // throws std::runtime_error if it cannot be read
    // "DrawLaraHD", or "DrawLaraHD+0x1C" inside it; "?" with no name below it in its section, "" with no names at all.
    std::string of(uint32_t at) const;

private:
    const Image* image_ = nullptr;
    std::map<uint32_t, std::string> names_;
};

}  // namespace xmap
