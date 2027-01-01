#pragma once
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <sys/stat.h>
#include "storage_manager.h"

namespace aquarium {

// v43.9.2 (B22): Unified, zero-heap, errno-aware file probing for ESP32-S3 FFat/VFS & host tests.
//
// Why NOT FFat.exists(path)?
// In Arduino-ESP32 3.0.7-cn (libraries/FS/src/vfs_api.cpp):
//   VFSImpl::exists() allocates two heap strings (malloc + strdup), calls stat(), AND opens the file
//   via fopen(temp, "r") consuming one of the limited maxOpenFiles slots (6). Consequently, FFat.exists()
//   returns boolean `false` identically for ENOENT, unmounted VFS, open-file exhaustion (EMFILE/ENFILE),
//   malloc OOM (ENOMEM), and flash/VFS I/O errors (EIO/ENODEV/EACCES).
//
// Calling POSIX ::stat() directly on "/ffat" + relPath with a fixed stack buffer avoids heap allocation,
// does not consume a file descriptor slot, and preserves the exact errno immediately after ::stat().
// When errno cannot prove ENOENT/ENOTDIR on a confirmed-mounted volume, this module degrades safely to
// Busy / OutOfMemory / IoError / Unknown — NEVER silently fabricating NotFound!

struct FileProbeResult {
    FileCheckResult status = FileCheckResult::Unknown;
    size_t size = 0u;
    int systemError = 0;
    bool isDirectory = false;
};

// Safely joins mountPoint (e.g. "/ffat") and validated relPath (must start with '/', no "..") into a fixed buffer.
inline bool buildVfsFullPath(const char *mountPoint, const char *relPath, char *out, size_t outCap) {
    if (!mountPoint || !mountPoint[0] || !relPath || relPath[0] != '/' || !out || outCap < 4u) {
        return false;
    }
    // Reject parent traversal or embedded control chars in externally supplied paths.
    for (const char *p = relPath; *p; ++p) {
        if (static_cast<unsigned char>(*p) < 0x20u) return false;
        if (p[0] == '.' && p[1] == '.') return false;
    }
    size_t mLen = std::strlen(mountPoint);
    while (mLen > 1u && mountPoint[mLen - 1u] == '/') --mLen;
    const size_t rLen = std::strlen(relPath);
    if (mLen + rLen + 1u > outCap) return false; // Truncation rejected!
    std::memcpy(out, mountPoint, mLen);
    std::memcpy(out + mLen, relPath, rLen);
    out[mLen + rLen] = '\0';
    return true;
}

// Pure, platform-independent POSIX stat() + errno classifier (shared verbatim between ESP32-S3 and host unit tests!).
inline FileCheckResult classifyPosixStatResult(bool fsMounted, int statRc, int savedErrno,
                                               bool isRegFile, bool isDir, bool allowDir = false) {
    if (!fsMounted) {
        return FileCheckResult::IoError;
    }
    if (statRc == 0) {
        if (isRegFile) return FileCheckResult::Valid;
        if (isDir) return allowDir ? FileCheckResult::Valid : FileCheckResult::InvalidFormat;
        return FileCheckResult::InvalidFormat;
    }
    switch (savedErrno) {
        case ENOENT:
        case ENOTDIR:
            return FileCheckResult::NotFound;
        case ENOMEM:
            return FileCheckResult::OutOfMemory;
        case EMFILE:
        case ENFILE:
        case EBUSY:
        case EAGAIN:
#ifdef ETXTBSY
        case ETXTBSY:
#endif
            return FileCheckResult::Busy;
        case EIO:
        case ENODEV:
        case ENXIO:
        case EROFS:
        case EACCES:
        case EPERM:
        case EFAULT:
        case EBADF:
        case EINVAL:
        case ENAMETOOLONG:
            return FileCheckResult::IoError;
        default:
            // Unknown or zero errno after a failed stat() MUST NOT be treated as NotFound!
            return FileCheckResult::Unknown;
    }
}

// Classifies an open()-after-stat() failure so EMFILE/ENOMEM/EIO never turn an existing file into NotFound.
inline FileCheckResult classifyPosixOpenError(bool fsMounted, int savedErrno) {
    if (!fsMounted) return FileCheckResult::IoError;
    switch (savedErrno) {
        case ENOENT:
        case ENOTDIR:
            return FileCheckResult::NotFound;
        case ENOMEM:
            return FileCheckResult::OutOfMemory;
        case EMFILE:
        case ENFILE:
        case EBUSY:
        case EAGAIN:
            return FileCheckResult::Busy;
        case EIO:
        case ENODEV:
        case ENXIO:
        case EROFS:
        case EACCES:
        case EPERM:
        case EINVAL:
            return FileCheckResult::IoError;
        default:
            return FileCheckResult::IoError;
    }
}

// Injectable stat template enabling deterministic host testing of every errno & mount combination.
template <typename StatFn>
inline FileProbeResult probePosixFileWithStat(bool fsMounted, const char *mountPoint, const char *relPath,
                                              StatFn statFn, bool allowDir = false) {
    FileProbeResult out{};
    if (!fsMounted) {
        out.status = FileCheckResult::IoError;
        out.systemError = ENODEV;
        return out;
    }
    char fullPath[128];
    if (!buildVfsFullPath(mountPoint, relPath, fullPath, sizeof(fullPath))) {
        out.status = FileCheckResult::InvalidFormat;
        out.systemError = EINVAL;
        return out;
    }
    struct stat st{};
    int savedErrno = 0;
    const int rc = statFn(fullPath, &st, savedErrno);
    out.systemError = (rc == 0) ? 0 : savedErrno;
    const bool isReg = (rc == 0) && S_ISREG(st.st_mode);
    const bool isDir = (rc == 0) && S_ISDIR(st.st_mode);
    out.isDirectory = isDir;
    out.status = classifyPosixStatResult(fsMounted, rc, savedErrno, isReg, isDir, allowDir);
    if (out.status == FileCheckResult::Valid && isReg) {
        out.size = (st.st_size >= 0) ? static_cast<size_t>(st.st_size) : 0u;
    }
    return out;
}

// Live POSIX ::stat() probe (works identically on ESP32-S3 VFS "/ffat" and host POSIX temp directories).
inline FileProbeResult probePosixFile(bool fsMounted, const char *mountPoint, const char *relPath,
                                      bool allowDir = false) {
    return probePosixFileWithStat(
        fsMounted, mountPoint, relPath,
        [](const char *fullPath, struct stat *st, int &errOut) -> int {
            errno = 0;
            const int rc = ::stat(fullPath, st);
            errOut = (rc == 0) ? 0 : errno;
            return rc;
        },
        allowDir);
}

// Bounded retry wrapper (at most 2 attempts) for transient Busy/IoError glitches.
template <typename ProbeFn>
inline FileProbeResult probeFileWithBoundedRetry(ProbeFn probeFn, uint8_t maxAttempts = 2u) {
    FileProbeResult res{};
    const uint8_t tries = (maxAttempts == 0u) ? 1u : maxAttempts;
    for (uint8_t a = 0u; a < tries; ++a) {
        res = probeFn();
        if (!isTransientOrUncertainCheck(res.status)) return res;
    }
    return res;
}

#ifdef ARDUINO
inline FileProbeResult probeFfatFile(const StorageManager *sm, const char *relPath, bool allowDir = false) {
    const bool mounted = sm ? sm->isMounted() : true;
    return probeFileWithBoundedRetry([&]() {
        return probePosixFile(mounted, "/ffat", relPath, allowDir);
    }, 2u);
}
#endif

} // namespace aquarium
