#pragma once

// The results breakdown (host/core/results.cpp): each input slot's gems caught and missed by bar
// in the song that plays, for the solo stats screen's breakdown view.

#ifdef __cplusplus
extern "C" {
#endif

/** The parts of the song the breakdown splits it into. */
#define HOST_RESULT_PARTS 4

/** One player's breakdown of the last song. */
struct HostResults {
    /** Each part's first and last bar, from 1, and the share of its gems caught (0 to 100). */
    int anFirstBar[HOST_RESULT_PARTS], anLastBar[HOST_RESULT_PARTS], anPercent[HOST_RESULT_PARTS];
    /** Each part's gems caught and missed. A part with neither shows no share. */
    int anCaught[HOST_RESULT_PARTS], anMissed[HOST_RESULT_PARTS];
    /** Misses that ended a run of caught gems, and the longest run. */
    int nStreakBreaks, nLongestStreak;
};

/** Forget every slot's gems. GrooveWorld::StartPlay() calls it as a song starts. */
void HostResultsReset(void);

/** Count a gem at bar nBar (from 0) for the input slot nSlot. Catcher calls it. */
void HostResultsGem(int nSlot, int nBar, int bCaught);

/**
 * The breakdown of slot nSlot's song so far in *pResults, also written to the event log. Returns 0
 * when the slot has no gems.
 */
int HostResultsGet(int nSlot, struct HostResults *pResults);

#ifdef __cplusplus
}
#endif
