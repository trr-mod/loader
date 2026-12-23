#include "mods.h"

#include <vector>

#include "files.h"
#include "game.h"
#include "hooks.h"
#include "lang.h"
#include "model.h"
#include "strings.h"
#include "views.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace trml {

namespace {

// ---- what a mod may call ----

void host_log(TrmlMod* m, const char* text) { log("[%s] %s", m->id.c_str(), text ? text : ""); }

int host_page(TrmlMod* m, const char* title, const char* desc, int32_t accent) {
    if (!m->describing) return 0;
    if (title && *title) m->title = wide(title);
    m->desc = wide(desc);
    m->accent = accent >= TRML_GOLD && accent <= TRML_CRIMSON ? accent : TRML_GOLD;
    return 1;
}

int host_row(TrmlMod* m, const TrmlRow* r) {
    std::string why = "rows can only be added during trml_mod_init";
    if (r && m->describing && add_row(*m, *r, &why)) return 1;
    log("mod '%s': row '%s' refused: %s", m->id.c_str(), r && r->id ? r->id : "?", why.c_str());
    return 0;
}

double host_get(TrmlMod* m, const char* id) { return value_of(*m, id); }
int host_set(TrmlMod* m, const char* id, double v) { return set_value(*m, id, v); }
int host_set_text(TrmlMod* m, const char* id, const char* t) { return set_text(*m, id, t); }
int host_set_enabled(TrmlMod* m, const char* id, int on) { return set_enabled(*m, id, on != 0); }

int host_on_tick(TrmlMod* m, TrmlTickFn fn, void* user) {
    if (!m->describing) return 0;
    m->tick = fn;
    m->tick_user = user;
    return 1;
}

int host_in_level() { return game::in_level(); }
uint32_t host_game() { return game::which->bit; }
uint8_t* host_base() { return game::base; }
const char* host_language() { return language(lang()).code; }
const char* host_text(TrmlMod* m, const char* en) { return en ? say_utf8(*m, en) : ""; }

int host_view(TrmlMod* m, const TrmlView* v) {
    const char* why = "views can only be added during trml_mod_init";
    if (v && m->describing && views::add(*m, *v, &why)) return 1;
    log("mod '%s': view '%s' refused: %s", m->id.c_str(), v && v->id ? v->id : "?", why);
    return 0;
}
int host_show(TrmlMod* m, const char* id, int on) { return views::show(*m, id, on != 0); }
int host_value_text(TrmlMod* m, const char* id, char* out, int size) {
    if (!out || size <= 0) return 0;
    std::string s;
    int row;
    {
        Hold h(model_lock());
        row = find_row(*m, id);
        if (row >= 0) s = utf8(value_text(*m, m->rows[row]));
    }
    snprintf(out, static_cast<size_t>(size), "%s", s.c_str());
    return row >= 0;
}

int host_hook(TrmlMod* m, uint32_t rva, const uint8_t* expect, int32_t size, const void* fn, void** original) {
    if (m->describing && expect && size > 0 && fn && original &&
        patch_entry(game::base + rva, expect, static_cast<size_t>(size), fn, original))
        return 1;
    log("mod '%s': hook at +0x%X refused", m->id.c_str(), rva);
    return 0;
}

const TrmlHost kHost = {sizeof(TrmlHost), TRML_API,      host_log,    host_page,     host_row,  host_get,  host_set,
                        host_set_text,    host_set_enabled, host_on_tick, host_in_level, host_game, host_base, host_language,
                        host_view,        host_show,     host_value_text, host_hook,  host_text};

// ---- starting one ----

struct Start {
    TrmlModInfoFn info;
    TrmlModInitFn init;
    TrmlMod* mod;
    const TrmlModInfo* got;
    int ok;
};
void call_info(void* p) { auto* s = static_cast<Start*>(p); s->got = s->info(); }
void call_init(void* p) { auto* s = static_cast<Start*>(p); s->ok = s->init(&kHost, s->mod); }

// "" when it runs, else why not.
std::string start_mod(TrmlMod& m, HMODULE dll, const std::wstring& folder) {
    Start s = {reinterpret_cast<TrmlModInfoFn>(reinterpret_cast<void*>(GetProcAddress(dll, "trml_mod_info"))),
               reinterpret_cast<TrmlModInitFn>(reinterpret_cast<void*>(GetProcAddress(dll, "trml_mod_init"))), &m, nullptr, 0};
    if (!s.info || !s.init) return "one of its two exports is missing";
    unsigned long code = 0;
    if (!guarded(call_info, &s, &code) || !s.got || s.got->size < sizeof(TrmlModInfo)) return "its description is broken";
    const TrmlModInfo& i = *s.got;
    if (i.api > TRML_API) return "it needs a newer version of the loader";
    if (!(i.games & game::which->bit)) return "it is for another game";
    if (!valid_id(i.id) || !i.name || std::string(i.id) == "loader") return "its description is broken";
    for (const TrmlMod& o : mods())
        if (&o != &m && o.id == i.id) return "a mod with the same id is already there (" + utf8(o.file) + ")";
    m.id = i.id;
    m.name = m.title = wide(i.name);
    m.version = wide(i.version);
    m.author = wide(i.author);
    m.ini = folder + wide(i.id) + L".ini";
    m.describing = true;
    const bool ran = guarded(call_init, &s, &code);
    m.describing = false;
    if (!ran) {
        char b[64];
        snprintf(b, sizeof b, "crashed at its start (code %08lX)", code);
        return b;
    }
    return s.ok ? "" : "it says it cannot run (see loader.log)";
}

// What a file says of itself in its properties; it is not run for this.
std::wstring file_description(const std::wstring& path) {
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
    std::vector<BYTE> data(size);
    if (!size || !GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return {};
    WORD* lang = nullptr;
    wchar_t* text = nullptr;
    UINT n = 0;
    if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&lang), &n) || n < 4) return {};
    wchar_t what[64];
    swprintf(what, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", lang[0], lang[1]);
    if (!VerQueryValueW(data.data(), what, reinterpret_cast<void**>(&text), &n) || !n) return {};
    return text;
}

