// Linux 和 macOS 寫法不一樣的小東西，集中在這裡
#pragma once
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <string>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach/mach.h>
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
// 這個程式用了多少記憶體（位元組），到目前為止最多用到多少。macOS 上包含顯示卡的緩衝和被系統壓縮起來的；問不到＝0
struct MemUse { size_t now = 0, most = 0; };
inline MemUse memUse() {
    MemUse u;
#ifdef __APPLE__
    task_vm_info_data_t i; mach_msg_type_number_t n = TASK_VM_INFO_COUNT; if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&i, &n) == KERN_SUCCESS) u.now = (size_t)i.phys_footprint, u.most = (size_t)i.ledger_phys_footprint_peak;
#else
    if (FILE* f = fopen("/proc/self/status", "r")) { char b[256]; size_t k; while (fgets(b, sizeof b, f)) if (sscanf(b, "VmRSS: %zu", &k) == 1) u.now = k * 1024; else if (sscanf(b, "VmHWM: %zu", &k) == 1) u.most = k * 1024; fclose(f); }
#endif
    return u;
}

}  // namespace i2m
