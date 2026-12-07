#pragma once

#include <stddef.h>
#include <stdint.h>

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

    void (*lock)(uint32_t *lock);
    int (*tryLock)(uint32_t *lock);
    void (*unlock)(uint32_t *lock);
    void (*lockRecursive)(void *lock);
    int (*tryLockRecursive)(void *lock);
    void (*unlockRecursive)(void *lock);
    /** Returns non-zero on a timeout. */
    int (*wait)(uint32_t *condition, uint32_t *lock, uint64_t timeoutNanoseconds);
    /** A count of -1 wakes every waiter. */
    void (*wake)(uint32_t *condition, int count);
    /** Runs entry on a new thread with the stack ending at stackTop. */
    void *(*startThread)(void *(*entry)(void *), void *argument, void *stackTop);
    void (*joinThread)(void *thread);
    void (*exitThread)(void);
    int (*createKey)(uint32_t *key, void (*destructor)(void *));
    void (*setKey)(uint32_t key, void *value);
    void *(*getKey)(uint32_t key);
    void (*deleteKey)(uint32_t key);
    void (*sleep)(uint64_t nanoseconds);
    uint64_t (*nanoseconds)(void);

    /** The two views of the code region. The size is 0 when the console refuses the region. */
    unsigned char *codeWritable;
    unsigned char *codeExecutable;
    size_t codeSize;
    /** Flushes the caches for a range of the code region. */
    void (*commitCode)(size_t offset, size_t size);
    /** Returns the address of a function of the video driver, or NULL. */
    void *(*getProcAddress)(const char *name);
    /** Maps zeroed, writable memory at a fixed address, for the registers of the console. */
    /** Fills the buffer with random bytes. */
    void (*randomBytes)(void *buffer, size_t size);
    int (*mapFixedMemory)(unsigned long address, size_t size);
};

/** Adds the lock and thread services, on the loader side. */
void addThreadServices(struct HostApi *host);

/** First bytes of the code. Every address is absolute and page aligned, except entry. */
struct PayloadHeader {
    int (*entry)(const struct HostApi *host);
    /** The data starts here, in the range below 0x10000000, and ends at end. */
    char *dataStart;
    char *end;
    char *stackTop;
};

#ifdef __cplusplus
}
#endif
