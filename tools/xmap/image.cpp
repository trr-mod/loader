#include "image.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace xmap {
namespace {

bool is_word(char c) { return isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// The file's headers, read with a check at every step: a cut or foreign file stops with a message.
class Reader {
public:
    Reader(const std::vector<uint8_t>& file, const std::string& name) : file_(file), name_(name) {}
    template <class T> T at(size_t offset) const {
        if (offset > file_.size() || file_.size() - offset < sizeof(T)) fail("ends too soon");
        T v;
        memcpy(&v, file_.data() + offset, sizeof v);
        return v;
    }
    [[noreturn]] void fail(const char* why) const { throw std::runtime_error(name_ + " " + why + ": not a 64-bit Windows program"); }

private:
    const std::vector<uint8_t>& file_;
    const std::string& name_;
};

void read_headers(Image& im, const std::string& name) {
    const Reader r(im.file, name);
    if (r.at<uint16_t>(0) != 0x5A4D) r.fail("does not begin with MZ");
    const uint32_t pe = r.at<uint32_t>(0x3C);
    if (r.at<uint32_t>(pe) != 0x00004550) r.fail("has no PE header");
    const int count = r.at<uint16_t>(pe + 6);
    const uint32_t optional = pe + 24, optional_size = r.at<uint16_t>(pe + 20);
    if (r.at<uint16_t>(optional) != 0x20B) r.fail("is not 64-bit");
    im.base = r.at<uint64_t>(optional + 24);
    im.size = r.at<uint32_t>(optional + 56);
    for (int i = 0; i < count; ++i) {
        const size_t o = optional + optional_size + 40u * static_cast<size_t>(i);
        char raw[9] = {};
        for (int k = 0; k < 8; ++k) raw[k] = r.at<char>(o + static_cast<size_t>(k));
        const Section s = {raw, r.at<uint32_t>(o + 12), r.at<uint32_t>(o + 8), r.at<uint32_t>(o + 20), r.at<uint32_t>(o + 16)};
        if (s.file_at > im.file.size() || im.file.size() - s.file_at < s.file_size) r.fail("has a section past its end");
        im.sections.push_back(s);
        if (s.name == ".text") { im.code_from = s.at; im.code_to = s.at + s.size; }
    }
    if (im.code_from == im.code_to) r.fail("has no .text section");
    // The unwind data: where every function with a frame of its own begins and ends (12 bytes each, the third value is not used).
    const uint32_t table = r.at<uint32_t>(optional + 112 + 3 * 8), table_size = r.at<uint32_t>(optional + 112 + 3 * 8 + 4);
    if (const uint8_t* p = table_size ? im.bytes(table, table_size) : nullptr)
        for (uint32_t i = 0; i + 12 <= table_size; i += 12) {
            uint32_t begin, end;
            memcpy(&begin, p + i, 4);
            memcpy(&end, p + i + 4, 4);
            if (begin) im.functions.push_back({begin, end});
        }
    std::sort(im.functions.begin(), im.functions.end());
}

// A line of llvm-objdump: "18007a360:     \tsub\trsp, 0x28". Others (headers, labels, blank ones) are passed over; so is an
// address that does not come after the one before, which is not code read in order.
void read_listing(Image& im, std::istream& in) {
    std::string line;
    while (std::getline(in, line)) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos || colon < 8 || colon > 17) continue;
        char* end = nullptr;
        const uint64_t address = strtoull(line.c_str(), &end, 16);
        if (end != line.c_str() + colon || !im.holds(address)) continue;
        size_t from = colon + 1, to = line.size();
        while (from < to && (line[from] == ' ' || line[from] == '\t')) ++from;
        while (to > from && (line[to - 1] == ' ' || line[to - 1] == '\t' || line[to - 1] == '\r')) --to;
        if (from == to) continue;
        const uint32_t at = static_cast<uint32_t>(address - im.base);
        if (!im.lines.empty() && at <= im.lines.back().at) continue;
        im.lines.push_back({at, line.substr(from, to - from)});
    }
}

}  // namespace

std::string shown(const std::filesystem::path& p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

const Section* Image::section(uint32_t at) const {
    for (const Section& s : sections)
        if (at >= s.at && at < s.at + std::max(s.size, s.file_size)) return &s;
    return nullptr;
}

const uint8_t* Image::bytes(uint32_t at, uint32_t count) const {
    const Section* s = section(at);
    if (!s || at - s->at >= s->file_size || s->file_size - (at - s->at) < count) return nullptr;
    return file.data() + s->file_at + (at - s->at);
}

int Image::function_of(uint32_t at) const {
    int lo = 0, hi = static_cast<int>(functions.size()) - 1, got = -1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (functions[static_cast<size_t>(mid)].first <= at) { got = mid; lo = mid + 1; } else hi = mid - 1;
    }
    return got >= 0 && at < functions[static_cast<size_t>(got)].second ? got : -1;
}

Image load(const std::filesystem::path& file, const std::filesystem::path& listing) {
    Image im;
    std::ifstream f(file, std::ios::binary);
    if (!f) throw std::runtime_error("cannot read " + shown(file));
    im.file.assign(std::istreambuf_iterator<char>(f), {});
    read_headers(im, shown(file));
    std::ifstream l(listing);
    if (!l) throw std::runtime_error("cannot read " + shown(listing));
    read_listing(im, l);
    if (im.lines.empty()) throw std::runtime_error(shown(listing) + " has no instruction of " + shown(file) + ": is it the listing of this file?");
    return im;
}

void split(const std::string& text, std::string* mnemonic, std::string* operands) {
    size_t i = 0;
    while (i < text.size() && is_word(text[i])) ++i;
    *mnemonic = text.substr(0, i);
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
    *operands = text.substr(i);
}

bool leading_address(const Image& image, const std::string& operands, uint32_t* at) {
    if (operands.compare(0, 2, "0x") != 0) return false;
    char* end = nullptr;
    const uint64_t v = strtoull(operands.c_str(), &end, 16);
    if (is_word(*end) || !image.holds(v)) return false;
    *at = static_cast<uint32_t>(v - image.base);
    return true;
}

std::map<uint32_t, References> references(const Image& image) {
    std::map<uint32_t, References> all;
    std::string mnemonic, rest;
    for (const Line& line : image.lines) {
        split(line.text, &mnemonic, &rest);
        if (mnemonic.empty() || rest.empty()) continue;
        // The first address of the image on the line: the target itself, or what the disassembler worked out after "#".
        for (size_t x = rest.find("0x"); x != std::string::npos; x = rest.find("0x", x + 2)) {
            char* end = nullptr;
            const uint64_t v = strtoull(rest.c_str() + x, &end, 16);
            if (is_word(*end) || !image.holds(v)) continue;
            References& r = all[static_cast<uint32_t>(v - image.base)];
            ++(mnemonic == "call" ? r.calls : mnemonic[0] == 'j' ? r.jumps : r.others);
            break;
        }
    }
    return all;
}

}  // namespace xmap
