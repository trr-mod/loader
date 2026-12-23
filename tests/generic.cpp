// A DLL that knows nothing of the loader: it starts by itself when it is loaded, as many mods do. It notes the order.
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    wchar_t path[MAX_PATH], seen[256] = L"";
    GetModuleFileNameW(self, path, MAX_PATH);
    GetEnvironmentVariableW(L"TRML_SEEN", seen, 200);
    lstrcatW(seen, wcsrchr(path, L'\\') + 1);
    lstrcatW(seen, L" ");
    SetEnvironmentVariableW(L"TRML_SEEN", seen);
    return TRUE;
}
