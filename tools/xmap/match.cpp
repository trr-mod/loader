#include "match.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <set>
#include <utility>

namespace xmap {
namespace {

std::string format(const char* f, ...) {
    char b[512];
    va_list args;
    va_start(args, f);
    vsnprintf(b, sizeof b, f, args);
    va_end(args);
    return b;
}

bool ends_with(const std::string& s, const char* tail) {
    const size_t n = strlen(tail);
    return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}

}  // namespace

// ---- the shapes ----

uint32_t Shapes::of(const std::string& text) {
    const auto it = ids_.find(text);
    if (it != ids_.end()) return it->second;
    const uint32_t id = static_cast<uint32_t>(texts_.size());
    ids_.emplace(text, id);
    texts_.push_back(text);
    Kind kind = OTHER;
    if (text.rfind("int3", 0) == 0 || text.rfind("nop", 0) == 0) kind = PADDING;
    else if (text == "call\t@") kind = CALL;
    else if (text == "jmp\t@") kind = JUMP;
    else if ((!text.empty() && text[0] == 'j') || text.rfind("loop", 0) == 0) kind = BRANCH;
    kinds_.push_back(kind);
    return id;
}

// ---- an image's code ----

namespace {

// The shape of a line, and the numbers taken out of it: "@" for an address of the image, "#" for a number that may be an
// offset in a structure that moved (from 0x1000 up); smaller ones stay, they are part of what the instruction does.
void add_instruction(Code& code, Shapes& shapes, const Line& line) {
    const Image& im = *code.image;
    std::string t = line.text;
    Instruction in{line.at, 0, static_cast<uint32_t>(code.numbers.size()), 0};
    // Through rip: the listing gives the address after "#".
    bool has_target = false;
    uint32_t target = 0;
    if (const size_t comment = t.find(" # "); comment != std::string::npos) {
        if (const size_t x = t.find("0x", comment); x != std::string::npos) {
            const uint64_t v = strtoull(t.c_str() + x, nullptr, 16);
            if (im.holds(v)) { has_target = true; target = static_cast<uint32_t>(v - im.base); }
        }
        t.erase(comment);
    }
    for (size_t open; (open = t.find('<')) != std::string::npos;) {      // <run+0x5cb10>: where the listing thinks it is
        const size_t close = t.find('>', open);
        if (close == std::string::npos) break;
        t.erase(open, close - open + 1);
    }
    while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r')) t.pop_back();
    std::string shape;
    for (size_t i = 0; i < t.size();) {
        if (t.compare(i, 2, "0x") != 0) { shape += t[i++]; continue; }
        size_t end = i + 2;
        while (end < t.size() && isxdigit(static_cast<unsigned char>(t[end]))) ++end;
        const uint64_t v = strtoull(t.c_str() + i, nullptr, 16);
        if (ends_with(shape, "rip + ") || ends_with(shape, "rip - ")) {
            shape.erase(shape.size() - 2);
            shape += "@";
            code.numbers.push_back({has_target ? target : UNKNOWN, true});
        } else if (im.holds(v)) {
            shape += "@";
            code.numbers.push_back({static_cast<uint32_t>(v - im.base), true});
        } else if (v >= 0x1000 && v < 0x1000000) {
            shape += "#";
            code.numbers.push_back({static_cast<uint32_t>(v), false});
        } else shape.append(t, i, end - i);
        i = end;
    }
    in.numbers = static_cast<uint8_t>(code.numbers.size() - in.first_number);
    in.shape = shapes.of(shape);
    code.instruction_at[line.at] = static_cast<int>(code.instructions.size());
    code.instructions.push_back(in);
}

// A unit begins where a function begins (the unwind data), and wherever the code calls, or jumps to from another function,
// or takes the address of. It ends at the next beginning, or where its function ends.
void make_units(Code& code, const Shapes& shapes) {
    const Image& im = *code.image;
    std::set<uint32_t> starts, bounds;
    for (const auto& [begin, end] : im.functions) { starts.insert(begin); bounds.insert(end); }
    for (const Instruction& in : code.instructions) {
        const Shapes::Kind kind = shapes.kind(in.shape);
        for (int k = 0; k < in.numbers; ++k) {
            const Number& n = code.numbers[in.first_number + static_cast<uint32_t>(k)];
            if (!n.address || !im.is_code(n.value)) continue;
            if (kind == Shapes::CALL || kind == Shapes::OTHER) starts.insert(n.value);
            else if (kind == Shapes::JUMP) {
                const int f = im.function_of(in.at);
                if (f < 0 || n.value < im.functions[static_cast<size_t>(f)].first || n.value >= im.functions[static_cast<size_t>(f)].second) starts.insert(n.value);
            }
        }
    }
    for (auto it = starts.begin(); it != starts.end();) {
        if (!code.instruction_at.count(*it)) { ++code.starts_off; it = starts.erase(it); } else ++it;
    }
    for (uint32_t s : starts) bounds.insert(s);
    bounds.insert(im.code_to);
    const int count = static_cast<int>(code.instructions.size());
    for (uint32_t s : starts) {
        const auto next = bounds.upper_bound(s);
        Unit u;
        u.from = s;
        u.to = next == bounds.end() ? im.code_to : *next;
        u.first = code.instruction_at[s];
        u.last = u.first;
        while (u.last < count && code.instructions[static_cast<size_t>(u.last)].at < u.to) ++u.last;
        while (u.last > u.first + 1 && shapes.kind(code.instructions[static_cast<size_t>(u.last) - 1].shape) == Shapes::PADDING) --u.last;
        uint64_t h = 1469598103934665603ull;       // FNV-1a
        for (int k = u.first; k < u.last; ++k) { h ^= code.instructions[static_cast<size_t>(k)].shape; h *= 1099511628211ull; }
        u.hash = h;
        code.unit_at[s] = static_cast<int>(code.units.size());
        code.units.push_back(u);
    }
    for (const auto& [begin, end] : im.functions)
        if (!code.instruction_at.count(begin)) ++code.functions_off;
}

}  // namespace

Code::Code(const Image& im, Shapes& shapes) : image(&im) {
    for (const Line& line : im.lines) add_instruction(*this, shapes, line);
    make_units(*this, shapes);
}

int Code::unit_of(uint32_t at) const {
    int lo = 0, hi = static_cast<int>(units.size()) - 1, got = -1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (units[static_cast<size_t>(mid)].from <= at) { got = mid; lo = mid + 1; } else hi = mid - 1;
    }
    return got >= 0 && at < units[static_cast<size_t>(got)].to ? got : -1;
}

