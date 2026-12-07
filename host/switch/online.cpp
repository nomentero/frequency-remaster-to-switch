#include "../net/online.h"

extern "C" {

void HostOnlineStart(void) {
}

int HostOnlineOpen(const char *, int) {
    return 0;
}

void HostOnlineClose(void) {
}

int HostOnlineActive(void) {
    return 0;
}

int HostOnlineSignalFailing(void) {
    return 1;
}

int HostOnlineSlot(void) {
    return -1;
}

unsigned HostOnlineLinked(void) {
    return 0;
}

int HostOnlineRttMs(int) {
    return 0;
}

void HostOnlineSetOpen(int) {
}

int HostOnlineSend(const void *, int) {
    return 0;
}

int HostOnlineReceive(void *, int, int *) {
    return 0;
}
}
