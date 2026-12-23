#include "lang.h"

#include <atomic>
#include <cstring>

#include "strings.h"

namespace trml {

namespace {

std::atomic<int> g_lang{0};

const Language kLanguages[LANGS] = {
    {"en", L"English", LANG_ENGLISH},       {"de", L"Deutsch", LANG_GERMAN},         {"fr", L"Français", LANG_FRENCH},
    {"it", L"Italiano", LANG_ITALIAN},      {"es", L"Español", LANG_SPANISH},        {"cs", L"Čeština", LANG_CZECH},
    {"fi", L"Suomi", LANG_FINNISH},         {"el", L"Ελληνικά", LANG_GREEK},         {"hu", L"Magyar", LANG_HUNGARIAN},
    {"nl", L"Nederlands", LANG_DUTCH},      {"pl", L"Polski", LANG_POLISH},          {"pt", L"Português", LANG_PORTUGUESE},
    {"ru", L"Русский", LANG_RUSSIAN},       {"uk", L"Українська", LANG_UKRAINIAN},   {"sk", L"Slovenčina", LANG_SLOVAK},
    {"sv", L"Svenska", LANG_SWEDISH},       {"tr", L"Türkçe", LANG_TURKISH},         {"da", L"Dansk", LANG_DANISH},
    {"ja", L"日本語", LANG_JAPANESE},       {"zh", L"简体中文", LANG_CHINESE}};
constexpr int kItalian = 3;

const Word* find(const TrmlMod& m, const std::wstring& en) {
    const int l = lang();
    if (!l || en.empty()) return nullptr;
    const TrmlMod* const where[] = {&m, mods().empty() ? &m : &mods()[0]};
    for (const TrmlMod* w : where) {
        const auto it = w->words[l].find(en);
        if (it != w->words[l].end()) return &it->second;
    }
    return nullptr;
}

}  // namespace

const Language& language(int i) { return kLanguages[i]; }
int lang() { return g_lang; }

int windows_language() {
    const int w = PRIMARYLANGID(GetUserDefaultUILanguage());
    for (int i = 0; i < LANGS; ++i)
        if (kLanguages[i].windows == w) return i;
    return 0;
}

// (English and Italian first: their numbers in loader.ini are from when there were only the two.)
std::vector<int> lang_choices() {
    std::vector<int> v = {0, kItalian};
    for (int i = 1; i < LANGS; ++i)
        if (i != kItalian) v.push_back(i);
    return v;
}

void lang_refresh(int game_language) {
    static const std::vector<int> choices = lang_choices();
    const size_t chosen = mods().empty() ? 0 : static_cast<size_t>(value_of(mods()[0], "language"));
    const int now = chosen > 0 && chosen <= choices.size() ? choices[chosen - 1] : game_language;
    if (now >= 0 && now < LANGS && g_lang.exchange(now) != now) log("language: %s", kLanguages[now].code);
}

void load_words(TrmlMod& m, HMODULE dll) {
    for (int l = 1; l < LANGS; ++l) {
        HRSRC r = dll ? FindResourceW(dll, wide(kLanguages[l].code).c_str(), L"LANG") : nullptr;
        HGLOBAL g = r ? LoadResource(dll, r) : nullptr;
        const char* p = g ? static_cast<const char*>(LockResource(g)) : nullptr;
        if (!p) continue;
        const std::string all(p, SizeofResource(dll, r));
        for (size_t at = 0; at < all.size();) {
            size_t end = all.find('\n', at);
            if (end == std::string::npos) end = all.size();
            std::string line = all.substr(at, end - at);
            at = end + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t cut = line.find(" = ");
            if (line.empty() || line[0] == ';' || cut == std::string::npos || cut + 3 == line.size()) continue;
            const std::string said = line.substr(cut + 3);
            m.words[l][wide(line.substr(0, cut).c_str())] = {wide(said.c_str()), said};
        }
    }
}

const std::wstring& say(const TrmlMod& m, const std::wstring& en) {
    const Word* w = find(m, en);
    return w ? w->text : en;
}
const char* say_utf8(const TrmlMod& m, const char* en) {
    const Word* w = find(m, wide(en));
    return w ? w->utf8.c_str() : en;
}

const std::wstring& str(Str s) {
    static const std::vector<std::wstring> en(kEnglish, kEnglish + S_COUNT);
    return mods().empty() ? en[s] : say(mods()[0], en[s]);
}

}  // namespace trml
