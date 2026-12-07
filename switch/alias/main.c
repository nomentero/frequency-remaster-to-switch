#ifndef BUILD_NUMBER
#define BUILD_NUMBER 0
#endif
#include <stdbool.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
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

static void mapCode(u64 target, size_t megabytes) {
    size_t size = megabytes << 20;
    printf("\ncodigo %zu MB en %llx\n", megabytes, (unsigned long long)target);
    void *source = memalign(0x1000, size);
    if (source == NULL) {
        printf("  sin memoria suficiente\n");
        return;
    }
    Handle process = envGetOwnProcessHandle();
    Result result = svcMapProcessCodeMemory(process, target, (u64)source, size);
    printf("  reservar: 0x%x\n", result);
    if (R_FAILED(result)) {
        free(source);
        return;
    }
    result = svcSetProcessMemoryPermission(process, target, size, Perm_Rw);
    printf("  permisos: 0x%x\n", result);
    if (R_SUCCEEDED(result)) {
        volatile u8 *low = (volatile u8 *)target;
        memset((void *)target, 0x5a, size);
        printf("  escribir y leer: %s\n", low[0] == 0x5a && low[size - 1] == 0x5a ? "BIEN" : "MAL");
    }
    result = svcUnmapProcessCodeMemory(process, target, (u64)source, size);
    printf("  liberar: 0x%x\n", result);
    if (R_SUCCEEDED(result)) {
        free(source);
    }
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    printf("Prueba de zona 08000000, version %d. Haz una foto.\n", BUILD_NUMBER);
    region("alias", InfoType_AliasRegionAddress, InfoType_AliasRegionSize);
    region("aslr", InfoType_AslrRegionAddress, InfoType_AslrRegionSize);
    region("heap", InfoType_HeapRegionAddress, InfoType_HeapRegionSize);
    region("pila", InfoType_StackRegionAddress, InfoType_StackRegionSize);
    consoleUpdate(NULL);

    printf("Modo: %s\n", appletGetAppletType() == AppletType_Application ? "juego" : "album");
    mapCode(0x08000000ULL, 1);
    consoleUpdate(NULL);
    mapCode(0x08000000ULL, 64);
    consoleUpdate(NULL);
    mapCode(0x08000000ULL, 120);
    consoleUpdate(NULL);
    mapCode(0x0F800000ULL, 8);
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
