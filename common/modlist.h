// The [mods] section of loader.ini: one line per file of the mods folder, file.dll=1 or 0, in the order they are loaded.
#pragma once
#include <string>
#include <vector>

namespace trml {

struct ListEntry {
    std::wstring file;
    bool on;
    bool operator==(const ListEntry&) const = default;
};

std::vector<ListEntry> list_read(const std::wstring& ini);                      // each file once
bool list_write(const std::wstring& ini, const std::vector<ListEntry>& list);   // the other sections stay as they are
bool list_can_hold(const std::wstring& file);                                   // false: a name the file cannot express

}  // namespace trml
