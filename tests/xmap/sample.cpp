// A small program for xmap_test.ps1, built twice as the game is: the second build (-DOTHER) has a variable and a function
// more in front of the rest, so that every address moves, and one function that does a little more. Everything is exported,
// so the test knows where each thing really is in both. No C library: only what is written here is in the code.
#define API extern "C" __declspec(dllexport)
#define ALONE __attribute__((noinline))

#ifdef OTHER
API int added_number = 7;
#endif
API int counter = 3;
API int limit = 100;
API int table[16] = {1};
API int never_used = 42;           // nothing reads it: found only by where its neighbours went

#ifdef OTHER
API ALONE int added(int a) { return a * 5 + added_number; }
#endif

API ALONE int clamp(int v) {
    if (v < 0) return 0;
    if (v > limit) return limit;
    return v;
}

API ALONE int sum(const int* p, int n) {
    int s = 0;
    for (int i = 0; i < n; ++i) s += p[i] ^ i;
    return s;
}

API ALONE void fill(int v) {
    for (int i = 0; i < 16; ++i) table[i] = v * (i + 3);
}

API ALONE int step() {
    counter = clamp(counter + 1);
    fill(counter);
    return sum(table, 16);
}

API ALONE int changed(int a) {
#ifdef OTHER
    return clamp(a) * 3 + counter - (limit >> 2);
#else
    return clamp(a) * 3 + counter;
#endif
}

API ALONE int twice(int a) { return step() + changed(a) + changed(a + 1); }

// What the compiler does when it knows a function inside out: the caller keeps a value in r10, which any function may
// change, across a call to one that does not. The second pair is the same, but there the function does change it.
API __attribute__((naked)) int leaf(int) {
    asm("leal 1(%rcx), %eax\n"
        "retq\n");
}
API __attribute__((naked)) int keeps_r10() {
    asm("subq $0x28, %rsp\n"
        "movl $5, %r10d\n"
        "movl $1, %ecx\n"
        "callq leaf\n"
        "addl %r10d, %eax\n"
        "addq $0x28, %rsp\n"
        "retq\n");
}
API __attribute__((naked)) int leaf_changing(int) {
    asm("movl $2, %r10d\n"
        "leal 1(%rcx), %eax\n"
        "retq\n");
}
API __attribute__((naked)) int keeps_nothing() {
    asm("subq $0x28, %rsp\n"
        "movl $5, %r10d\n"
        "movl $1, %ecx\n"
        "callq leaf_changing\n"
        "addl %r10d, %eax\n"
        "addq $0x28, %rsp\n"
        "retq\n");
}

API int __stdcall DllMainCRTStartup(void*, unsigned, void*) { return twice(1) + keeps_r10() + keeps_nothing() > 0; }
