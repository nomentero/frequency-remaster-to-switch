#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>

#include "payload.h"

extern const u8 codeStart[];
extern const u8 codeEnd[];
extern const u8 dataStart[];
extern const u8 dataEnd[];
int callOnStack(void *entry, void *argument, void *stackTop);

/* Code runs at kCodeBase. Data, constants, the heap, and the stacks fill the range from kDataBase
   to kDataLimit, which is where the game's 28 bit DMA addresses reach. The registers of the
   console start at kDataLimit. */
static const u64 kCodeBase = 0x20000000ULL;
static const u64 kDataBase = 0x08000000ULL;
static const u64 kDataLimit = 0x10000000ULL;
static const char *const kDiscPaths[] = {
    "sdmc:/switch/frequency/disc.iso",
    "sdmc:/switch/frequency/disc.bin",
};

static FILE *disc = NULL;
static Jit jit;

#ifndef BUILD_NUMBER
#define BUILD_NUMBER 0
#endif

static bool consoleOn = true;

static void refresh(void) {
    if (consoleOn) {
        consoleUpdate(NULL);
    }
}

static const char kLogPath[] = "sdmc:/switch/frequency/registro.txt";
static Mutex logLock;

static void say(const char *format, ...) {
    char text[512];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    if (consoleOn) {
        fputs(text, stdout);
    }
    mutexLock(&logLock);
    FILE *file = fopen(kLogPath, "a");
    if (file != NULL) {
        fputs(text, file);
        fclose(file);
    }
    mutexUnlock(&logLock);
}

static void report(const char *text, long value) {
    say("  %s (%ld)\n", text, value);
    refresh();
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
    say("memoria de codigo: 0x%x\n", result);
    refresh();
    if (R_FAILED(result)) {
        return;
    }
    result = jitTransitionToExecutable(&jit);
    say("tipo %d, activar: 0x%x\n", (int)jit.type, result);
    refresh();
    if (R_FAILED(result) || jitGetRwAddr(&jit) == jitGetRxAddr(&jit) ||
        jit.type == JitType_SetProcessMemoryPermission) {
        jitClose(&jit);
        return;
    }
    host->codeWritable = jitGetRwAddr(&jit);
    host->codeExecutable = jitGetRxAddr(&jit);
    host->codeSize = kCodeSize;
}

struct FixedMap {
    u64 address;
    u8 *source;
    size_t size;
};

static struct FixedMap fixedMaps[8];
static int fixedMapCount;

static int mapFixedMemory(unsigned long address, size_t size) {
    if (fixedMapCount == 8) {
        return 0;
    }
    u8 *source = memalign(0x1000, size);
    if (source == NULL) {
        return 0;
    }
    memset(source, 0, size);
    Handle process = envGetOwnProcessHandle();
    if (R_FAILED(svcMapProcessCodeMemory(process, address, (u64)source, size))) {
        free(source);
        return 0;
    }
    if (R_FAILED(svcSetProcessMemoryPermission(process, address, size, Perm_Rw))) {
        svcUnmapProcessCodeMemory(process, address, (u64)source, size);
        free(source);
        return 0;
    }
    fixedMaps[fixedMapCount++] = (struct FixedMap){address, source, size};
    return 1;
}

static void unmapFixedMemory(void) {
    Handle process = envGetOwnProcessHandle();
    while (fixedMapCount > 0) {
        struct FixedMap map = fixedMaps[--fixedMapCount];
        if (R_SUCCEEDED(svcUnmapProcessCodeMemory(process, map.address, (u64)map.source,
                                                  map.size))) {
            free(map.source);
        }
    }
}

#ifdef FREQUENCY_GAME
#include <SDL.h>

static const struct {
    const char *name;
    void *address;
} sdlFunctions[] = {
#include "sdl_table.inc"
};

static void *getProcAddress(const char *name) {
    for (size_t index = 0; index < sizeof(sdlFunctions) / sizeof(sdlFunctions[0]); index++) {
        if (strcmp(sdlFunctions[index].name, name) == 0) {
            return sdlFunctions[index].address;
        }
    }
    return SDL_GL_GetProcAddress(name);
}
#endif

