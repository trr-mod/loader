// From Tomb Raider Remastered Remastered (src/proxy.cpp; linerec, MIT).
#include "hooks.h"

#include <cstring>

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

void write_jump(uint8_t* at, const void* to) {   // mov rax, to; jmp rax (12 bytes; rax is free at a function's entry)
    at[0] = 0x48;
    at[1] = 0xB8;
    memcpy(at + 2, &to, 8);
    at[10] = 0xFF;
    at[11] = 0xE0;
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

bool patch_entry(uint8_t* fn, const uint8_t* expect, size_t stolen, const void* hook, void** original) {
    if (stolen < 5 || stolen > 16) return false;
    if (memcmp(fn, expect, stolen) != 0) {
        log("hook: the code at %p is not the expected one (another mod?)", static_cast<void*>(fn));
        return false;
    }
    uint8_t* blk = alloc_near(fn, 64);
    if (!blk) {
        log("hook: no memory near the game's code");
        return false;
    }
    memcpy(blk, fn, stolen);                       // the original: its first instructions, then on into the function
    write_jump(blk + stolen, fn + stolen);
    write_jump(blk + 32, hook);
    uint8_t jump[16];
    memset(jump, 0x90, sizeof jump);
    jump[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(blk + 32 - (fn + 5));
    memcpy(jump + 1, &rel, 4);
    *original = blk;                               // before the hook can run
    return write_code(fn, jump, stolen);
}

}  // namespace trml
