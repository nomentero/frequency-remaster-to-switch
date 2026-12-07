#include <dirent.h>
#include <ftw.h>
#include <malloc.h>
#include <pwd.h>
#include <reent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <string>

extern "C" {

int posix_memalign(void **ppBlock, size_t nAlignment, size_t nSize) {
    *ppBlock = memalign(nAlignment, nSize);
    return *ppBlock != nullptr ? 0 : 12;
}

// The game defines read() and write() for itself, so these reach the C library's own calls.
ssize_t pread(int nFile, void *pBuffer, size_t nLength, off_t nOffset) {
    if (_lseek_r(_REENT, nFile, nOffset, SEEK_SET) < 0) {
        return -1;
    }
    return _read_r(_REENT, nFile, pBuffer, nLength);
}

ssize_t pwrite(int nFile, const void *pBuffer, size_t nLength, off_t nOffset) {
    if (_lseek_r(_REENT, nFile, nOffset, SEEK_SET) < 0) {
        return -1;
    }
    return _write_r(_REENT, nFile, pBuffer, nLength);
}

uid_t getuid(void) {
    return 0;
}

struct passwd *getpwuid(uid_t) {
    static char s_szHome[] = "sdmc:/switch/frequency";
    static struct passwd s_user;
    s_user.pw_dir = s_szHome;
    return &s_user;
}
}

namespace {

int Walk(const std::string &path,
         int (*pfnVisit)(const char *, const struct stat *, int, struct FTW *),
         int nLevel) {
    struct stat status;
    if (stat(path.c_str(), &status) != 0) {
        return -1;
    }
    const bool bDirectory = S_ISDIR(status.st_mode);
    struct FTW position = {static_cast<int>(path.find_last_of('/') + 1), nLevel};
    const int nResult = pfnVisit(path.c_str(), &status, bDirectory ? FTW_D : FTW_F, &position);
    if (nResult != 0 || !bDirectory) {
        return nResult;
    }
    DIR *pDirectory = opendir(path.c_str());
    for (dirent *pEntry; pDirectory != nullptr && (pEntry = readdir(pDirectory));) {
        if (strcmp(pEntry->d_name, ".") == 0 || strcmp(pEntry->d_name, "..") == 0) {
            continue;
        }
        const int nChild = Walk(path + "/" + pEntry->d_name, pfnVisit, nLevel + 1);
        if (nChild != 0) {
            closedir(pDirectory);
            return nChild;
        }
    }
    if (pDirectory != nullptr) {
        closedir(pDirectory);
    }
    return 0;
}

} // namespace

extern "C" int nftw(const char *pszPath,
                    int (*pfnVisit)(const char *, const struct stat *, int, struct FTW *),
                    int,
                    int) {
    return Walk(pszPath, pfnVisit, 0);
}
