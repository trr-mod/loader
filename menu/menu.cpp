#include "menu.h"

#include <algorithm>
#include <cmath>

#include "../core/files.h"
#include "../core/lang.h"
#include "../core/strings.h"

namespace trml {

namespace {

std::wstring count(Str s, int n) {   // "Loaded: %d"
    wchar_t b[128];
    swprintf(b, 128, str(s).c_str(), n);
    return b;
}

std::wstring after(const std::wstring& what, const std::wstring& more) {   // "Not running:" and why
    return what + (what.empty() || what.back() >= 0x3000 ? L"" : L" ") + more;
}

// The file and what became of it, its version and author; then, on a new line, what it says of itself.
std::wstring card(const TrmlMod& m) {
    const wchar_t* const dot = L"  \u00B7  ";
    std::wstring s = m.file + dot + str(m.state == MOD_LOADED ? S_MOD_LOADED : S_MOD_OFF);
    if (!m.version.empty()) s += dot + after(str(S_MOD_VERSION), m.version);
    if (!m.author.empty()) s += dot + after(str(S_MOD_AUTHOR), m.author);
    const std::wstring& about = say(m, m.about.empty() ? m.desc : m.about);
    if (!about.empty()) s += L"\n" + about;
    if (m.state == MOD_LOADED && m.kind != KIND_SDK) s += L"\n" + str(m.kind == KIND_MENU ? S_MOD_MENU : S_MOD_GENERIC);
    return s;
}

// Why a mod does not run, as loader.log has it in English: what is in brackets stays.
std::wstring reason(const TrmlMod& m) {
    const size_t cut = std::min(m.error.find(L" ("), m.error.size());
    const std::wstring head = m.error.substr(0, cut);
    std::wstring said = say(m, head);
    if (said == head && lang() != 0 && head.rfind(L"crashed", 0) == 0) said = str(S_CRASHED);
    return said + m.error.substr(cut);
}

}  // namespace

std::vector<int> Menu::hub_mods() const {
    std::vector<int> v;
    Hold h(model_lock());
    const auto& all = mods();
    for (size_t i = 1; i < all.size(); ++i)
        if (all[i].state == MOD_LOADED && !all[i].rows.empty()) v.push_back(static_cast<int>(i));
    if (!all.empty()) v.push_back(0);   // the loader's own page last
    return v;
}

void Menu::open_hub() {
    screen_ = SCREEN_HUB;
    waiting_ = direct_ = false;
    hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, static_cast<int>(hub_mods().size()) - 1));
}

void Menu::open_page(int m) {
    page_ = m;
    screen_ = SCREEN_PAGE;
    waiting_ = false;
    sel_ = -1;
    move(1);
    anchor_ = 0;
}

void Menu::open_by_key(int vk) {
    if (waiting_ || vk <= 0) return;
    const auto list = hub_mods();
    size_t i = 0;
    bool same;                           // the page that is open (asked first: two mods may have the same key)
    {
        Hold h(model_lock());
        same = screen_ == SCREEN_PAGE && page_key(mod()) == vk;
        while (i < list.size() && page_key(mods()[list[i]]) != vk) ++i;
    }
    if (same) {
        close();
    } else if (i < list.size()) {
        if (screen_ == SCREEN_NONE) direct_ = true;
        hub_sel_ = static_cast<int>(i);
        open_page(list[i]);
    }
}

void Menu::close() {
    screen_ = SCREEN_NONE;
    waiting_ = direct_ = false;
}

bool Menu::selectable(int i) {
    const auto& rows = mod().rows;
    return i >= 0 && i < static_cast<int>(rows.size()) && rows[i].kind != TRML_HEADING;
}

void Menu::move(int dir) {
    const int n = static_cast<int>(mod().rows.size());
    int i = sel_;
    for (int k = 0; k < n; ++k) {
        i = (i + dir + n) % n;
        if (selectable(i)) break;
    }
    sel_ = anchor_ = std::max(0, i);
}

void Menu::set(int row, double v) {
    if (!file(row)) change(mod(), row, v);
    else if (mod().rows[row].value != v) switch_file(row, v != 0);
}

