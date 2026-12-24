#include "util.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../sdk/trml.h"

namespace trml {

namespace {
FILE* g_log = nullptr;
void (*g_line)(const char*) = nullptr;
Lock g_log_lock;

struct KeyName { int vk; const char* id; };
const KeyName kKeys[] = {
    {VK_MBUTTON, "Mouse3"},  {VK_XBUTTON1, "Mouse4"},  {VK_XBUTTON2, "Mouse5"},   {VK_BACK, "Backspace"},
    {VK_TAB, "Tab"},         {VK_RETURN, "Enter"},     {VK_PAUSE, "Pause"},       {VK_CAPITAL, "CapsLock"},
    {VK_ESCAPE, "Esc"},      {VK_SPACE, "Space"},      {VK_PRIOR, "PageUp"},      {VK_NEXT, "PageDown"},
    {VK_END, "End"},         {VK_HOME, "Home"},        {VK_LEFT, "Left"},         {VK_UP, "Up"},
    {VK_RIGHT, "Right"},     {VK_DOWN, "Down"},        {VK_INSERT, "Insert"},     {VK_DELETE, "Delete"},
    {VK_NUMPAD0, "Num0"},    {VK_NUMPAD1, "Num1"},     {VK_NUMPAD2, "Num2"},      {VK_NUMPAD3, "Num3"},
    {VK_NUMPAD4, "Num4"},    {VK_NUMPAD5, "Num5"},     {VK_NUMPAD6, "Num6"},      {VK_NUMPAD7, "Num7"},
    {VK_NUMPAD8, "Num8"},    {VK_NUMPAD9, "Num9"},     {VK_MULTIPLY, "NumMul"},   {VK_ADD, "NumAdd"},
    {VK_SUBTRACT, "NumSub"}, {VK_DECIMAL, "NumDot"},   {VK_DIVIDE, "NumDiv"},     {VK_NUMLOCK, "NumLock"},
    {VK_SCROLL, "ScrollLock"}, {VK_LSHIFT, "LShift"},  {VK_RSHIFT, "RShift"},     {VK_LCONTROL, "LCtrl"},
    {VK_RCONTROL, "RCtrl"},  {VK_LMENU, "LAlt"},       {VK_RMENU, "RAlt"},
};
constexpr int kHeld = TRML_CTRL | TRML_SHIFT | TRML_ALT;
}  // namespace

void log_open(const std::wstring& path) {
    const std::wstring old = path.substr(0, path.rfind(L'.')) + L".1.log";
    MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
    g_log = _wfsopen(path.c_str(), L"w", 0x40 /* _SH_DENYNO: readable while the game runs */);
}

void log_to(void (*line)(const char*)) { g_line = line; }

void log(const char* fmt, ...) {
    if (!g_line && !g_log) return;
    char b[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (g_line) {
        g_line(b);
        return;
    }
    Hold h(g_log_lock);
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(g_log, "[%02d:%02d:%02d.%03d] %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, b);
    fflush(g_log);
}

std::wstring wide(const char* s) {
    if (!s || !*s) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring w(static_cast<size_t>(n) - 1, 0);
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n);
    return w;
}

std::string utf8(const std::wstring& s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string r(static_cast<size_t>(n), 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), r.data(), n, nullptr, nullptr);
    return r;
}

// (Nothing here may need unwinding: the call is all the __try holds.)
__declspec(noinline) bool guarded(void (*f)(void*), void* u, unsigned long* code) {
    __try {
        f(u);
        return true;
    } __except (*code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string ini_get(const std::wstring& file, const char* section, const char* key) {
    wchar_t b[512];
    GetPrivateProfileStringW(wide(section).c_str(), wide(key).c_str(), L"", b, 512, file.c_str());
    return utf8(b);
}

bool ini_set(const std::wstring& file, const char* section, const char* key, const std::string& value) {
    return WritePrivateProfileStringW(wide(section).c_str(), wide(key).c_str(), wide(value.c_str()).c_str(), file.c_str()) != 0;
}

int key_valid(int key) {
    const int vk = key & 255;
    if (key <= 0 || !vk) return 0;
    const bool alone = (vk >= VK_SHIFT && vk <= VK_MENU) || (vk >= VK_LSHIFT && vk <= VK_RMENU);
    return alone ? vk : key & (255 | kHeld);
}

int key_rank(int key, int vk, int held) {
    const int with = key & kHeld;
    if (key <= 0 || (key & 255) != vk || (with & ~held)) return -1;
    return ((with & TRML_CTRL) != 0) + ((with & TRML_SHIFT) != 0) + ((with & TRML_ALT) != 0);
}

std::string key_id(int key) {
    const int vk = key & 255;
    if (key <= 0 || !vk) return "";
    if (key & kHeld)
        return std::string(key & TRML_CTRL ? "Ctrl+" : "") + (key & TRML_SHIFT ? "Shift+" : "") + (key & TRML_ALT ? "Alt+" : "") + key_id(vk);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, static_cast<char>(vk));
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    for (const KeyName& k : kKeys)
        if (k.vk == vk) return k.id;
    char b[8];
    snprintf(b, sizeof b, "0x%02X", vk);
    return b;
}

// Keys without a name of their own (punctuation) show the character the player's keyboard has there.
std::wstring key_name(int key) {
    const int vk = key & 255;
    if (key > 0 && (key & kHeld)) {
        const std::string id = key_id(key);
        return wide(id.substr(0, id.size() - key_id(vk).size()).c_str()) + key_name(vk);
    }
    const std::string id = key_id(key);
    if (id.rfind("0x", 0) == 0) {
        const UINT ch = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_CHAR) & 0xFFFF;
        if (ch > 32) return std::wstring(1, static_cast<wchar_t>(ch));
    }
    return wide(id.c_str());
}

int key_parse(const std::string& s) {
    if (s.empty() || _stricmp(s.c_str(), "none") == 0) return 0;
    static const struct { const char* name; int held; } with[] = {{"Ctrl+", TRML_CTRL}, {"Shift+", TRML_SHIFT}, {"Alt+", TRML_ALT}};
    for (const auto& w : with)
        if (_strnicmp(s.c_str(), w.name, strlen(w.name)) == 0) {
            const int rest = key_parse(s.substr(strlen(w.name)));
            return rest > 0 ? key_valid(rest | w.held) : -1;
        }
    if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        const long v = strtol(s.c_str(), nullptr, 16);
        return v > 0 && v < 256 ? static_cast<int>(v) : -1;
    }
    for (int vk = 1; vk < 256; ++vk)
        if (_stricmp(key_id(vk).c_str(), s.c_str()) == 0) return vk;
    return -1;
}

}  // namespace trml
