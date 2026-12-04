#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "payload.h"

extern const u8 payloadStart[];
extern const u8 payloadEnd[];
int callOnStack(int (*entry)(const struct HostApi *), const struct HostApi *host, void *stackTop);

static const u64 kBase = 0x10000000ULL;

static void report(const char *text, long value) {
    printf("  %s: %lx (%ld)\n", text, value, value);
    consoleUpdate(NULL);
}

static void step(const char *label, Result result) {
    printf("%s: 0x%x\n", label, result);
    consoleUpdate(NULL);
}

static void load(void) {
    const struct PayloadHeader *image = (const struct PayloadHeader *)payloadStart;
    u64 readOnly = (u64)image->readOnlyStart;
    u64 data = (u64)image->dataStart;
    u64 end = (u64)image->end;
    size_t size = end - kBase;

    u8 *source = memalign(0x1000, size);
    if (source == NULL) {
        printf("sin memoria\n");
        return;
    }
    memset(source, 0, size);
    memcpy(source, payloadStart, payloadEnd - payloadStart);
    // The header stays readable here: the copy below is inaccessible once mapped.
    struct PayloadHeader header = *image;
    armDCacheFlush(source, size);

    Handle process = envGetOwnProcessHandle();
    Result result = svcMapProcessCodeMemory(process, kBase, (u64)source, size);
    step("reservar", result);
    if (R_FAILED(result)) {
        free(source);
        return;
    }

    Result code = svcSetProcessMemoryPermission(process, kBase, readOnly - kBase, Perm_Rx);
    Result constants = svcSetProcessMemoryPermission(process, readOnly, data - readOnly, Perm_R);
    Result writable = svcSetProcessMemoryPermission(process, data, end - data, Perm_Rw);
    step("permiso codigo", code);
    step("permiso constantes", constants);
    step("permiso datos", writable);

    if (R_SUCCEEDED(code) && R_SUCCEEDED(constants) && R_SUCCEEDED(writable)) {
        armICacheInvalidate((void *)kBase, readOnly - kBase);
        printf("arrancando...\n");
        consoleUpdate(NULL);
        struct HostApi host = {report};
        int passed = callOnStack(header.entry, &host, header.stackTop);
        printf("lanzador: %s\n", passed ? "BIEN" : "MAL");
    }

    // Each permission range is a separate block to the kernel, and is unmapped on its own.
    Result unmapData =
        svcUnmapProcessCodeMemory(process, data, (u64)source + (data - kBase), end - data);
    Result unmapConstants = svcUnmapProcessCodeMemory(
        process, readOnly, (u64)source + (readOnly - kBase), data - readOnly);
    Result unmapCode =
        svcUnmapProcessCodeMemory(process, kBase, (u64)source, readOnly - kBase);
    step("liberar", unmapData | unmapConstants | unmapCode);
    if (R_SUCCEEDED(unmapData) && R_SUCCEEDED(unmapConstants) && R_SUCCEEDED(unmapCode)) {
        free(source);
    }
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    printf("Prueba del lanzador.\n\n");
    if (envGetOwnProcessHandle() != INVALID_HANDLE && envIsSyscallHinted(0x73) &&
        envIsSyscallHinted(0x77) && envIsSyscallHinted(0x78)) {
        load();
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