// ---- pairing the units ----

Comparison::Comparison(const Image& a, const Image& b) : a_(a, shapes_), b_(b, shapes_) {
    pair_unique();
    for (;;) {
        const int called = pair_called(), ordered = pair_in_order();
        called_ += called;
        in_order_ += ordered;
        if (called || ordered) continue;
        const int alike = pair_alike();           // the last resort: only when the surer ways find no more
        alike_ += alike;
        if (!alike) break;
    }
    count_votes();
}

// Which instruction of b each one of a is: the same ones at both ends, and between them the longest common run of shapes.
void Comparison::align(Unit& a, const Unit& b) const {
    const auto& ia = a_.instructions;
    const auto& ib = b_.instructions;
    const auto sa = [&](int k) { return ia[static_cast<size_t>(k)].shape; };
    const auto sb = [&](int k) { return ib[static_cast<size_t>(k)].shape; };
    const int n = a.last - a.first, m = b.last - b.first;
    a.partner.assign(static_cast<size_t>(n), -1);
    int head = 0;
    while (head < n && head < m && sa(a.first + head) == sb(b.first + head)) { a.partner[static_cast<size_t>(head)] = head; ++head; }
    int tail = 0;
    while (tail < n - head && tail < m - head && sa(a.last - 1 - tail) == sb(b.last - 1 - tail)) {
        a.partner[static_cast<size_t>(n - 1 - tail)] = m - 1 - tail;
        ++tail;
    }
    const int nn = n - head - tail, mm = m - head - tail;
    a.same = n == m && nn == 0;
    if (nn > 0 && mm > 0 && static_cast<uint64_t>(nn) * static_cast<uint64_t>(mm) <= 120000000ull && nn < 65000 && mm < 65000) {
        std::vector<uint16_t> table(static_cast<size_t>(nn + 1) * static_cast<size_t>(mm + 1), 0);
        const auto T = [&](int i, int j) -> uint16_t& { return table[static_cast<size_t>(i) * static_cast<size_t>(mm + 1) + static_cast<size_t>(j)]; };
        for (int i = nn - 1; i >= 0; --i)
            for (int j = mm - 1; j >= 0; --j)
                T(i, j) = sa(a.first + head + i) == sb(b.first + head + j) ? static_cast<uint16_t>(T(i + 1, j + 1) + 1) : std::max(T(i + 1, j), T(i, j + 1));
        for (int i = 0, j = 0; i < nn && j < mm;) {
            if (sa(a.first + head + i) == sb(b.first + head + j)) { a.partner[static_cast<size_t>(head + i)] = head + j; ++i; ++j; }
            else if (T(i + 1, j) >= T(i, j + 1)) ++i;
            else ++j;
        }
    }
    int common = 0;
    for (int p : a.partner) common += p >= 0;
    a.likeness = n + m ? 2.0f * static_cast<float>(common) / static_cast<float>(n + m) : 0;
}

