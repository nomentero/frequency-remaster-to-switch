// The microphone for the latency calibration: on the PS5 the controller's, through libSceAudioIn
// (loaded at run time, as the payload SDK has no stubs for it), and on Linux the default capture
// device through SDL. HostMicStart() opens it and finds clicks in it (micclicks.h) until
// HostMicStop(). Times are CLOCK_MONOTONIC.

#include <atomic>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <time.h>

#include <SDL.h>

#include "micclicks.h"

extern "C" void HostEvent(const char *pszFormat, ...); // host/core/logs.cpp

namespace {

long long NowNs() {
    timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<long long>(now.tv_sec) * 1000000000 + now.tv_nsec;
}

ClickFinder *g_pFinder = nullptr;

#ifdef __PROSPERO__
extern "C" int sceKernelLoadStartModule(const char *pszPath,
                                        size_t nArgs,
                                        const void *pArgs,
                                        unsigned nFlags,
                                        void *pOpt,
                                        int *pnResult);
extern "C" int sceKernelDlsym(int nHandle, const char *pszSymbol, void **ppAddress);
extern "C" int sceUserServiceGetLoginUserIdList(int anUsers[4]);

// sceAudioInOpen's types: voice is 16 kHz, general 48 kHz; both read 256 mono 16-bit samples.
constexpr unsigned kGrain = 256;
constexpr struct {
    unsigned nType, nRate;
} kModes[] = {{1, 48000}, {0, 16000}};

int (*g_pfnOpen)(
    int nUser, unsigned nType, unsigned nIndex, unsigned nGrain, unsigned nRate, unsigned nParam);
int (*g_pfnInput)(int nHandle, void *pSamples);
int (*g_pfnClose)(int nHandle);
int g_nHandle = -1;
std::atomic<bool> g_bStop{false};
pthread_t g_thread;

bool LoadAudioIn() {
    if (g_pfnOpen != nullptr) {
        return true;
    }
    int nModule = sceKernelLoadStartModule("libSceAudioIn.sprx", 0, nullptr, 0, nullptr, nullptr);
    if (nModule < 0) {
        nModule = sceKernelLoadStartModule(
            "/system/common/lib/libSceAudioIn.sprx", 0, nullptr, 0, nullptr, nullptr);
    }
    const bool bOk =
        nModule >= 0 &&
        sceKernelDlsym(nModule, "sceAudioInOpen", reinterpret_cast<void **>(&g_pfnOpen)) == 0 &&
        sceKernelDlsym(nModule, "sceAudioInInput", reinterpret_cast<void **>(&g_pfnInput)) == 0 &&
        sceKernelDlsym(nModule, "sceAudioInClose", reinterpret_cast<void **>(&g_pfnClose)) == 0;
    HostEvent("mic module=0x%x ok=%d", nModule, bOk);
    if (!bOk) {
        g_pfnOpen = nullptr;
    }
    return bOk;
}

void *ReadMic(void *) {
    short asSamples[kGrain];
    while (!g_bStop.load()) {
        if (g_pfnInput(g_nHandle, asSamples) < 0) {
            break;
        }
        g_pFinder->Add(asSamples, kGrain, NowNs());
    }
    return nullptr;
}

bool OpenMic() {
    if (!LoadAudioIn()) {
        return false;
    }
    int anUsers[4] = {-1, -1, -1, -1};
    sceUserServiceGetLoginUserIdList(anUsers);
    for (const auto &mode : kModes) {
        g_nHandle = g_pfnOpen(anUsers[0], mode.nType, 0, kGrain, mode.nRate, 0);
        HostEvent("mic open user=%d type=%u rate=%u handle=0x%x",
                  anUsers[0],
                  mode.nType,
                  mode.nRate,
                  g_nHandle);
        if (g_nHandle >= 0) {
            g_pFinder = new ClickFinder(static_cast<int>(mode.nRate));
            g_bStop = false;
            pthread_create(&g_thread, nullptr, ReadMic, nullptr);
            return true;
        }
    }
    return false;
}

void CloseMic() {
    g_bStop = true;
    pthread_join(g_thread, nullptr);
    g_pfnClose(g_nHandle);
    g_nHandle = -1;
}
#else
SDL_AudioDeviceID g_nDevice = 0;

void Captured(void *, Uint8 *pData, int nBytes) {
    g_pFinder->Add(reinterpret_cast<const short *>(pData), nBytes / 2, NowNs());
}

bool OpenMic() {
    SDL_InitSubSystem(SDL_INIT_AUDIO);
    SDL_AudioSpec want;
    SDL_AudioSpec have;
    memset(&want, 0, sizeof(want));
    want.freq = 48000;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 480; // 10 ms
    want.callback = Captured;
    g_nDevice = SDL_OpenAudioDevice(nullptr, 1, &want, &have, 0);
    HostEvent("mic open device=%u driver=%s", g_nDevice, SDL_GetCurrentAudioDriver());
    if (g_nDevice == 0) {
        return false;
    }
    g_pFinder = new ClickFinder(have.freq);
    SDL_PauseAudioDevice(g_nDevice, 0);
    return true;
}

void CloseMic() {
    SDL_CloseAudioDevice(g_nDevice);
    g_nDevice = 0;
}
#endif

} // namespace

extern "C" {

/** Open the microphone and start finding clicks. Returns 0 when there is no microphone. */
int HostMicStart() {
    if (g_pFinder != nullptr) {
        return 1;
    }
    return OpenMic() ? 1 : 0;
}

/** The current time on the clock the microphone's clicks use. */
long long HostMicNowNs() {
    return NowNs();
}

/**
 * Close the microphone and find the delay from the clicks played at anPlayedNs to the clicks
 * heard, in *pnLagNs. Returns how many played clicks agree on it.
 */
int HostMicStop(const long long *anPlayedNs, int nPlayed, long long *pnLagNs) {
    if (g_pFinder == nullptr) {
        return 0;
    }
    CloseMic();
    const std::vector<long long> played(anPlayedNs, anPlayedNs + nPlayed);
    const int nAgree = EstimateLag(played, g_pFinder->Clicks(), 450000000, pnLagNs);
    // Each click heard, in ms from the first played, for a calibration that does not agree.
    std::string heard;
    for (long long nHeard : g_pFinder->Clicks()) {
        heard += " " + std::to_string((nHeard - (played.empty() ? 0 : played[0])) / 1000000);
    }
    std::string times;
    for (long long nPlayed : played) {
        times += " " + std::to_string((nPlayed - played[0]) / 1000000);
    }
    HostEvent("mic played_ms=%s", times.c_str());
    HostEvent("mic heard_ms=%s", heard.c_str());
    HostEvent("mic heard=%d agree=%d lag_ns=%lld",
              static_cast<int>(g_pFinder->Clicks().size()),
              nAgree,
              nAgree > 0 ? *pnLagNs : 0);
    delete g_pFinder;
    g_pFinder = nullptr;
    return nAgree;
}

} // extern "C"
