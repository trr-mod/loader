// tomb1.dll, tomb2.dll, tomb3.dll: each takes the place of a game's own, which is beside it as tomb1_orig.dll...; the three
// are the same program, which goes by its own file's name. tomb123.exe loads all three when it starts, and has each check its
// saves (patchSaveIfNeeded). Then it calls the `run` of the game that was chosen, which returns when the player goes to
// another one, or ends. Both go on to the original. At a game's first `run`, before it starts, the DLLs of its mods folder
// that its loader.ini switches on are loaded, in its order. Nothing is changed in the game, and any build of it will do: what
// the mods made for this loader need is in trml.dll, the menu in mods\core-menu.dll.
#include <algorithm>
#include <string>
#include <vector>

#include "../common/boot.h"
#include "../common/modlist.h"
#include "../common/util.h"

namespace {
// The game passes one pointer to both; what else is in the registers goes along with it.
using GameFn = int64_t (*)(void*, void*, void*, void*);

std::wstring g_dir, g_name;            // this file's folder, and its name without .dll: "tomb1"
int g_game = 0;                        // 1, 2, 3; 0 = the file has another name
HMODULE g_orig = nullptr;              // null: it is missing, or not a game
GameFn g_run = nullptr, g_patch = nullptr;
TrmlCoreRunningFn g_running = nullptr;

void missing_original() {
    const bool it = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ITALIAN;
    const std::wstring file = g_name + L"_orig.dll";
    const std::wstring text =
        it ? L"TRR Mod Loader: il file originale del gioco (" + file + L") manca o non \u00E8 quello giusto, quindi il gioco non "
             L"pu\u00F2 partire. Dovrebbe essere qui:\n" + g_dir + L"\n\nPer rimediare: in Steam, propriet\u00E0 del gioco > File "
             L"installati > Verifica integrit\u00E0; in GOG Galaxy, Gestisci installazione > Verifica / Ripara. Poi reinstalla il loader."
           : L"TRR Mod Loader: the game's own file (" + file + L") is missing or not the right one, so the game cannot start. It "
             L"should be here:\n" + g_dir + L"\n\nTo fix it: in Steam, the game's properties > Installed files > Verify integrity; "
             L"in GOG Galaxy, Manage installation > Verify / Repair. Then install the loader again.";
    MessageBoxW(nullptr, text.c_str(), L"TRR Mod Loader", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    ExitProcess(1);
}

struct File {
    trml::ListEntry entry;
    bool missing = true;
    HMODULE dll = nullptr;
    DWORD error = 0;
};

// loader.ini's list, without the files that are gone, and with those it does not have yet added at its end: off, but for the
// menu. (With no DLL at all in the folder it stays as it is: that is a folder moved away, not mods deleted one by one.)
std::vector<File> files(const std::wstring& ini) {
    using namespace trml;
    std::vector<File> v;
    for (const ListEntry& e : list_read(ini)) v.push_back({e});
    std::vector<std::wstring> fresh;
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW((g_dir + L"\\mods\\*.dll").c_str(), &fd);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            const auto it = std::find_if(v.begin(), v.end(), [&](const File& f) { return !_wcsicmp(f.entry.file.c_str(), name.c_str()); });
            if (it != v.end()) it->missing = false;
            else if (list_can_hold(name)) fresh.push_back(name);
            else log("%s: loader.ini cannot hold this name; give the file a simpler one", utf8(name).c_str());
        } while (FindNextFileW(find, &fd));
        FindClose(find);
    }
    const auto gone = std::stable_partition(v.begin(), v.end(), [](const File& f) { return !f.missing; });
    const bool any = gone != v.begin() || !fresh.empty(), fewer = any && gone != v.end();
    if (fewer) {
        for (auto it = gone; it != v.end(); ++it) log("%s: no longer in the mods folder, taken out of loader.ini", utf8(it->entry.file).c_str());
        v.erase(gone, v.end());
    }
    if (fresh.empty() && !fewer) return v;
    std::sort(fresh.begin(), fresh.end(), [](const auto& a, const auto& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    for (const std::wstring& name : fresh) {
        const bool on = _wcsicmp(name.c_str(), L"core-menu.dll") == 0;
        v.push_back({{name, on}, false});
        log("%s: new, added to loader.ini, %s", utf8(name).c_str(), on ? "on" : "off");
    }
    std::vector<ListEntry> list;
    for (const File& f : v) list.push_back(f.entry);
    if (!list_write(ini, list)) log("loader.ini could not be written (%lu)", GetLastError());
    return v;
}

HMODULE load(const std::wstring& path, DWORD* error) {
    DWORD mode = 0;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, &mode);   // (no Windows message for a file that lacks another one)
    HMODULE dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    *error = dll ? 0 : GetLastError();
    SetThreadErrorMode(mode, nullptr);
    return dll;
}

void start(const void* shared) {
    using namespace trml;
    static bool started = false;
    if (started) return;
    started = true;
    log_open(g_dir + L"\\loader.log");
    log("TRR Mod Loader %s, in %s", utf8(TRML_VERSION).c_str(), utf8(g_dir).c_str());
    std::vector<File> all = files(g_dir + L"\\loader.ini");
    if (std::none_of(all.begin(), all.end(), [](const File& f) { return f.entry.on && !f.missing; })) {
        if (std::all_of(all.begin(), all.end(), [](const File& f) { return f.missing; }))
            log("there is no DLL in %s\\mods", utf8(g_dir).c_str());
        if (GetFileAttributesW((g_dir + L"\\trml.dll").c_str()) == INVALID_FILE_ATTRIBUTES)
            log("trml.dll is not here either: copy all the files of the loader, not only %s.dll", utf8(g_name).c_str());
        log("nothing is switched on: the game runs as it is");
        return;
    }
    DWORD error = 0;
    HMODULE core = load(g_dir + L"\\trml.dll", &error);
    if (!core) log("trml.dll cannot be loaded (error %lu): only mods that do not need it will work", error);
    std::vector<TrmlBootFile> boot;
    for (File& f : all) {
        const std::string name = utf8(f.entry.file);
        if (f.entry.on) {
            log("%s: loading", name.c_str());            // (before: if the game ends here, this line names the culprit)
            f.dll = load(g_dir + L"\\mods\\" + f.entry.file, &f.error);
            if (!f.dll) log("%s: Windows cannot load it (error %lu)", name.c_str(), f.error);
        } else {
            log("%s: off", name.c_str());
        }
        boot.push_back({f.entry.file.c_str(), f.dll, f.entry.on, f.error});
    }
    if (!core) return;
    const auto start = reinterpret_cast<TrmlCoreStartFn>(reinterpret_cast<void*>(GetProcAddress(core, "trml_core_start")));
    const TrmlBoot b = {sizeof b, TRML_VERSION, g_game, g_dir.c_str(), g_orig, shared, boot.data(), static_cast<int>(boot.size()),
                        [](const char* line) { log("%s", line); }};
    if (!start || !start(&b)) {
        log("trml.dll belongs to another version: copy all the files of the loader again");
        return;
    }
    g_running = reinterpret_cast<TrmlCoreRunningFn>(reinterpret_cast<void*>(GetProcAddress(core, "trml_core_running")));
}
}  // namespace

