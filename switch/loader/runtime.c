/* The system hooks of libsysbase, forwarded to the loader. */
#include <errno.h>
#include <malloc.h>
#include <sched.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/lock.h>
#include <sys/reent.h>
#include <time.h>

#include "payload.h"

enum { kMaximumThreads = 32, kTlsAlignment = 64, kDefaultStack = 128 * 1024 };

struct __pthread_t {
    void *handle;
    void *(*function)(void *);
    void *argument;
    void *result;
    void *ownedStack;
    char *tls;
    struct _reent reent;
};

/* The thread pointer of each running thread, keyed by its kernel TLS address. */
struct TlsSlot {
    uintptr_t key;
    uintptr_t threadPointer;
};

struct TlsSlot tlsSlots[kMaximumThreads];

extern const char tlsImage[];
extern const char tlsImageEnd[];
extern const char tlsEnd[];
#define tlsImageSize ((size_t)(tlsImageEnd - tlsImage))
#define tlsSize ((size_t)(tlsEnd - tlsImage))

static const struct HostApi *host;
static uint32_t slotsLock;
static char mainTls[4096] __attribute__((aligned(kTlsAlignment)));
/* Gives the TLS segment the alignment the thread pointer arithmetic relies on. */
static __thread char tlsAnchor __attribute__((aligned(kTlsAlignment), used)) = 1;
static __thread struct __pthread_t *currentThread;

__asm__(".text\n"
        ".global __aarch64_read_tp\n"
        ".type __aarch64_read_tp, %function\n"
        "__aarch64_read_tp:\n"
        "    stp x1, x2, [sp, #-16]!\n"
        "    mrs x1, tpidrro_el0\n"
        "    adrp x2, tlsSlots\n"
        "    add x2, x2, :lo12:tlsSlots\n"
        "1:  ldr x0, [x2]\n"
        "    sub x0, x0, x1\n"
        "    cbz x0, 2f\n"
        "    add x2, x2, #16\n"
        "    b 1b\n"
        "2:  ldr x0, [x2, #8]\n"
        "    ldp x1, x2, [sp], #16\n"
        "    ret\n");

static uintptr_t threadKey(void) {
    uintptr_t key;
    __asm__("mrs %0, tpidrro_el0" : "=r"(key));
    return key;
}

static void setSlot(uintptr_t oldKey, uintptr_t newKey, char *tls) {
    host->lock(&slotsLock);
    for (int index = 0; index < kMaximumThreads; index++) {
        if (tlsSlots[index].key == oldKey) {
            tlsSlots[index].threadPointer = tls == NULL ? 0 : (uintptr_t)tls - kTlsAlignment;
            tlsSlots[index].key = newKey;
            break;
        }
    }
    host->unlock(&slotsLock);
}

static void prepareTls(char *tls) {
    memset(tls, 0, tlsSize);
    memcpy(tls, tlsImage, tlsImageSize);
}

const struct HostApi *SwitchHostApi(void) {
    return host;
}

void *SwitchGetProcAddress(const char *name) {
    void *address = host->getProcAddress == NULL ? NULL : host->getProcAddress(name);
    if (strncmp(name, "glGetInteger", 12) == 0 || strncmp(name, "glGetString", 11) == 0 ||
        ((uintptr_t)address != 0 && (uintptr_t)address < 0x10000)) {
        host->report(name, (long)(uintptr_t)address);
    }
    return address;
}

static ssize_t consoleWrite(struct _reent *reent, void *file, const char *text, size_t size) {
    static char line[96];
    static size_t used;
    (void)reent;
    (void)file;
    for (size_t index = 0; index < size; index++) {
        if (text[index] == '\n' || used == sizeof(line) - 1) {
            line[used] = '\0';
            host->report(line, 0);
            used = 0;
        }
        if (text[index] != '\n') {
            line[used++] = text[index];
        }
    }
    return (ssize_t)size;
}

static const devoptab_t consoleDevice = {
    .name = "con",
    .structSize = sizeof(devoptab_t),
    .write_r = consoleWrite,
};

int startRuntime(const struct HostApi *api) {
    host = api;
    devoptab_list[STD_OUT] = &consoleDevice;
    devoptab_list[STD_ERR] = &consoleDevice;
    if (tlsSize > sizeof(mainTls)) {
        return 0;
    }
    host->report("tamano de TLS", (long)tlsSize);
    prepareTls(mainTls);
    setSlot(0, threadKey(), mainTls);
    if ((char *)&currentThread < mainTls || (char *)&currentThread >= mainTls + tlsSize) {
        host->report("TLS fuera de sitio", (long)((char *)&currentThread - mainTls));
        return 0;
    }
    return 1;
}

struct _reent *__syscall_getreent(void) {
    return currentThread == NULL ? _impure_ptr : &currentThread->reent;
}

