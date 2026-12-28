#include "model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>

#include "lang.h"
#include "strings.h"

namespace trml {

namespace {

struct Event {
    TrmlMod* mod;
    int row;
    bool press;
    double value;
};
std::vector<Event> g_events;   // behind the model lock

// In the mod's settings file (none is an id a mod could give a row): the key of its page; before the id of a key, its button on the controller.
constexpr char PAGE_KEY[] = "page-key", PAD[] = "pad-";

std::string number(double v) {
    char b[40];
    snprintf(b, sizeof b, "%.10g", v);
    return b;
}

std::string stored_key(int vk) {
    const std::string k = key_id(vk);
    return k.empty() ? "none" : k;
}
std::string stored_pad(unsigned chord) { return chord ? pad_id(chord) : "none"; }
std::string stored(const Row& r) { return r.kind == TRML_KEY ? stored_key(static_cast<int>(r.value)) : number(r.value); }

bool has_value(int kind) { return kind == TRML_TOGGLE || kind == TRML_CHOICE || kind == TRML_SLIDER || kind == TRML_KEY; }

// The button that was saved as `id`, else def.
unsigned read_saved_pad(const TrmlMod& m, const std::string& id, unsigned def) {
    const std::string s = m.ini.empty() ? "" : ini_get(m.ini, "settings", (PAD + id).c_str());
    const int chord = s.empty() ? static_cast<int>(def) : pad_parse(s);   // ("none": the player took it away)
    if (chord < 0) log("%s: setting %s%s = '%s' is not understood; the default is used", m.id.c_str(), PAD, id.c_str(), s.c_str());
    return chord < 0 ? def : static_cast<unsigned>(chord);
}

void read_saved(const TrmlMod& m, Row& r) {
    if (r.session || !has_value(r.kind) || m.ini.empty()) return;
    const std::string s = ini_get(m.ini, "settings", r.id.c_str());
    if (s.empty()) return;
    double v = 0;
    bool ok;
    if (r.kind == TRML_KEY) {
        const int vk = key_parse(s);
        ok = vk >= 0;
        v = vk;
    } else {
        char* end = nullptr;
        v = strtod(s.c_str(), &end);
        ok = end != s.c_str() && *end == 0 && std::isfinite(v);
    }
    if (ok) r.value = r.saved = normalise(r, v);
    else log("%s: setting %s = '%s' is not understood; the default is used", m.id.c_str(), r.id.c_str(), s.c_str());
}

struct Call {
    TrmlMod* mod;
    TrmlChangeFn change;
    TrmlPressFn press;
    TrmlTickFn tick;
    void* user;
    const char* id;
    double value;
    int phase;
};
void run_call(void* p) {
    const Call& c = *static_cast<Call*>(p);
    if (c.change) c.change(c.user, c.id, c.value);
    if (c.press) c.press(c.user, c.id);
    if (c.tick) c.tick(c.user, c.phase);
}
void safely(Call& c, const char* what) {
    unsigned long code = 0;
    if (guarded(run_call, &c, &code)) return;
    char b[160];
    snprintf(b, sizeof b, "crashed in %s%s%s (code %08lX)", what, c.id ? " " : "", c.id ? c.id : "", code);
    fail(*c.mod, b);
}

}  // namespace

Lock& model_lock() {
    static Lock l;
    return l;
}
std::deque<TrmlMod>& mods() {
    static std::deque<TrmlMod> m;
    return m;
}

bool valid_id(const char* s) {
    if (!s || !*s || strlen(s) > 40) return false;
    for (; *s; ++s)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_')) return false;
    return true;
}

double normalise(const Row& r, double v) {
    if (!std::isfinite(v)) return r.def;
    switch (r.kind) {
        case TRML_TOGGLE: return v != 0 ? 1 : 0;
        case TRML_CHOICE: return std::clamp(std::round(v), 0.0, static_cast<double>(r.options.size()) - 1);
        case TRML_KEY: return key_valid(static_cast<int>(std::clamp(std::round(v), 0.0, 2047.0)));
        case TRML_SLIDER: {
            v = std::clamp(v, r.lo, r.hi);
            const double n = r.lo + std::round((v - r.lo) / r.step) * r.step;
            return std::clamp(std::round(n * 1e9) / 1e9, r.lo, r.hi);   // (0.1 + 0.2 stays 0.3)
        }
        default: return 0;
    }
}

int find_row(const TrmlMod& m, const char* id) {
    if (id)
        for (size_t i = 0; i < m.rows.size(); ++i)
            if (m.rows[i].kind != TRML_HEADING && m.rows[i].id == id) return static_cast<int>(i);
    return -1;
}

bool add_row(TrmlMod& m, const TrmlRow& in, std::string* why) {
    auto refuse = [&](const char* w) {
        *why = w;
        return false;
    };
    if (in.size < sizeof(TrmlRow)) return refuse("its size field is not set");
    if (in.kind < TRML_TOGGLE || in.kind > TRML_PAGE) return refuse("this loader does not know its kind");
    if (!in.label || !*in.label) return refuse("it has no label");
    Row r;
    r.kind = in.kind;
    r.label = wide(in.label);
    if (r.kind != TRML_HEADING) {
        if (!valid_id(in.id)) return refuse("its id may only have a-z, 0-9 and _");
        if (find_row(m, in.id) >= 0) return refuse("the mod already has a row with this id");
        r.id = in.id;
    }
    if (in.flags & TRML_ON_PAGE) {
        if (r.kind == TRML_PAGE) return refuse("a page cannot be inside another one");
        for (r.page = static_cast<int>(m.rows.size()) - 1; r.page >= 0 && m.rows[r.page].kind != TRML_PAGE;) --r.page;
        if (r.page < 0) return refuse("there is no page before it");
    }
    r.session = (in.flags & TRML_SESSION) != 0;
    r.desc = wide(in.desc);
    r.unit = wide(in.unit);
    r.on_change = in.on_change;
    r.on_press = in.on_press;
    r.user = in.user;
    if (r.kind == TRML_CHOICE) {
        if (!in.options || in.option_count < 1) return refuse("a choice needs options");
        for (int i = 0; i < in.option_count; ++i) r.options.push_back(wide(in.options[i]));
    }
    if (r.kind == TRML_SLIDER) {
        if (!std::isfinite(in.lo) || !std::isfinite(in.hi) || !(in.lo < in.hi)) return refuse("a slider needs lo < hi");
        r.lo = in.lo;
        r.hi = in.hi;
        r.step = in.step > 0 && in.step <= in.hi - in.lo ? in.step : (in.hi - in.lo) / 100;
        r.decimals = std::clamp(static_cast<int>(in.decimals), 0, 6);
    }
    r.def = std::isfinite(in.value) ? in.value : 0;
    r.def = r.value = r.saved = normalise(r, r.def);
    read_saved(m, r);
    if (r.kind == TRML_KEY && !r.session) r.pad = r.pad_saved = read_saved_pad(m, r.id, 0);
    Hold h(model_lock());
    m.rows.push_back(std::move(r));
    return true;
}

void load_page_key(TrmlMod& m, int def) {
    if (m.rows.empty()) return;          // (no page)
    const std::string s = ini_get(m.ini, "settings", PAGE_KEY);
    const int key = s.empty() ? def : key_parse(s);   // ("none": the player took it away)
    if (key < 0) log("%s: setting %s = '%s' is not understood; the default is used", m.id.c_str(), PAGE_KEY, s.c_str());
    const unsigned chord = read_saved_pad(m, PAGE_KEY, 0);
    Hold h(model_lock());
    m.key = m.key_saved = key < 0 ? def : key;
    m.pad = m.pad_saved = chord;
}

int page_key(const TrmlMod& m) { return m.state == MOD_LOADED ? m.key : 0; }

void set_page_key(TrmlMod& m, int key) {
    Hold h(model_lock());
    m.key = key_valid(key);
}

unsigned page_pad(const TrmlMod& m) { return m.state == MOD_LOADED ? m.pad : 0; }

void set_page_pad(TrmlMod& m, unsigned chord) {
    Hold h(model_lock());
    m.pad = pad_valid(chord);
}

void default_pad(TrmlMod& m, const char* id, unsigned chord) {
    const int i = find_row(m, id);
    if (i < 0 || m.rows[i].kind != TRML_KEY) return;
    const unsigned now = read_saved_pad(m, id, chord);
    Hold h(model_lock());
    m.rows[i].pad_def = chord;
    m.rows[i].pad = m.rows[i].pad_saved = now;
}

void change_pad(TrmlMod& m, int row, unsigned chord) {
    Hold h(model_lock());
    if (row < 0 || row >= static_cast<int>(m.rows.size())) return;
    Row& r = m.rows[row];
    if (r.kind == TRML_KEY && r.enabled) r.pad = pad_valid(chord);
}

unsigned menu_pad() {
    if (mods().empty()) return 0;
    const int i = find_row(mods()[0], "menu_key");
    return i < 0 ? 0 : mods()[0].rows[i].pad;
}

int best_pad(unsigned held, unsigned fresh, bool menu) {
    int best = menu ? pad_rank(menu_pad(), held, fresh) : -1;
    for (const TrmlMod& m : mods()) {
        if (m.state != MOD_LOADED) continue;
        if (menu) best = std::max(best, pad_rank(m.pad, held, fresh));
        if (&m == &mods()[0]) continue;
        for (const Row& r : m.rows)
            if (r.kind == TRML_KEY) best = std::max(best, pad_rank(r.pad, held, fresh));
    }
    return best;
}

int best_rank(int vk, int held, bool menu) {
    int best = -1;
    for (const TrmlMod& m : mods()) {
        if (m.state != MOD_LOADED) continue;
        if (menu) best = std::max(best, key_rank(m.key, vk, held));
        if (&m == &mods()[0] && !menu) continue;
        for (const Row& r : m.rows)
            if (r.kind == TRML_KEY) best = std::max(best, key_rank(static_cast<int>(r.value), vk, held));
    }
    return best;
}

double value_of(TrmlMod& m, const char* id) {
    Hold h(model_lock());
    const int i = find_row(m, id);
    return i < 0 ? 0.0 : m.rows[i].value;
}

bool set_value(TrmlMod& m, const char* id, double v) {
    Hold h(model_lock());
    const int i = find_row(m, id);
    if (i < 0 || !has_value(m.rows[i].kind)) return false;
    m.rows[i].value = normalise(m.rows[i], v);
    return true;
}

bool set_text(TrmlMod& m, const char* id, const char* text) {
    const std::wstring w = wide(text);
    Hold h(model_lock());
    const int i = find_row(m, id);
    if (i < 0 || m.rows[i].kind != TRML_INFO) return false;
    m.rows[i].unit = w;
    return true;
}

bool set_desc(TrmlMod& m, const char* id, const char* desc) {
    std::wstring w = wide(desc);
    Hold h(model_lock());
    if (id && !*id) {                                   // the page's own
        m.desc = std::move(w);
        return true;
    }
    const int i = find_row(m, id);
    if (i < 0) return false;
    m.rows[i].desc = std::move(w);
    return true;
}

bool set_enabled(TrmlMod& m, const char* id, bool on) {
    Hold h(model_lock());
    const int i = find_row(m, id);
    if (i < 0) return false;
    m.rows[i].enabled = on;
    return true;
}

void change(TrmlMod& m, int row, double v) {
    Hold h(model_lock());
    if (row < 0 || row >= static_cast<int>(m.rows.size())) return;
    Row& r = m.rows[row];
    if (!has_value(r.kind) || !r.enabled) return;
    v = normalise(r, v);
    if (v == r.value) return;
    r.value = v;
    if (!r.on_change) return;
    // A slider being dragged: only its last value counts. (Not past a button press, which may depend on it.)
    if (!g_events.empty() && g_events.back().mod == &m && g_events.back().row == row && !g_events.back().press)
        g_events.back().value = v;
    else g_events.push_back({&m, row, false, v});
}

void press(TrmlMod& m, int row) {
    Hold h(model_lock());
    if (row < 0 || row >= static_cast<int>(m.rows.size())) return;
    const Row& r = m.rows[row];
    if (r.on_press && r.enabled && g_events.size() < 256) g_events.push_back({&m, row, true, 0});
}

void flush_events() {
    static bool busy = false;   // game thread only: a callback may bring the game to poll its input again
    if (busy) return;
    std::vector<Event> now;
    {
        Hold h(model_lock());
        if (g_events.empty()) return;
        now.swap(g_events);
    }
    busy = true;
    for (const Event& e : now) {
        if (e.mod->state != MOD_LOADED) continue;
        const Row& r = e.mod->rows[e.row];   // (callbacks and ids never change after init)
        Call c = {e.mod, e.press ? nullptr : r.on_change, e.press ? r.on_press : nullptr, nullptr, r.user, r.id.c_str(), e.value, 0};
        safely(c, "the callback of");
    }
    busy = false;
}

void run_ticks(int phase) {
    for (TrmlMod& m : mods()) {
        if (m.state != MOD_LOADED || !m.tick) continue;
        Call c = {&m, nullptr, nullptr, m.tick, m.tick_user, nullptr, 0, phase};
        safely(c, "its tick");
    }
}

void fail(TrmlMod& m, const std::string& why) {
    {
        Hold h(model_lock());
        m.state = MOD_FAILED;
        m.error = wide(why.c_str());
    }
    log("mod '%s': %s; switched off for this session", m.id.empty() ? utf8(m.file).c_str() : m.id.c_str(), why.c_str());
}

void save_all() {
    struct Item { std::wstring ini; std::string id, value; std::function<void()> undo; };   // undo: it is still to be saved
    std::vector<Item> todo;
    {
        Hold h(model_lock());
        for (TrmlMod& m : mods()) {
            if (m.ini.empty()) continue;
            for (Row& r : m.rows) {
                if (r.pad != r.pad_saved && !r.session) {
                    todo.push_back({m.ini, PAD + r.id, stored_pad(r.pad), [&r, was = r.pad_saved] { r.pad_saved = was; }});
                    r.pad_saved = r.pad;
                }
                if (r.session || !has_value(r.kind) || r.value == r.saved) continue;
                todo.push_back({m.ini, r.id, stored(r), [&r, was = r.saved] { r.saved = was; }});
                r.saved = r.value;
            }
            if (m.key != m.key_saved) todo.push_back({m.ini, PAGE_KEY, stored_key(m.key), [&m, was = m.key_saved] { m.key_saved = was; }});
            if (m.pad != m.pad_saved) todo.push_back({m.ini, std::string(PAD) + PAGE_KEY, stored_pad(m.pad), [&m, was = m.pad_saved] { m.pad_saved = was; }});
            m.key_saved = m.key;
            m.pad_saved = m.pad;
        }
    }
    static bool failing = false;         // (said once, not at every try)
    bool failed = false;
    for (const Item& t : todo) {
        if (ini_set(t.ini, "settings", t.id.c_str(), t.value)) continue;
        if (!failing && !failed) log("settings: %s could not be written (%lu); tried again later", utf8(t.ini).c_str(), GetLastError());
        failed = true;
        Hold h(model_lock());
        t.undo();
    }
    if (!todo.empty()) failing = failed;
}

void write_missing(TrmlMod& m) {
    {
        Hold h(model_lock());
        for (Row& r : m.rows) {
            if (!r.session && has_value(r.kind) && ini_get(m.ini, "settings", r.id.c_str()).empty())
                r.saved = std::nan("");   // (unlike any value: save_all writes it)
            if (!r.session && r.kind == TRML_KEY && ini_get(m.ini, "settings", (PAD + r.id).c_str()).empty()) r.pad_saved = ~0u;
        }
    }
    save_all();
}

std::wstring value_text(const TrmlMod& m, const Row& r) {
    switch (r.kind) {
        case TRML_TOGGLE: return str(r.value != 0 ? S_ON : S_OFF);
        case TRML_CHOICE: return say(m, r.options[static_cast<size_t>(r.value)]);
        case TRML_KEY: return r.value > 0 ? key_name(static_cast<int>(r.value)) : str(S_NONE_KEY);
        case TRML_SLIDER: {
            wchar_t b[64];
            swprintf(b, 64, L"%.*f", r.decimals, r.value);
            return std::wstring(b) + say(m, r.unit);
        }
        default: return say(m, r.unit);
    }
}

std::wstring key_user(const TrmlMod& m, int row, bool pad) {
    if (row >= 0 && m.rows[row].kind != TRML_KEY) return {};
    const auto key_of = [pad](const Row& r) { return pad ? static_cast<double>(r.pad) : r.value; };
    const auto page_of = [pad](const TrmlMod& o) { return static_cast<double>(pad ? o.pad : static_cast<unsigned>(o.key)); };
    const double vk = row >= 0 ? key_of(m.rows[row]) : m.state == MOD_LOADED ? page_of(m) : 0;
    if (vk <= 0) return {};
    for (const TrmlMod& o : mods()) {
        if (o.state != MOD_LOADED) continue;
        for (size_t i = 0; i < o.rows.size(); ++i)
            if (o.rows[i].kind == TRML_KEY && key_of(o.rows[i]) == vk && !(&o == &m && static_cast<int>(i) == row))
                return say(o, o.title) + L" \u203A " + say(o, o.rows[i].label);
        if (page_of(o) == vk && !(&o == &m && row < 0)) return say(o, o.title) + L" \u203A " + str(S_PAGE_KEY);
    }
    return {};
}

}  // namespace trml
