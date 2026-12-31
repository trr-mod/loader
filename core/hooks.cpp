// From Tomb Raider Remastered Remastered (src/proxy.cpp; linerec, MIT).
#include "hooks.h"

#include <cstring>
#include <initializer_list>

#include "../common/util.h"

namespace trml {

namespace {

// Executable memory within reach of a rel32 jump from target.
uint8_t* alloc_near(const uint8_t* target, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity, t = reinterpret_cast<uintptr_t>(target);
    for (uintptr_t d = gran; d < 0x70000000u; d += gran)
        for (int up = 0; up < 2; ++up) {
            uintptr_t a = up ? t + d : (t > d ? t - d : 0);
            a &= ~(gran - 1);
            if (!a) continue;
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
                return static_cast<uint8_t*>(p);
        }
    return nullptr;
}

// A function may begin by reading through rip: mov or lea of a 64-bit register (48 or 4C; 8B or 8D; mod 00, r/m 101; the distance).
// Such an instruction is 7 bytes, and says how far what it reads is from itself.
bool through_rip(const uint8_t* code, size_t n) {
    return n >= 7 && (code[0] == 0x48 || code[0] == 0x4C) && (code[1] == 0x8B || code[1] == 0x8D) && (code[2] & 0xC7) == 0x05;
}

void write_jump(uint8_t* at, const void* to) {   // mov rax, to; jmp rax (12 bytes; rax is free at a function's entry)
    at[0] = 0x48;
    at[1] = 0xB8;
    memcpy(at + 2, &to, 8);
    at[10] = 0xFF;
    at[11] = 0xE0;
}
void write_clean_jump(uint8_t* at, const void* to) {   // jmp [rip]; then the address (14 bytes; no register is changed)
    at[0] = 0xFF;
    at[1] = 0x25;
    memset(at + 2, 0, 4);
    memcpy(at + 6, &to, 8);
}

bool write_code(uint8_t* at, const uint8_t* bytes, size_t n) {
    DWORD old;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) {
        log("hook: VirtualProtect failed (%lu)", GetLastError());
        return false;
    }
    memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return true;
}

// Calls hook as the game called the function, and gives back the registers as they were: rcx, rdx, r8 to r11, xmm0 to xmm5, and
// rax unless the result is there (kept 1; in xmm0: kept 2). Returns its size.
size_t write_keeper(uint8_t* at, const void* hook, int kept) {
    uint8_t* p = at;
    const auto put = [&](std::initializer_list<uint8_t> bytes) { for (const uint8_t b : bytes) *p++ = b; };
    const auto put32 = [&](uint32_t v) { memcpy(p, &v, 4); p += 4; };
    // The caller's return address is on top: with seven registers pushed the stack is aligned again. Then, from the bottom: room
    // for what hook's own callees save (32), the copy of eight arguments (64), the six xmm (96).
    put({0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53});   // push rax, rcx, rdx, r8, r9, r10, r11
    put({0x48, 0x81, 0xEC}), put32(0xC0);                                        // sub rsp, 0xC0
    for (uint8_t i = 0; i < 6; ++i) put({0x0F, 0x11, static_cast<uint8_t>(0x84 | i << 3), 0x24}), put32(0x60 + 16u * i);   // movups [rsp + ...], xmm
    for (uint32_t k = 0; k < 8; ++k) {               // where the function would find its fifth argument: 0x28 above the return address
        put({0x48, 0x8B, 0x84, 0x24}), put32(0xC0 + 56 + 0x28 + 8 * k);          // mov rax, [rsp + ...]
        put({0x48, 0x89, 0x84, 0x24}), put32(0x20 + 8 * k);                      // mov [rsp + ...], rax
    }
    put({0x48, 0xB8}), memcpy(p, &hook, 8), p += 8;                              // mov rax, hook
    put({0xFF, 0xD0});                                                           // call rax
    for (uint8_t i = kept == 2 ? 1 : 0; i < 6; ++i) put({0x0F, 0x10, static_cast<uint8_t>(0x84 | i << 3), 0x24}), put32(0x60 + 16u * i);
    put({0x48, 0x81, 0xC4}), put32(0xC0);                                        // add rsp, 0xC0
    put({0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59});           // pop r11, r10, r9, r8, rdx, rcx
    if (kept == 1) put({0x48, 0x8D, 0x64, 0x24, 0x08});                          // lea rsp, [rsp + 8]: rax is the result
    else put({0x58});                                                            // pop rax
    put({0xC3});
    return static_cast<size_t>(p - at);
}
constexpr size_t BLOCK = 512;                     // the original's start in its first 32 bytes, then what the game jumps to

}  // namespace

bool patch_call(uint8_t* site, const void* expected, const void* hook) {
    int32_t rel;
    memcpy(&rel, site + 1, 4);
    if (site[0] != 0xE8 || site + 5 + rel != expected) {
        log("hook: the call at %p is not the expected one (another mod?)", static_cast<void*>(site));
        return false;
    }
    uint8_t* stub = alloc_near(site, 32);
    if (!stub) {
        log("hook: no memory near the game's code");
        return false;
    }
    write_jump(stub, hook);
    rel = static_cast<int32_t>(stub - (site + 5));
    return write_code(site + 1, reinterpret_cast<const uint8_t*>(&rel), 4);
}

bool patch_entry(uint8_t* fn, const uint8_t* expect, size_t stolen, const void* hook, void** original, int kept) {
    if (stolen < 5 || stolen > 16 || kept > 2) return false;
    if (memcmp(fn, expect, stolen) != 0) {
        log("hook: the code at %p is not the expected one (another mod?)", static_cast<void*>(fn));
        return false;
    }
    uint8_t* blk = alloc_near(fn, BLOCK);
    if (!blk) {
        log("hook: no memory near the game's code");
        return false;
    }
    memcpy(blk, fn, stolen);                       // the original: its first instructions, then on into the function
    if (through_rip(fn, stolen)) {                 // (the copy is elsewhere: the distance is put right)
        int32_t far_;
        memcpy(&far_, fn + 3, 4);
        const int64_t moved = far_ + (fn - blk);
        far_ = static_cast<int32_t>(moved);
        if (far_ != moved) {
            log("hook: the code at %p reads too far from its copy", static_cast<void*>(fn));
            VirtualFree(blk, 0, MEM_RELEASE);
            return false;
        }
        memcpy(blk + 3, &far_, 4);
    }
    write_clean_jump(blk + stolen, fn + stolen);   // (the instructions before it may have left something in any register)
    if (kept < 0) write_clean_jump(blk + 32, hook);
    else write_keeper(blk + 32, hook, kept);
    uint8_t jump[16];
    memset(jump, 0x90, sizeof jump);
    jump[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(blk + 32 - (fn + 5));
    memcpy(jump + 1, &rel, 4);
    *original = blk;                               // before the hook can run
    return write_code(fn, jump, stolen);
}

}  // namespace trml
