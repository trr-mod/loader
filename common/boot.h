// What the launcher (tomb1.dll...) hands to trml.dll. The two are built together: another version is refused.
#pragma once
#include <windows.h>

#include <cstdint>

struct TrmlBootFile {
    const wchar_t* file;       // its name in the mods folder
    HMODULE dll;               // null: not loaded
    int on;                    // switched on in loader.ini
    int missing;               // in loader.ini, but there is no such file
    DWORD error;               // on, but Windows did not load it
};
struct TrmlBoot {
    uint32_t size;
    const wchar_t* version;    // TRML_VERSION
    int number;                // which game: 1, 2, 3; 0 = not known
    const wchar_t* dir;        // the game's folder
    HMODULE game;              // the game's own DLL, tomb1_orig.dll...
    const void* shared;        // what the exe gives to `run` (games.h: IFACE_...)
    const TrmlBootFile* files; // in the order of loader.ini
    int count;
    void (*log)(const char* line);
};
using TrmlCoreStartFn = int (*)(const TrmlBoot*);          // trml.dll: trml_core_start; 0 = refused
using TrmlCoreRunningFn = void (*)(int on);                // trml.dll: trml_core_running; the game runs, or another one does
using TrmlMenuStartFn = int (*)(const wchar_t* version, HMODULE core);   // menu.dll: trml_menu_start; 0 = refused