static FsFileSystem *cardSystem;

/* Writes through the file system service directly, with no allocation, for use after a fault. */
static void writeCardFile(const char *path, const char *text) {
    if (cardSystem == NULL) {
        return;
    }
    s64 size = (s64)strlen(text);
    fsFsDeleteFile(cardSystem, path);
    if (R_FAILED(fsFsCreateFile(cardSystem, path, size, 0))) {
        return;
    }
    FsFile file;
    if (R_SUCCEEDED(fsFsOpenFile(cardSystem, path, FsOpenMode_Write, &file))) {
        fsFileWrite(&file, 0, text, (u64)size, FsWriteOption_Flush);
        fsFileClose(&file);
    }
}

static char crashText[1200];
static u8 exceptionStack[0x10000] __attribute__((aligned(16)));
void *__nx_exception_stack = exceptionStack;
u64 __nx_exception_stack_size = sizeof(exceptionStack);

/* A fault anywhere in the process ends here, on a stack of its own. */
void __libnx_exception_handler(ThreadExceptionDump *dump) {
    int used = snprintf(crashText, sizeof(crashText),
                        "FALLO tipo %u\npc %llx lr %llx sp %llx\ndireccion %llx esr %x\n",
                        dump->error_desc, (unsigned long long)dump->pc.x,
                        (unsigned long long)dump->lr.x, (unsigned long long)dump->sp.x,
                        (unsigned long long)dump->far.x, dump->esr);
    for (int index = 0; index < 29; index++) {
        used += snprintf(crashText + used, sizeof(crashText) - used, "x%d=%llx%s", index,
                         (unsigned long long)dump->cpu_gprs[index].x, index % 3 == 2 ? "\n" : " ");
    }
    writeCardFile("/switch/frequency/fallo.txt", crashText);
    svcExitProcess();
    for (;;) {
    }
}

static void randomBytes(void *buffer, size_t size) {
    csrngGetRandomBytes(buffer, size);
}

static void step(const char *label, Result result) {
    say("%s: 0x%x\n", label, result);
    refresh();
}

static void load(void) {
    struct PayloadHeader header = *(const struct PayloadHeader *)codeStart;
    u64 end = (u64)header.end;
    size_t codeSize = (codeEnd - codeStart + 0xFFF) & ~(size_t)0xFFF;
    size_t dataSize = kDataLimit - kDataBase;
    size_t imageSize = end - kDataBase;
    if ((u64)header.dataStart != kDataBase || end >= kDataLimit - ((u64)16 << 20)) {
        say("la imagen no cabe: %llx\n", (unsigned long long)end);
        return;
    }

    u8 *codeSource = memalign(0x1000, codeSize);
    u8 *dataSource = memalign(0x1000, dataSize);
    if (codeSource == NULL || dataSource == NULL) {
        say("sin memoria\n");
        free(codeSource);
        free(dataSource);
        return;
    }
    memset(codeSource, 0, codeSize);
    memcpy(codeSource, codeStart, codeEnd - codeStart);
    memset(dataSource, 0, dataSize);
    memcpy(dataSource, dataStart, dataEnd - dataStart);
    armDCacheFlush(codeSource, codeSize);

    Handle process = envGetOwnProcessHandle();
    Result mappedCode = svcMapProcessCodeMemory(process, kCodeBase, (u64)codeSource, codeSize);
    Result mappedData = svcMapProcessCodeMemory(process, kDataBase, (u64)dataSource, dataSize);
    step("reservar", mappedCode | mappedData);
    Result code = 1;
    Result data = 1;
    if (R_SUCCEEDED(mappedCode) && R_SUCCEEDED(mappedData)) {
        code = svcSetProcessMemoryPermission(process, kCodeBase, codeSize, Perm_Rx);
        data = svcSetProcessMemoryPermission(process, kDataBase, dataSize, Perm_Rw);
        step("permisos", code | data);
    }

    if (R_SUCCEEDED(code) && R_SUCCEEDED(data)) {
        armICacheInvalidate((void *)kCodeBase, codeSize);
        size_t heapSize = kDataLimit - end;
        struct HostApi host = {report, openDisc, readDisc, closeDisc, (unsigned char *)end,
                               heapSize};
        addThreadServices(&host);
        addCodeRegion(&host);
        host.mapFixedMemory = mapFixedMemory;
        host.randomBytes = randomBytes;
#ifdef FREQUENCY_GAME
        SDL_SetMainReady();
        host.getProcAddress = getProcAddress;
#endif
        say("datos %zu KB, memoria baja %zu MB\n", imageSize >> 10, heapSize >> 20);
        refresh();
#ifdef FREQUENCY_GAME
        consoleExit(NULL);
        consoleOn = false;
#endif
        int passed = callOnStack((void *)header.entry, &host, header.stackTop);
#ifdef FREQUENCY_GAME
        consoleInit(NULL);
        consoleOn = true;
#endif
        say("resultado: %s\n", passed ? "BIEN" : "INCOMPLETO");
        if (host.codeSize != 0) {
            jitClose(&jit);
        }
    }

    unmapFixedMemory();
    Result unmapCode = R_SUCCEEDED(mappedCode)
                           ? svcUnmapProcessCodeMemory(process, kCodeBase, (u64)codeSource, codeSize)
                           : 0;
    Result unmapData = R_SUCCEEDED(mappedData)
                           ? svcUnmapProcessCodeMemory(process, kDataBase, (u64)dataSource, dataSize)
                           : 0;
    step("liberar", unmapCode | unmapData);
    if (R_SUCCEEDED(unmapCode) && R_SUCCEEDED(unmapData)) {
        free(codeSource);
        free(dataSource);
    }
}

