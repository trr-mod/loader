// Where is, in build B of a program, what is at a given address of build A? Both are built from much the same source, so
// most functions are the same instructions with other addresses in them.
//
// The method. Every instruction is reduced to its shape: its text with the addresses and the larger numbers taken out. The
// code is cut into units (a function, or a part of one that is jumped to from elsewhere), and the units of A and B are paired:
//   unique   the only unit with these shapes in A, and the only one in B;
//   called   what two paired units call or use at the same place is a pair too, if most such places agree;
//   order    the units between two pairs, when there are as many on both sides (order~: alike, not the same);
//   alike    what is left, by likeness alone.
// Inside a pair the instructions are aligned (the longest common run of shapes), and every address that two aligned
// instructions have at the same place is a vote: A's address is B's. Data is found by these votes; an address that nothing
// votes for is guessed from its neighbours, and said to be a guess.
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "image.h"

namespace xmap {

// The texts of the shapes, each kept once: instructions are compared by number.
class Shapes {
public:
    enum Kind : uint8_t { OTHER, PADDING, CALL, JUMP, BRANCH };   // (CALL and JUMP: straight to an address)
    uint32_t of(const std::string& text);
    const std::string& text(uint32_t id) const { return texts_[id]; }
    Kind kind(uint32_t id) const { return kinds_[id]; }

private:
    std::unordered_map<std::string, uint32_t> ids_;
    std::vector<std::string> texts_;
    std::vector<Kind> kinds_;
};

struct Number {                    // taken out of an instruction's text
    uint32_t value;                // an address (UNKNOWN: through rip, and the listing does not say where), or a number
    bool address;
};
constexpr uint32_t UNKNOWN = 0xFFFFFFFFu;

struct Instruction {
    uint32_t at, shape;
    uint32_t first_number;         // in Code::numbers
    uint8_t numbers;
};

struct Unit {
    uint32_t from = 0, to = 0;
    int first = 0, last = 0;       // its instructions: [first, last), without the padding after it
    uint64_t hash = 0;             // of their shapes
    int pair = -1;                 // the unit of the other build
    bool same = false;             // the same shapes, one for one
    float likeness = 0;            // 1 = the same
    const char* how = "";          // unique, called, order...
    std::vector<int> partner;      // only in A: instruction k of this unit is instruction partner[k] of its pair, -1 none
};

// An image's code, as it is compared.
struct Code {
    const Image* image = nullptr;
    std::vector<Instruction> instructions;
    std::vector<Number> numbers;
    std::unordered_map<uint32_t, int> instruction_at;
    std::vector<Unit> units;       // in order
    std::unordered_map<uint32_t, int> unit_at;
    int starts_off = 0, functions_off = 0;     // starts of units and of functions that are not at an instruction

    Code(const Image& image, Shapes& shapes);
    int unit_of(uint32_t at) const;            // the unit it is in, -1 none
};

struct Answer {
    uint32_t from = 0, to = 0;
    bool found = false;
    bool check = false;            // found, but not surely: the text says why
    bool other_bytes = false;      // the same instructions, with other bytes in the first 16 (addresses, mostly)
    std::string how;
    std::string note;
};

class Comparison {
public:
    Comparison(const Image& a, const Image& b);
    Answer where(uint32_t at) const;
    // How much was paired; then, with details, the larger units that were not (name_in_b: what B's addresses are called).
    void print_summary(FILE* out, bool details, const std::function<std::string(uint32_t)>& name_in_b) const;
    // The instructions around an address of A beside those around its place in B, for the eye.
    std::vector<std::string> side_by_side(uint32_t at, const Answer& answer) const;

private:
    struct Votes {
        std::map<uint32_t, int> to;
        int total = 0;
        uint32_t winner(int* count) const;
    };
    void pair_unique();
    int pair_called();
    int pair_in_order();
    int pair_alike();
    bool pair(int ia, int ib, const char* how, float least);
    void align(Unit& a, const Unit& b) const;
    void count_votes();
    bool in_code(uint32_t at, Answer* answer) const;
    void by_votes(uint32_t at, Answer* answer) const;
    std::string instruction_text(const Code& code, int index) const;

    Shapes shapes_;
    Code a_, b_;
    int unique_ = 0, called_ = 0, in_order_ = 0, alike_ = 0;
    size_t paired_ = 0, same_ = 0, instructions_paired_ = 0, instructions_ = 0;
    std::map<uint32_t, Votes> votes_;
    std::map<uint32_t, uint32_t> sure_;        // where nine votes in ten agree
};

}  // namespace xmap