extern "C" int64_t run(void* a, void* b, void* c, void* d) {
    if (!g_orig) missing_original();
    start(a);
    if (g_running) g_running(1);
    const int64_t r = g_run(a, b, c, d);
    if (g_running) g_running(0);
    return r;
}

// (The original missing: 0, nothing to do. The other two games are not to be kept from starting; this one says so in `run`.)
extern "C" int64_t patchSaveIfNeeded(void* a, void* b, void* c, void* d) { return g_orig ? g_patch(a, b, c, d) : 0; }

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(self, path, MAX_PATH);
    g_dir = path;
    g_name = g_dir.substr(g_dir.rfind(L'\\') + 1);
    g_dir.resize(g_dir.rfind(L'\\'));
    g_name.resize(g_name.rfind(L'.'));
    for (int n = 1; n <= 3; ++n)
        if (!_wcsicmp(g_name.c_str(), (L"tomb" + std::to_wstring(n)).c_str())) g_game = n;
    g_orig = LoadLibraryW((g_dir + L"\\" + g_name + L"_orig.dll").c_str());
    if (g_orig) {
        g_run = reinterpret_cast<GameFn>(reinterpret_cast<void*>(GetProcAddress(g_orig, "run")));
        g_patch = reinterpret_cast<GameFn>(reinterpret_cast<void*>(GetProcAddress(g_orig, "patchSaveIfNeeded")));
        if (!g_run || !g_patch) g_orig = nullptr;
    }
    // (trml.dll logs through this DLL: it stays until the process ends)
    HMODULE pin;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(self), &pin);
    return TRUE;
}
