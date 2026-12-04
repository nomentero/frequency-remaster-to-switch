#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "payload.h"

namespace {

struct Constructed {
    int value;
    Constructed() : value(static_cast<int>(std::strlen("frequency"))) {}
};

Constructed global;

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
