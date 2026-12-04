#include <stdint.h>

#include "payload.h"

extern char rodataStart[];
extern char dataStart[];
extern char imageEnd[];

static char stack[0x10000] __attribute__((aligned(16)));
static const char kText[] = "texto constante";
static const char *volatile textPointer = kText;
static volatile long initialised = 1234;
static volatile long zeroed[1024];

static int payloadMain(const struct HostApi *host) {
    volatile int local = 0;

    host->report("codigo en", (long)(uintptr_t)&payloadMain);
    host->report("datos en ", (long)(uintptr_t)&initialised);
    host->report("pila en  ", (long)(uintptr_t)&local);
    host->report(textPointer, textPointer == kText);
    host->report("valor 1234", initialised);
    host->report("valor 0   ", zeroed[1023]);

    zeroed[1023] = initialised + 1;
    return zeroed[1023] == 1235;
}

__attribute__((section(".header"), used)) static const struct PayloadHeader header = {
    payloadMain, rodataStart, dataStart, imageEnd, stack + sizeof(stack),
};
