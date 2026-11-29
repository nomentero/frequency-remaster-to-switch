// The results breakdown. The song splits into HOST_RESULT_PARTS parts of equal bars, up to the last
// bar with a gem.

#include <algorithm>
#include <string.h>
#include <vector>

#include "hostresults.h"

extern "C" void HostEvent(const char *pszFormat, ...); // host/core/logs.cpp

namespace {

constexpr int kSlots = 4;

struct Gem {
    int nBar;
    bool bCaught;
};

struct Slot {
    std::vector<Gem> gems;
    int nStreak = 0;
    int nBreaks = 0;
    int nLongest = 0;
};

Slot g_slots[kSlots];

} // namespace

extern "C" {

void HostResultsReset() {
    for (Slot &slot : g_slots) {
        slot = Slot();
    }
}

void HostResultsGem(int nSlot, int nBar, int bCaught) {
    if (nSlot < 0 || nSlot >= kSlots || nBar < 0) {
        return;
    }
    Slot &slot = g_slots[nSlot];
    slot.gems.push_back({nBar, bCaught != 0});
    if (bCaught != 0) {
        slot.nLongest = std::max(slot.nLongest, ++slot.nStreak);
    } else {
        slot.nBreaks += slot.nStreak > 0;
        slot.nStreak = 0;
    }
}

int HostResultsGet(int nSlot, HostResults *pResults) {
    memset(pResults, 0, sizeof(*pResults));
    if (nSlot < 0 || nSlot >= kSlots || g_slots[nSlot].gems.empty()) {
        return 0;
    }
    const Slot &slot = g_slots[nSlot];
    int nBars = 0;
    for (const Gem &gem : slot.gems) {
        nBars = std::max(nBars, gem.nBar + 1);
    }
    for (int i = 0; i < HOST_RESULT_PARTS; ++i) {
        pResults->anFirstBar[i] = nBars * i / HOST_RESULT_PARTS + 1;
        pResults->anLastBar[i] = std::max(nBars * (i + 1) / HOST_RESULT_PARTS, 1);
    }
    for (const Gem &gem : slot.gems) {
        const int nPart = std::min(gem.nBar * HOST_RESULT_PARTS / nBars, HOST_RESULT_PARTS - 1);
        ++(gem.bCaught ? pResults->anCaught : pResults->anMissed)[nPart];
    }
    for (int i = 0; i < HOST_RESULT_PARTS; ++i) {
        const int nGems = pResults->anCaught[i] + pResults->anMissed[i];
        pResults->anPercent[i] = nGems > 0 ? pResults->anCaught[i] * 100 / nGems : 0;
        HostEvent("breakdown slot=%d part=%d bars=%d-%d caught=%d missed=%d percent=%d",
                  nSlot,
                  i,
                  pResults->anFirstBar[i],
                  pResults->anLastBar[i],
                  pResults->anCaught[i],
                  pResults->anMissed[i],
                  pResults->anPercent[i]);
    }
    pResults->nStreakBreaks = slot.nBreaks;
    pResults->nLongestStreak = slot.nLongest;
    HostEvent("breakdown slot=%d breaks=%d longest=%d", nSlot, slot.nBreaks, slot.nLongest);
    return 1;
}

} // extern "C"
