#pragma once

// The microphone half of the latency calibration (host/audio/mic.cpp): the clicks heard in the
// microphone's samples, and the delay from each click the game played to the click heard.

#include <algorithm>
#include <cstdlib>
#include <vector>

/**
 * Finds the start of each click in a microphone's samples. Each millisecond of samples has a
 * level (the mean of the absolute samples). A level kRise times the quiet level before it, and at
 * least kMinLevel, starts a click, and the kGapNs after it belong to the same click.
 */
class ClickFinder {
public:
    static constexpr int kRise = 4;
    static constexpr int kMinLevel = 300;
    static constexpr long long kGapNs = 50000000;

    explicit ClickFinder(int nRate) : nRate_(nRate), nBlock_(std::max(nRate / 1000, 1)) {
    }

    /** Take nCount samples, the last of them heard at nEndNs. */
    void Add(const short *pSamples, int nCount, long long nEndNs) {
        for (int i = 0; i < nCount; ++i) {
            nSum_ += std::abs(static_cast<int>(pSamples[i]));
            if (++nInBlock_ < nBlock_) {
                continue;
            }
            const long long nLevel = nSum_ / nBlock_;
            const long long nStartNs =
                nEndNs -
                (static_cast<long long>(nCount - 1 - i) + nBlock_ - 1) * 1000000000 / nRate_;
            nSum_ = 0;
            nInBlock_ = 0;
            if (nQuiet_ < 0) {
                nQuiet_ = nLevel;
            }
            if (nLevel >= kMinLevel && nLevel >= nQuiet_ * kRise &&
                (clicks_.empty() || nStartNs - clicks_.back() >= kGapNs)) {
                clicks_.push_back(nStartNs);
            }
            // The quiet level follows the level slowly, and a click raises it for its length.
            nQuiet_ = std::max<long long>((nQuiet_ * 31 + nLevel) / 32, 1);
        }
    }

    const std::vector<long long> &Clicks() const {
        return clicks_;
    }

private:
    int nRate_;
    int nBlock_;
    int nInBlock_ = 0;
    long long nSum_ = 0;
    long long nQuiet_ = -1;
    std::vector<long long> clicks_;
};

/**
 * The delay from the clicks played (at the times in played) to the clicks heard, in *pLagNs: the
 * delay that the most played clicks have a heard click at, to 10 ms, then the median of the delays
 * within 15 ms of it. A heard click between 0 and nMaxNs after a played one is a candidate, so
 * other sounds (the menu music) rarely line up with enough played clicks. Returns how many played
 * clicks agree.
 */
inline int EstimateLag(const std::vector<long long> &played,
                       const std::vector<long long> &heard,
                       long long nMaxNs,
                       long long *pLagNs) {
    constexpr long long kBinNs = 10000000;
    constexpr long long kNearNs = 15000000;
    std::vector<int> bins(static_cast<size_t>(nMaxNs / kBinNs) + 1, 0);
    for (long long nPlayed : played) {
        std::vector<bool> counted(bins.size(), false);
        for (long long nHeard : heard) {
            const long long nLag = nHeard - nPlayed;
            if (nLag >= 0 && nLag <= nMaxNs && !counted[nLag / kBinNs]) {
                counted[nLag / kBinNs] = true;
                ++bins[nLag / kBinNs];
            }
        }
    }
    const long long nCentre =
        (std::max_element(bins.begin(), bins.end()) - bins.begin()) * kBinNs + kBinNs / 2;
    std::vector<long long> lags;
    for (long long nPlayed : played) {
        long long nBest = -1;
        for (long long nHeard : heard) {
            const long long nLag = nHeard - nPlayed;
            if (std::llabs(nLag - nCentre) <= kNearNs &&
                (nBest < 0 || std::llabs(nLag - nCentre) < std::llabs(nBest - nCentre))) {
                nBest = nLag;
            }
        }
        if (nBest >= 0) {
            lags.push_back(nBest);
        }
    }
    if (lags.empty()) {
        return 0;
    }
    std::sort(lags.begin(), lags.end());
    *pLagNs = lags[lags.size() / 2];
    return static_cast<int>(lags.size());
}
