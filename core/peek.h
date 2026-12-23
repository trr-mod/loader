// What a DLL of the mods folder is, read from its file: nothing in it is run. So the menu can say what a mod that is off is, and
// whether it could run here at all.
#pragma once
#include <windows.h>

#include "../sdk/trml.h"

namespace trml {

struct Peek {
    bool x64 = false;              // a 64-bit DLL: another one cannot be loaded
    bool info = false, init = false;   // it has trml_mod_info, trml_mod_init
    const TrmlModInfo* about = nullptr;   // what trml_mod_info would return; null: not to be seen from outside
    TrmlModInfo read = {};         // (about points here; its texts are in the file: as long as that is open)
};

void peek(HMODULE file, Peek& out);    // opened with LOAD_LIBRARY_AS_DATAFILE; may be null

}  // namespace trml
