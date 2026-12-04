#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "payload.h"

namespace {

struct Constructed {
    int value;
    Constructed() : value(static_cast<int>(std::strlen("frequency"))) {}
};

Constructed global;
thread_local int privateCount = 5;

} // namespace

extern "C" int payloadTest(const HostApi *host) {
    std::vector<std::string> words;
    for (int index = 0; index < 1000; index++) {
        words.push_back("word " + std::to_string(index));
    }
    auto number = std::make_unique<double>(std::sqrt(2.0));
    void *block = std::malloc(16 << 20);

    char text[64];
    std::snprintf(text, sizeof(text), "%.4f %s", *number, words.back().c_str());
    host->report(text, global.value);

    int passed = block != nullptr && global.value == 9 && std::strcmp(text, "1.4142 word 999") == 0;
    std::free(block);
    return passed;
}

extern "C" int threadTest(const HostApi *host) {
    constexpr int kThreads = 4;
    constexpr int kRounds = 20000;
    std::mutex mutex;
    std::condition_variable condition;
    bool go = false;
    int shared = 0;
    int privateCorrect = 0;

    host->report("creando tareas", kThreads);
    std::vector<std::thread> threads;
    for (int index = 0; index < kThreads; index++) {
        threads.emplace_back([&] {
            {
                std::unique_lock lock(mutex);
                condition.wait(lock, [&] { return go; });
            }
            for (int round = 0; round < kRounds; round++) {
                privateCount++;
                std::lock_guard lock(mutex);
                shared++;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            std::lock_guard lock(mutex);
            privateCorrect += privateCount == kRounds + 5;
        });
    }
    {
        std::lock_guard lock(mutex);
        go = true;
    }
    condition.notify_all();
    for (auto &thread : threads) {
        thread.join();
    }

    host->report("cuenta comun (80000)", shared);
    host->report("cuentas privadas (4)", privateCorrect);
    return shared == kThreads * kRounds && privateCorrect == kThreads && privateCount == 5;
}
