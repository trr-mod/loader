// Redirects code of the game's DLL in memory (nothing on disk). Every patch first checks the bytes it expects.
#pragma once
#include <cstddef>
#include <cstdint>

namespace trml {

// The `call expected` (E8 rel32) at site goes to hook instead.
bool patch_call(uint8_t* site, const void* expected, const void* hook);

// hook runs instead of the function at fn; *original behaves like the function did. The first `stolen` bytes (5..16, whole
// instructions that do not depend on where they are) must equal expect.
bool patch_entry(uint8_t* fn, const uint8_t* expect, size_t stolen, const void* hook, void** original);

}  // namespace trml
