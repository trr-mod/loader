// Which registers the callers of a function keep across the call.
//
// The game is compiled as a whole: where the compiler knows that a function leaves a register alone, a caller may keep a
// value in it across the call, also in one that any function is free to change (rax, rcx, rdx, r8-r11, xmm0-xmm5). A hook
// written in C++ does change them, so such a function needs TrmlHost.hook_kept (what trml::Mod::hook uses); and whoever puts
// assembly of their own there has to know which ones.
//
// A register counts as kept when the caller reads it after the call before writing it, and neither the function nor anything
// it calls writes it. It is a reading of the listing, not of the compiler's mind: it follows the instructions in order up to
// the next jump, call or return, and takes a call through a pointer as changing everything.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "image.h"

namespace xmap {

struct CallSite {
    uint32_t function, at;              // what is called, and where from
    std::vector<std::string> kept;      // "r10", "xmm0"... in the order of the alphabet; empty: none
};

// The direct calls to these functions; with none given, every direct call of the image.
std::vector<CallSite> kept_registers(const Image& image, const std::vector<uint32_t>& functions);

}  // namespace xmap