// The loader's page is a mod's page like the others.
void own_settings() {
    TrmlMod& me = mods()[0];
    std::string why;
    auto add = [&](TrmlRow r) {
        r.size = sizeof r;
        if (!add_row(me, r, &why)) log("loader: row %s: %s", r.id ? r.id : "?", why.c_str());
    };
    const std::string label[] = {utf8(kEnglish[S_MENU_KEY]), utf8(kEnglish[S_PAD]), utf8(kEnglish[S_LANGUAGE])};
    const std::string desc[] = {utf8(kEnglish[S_MENU_KEY_DESC]), utf8(kEnglish[S_PAD_DESC]), utf8(kEnglish[S_LANGUAGE_DESC])};
    TrmlRow r = {};
    r.kind = TRML_KEY;
    r.id = "menu_key";
    r.label = label[0].c_str();
    r.desc = desc[0].c_str();
    r.value = VK_F11;
    add(r);
    r.kind = TRML_TOGGLE;
    r.id = "pad";
    r.label = label[1].c_str();
    r.desc = desc[1].c_str();
    r.value = 1;
    add(r);
    std::vector<std::string> names = {utf8(kEnglish[S_LANG_AUTO])};
    for (int l : lang_choices()) names.push_back(utf8(language(l).name));
    std::vector<const char*> langs;
    for (const std::string& n : names) langs.push_back(n.c_str());
    r.kind = TRML_CHOICE;
    r.id = "language";
    r.label = label[2].c_str();
    r.desc = desc[2].c_str();
    r.options = langs.data();
    r.option_count = static_cast<int32_t>(langs.size());
    r.value = 0;
    add(r);
    // A menu nobody can open would be no use.
    if (value_of(me, "menu_key") == 0) set_value(me, "menu_key", VK_F11);
}

}  // namespace

bool start_mods(const TrmlBoot& boot) {
    const std::wstring dir = boot.dir, folder = dir + L"\\mods\\", ini = dir + L"\\loader.ini";
    TrmlMod& own = mods().emplace_back();
    own.id = "loader";
    own.title = kEnglish[S_SETTINGS];
    own.desc = kEnglish[S_SETTINGS_DESC];
    load_words(own, reinterpret_cast<HMODULE>(&__ImageBase));
    own.ini = ini;
    own.state = MOD_LOADED;
    own_settings();
    lang_refresh(game::language());

    TrmlMenuStartFn menu = nullptr;
    TrmlMod* menu_mod = nullptr;
    for (int i = 0; i < boot.count; ++i) {
        const TrmlBootFile& f = boot.files[i];
        TrmlMod& m = mods().emplace_back();
        m.file = f.file;
        m.wanted = f.on != 0;
        if (f.missing) {
            m.state = MOD_MISSING;
            continue;
        }
        m.about = file_description(folder + m.file);
        // (one that is off is only read, for what it says of itself)
        HMODULE data = f.dll ? nullptr : LoadLibraryExW((folder + m.file).c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
        load_words(m, f.dll ? f.dll : data);
        if (data) FreeLibrary(data);
        if (!f.on) continue;
        if (!f.dll) {
            fail(m, "Windows cannot load the file (error " + std::to_string(f.error) + ")");
            continue;
        }
        if (FARPROC start = GetProcAddress(f.dll, "trml_menu_start")) {
            m.kind = KIND_MENU;
            m.state = MOD_LOADED;
            if (!menu) {
                menu = reinterpret_cast<TrmlMenuStartFn>(reinterpret_cast<void*>(start));
                menu_mod = &m;
            }
            continue;
        }
        if (!GetProcAddress(f.dll, "trml_mod_info") && !GetProcAddress(f.dll, "trml_mod_init")) {
            m.kind = KIND_GENERIC;
            m.state = MOD_LOADED;
            continue;
        }
        const std::string why = start_mod(m, f.dll, folder);
        if (!why.empty()) {
            fail(m, why);
            continue;
        }
        m.state = MOD_LOADED;
        log("mod '%s' %s (%s): running, %zu rows", m.id.c_str(), utf8(m.version).c_str(), utf8(m.file).c_str(), m.rows.size());
    }
    files_add_rows();
    views::start();
    if (menu && menu(TRML_VERSION, reinterpret_cast<HMODULE>(&__ImageBase))) return true;
    if (menu) fail(*menu_mod, "it belongs to another version of the loader");
    log("no menu: the mods are set in their files, mods\\<id>.ini");
    for (size_t i = 1; i < mods().size(); ++i)
        if (mods()[i].state == MOD_LOADED && mods()[i].kind == KIND_SDK) write_missing(mods()[i]);
    return false;
}

}  // namespace trml
