#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

static const u64 kTarget = 0x10000000ULL;
static const size_t kSize = 0x1000;
// AArch64 for "return 42".
static const u32 kCode[] = {0x52800540, 0xd65f03c0};

static void tryExecute(void) {
    void *source = memalign(0x1000, kSize);
    if (source == NULL) {
        printf("sin memoria\n");
        return;
    }
    memset(source, 0, kSize);
    memcpy(source, kCode, sizeof(kCode));
    armDCacheFlush(source, kSize);

    Handle process = envGetOwnProcessHandle();
    Result result = svcMapProcessCodeMemory(process, kTarget, (u64)source, kSize);
    printf("reservar: 0x%x\n", result);
    if (R_FAILED(result)) {
        free(source);
        return;
    }

    result = svcSetProcessMemoryPermission(process, kTarget, kSize, Perm_Rx);
    printf("permisos: 0x%x\n", result);
    if (R_SUCCEEDED(result)) {
        armICacheInvalidate((void *)kTarget, kSize);
        consoleUpdate(NULL);
        int (*function)(void) = (int (*)(void))kTarget;
        int value = function();
        printf("ejecutar: %s (%d)\n", value == 42 ? "BIEN" : "MAL", value);
    }

    result = svcUnmapProcessCodeMemory(process, kTarget, (u64)source, kSize);
    printf("liberar: 0x%x\n", result);
    if (R_SUCCEEDED(result)) {
        free(source);
    }
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    printf("Prueba de ejecucion en zona baja.\n\n");
    if (envGetOwnProcessHandle() != INVALID_HANDLE && envIsSyscallHinted(0x73) &&
        envIsSyscallHinted(0x77) && envIsSyscallHinted(0x78)) {
        consoleUpdate(NULL);
        tryExecute();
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
