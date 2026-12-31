// The pages of the real mods in all the languages of the game: nothing untranslated, nothing that does not fit.
//   pages_test <first language> <how many> <look> <a mod's DLL>...   in an empty folder; the pictures of every page stay there, <language>_<page>.png.
// look: 0, or the look of the old graphics of the game 1, 2 or 3 and where that game is: "1=C:\...\1", with its DLL, original1.dll, beside the
// folder of the test.
// The mods run in the finished core beside an empty memory instead of the game's: what they hook is refused, the pages are
// the same. With the look of a game they have its DLL, where they find their places: the mods that do not run without are read there.
#include <algorithm>
#include <cstring>
#include <set>
#include <vector>

#include "../common/boot.h"
#include "../common/games.h"
#include "../core/classic.h"
#include "../core/files.h"
#include "../core/game.h"
#include "../core/lang.h"
#include "../core/mods.h"
#include "../core/strings.h"
#include "../menu/draw.h"
#include "check.h"
#include "which.h"

using namespace trml;

// Said the same in any language, or nothing to say.
static bool same_everywhere(const std::wstring& s) {
    return std::none_of(s.begin(), s.end(), [](wchar_t c) { return iswalpha(c); });
}

static std::set<std::wstring> g_missing;
static void want(const TrmlMod& m, const std::wstring& en, const char* code) {
    if (same_everywhere(en)) return;
    if (m.file == L"altra.dll") return;
    if (m.file == L"hud.dll" && en == m.name) return;   // (its name is the same everywhere)
    if ((m.file == L"rows.dll" || m.file == L"spenta.dll") && strcmp(code, "it")) return;   // (for the tests: English and Italian)
    const bool there = m.words[lang()].count(en) || mods()[0].words[lang()].count(en);
    if (!there) g_missing.insert(wide(code) + L", " + (m.file.empty() ? L"loader" : m.file) + L": " + en);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 4) return 2;
    const int from = _wtoi(argv[1]), to_lang = std::min(from + _wtoi(argv[2]), LANGS);
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    const std::wstring dir = cwd;
    log_open(dir + L"\\test.log");
    game::base = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64u << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    game::which = &GAMES[0];
    CreateDirectoryW(L"mods", nullptr);
    static uint8_t shared[0x1000] = {};                  // as the game says its language; the threads of the core read it too
    game::shared = shared;
    const int look = argv[3][0] - L'0';
    if (look) {
        const HMODULE own = LoadLibraryExW((dir + L"\\..\\original" + argv[3][0] + L".dll").c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
        CHECK(own);
        game::base = reinterpret_cast<uint8_t*>(own);
        game::which = game_of(look, dir + L"\\..\\original" + argv[3][0] + L".dll");   // (Steam's or GOG's)
        CHECK(game::which != nullptr);
        if (!game::which) return finish();
        classic::from(game::base, *game::which, std::wstring(argv[3] + 2) + L"\\TEX\\");
        CHECK(classic::ready());
    }
    const auto seen_now = [look](Menu& m) {
        View v = m.view(true);
        v.classic = look != 0;
        if (look) v.game = find_game(look)->bit;
        return v;
    };
    const auto speak = [](int l) {
        *reinterpret_cast<volatile int32_t*>(shared + trml::IFACE_LANGUAGE) = l;
        do { lang_refresh(game::language()); Sleep(30); } while (lang() != l);   // (one of them may just have read the old one)
    };

    std::vector<std::wstring> names;
    for (int i = 4; i < argc; ++i) names.push_back(wcsrchr(argv[i], L'\\') + 1);
    std::vector<TrmlBootFile> files;
    for (int i = 4; i < argc; ++i) {
        const std::wstring to = dir + L"\\mods\\" + names[i - 4];
        CHECK(CopyFileW(argv[i], to.c_str(), TRUE));
        // (the menu's own DLL, which only has a line in the list, stays off)
        const bool on = names[i - 4] != L"core-menu.dll";
        files.push_back({names[i - 4].c_str(), on ? LoadLibraryW(to.c_str()) : nullptr, on, 0});
        CHECK(!on || files.back().dll);
    }
    // Two that are off: they are only read. One could run here, one could not.
    CHECK(CopyFileW(L"mods\\rows.dll", L"mods\\spenta.dll", TRUE) && CopyFileW(L"..\\..\\tests\\bad_game.dll", L"mods\\altra.dll", TRUE));
    for (const wchar_t* f : {L"spenta.dll", L"altra.dll"}) files.push_back({f, nullptr, 0, 0});
    TrmlBoot boot = {};
    boot.size = sizeof boot;
    boot.version = TRML_VERSION;
    boot.number = look ? look : 1;
    boot.dir = dir.c_str();
    boot.files = files.data();
    boot.count = static_cast<int>(files.size());
    CHECK(!start_mods(boot));                           // (no menu started)
    for (size_t i = 1; i < mods().size(); ++i) CHECK(mods()[i].state == (mods()[i].wanted ? MOD_LOADED : MOD_OFF));

    const TrmlMod &can = mods()[mods().size() - 2], &cannot = mods().back();
    CHECK(can.name == L"Rows" && can.version == L"1.0" && can.author == L"TRR Mod Loader" && !can.about.empty() && !can.unfit && can.error.empty());
    const bool other = look != 2;                       // (it is for II)
    CHECK(cannot.name == L"For another game" && cannot.version == L"3.1" && cannot.author == L"Someone" && !cannot.unfit == !other);
    CHECK(mods()[0].rows.back().user == &cannot && mods()[0].rows.back().enabled == !other && mods()[0].rows[mods()[0].rows.size() - 2].enabled);

    // What a mod draws itself, in the letters and boxes of the game.
    {
        const auto draw = reinterpret_cast<int (*)(const TrmlFrame*)>(reinterpret_cast<void*>(GetProcAddress(files[1].dll, "rows_draw")));
        CHECK(draw && names[1] == L"rows.dll");
        std::vector<uint32_t> own(400 * 120);
        TrmlFrame f = {};
        f.size = sizeof f;
        f.pixels = own.data();
        f.w = 400;
        f.h = 120;
        shared[IFACE_GRAPHICS] = 1;                     // the new graphics: it could, but does not
        CHECK(!game::classic() && draw(&f) == 0 && own[60 * 400 + 200] == 0);
        shared[IFACE_GRAPHICS] = 0;
        const int w = draw(&f);
        CHECK(game::classic() == (look != 0) && (look ? w > 100 && w < 300 : w == 0));
        if (look) {
            // The box in its place and nothing around it; the selected one, black at its corners, lighter in its middle.
            const auto at = [&](int x, int y) { return own[static_cast<size_t>(y) * 400 + x]; };
            CHECK(!at(9, 60) && !at(390, 60) && !at(200, 9) && !at(200, 110) && at(10, 10) == 0xFF606060 && (at(12, 100) >> 24) == 200);
            CHECK(at(20, 70) == 0xFF000000 && at(200, 70) >= 0xFFF8F8F8 && (at(200, 85) >> 24) == 255 && (at(200, 85) & 0xFFFFFF) > 0x100000);
            // The text: as wide as it says, around the middle, its digits 20 high around y.
            int l = 400, r = 0, t = 120, b = 0;
            for (int y = 14; y < 68; ++y)
                for (int x = 14; x < 386; ++x)
                    if ((at(x, y) >> 24) == 255 && std::max({at(x, y) & 0xFF, at(x, y) >> 8 & 0xFF, at(x, y) >> 16 & 0xFF}) > 150) l = std::min(l, x), r = std::max(r, x), t = std::min(t, y), b = std::max(b, y);
            CHECK(abs(l - (200 - w / 2)) <= 4 && abs(r - (200 + w / 2)) <= 6 && abs(t - 30) <= 3 && abs(b - 49) <= 5);
            save_png(own.data(), 400, 120, L"own.png");
        }
    }

    for (const TrmlMod& m : mods()) CHECK(page_key(m) == (&m == &mods()[0] ? VK_F11 | TRML_SHIFT : 0));
    // Each page with a key of its own, one with a long name: it is beside the name in the list.
    for (TrmlMod& m : mods())
        if (!m.rows.empty()) {
            set_page_key(m, VK_SCROLL | (&m == &mods()[0] ? TRML_CTRL : 0));
            set_page_pad(m, PAD_LB | PAD_START);
            for (size_t i = 0; i < m.rows.size(); ++i) change_pad(m, static_cast<int>(i), PAD_BACK | PAD_Y);
        }

    std::vector<std::wstring> cuts;
    note_cuts(&cuts);
    std::set<std::wstring> seen;
    // 4:3 is the narrowest there is; the text is as large as the height says.
    const struct { int w, h; const wchar_t* tag; } sizes[] = {{1920, 1080, L""}, {1024, 768, L"_small"}, {2560, 1440, L"_large"}};
    std::vector<uint32_t> px(2560 * 1440);
    for (int l = from; l < to_lang; ++l) {
        int insides = 0;                                // the pages in a page
        const char* const code = language(l).code;
        speak(l);
        CHECK(lang() == l);
        if (l) {
            const TrmlMod& own = mods()[0];
            for (const wchar_t* s : kEnglish)
                if (!own.words[l].count(s)) g_missing.insert(wide(code) + L", loader: " + s);
            for (const TrmlMod& m : mods()) {
                for (const std::wstring* s : {&m.title, &m.desc, &m.about}) want(m, s->substr(0, s->find(L'\n')), code);   // (what comes after it the mod puts together)
                for (const Row& r : m.rows) {
                    if (r.user && &m == &own) continue;    // a file: its mod's name
                    want(m, r.label, code);
                    want(m, r.desc, code);
                    if (r.kind == TRML_BUTTON || r.kind == TRML_PAGE) want(m, r.unit, code);
                    if ((r.id != "language" && r.id != "pad_names") || &m != &own)
                        for (const std::wstring& o : r.options) want(m, o, code);
                }
            }
        }
        // The hub, then each page, also those in a page, with each of its rows selected: the texts of a row are under the list.
        Menu m;
        const auto walk = [&](const auto& self, const std::wstring& tag) -> void {
            const int first = m.view(true).sel;
            for (int k = 0;; ++k) {
                View v = seen_now(m);
                if (k && v.sel == first) break;
                const int sel = v.sel;
                if (v.screen == SCREEN_PAGE && tag.find(L"_in") == std::wstring::npos) v.direct = k == 1;   // (as opened by its key: "Close", not "Back")
                CHECK(v.lang == l);
                for (const auto& s : sizes) {
                    if (k && s.w != 1024) continue;     // (the narrow one is the hard one)
                    if (s.w == 2560 && strcmp(code, "it")) continue;   // (for its pictures: the letters are not at a whole size)
                    cuts.clear();
                    CHECK(render(v, px.data(), s.w, s.h));
                    for (const std::wstring& c : cuts) seen.insert(wide(code) + L", " + v.title + L", " + std::to_wstring(s.h) + L": " + c);
                    if (s.w == 1024) {                  // the same for who uses a controller: its longest names, each key with two of its buttons
                        m.device(NAMES_SONY);
                        View with = seen_now(m);
                        m.device(NAMES_NONE);
                        with.direct = v.direct;
                        cuts.clear();
                        CHECK(with.pad == NAMES_SONY && render(with, px.data(), s.w, s.h));
                        for (const std::wstring& c : cuts) seen.insert(wide(code) + L", " + v.title + L", controller: " + c);
                        if (k == 0) save_png(px.data(), s.w, s.h, (wide(code) + tag + L"_pad.png").c_str());
                    }
                    if (k == 0) save_png(px.data(), s.w, s.h, (wide(code) + tag + s.tag + L".png").c_str());
                }
                if (v.screen == SCREEN_PAGE && sel >= 0 && v.rows[sel].kind == TRML_PAGE) {
                    m.nav(NAV_ENTER);
                    CHECK(m.view(true).eyebrow == v.title);
                    self(self, tag + L"_in" + std::to_wstring(sel));
                    m.nav(NAV_BACK);
                    CHECK(m.view(true).title == v.title && m.view(true).sel == sel);
                    ++insides;
                }
                m.nav(NAV_DOWN);
            }
        };
        m.nav(NAV_MENU);
        const int pages = static_cast<int>(m.view(true).hub.size());
        for (int p = -1; p < pages; ++p) {
            if (p >= 0) {
                m.close();
                m.nav(NAV_MENU);
                while (m.view(true).sel != p) m.nav(NAV_DOWN);
                m.nav(NAV_ENTER);
            }
            const bool hub = p < 0;
            if (hub) {                                  // while a key is awaited
                m.nav(NAV_KEY);
                CHECK(m.waiting());
                cuts.clear();
                CHECK(render(seen_now(m), px.data(), 1024, 768));
                for (const std::wstring& c : cuts) seen.insert(wide(code) + L", hub, waiting: " + c);
                save_png(px.data(), 1024, 768, (wide(code) + L"_hub_waiting.png").c_str());
                m.key(VK_ESCAPE);
                m.device(NAMES_XBOX);
                m.nav(NAV_KEY);
                cuts.clear();
                CHECK(render(seen_now(m), px.data(), 1024, 768));
                for (const std::wstring& c : cuts) seen.insert(wide(code) + L", hub, waiting for a button: " + c);
                save_png(px.data(), 1024, 768, (wide(code) + L"_hub_waiting_pad.png").c_str());
                m.button(PAD_B);
                m.device(NAMES_NONE);
            }
            walk(walk, hub ? L"_hub" : L"_page" + std::to_wstring(p));
        }
        CHECK(insides > 0);                             // (that of rows.dll)
        // The language row with each language in it: their names are written in their own letters.
        Hold h(model_lock());
        TrmlMod& own = mods()[0];
        const Row& r = own.rows[static_cast<size_t>(find_row(own, "language"))];
        CHECK(r.options.size() == LANGS + 1 && value_text(own, r) == str(S_LANG_AUTO));
    }
    for (const auto& s : g_missing) printf("not translated: %s\n", utf8(s).c_str());
    for (const auto& s : seen) printf("does not fit: %s\n", utf8(s).c_str());
    CHECK(g_missing.empty());
    CHECK(seen.empty());
    // One picture with a name in letters the typeface of the page does not have.
    if (from == 0) {
        speak(0);
        TrmlMod& own = mods()[0];
        Menu m;
        m.nav(NAV_MENU);
        m.nav(NAV_UP);
        m.nav(NAV_ENTER);
        Row& r = own.rows[static_cast<size_t>(find_row(own, "language"))];
        for (int v : {19, 20}) {
            r.value = v;
            CHECK(render(seen_now(m), px.data(), 1920, 1080));
            save_png(px.data(), 1920, 1080, (L"language_" + std::to_wstring(v) + L".png").c_str());
        }
        cuts.clear();                                   // (and what does not fit is noticed)
        r.label = std::wstring(80, L'w');
        CHECK(render(seen_now(m), px.data(), 1920, 1080) && !cuts.empty());
    }
    const int result = finish();
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(result));   // (the mods are not asked to clean up)
}
