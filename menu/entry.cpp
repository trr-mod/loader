// core-menu.dll: the in-game menu, a file of the mods folder like the others. Without it the mods run just the same.
#include "window.h"

#include <delayimp.h>

// The menu calls the functions of trml.dll, and each game has a trml.dll of its own in the same process: Windows would give
// it the first one that was loaded. So they are looked up at the first call, in the one that starts the menu.
static HMODULE g_core = nullptr;
static FARPROC WINAPI own_core(unsigned what, PDelayLoadInfo) {
    return what == dliNotePreLoadLibrary ? reinterpret_cast<FARPROC>(g_core) : nullptr;
}
extern "C" PfnDliHook __pfnDliNotifyHook2 = own_core;

extern "C" __declspec(dllexport) int trml_menu_start(const wchar_t* version, HMODULE core) {
    if (wcscmp(version, TRML_VERSION) != 0) return 0;
    g_core = core;
    trml::window::start();
    return 1;
}