bool Comparison::pair(int ia, int ib, const char* how, float least) {
    Unit& a = a_.units[static_cast<size_t>(ia)];
    Unit& b = b_.units[static_cast<size_t>(ib)];
    if (a.pair >= 0 || b.pair >= 0) return false;
    align(a, b);
    if (!a.same && a.likeness < least) { a.partner.clear(); return false; }
    a.pair = ib;
    b.pair = ia;
    a.how = how;
    return true;
}

void Comparison::pair_unique() {
    std::unordered_map<uint64_t, std::vector<int>> in_a, in_b;
    for (int i = 0; i < static_cast<int>(a_.units.size()); ++i) in_a[a_.units[static_cast<size_t>(i)].hash].push_back(i);
    for (int i = 0; i < static_cast<int>(b_.units.size()); ++i) in_b[b_.units[static_cast<size_t>(i)].hash].push_back(i);
    for (const auto& [hash, those] : in_a) {
        const auto it = in_b.find(hash);
        const Unit& u = a_.units[static_cast<size_t>(those[0])];
        if (those.size() == 1 && it != in_b.end() && it->second.size() == 1 && u.last - u.first >= 4)      // (shorter ones are alike by chance)
            unique_ += pair(those[0], it->second[0], "unique", 0);
    }
}

int Comparison::pair_called() {
    int added = 0;
    for (bool again = true; again;) {
        again = false;
        // For every unit of A not paired yet: how often each unit of B is used where it is; and the other way round.
        std::vector<std::map<int, int>> candidates(a_.units.size());
        std::map<int, std::map<int, int>> back;
        for (const Unit& a : a_.units) {
            if (a.pair < 0) continue;
            const Unit& b = b_.units[static_cast<size_t>(a.pair)];
            for (int k = 0; k < static_cast<int>(a.partner.size()); ++k) {
                if (a.partner[static_cast<size_t>(k)] < 0) continue;
                const Instruction& x = a_.instructions[static_cast<size_t>(a.first + k)];
                const Instruction& y = b_.instructions[static_cast<size_t>(b.first + a.partner[static_cast<size_t>(k)])];
                if (x.numbers != y.numbers) continue;
                for (uint32_t q = 0; q < x.numbers; ++q) {
                    const Number& nx = a_.numbers[x.first_number + q];
                    const Number& ny = b_.numbers[y.first_number + q];
                    if (!nx.address || !ny.address) continue;
                    const auto ua = a_.unit_at.find(nx.value);
                    const auto ub = b_.unit_at.find(ny.value);
                    if (ua == a_.unit_at.end() || ub == b_.unit_at.end()) continue;
                    if (a_.units[static_cast<size_t>(ua->second)].pair >= 0 || b_.units[static_cast<size_t>(ub->second)].pair >= 0) continue;
                    ++candidates[static_cast<size_t>(ua->second)][ub->second];
                    ++back[ub->second][ua->second];
                }
            }
        }
        for (int ia = 0; ia < static_cast<int>(a_.units.size()); ++ia) {
            const auto& mine = candidates[static_cast<size_t>(ia)];
            if (mine.empty() || a_.units[static_cast<size_t>(ia)].pair >= 0) continue;
            int best = -1, votes = 0, second = 0;
            for (const auto& [ib, n] : mine) {
                if (n > votes) { second = votes; votes = n; best = ib; } else if (n > second) second = n;
            }
            if (second * 2 > votes) continue;                // (not clearly one)
            int back_best = -1, back_votes = 0;
            for (const auto& [ja, n] : back[best])
                if (n > back_votes) { back_votes = n; back_best = ja; }
            if (back_best != ia) continue;                   // (and that one is used mostly here)
            if (pair(ia, best, "called", 0.35f)) { ++added; again = true; }
        }
    }
    return added;
}

