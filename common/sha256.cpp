#include "sha256.h"

#include "util.h"

#include <bcrypt.h>

namespace trml {

bool sha256_file(const wchar_t* path, uint8_t out[32]) {
    const HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                 FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE sha = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) &&
              BCRYPT_SUCCESS(BCryptCreateHash(sha, &hash, nullptr, 0, nullptr, 0, 0));
    uint8_t part[16 * 1024];
    DWORD got = 1;
    while (ok && got) {
        ok = ReadFile(f, part, sizeof part, &got, nullptr) != 0;
        if (ok && got) ok = BCRYPT_SUCCESS(BCryptHashData(hash, part, got, 0));
    }
    ok = ok && BCRYPT_SUCCESS(BCryptFinishHash(hash, out, 32, 0));
    if (hash) BCryptDestroyHash(hash);
    if (sha) BCryptCloseAlgorithmProvider(sha, 0);
    CloseHandle(f);
    return ok;
}

}  // namespace trml
