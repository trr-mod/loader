#include "modlist.h"

#include "util.h"

namespace trml {

namespace {
std::wstring trimmed(const std::wstring& s) {
    const size_t a = s.find_first_not_of(L" \t"), b = s.find_last_not_of(L" \t");
    return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1);
}
}  // namespace

std::vector<ListEntry> list_read(const std::wstring& ini) {
    std::vector<wchar_t> b(65536);
    GetPrivateProfileSectionW(L"mods", b.data(), static_cast<DWORD>(b.size()), ini.c_str());
    std::vector<ListEntry> v;
    for (const wchar_t* p = b.data(); *p; p += wcslen(p) + 1) {
        const std::wstring s = p;
        const size_t eq = s.find(L'=');
        if (eq == std::wstring::npos) continue;
        const std::wstring file = trimmed(s.substr(0, eq));
        if (file.empty() || file[0] == L';') continue;
        bool again = false;
        for (const ListEntry& e : v) again |= _wcsicmp(e.file.c_str(), file.c_str()) == 0;
        if (!again) v.push_back({file, _wtoi(s.c_str() + eq + 1) != 0});
    }
    return v;
}

bool list_write(const std::wstring& ini, const std::vector<ListEntry>& list) {
    std::wstring s;
    for (const ListEntry& e : list) {
        s += e.file + (e.on ? L"=1" : L"=0");
        s += L'\0';
    }
    s += L'\0';
    return WritePrivateProfileSectionW(L"mods", s.c_str(), ini.c_str()) != 0;
}

// Windows keeps such files in the system's code page.
bool list_can_hold(const std::wstring& file) {
    if (file.empty() || file.find(L'=') != std::wstring::npos || file[0] == L';' || file[0] == L'[' || file[0] == L' ') return false;
    BOOL lost = FALSE;
    if (GetACP() == CP_UTF8) return true;
    return WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, file.c_str(), -1, nullptr, 0, nullptr, &lost) > 0 && !lost;
}

}  // namespace trml