int Comparison::pair_in_order() {
    int added = 0;
    const int na = static_cast<int>(a_.units.size()), nb = static_cast<int>(b_.units.size());
    const auto ua = [&](int i) -> Unit& { return a_.units[static_cast<size_t>(i)]; };
    const auto ub = [&](int i) -> Unit& { return b_.units[static_cast<size_t>(i)]; };
    for (int i = 0; i < na;) {
        if (ua(i).pair >= 0) { ++i; continue; }
        int j = i;
        while (j < na && ua(j).pair < 0) ++j;                // [i, j): a run of units without a pair
        const int lo = i ? ua(i - 1).pair : -1, hi = j < na ? ua(j).pair : nb;
        if (lo < hi) {
            std::vector<int> free;
            for (int k = lo + 1; k < hi; ++k)
                if (ub(k).pair < 0) free.push_back(k);
            if (static_cast<int>(free.size()) == j - i) {
                for (int k = 0; k < j - i; ++k) {
                    const int to = free[static_cast<size_t>(k)];
                    if (ua(i + k).hash == ub(to).hash ? pair(i + k, to, "order", 0) : pair(i + k, to, "order~", 0.6f)) ++added;
                }
            } else {
                // Not as many: those with the same code, in order.
                size_t from = 0;
                for (int k = i; k < j; ++k)
                    for (size_t g = from; g < free.size(); ++g)
                        if (ua(k).hash == ub(free[g]).hash) {
                            if (pair(k, free[g], "order=", 0)) ++added;
                            from = g + 1;
                            break;
                        }
            }
        }
        i = j;
    }
    return added;
}

int Comparison::pair_alike() {
    int added = 0;
    std::vector<int> free_a, free_b;
    for (int i = 0; i < static_cast<int>(a_.units.size()); ++i)
        if (a_.units[static_cast<size_t>(i)].pair < 0 && a_.units[static_cast<size_t>(i)].last - a_.units[static_cast<size_t>(i)].first >= 8) free_a.push_back(i);
    for (int i = 0; i < static_cast<int>(b_.units.size()); ++i)
        if (b_.units[static_cast<size_t>(i)].pair < 0 && b_.units[static_cast<size_t>(i)].last - b_.units[static_cast<size_t>(i)].first >= 8) free_b.push_back(i);
    if (free_a.size() * free_b.size() > 400000) return 0;    // (too many to try each with each)
    std::vector<std::pair<float, std::pair<int, int>>> all;
    for (int ia : free_a)
        for (int ib : free_b) {
            const Unit& b = b_.units[static_cast<size_t>(ib)];
            const int n = a_.units[static_cast<size_t>(ia)].last - a_.units[static_cast<size_t>(ia)].first, m = b.last - b.first;
            if (n > m * 2 || m > n * 2) continue;
            Unit trial = a_.units[static_cast<size_t>(ia)];
            align(trial, b);
            if (trial.likeness >= 0.75f) all.push_back({trial.likeness, {ia, ib}});
        }
    std::sort(all.rbegin(), all.rend());
    for (const auto& [likeness, which] : all)
        if (pair(which.first, which.second, "alike", 0.75f)) ++added;
    return added;
}

// ---- the votes ----

uint32_t Comparison::Votes::winner(int* count) const {
    uint32_t best = 0;
    *count = 0;
    for (const auto& [address, n] : to)
        if (n > *count) { *count = n; best = address; }
    return best;
}

