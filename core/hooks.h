// Redirects code of the game's DLL in memory (nothing on disk). Every patch first checks the bytes it expects.
#pragma once
#include <cstddef>
#include <cstdint>

namespace trml {

// The `call expected` (E8 rel32) at site goes to hook instead.
bool patch_call(uint8_t* site, const void* expected, const void* hook);

// hook runs instead of the function at fn; *original behaves like the function did. The first `stolen` bytes (5..16, whole
// instructions that do not depend on where they are) must equal expect. Only the very first one may read through rip, if it is
// a mov or a lea of a 64-bit register (7 bytes: 48 or 4C, 8B or 8D...): its copy is made to read the same place.
// kept, 0 or more (TRML_RESULT_NONE...: what the function gives back): hook is called and not jumped to, with the four arguments in
// registers and eight more from the stack, and when it returns every register a function is free to change is again as the
// caller left it, but for the result. The game is built knowing what each of its functions leaves alone, so a caller may
// keep something in such a register across the call.
bool patch_entry(uint8_t* fn, const uint8_t* expect, size_t stolen, const void* hook, void** original, int kept = -1);

}  // namespace trml
