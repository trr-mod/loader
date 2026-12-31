// A build of the game as xmap reads it: the file itself (a DLL or an exe) and the listing of its code, which
// tools\xmap.ps1 makes with llvm-objdump. Addresses are offsets from where the file is loaded, as the mods have them.
#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace xmap {

struct Section {
    std::string name;
    uint32_t at, size;             // in memory
    uint32_t file_at, file_size;   // in the file: what is past file_size is zero when loaded
};

struct Line {                      // of the listing: an instruction
    uint32_t at;
    std::string text;              // "mov\trax, qword ptr [rip + 0x8e47c] # 0x180104000"
};

struct Image {
    std::vector<uint8_t> file;
    uint64_t base = 0;             // where it asks to be loaded: the listing's addresses start from here
    uint32_t size = 0;
    std::vector<Section> sections;
    std::vector<std::pair<uint32_t, uint32_t>> functions;   // begin and end, from the unwind data; in order
    uint32_t code_from = 0, code_to = 0;                    // .text
    std::vector<Line> lines;

    bool holds(uint64_t address) const { return address >= base && address < base + size; }
    bool is_code(uint32_t at) const { return at >= code_from && at < code_to; }
    const Section* section(uint32_t at) const;
    const uint8_t* bytes(uint32_t at, uint32_t count = 1) const;   // null: not that many in the file there
    int function_of(uint32_t at) const;                            // which of functions it is in, -1 none
};

// Throws std::runtime_error that says what is wrong with which file.
Image load(const std::filesystem::path& file, const std::filesystem::path& listing);
std::string shown(const std::filesystem::path& p);                 // for messages

// "mov" and "rax, qword ptr [...]" of a line's text. No mnemonic: something the disassembler did not understand.
void split(const std::string& text, std::string* mnemonic, std::string* operands);
// The address in the image that begins this text ("0x18007a360 <run+0x...>"), as the target of a call or jump is written.
bool leading_address(const Image& image, const std::string& operands, uint32_t* at);

// How often an address is called, jumped to, or used otherwise (lea, mov: a pointer to it, or data read and written).
// A function with other counts in two builds is inlined somewhere in one of them: a hook would miss that place.
struct References {
    int calls = 0, jumps = 0, others = 0;
    bool operator==(const References&) const = default;
};
std::map<uint32_t, References> references(const Image& image);

}  // namespace xmap