void Comparison::count_votes() {
    const auto vote = [&](uint32_t a, uint32_t b, int weight) {
        Votes& v = votes_[a];
        v.to[b] += weight;
        v.total += weight;
    };
    for (const Unit& a : a_.units) {
        instructions_ += static_cast<size_t>(a.last - a.first);
        if (a.pair < 0) continue;
        ++paired_;
        same_ += a.same;
        const Unit& b = b_.units[static_cast<size_t>(a.pair)];
        vote(a.from, b.from, 5);
        for (int k = 0; k < static_cast<int>(a.partner.size()); ++k) {
            if (a.partner[static_cast<size_t>(k)] < 0) continue;
            ++instructions_paired_;
            const Instruction& x = a_.instructions[static_cast<size_t>(a.first + k)];
            const Instruction& y = b_.instructions[static_cast<size_t>(b.first + a.partner[static_cast<size_t>(k)])];
            if (x.numbers != y.numbers) continue;
            for (uint32_t q = 0; q < x.numbers; ++q) {
                const Number& nx = a_.numbers[x.first_number + q];
                const Number& ny = b_.numbers[y.first_number + q];
                if (nx.address != ny.address || nx.value == UNKNOWN || ny.value == UNKNOWN) continue;
                if (nx.address) vote(nx.value, ny.value, a.same ? 2 : 1);
                else if (nx.value != ny.value && nx.value < a_.image->size && ny.value < b_.image->size) vote(nx.value, ny.value, 1);
            }
        }
    }
    for (const auto& [a, v] : votes_) {
        int n;
        const uint32_t b = v.winner(&n);
        if (n * 10 >= v.total * 9) sure_[a] = b;
    }
}

// ---- the answers ----

// An address in A's code: the same instruction of the unit's pair.
bool Comparison::in_code(uint32_t at, Answer* r) const {
    const int ia = a_.unit_of(at);
    const auto it = a_.instruction_at.find(at);
    if (ia < 0 || it == a_.instruction_at.end()) {
        r->how = "code: not at an instruction of a known unit";
        return false;
    }
    const Unit& a = a_.units[static_cast<size_t>(ia)];
    if (a.pair < 0) {
        r->how = format("code: unit %06X has no match", a.from);
        return false;
    }
    const Unit& b = b_.units[static_cast<size_t>(a.pair)];
    const int k = it->second - a.first;
    if (k >= static_cast<int>(a.partner.size()) || a.partner[static_cast<size_t>(k)] < 0) {
        r->how = format("code: in matched unit %06X->%06X (sim %.2f) but this instruction has no partner", a.from, b.from, a.likeness);
        return false;
    }
    r->to = b_.instructions[static_cast<size_t>(b.first + a.partner[static_cast<size_t>(k)])].at;
    r->found = true;
    r->check = !a.same;
    const uint8_t* pa = a_.image->bytes(at, 16);
    const uint8_t* pb = b_.image->bytes(r->to, 16);
    std::string bytes;
    if (pa && pb && memcmp(pa, pb, 16) != 0)
        for (int i = 0; i < 16; ++i) bytes += format(" %02X", pb[i]);
    r->other_bytes = !bytes.empty();
    r->how = format("code %s%s sim=%.2f fn=%06X+%X->%06X+%X%s", a.how, a.same ? " same" : " CHANGED", a.likeness, a.from, at - a.from, b.from,
                    r->to - b.from, bytes.empty() ? " bytes16=same" : " bytes16:") + bytes;
    return true;
}

// Any other address: where the votes say; with none, as far from its neighbours as it was.
void Comparison::by_votes(uint32_t at, Answer* r) const {
    const auto v = votes_.find(at);
    if (v != votes_.end()) {
        int n;
        r->to = v->second.winner(&n);
        r->found = true;
        r->how += format("%svotes %d/%d", r->how.empty() ? "" : " | ", n, v->second.total);
    }
    // The nearest addresses below and above that are sure, and how far they moved.
    auto up = sure_.lower_bound(at);
    long long below = 0, above = 0, shift_below = 0, shift_above = 0;
    bool has_below = false, has_above = false;
    if (up != sure_.begin()) {
        auto lo = std::prev(up);
        if (lo->first == at && lo != sure_.begin()) lo = std::prev(lo);
        if (lo->first != at) {
            has_below = true;
            below = static_cast<long long>(at) - lo->first;
            shift_below = static_cast<long long>(lo->second) - lo->first;
        }
    }
    if (up != sure_.end() && up->first == at) ++up;
    if (up != sure_.end()) {
        has_above = true;
        above = static_cast<long long>(up->first) - at;
        shift_above = static_cast<long long>(up->second) - up->first;
    }
    if (r->found) {
        if (a_.image->is_code(at)) return;        // (code is not laid out like data: its neighbours say nothing)
        const long long mine = static_cast<long long>(r->to) - at;
        const bool odd = !((has_below && shift_below == mine) || (has_above && shift_above == mine));
        r->check |= odd;
        r->how += format(" shift %+lld (below -0x%llX: %+lld, above +0x%llX: %+lld)%s", mine, below, shift_below, above, shift_above, odd ? " ODD" : "");
        return;
    }
    const char* then = r->how.empty() ? "" : " | ";
    if (has_below && has_above && shift_below == shift_above) {
        r->to = static_cast<uint32_t>(at + shift_below);
        r->found = true;
        r->how += format("%sbetween -0x%llX and +0x%llX, both shifted %+lld", then, below, above, shift_below);
    } else if (has_below && has_above) {
        r->to = static_cast<uint32_t>(at + (below <= above ? shift_below : shift_above));
        r->found = r->check = true;
        r->how += format("%sGUESS: below -0x%llX shifted %+lld, above +0x%llX shifted %+lld", then, below, shift_below, above, shift_above);
    } else if (has_below) {
        r->to = static_cast<uint32_t>(at + shift_below);
        r->found = r->check = true;
        r->how += format("%sGUESS: only below -0x%llX shifted %+lld", then, below, shift_below);
    }
}