void Menu::step(int dir) {
    if (!selectable(sel_)) return;
    Row r;
    {
        Hold h(model_lock());
        r = mod().rows[sel_];
    }
    if (!r.enabled) return;
    switch (r.kind) {
        case TRML_TOGGLE: set(sel_, dir == 0 ? (r.value != 0 ? 0 : 1) : dir > 0); break;
        case TRML_CHOICE: {
            const int n = static_cast<int>(r.options.size());
            set(sel_, (static_cast<int>(r.value) + (dir < 0 ? n - 1 : 1)) % n);
            break;
        }
        case TRML_SLIDER: set(sel_, r.value + dir * r.step); break;
        case TRML_KEY: if (dir == 0) waiting_ = true; break;
        case TRML_BUTTON: if (dir == 0) press(mod(), sel_); break;
        default: break;
    }
}

void Menu::key(int vk) {
    if (!waiting_) return;
    waiting_ = false;
    if (vk == VK_ESCAPE) return;
    if (screen_ == SCREEN_HUB) {
        set_page_key(mod(), vk);
        return;
    }
    // The menu itself must stay reachable.
    if (vk == VK_DELETE) vk = page_ == 0 ? static_cast<int>(mod().rows[sel_].def) : 0;
    set(sel_, vk);
}

void Menu::nav(Nav n) {
    if (waiting_) return;
    if (n == NAV_MENU) {
        if (screen_ == SCREEN_NONE) open_hub();
        else close();
        return;
    }
    if (screen_ == SCREEN_HUB) {
        const auto list = hub_mods();
        const int c = static_cast<int>(list.size());
        if (c == 0) { close(); return; }
        hub_sel_ = std::clamp(hub_sel_, 0, c - 1);
        if (n == NAV_UP) hub_sel_ = (hub_sel_ + c - 1) % c;
        else if (n == NAV_DOWN) hub_sel_ = (hub_sel_ + 1) % c;
        else if (n == NAV_ENTER || n == NAV_RIGHT) open_page(list[hub_sel_]);
        else if (n == NAV_KEY) {
            page_ = list[hub_sel_];
            waiting_ = true;
        } else if (n == NAV_UNKEY) set_page_key(mods()[list[hub_sel_]], 0);
        else if (n == NAV_BACK) close();
    } else if (screen_ == SCREEN_PAGE) {
        switch (n) {
            case NAV_UP: move(-1); break;
            case NAV_DOWN: move(1); break;
            case NAV_LEFT: step(-1); break;
            case NAV_RIGHT: step(1); break;
            case NAV_ENTER: step(0); break;
            case NAV_BACK:
                if (direct_) close();
                else open_hub();
                break;
            case NAV_RAISE:
            case NAV_LOWER: {
                const int dir = n == NAV_RAISE ? -1 : 1;
                if (selectable(sel_) && file(sel_) && move_file(sel_, dir)) anchor_ = sel_ += dir;
                break;
            }
            case NAV_DEFAULTS:
                for (int i = 0; i < static_cast<int>(mod().rows.size()); ++i)
                    if (!mod().rows[i].keep) set(i, mod().rows[i].def);
                break;
            default: break;
        }
    }
}

void Menu::hover(const Hit& h) {
    if (waiting_ || h.what != HIT_ITEM) return;
    if (screen_ == SCREEN_HUB) hub_sel_ = h.index;
    else if (screen_ == SCREEN_PAGE && selectable(h.index)) sel_ = h.index;   // (the list does not scroll under the mouse)
}

void Menu::click(const Hit& h) {
    if (waiting_) {
        waiting_ = false;
        return;
    }
    if (h.what == HIT_NAV) {
        nav(static_cast<Nav>(h.index));
        return;
    }
    if (h.what != HIT_ITEM) return;
    hover(h);
    if (screen_ == SCREEN_HUB) nav(NAV_ENTER);
    else if (selectable(h.index)) {
        if (h.part == PART_RAISE || h.part == PART_LOWER) {
            nav(h.part == PART_RAISE ? NAV_RAISE : NAV_LOWER);
            return;
        }
        const int kind = mod().rows[h.index].kind;
        if (kind == TRML_SLIDER) return;   // drag()
        step(kind == TRML_CHOICE && h.part == PART_LESS ? -1 : 0);
    }
}

void Menu::drag(int row, float frac) {
    if (screen_ != SCREEN_PAGE || !selectable(row) || mod().rows[row].kind != TRML_SLIDER) return;
    const Row& r = mod().rows[row];   // (its range never changes)
    set(row, r.lo + std::clamp(static_cast<double>(frac), 0.0, 1.0) * (r.hi - r.lo));
}

void Menu::wheel(int notches) {
    if (waiting_) return;
    if (screen_ == SCREEN_PAGE)
        anchor_ = std::clamp(anchor_ - 2 * notches, 0, std::max(0, static_cast<int>(mod().rows.size()) - 1));
    else if (screen_ == SCREEN_HUB)
        for (int i = std::abs(notches); i > 0; --i) nav(notches > 0 ? NAV_UP : NAV_DOWN);
}

