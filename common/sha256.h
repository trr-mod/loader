// The SHA-256 of a file (sha256.cpp).
#pragma once
#include <cstdint>

namespace trml {

bool sha256_file(const wchar_t* path, uint8_t out[32]);   // false: it cannot be opened or read

}  // namespace trml
