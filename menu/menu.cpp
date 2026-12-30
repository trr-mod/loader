#include "menu.h"

#include <algorithm>
#include <cmath>
#include <utility>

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

void Menu::open_page(int m, int sub) {
    page_ = m;
    sub_ = sub;
    screen_ = SCREEN_PAGE;
    waiting_ = false;
    sel_ = -1;
    move(1);
    anchor_ = 0;
}

void Menu::leave_sub() {
    sel_ = std::exchange(sub_, -1);
    const auto list = shown();
    anchor_ = static_cast<int>(std::find(list.begin(), list.end(), sel_) - list.begin());
}

std::vector<int> Menu::shown() {
    std::vector<int> v;
    const auto& rows = mod().rows;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].page == sub_) v.push_back(static_cast<int>(i));
    return v;
}

void Menu::open_by_key(int vk) {
    if (vk > 0) open_direct([vk](const TrmlMod& m) { return page_key(m) == vk; });
}
void Menu::open_by_pad(unsigned chord) {
    if (chord) open_direct([chord](const TrmlMod& m) { return page_pad(m) == chord; });
}

template <class F> void Menu::open_direct(F is_its) {
    if (waiting_) return;
    const auto list = hub_mods();
    size_t i = 0;
    bool same;                           // the page that is open (asked first: two mods may have the same key)
    {
        Hold h(model_lock());
        same = screen_ == SCREEN_PAGE && is_its(mod());
        while (i < list.size() && !is_its(mods()[list[i]])) ++i;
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
    const auto list = shown();
    const int n = static_cast<int>(list.size());
    int i = static_cast<int>(std::find(list.begin(), list.end(), sel_) - list.begin());
    if (i == n) i = dir > 0 ? -1 : 0;    // (none is selected yet)
    for (int k = 0; k < n; ++k) {
        i = (i + dir + n) % n;
        if (selectable(list[i])) break;
    }
    anchor_ = std::max(0, i);
    sel_ = n ? list[anchor_] : -1;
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
        case TRML_PAGE: if (dir >= 0) open_page(page_, sel_); break;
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

void Menu::button(unsigned chord) {
    if (!waiting_) return;
    waiting_ = false;
    if (chord == PAD_B || !pad_valid(chord)) return;   // (B is back everywhere)
    if (screen_ == SCREEN_HUB) set_page_pad(mod(), chord);
    else change_pad(mod(), sel_, chord);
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
        else if (n == NAV_UNPAD) set_page_pad(mods()[list[hub_sel_]], 0);
        else if (n == NAV_BACK) close();
    } else if (screen_ == SCREEN_PAGE) {
        switch (n) {
            case NAV_UP: move(-1); break;
            case NAV_DOWN: move(1); break;
            case NAV_LEFT: step(-1); break;
            case NAV_RIGHT: step(1); break;
            case NAV_ENTER: step(0); break;
            case NAV_BACK:
                if (sub_ >= 0) leave_sub();
                else if (direct_) close();
                else open_hub();
                break;
            case NAV_RAISE:
            case NAV_LOWER: {
                const int dir = n == NAV_RAISE ? -1 : 1;
                if (selectable(sel_) && file(sel_) && move_file(sel_, dir)) anchor_ = sel_ += dir;
                break;
            }
            case NAV_DEFAULTS:
                for (const int i : shown())   // (what is on another page of the mod stays)
                    if (!mod().rows[i].keep) {
                        set(i, mod().rows[i].def);
                        change_pad(mod(), i, mod().rows[i].pad_def);
                    }
                break;
            case NAV_UNPAD:
                if (selectable(sel_)) change_pad(mod(), sel_, 0);   // (the key of the keyboard stays)
                break;
            default: break;
        }
    }
}

void Menu::hover(const Hit& h) {
    if (waiting_ || h.what != HIT_ITEM) return;
    if (screen_ == SCREEN_HUB) hub_sel_ = h.index;
    else if (const int row = row_at(h.index); selectable(row)) sel_ = row;   // (the list does not scroll under the mouse)
}

int Menu::row_at(int place) {
    if (screen_ != SCREEN_PAGE) return -1;
    const auto list = shown();
    return place >= 0 && place < static_cast<int>(list.size()) ? list[place] : -1;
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
    else if (const int row = row_at(h.index); selectable(row)) {
        if (h.part == PART_RAISE || h.part == PART_LOWER) {
            nav(h.part == PART_RAISE ? NAV_RAISE : NAV_LOWER);
            return;
        }
        const int kind = mod().rows[row].kind;
        if (kind == TRML_SLIDER) return;   // drag()
        step(kind == TRML_CHOICE && h.part == PART_LESS ? -1 : 0);
    }
}

void Menu::drag(int place, float frac) {
    const int row = row_at(place);
    if (!selectable(row) || mod().rows[row].kind != TRML_SLIDER) return;
    const Row& r = mod().rows[row];   // (its range never changes)
    set(row, r.lo + std::clamp(static_cast<double>(frac), 0.0, 1.0) * (r.hi - r.lo));
}

void Menu::wheel(int notches) {
    if (waiting_) return;
    if (screen_ == SCREEN_PAGE)
        anchor_ = std::clamp(anchor_ - 2 * notches, 0, std::max(0, static_cast<int>(shown().size()) - 1));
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
    v.pad = pad_;
    if (screen_ == SCREEN_NONE) return v;
    const bool pad = pad_ != NAMES_NONE;
    const std::wstring& ask = str(pad ? S_PAD_ASK : S_PRESS_KEY);
    const auto help = [&](Str keys) {    // while a key or a button is awaited
        std::wstring s = str(pad ? S_PAD_HELP : keys);
        if (const size_t at = s.find(L"%s"); at != std::wstring::npos) s.replace(at, 2, pad_name(PAD_B, pad_));
        return s;
    };
    const Str clash = pad ? S_PAD_CLASH : S_KEY_CLASH;
    if (screen_ == SCREEN_HUB) {
        const auto list = hub_mods();
        Hold h(model_lock());
        waiting_ = waiting_ && mod().state == MOD_LOADED;
        v.waiting = waiting_;
        v.eyebrow = L"TRR MOD LOADER";
        v.title = str(S_MODS);
        v.sub = str(S_HUB_SUB);
        v.sel = hub_sel_ = std::clamp(hub_sel_, 0, std::max(0, static_cast<int>(list.size()) - 1));
        for (int i : list) {
            const TrmlMod& m = mods()[i];
            HubItem it;
            it.name = say(m, m.title);
            it.desc = i == 0 && restart ? str(S_RESTART) : say(m, m.desc);
            it.desc.resize(std::min(it.desc.size(), it.desc.find(L'\n')));   // (one line here)
            it.accent = m.accent;
            it.gap = i == 0 && list.size() > 1;
            it.bound = pad ? page_pad(m) != 0 : page_key(m) > 0;
            it.waiting = waiting_ && i == page_;
            it.key = it.waiting ? ask : pad ? pad_name(page_pad(m), pad_) : key_name(page_key(m));
            if (it.waiting) {
                it.desc = help(S_KEY_ASK);
            } else if (static_cast<int>(v.hub.size()) == v.sel) {
                const std::wstring other = key_user(m, -1, pad);
                if (!other.empty()) it.warn = after(str(clash), other);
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
    v.eyebrow = L"TRR MOD LOADER";
    v.title = say(m, m.title);
    v.sub = page_ == 0 && restart ? str(S_RESTART) : say(m, m.desc);
    if (sub_ >= 0) {                     // (above its title: the page Esc goes back to)
        const Row& r = m.rows[sub_];
        v.eyebrow = v.title;
        v.title = say(m, r.unit.empty() ? r.label : r.unit);
        v.sub = say(m, r.desc);
    }
    v.sel = -1;
    v.anchor = anchor_;
    v.waiting = waiting_;
    v.direct = direct_ && sub_ < 0;
    v.plain = page_ != 0;
    for (const int i : shown()) {
        const Row& r = m.rows[i];
        if (!r.desc.empty() || r.kind == TRML_KEY) v.plain = false;   // (a key can clash with another)
        if (i == sel_) v.sel = static_cast<int>(v.rows.size());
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
        if (r.kind == TRML_KEY) {
            rv.bound = r.pad != 0;
            if (pad) rv.value = r.pad ? pad_name(r.pad, pad_) : str(S_NONE_KEY);
        }
        if (r.kind == TRML_SLIDER) rv.frac = static_cast<float>((r.value - r.lo) / (r.hi - r.lo));
        if (waiting_ && i == sel_) {
            rv.waiting = true;
            rv.value = ask;
        }
        v.rows.push_back(std::move(rv));
    }
    if (sel_ >= 0 && sel_ < static_cast<int>(m.rows.size())) {
        const Row& r = m.rows[sel_];
        v.desc = waiting_ ? help(S_KEY_HELP) : say(m, r.desc);
        if (!waiting_) {
            const std::wstring other = key_user(m, sel_, pad);
            if (!other.empty()) v.warn = after(str(clash), other);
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
