// Linux 和 macOS 寫法不一樣的小東西，集中在這裡
#pragma once
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

#include <string>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace i2m {

// 這個執行檔自己的完整路徑（問不到＝空字串）
inline std::string exePath() {
    char b[4096];
#ifdef __APPLE__
    uint32_t n = sizeof b; char r[4096]; if (_NSGetExecutablePath(b, &n) != 0 || !realpath(b, r)) return "";
    return r;
#else
    const ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1); return n > 0 ? std::string(b, (size_t)n) : "";
#endif
}
// 開一條管線，兩端都不傳給子程序
inline bool pipePrivate(int p[2]) {
#ifdef __APPLE__
    if (pipe(p) != 0) return false;
    for (int i = 0; i < 2; i++) fcntl(p[i], F_SETFD, FD_CLOEXEC);
    return true;
#else
    return pipe2(p, O_CLOEXEC) == 0;
#endif
}

}  // namespace i2m
