// The language now, and what each text is in it. Every text in the code is English; the other languages are in lang\*.txt, one
// file each, which are in the DLL as resources (type LANG, named by their code). A mod's DLL has its own. What is shown is
// looked up when it is shown, so a change of the game's language counts at once.
#pragma once
#include "model.h"

namespace trml {

struct Language {
    const char* code;              // "en"; the file is lang\<code>.txt
    const wchar_t* name;           // in the language itself
    int windows;                   // LANG_ENGLISH...
};
const Language& language(int i);   // 0..LANGS-1, in the order of the game's own list

int lang();                        // now. Any thread
void lang_refresh(int game_language);   // from every tick: the player's choice on the loader's page, else the game's
int windows_language();
std::vector<int> lang_choices();   // the languages in the order of the page's options after "as in the game"

void load_words(TrmlMod& m, HMODULE dll);       // at the start; dll may have been opened as a data file

// English as it is said in the language now: the mod's words, then the loader's, else as it is. The mods' words never change
// after the start, so what is returned stays (but for `en` itself).
const std::wstring& say(const TrmlMod& m, const std::wstring& en);
const char* say_utf8(const TrmlMod& m, const char* en);

}  // namespace trml