/* Holding + and - together for two seconds ends the process, even when the game is stuck. */
static void watchExit(void *argument) {
    (void)argument;
    PadState pad;
    padInitializeDefault(&pad);
    const u64 both = HidNpadButton_Plus | HidNpadButton_Minus;
    int held = 0;
    for (;;) {
        padUpdate(&pad);
        held = (padGetButtons(&pad) & both) == both ? held + 1 : 0;
        if (held >= 20) {
            writeCardFile("/switch/frequency/fallo.txt",
                          "CIERRE FORZADO con + y -. Mira registro.txt para ver hasta donde llego.\n");
            svcExitProcess();
        }
        svcSleepThread(100000000LL);
    }
}

int main(void) {
    consoleInit(NULL);
    csrngInitialize();
    mkdir("sdmc:/switch/frequency", 0777);
    cardSystem = fsdevGetDeviceFileSystem("sdmc");
    FILE *log = fopen(kLogPath, "w");
    if (log != NULL) {
        fclose(log);
    }
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    say("Prueba de memoria de codigo. Version %d\n\n", BUILD_NUMBER);
    refresh();
    static Thread watcher;
    if (R_SUCCEEDED(threadCreate(&watcher, watchExit, NULL, NULL, 0x4000, 0x2C, -2))) {
        threadStart(&watcher);
    }
    say("Para cerrar siempre: mantén + y - a la vez 2 segundos.\n");
    say("Pulsa A para empezar la prueba, o + para salir.\n");
    refresh();
    bool start = false;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 pressed = padGetButtonsDown(&pad);
        if (pressed & HidNpadButton_A) {
            start = true;
            break;
        }
        if (pressed & HidNpadButton_Plus) {
            break;
        }
        refresh();
    }
    if (!start) {
        consoleExit(NULL);
        return 0;
    }
    if (envGetOwnProcessHandle() != INVALID_HANDLE && envIsSyscallHinted(0x73) &&
        envIsSyscallHinted(0x77) && envIsSyscallHinted(0x78)) {
        load();
    } else {
        say("El cargador homebrew no da permiso.\n");
    }
    say("\nPulsa + para salir.\n");

    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) {
            break;
        }
        refresh();
    }

    consoleExit(NULL);
    return 0;
}
