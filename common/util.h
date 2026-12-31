// Log, text conversion, a lock, settings files, names of keys. No game access.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <string>

#define TRML_VERSION L"1.1.1"

namespace trml {

void log_open(const std::wstring& path);   // the last session's is kept as <name>.1.log
void log_to(void (*line)(const char*));      // the lines go there instead (the DLLs share one file)
void log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

std::wstring wide(const char* utf8);       // null: empty
std::string utf8(const std::wstring& s);

class Lock {
public:
    void lock() { AcquireSRWLockExclusive(&l_); }
    void unlock() { ReleaseSRWLockExclusive(&l_); }

private:
    SRWLOCK l_ = SRWLOCK_INIT;
};
struct Hold {
    explicit Hold(Lock& l) : l_(l) { l_.lock(); }
    ~Hold() { l_.unlock(); }
    Hold(const Hold&) = delete;

private:
    Lock& l_;
};

// Less than `ms` have gone by since `when`, a GetTickCount64() that another thread keeps up to date. `when` is read before the clock: the
// other way round it could be the newer of the two, and the difference would be a huge number.
inline bool within(ULONGLONG ms, const std::atomic<ULONGLONG>& when) {
    const ULONGLONG then = when;
    return GetTickCount64() - then < ms;
}

// Runs f(u); false when it crashed or threw (the code in *code). Keeps a broken mod from taking the game down.
bool guarded(void (*f)(void*), void* u, unsigned long* code);

std::string ini_get(const std::wstring& file, const char* section, const char* key);   // "" when there is none
bool ini_set(const std::wstring& file, const char* section, const char* key, const std::string& value);

// A key is a virtual key plus the TRML_CTRL, TRML_SHIFT, TRML_ALT (sdk/trml.h) that are held with it.
std::wstring key_name(int key);            // "F11", "M", "Ctrl+L", "Mouse 4"...; "" for 0
std::string key_id(int key);               // the same as written in a settings file
int key_parse(const std::string& s);       // and back; -1 = not a key
int key_valid(int key);                    // without what makes no sense; 0 = none
// A press of vk with `held` (TRML_CTRL...): how many of those the key asks for, -1 when the press is not of this key.
int key_rank(int key, int vk, int held);

}  // namespace trml
