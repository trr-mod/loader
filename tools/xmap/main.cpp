// xmap: for when the game is built again (an update, another store). Where are, in the new build, the addresses that the
// loader and the mods know in the old one? And which registers do the callers of a function keep across the call?
// tools\xmap.ps1 builds it, makes the listings it reads and runs it; docs\game-builds.md says how the answers are used.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "image.h"
#include "kept.h"
#include "match.h"
#include "names.h"

namespace {

using namespace xmap;

const char USAGE[] =
    "xmap map <A> <A.asm> <B> <B.asm> [--names <B.sym>] [--queries <file>] [--asm] [--stats] [--tsv] [<address>[=<label>]...]\n"
    "    Where each address of build A is in build B. A, B: the game's DLL or exe; .asm: its listing, as written by\n"
    "    llvm-objdump -d --no-show-raw-insn --x86-asm-syntax=intel --print-imm-hex -j .text\n"
    "    --names    what B's addresses are called: llvm-pdbutil dump -publics -globals -symbols of its PDB\n"
    "    --queries  a file with a line for each address: <address> <label>; lines that begin with ; are passed over\n"
    "    --asm      the instructions around each address of the code, A's beside B's\n"
    "    --stats    how much of A was found in B, and the larger pieces of code that were not (on the error output)\n"
    "    --tsv      the answers with tabs between: from, to, label, verdict (sure, bytes, check, unknown), how, name, note,\n"
    "               references in A, in B (calls/jumps/other uses; only for code)\n"
    "    In front of an answer: nothing = sure; ~ = the same instructions, other bytes among the first 16 (a hook's expected\n"
    "    bytes may differ); !! = look at it, the text says why; ?? = not found.\n"
    "xmap kept <X> <X.asm> (--all | <address>...)\n"
    "    The registers that callers keep across their calls to these functions; --all: the totals for every direct call.\n"
    "Addresses are hexadecimal offsets from where the file is loaded, as in the mods' games.h.\n";

struct Stop : std::runtime_error { using std::runtime_error::runtime_error; };     // a wrong command line

std::string utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

uint32_t address(const std::string& text) {
    char* end = nullptr;
    const unsigned long long v = strtoull(text.c_str(), &end, 16);
    if (text.empty() || *end || v > 0xFFFFFFFFull) throw Stop("not an address: '" + text + "' (hexadecimal, as 5AF00 or 0x5AF00)");
    return static_cast<uint32_t>(v);
}

struct Query { uint32_t at; std::string label; };

void read_queries(const std::filesystem::path& file, std::vector<Query>* all) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("cannot read " + shown(file));
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        const size_t from = line.find_first_not_of(" \t");
        if (from == std::string::npos || line[from] == ';') continue;
        const size_t space = line.find_first_of(" \t", from);
        const size_t label = space == std::string::npos ? std::string::npos : line.find_first_not_of(" \t", space);
        all->push_back({address(line.substr(from, space == std::string::npos ? space : space - from)), label == std::string::npos ? "" : line.substr(label)});
    }
}

std::string counts(const References& r) { return std::to_string(r.calls) + "/" + std::to_string(r.jumps) + "/" + std::to_string(r.others); }

