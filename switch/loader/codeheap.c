/* A first fit allocator over the code region of the loader. */
#include "codeheap.h"

#include <stdint.h>

/* Sits in front of each block. The size counts the header. */
struct Block {
    size_t size;
    size_t used;
};

enum { kAlignment = sizeof(struct Block) };
_Static_assert(kAlignment == 16, "code blocks are aligned to 16 bytes");

static const struct HostApi *host;
static uint32_t heapLock;

static struct Block *first(void) {
    return (struct Block *)host->codeWritable;
}

static struct Block *next(struct Block *block) {
    return (struct Block *)((unsigned char *)block + block->size);
}

static int inside(struct Block *block) {
    return (unsigned char *)block < host->codeWritable + host->codeSize;
}

void codeHeapStart(const struct HostApi *api) {
    host = api;
    if (host->codeSize >= kAlignment) {
        first()->size = host->codeSize & ~(size_t)(kAlignment - 1);
        first()->used = 0;
    }
}

void *codeAllocate(size_t size) {
    if (size > host->codeSize) {
        return NULL;
    }
    size_t needed = (size + sizeof(struct Block) + kAlignment - 1) & ~(size_t)(kAlignment - 1);
    void *code = NULL;
    host->lock(&heapLock);
    // ponytail: linear walk, keep free lists if block compilation shows up in a profile.
    for (struct Block *block = first(); host->codeSize != 0 && inside(block); block = next(block)) {
        if (block->used) {
            continue;
        }
        while (inside(next(block)) && !next(block)->used) {
            block->size += next(block)->size;
        }
        if (block->size < needed) {
            continue;
        }
        if (block->size - needed > sizeof(struct Block)) {
            size_t rest = block->size - needed;
            block->size = needed;
            next(block)->size = rest;
            next(block)->used = 0;
        }
        block->used = 1;
        code = host->codeExecutable + ((unsigned char *)(block + 1) - host->codeWritable);
        break;
    }
    host->unlock(&heapLock);
    return code;
}

void *codeWritable(const void *code) {
    return host->codeWritable + ((const unsigned char *)code - host->codeExecutable);
}

void codeRelease(void *code) {
    if (code == NULL) {
        return;
    }
    host->lock(&heapLock);
    ((struct Block *)codeWritable(code) - 1)->used = 0;
    host->unlock(&heapLock);
}

void codeCommit(const void *code, size_t size) {
    host->commitCode((size_t)((const unsigned char *)code - host->codeExecutable), size);
}
