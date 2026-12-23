// Starts the mods tomb1.dll has loaded; the loader's own page.
#pragma once
#include "../common/boot.h"

namespace trml {
// Game thread, once, after game::install(). False: no menu among them.
bool start_mods(const TrmlBoot& boot);
}
