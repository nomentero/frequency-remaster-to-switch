#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "payload.h"

extern const u8 payloadStart[];
extern const u8 payloadEnd[];
int callOnStack(void *entry, void *argument, void *stackTop);

static const u64 kBase = 0x10000000ULL;
static const char *const kDiscPaths[] = {
    "sdmc:/switch/frequency/disc.iso",
    "sdmc:/switch/frequency/disc.bin",
};

static FILE *disc = NULL;
static Jit jit;

static void report(const char *text, long value) {
    printf("  %s (%ld)\n", text, value);
    consoleUpdate(NULL);
}

static int openDisc(void) {
    for (size_t index = 0; index < 2 && disc == NULL; index++) {
        disc = fopen(kDiscPaths[index], "rb");
    }
    return disc != NULL;
}

static size_t readDisc(void *buffer, size_t size) {
    return disc == NULL ? 0 : fread(buffer, 1, size, disc);
}

static void closeDisc(void) {
    if (disc != NULL) {
        fclose(disc);
        disc = NULL;
    }
}

static void commitCode(size_t offset, size_t size) {
    armDCacheFlush((u8 *)jitGetRwAddr(&jit) + offset, size);
    armICacheInvalidate((u8 *)jitGetRxAddr(&jit) + offset, size);
}

/* Only a region with separate writable and executable views serves a program with threads. */
static void addCodeRegion(struct HostApi *host) {
    static const size_t kCodeSize = (size_t)16 << 20;
    host->commitCode = commitCode;
    Result result = jitCreate(&jit, kCodeSize);
    printf("memoria de codigo: 0x%x\n", result);
    consoleUpdate(NULL);
    if (R_FAILED(result)) {
        return;
    }
    result = jitTransitionToExecutable(&jit);
    printf("tipo %d, activar: 0x%x\n", (int)jit.type, result);
    consoleUpdate(NULL);
    if (R_FAILED(result) || jitGetRwAddr(&jit) == jitGetRxAddr(&jit) ||
        jit.type == JitType_SetProcessMemoryPermission) {
        jitClose(&jit);
        return;
    }
    host->codeWritable = jitGetRwAddr(&jit);
    host->codeExecutable = jitGetRxAddr(&jit);
    host->codeSize = kCodeSize;
}

static void step(const char *label, Result result) {
    printf("%s: 0x%x\n", label, result);
    consoleUpdate(NULL);
}

static void load(void) {
    struct PayloadHeader header = *(const struct PayloadHeader *)payloadStart;
    u64 readOnly = (u64)header.readOnlyStart;
    u64 data = (u64)header.dataStart;
    u64 end = (u64)header.end;
    size_t imageSize = end - kBase;

    // The heap follows the image, in one block with the writable data.
    size_t heapSize = (size_t)512 << 20;
    u8 *source = NULL;
    while (heapSize >= (size_t)32 << 20) {
        source = memalign(0x1000, imageSize + heapSize);
        if (source != NULL) {
            break;
        }
        heapSize /= 2;
    }
    if (source == NULL) {
        printf("sin memoria\n");
        return;
    }
    size_t size = imageSize + heapSize;
    memset(source, 0, size);
    memcpy(source, payloadStart, payloadEnd - payloadStart);
    armDCacheFlush(source, imageSize);

    Handle process = envGetOwnProcessHandle();
    Result result = svcMapProcessCodeMemory(process, kBase, (u64)source, size);
    step("reservar", result);
    if (R_FAILED(result)) {
        free(source);
        return;
    }

    u64 mappedEnd = kBase + size;
    Result code = svcSetProcessMemoryPermission(process, kBase, readOnly - kBase, Perm_Rx);
    Result constants = svcSetProcessMemoryPermission(process, readOnly, data - readOnly, Perm_R);
    Result writable = svcSetProcessMemoryPermission(process, data, mappedEnd - data, Perm_Rw);
    step("permisos", code | constants | writable);

    if (R_SUCCEEDED(code) && R_SUCCEEDED(constants) && R_SUCCEEDED(writable)) {
        armICacheInvalidate((void *)kBase, readOnly - kBase);
        struct HostApi host = {report, openDisc, readDisc, closeDisc, (unsigned char *)end,
                               heapSize};
        addThreadServices(&host);
        addCodeRegion(&host);
        int passed = callOnStack((void *)header.entry, &host, header.stackTop);
        printf("resultado: %s\n", passed ? "BIEN" : "INCOMPLETO");
        if (host.codeSize != 0) {
            jitClose(&jit);
        }
    }

    // Each permission range is a separate block to the kernel, and is unmapped on its own.
    Result unmapData =
        svcUnmapProcessCodeMemory(process, data, (u64)source + (data - kBase), mappedEnd - data);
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

    printf("Prueba de memoria de codigo.\n\n");
    consoleUpdate(NULL);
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
