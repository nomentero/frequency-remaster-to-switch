#pragma once

// The title files a release ships beside eboot.bin (sce_sys, sce_module, cacert.pem, and
// frequency.ini.example). The release's files.txt has a line per file, "<sha256> <size> <path>"
// with the path in the title folder, and files.txt.sig is the release key's signature of
// files.txt (update-sig.c). Each file is the release asset named "title." and its path with '/'
// as '.'. The updater (ps5.c) replaces each listed file whose digest differs from its copy.

#define TITLE_FILES_MAX 64

typedef struct {
    char szPath[128];
    char szDigest[65]; /* lowercase hexadecimal */
    long nSize;
} TitleFile;

/** 1 when the updater may write pszPath in the title folder. */
int HostTitlePathAllowed(const char *pszPath);

/**
 * Read files.txt (pszText) into pFiles. Returns the count, or -1 when a line is malformed, a path
 * is not allowed, or there are more than nCapacity lines.
 */
int HostParseTitleFiles(const char *pszText, TitleFile *pFiles, int nCapacity);

/** The release asset name of pszPath, "title." and the path with '/' as '.', in pszOut. */
void HostTitleAssetName(const char *pszPath, char *pszOut, unsigned long nOut);

/**
 * The SHA-256 of the file at pszPath as lowercase hexadecimal in pszDigest (65 bytes), with its
 * size in *pnSize. Returns 0 when the file cannot be read (update-sig.c).
 */
int HostFileSha256(const char *pszPath, char *pszDigest, long *pnSize);
