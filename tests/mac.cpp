// 測試：Mac 的顯示卡（Metal）、Linux 和 macOS 寫法不同的小東西
#include <sys/stat.h>

#include "../engine/core/os.h"
#include "../engine/scene/film.h"
#include "test.h"

static std::string mex(const std::string& n) { return joinPath(I2M_ROOT, "examples/" + n + "/film.json"); }

TEST(os_path, "系統 執行檔自己的路徑、不會漏給子程序的管線") {
    const std::string e = exePath(); struct stat st; CHECK(!e.empty() && e[0] == '/' && stat(e.c_str(), &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & S_IXUSR), "拿到「%s」", e.c_str());
    int p[2] = {-1, -1}; CHECK(pipePrivate(p), "開不了管線"); char c = 0;
    for (int i = 0; i < 2; i++) CHECK(fcntl(p[i], F_GETFD) & FD_CLOEXEC, "第 %d 端會傳給子程序", i);
    CHECK(write(p[1], "x", 1) == 1 && read(p[0], &c, 1) == 1 && c == 'x', "寫進去的讀不出來"); close(p[0]); close(p[1]);
}

TEST(gpu_idle, "顯示卡 等到全部做完，是真的做完") {
    Vk vk; std::string err; if (!vk.init(&err)) { LOG("  （跳過：%s）", err.c_str()); return; }
    const VkDeviceSize n = 256ull << 20; const VkBufferUsageFlags u = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT; Buf a = vk.buffer(n, u, MEM_GPU), b = vk.buffer(n, u, MEM_GPU);
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0}; VkFence f; vkCheck(vkCreateFence(vk.dev, &fi, nullptr, &f), "柵欄");
    VkCommandBuffer cb = vk.begin(); VkBufferCopy c{0, 0, n}; for (int i = 0; i < 16; i++) { vkCmdCopyBuffer(cb, i & 1 ? b.b : a.b, i & 1 ? a.b : b.b, 1, &c); barrierAll(cb); }      // 4 GB 的搬運：不可能一送出去就做完
    vk.submit(cb, f); vkDeviceWaitIdle(vk.dev); CHECK(vkGetFenceStatus(vk.dev, f) == VK_SUCCESS, "說做完了，其實還在搬");
    vkDestroyFence(vk.dev, f, nullptr); vk.free(a); vk.free(b); vk.destroy();
}

TEST(gpu_slice, "顯示卡 切成小段算，和一次算完一模一樣") {
    Film F; if (!F.load(mex("objects"))) { CHECK(false, "讀不了範例"); return; }
    Renderer R; std::string err; if (!R.init(&err)) { LOG("  （跳過：%s）", err.c_str()); return; }
    Stage S; if (!S.attach(R, F, &err)) { CHECK(false, "%s", err.c_str()); return; }
    RenderJob j; j.w = 322; j.h = 182; j.spp = 12; j.batch = 5; Image one, cut;      // 大小故意不是 8 的倍數，取樣數也除不盡
    R.vk.sliceMs = 0; renderFrame(S, 1, j, one);
    for (f64 ms : {0.05, 1.0, 1000.0}) {                      // 一排一段、幾排一段、一次好幾個取樣
        R.vk.sliceMs = ms; for (int k = 0; k < 2; k++) renderFrame(S, 1, j, cut);      // 第二次才照量到的時間切
        size_t bad = one.px.size() != cut.px.size(); int most = 0; for (size_t i = 0; i < one.px.size() && !bad; i++) most = mmax(most, std::abs((int)one.px[i] - (int)cut.px[i])); CHECK(!bad && most <= 1, "每段 %g 毫秒：最多差 %d（滿分 255）", ms, most);
    }
}