View Menu::view(bool in_level) {
    // A mod that crashed while its page was open is gone from the menu.
    if (screen_ == SCREEN_PAGE) {
        bool gone;
        {
            Hold h(model_lock());
            gone = mod().state != MOD_LOADED;
        }
        if (gone) open_hub();
    }
    const bool restart = files_changed();
    View v;
    v.screen = screen_;
    v.lang = lang();
    v.in_level = in_level;
    if (screen_ == SCREEN_NONE) return v;
    if (screen_ == SCREEN_HUB) {
        const auto list = hub_mods();
        Hold h(model_lock());
        waiting_ = waiting_ && mod().state == MOD_LOADED;
        v.waiting = waiting_;
        v.eyebrow = L"TR MOD LOADER";
        v.title = str(S_MODS);
        v.sub = str(S_HUB_SUB);
        v.sel = hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, static_cast<int>(list.size()) - 1));
        for (int i : list) {
            const TrmlMod& m = mods()[i];
            HubItem it;
            it.name = say(m, m.title);
            it.desc = i == 0 && restart ? str(S_RESTART) : say(m, m.desc);
            it.accent = m.accent;
            it.gap = i == 0 && list.size() > 1;
            it.bound = page_key(m) > 0;
            it.waiting = waiting_ && i == page_;
            it.key = it.waiting ? str(S_PRESS_KEY) : key_name(page_key(m));
            if (it.waiting) {
                it.desc = str(S_KEY_ASK);
            } else if (static_cast<int>(v.hub.size()) == v.sel) {
                const std::wstring other = key_user(m, -1);
                if (!other.empty()) it.warn = after(str(S_KEY_CLASH), other);
            }
            if (i) {
                it.status = m.version;
            } else {
                int ok = 0, bad = 0;
                for (size_t k = 1; k < mods().size(); ++k) {
                    ok += mods()[k].state == MOD_LOADED && mods()[k].kind != KIND_MENU;
                    bad += mods()[k].state == MOD_FAILED;
                }
                it.status = count(S_N_LOADED, ok);
                if (bad) it.status += L"  \u00B7  " + count(S_N_FAILED, bad);
            }
            v.hub.push_back(std::move(it));
        }
        return v;
    }
    Hold h(model_lock());
    const TrmlMod& m = mod();
    v.accent = m.accent;
    v.eyebrow = L"TR MOD LOADER";
    v.title = say(m, m.title);
    v.sub = page_ == 0 && restart ? str(S_RESTART) : say(m, m.desc);
    v.sel = sel_;
    v.anchor = anchor_;
    v.waiting = waiting_;
    v.direct = direct_;
    for (size_t i = 0; i < m.rows.size(); ++i) {
        const Row& r = m.rows[i];
        RowView rv;
        rv.kind = r.kind;
        rv.label = say(m, r.label);
        if (page_ == 0 && r.user) {
            const auto& of = *static_cast<const TrmlMod*>(r.user);
            if (!of.name.empty()) rv.label = say(of, of.name);
        }
        rv.enabled = r.enabled;
        rv.on = r.value != 0 && !(page_ == 0 && r.user && !r.enabled);   // (an unfit mod is off, whatever loader.ini wants)
        rv.movable = page_ == 0 && r.user;
        if (r.kind != TRML_HEADING) rv.value = value_text(m, r);
        if (r.kind == TRML_SLIDER) rv.frac = static_cast<float>((r.value - r.lo) / (r.hi - r.lo));
        if (waiting_ && static_cast<int>(i) == sel_) {
            rv.waiting = true;
            rv.value = str(S_PRESS_KEY);
        }
        v.rows.push_back(std::move(rv));
    }
    if (sel_ >= 0 && sel_ < static_cast<int>(m.rows.size())) {
        const Row& r = m.rows[sel_];
        v.desc = waiting_ ? str(S_KEY_HELP) : say(m, r.desc);
        if (!waiting_) {
            const std::wstring other = key_user(m, sel_);
            if (!other.empty()) v.warn = after(str(S_KEY_CLASH), other);
        }
        // The loader's page: the mod this row switches.
        if (page_ == 0 && r.user) {
            const auto& of = *static_cast<const TrmlMod*>(r.user);
            v.desc = card(of);
            if (!of.error.empty()) v.warn = after(str(S_MOD_FAILED), reason(of));
        }
    }
    return v;
}

}  // namespace trml
