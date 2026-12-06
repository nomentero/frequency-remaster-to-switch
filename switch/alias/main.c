#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

static void region(const char *label, u32 addressInfo, u32 sizeInfo) {
    u64 address = 0;
    u64 size = 0;
    Result first = svcGetInfo(&address, addressInfo, CUR_PROCESS_HANDLE, 0);
    Result second = svcGetInfo(&size, sizeInfo, CUR_PROCESS_HANDLE, 0);
    printf("%s: %llx tamano %llx (0x%x 0x%x)\n", label, (unsigned long long)address,
           (unsigned long long)size, first, second);
}

static void mapTwice(u64 first, u64 second, size_t size) {
    printf("\ncompartida %zu KB en %llx y %llx\n", size >> 10, (unsigned long long)first,
           (unsigned long long)second);
    SharedMemory memory;
    Result result = shmemCreate(&memory, size, Perm_Rw, Perm_Rw);
    printf("  crear: 0x%x\n", result);
    if (R_FAILED(result)) {
        return;
    }

    Result one = svcMapSharedMemory(memory.handle, (void *)first, size, Perm_Rw);
    printf("  primera vista: 0x%x\n", one);
    Result two = 0;
    if (second != 0) {
        two = svcMapSharedMemory(memory.handle, (void *)second, size, Perm_Rw);
        printf("  segunda vista: 0x%x\n", two);
    }
    if (R_SUCCEEDED(one) && R_SUCCEEDED(two)) {
        volatile u8 *low = (volatile u8 *)first;
        volatile u8 *alias = (volatile u8 *)(second != 0 ? second : first);
        low[0] = 0x5a;
        low[size - 1] = 0xa5;
        bool same = alias[0] == 0x5a && alias[size - 1] == 0xa5;
        alias[100] = 0x33;
        same = same && low[100] == 0x33;
        printf("  escribir en una y leer en otra: %s\n", same ? "BIEN" : "MAL");
    }
    if (R_SUCCEEDED(two) && second != 0) {
        svcUnmapSharedMemory(memory.handle, (void *)second, size);
    }
    if (R_SUCCEEDED(one)) {
        svcUnmapSharedMemory(memory.handle, (void *)first, size);
    }
    shmemClose(&memory);
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    printf("Prueba de memoria doble. Haz una foto.\n");
    region("alias", InfoType_AliasRegionAddress, InfoType_AliasRegionSize);
    region("aslr", InfoType_AslrRegionAddress, InfoType_AslrRegionSize);
    region("heap", InfoType_HeapRegionAddress, InfoType_HeapRegionSize);
    region("pila", InfoType_StackRegionAddress, InfoType_StackRegionSize);
    consoleUpdate(NULL);

    printf("Modo: %s\n", appletGetAppletType() == AppletType_Application ? "juego" : "album");
    static const size_t kSizes[] = {64 << 10, 256 << 10, 1 << 20, 2 << 20, 4 << 20, 8 << 20};
    for (size_t index = 0; index < sizeof(kSizes) / sizeof(kSizes[0]); index++) {
        mapTwice(0x08000000ULL, 0x28000000ULL, kSizes[index]);
        consoleUpdate(NULL);
    }
    mapTwice(0x70000000ULL, 0, 0x4000);
    consoleUpdate(NULL);

    printf("\nPulsa + para salir.\n");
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
