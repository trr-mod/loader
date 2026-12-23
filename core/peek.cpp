#include "peek.h"

#include <cstring>

namespace trml {

namespace {

// The file as it is on the disk: its sections are not where they will be once it is loaded.
struct File {
    const uint8_t* base = nullptr;
    size_t size = 0;
    const IMAGE_NT_HEADERS64* nt = nullptr;

    const uint8_t* raw(size_t at, size_t n) const { return at <= size && n <= size - at ? base + at : nullptr; }
    const uint8_t* at(uint64_t rva, size_t n, size_t* left = nullptr) const {
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
            if (rva < s->VirtualAddress || rva - s->VirtualAddress >= s->SizeOfRawData) continue;
            const size_t in = static_cast<size_t>(rva - s->VirtualAddress), rest = s->SizeOfRawData - in;
            if (left) *left = rest;
            return n <= rest && raw(s->PointerToRawData, s->SizeOfRawData) ? base + s->PointerToRawData + in : nullptr;
        }
        return nullptr;
    }
    const char* text(uint64_t rva) const {         // null: it does not end inside the file
        size_t left = 0;
        const auto* p = reinterpret_cast<const char*>(at(rva, 1, &left));
        return p && memchr(p, 0, left) ? p : nullptr;
    }
    // An address in the file is written for the place the DLL would like to be loaded at.
    bool pointer(const char*& p) const {
        const uint64_t va = reinterpret_cast<uint64_t>(p);
        if (va) p = va < nt->OptionalHeader.ImageBase ? nullptr : text(va - nt->OptionalHeader.ImageBase);
        return p || !va;
    }
};

bool open(HMODULE h, File& f) {
    f.base = reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(h) & ~uintptr_t{3});   // (Windows marks such a handle there)
    MEMORY_BASIC_INFORMATION m;
    if (!f.base || !VirtualQuery(f.base, &m, sizeof m) || m.State != MEM_COMMIT) return false;
    f.size = m.RegionSize;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(f.raw(0, sizeof(IMAGE_DOS_HEADER)));
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0) return false;
    const size_t at = static_cast<size_t>(dos->e_lfanew);
    f.nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(f.raw(at, sizeof(IMAGE_NT_HEADERS64)));
    return f.nt && f.nt->Signature == IMAGE_NT_SIGNATURE && f.nt->FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
           f.nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
           f.raw(at + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + f.nt->FileHeader.SizeOfOptionalHeader,
                 f.nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER));
}

template <class T> T number(const uint8_t* p) {
    T v;
    memcpy(&v, p, sizeof v);
    return v;
}

uint32_t exported(const File& f, const char* name) {   // where it will be; 0: it is not there
    const auto& d = f.nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    const auto* e = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(d.Size ? f.at(d.VirtualAddress, sizeof(IMAGE_EXPORT_DIRECTORY)) : nullptr);
    for (uint64_t i = 0; e && i < e->NumberOfNames; ++i) {
        const uint8_t* n = f.at(e->AddressOfNames + 4 * i, 4);
        const char* s = n ? f.text(number<uint32_t>(n)) : nullptr;
        if (!s) return 0;
        if (strcmp(s, name) != 0) continue;
        const uint8_t* o = f.at(e->AddressOfNameOrdinals + 2 * i, 2);
        const uint8_t* a = o ? f.at(e->AddressOfFunctions + 4ull * number<uint16_t>(o), 4) : nullptr;
        return a ? number<uint32_t>(a) : 0;
    }
    return 0;
}

}  // namespace

void peek(HMODULE file, Peek& out) {
    out = {};
    File f;
    if (!open(file, f)) return;
    out.x64 = true;
    const uint32_t info = exported(f, "trml_mod_info");
    out.info = info != 0;
    out.init = exported(f, "trml_mod_init") != 0;
    // TRML_MOD returns the address of a constant: lea rax, [rip + ...]; ret. Anything else is not followed.
    const uint8_t* code = info ? f.at(info, 8) : nullptr;
    if (!code || code[0] != 0x48 || code[1] != 0x8D || code[2] != 0x05 || code[7] != 0xC3) return;
    const uint8_t* p = f.at(info + 7 + static_cast<int64_t>(number<int32_t>(code + 3)), sizeof(TrmlModInfo));
    if (!p) return;
    TrmlModInfo i = number<TrmlModInfo>(p);
    if (i.size < sizeof i || !f.pointer(i.id) || !f.pointer(i.name) || !f.pointer(i.version) || !f.pointer(i.author)) return;
    out.read = i;
    out.about = &out.read;
}

}  // namespace trml
