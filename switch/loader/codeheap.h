#pragma once

#include <stddef.h>

#include "payload.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Memory for code generated at run time. The Switch maps the region twice: code runs at one address
 * and is written through another.
 */
void codeHeapStart(const struct HostApi *host);
/** Returns the executable address of a block aligned to 16 bytes, or NULL when none fits. */
void *codeAllocate(size_t size);
void codeRelease(void *code);
/** The address that writes to the byte at an executable address. */
void *codeWritable(const void *code);
/** Makes the bytes written through codeWritable() visible to instruction fetches. */
void codeCommit(const void *code, size_t size);

#ifdef __cplusplus
}
#endif
