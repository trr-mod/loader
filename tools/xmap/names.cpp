#include "names.h"

#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace xmap {

// A record is two lines:
//      234044 | S_PUB32 [size = 28] `SmokeCountR`
//               flags = none, addr = 0003:3246100
// the address being a section (from 1) and an offset in it. Records without an address (S_PROCREF, S_CONSTANT) are passed over.
Names::Names(const Image& image, const std::filesystem::path& dump) : image_(&image) {
    std::ifstream in(dump);
    if (!in) throw std::runtime_error("cannot read " + shown(dump));
    std::string line, name;
    bool pending = false;
    while (std::getline(in, line)) {
        if (pending) {
            pending = false;
            unsigned section = 0, offset = 0;
            const size_t p = line.find("addr = ");
            if (p != std::string::npos && sscanf(line.c_str() + p + 7, "%u:%u", &section, &offset) == 2 && section >= 1 &&
                section <= image.sections.size()) {
                const uint32_t at = image.sections[section - 1].at + offset;
                const auto it = names_.find(at);
                if (it == names_.end() || (it->second[0] == '?' && name[0] != '?')) names_[at] = name;   // (the plain name before the decorated one)
            }
        }
        const size_t record = line.find("| S_");
        if (record == std::string::npos) continue;
        const size_t open = line.find('`', record), close = line.rfind('`');
        if (open == std::string::npos || close <= open) continue;
        name = line.substr(open + 1, close - open - 1);
        pending = !name.empty();
    }
}

std::string Names::of(uint32_t at) const {
    if (names_.empty()) return {};
    auto it = names_.upper_bound(at);
    if (it == names_.begin()) return "?";
    --it;
    if (image_->section(at) != image_->section(it->first)) return "?";
    if (at == it->first) return it->second;
    char more[32];
    snprintf(more, sizeof more, "+0x%X", at - it->first);
    return it->second + more;
}

}  // namespace xmap
