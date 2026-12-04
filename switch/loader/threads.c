/* The loader side of the thread and lock services. */
#include <switch.h>

#include "payload.h"

enum { kMaximumThreads = 32 };

int callOnStack(void *entry, void *argument, void *stackTop);

struct HostThread {
    Thread thread;
    bool used;
    void *(*entry)(void *);
    void *argument;
    void *stackTop;
};

static struct HostThread threads[kMaximumThreads];
static Mutex threadsLock;

static void lockWord(uint32_t *lock) {
    mutexLock(lock);
}

static int tryLockWord(uint32_t *lock) {
    return mutexTryLock(lock);
}

static void unlockWord(uint32_t *lock) {
    mutexUnlock(lock);
}

static void lockRecursive(void *lock) {
    rmutexLock(lock);
}

static int tryLockRecursive(void *lock) {
    return rmutexTryLock(lock);
}

static void unlockRecursive(void *lock) {
    rmutexUnlock(lock);
}

static int waitCondition(uint32_t *condition, uint32_t *lock, uint64_t timeout) {
    return R_FAILED(condvarWaitTimeout(condition, lock, timeout));
}

static void wakeCondition(uint32_t *condition, int count) {
    condvarWake(condition, count);
}

static void run(void *argument) {
    struct HostThread *host = argument;
    callOnStack((void *)host->entry, host->argument, host->stackTop);
}

static void *startThread(void *(*entry)(void *), void *argument, void *stackTop) {
    struct HostThread *found = NULL;
    mutexLock(&threadsLock);
    for (int index = 0; index < kMaximumThreads; index++) {
        if (!threads[index].used) {
            found = &threads[index];
            found->used = true;
            break;
        }
    }
    mutexUnlock(&threadsLock);
    if (found == NULL) {
        return NULL;
    }
    found->entry = entry;
    found->argument = argument;
    found->stackTop = stackTop;
    if (R_FAILED(threadCreate(&found->thread, run, found, NULL, 0x4000, 0x3B, -2))) {
        found->used = false;
        return NULL;
    }
    if (R_FAILED(threadStart(&found->thread))) {
        threadClose(&found->thread);
        found->used = false;
        return NULL;
    }
    return found;
}

static void joinThread(void *handle) {
    struct HostThread *host = handle;
    threadWaitForExit(&host->thread);
    threadClose(&host->thread);
    host->used = false;
}

static void exitThread(void) {
    threadExit();
}

static int createKey(uint32_t *key, void (*destructor)(void *)) {
    s32 slot = threadTlsAlloc(destructor);
    if (slot < 0) {
        return 0;
    }
    *key = (uint32_t)slot;
    return 1;
}

static void setKey(uint32_t key, void *value) {
    threadTlsSet((s32)key, value);
}

static void *getKey(uint32_t key) {
    return threadTlsGet((s32)key);
}

static void deleteKey(uint32_t key) {
    threadTlsFree((s32)key);
}

static void sleepFor(uint64_t nanoseconds) {
    svcSleepThread((s64)nanoseconds);
}

static uint64_t nanoseconds(void) {
    return armTicksToNs(armGetSystemTick());
}

void addThreadServices(struct HostApi *api) {
    api->lock = lockWord;
    api->tryLock = tryLockWord;
    api->unlock = unlockWord;
    api->lockRecursive = lockRecursive;
    api->tryLockRecursive = tryLockRecursive;
    api->unlockRecursive = unlockRecursive;
    api->wait = waitCondition;
    api->wake = wakeCondition;
    api->startThread = startThread;
    api->joinThread = joinThread;
    api->exitThread = exitThread;
    api->createKey = createKey;
    api->setKey = setKey;
    api->getKey = getKey;
    api->deleteKey = deleteKey;
    api->sleep = sleepFor;
    api->nanoseconds = nanoseconds;
}
