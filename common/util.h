// Log, text conversion, a lock, settings files, names of keys. No game access.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

#define TRML_VERSION L"0.10.0"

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

// Runs f(u); false when it crashed or threw (the code in *code). Keeps a broken mod from taking the game down.
bool guarded(void (*f)(void*), void* u, unsigned long* code);

std::string ini_get(const std::wstring& file, const char* section, const char* key);   // "" when there is none
bool ini_set(const std::wstring& file, const char* section, const char* key, const std::string& value);

std::wstring key_name(int vk);             // "F11", "M", "Mouse 4"...; "" for 0
std::string key_id(int vk);                // the same as written in a settings file
int key_parse(const std::string& s);       // and back; -1 = not a key

}  // namespace trml
