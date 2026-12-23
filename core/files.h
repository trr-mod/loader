// The files of the mods folder as rows of the loader's own page: switching them and moving them. Written to loader.ini at
// once, in effect at the next start of the game.
#pragma once
#include "model.h"

namespace trml {

void files_add_rows();                 // once every file is in mods()
bool switch_file(int row, bool on);    // a row of mods()[0]; false: not a file, an unfit one, or loader.ini could not be written
bool move_file(int row, int dir);      // -1 up, +1 down
bool files_changed();                  // the next start will load something else than this one, or in another order

}  // namespace trml
