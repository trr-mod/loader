// Rows, saved values, callbacks, moving through the menu, the list of mod files, and the drawing (the pictures stay in the
// folder of the run).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "../common/modlist.h"
#include "../core/files.h"
#include "../core/lang.h"
#include "../core/strings.h"
#include "../menu/draw.h"
#include "check.h"

using namespace trml;

static std::vector<std::string> g_calls;
static void changed(void*, const char* id, double v) { g_calls.push_back(std::string(id) + "=" + std::to_string(static_cast<int>(v))); }
static void pressed(void*, const char* id) { g_calls.push_back(std::string(id) + "!"); }
static void crash(void*, const char*) { *static_cast<volatile int* volatile>(nullptr) = 1; }

static TrmlRow row(int kind, const char* id, const char* label, double def = 0) {
    TrmlRow r = {};
    r.size = sizeof r;
    r.kind = kind;
    r.id = id;
    r.label = label;
    r.value = def;
    r.on_change = changed;
    r.on_press = pressed;
    return r;
}

static bool draw(Menu& m, int w, int h, const wchar_t* png) {
    std::vector<uint32_t> px(static_cast<size_t>(w) * h);
    const bool ok = render(m.view(true), px.data(), w, h);
    size_t filled = 0;
    for (uint32_t p : px) filled += (p >> 24) != 0;
    return ok && filled > px.size() / 20 && (!png || save_png(px.data(), w, h, png));
}

