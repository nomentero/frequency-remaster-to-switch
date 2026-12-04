#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <switch.h>

static const u64 kFourGiB = 0x100000000ULL;

static void printRegion(const char *label, u32 addressType, u32 sizeType) {
    u64 address = 0;
    u64 size = 0;
    svcGetInfo(&address, addressType, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&size, sizeType, CUR_PROCESS_HANDLE, 0);
    printf("%-6s %010" PRIx64 " tam %010" PRIx64 "\n", label, address, size);
}

static void printLowMemory(void) {
    u64 address = 0;
    u64 total = 0;
    u64 largest = 0;
    u64 largestAddress = 0;

    while (address < kFourGiB) {
        MemoryInfo info;
        u32 pageInfo;
        if (R_FAILED(svcQueryMemory(&info, &pageInfo, address))) {
            break;
        }
        u64 end = info.addr + info.size;
        if (info.type == MemType_Unmapped) {
            u64 size = (end < kFourGiB ? end : kFourGiB) - address;
            total += size;
            if (size > largest) {
                largest = size;
                largestAddress = address;
            }
        }
        if (end <= address) {
            break;
        }
        address = end;
    }

    printf("Libre bajo 4 GB: %" PRIu64 " MB\n", total >> 20);
    printf("Mayor hueco: %" PRIu64 " MB en %010" PRIx64 "\n", largest >> 20, largestAddress);
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    int local = 0;
    void *block = malloc(16);

    printf("Prueba de memoria. Haz una foto.\n\n");
    printf("Programa %010" PRIx64 "\n", (u64)(uintptr_t)&main);
    printf("Pila     %010" PRIx64 "\n", (u64)(uintptr_t)&local);
    printf("Datos    %010" PRIx64 "\n\n", (u64)(uintptr_t)block);
    printRegion("ASLR", InfoType_AslrRegionAddress, InfoType_AslrRegionSize);
    printRegion("Alias", InfoType_AliasRegionAddress, InfoType_AliasRegionSize);
    printRegion("Heap", InfoType_HeapRegionAddress, InfoType_HeapRegionSize);
    printRegion("Stack", InfoType_StackRegionAddress, InfoType_StackRegionSize);
    printf("\n");
    printLowMemory();
    printf("\nPulsa + para salir.\n");
    free(block);

    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) {
            break;
        }
        consoleUpdate(NULL);
    }

    consoleExit(NULL);
    return 0;
}
