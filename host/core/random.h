#pragma once

#include <stddef.h>

#ifdef __SWITCH__
/** Fills the buffer with random bytes from the console's generator. */
extern "C" void HostRandomBytes(unsigned char *pBuffer, size_t nSize);
#else
#include <openssl/rand.h>

inline void HostRandomBytes(unsigned char *pBuffer, size_t nSize) {
    RAND_bytes(pBuffer, static_cast<int>(nSize));
}
#endif
