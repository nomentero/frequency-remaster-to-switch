// The release's title file list (update-files.h). Built with -DUPDATE_FILES_TEST and update-sig.c
// it is a program that checks the parser on good and forged lists:
//   cc -DUPDATE_FILES_TEST host/ps5/update-files.c host/ps5/update-sig.c -lcrypto -o update-files
#include "update-files.h"

#include <stdio.h>
#include <string.h>

int HostTitlePathAllowed(const char *pszPath) {
    static const char *const kFiles[] = {"cacert.pem", "frequency.ini.example"};
    static const char *const kFolders[] = {"sce_sys/", "sce_module/"};
    for (size_t i = 0; i < sizeof(kFiles) / sizeof(kFiles[0]); ++i) {
        if (strcmp(pszPath, kFiles[i]) == 0) {
            return 1;
        }
    }
    for (size_t i = 0; i < sizeof(kFolders) / sizeof(kFolders[0]); ++i) {
        const size_t nFolder = strlen(kFolders[i]);
        const char *pszName = pszPath + nFolder;
        // One level down, a name of letters, digits, dots, dashes, and underscores, not all dots.
        if (strncmp(pszPath, kFolders[i], nFolder) == 0 && pszName[0] != '\0' &&
            strspn(pszName, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") ==
                strlen(pszName) &&
            strspn(pszName, ".") != strlen(pszName)) {
            return 1;
        }
    }
    return 0;
}

int HostParseTitleFiles(const char *pszText, TitleFile *pFiles, int nCapacity) {
    int nFiles = 0;
    for (const char *pszLine = pszText; *pszLine != '\0';) {
        const size_t nLine = strcspn(pszLine, "\n");
        char szLine[256];
        if (nLine >= sizeof(szLine) || nFiles == nCapacity) {
            return -1;
        }
        memcpy(szLine, pszLine, nLine);
        szLine[nLine] = '\0';
        pszLine += nLine + (pszLine[nLine] == '\n');
        if (nLine == 0) {
            continue;
        }
        TitleFile *pFile = &pFiles[nFiles];
        int nUsed = 0;
        if (sscanf(szLine,
                   "%64[0-9a-f] %ld %127s%n",
                   pFile->szDigest,
                   &pFile->nSize,
                   pFile->szPath,
                   &nUsed) != 3 ||
            nUsed != (int)nLine || strlen(pFile->szDigest) != 64 || pFile->nSize < 0 ||
            !HostTitlePathAllowed(pFile->szPath)) {
            return -1;
        }
        ++nFiles;
    }
    return nFiles;
}

void HostTitleAssetName(const char *pszPath, char *pszOut, unsigned long nOut) {
    snprintf(pszOut, nOut, "title.%s", pszPath);
    for (char *pszAt = pszOut; *pszAt != '\0'; ++pszAt) {
        *pszAt = *pszAt == '/' ? '.' : *pszAt;
    }
}

#ifdef UPDATE_FILES_TEST
static int g_nFailures = 0;

static void Expect(int bOk, const char *pszWhat) {
    if (!bOk) {
        fprintf(stderr, "update-files: %s\n", pszWhat);
        ++g_nFailures;
    }
}

int main(void) {
    static const char kDigest[] =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    char szGood[1024];
    snprintf(szGood,
             sizeof(szGood),
             "%s 182140 cacert.pem\n%s 849 sce_sys/param.json\n%s 324333 sce_sys/icon0.png\n\n"
             "%s 1284674 sce_module/libc.prx\n",
             kDigest,
             kDigest,
             kDigest,
             kDigest);
    TitleFile files[TITLE_FILES_MAX];
    const int nGood = HostParseTitleFiles(szGood, files, TITLE_FILES_MAX);
    Expect(nGood == 4, "the good list has four files");
    Expect(nGood == 4 && strcmp(files[2].szPath, "sce_sys/icon0.png") == 0 &&
               files[2].nSize == 324333,
           "the icon's line reads back");
    static const char *const kForged[] = {"eboot.bin",
                                          "frequency.ini",
                                          "../eboot.bin",
                                          "sce_sys/../eboot.bin",
                                          "sce_sys/a/b",
                                          "/app0/cacert.pem",
                                          "sce_sys/..",
                                          "sce_sys/",
                                          "memcard/x",
                                          "Frequency (USA).iso"};
    for (size_t i = 0; i < sizeof(kForged) / sizeof(kForged[0]); ++i) {
        char szList[256];
        snprintf(szList, sizeof(szList), "%s 10 %s\n", kDigest, kForged[i]);
        Expect(HostParseTitleFiles(szList, files, TITLE_FILES_MAX) == -1, kForged[i]);
    }
    char szShort[256];
    snprintf(szShort, sizeof(szShort), "%.63s 10 cacert.pem\n", kDigest);
    Expect(HostParseTitleFiles(szShort, files, TITLE_FILES_MAX) == -1, "a short digest");
    snprintf(szShort, sizeof(szShort), "%s 10 cacert.pem extra\n", kDigest);
    Expect(HostParseTitleFiles(szShort, files, TITLE_FILES_MAX) == -1, "a fourth field");
    Expect(HostParseTitleFiles(szGood, files, 3) == -1, "more files than room");
    char szName[160];
    HostTitleAssetName("sce_sys/icon0.png", szName, sizeof(szName));
    Expect(strcmp(szName, "title.sce_sys.icon0.png") == 0, "the asset name");
    char szDigest[65];
    long nSize = 0;
    Expect(HostFileSha256("host/ps5/update-files.h", szDigest, &nSize) == 1 && nSize > 0 &&
               strlen(szDigest) == 64,
           "a file's digest");
    Expect(HostFileSha256("no such file", szDigest, &nSize) == 0, "a missing file has no digest");
    if (g_nFailures == 0) {
        puts("UPDATE_FILES_OK");
    }
    return g_nFailures == 0 ? 0 : 1;
}
#endif
