// Checks the calibration's click finder and delay estimate (host/audio/micclicks.h) on made-up
// microphone samples: twelve clicks heard 87 ms after they play, over noise and an off-beat sound.
// Run it from the root:
//
//     g++ -std=gnu++17 host/audio/mic-test.cpp -o mic-test && ./mic-test

#include <cmath>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "micclicks.h"

namespace {

constexpr int kRate = 48000;
constexpr long long kStartNs = 1000000000;
constexpr long long kClickNs = 500500000;
constexpr int kClicks = 12;

int g_nFailures = 0;

void Expect(bool bOk, const char *pszWhat) {
    if (!bOk) {
        fprintf(stderr, "mic-test: %s\n", pszWhat);
        ++g_nFailures;
    }
}

// The samples of 7 s of noise, with a 5 ms burst at each of bursts (ns), fed in 256-sample reads.
std::vector<long long> Hear(const std::vector<long long> &bursts, int nLoudness) {
    ClickFinder finder(kRate);
    std::vector<short> read(256);
    srand(7);
    long long nSample = 0;
    for (int nRead = 0; nRead < 7 * kRate / 256; ++nRead) {
        for (short &sample : read) {
            const long long nAtNs = nSample * 1000000000 / kRate;
            int nValue = rand() % 200 - 100;
            for (long long nBurst : bursts) {
                const long long nInto = nAtNs - nBurst;
                if (nInto >= 0 && nInto < 5000000) {
                    nValue += static_cast<int>(nLoudness * std::sin(nSample * 0.9) *
                                               std::exp(-nInto / 2000000.0));
                }
            }
            sample = static_cast<short>(nValue);
            ++nSample;
        }
        finder.Add(read.data(), 256, (nSample - 1) * 1000000000 / kRate);
    }
    return finder.Clicks();
}

} // namespace

int main() {
    std::vector<long long> played;
    std::vector<long long> bursts;
    for (int i = 0; i < kClicks; ++i) {
        played.push_back(kStartNs + i * kClickNs);
        bursts.push_back(played.back() + 87000000);
    }
    for (long long nAt = kStartNs + 200000000; nAt < 6800000000; nAt += 377000000) {
        bursts.push_back(nAt); // the off-beat sound
    }
    long long nLag = 0;
    const int nAgree = EstimateLag(played, Hear(bursts, 8000), 450000000, &nLag);
    printf("agree=%d lag_us=%lld\n", nAgree, nLag / 1000);
    Expect(nAgree >= 10, "most clicks agree");
    Expect(std::llabs(nLag - 87000000) <= 2000000, "the delay is 87 ms to 2 ms");

    std::vector<long long> offBeat(bursts.begin() + kClicks, bursts.end());
    const int nNone = EstimateLag(played, Hear(offBeat, 8000), 450000000, &nLag);
    printf("without clicks agree=%d\n", nNone);
    Expect(nNone < kClicks / 2, "the off-beat sound alone does not pass");

    const int nQuiet = EstimateLag(played, Hear(bursts, 150), 450000000, &nLag);
    printf("too quiet agree=%d\n", nQuiet);
    Expect(nQuiet < kClicks / 2, "clicks under the noise are not heard");

    if (g_nFailures == 0) {
        printf("MIC_TEST_OK\n");
    }
    return g_nFailures == 0 ? 0 : 1;
}
