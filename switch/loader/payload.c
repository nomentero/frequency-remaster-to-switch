#include <stdint.h>
#include <stdlib.h>

#include "codeheap.h"
#include "payload.h"

extern char dataStart[];
extern char imageEnd[];
extern void (*initArrayStart[])(void);
extern void (*initArrayEnd[])(void);
extern char *fake_heap_start;
extern char *fake_heap_end;
int payloadTest(const struct HostApi *host);
int threadTest(const struct HostApi *host);
int startRuntime(const struct HostApi *host);

static char stack[0x10000] __attribute__((aligned(16)));
static const char kSerial[] = "SCUS_971.25";

enum { kSerialLength = sizeof(kSerial) - 1, kChunk = 0x100000, kSearchLimit = 64 };

static int heapWorks(const struct HostApi *host) {
    volatile unsigned char *heap = host->heap;
    for (size_t offset = 0; offset < host->heapSize; offset += 0x1000) {
        heap[offset] = (unsigned char)(offset >> 12);
    }
    for (size_t offset = 0; offset < host->heapSize; offset += 0x1000) {
        if (heap[offset] != (unsigned char)(offset >> 12)) {
            return 0;
        }
    }
    return 1;
}

static int includesSerial(const unsigned char *bytes, size_t size) {
    for (size_t start = 0; start + kSerialLength <= size; start++) {
        size_t matched = 0;
        while (matched < kSerialLength && bytes[start + matched] == (unsigned char)kSerial[matched]) {
            matched++;
        }
        if (matched == kSerialLength) {
            return 1;
        }
    }
    return 0;
}

/* Runs two AArch64 instructions that return a constant, then rewrites the constant. */
static int codeWorks(const struct HostApi *host) {
    static const uint32_t kReturnConstant = 0x52800000; // movz w0, #0
    static const uint32_t kReturn = 0xd65f03c0;         // ret
    codeHeapStart(host);
    for (int round = 0; round < 1000; round++) {
        uint32_t *code = codeAllocate(2 * sizeof(uint32_t));
        if (code == NULL) {
            return 0;
        }
        uint32_t *writable = codeWritable(code);
        int (*function)(void) = (int (*)(void))code;
        for (int value = round; value < round + 2; value++) {
            writable[0] = kReturnConstant | ((uint32_t)value << 5);
            writable[1] = kReturn;
            codeCommit(code, 2 * sizeof(uint32_t));
            if (function() != value) {
                return 0;
            }
        }
        if (round % 2 == 0) {
            codeRelease(code);
        }
    }
    return 1;
}

static void startLibraries(const struct HostApi *host) {
    fake_heap_start = (char *)host->heap;
    fake_heap_end = (char *)host->heap + host->heapSize;
    for (void (**constructor)(void) = initArrayStart; constructor < initArrayEnd; constructor++) {
        (*constructor)();
    }
}

#ifdef FREQUENCY_GAME
int SwitchForwardStart(const struct HostApi *host);
int main(int argc, char **argv);

static int payloadMain(const struct HostApi *host) {
    if (!startRuntime(host)) {
        host->report("arranque: MAL", 0);
        return 0;
    }
    startLibraries(host);
    codeHeapStart(host);
    if (!SwitchForwardStart(host)) {
        host->report("SDL: MAL", 0);
        return 0;
    }
    char name[] = "frequency";
    char *arguments[] = {name, NULL};
    int status = main(1, arguments);
    host->report("el juego termina", status);
    return status == 0;
}
#else
static int payloadMain(const struct HostApi *host) {
    host->report("memoria baja MB", (long)(host->heapSize >> 20));
    if (!heapWorks(host)) {
        host->report("memoria: MAL", 0);
        return 0;
    }
    host->report("memoria: BIEN", 1);

    if (!startRuntime(host)) {
        host->report("arranque: MAL", 0);
        return 0;
    }
    startLibraries(host);
    if (!payloadTest(host)) {
        host->report("librerias C y C++: MAL", 0);
        return 0;
    }
    host->report("librerias C y C++: BIEN", 1);
    if (!threadTest(host)) {
        host->report("varias tareas: MAL", 0);
        return 0;
    }
    host->report("varias tareas: BIEN", 1);

    if (!codeWorks(host)) {
        host->report("codigo generado: MAL", (long)(host->codeSize >> 20));
        return 0;
    }
    host->report("codigo generado: BIEN", (long)(host->codeSize >> 20));

    if (!host->openDisc()) {
        host->report("disco: no encontrado", 0);
        return 0;
    }

    // The tail of each chunk moves to the front, for a serial that straddles two reads.
    unsigned char *buffer = malloc(kChunk + kSerialLength);
    if (buffer == NULL) {
        host->closeDisc();
        return 0;
    }
    size_t carried = 0;
    int found = 0;
    long total = 0;
    for (int chunk = 0; chunk < kSearchLimit && !found; chunk++) {
        size_t count = host->readDisc(buffer + carried, kChunk);
        if (count == 0) {
            break;
        }
        total += (long)count;
        size_t available = carried + count;
        found = includesSerial(buffer, available);
        carried = available < kSerialLength - 1 ? available : kSerialLength - 1;
        for (size_t index = 0; index < carried; index++) {
            buffer[index] = buffer[available - carried + index];
        }
    }
    host->closeDisc();
    free(buffer);

    host->report("leido KB", total >> 10);
    host->report(found ? "es FreQuency USA: SI" : "es FreQuency USA: NO", found);
    return found;
}
#endif

__attribute__((section(".header"), used)) static const struct PayloadHeader header = {
    payloadMain, dataStart, imageEnd, stack + sizeof(stack),
};