Answer Comparison::where(uint32_t at) const {
    Answer r;
    r.from = at;
    if (a_.image->is_code(at) && !in_code(at, &r)) r.check = true;
    if (!r.found) by_votes(at, &r);
    if (!r.found) r.check = true;
    const Section* sa = a_.image->section(at);
    const Section* sb = r.found ? b_.image->section(r.to) : nullptr;
    // (tables of function pointers are in a section of their own in some builds, in the read-only data in others)
    if (sa && sb && sa->name != sb->name && !(sa->name == ".fptable" || sb->name == "_RDATA")) {
        r.note = "SECTION DIFFERS";
        r.check = true;
    }
    return r;
}

void Comparison::print_summary(FILE* out, bool details, const std::function<std::string(uint32_t)>& name_in_b) const {
    const auto read = [&](const char* label, const Code& code) {
        fprintf(out, "%s: %zu instructions, %zu functions with unwind data (%d not at an instruction), %zu units (%d other starts not at an instruction)\n",
                label, code.instructions.size(), code.image->functions.size(), code.functions_off, code.units.size(), code.starts_off);
    };
    read("A", a_);
    read("B", b_);
    fprintf(out, "matched %zu of %zu units of A (%zu the same instructions; unique %d, called %d, order %d, alike %d); %zu of %zu instructions; B has %zu units\n",
            paired_, a_.units.size(), same_, unique_, called_, in_order_, alike_, instructions_paired_, instructions_, b_.units.size());
    if (!details) return;
    for (const Unit& a : a_.units)
        if (a.pair < 0 && a.last - a.first >= 6) fprintf(out, "  no match: A %06X (%d instructions)\n", a.from, a.last - a.first);
    for (const Unit& b : b_.units)
        if (b.pair < 0 && b.last - b.first >= 6) fprintf(out, "  no match: B %06X (%d instructions) %s\n", b.from, b.last - b.first, name_in_b(b.from).c_str());
}

std::string Comparison::instruction_text(const Code& code, int index) const {
    if (index < 0 || index >= static_cast<int>(code.instructions.size())) return {};
    const Instruction& x = code.instructions[static_cast<size_t>(index)];
    std::string s = format("%06X ", x.at);
    const uint32_t length = index + 1 < static_cast<int>(code.instructions.size()) ? code.instructions[static_cast<size_t>(index) + 1].at - x.at : 1;
    if (const uint8_t* p = code.image->bytes(x.at, std::min(length, 15u)))
        for (uint32_t j = 0; j < length && j < 15; ++j) s += format("%02X", p[j]);
    s += "  " + shapes_.text(x.shape);
    for (uint32_t j = 0; j < x.numbers; ++j) s += format(" {%X}", code.numbers[x.first_number + j].value);
    std::replace(s.begin(), s.end(), '\t', ' ');
    return s;
}

std::vector<std::string> Comparison::side_by_side(uint32_t at, const Answer& answer) const {
    std::vector<std::string> lines;
    const auto ia = a_.instruction_at.find(at);
    if (!a_.image->is_code(at) || ia == a_.instruction_at.end()) return lines;
    const auto ib = answer.found ? b_.instruction_at.find(answer.to) : b_.instruction_at.end();
    for (int i = -2; i < 10; ++i)
        lines.push_back(format("%-84s| %s", instruction_text(a_, ia->second + i).c_str(),
                               ib == b_.instruction_at.end() ? "" : instruction_text(b_, ib->second + i).c_str()));
    return lines;
}

}  // namespace xmap