// How well a text is read on a panel: 1 (not at all) to 21 (black on white), as WCAG counts it.
static double contrast(uint32_t a, uint32_t b) {
    const auto light = [](uint32_t c) {
        const auto part = [](uint32_t v) { const double x = (v & 255) / 255.0; return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
        return 0.2126 * part(c >> 16) + 0.7152 * part(c >> 8) + 0.0722 * part(c) + 0.05;
    };
    const double x = light(a), y = light(b);
    return x > y ? x / y : y / x;
}

// The three games: each with colours of its own, all of them easy to read.
static void themes(Menu& m, const std::wstring& dir) {
    std::vector<std::vector<uint32_t>> drawn;
    for (const uint32_t game : {TRML_GAME_TR1, TRML_GAME_TR2, TRML_GAME_TR3}) {
        const TrmlTheme& t = *trml_theme(game);
        for (const uint32_t back : {t.top, t.bottom}) {
            for (const uint32_t c : {t.base, t.hi, t.title, t.ink, t.bright, t.muted}) CHECK(contrast(c, back) >= 4.0);
            CHECK(contrast(t.faint, back) >= 2.5);
        }
        View v = m.view(true);
        v.game = game;
        drawn.emplace_back(1920 * 1080);
        CHECK(render(v, drawn.back().data(), 1920, 1080));
        CHECK(save_png(drawn.back().data(), 1920, 1080, (dir + L"game" + std::to_wstring(game) + L"_" + std::to_wstring(v.screen) + L"_" + std::to_wstring(v.accent) + L".png").c_str()));
    }
    View red = m.view(true);                         // a page of another colour, in each of them
    if (red.screen == SCREEN_PAGE)
        for (const uint32_t game : {TRML_GAME_TR1, TRML_GAME_TR2, TRML_GAME_TR3}) {
            red.game = game;
            red.accent = TRML_CRIMSON;
            std::vector<uint32_t> px(1920 * 1080);
            CHECK(render(red, px.data(), 1920, 1080) && save_png(px.data(), 1920, 1080, (dir + L"game" + std::to_wstring(game) + L"_red.png").c_str()));
        }
    for (size_t a = 0; a < drawn.size(); ++a)
        for (size_t b = 0; b < a; ++b) CHECK(drawn[a] != drawn[b]);
}

static bool click(Menu& m, int what, int index, int part) {
    float x, y;
    if (!hit_find(what, index, part, &x, &y)) return false;
    m.click(hit_at(x, y));
    return true;
}

// A page in the page of a mod: what is on which, the way there and back, and that each row stays itself wherever it is shown.
static void page_in_page(const std::wstring& dir) {
    TrmlMod& d = mods().emplace_back();
    d.id = "d";
    d.title = d.name = L"Quarta";
    d.desc = L"Una quarta mod";
    d.ini = dir + L"d.ini";
    d.state = MOD_LOADED;
    ini_set(d.ini, "settings", "deep", "70");
    std::string why;
    const auto add = [&](TrmlRow r, bool inside = false) { if (inside) r.flags |= TRML_ON_PAGE; return add_row(d, r, &why); };
    CHECK(!add(row(TRML_TOGGLE, "early", "x"), true) && why == "there is no page before it");
    CHECK(add(row(TRML_TOGGLE, "top", "Sopra", 1)));                         // 0
    TrmlRow r = row(TRML_PAGE, "more", "Visualizza");
    r.unit = "Dentro";
    r.desc = "Quello che c'\xC3\xA8 dentro.";
    CHECK(add(r));                                                           // 1
    CHECK(!add(row(TRML_PAGE, "deeper", "x"), true) && why == "a page cannot be inside another one");
    CHECK(add(row(TRML_HEADING, nullptr, "Titoletto"), true));               // 2
    CHECK(add(row(TRML_TOGGLE, "switch", "Interruttore"), true));            // 3
    CHECK(add(row(TRML_TOGGLE, "bottom", "Sotto", 1)));                      // 4: the mod's own again
    r = row(TRML_SLIDER, "deep", "Cursore", 50);
    r.hi = 100;
    r.step = 10;
    CHECK(add(r, true));                                                     // 5
    CHECK(add(row(TRML_BUTTON, "press", "Pulsante"), true));                 // 6
    CHECK(add(row(TRML_PAGE, "list", "Elenco")));                            // 7: no title of its own, no text
    for (int i = 0; i < 40; ++i) CHECK(add(row(TRML_INFO, ("line" + std::to_string(i)).c_str(), "Riga"), true));
    CHECK(add(row(TRML_PAGE, "nothing", "Vuota")));                          // 48
    CHECK(value_of(d, "deep") == 70 && value_of(d, "more") == 0);

    Menu m;
    set_page_key(d, VK_F8);
    m.open_by_key(VK_F8);
    View v = m.view(true);
    CHECK(v.title == d.title && v.rows.size() == 5 && v.rows[1].kind == TRML_PAGE && v.rows[2].label == L"Sotto" && v.sel == 0 && v.direct);
    m.nav(NAV_DOWN);
    CHECK(m.view(true).desc == L"Quello che c'\u00E8 dentro.");
    m.nav(NAV_LEFT);
    CHECK(m.view(true).title == d.title);
    CHECK(draw(m, 1920, 1080, (dir + L"sub_row.png").c_str()));
    for (const Nav in : {NAV_RIGHT, NAV_ENTER}) {
        m.nav(in);
        v = m.view(true);
        CHECK(v.title == L"Dentro" && v.eyebrow == d.title && v.sub == L"Quello che c'\u00E8 dentro." && !v.direct);
        CHECK(v.rows.size() == 4 && v.rows[0].kind == TRML_HEADING && v.sel == 1 && v.rows[1].label == L"Interruttore");
        m.nav(NAV_BACK);                                // to the row that opened it; not out of the menu
        CHECK(m.view(true).title == d.title && m.view(true).sel == 1 && m.view(true).direct);
    }
    // The keys and the mouse reach the rows that are shown, not those that have their places on the first page.
    m.nav(NAV_ENTER);
    m.nav(NAV_ENTER);
    CHECK(value_of(d, "switch") == 1 && value_of(d, "top") == 1);
    CHECK(draw(m, 1920, 1080, (dir + L"sub.png").c_str()) && click(m, HIT_ITEM, 1, PART_ROW) && value_of(d, "switch") == 0);
    m.nav(NAV_DOWN);
    m.nav(NAV_RIGHT);
    CHECK(m.view(true).sel == 2 && value_of(d, "deep") == 80);
    m.drag(2, 0.2f);
    CHECK(value_of(d, "deep") == 20);
    m.drag(1, 0.9f);                                    // (no slider)
    m.drag(9, 0.9f);
    m.click({HIT_ITEM, 9, PART_ROW});
    CHECK(m.view(true).sel == 2 && value_of(d, "deep") == 20);
    set_value(d, "top", 0);
    set_value(d, "switch", 1);
    m.nav(NAV_DEFAULTS);                                // of what is shown
    CHECK(value_of(d, "deep") == 50 && value_of(d, "switch") == 0 && value_of(d, "top") == 0);
    m.nav(NAV_DOWN);
    flush_events();
    g_calls.clear();
    m.nav(NAV_ENTER);
    flush_events();
    CHECK(g_calls == std::vector<std::string>{"press!"});
    g_calls.clear();
    m.nav(NAV_DOWN);                                    // round to the top, over the heading
    CHECK(m.view(true).sel == 1);
    CHECK(set_desc(d, "more", "Altro\ntesto") && m.view(true).sub == L"Altro\ntesto");
    CHECK(draw(m, 1920, 1080, nullptr) && click(m, HIT_NAV, NAV_BACK, PART_ROW) && m.view(true).sel == 1);
    m.nav(NAV_DEFAULTS);
    CHECK(value_of(d, "top") == 1);
    set_value(d, "deep", 30);
    save_all();
    CHECK(ini_get(d.ini, "settings", "deep") == "30" && ini_get(d.ini, "settings", "more").empty());
    // A file that cannot be written now: what has changed is saved the next time.
    set_value(d, "deep", 40);
    CHECK(SetFileAttributesW(d.ini.c_str(), FILE_ATTRIBUTE_READONLY));
    save_all();
    CHECK(ini_get(d.ini, "settings", "deep") == "30");
    CHECK(SetFileAttributesW(d.ini.c_str(), FILE_ATTRIBUTE_NORMAL));
    save_all();
    CHECK(ini_get(d.ini, "settings", "deep") == "40");
    set_value(d, "deep", 30);
    save_all();

    // A long one, only to read: no key that changes something is shown; the wheel; its last row, and back again to a list that is short.
    for (int i = 0; i < 2; ++i) m.nav(NAV_DOWN);
    CHECK(draw(m, 1920, 1080, nullptr) && click(m, HIT_NAV, NAV_DEFAULTS, PART_ROW) && click(m, HIT_ITEM, 3, PART_ROW));
    v = m.view(true);
    CHECK(v.title == L"Elenco" && v.sub.empty() && v.rows.size() == 40 && v.sel == 0 && v.anchor == 0);
    float x, y;
    CHECK(draw(m, 1920, 1080, (dir + L"sub_long.png").c_str()) && !hit_find(HIT_NAV, NAV_DEFAULTS, PART_ROW, &x, &y) && !hit_find(HIT_ITEM, 39, PART_ROW, &x, &y));
    m.wheel(-100);
    CHECK(m.view(true).anchor == 39 && draw(m, 1920, 1080, nullptr) && hit_find(HIT_ITEM, 39, PART_ROW, &x, &y));
    m.nav(NAV_UP);
    CHECK(m.view(true).sel == 39 && m.view(true).anchor == 39);
    m.nav(NAV_BACK);
    CHECK(m.view(true).sel == 3 && m.view(true).anchor == 3);

    // Where no row has a description there is no place for it: the panel ends below the rows.
    CHECK(!m.view(true).plain && v.plain);
    float ends[2];
    for (const bool plain : {false, true}) {
        View few = v;
        few.rows.resize(20);
        few.plain = plain;
        std::vector<uint32_t> px(1920 * 1080);
        CHECK(render(few, px.data(), 1920, 1080) && hit_find(HIT_ITEM, 19, PART_ROW, &x, &y) && hit_find(HIT_NAV, NAV_BACK, PART_ROW, &x, &ends[plain]) && y < ends[plain]);
    }
    CHECK(std::abs(ends[0] - ends[1] - 104) < 1.5f);

    // One with nothing on it; one that is greyed; the page's own key and the menu's close it from inside; a crash.
    m.nav(NAV_DOWN);
    m.nav(NAV_ENTER);
    CHECK(m.view(true).title == L"Vuota" && m.view(true).rows.empty() && m.view(true).sel == -1 && draw(m, 1920, 1080, nullptr));
    for (const Nav n : {NAV_UP, NAV_DOWN, NAV_LEFT, NAV_RIGHT, NAV_ENTER, NAV_DEFAULTS, NAV_RAISE, NAV_LOWER}) m.nav(n);
    m.nav(NAV_BACK);
    CHECK(m.view(true).title == d.title && m.view(true).sel == 4);
    CHECK(set_enabled(d, "nothing", false));
    m.nav(NAV_ENTER);
    CHECK(m.view(true).title == d.title);
    m.nav(NAV_BACK);
    CHECK(m.screen() == SCREEN_NONE);
    for (const bool own_key : {true, false}) {
        m.open_by_key(VK_F8);
        m.nav(NAV_DOWN);
        m.nav(NAV_ENTER);
        CHECK(m.view(true).title == L"Dentro");
        if (own_key) m.open_by_key(VK_F8);
        else m.nav(NAV_MENU);
        CHECK(m.screen() == SCREEN_NONE);
    }
    m.open_by_key(VK_F8);
    CHECK(m.view(true).title == d.title);               // (not where it was left)
    m.nav(NAV_DOWN);
    m.nav(NAV_ENTER);
    d.state = MOD_FAILED;
    CHECK(m.view(true).screen == SCREEN_HUB);
    m.close();
}

// The buttons of a controller: their names, what is one press of them, and what a PlayStation one says of itself.
static void buttons() {
    for (unsigned a = 1; a < 0x10000; a <<= 1) {
        CHECK(!pad_id(a).empty() && !pad_name(a, NAMES_XBOX).empty() && !pad_name(a, NAMES_SONY).empty());
        for (unsigned b = 1; b < 0x10000; b <<= 1) CHECK(pad_parse(pad_id(a | b)) == static_cast<int>(a | b));
    }
    CHECK(pad_id(PAD_Y | PAD_LB) == "LB+Y" && pad_name(PAD_Y | PAD_LB, NAMES_XBOX) == L"LB + Y" && pad_name(PAD_Y | PAD_LB, NAMES_SONY) == L"L1 + \u25B3");
    CHECK(pad_parse("none") == 0 && pad_parse("") == 0 && pad_parse("y+lb") == static_cast<int>(PAD_Y | PAD_LB) && pad_id(0).empty() && pad_name(0, NAMES_XBOX).empty());
    for (const char* no : {"LB+", "+", "LB+Q", "F11", "A+B+X+Y"}) CHECK(pad_parse(no) == -1);
    CHECK(pad_valid(PAD_A | PAD_B | PAD_X) && !pad_valid(PAD_A | PAD_B | PAD_X | PAD_Y) && !pad_valid(0x10000));
    CHECK(pad_rank(PAD_LB | PAD_Y, PAD_LB | PAD_Y | PAD_A, PAD_Y) == 2 && pad_rank(PAD_LB | PAD_Y, PAD_LB | PAD_Y, PAD_LB) == 2);
    CHECK(pad_rank(PAD_LB | PAD_Y, PAD_Y, PAD_Y) == -1 && pad_rank(PAD_LB | PAD_Y, PAD_LB | PAD_Y | PAD_A, PAD_A) == -1 && pad_rank(0, PAD_A, PAD_A) == -1);
    Pad p = {};
    p.buttons = PAD_A;
    p.lt = 200;
    p.rt = 40;
    CHECK(pad_held(p) == (PAD_A | PAD_LT) && !pad_idle(p));
    p = {};
    p.x = -5000;
    CHECK(pad_idle(p));
    p.ry = -32768;
    CHECK(!pad_idle(p));

    // Cross, L1, right on the cross pad, R2 half, the left stick to the left and up: by cable and by radio, each of the two.
    const auto fill = [](BYTE* d, size_t sticks, size_t buttons, size_t triggers) {
        const BYTE s[4] = {0, 0, 128, 128};
        memcpy(d + sticks, s, 4);
        d[buttons] = 0x20 | 2;
        d[buttons + 1] = 0x01;
        d[triggers + 1] = 128;
    };
    const struct { size_t n, sticks, buttons, triggers; BYTE id; bool dualsense; } kinds[] = {
        {64, 1, 8, 5, 0x01, true}, {78, 2, 9, 6, 0x31, true}, {10, 1, 5, 8, 0x01, true}, {78, 1, 5, 8, 0x01, true},
        {64, 1, 5, 8, 0x01, false}, {10, 1, 5, 8, 0x01, false}, {78, 3, 7, 10, 0x11, false}};
    for (const auto& k : kinds) {
        BYTE d[78] = {k.id};
        fill(d, k.sticks, k.buttons, k.triggers);
        p = {};
        CHECK(sony_report(d, k.n, k.dualsense, &p) && pad_held(p) == (PAD_A | PAD_LB | PAD_RIGHT | PAD_RT) && p.names == NAMES_SONY);
        CHECK(p.x == -32768 && p.y > 32000 && p.rx == 0 && std::abs(int(p.ry)) < 500 && p.lt == 0 && p.rt == 128);
        memset(d + k.sticks, 128, 4);                   // nobody touches it
        d[k.buttons] = 8;
        d[k.buttons + 1] = d[k.triggers + 1] = 0;
        CHECK(sony_report(d, k.n, k.dualsense, &p) && pad_idle(p));
    }
    BYTE other[78] = {0x05};
    CHECK(!sony_report(other, 78, true, &p) && !sony_report(other, 78, false, &p) && !sony_report(other, 0, true, &p));
    other[0] = 0x31;
    CHECK(!sony_report(other, 78, false, &p) && !sony_report(other, 5, true, &p));
}

int main() {
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    const std::wstring dir = std::wstring(cwd) + L"\\";
    log_open(dir + L"test.log");

    buttons();
    // Names of keys: each one written to a file is read back as itself.
    for (int vk = 1; vk < 256; ++vk) CHECK(key_parse(key_id(vk)) == vk);
    CHECK(key_parse("none") == 0 && key_parse("nonsense") == -1);
    for (int held = 0; held < 8; ++held)
        for (const int vk : {int('L'), VK_F5, VK_OEM_PLUS, VK_XBUTTON1}) CHECK(key_parse(key_id(vk | held << 8)) == (vk | held << 8));
    CHECK(key_id('L' | TRML_CTRL) == "Ctrl+L" && key_name(VK_F5 | TRML_CTRL | TRML_SHIFT | TRML_ALT) == L"Ctrl+Shift+Alt+F5");
    CHECK(key_parse("alt+ctrl+l") == ('L' | TRML_CTRL | TRML_ALT) && key_parse("Ctrl+") == -1 && key_parse("Ctrl+none") == -1 && key_parse("Ctrl+what") == -1);
    CHECK(key_valid(VK_LCONTROL | TRML_CTRL) == VK_LCONTROL && key_valid(TRML_CTRL) == 0 && key_id(TRML_CTRL).empty() && key_name(0).empty());
    CHECK(key_rank('L', 'L', TRML_CTRL) == 0 && key_rank('L' | TRML_CTRL, 'L', TRML_CTRL | TRML_ALT) == 1 && key_rank('L' | TRML_CTRL, 'L', TRML_ALT) == -1);
    CHECK(key_rank('L', 'M', 0) == -1 && key_rank(0, 0, 0) == -1);

    // The loader's page, a mod with every kind of row, a mod that crashes, one that is off.
    ini_set(dir + L"a.ini", "settings", "slider", "33");      // not on a step
    ini_set(dir + L"a.ini", "settings", "choice", "99");      // too big
    ini_set(dir + L"a.ini", "settings", "key", "rubbish");
    ini_set(dir + L"a.ini", "settings", "cheat", "1");        // session only: must be ignored
    for (int i = 0; i < 4; ++i) mods().emplace_back();
    TrmlMod &own = mods()[0], &a = mods()[1], &b = mods()[2], &off = mods()[3];
    load_words(own, GetModuleHandleW(nullptr));
    lang_refresh(3);                                    // Italian
    CHECK(str(S_BACK) == L"Indietro" && say(own, L"Not translated") == L"Not translated");
    own.id = "loader";
    own.title = kEnglish[S_SETTINGS];
    own.desc = kEnglish[S_SETTINGS_DESC];
    own.ini = dir + L"own.ini";
    a.id = "a";
    a.title = a.name = L"Mod di prova";
    a.version = L"1.0";
    a.desc = L"Una riga per ogni tipo, perch\u00E9 s\u00EC";
    a.ini = dir + L"a.ini";
    a.accent = TRML_MOSS;
    b.id = "b";
    b.title = b.name = L"Rotta";
    b.ini = dir + L"b.ini";
    a.file = L"a.dll";
    b.file = L"b.dll";
    off.file = L"off.dll";
    off.about = L"Una mod spenta";
    a.wanted = b.wanted = true;
    own.state = a.state = b.state = MOD_LOADED;

    std::string why;
    auto add = [&](TrmlMod& m, TrmlRow r) { return add_row(m, r, &why); };
    TrmlRow r = row(TRML_KEY, "menu_key", "Menu key", VK_F11);
    CHECK(add(own, r));
    CHECK(add(a, row(TRML_HEADING, nullptr, "Salvate")));                    // 0
    CHECK(add(a, row(TRML_TOGGLE, "toggle", "Interruttore", 1)));            // 1
    const char* const opts[] = {"Uno", "Due", "Tre"};
    r = row(TRML_CHOICE, "choice", "Scelta", 1);
    r.options = opts;
    r.option_count = 3;
    CHECK(add(a, r));                                                        // 2
    r = row(TRML_SLIDER, "slider", "Cursore", 50);
    r.lo = 0;
    r.hi = 100;
    r.step = 5;
    r.unit = "%";
    r.desc = "Una descrizione abbastanza lunga da andare a capo almeno una volta, cos\xC3\xAC si vede come viene impaginata nel "
             "riquadro in fondo alla pagina del menu.";
    CHECK(add(a, r));                                                        // 3
    CHECK(add(a, row(TRML_KEY, "key", "Tasto", 'K')));                       // 4
    CHECK(add(a, row(TRML_HEADING, nullptr, "Altro")));                      // 5
    r = row(TRML_TOGGLE, "cheat", "Solo ora");
    r.flags = TRML_SESSION;
    CHECK(add(a, r));                                                        // 6
    r = row(TRML_INFO, "info", "Informazione");
    r.unit = "123";
    CHECK(add(a, r));                                                        // 7
    r = row(TRML_BUTTON, "button", "Pulsante");
    r.unit = "Azzera";
    CHECK(add(a, r));                                                        // 8
    CHECK(!add(a, row(TRML_TOGGLE, "toggle", "Again")) && !add(a, row(TRML_TOGGLE, "Bad Id", "x")));
    CHECK(!add(a, row(TRML_CHOICE, "none", "x")) && !add(a, row(42, "odd", "x")) && !add(a, row(TRML_TOGGLE, "t2", "")));
    r = row(TRML_BUTTON, "boom", "Si rompe");
    r.on_press = crash;
    CHECK(add(b, r));

    CHECK(value_of(a, "slider") == 35 && value_of(a, "choice") == 2 && value_of(a, "key") == 'K' && value_of(a, "cheat") == 0);
    CHECK(value_of(a, "nothing") == 0);
    Row fine;
    fine.kind = TRML_SLIDER;
    fine.lo = 0;
    fine.hi = 1;
    fine.step = 0.1;
    CHECK(normalise(fine, 0.1 + 0.2) == 0.3 && normalise(fine, 7) == 1 && normalise(fine, -7) == 0);

    // Closed, hub, a page and back.
    Menu m;
    m.nav(NAV_DOWN);
    CHECK(m.screen() == SCREEN_NONE);
    m.nav(NAV_MENU);
    CHECK(m.screen() == SCREEN_HUB && m.view(true).hub.size() == 3);         // a, b, the loader; not the one that is off
    CHECK(draw(m, 1920, 1080, (dir + L"hub.png").c_str()));
    themes(m, dir);
    m.nav(NAV_ENTER);
    CHECK(m.screen() == SCREEN_PAGE && m.view(true).title == a.title && m.view(true).sel == 1);   // not on the heading

    auto seen = [&](const char* what) {   // exactly these callbacks, and only once the game thread asks
        CHECK(g_calls.empty());
        flush_events();
        std::string got;
        for (const auto& c : g_calls) got += (got.empty() ? "" : " ") + c;
        if (got != what) printf("callbacks: '%s', not '%s'\n", got.c_str(), what);
        CHECK(got == what);
        g_calls.clear();
    };
    m.nav(NAV_ENTER);
    CHECK(value_of(a, "toggle") == 0);
    seen("toggle=0");
    m.nav(NAV_LEFT);                                    // off already
    seen("");
    m.nav(NAV_DOWN);
    m.nav(NAV_RIGHT);                                   // from the last option to the first
    CHECK(value_of(a, "choice") == 0);
    m.nav(NAV_LEFT);
    CHECK(value_of(a, "choice") == 2);
    seen("choice=2");                                   // (only the last value counts)
    m.nav(NAV_DOWN);
    m.nav(NAV_RIGHT);
    CHECK(value_of(a, "slider") == 40);
    CHECK(draw(m, 1920, 1080, (dir + L"page.png").c_str()));
    themes(m, dir);
    CHECK(draw(m, 1280, 720, (dir + L"page_720.png").c_str()));
    CHECK(draw(m, 3440, 1440, (dir + L"page_wide.png").c_str()));
    CHECK(draw(m, 1024, 768, nullptr) && draw(m, 320, 200, nullptr));
    seen("slider=40");

    // A key: Esc keeps it, Delete clears it, another replaces it; a clash is shown.
    m.nav(NAV_DOWN);
    m.nav(NAV_ENTER);
    CHECK(m.waiting() && m.view(true).waiting);
    m.nav(NAV_DOWN);
    m.key(VK_ESCAPE);
    CHECK(!m.waiting() && m.screen() == SCREEN_PAGE && value_of(a, "key") == 'K' && m.view(true).sel == 4);
    m.nav(NAV_ENTER);
    m.key(VK_DELETE);
    CHECK(value_of(a, "key") == 0 && m.view(true).rows[4].value == str(S_NONE_KEY));
    m.nav(NAV_ENTER);
    m.key(VK_F11);
    CHECK(value_of(a, "key") == VK_F11 && !m.view(true).warn.empty());
    CHECK(draw(m, 1920, 1080, (dir + L"clash.png").c_str()));
    seen("key=122");

    // The heading is stepped over; info does nothing; the button.
    m.nav(NAV_DOWN);
    CHECK(m.view(true).sel == 6);
    m.nav(NAV_ENTER);
    m.nav(NAV_DOWN);
    m.nav(NAV_ENTER);
    m.nav(NAV_DOWN);
    m.nav(NAV_ENTER);
    seen("cheat=1 button!");
    m.nav(NAV_DOWN);
    CHECK(m.view(true).sel == 1);                       // round to the top

    // What is saved: changed values only, the session's never.
    save_all();
    CHECK(ini_get(a.ini, "settings", "toggle") == "0" && ini_get(a.ini, "settings", "slider") == "40");
    CHECK(ini_get(a.ini, "settings", "key") == "F11" && ini_get(a.ini, "settings", "cheat") == "1");   // (as the test wrote it)
    CHECK(ini_get(own.ini, "settings", "menu_key").empty());

    // Defaults, a greyed row, a text and a value from the mod.
    m.nav(NAV_DEFAULTS);
    CHECK(value_of(a, "toggle") == 1 && value_of(a, "choice") == 1 && value_of(a, "slider") == 50 && value_of(a, "key") == 'K');
    flush_events();
    g_calls.clear();
    CHECK(set_enabled(a, "toggle", false));
    m.nav(NAV_ENTER);
    CHECK(value_of(a, "toggle") == 1);
    CHECK(set_enabled(a, "toggle", true) && set_text(a, "info", "nuovo") && !set_text(a, "toggle", "x"));
    CHECK(m.view(true).rows[7].value == L"nuovo");
    const std::wstring first = m.view(true).desc;
    const std::string on_row = a.rows[static_cast<size_t>(m.view(true).sel)].id;
    CHECK(set_desc(a, on_row.c_str(), "one\ntwo") && m.view(true).desc == L"one\ntwo" && !set_desc(a, "nowhere", "x"));
    CHECK(draw(m, 1920, 1080, nullptr));
    CHECK(set_desc(a, on_row.c_str(), "") && m.view(true).desc.empty() && set_desc(a, on_row.c_str(), utf8(first).c_str()) && m.view(true).desc == first);
    // The page's own text, of more lines: it moves the rows down. The list of the mods shows the first one.
    const auto row_y = [&] { float x, y = 0; CHECK(draw(m, 1920, 1080, nullptr) && hit_find(HIT_ITEM, 1, PART_ROW, &x, &y)); return y; };
    const std::wstring page_text = a.desc;
    const float one_line = row_y();
    CHECK(set_desc(a, "", "uno\ndue\ntre") && !set_desc(a, nullptr, "x") && m.view(true).sub == L"uno\ndue\ntre" && row_y() == one_line + 44);
    CHECK(set_desc(a, "", std::string(61, 'w').replace(30, 1, " ").c_str()) && row_y() == one_line + 22);
    std::vector<std::wstring> cuts;
    note_cuts(&cuts);
    CHECK(set_desc(a, "", "1\n2\n3\n4") && row_y() == one_line + 66 && cuts.empty());
    CHECK(set_desc(a, "", "1\n2\n3\n4\n5") && row_y() == one_line + 66 && !cuts.empty());
    note_cuts(nullptr);
    CHECK(set_desc(a, "", "") && row_y() == one_line && set_desc(a, "", "uno\ndue"));
    Menu list;
    list.nav(NAV_MENU);
    CHECK(list.view(true).hub[0].name == a.title && list.view(true).hub[0].desc == L"uno");
    CHECK(set_desc(a, "", utf8(page_text).c_str()) && list.view(true).hub[0].desc == page_text && row_y() == one_line);
    CHECK(set_value(a, "slider", 12) && value_of(a, "slider") == 10 && !set_value(a, "info", 1));
    seen("");                                           // (no callback for what the mod set itself)

    // The mouse: a click on each kind, dragging a slider past its end, the footer.
    CHECK(draw(m, 1920, 1080, nullptr));
    CHECK(click(m, HIT_ITEM, 1, PART_ROW) && value_of(a, "toggle") == 0);
    CHECK(click(m, HIT_ITEM, 2, PART_LESS) && value_of(a, "choice") == 0);
    CHECK(click(m, HIT_ITEM, 2, PART_MORE) && value_of(a, "choice") == 1);
    float x, y;
    CHECK(hit_find(HIT_ITEM, 3, PART_BAR, &x, &y));
    const Hit bar = hit_at(x, y);
    CHECK(bar.index == 3 && bar.x1 > bar.x0);
    m.click(bar);
    CHECK(value_of(a, "slider") == 10);                 // (only the drag moves it)
    m.drag(3, 0.5f);
    CHECK(value_of(a, "slider") == 50);
    m.drag(3, 1.7f);
    CHECK(value_of(a, "slider") == 100);
    CHECK(click(m, HIT_ITEM, 4, PART_ROW) && m.waiting());
    CHECK(draw(m, 1920, 1080, (dir + L"waiting.png").c_str()));
    m.click({});
    CHECK(!m.waiting());
    CHECK(draw(m, 1920, 1080, nullptr) && click(m, HIT_NAV, NAV_BACK, PART_ROW) && m.screen() == SCREEN_HUB);
    flush_events();
    g_calls.clear();

    // A crash in a callback: that mod is off and leaves the menu, the other goes on.
    CHECK(draw(m, 1920, 1080, nullptr) && click(m, HIT_ITEM, 1, PART_ROW) && m.view(true).title == b.title);
    m.nav(NAV_ENTER);
    flush_events();
    CHECK(b.state == MOD_FAILED && !b.error.empty() && a.state == MOD_LOADED);
    CHECK(m.view(true).screen == SCREEN_HUB && m.view(true).hub.size() == 2);

    // The loader's page: the files, what became of each, switching and moving them.
    TrmlMod& gen = mods().emplace_back();
    gen.file = L"generica.dll";
    gen.kind = KIND_GENERIC;
    gen.state = MOD_LOADED;
    gen.wanted = true;
    TrmlMod& no = mods().emplace_back();                // switched on in loader.ini, but for another game
    no.file = L"altra.dll";
    no.name = L"Un'altra";
    no.wanted = no.unfit = true;
    no.state = MOD_FAILED;
    no.error = L"it is for another game";
    a.author = L"Qualcuno";
    files_add_rows();                                   // 0 menu_key, 1 heading, 2 a, 3 b, 4 off, 5 generica, 6 altra
    m.nav(NAV_ENTER);                                   // (selected since b left the list)
    CHECK(m.view(true).title == say(own, own.title) && own.rows.size() == 7 && !files_changed());
    m.nav(NAV_ENTER);
    m.key(VK_DELETE);
    CHECK(value_of(own, "menu_key") == VK_F11);         // the menu keeps a key
    m.nav(NAV_RAISE);                                   // (not a file: stays)
    CHECK(m.view(true).sel == 0);
    m.nav(NAV_DOWN);
    m.nav(NAV_RAISE);                                   // the first file: not past the heading
    CHECK(m.view(true).sel == 2 && m.view(true).warn.empty());
    CHECK(m.view(true).rows[2].label == a.name);        // (the version is below)
    CHECK(m.view(true).desc == L"a.dll  \u00B7  Caricata  \u00B7  Versione: 1.0  \u00B7  Autore: Qualcuno\n" + a.desc);
    m.nav(NAV_DOWN);
    CHECK(!m.view(true).warn.empty());                  // b crashed
    m.nav(NAV_DOWN);
    CHECK(m.view(true).desc == L"off.dll  \u00B7  Non caricata\n" + off.about && m.view(true).sub == say(own, own.desc));
    m.nav(NAV_LOWER);                                   // off changes places with generica: nothing else gets loaded
    CHECK(m.view(true).sel == 5 && own.rows[4].user == &gen && own.rows[5].user == &off && !files_changed());
    m.nav(NAV_ENTER);                                   // on
    CHECK(files_changed() && m.view(true).sub == str(S_RESTART) && off.state == MOD_OFF);
    const std::vector<ListEntry> want = {{L"a.dll", true}, {L"b.dll", true}, {L"generica.dll", true}, {L"off.dll", true}, {L"altra.dll", true}};
    CHECK(list_read(own.ini) == want);
    // One that cannot run here: it is shown off and says why, and nothing switches it; its line in loader.ini stays.
    m.nav(NAV_DOWN);
    CHECK(m.view(true).sel == 6 && !m.view(true).rows[6].enabled && !m.view(true).rows[6].on);
    CHECK(m.view(true).warn == L"Non attiva: \u00E8 per un altro gioco" && m.view(true).desc == L"altra.dll  \u00B7  Non caricata");
    for (const Nav n : {NAV_ENTER, NAV_LEFT, NAV_RIGHT}) m.nav(n);
    CHECK(draw(m, 1920, 1080, (dir + L"unfit.png").c_str()) && click(m, HIT_ITEM, 6, PART_ROW));
    CHECK(!switch_file(6, false) && own.rows[6].value == 1 && list_read(own.ini) == want);
    m.nav(NAV_UP);
    CHECK(draw(m, 1920, 1080, (dir + L"loader.png").c_str()));
    themes(m, dir);
    CHECK(click(m, HIT_ITEM, 5, PART_RAISE) && own.rows[4].user == &off && m.view(true).sel == 4);
    CHECK(draw(m, 1920, 1080, nullptr) && click(m, HIT_ITEM, 4, PART_LOWER) && own.rows[5].user == &off);
    CHECK(!hit_find(HIT_ITEM, 2, PART_RAISE, &x, &y) && !hit_find(HIT_ITEM, 6, PART_LOWER, &x, &y));
    CHECK(draw(m, 1920, 1080, nullptr) && click(m, HIT_ITEM, 5, PART_ROW) && !files_changed());   // off again: as it was
    m.nav(NAV_UP);
    m.nav(NAV_RAISE);                                   // generica before b: both on, so the order counts
    CHECK(files_changed() && list_read(own.ini)[1].file == L"generica.dll");
    m.nav(NAV_DEFAULTS);
    CHECK(own.rows[2].value == 1 && own.rows[5].value == 0 && files_changed());   // defaults leave the files alone
    save_all();
    CHECK(ini_get(own.ini, "settings", "file_1").empty() && list_read(own.ini).size() == 5);

    // More rows than fit: the one selected is always there.
    for (int i = 0; i < 40; ++i) add(a, row(TRML_TOGGLE, ("many" + std::to_string(i)).c_str(), "Riga"));
    m.nav(NAV_BACK);
    m.nav(NAV_UP);
    m.nav(NAV_ENTER);
    CHECK(m.view(true).title == a.title);
    int most[2] = {};                                   // rows shown at once: with a description of the selected one, without
    for (int i = 0; i < 49; ++i) {
        CHECK(draw(m, 1280, 720, i == 30 ? (dir + L"long.png").c_str() : nullptr) &&
              hit_find(HIT_ITEM, m.view(true).sel, PART_ROW, &x, &y));
        int shown = 0;
        for (int k = 0; k < static_cast<int>(a.rows.size()); ++k) shown += hit_find(HIT_ITEM, k, PART_ROW, &x, &y);
        int& of = most[m.view(true).desc.empty()];
        of = std::max(of, shown);
        m.nav(NAV_DOWN);
    }
    CHECK(most[0] >= 20 && most[1] >= most[0] + 3);
    for (size_t i = 0; i < a.rows.size() && m.view(true).sel != static_cast<int>(a.rows.size()) - 1; ++i) m.nav(NAV_DOWN);
    CHECK(draw(m, 1920, 1080, (dir + L"long_end.png").c_str()));   // the last row: the list ends with it, at the end of the larger place
    CHECK(hit_find(HIT_ITEM, m.view(true).sel, PART_ROW, &x, &y) && std::abs(y - (1004 - 15)) < 1.5f);
    m.nav(NAV_MENU);
    CHECK(m.screen() == SCREEN_NONE);

    // A page's own key: none at first, chosen in the list; it opens the page from anywhere and closes it.
    TrmlMod& c = mods().emplace_back();
    c.id = "c";
    c.title = L"Terza";
    c.desc = L"Una terza mod";
    c.ini = dir + L"c.ini";
    c.state = MOD_LOADED;
    ini_set(c.ini, "settings", "page-key", "F7");
    load_page_key(c);
    CHECK(page_key(c) == 0);                            // (no page, no key)
    CHECK(add(c, row(TRML_TOGGLE, "one", "Uno")));
    ini_set(c.ini, "settings", "page-key", "rubbish");
    load_page_key(c);
    CHECK(page_key(a) == 0 && page_key(c) == 0 && page_key(own) == 0);
    m.open_by_key(0);
    m.open_by_key(VK_F6);
    m.nav(NAV_KEY);
    CHECK(m.screen() == SCREEN_NONE && !m.waiting());
    m.nav(NAV_MENU);                                    // a, c, the loader
    while (m.view(true).sel != 2) m.nav(NAV_DOWN);
    m.nav(NAV_KEY);
    CHECK(m.waiting() && m.view(true).hub[2].waiting);  // the loader's own page can have one too
    m.key('L' | TRML_CTRL);
    CHECK(page_key(own) == ('L' | TRML_CTRL) && m.view(true).hub[2].key == L"Ctrl+L" && m.view(true).hub[2].warn.empty());
    CHECK(draw(m, 1920, 1080, (dir + L"hub_loader.png").c_str()));
    save_all();
    CHECK(ini_get(own.ini, "settings", "page-key") == "Ctrl+L");
    m.close();
    m.open_by_key('L');
    CHECK(m.screen() == SCREEN_NONE);
    m.open_by_key('L' | TRML_CTRL);
    CHECK(m.view(true).title == say(own, own.title) && m.view(true).direct);
    m.nav(NAV_BACK);
    CHECK(m.screen() == SCREEN_NONE);
    m.nav(NAV_MENU);
    CHECK(m.view(true).sel == 2);
    m.nav(NAV_UNKEY);
    CHECK(page_key(own) == 0);
    save_all();
    load_page_key(own, VK_F11 | TRML_SHIFT);            // taken away: it stays so
    CHECK(page_key(own) == 0);
    ini_set(own.ini, "settings", "page-key", "");       // never chosen: the default
    load_page_key(own, VK_F11 | TRML_SHIFT);
    CHECK(page_key(own) == (VK_F11 | TRML_SHIFT));
    set_page_key(own, 0);
    m.nav(NAV_UP);
    CHECK(m.view(true).hub[1].name == c.title && m.view(true).hub[1].key.empty());
    m.nav(NAV_KEY);
    CHECK(m.waiting() && m.view(true).waiting && m.view(true).hub[1].waiting && !m.view(true).hub[0].waiting);
    CHECK(m.view(true).hub[1].key == str(S_PRESS_KEY) && m.view(true).hub[1].desc == str(S_KEY_ASK));
    CHECK(draw(m, 1920, 1080, (dir + L"hub_waiting.png").c_str()));
    m.nav(NAV_DOWN);                                    // (not now)
    m.key(VK_F6);
    CHECK(!m.waiting() && m.screen() == SCREEN_HUB && m.view(true).sel == 1 && page_key(c) == VK_F6 && page_key(a) == 0);
    CHECK(m.view(true).hub[1].key == L"F6" && m.view(true).hub[1].desc == c.desc && m.view(true).hub[1].warn.empty());
    m.nav(NAV_KEY);
    m.key(VK_ESCAPE);                                   // as it was
    CHECK(!m.waiting() && m.screen() == SCREEN_HUB && page_key(c) == VK_F6);
    m.nav(NAV_KEY);
    m.click({});
    CHECK(!m.waiting() && page_key(c) == VK_F6);
    m.nav(NAV_KEY);
    m.nav(NAV_UNKEY);                                   // (not while a key is awaited: there Delete is one like the others)
    CHECK(m.waiting() && page_key(c) == VK_F6);
    m.key(VK_DELETE);
    CHECK(page_key(c) == VK_DELETE && m.view(true).hub[1].bound);
    m.nav(NAV_UNKEY);
    CHECK(page_key(c) == 0 && m.view(true).hub[1].key.empty() && !m.view(true).hub[1].bound && m.screen() == SCREEN_HUB);
    m.nav(NAV_UNKEY);                                   // (there is none)
    CHECK(page_key(c) == 0 && m.view(true).sel == 1);
    m.nav(NAV_KEY);
    m.key(VK_F11);                                      // the menu's: it is said
    CHECK(!m.view(true).hub[1].warn.empty());
    CHECK(draw(m, 1920, 1080, (dir + L"hub_clash.png").c_str()));
    m.nav(NAV_KEY);
    m.key(VK_F6);
    m.nav(NAV_ENTER);
    CHECK(m.view(true).title == c.title && !m.view(true).direct && m.view(true).rows.size() == 1);   // (nothing of it on the page)
    m.nav(NAV_KEY);
    CHECK(!m.waiting());
    m.nav(NAV_BACK);
    set_page_key(a, VK_NEXT);
    CHECK(draw(m, 1920, 1080, (dir + L"hub_keys.png").c_str()));
    m.open_by_key(VK_NEXT);                             // from the list: back to the list
    CHECK(m.view(true).title == a.title && !m.view(true).direct);
    m.nav(NAV_BACK);
    CHECK(m.screen() == SCREEN_HUB && m.view(true).sel == 0);
    m.nav(NAV_BACK);
    m.open_by_key(VK_F6);                               // from the game: back to the game
    CHECK(m.view(true).title == c.title && m.view(true).direct && m.view(true).sel == 0);
    CHECK(draw(m, 1920, 1080, (dir + L"direct.png").c_str()) && click(m, HIT_NAV, NAV_BACK, PART_ROW) && m.screen() == SCREEN_NONE);
    m.open_by_key(VK_F6);
    m.open_by_key(VK_NEXT);                             // another page's
    CHECK(m.view(true).title == a.title && m.view(true).direct);
    m.open_by_key(VK_NEXT);                             // its own
    CHECK(m.screen() == SCREEN_NONE);
    set_page_key(a, VK_F6);                             // two with the same: the first one opens, any of them closes, and it is said
    m.open_by_key(VK_F6);
    CHECK(m.view(true).title == a.title);
    m.nav(NAV_MENU);
    m.nav(NAV_MENU);
    CHECK(!m.view(true).hub[0].warn.empty() && m.view(true).hub[1].warn.empty());   // (of the one selected)
    m.nav(NAV_DOWN);
    CHECK(!m.view(true).hub[1].warn.empty());
    m.nav(NAV_ENTER);
    CHECK(m.view(true).title == c.title);
    m.open_by_key(VK_F6);
    CHECK(m.screen() == SCREEN_NONE);
    save_all();
    CHECK(ini_get(c.ini, "settings", "page-key") == "F6");
    c.key = 0;                                          // the next start reads it again
    load_page_key(c);
    CHECK(page_key(c) == VK_F6);
    set_page_key(c, 0);
    save_all();
    CHECK(ini_get(c.ini, "settings", "page-key") == "none");
    set_page_key(c, VK_F6);
    m.nav(NAV_MENU);
    m.nav(NAV_DOWN);
    if (m.view(true).sel != 1) m.nav(NAV_UP);
    m.nav(NAV_KEY);                                     // it crashes while its key is awaited
    CHECK(m.waiting());
    c.state = MOD_FAILED;
    CHECK(page_key(c) == 0 && !m.view(true).waiting && !m.waiting());
    m.close();

    // The controller: each key has a button too, that the mod does not know of. What is shown is the one of what the player uses.
    c.state = MOD_LOADED;
    c.error.clear();
    set_page_key(a, 0);
    set_page_key(c, 0);
    save_all();
    m.device(NAMES_XBOX);
    m.nav(NAV_MENU);
    while (m.view(true).sel != 0) m.nav(NAV_DOWN);
    m.nav(NAV_KEY);
    CHECK(m.waiting() && m.view(true).hub[0].key == str(S_PAD_ASK) && m.view(true).hub[0].desc.find(L"B annulla") != std::wstring::npos);
    CHECK(draw(m, 1920, 1080, (dir + L"pad_hub_waiting.png").c_str()));
    m.button(PAD_B);                                    // as it was
    CHECK(!m.waiting() && page_pad(a) == 0 && !m.view(true).hub[0].bound);
    m.nav(NAV_KEY);
    m.button(PAD_BACK | PAD_Y);
    CHECK(page_pad(a) == (PAD_BACK | PAD_Y) && page_key(a) == 0 && m.view(true).hub[0].bound && m.view(true).hub[0].key == L"View + Y");
    CHECK(draw(m, 1920, 1080, (dir + L"pad_hub.png").c_str()));
    m.device(NAMES_SONY);
    CHECK(m.view(true).hub[0].key == L"Create + \u25B3" && draw(m, 1920, 1080, (dir + L"pad_hub_sony.png").c_str()));
    m.device(NAMES_NONE);
    CHECK(m.view(true).hub[0].key.empty() && !m.view(true).hub[0].bound);
    m.close();
    m.open_by_pad(0);
    m.open_by_pad(PAD_Y);
    CHECK(m.screen() == SCREEN_NONE);
    m.open_by_pad(PAD_BACK | PAD_Y);
    CHECK(m.view(true).title == a.title && m.view(true).direct);
    CHECK(best_pad(PAD_BACK | PAD_Y, PAD_Y, true) == 2 && best_pad(PAD_BACK | PAD_Y, PAD_Y, false) == -1);

    const int at = find_row(a, "key");
    while (m.view(true).sel != at) m.nav(NAV_DOWN);
    set_value(a, "key", 'K');
    m.device(NAMES_XBOX);
    CHECK(m.view(true).rows[at].value == str(S_NONE_KEY) && !m.view(true).rows[at].bound);
    m.nav(NAV_ENTER);
    CHECK(m.view(true).rows[at].value == str(S_PAD_ASK) && m.view(true).desc == L"Un pulsante o fino a tre insieme, poi rilascia. B annulla.");
    CHECK(draw(m, 1920, 1080, (dir + L"pad_waiting.png").c_str()));
    m.button(PAD_LB | PAD_RB | PAD_UP);
    CHECK(m.view(true).rows[at].value == L"LB + RB + \u2191" && value_of(a, "key") == 'K' && best_pad(PAD_LB | PAD_RB | PAD_UP, PAD_UP, false) == 3);
    CHECK(draw(m, 1920, 1080, (dir + L"pad_page.png").c_str()));
    CHECK(hit_find(HIT_NAV, NAV_UNPAD, PART_ROW, &x, &y) && !hit_find(HIT_NAV, NAV_DEFAULTS, PART_ROW, &x, &y));
    m.device(NAMES_SONY);
    CHECK(draw(m, 1920, 1080, (dir + L"pad_page_sony.png").c_str()));
    m.device(NAMES_NONE);
    CHECK(m.view(true).rows[at].value == L"K");
    m.device(NAMES_XBOX);
    m.nav(NAV_ENTER);
    m.button(PAD_BACK | PAD_Y);                         // the page's own: it is said
    CHECK(m.view(true).warn.find(str(S_PAD_CLASH)) == 0 && key_user(a, at).empty());
    m.nav(NAV_ENTER);
    m.key('J');                                         // a key all the same, if one is pressed
    CHECK(value_of(a, "key") == 'J' && a.rows[at].pad == (PAD_BACK | PAD_Y));
    save_all();
    CHECK(ini_get(a.ini, "settings", "pad-key") == "View+Y" && ini_get(a.ini, "settings", "pad-page-key") == "View+Y" && ini_get(a.ini, "settings", "key") == "J");
    CHECK(ini_get(a.ini, "settings", "pad-toggle").empty());
    m.nav(NAV_UNPAD);
    CHECK(!a.rows[at].pad && value_of(a, "key") == 'J' && m.screen() == SCREEN_PAGE);
    save_all();
    CHECK(ini_get(a.ini, "settings", "pad-key") == "none");

    // One that is there from the start: until the player says otherwise, and again with "defaults".
    default_pad(a, "key", PAD_LS | PAD_RS);
    CHECK(!a.rows[at].pad);                             // (taken away: it stays so)
    ini_set(a.ini, "settings", "pad-key", "");
    default_pad(a, "key", PAD_LS | PAD_RS);
    CHECK(a.rows[at].pad == (PAD_LS | PAD_RS));
    m.nav(NAV_UNPAD);
    m.nav(NAV_DEFAULTS);
    CHECK(a.rows[at].pad == (PAD_LS | PAD_RS) && value_of(a, "key") == 'K');
    ini_set(a.ini, "settings", "pad-key", "rubbish");
    default_pad(a, "key", PAD_LS);
    CHECK(a.rows[at].pad == PAD_LS);
    a.rows[at].pad_def = 0;
    m.device(NAMES_NONE);
    m.close();
    c.state = MOD_FAILED;

    page_in_page(dir);
    std::vector<uint32_t> p(32 * 32);
    CHECK(render_pointer(p.data(), 32) && p[33 * 2] != 0);
    return finish();
}
