#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Services and memory the loader lends to the program below 4 GiB. */
struct HostApi {
    void (*report)(const char *text, long value);
    /** Returns non-zero when a disc image is open. */
    int (*openDisc)(void);
    /** Reads the next bytes of the disc image and returns the count, or 0 at the end. */
    size_t (*readDisc)(void *buffer, size_t size);
    void (*closeDisc)(void);
    unsigned char *heap;
    size_t heapSize;
};

/** First bytes of the program image. Every address is absolute and page aligned, except entry. */
struct PayloadHeader {
    int (*entry)(const struct HostApi *host);
    char *readOnlyStart;
    char *dataStart;
    char *end;
    char *stackTop;
};

#ifdef __cplusplus
}
#endif
