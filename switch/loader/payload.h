#pragma once

/** Services the loader lends to the program below 4 GiB. */
struct HostApi {
    void (*report)(const char *text, long value);
};

/** First bytes of the program image. Every address is absolute and page aligned, except entry. */
struct PayloadHeader {
    int (*entry)(const struct HostApi *host);
    char *readOnlyStart;
    char *dataStart;
    char *end;
    char *stackTop;
};
