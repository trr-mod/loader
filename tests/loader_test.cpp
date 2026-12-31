// The finished files in a folder like the game's: tomb1.dll is loaded and called as tomb123.exe does, beside a copy of the
// game's own DLL (whose two exports are replaced in memory, so that the game does not start).
// loader_test <the game: 1, 2, 3> <mode>, in an empty folder.
//   normal: menu and rows\ (a mod with every kind of row), generic DLLs in their order, new files.   nomenu: rows\ and test_mod.cpp without the menu.
//   nothing: all off.   alone: only tomb1.dll was copied.   altered: an unknown build of the game.   badmods: mods that
//   misbehave.   three: the three games in one process, as they are in tomb123.exe, and the player goes from one to another.
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#include "../common/games.h"
#include "../common/modlist.h"
#include "../common/util.h"
#include "check.h"
#include "which.h"

using trml::ListEntry;
using trml::wide;

using Fn = int64_t (*)(int64_t, int64_t, int64_t, int64_t);
static bool g_args = false;
static uint8_t g_shared[0x1000];         // what the exe gives to `run`: the game's language is in it
static void set_language(int l) { *reinterpret_cast<volatile int32_t*>(g_shared + trml::IFACE_LANGUAGE) = l; }
static int64_t instead(int64_t a, int64_t b, int64_t c, int64_t d) {
    g_args = a == reinterpret_cast<int64_t>(g_shared) && b == 15 && c == -3 && d == 0x99;
    return 0x1234567890;
}

static void replace(void* fn, void* with) {
    uint8_t jump[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
    memcpy(jump + 2, &with, 8);
    DWORD old;
    VirtualProtect(fn, sizeof jump, PAGE_EXECUTE_READWRITE, &old);
    memcpy(fn, jump, sizeof jump);
}
static std::string read(const char* f) {
    std::stringstream s;
    s << std::ifstream(f, std::ios::binary).rdbuf();
    return s.str();
}
static bool logged(const char* text, int ms = 0, const char* file = "loader.log") {
    for (;; ms -= 20) {
        if (read(file).find(text) != std::string::npos) return true;
        if (ms <= 0) return false;
        Sleep(20);
    }
}
static bool is_loaded(const wchar_t* dll) { return GetModuleHandleW(dll) != nullptr; }
static void copy(const std::wstring& from, const std::wstring& to) { CHECK(CopyFileW(from.c_str(), to.c_str(), TRUE)); }
static std::wstring full(const std::wstring& path) {
    wchar_t b[MAX_PATH];
    GetFullPathNameW(path.c_str(), MAX_PATH, b, nullptr);
    return b;
}
template <class F = Fn> static F entry(HMODULE dll, const char* name) {
    return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
}
[[noreturn]] static void end() {
    const int result = finish();
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(result));   // (the game's DLL is not asked to clean up)
    __builtin_unreachable();
}

// Which game's own `run` was called, and whose menu and mods were on meanwhile (nobody's but its own).
static std::string g_ran;
static bool core_running(int n) {
    HMODULE core = GetModuleHandleW(full(std::to_wstring(n) + L"\\trml.dll").c_str());
    return core && entry<bool (*)()>(core, "_ZN4trml4game7runningEv")();
}
// The exe's input poll: the games share it, so the hook of one ends up behind the other's as the player comes and goes.
using Poll = uint32_t (*)(void*, int);
static int g_polls = 0;
static void* g_slot = nullptr;           // what the table held when the last game was left
static uint32_t exe_poll(void*, int) { return ++g_polls, 0x21; }
template <int N> static int64_t game_run(int64_t) {
    g_ran += static_cast<char>('0' + N);
    for (int n = 1; n <= 3; ++n)
        if (core_running(n)) g_ran += n == N ? '+' : '!';
    void* volatile& slot = *reinterpret_cast<void* volatile*>(g_shared + trml::IFACE_POLL);
    for (int ms = 0; slot == g_slot && ms < 5000; ms += 10) Sleep(10);
    CHECK(slot != g_slot);
    uint8_t block[0x40] = {};
    g_polls = 0;
    CHECK(reinterpret_cast<Poll>(slot)(block, 0) == 0x21 && g_polls == 1);
    g_slot = slot;
    return N;
}
static int64_t saves(int64_t) { return 5; }