void __syscall_lock_acquire(_LOCK_T *lock) {
    host->lock((uint32_t *)lock);
}

int __syscall_lock_try_acquire(_LOCK_T *lock) {
    return host->tryLock((uint32_t *)lock) ? 0 : 1;
}

void __syscall_lock_release(_LOCK_T *lock) {
    host->unlock((uint32_t *)lock);
}

void __syscall_lock_acquire_recursive(_LOCK_RECURSIVE_T *lock) {
    host->lockRecursive(lock);
}

int __syscall_lock_try_acquire_recursive(_LOCK_RECURSIVE_T *lock) {
    return host->tryLockRecursive(lock) ? 0 : 1;
}

void __syscall_lock_release_recursive(_LOCK_RECURSIVE_T *lock) {
    host->unlockRecursive(lock);
}

int __syscall_cond_signal(_COND_T *cond) {
    host->wake((uint32_t *)cond, 1);
    return 0;
}

int __syscall_cond_broadcast(_COND_T *cond) {
    host->wake((uint32_t *)cond, -1);
    return 0;
}

int __syscall_cond_wait(_COND_T *cond, _LOCK_T *lock, uint64_t timeout) {
    return host->wait((uint32_t *)cond, (uint32_t *)lock, timeout) ? ETIMEDOUT : 0;
}

int __syscall_cond_wait_recursive(_COND_T *cond, _LOCK_RECURSIVE_T *lock, uint64_t timeout) {
    /* The layout of a recursive lock is the lock word followed by the depth. */
    uint32_t *words = (uint32_t *)lock;
    if (words[1] != 1) {
        return EBADF;
    }
    words[1] = 0;
    int timedOut = host->wait((uint32_t *)cond, words, timeout);
    words[1] = 1;
    return timedOut ? ETIMEDOUT : 0;
}

static void *runThread(void *argument) {
    struct __pthread_t *thread = argument;
    setSlot(0, threadKey(), thread->tls);
    currentThread = thread;
    __syscall_thread_exit(thread->function(thread->argument));
}

int __syscall_thread_create(struct __pthread_t **result, void *(*function)(void *), void *argument,
                            void *stack, size_t stackSize) {
    struct __pthread_t *thread = calloc(1, sizeof(*thread));
    if (thread == NULL) {
        return ENOMEM;
    }
    if (stackSize == 0) {
        stackSize = kDefaultStack;
    }
    if (stack == NULL) {
        stack = thread->ownedStack = memalign(16, stackSize);
    }
    thread->tls = memalign(kTlsAlignment, tlsSize + kTlsAlignment);
    if (stack != NULL && thread->tls != NULL) {
        prepareTls(thread->tls);
        _REENT_INIT_PTR(&thread->reent);
        thread->function = function;
        thread->argument = argument;
        char *top = (char *)(((uintptr_t)stack + stackSize) & ~(uintptr_t)15);
        thread->handle = host->startThread(runThread, thread, top);
    }
    if (thread->handle == NULL) {
        free(thread->tls);
        free(thread->ownedStack);
        free(thread);
        return EAGAIN;
    }
    *result = thread;
    return 0;
}

void __syscall_thread_exit(void *value) {
    currentThread->result = value;
    setSlot(threadKey(), 0, NULL);
    host->exitThread();
    for (;;) {
    }
}

void *__syscall_thread_join(struct __pthread_t *thread) {
    host->joinThread(thread->handle);
    void *value = thread->result;
    free(thread->tls);
    free(thread->ownedStack);
    free(thread);
    return value;
}

struct __pthread_t *__syscall_thread_self(void) {
    return currentThread != NULL ? currentThread : (struct __pthread_t *)~(uintptr_t)0;
}

int __syscall_tls_create(uint32_t *key, void (*destructor)(void *)) {
    return host->createKey(key, destructor) ? 0 : EAGAIN;
}

int __syscall_tls_set(uint32_t key, const void *value) {
    host->setKey(key, (void *)value);
    return 0;
}

void *__syscall_tls_get(uint32_t key) {
    return host->getKey(key);
}

int __syscall_tls_delete(uint32_t key) {
    host->deleteKey(key);
    return 0;
}

int __syscall_nanosleep(const struct timespec *request, struct timespec *remaining) {
    host->sleep((uint64_t)request->tv_sec * 1000000000U + (uint64_t)request->tv_nsec);
    if (remaining != NULL) {
        remaining->tv_sec = 0;
        remaining->tv_nsec = 0;
    }
    return 0;
}

int __syscall_clock_gettime(clockid_t clock, struct timespec *time) {
    uint64_t now = host->nanoseconds();
    time->tv_sec = (time_t)(now / 1000000000U);
    time->tv_nsec = (long)(now % 1000000000U);
    return 0;
}

int sched_yield(void) {
    host->sleep(0);
    return 0;
}
