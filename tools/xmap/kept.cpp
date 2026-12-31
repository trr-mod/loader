#include "kept.h"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <map>
#include <set>
#include <unordered_map>

namespace xmap {
namespace {

// The registers a function is free to change, a bit each.
constexpr const char* REGISTERS[] = {"rax", "rcx", "rdx", "r8", "r9", "r10", "r11", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5"};
constexpr int COUNT = sizeof REGISTERS / sizeof *REGISTERS;
constexpr uint16_t RAX = 1, RCX = 2, RDX = 4, ALL = (1 << COUNT) - 1;

// The bit of a register by any of its names (eax, al, r10d, ymm0...), 0 for anything else.
uint16_t bit_of(const std::string& name) {
    static const std::unordered_map<std::string, uint16_t> bits = [] {
        std::unordered_map<std::string, uint16_t> m;
        int at = 0;
        for (const char c : {'a', 'c', 'd'}) {
            const std::string r(1, c);
            for (const std::string& n : {"r" + r + "x", "e" + r + "x", r + "x", r + "l", r + "h"}) m[n] = static_cast<uint16_t>(1 << at);
            ++at;
        }
        for (int n = 8; n <= 11; ++n, ++at)
            for (const char* part : {"", "d", "w", "b"}) m["r" + std::to_string(n) + part] = static_cast<uint16_t>(1 << at);
        for (int n = 0; n <= 5; ++n, ++at)
            for (const char* kind : {"xmm", "ymm"}) m[kind + std::to_string(n)] = static_cast<uint16_t>(1 << at);
        return m;
    }();
    const auto it = bits.find(name);
    return it == bits.end() ? 0 : it->second;
}

bool is_one_of(const std::string& s, std::initializer_list<const char*> those) {
    return std::any_of(those.begin(), those.end(), [&](const char* t) { return s == t; });
}
bool begins_with_one_of(const std::string& s, std::initializer_list<const char*> those) {
    return std::any_of(those.begin(), those.end(), [&](const char* t) { return s.rfind(t, 0) == 0; });
}

// The registers named between the brackets of an operand: read, to find the address.
uint16_t in_brackets(const std::string& inside) {
    uint16_t bits = 0;
    for (size_t i = 0; i < inside.size();) {
        if (!isalnum(static_cast<unsigned char>(inside[i])) && inside[i] != '_') { ++i; continue; }
        size_t end = i;
        while (end < inside.size() && (isalnum(static_cast<unsigned char>(inside[end])) || inside[end] == '_')) ++end;
        bits |= bit_of(inside.substr(i, end - i));
        i = end;
    }
    return bits;
}

struct Use { uint16_t reads = 0, writes = 0; };

// What an instruction reads and writes, of those registers. The first operand is what it writes; most read it as well.
Use use_of(const std::string& mnemonic, std::string operands) {
    if (const size_t comment = operands.find('#'); comment != std::string::npos) operands.erase(comment);
    for (size_t open; (open = operands.find('<')) != std::string::npos;) {
        const size_t close = operands.find('>', open);
        if (close == std::string::npos) break;
        operands.erase(open, close - open + 1);
    }
    std::vector<std::string> ops;
    std::string current;
    int depth = 0;
    for (const char c : operands) {
        depth += c == '[';
        depth -= c == ']';
        if (c == ',' && !depth) { ops.push_back(current); current.clear(); } else current += c;
    }
    if (current.find_first_not_of(" \t") != std::string::npos) ops.push_back(current);
    for (std::string& op : ops) {
        const size_t from = op.find_first_not_of(" \t"), to = op.find_last_not_of(" \t");
        op = from == std::string::npos ? std::string() : op.substr(from, to - from + 1);
    }

    Use use;
    uint16_t first = 0;                      // the first operand, when it is a register
    for (size_t k = 0; k < ops.size(); ++k) {
        const size_t open = ops[k].find('['), close = ops[k].rfind(']');
        if (open != std::string::npos && close != std::string::npos && close > open) use.reads |= in_brackets(ops[k].substr(open + 1, close - open - 1));
        else if (k == 0) first = bit_of(ops[k]);
        else use.reads |= bit_of(ops[k]);
    }
    static const std::initializer_list<const char*> only_write = {
        "mov", "lea", "movzx", "movsx", "movsxd", "movups", "movaps", "movss", "movsd", "movd", "movq", "movdqa", "movdqu", "movapd", "movupd", "pop",
        "cvtsi2ss", "cvtsi2sd", "cvtss2sd", "cvtsd2ss", "cvttss2si", "cvttsd2si", "cvtdq2ps", "cvtps2pd", "cvtdq2pd", "movabs", "pshufd", "pshuflw",
        "sete", "setne", "setl", "setg", "setle", "setge", "seta", "setb", "setae", "setbe", "sets", "setns"};
    const bool clears = ops.size() == 2 && ops[0] == ops[1] && is_one_of(mnemonic, {"xor", "xorps", "pxor", "xorpd", "sub"});    // xor eax, eax
    if ((!is_one_of(mnemonic, only_write) && !clears) || mnemonic.rfind("cmov", 0) == 0) use.reads |= first;
    if (ops.size() <= 1 && is_one_of(mnemonic, {"mul", "imul", "div", "idiv", "cdq", "cqo", "cdqe", "cwde"})) {
        use.reads |= RAX;
        use.writes |= RAX | RDX;
    }
    if (begins_with_one_of(mnemonic, {"rep", "movsb", "movsq", "stosb", "stosq", "stosd", "cpuid", "rdtsc", "xchg", "cmpxchg", "syscall"}))
        use.writes |= RAX | RCX | RDX;
    if (!is_one_of(mnemonic, {"cmp", "test", "push", "comiss", "ucomiss", "comisd", "ucomisd", "bt"})) use.writes |= first;
    return use;
}

struct Parsed { uint32_t at; std::string mnemonic, operands; };

}  // namespace

std::vector<CallSite> kept_registers(const Image& image, const std::vector<uint32_t>& functions) {
    std::vector<Parsed> lines;
    for (const Line& l : image.lines) {
        Parsed p{l.at, {}, {}};
        split(l.text, &p.mnemonic, &p.operands);
        if (!p.mnemonic.empty()) lines.push_back(std::move(p));
    }
    // The functions: every target of a direct call begins one, and it lasts until the next.
    std::set<uint32_t> entries;
    uint32_t target = 0;
    for (const Parsed& p : lines)
        if (p.mnemonic == "call" && leading_address(image, p.operands, &target)) entries.insert(target);
    // What each one writes itself, and what it calls or ends by jumping to.
    std::map<uint32_t, uint16_t> writes;
    std::map<uint32_t, std::set<uint32_t>> callees;
    bool inside = false;
    uint32_t function = 0;
    for (const Parsed& p : lines) {
        if (entries.count(p.at)) { function = p.at; inside = true; }
        if (!inside) continue;
        if (p.mnemonic == "call" || p.mnemonic == "jmp") {
            if (leading_address(image, p.operands, &target)) {
                if (p.mnemonic == "call" || entries.count(target)) callees[function].insert(target);
            } else if (p.mnemonic == "call" || p.operands.compare(0, 2, "0x") != 0) writes[function] = ALL;      // through a pointer: anything
            continue;
        }
        writes[function] |= use_of(p.mnemonic, p.operands).writes;
    }
    for (bool again = true; again;) {
        again = false;
        for (const auto& [caller, those] : callees)
            for (const uint32_t callee : those) {
                const auto it = writes.find(callee);
                const uint16_t more = it == writes.end() ? 0 : it->second;
                uint16_t& mine = writes[caller];
                if ((mine | more) != mine) { mine |= more; again = true; }
            }
    }

    const std::set<uint32_t> wanted(functions.begin(), functions.end());
    std::vector<CallSite> sites;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].mnemonic != "call" || !leading_address(image, lines[i].operands, &target)) continue;
        if (!wanted.empty() && !wanted.count(target)) continue;
        // After the call: what is read before it is written, as far as the instructions simply follow each other.
        uint16_t written = 0, live = 0;
        for (size_t j = i + 1; j < lines.size() && j <= i + 80; ++j) {
            if (is_one_of(lines[j].mnemonic, {"ret", "int3", "jmp", "call"})) break;
            const Use use = use_of(lines[j].mnemonic, lines[j].operands);
            live |= use.reads & ~written;
            written |= use.writes;
        }
        live &= ~RAX;                        // (what the function gives back)
        if (const auto it = writes.find(target); it != writes.end()) live &= ~it->second;
        CallSite site{target, lines[i].at, {}};
        for (int r = 0; r < COUNT; ++r)
            if (live >> r & 1) site.kept.push_back(REGISTERS[r]);
        std::sort(site.kept.begin(), site.kept.end());
        sites.push_back(std::move(site));
    }
    return sites;
}

}  // namespace xmap