[[noreturn]] static void three(const std::wstring& dist, const std::wstring& tests) {
    HMODULE dll[4] = {};
    for (int n = 1; n <= 3; ++n) {
        const std::wstring d = std::to_wstring(n) + L"\\", tomb = d + L"tomb" + std::to_wstring(n);
        CreateDirectoryW(d.c_str(), nullptr);
        CreateDirectoryW((d + L"mods").c_str(), nullptr);
        for (const std::wstring& f : {tomb + L".dll", d + L"trml.dll", d + L"loader.ini"}) copy(dist + f, f);
        copy(L"..\\original" + std::to_wstring(n) + L".dll", tomb + L"_orig.dll");
        const std::wstring own = L"alfa" + std::to_wstring(n) + L".dll";
        copy(tests + L"generic.dll", d + L"mods\\" + own);
        copy(dist + d + L"mods\\core-menu.dll", d + L"mods\\core-menu.dll");
        copy(tests + L"rows.dll", d + L"mods\\rows.dll");
        CHECK(trml::list_write(full(d + L"loader.ini"), {{own, true}, {L"rows.dll", true}}));
    }
    // As the exe does: all of them first, then the saves of each, then one after the other.
    int64_t (*const own_run[])(int64_t) = {nullptr, game_run<1>, game_run<2>, game_run<3>};
    *reinterpret_cast<void**>(g_shared + trml::IFACE_POLL) = g_slot = reinterpret_cast<void*>(&exe_poll);
    for (int n = 1; n <= 3; ++n) {
        const std::wstring tomb = std::to_wstring(n) + L"\\tomb" + std::to_wstring(n);
        dll[n] = LoadLibraryW(full(tomb + L".dll").c_str());
        HMODULE orig = GetModuleHandleW(full(tomb + L"_orig.dll").c_str());
        CHECK(dll[n] && orig);
        if (!dll[n] || !orig) end();
        replace(reinterpret_cast<void*>(GetProcAddress(orig, "run")), reinterpret_cast<void*>(own_run[n]));
        replace(reinterpret_cast<void*>(GetProcAddress(orig, "patchSaveIfNeeded")), reinterpret_cast<void*>(&saves));
        const trml::Game* const game = game_of(n, full(tomb + L"_orig.dll"));
        CHECK(game != nullptr);
        if (!game) end();
        *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(orig) + game->iface) = g_shared;
    }
    for (int n = 1; n <= 3; ++n) CHECK(entry(dll[n], "patchSaveIfNeeded")(0, 0, 0, 0) == 5);
    CHECK(!is_loaded(L"trml.dll"));
    for (int n : {2, 3, 1, 2, 3, 1}) {                     // (each menu finds the trml.dll of its own game)
        CHECK(entry(dll[n], "run")(reinterpret_cast<int64_t>(g_shared), 0, 0, 0) == n);
        CHECK(!core_running(1) && !core_running(2) && !core_running(3));
    }
    CHECK(g_ran == "2+3+1+2+3+1+");
    for (const char* log : {"1\\loader.log", "2\\loader.log", "3\\loader.log"})
        CHECK(logged("menu: ready, on F11", 5000, log) && logged("running, 16 rows", 0, log));
    wchar_t seen[256] = L"";
    GetEnvironmentVariableW(L"TRML_SEEN", seen, 256);
    CHECK(std::wstring(seen) == L"alfa2.dll alfa3.dll alfa1.dll ");
    for (const char* log : {"1\\loader.log", "2\\loader.log", "3\\loader.log"}) {
        const std::string l = read(log);                // each its own, started once
        CHECK(l.find("TRR Mod Loader") != std::string::npos && l.find("TRR Mod Loader") == l.rfind("TRR Mod Loader"));
        CHECK(l.find("cannot") == std::string::npos && l.find("core-menu.dll: new, added to loader.ini, on") != std::string::npos);
    }
    // A game whose own file is missing does not keep the others from starting.
    CreateDirectoryW(L"4", nullptr);
    copy(dist + L"3\\tomb3.dll", L"4\\tomb3.dll");
    HMODULE lone = LoadLibraryW(full(L"4\\tomb3.dll").c_str());
    CHECK(lone && entry(lone, "patchSaveIfNeeded")(0, 0, 0, 0) == 0);
    end();
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const trml::Game* const game = game_of(atoi(argv[1]), full(L"..\\original" + std::to_wstring(atoi(argv[1])) + L".dll"));   // (Steam's or GOG's)
    if (!game) return 2;
    const std::string mode = argv[2];
    const std::wstring n = std::to_wstring(game->number), tomb = L"tomb" + n + L".dll", tomb_orig = L"tomb" + n + L"_orig.dll";
    const std::wstring root = L"..\\..\\..\\dist\\", dist = root + n + L"\\", tests = L"..\\..\\tests\\";
    if (mode == "three") three(root, tests);
    CreateDirectoryW(L"mods", nullptr);
    for (const wchar_t* f : {tomb.c_str(), L"trml.dll", L"loader.ini", L"mods\\core-menu.dll"})
        if (mode != "alone" || f == tomb) copy(dist + f, f);
    if (mode != "alone") copy(tests + L"rows.dll", L"mods\\rows.dll");
    copy(L"..\\original" + n + L".dll", tomb_orig);
    const std::wstring ini = full(L"loader.ini");
    if (mode != "alone") CHECK(trml::list_read(ini).empty());   // as it is shipped: the menu is added by itself

    std::vector<ListEntry> want;                        // the list after the start
    if (mode == "normal") {
        for (const wchar_t* g : {L"mods\\zeta.dll", L"mods\\alfa.dll", L"mods\\nuova.dll", L"mods\\a=b.dll"}) copy(tests + L"generic.dll", g);
        CHECK(trml::list_write(ini, {{L"zeta.dll", true}, {L"ROWS.dll", true}, {L"alfa.dll", true}}));
        want = {{L"zeta.dll", true}, {L"ROWS.dll", true}, {L"alfa.dll", true}, {L"core-menu.dll", true}, {L"nuova.dll", false}};
    } else if (mode == "nomenu") {
        copy(tests + L"test.dll", L"mods\\test.dll");
        want = {{L"core-menu.dll", false}, {L"rows.dll", true}, {L"test.dll", true}};
        CHECK(trml::list_write(ini, want));
    } else if (mode == "alone") {
        want = {{L"core-menu.dll", true}, {L"rows.dll", false}};   // (the whole folder is empty: the list is kept)
        CHECK(trml::list_write(ini, want));
    } else if (mode == "nothing") {
        CHECK(trml::list_write(ini, {{L"core-menu.dll", false}}));
        want = {{L"core-menu.dll", false}, {L"rows.dll", false}};
    } else if (mode == "altered") {
        std::ofstream(("tomb" + std::to_string(game->number) + "_orig.dll").c_str(), std::ios::binary | std::ios::app) << 'x';
        copy(tests + L"generic.dll", L"mods\\alfa.dll");
        want = {{L"core-menu.dll", true}, {L"rows.dll", true}, {L"alfa.dll", true}};
        CHECK(trml::list_write(ini, want));
    } else {
        want = {{L"core-menu.dll", true}, {L"gone.dll", true}, {L"rows.dll", true}, {L"gone-off.dll", false}};
        for (const char* b : {"init", "tick", "key", "api", "dup", "game", "steam", "gog", "old"}) {
            const std::wstring n = L"bad_" + wide(b) + L".dll";
            copy(tests + n, L"mods\\" + n);
            want.push_back({n, true});
        }
        std::ofstream("mods/text.dll") << "not a program";
        want.push_back({L"text.dll", true});
        copy(L"mods\\bad_api.dll", L"mods\\newer.dll");   // the same, but off
        copy(L"mods\\bad_game.dll", L"mods\\other.dll");
        copy(L"mods\\text.dll", L"mods\\words.dll");
        for (const wchar_t* f : {L"newer.dll", L"other.dll", L"words.dll"}) want.push_back({f, false});
        CHECK(trml::list_write(ini, want));
        std::erase_if(want, [](const ListEntry& e) { return e.file.starts_with(L"gone"); });
    }

    HMODULE dll = LoadLibraryW(full(tomb).c_str());
    CHECK(dll != nullptr);
    if (!dll) return finish();
    CHECK(!logged("TRR Mod Loader") && !is_loaded(L"trml.dll"));   // nothing happens before `run`
    auto* orig = reinterpret_cast<uint8_t*>(GetModuleHandleW(tomb_orig.c_str()));
    CHECK(orig != nullptr);
    for (const char* e : {"run", "patchSaveIfNeeded"})
        replace(reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(orig), e)), reinterpret_cast<void*>(&instead));
    const auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(orig + reinterpret_cast<IMAGE_DOS_HEADER*>(orig)->e_lfanew);
    const auto* text = IMAGE_FIRST_SECTION(nt);
    const uint8_t* code = orig + text->VirtualAddress;
    const std::vector<uint8_t> before(code, code + text->Misc.VirtualSize);

    set_language(12);
    // Both go on to the original with every argument as it was, the first `run` (which starts the loader) included.
    for (const char* e : {"patchSaveIfNeeded", "run", "run"}) {
        g_args = false;
        const auto f = entry(dll, e);
        CHECK(f && f(reinterpret_cast<int64_t>(g_shared), 15, -3, 0x99) == 0x1234567890 && g_args);
    }
    const bool untouched = !memcmp(before.data(), code, before.size());
    CHECK(logged("TRR Mod Loader"));
    const auto list = trml::list_read(ini);
    CHECK(list == want);
    CHECK(mode == "alone" || (trml::ini_get(ini, "settings", "menu_key") == "F11" && read("loader.ini").find("; TRR Mod Loader") == 0));
    wchar_t seen[256] = L"";                            // the generic DLLs, in the order they were loaded
    GetEnvironmentVariableW(L"TRML_SEEN", seen, 256);
    const std::wstring order = seen;
    const char* const rows_runs = "running, 16 rows";
    const char* const menu_runs = "menu: ready, on F11";

    if (mode == "normal") {
        CHECK(!untouched && logged(rows_runs) && logged(menu_runs, 5000) && !logged("refused"));
        CHECK(logged("language: ru") && !logged("language: de"));
        set_language(1);                                // changed in the game's options: at once
        CHECK(logged("language: de", 5000));
        CHECK(order == L"zeta.dll alfa.dll " && !is_loaded(L"nuova.dll") && !logged("views: ready"));
        CHECK(logged("nuova.dll: new, added to loader.ini, off") && logged("a=b.dll: loader.ini cannot hold this name"));
    } else if (mode == "nomenu") {
        CHECK(!untouched && logged(rows_runs) && logged("no menu") && !is_loaded(L"core-menu.dll") && !logged(menu_runs, 300));
        CHECK(logged("mod 'test' 1 (test.dll): running, 2 rows") && logged("views: ready, 2", 5000));
        CHECK(read("mods/test.ini").find("screen_key=M") != std::string::npos);
        // Its hook: refused with the wrong bytes, then in place, and the game's own function still behind it.
        char at[16];
        snprintf(at, sizeof at, "%X", game->test_slide);
        CHECK(logged((std::string("mod 'test': hook at +0x") + at + " refused").c_str()));
        const auto slide = reinterpret_cast<int (*)(uint8_t*, uint8_t*)>(orig + game->test_slide);
        uint8_t flat[0x100] = {};
        CHECK(slide(nullptr, flat) == 4242 && slide(flat, flat) == 0);
        const std::string d = read("mods/rows.ini");    // every setting, to be edited by hand; not those of the session
        CHECK(d.find("volume=50") != std::string::npos && d.find("hello_key=K") != std::string::npos && d.find("cheat") == std::string::npos);
    } else if (mode == "nothing") {
        CHECK(untouched && logged("nothing is switched on") && !is_loaded(L"trml.dll") && !is_loaded(L"rows.dll") && !logged("there is no DLL"));
    } else if (mode == "alone") {
        CHECK(untouched && logged("there is no DLL in") && logged("trml.dll is not here either") && logged("nothing is switched on"));
    } else if (mode == "altered") {
        CHECK(untouched && logged("not a supported build") && !logged(rows_runs) && !logged(menu_runs, 300));
        CHECK(order == L"alfa.dll ");                   // (those that need nothing of the loader run all the same)
    } else {
        CHECK(!untouched && logged(rows_runs) && logged(menu_runs, 5000));
        CHECK(logged("mod 'bad_init': crashed at its start (code C0000005)"));
        CHECK(logged("row 'Not An Id' refused") && logged("row 'fine' refused") && logged("mod 'bad_key' 1 (bad_key.dll): running, 1 rows"));
        CHECK(logged("newer version of the loader") && logged("same id is already there (rows.dll)"));
        CHECK(logged("text.dll: Windows cannot load it"));
        CHECK(logged("] gone.dll: no longer in the mods folder") && logged("gone-off.dll: no longer in the mods folder"));
        CHECK(logged("mod 'bad_game.dll': it is for another game") && !is_loaded(L"other.dll") && !is_loaded(L"newer.dll"));
        CHECK(logged("newer.dll: it cannot be switched on: it needs a newer version of the loader"));
        CHECK(logged("other.dll: it cannot be switched on: it is for another game"));
        CHECK(logged("words.dll: it cannot be switched on: it is not a 64-bit DLL"));
        // A mod is for the game of the stores it names; one made before there was any but Steam's is for that.
        const bool steam = game->store == TRML_BUILD_STEAM;
        const char* const elsewhere = ": it is not made for the game of this store (Steam, GOG)";
        CHECK(logged(steam ? "mod 'bad_steam' 1 (bad_steam.dll): running, 1 rows" : "mod 'bad_gog' 1 (bad_gog.dll): running, 1 rows"));
        CHECK(logged((std::string("mod '") + (steam ? "bad_gog.dll" : "bad_steam.dll") + "'" + elsewhere).c_str()));
        CHECK(!logged(steam ? "mod 'bad_gog' 1" : "mod 'bad_steam' 1") && !logged((std::string(steam ? "bad_steam.dll'" : "bad_gog.dll'") + elsewhere).c_str()));
        CHECK(logged("mod 'bad_old' 1 (bad_old.dll): running, 0 rows") == steam && logged((std::string("mod 'bad_old.dll'") + elsewhere).c_str()) == !steam);
        // The tick that crashes: called once, switched off, and the game's own code still runs every time.
        static int lara = 0;
        replace(orig + game->lara_control, reinterpret_cast<void*>(+[] { ++lara; }));
        int32_t rel;
        memcpy(&rel, orig + game->lara_call + 1, 4);
        for (int i = 0; i < 3; ++i) reinterpret_cast<void (*)()>(orig + game->lara_call + 5 + rel)();
        CHECK(lara == 3 && logged("mod 'bad_tick': crashed in its tick"));
        const std::string l = read("loader.log");
        CHECK(l.find("crashed in its tick") == l.rfind("crashed in its tick"));
    }
    end();
}
