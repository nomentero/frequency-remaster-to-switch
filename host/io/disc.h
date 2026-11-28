#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** What HostDiscCheck() found at FREQ_DISC. */
typedef enum {
    kDiscOk = 0,     /*!< A complete image of the game, now open. */
    kDiscMissing,    /*!< FREQ_DISC is not set, or there is no file there. */
    kDiscUnreadable, /*!< The file is not a disc image of a PlayStation 2 game. */
    kDiscIncomplete, /*!< The image is shorter than its volume (a copy still running). */
    kDiscWrongGame,  /*!< The image is another game's disc. */
} HostDiscState;

/** What HostDiscCheck() found, for the guide (host/core/guide.cpp). */
typedef struct {
    char szName[256];          /*!< The image's file name, without its folder. */
    char szGame[32];           /*!< The other game's boot file, for kDiscWrongGame. */
    unsigned long long llHave; /*!< The image's data bytes, for kDiscIncomplete. */
    unsigned long long llWant; /*!< The volume's bytes, for kDiscIncomplete. */
} HostDiscReport;

/**
 * Looks for the disc image again (host/ps5/ps5.c, on the PS5) and checks it: an ISO 9660 image of
 * 2048-byte sectors or a raw CD dump of 2352-byte sectors, complete, with Frequency (USA)'s boot
 * file. Opens it for the game when it is.
 */
HostDiscState HostDiscCheck(HostDiscReport *pReport);

/** Shows the disc guide until HostDiscCheck() passes (host/core/guide.cpp). */
void HostDiscGuide(void);

/** The PS5 looks in its title folder again; Linux has no hook (FREQ_DISC is the path). */
void HostFindDisc(void) __attribute__((weak));

/** The folder the guide identifies: the title folder's real path on the PS5. */
const char *HostDiscFolder(void) __attribute__((weak));

#ifdef __cplusplus
}
#endif