int run_map(const std::vector<std::wstring>& args) {
    std::vector<std::filesystem::path> files;
    std::filesystem::path names_file;
    std::vector<Query> queries;
    bool show_code = false, stats = false, tsv = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::wstring& a = args[i];
        if (a == L"--asm") show_code = true;
        else if (a == L"--stats") stats = true;
        else if (a == L"--tsv") tsv = true;
        else if (a == L"--names" || a == L"--queries") {
            if (++i == args.size()) throw Stop(utf8(a) + " needs a file");
            if (a == L"--names") names_file = args[i]; else read_queries(args[i], &queries);
        } else if (a.rfind(L"--", 0) == 0) throw Stop("unknown option " + utf8(a));
        else if (files.size() < 4) files.push_back(a);
        else {
            const std::string q = utf8(a);
            const size_t eq = q.find('=');
            queries.push_back({address(q.substr(0, eq)), eq == std::string::npos ? "" : q.substr(eq + 1)});
        }
    }
    if (files.size() < 4) throw Stop("map needs four files: A, its listing, B, its listing");

    const Image a = load(files[0], files[1]), b = load(files[2], files[3]);
    const Comparison both(a, b);
    const Names names = names_file.empty() ? Names() : Names(b, names_file);
    if (stats) both.print_summary(stderr, true, [&](uint32_t at) { return names.of(at); });
    const auto refs_a = references(a), refs_b = references(b);
    const auto refs_of = [](const std::map<uint32_t, References>& all, uint32_t at) {
        const auto it = all.find(at);
        return it == all.end() ? References() : it->second;
    };

    for (const Query& q : queries) {
        Answer r = both.where(q.at);
        // In the code: called and jumped to as often in both? If not, one build has the function inlined somewhere, or the
        // code around it is not the same.
        std::string in_a, in_b;
        if (r.found && a.is_code(q.at)) {
            const References ra = refs_of(refs_a, q.at), rb = refs_of(refs_b, r.to);
            in_a = counts(ra);
            in_b = counts(rb);
            if (ra != rb) r.check = true;
        }
        char to[16] = "??????";
        if (r.found) snprintf(to, sizeof to, "0x%X", r.to);
        const std::string name = r.found ? names.of(r.to) : std::string();
        if (tsv) {
            printf("%06X\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n", q.at, to, q.label.c_str(), !r.found ? "unknown" : r.check ? "check" : r.other_bytes ? "bytes" : "sure",
                   r.how.c_str(), name.c_str(), r.note.c_str(), in_a.c_str(), in_b.c_str());
        } else {
            std::string refs;
            if (!in_a.empty()) refs = in_a == in_b ? "  refs " + in_a : "  refs " + in_a + " -> " + in_b + " OTHER COUNT";
            printf("%s %-18s %06X -> %-9s %-28s [%s]%s%s%s\n", !r.found ? "??" : r.check ? "!!" : r.other_bytes ? "~ " : "  ", q.label.c_str(), q.at, to,
                   name.c_str(), r.how.c_str(), r.note.empty() ? "" : " ", r.note.c_str(), refs.c_str());
        }
        if (show_code)
            for (const std::string& line : both.side_by_side(q.at, r)) printf("\t%s\n", line.c_str());
    }
    return 0;
}

int run_kept(const std::vector<std::wstring>& args) {
    std::vector<std::filesystem::path> files;
    std::vector<uint32_t> functions;
    bool all = false;
    for (const std::wstring& a : args) {
        if (a == L"--all") all = true;
        else if (a.rfind(L"--", 0) == 0) throw Stop("unknown option " + utf8(a));
        else if (files.size() < 2) files.push_back(a);
        else functions.push_back(address(utf8(a)));
    }
    if (files.size() < 2) throw Stop("kept needs two files: the program and its listing");
    if (all == !functions.empty()) throw Stop("kept needs the addresses of functions, or --all");

    const Image image = load(files[0], files[1]);
    const std::vector<CallSite> sites = kept_registers(image, functions);
    if (!all) {
        for (const CallSite& s : sites) {
            std::string those;
            for (const std::string& r : s.kept) those += (those.empty() ? "" : " ") + r;
            printf("  %06X call at %06X: kept %s\n", s.function, s.at, those.empty() ? "-" : those.c_str());
        }
        return 0;
    }
    int with = 0, not_only_xmm = 0;
    std::map<std::string, int> each;
    for (const CallSite& s : sites) {
        with += !s.kept.empty();
        bool other = false;
        for (const std::string& r : s.kept) { ++each[r]; other |= r.rfind("xmm", 0) != 0; }
        not_only_xmm += other;
    }
    std::string list;
    for (const auto& [r, n] : each) list += (list.empty() ? "" : " ") + r + " " + std::to_string(n);
    printf("%zu call sites, %d with a register kept across (%d of them not xmm): %s\n", sites.size(), with, not_only_xmm, list.c_str());
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    const std::vector<std::wstring> args(argv + (argc > 1 ? 2 : 1), argv + argc);
    const std::wstring command = argc > 1 ? argv[1] : L"";
    try {
        if (command == L"map") return run_map(args);
        if (command == L"kept") return run_kept(args);
        if (command == L"--help" || command == L"-h" || command == L"/?") { fputs(USAGE, stdout); return 0; }
        throw Stop(command.empty() ? "no command" : "unknown command " + utf8(command));
    } catch (const Stop& e) {
        fprintf(stderr, "xmap: %s\n\n%s", e.what(), USAGE);
    } catch (const std::exception& e) {
        fprintf(stderr, "xmap: %s\n", e.what());
    }
    return 2;
}
