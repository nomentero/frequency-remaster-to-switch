#include <malloc.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

static const u64 kTarget = 0x10000000ULL;

static void tryMap(size_t megabytes) {
    size_t size = megabytes << 20;
    printf("\n%zu MB:\n", megabytes);

    void *source = memalign(0x1000, size);
    if (source == NULL) {
        printf("  sin memoria suficiente\n");
        return;
    }

    Handle process = envGetOwnProcessHandle();
    Result result = svcMapProcessCodeMemory(process, kTarget, (u64)source, size);
    printf("  reservar: 0x%x\n", result);
    if (R_FAILED(result)) {
        free(source);
        return;
    }

    result = svcSetProcessMemoryPermission(process, kTarget, size, Perm_Rw);
    printf("  permisos: 0x%x\n", result);
    if (R_SUCCEEDED(result)) {
        volatile u8 *low = (volatile u8 *)kTarget;
        memset((void *)kTarget, 0x5a, size);
        bool correct = low[0] == 0x5a && low[size - 1] == 0x5a;
        printf("  escribir y leer: %s\n", correct ? "BIEN" : "MAL");
    }

    result = svcUnmapProcessCodeMemory(process, kTarget, (u64)source, size);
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

    printf("Prueba de zona baja. Haz una foto.\n");
    printf("Modo: %s\n", appletGetAppletType() == AppletType_Application ? "juego" : "album");

    bool allowed = envGetOwnProcessHandle() != INVALID_HANDLE && envIsSyscallHinted(0x73) &&
                   envIsSyscallHinted(0x77) && envIsSyscallHinted(0x78);
    if (allowed) {
        consoleUpdate(NULL);
        tryMap(1);
        consoleUpdate(NULL);
        tryMap(64);
        consoleUpdate(NULL);
        tryMap(256);
    } else {
        printf("El cargador homebrew no da permiso.\n");
    }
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
