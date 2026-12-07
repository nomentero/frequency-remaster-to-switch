#include <stddef.h>

#include "../../switch/loader/payload.h"

// The functions of SDL2 live in the loader. forward.S gives the game a stub for each name in
// switch/forward.txt, and the stub jumps to the address that the loader returns here.
static const char *const kNames[] = {
#include "forward_names.inc"
};

constexpr size_t kCount = sizeof(kNames) / sizeof(kNames[0]);

extern "C" void *forwardTable[kCount];

extern "C" int SwitchForwardStart(const HostApi *host) {
    for (size_t i = 0; i < kCount; i++) {
        forwardTable[i] = host->getProcAddress(kNames[i]);
        if (forwardTable[i] == nullptr) {
            host->report(kNames[i], 0);
            return 0;
        }
    }
    return 1;
}
