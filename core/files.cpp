#include "files.h"

#include "../common/modlist.h"
#include "strings.h"

namespace trml {

namespace {

std::vector<ListEntry> g_boot;         // what this start was given

const TrmlMod* file_of(const Row& r) { return static_cast<const TrmlMod*>(r.user); }

std::vector<ListEntry> now() {         // (lock held)
    std::vector<ListEntry> v;
    for (const Row& r : mods()[0].rows)
        if (file_of(r)) v.push_back({file_of(r)->file, r.value != 0});
    return v;
}

// Only what is loaded counts, and its order. (lock held)
std::vector<std::wstring> loaded(const std::vector<ListEntry>& list) {
    std::vector<std::wstring> v;
    for (const ListEntry& e : list)
        if (e.on) v.push_back(e.file);
    return v;
}

bool write() {
    std::vector<ListEntry> list;
    {
        Hold h(model_lock());
        list = now();
    }
    if (list_write(mods()[0].ini, list)) return true;
    log("settings: loader.ini could not be written (%lu)", GetLastError());
    return false;
}

bool is_file(int row) {
    const auto& rows = mods()[0].rows;
    return row >= 0 && row < static_cast<int>(rows.size()) && file_of(rows[row]);
}

}  // namespace

void files_add_rows() {
    auto& rows = mods()[0].rows;
    Row head;
    head.kind = TRML_HEADING;
    head.label = kEnglish[S_INSTALLED];
    rows.push_back(head);
    for (size_t i = 1; i < mods().size(); ++i) {
        TrmlMod& m = mods()[i];
        Row r;
        r.kind = TRML_TOGGLE;
        r.session = r.keep = true;     // (kept in [mods], not in [settings])
        r.id = "file_" + std::to_string(i);
        r.label = m.name.empty() ? m.file : m.name;
        r.value = r.def = m.wanted;    // (of one that is unfit too: an update of it, or of the loader, finds it as it was)
        r.enabled = !m.unfit;
        r.user = &m;
        rows.push_back(std::move(r));
    }
    g_boot = now();
}

bool switch_file(int row, bool on) {
    {
        Hold h(model_lock());
        if (!is_file(row) || !mods()[0].rows[row].enabled) return false;
        mods()[0].rows[row].value = on;
    }
    return write();
}

bool move_file(int row, int dir) {
    {
        Hold h(model_lock());
        if (!is_file(row) || !is_file(row + dir)) return false;
        std::swap(mods()[0].rows[row], mods()[0].rows[row + dir]);
    }
    write();
    return true;
}

bool files_changed() {
    Hold h(model_lock());
    return !g_boot.empty() && loaded(now()) != loaded(g_boot);
}

}  // namespace trml
