#include <stddef.h>
#include <stdint.h>

#include "../../switch/loader/payload.h"

extern "C" const HostApi *SwitchHostApi(void);

extern "C" int HostMapGameMemory(uintptr_t nBase, size_t nSize, const void *pContents, int bAlias) {
    if (pContents != nullptr || bAlias != 0) {
        return -1;
    }
    return SwitchHostApi()->mapFixedMemory(nBase, nSize) ? 0 : -1;
}

extern "C" void HostRandomBytes(unsigned char *pBuffer, size_t nSize) {
    SwitchHostApi()->randomBytes(pBuffer, nSize);
}

// Every allocation comes from the one heap of the payload.
extern "C" void HostUseSystemHeap(int) {
}
