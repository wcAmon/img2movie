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

// Linux（arm64、NVIDIA）：每開一次就重新載入一次驅動，十幾次以後真的顯示卡會從清單上消失，不聲不響換成用 CPU 假裝的那一張，再算就當掉
TEST(gpu_again, "顯示卡 同一個程式開關四十次：每次都是同一張卡") {
    std::string first; for (int i = 0; i < 40; i++) {
        Vk vk; std::string err; if (!vk.init(&err)) { if (!i) { LOG("  （跳過：%s）", err.c_str()); return; } CHECK(false, "第 %d 次開不了：%s", i + 1, err.c_str()); return; }
        if (!i) first = vk.name; const std::string now = vk.name; vk.destroy(); if (now != first) { CHECK(false, "第 %d 次換成了 %s，第一次是 %s", i + 1, now.c_str(), first.c_str()); return; }
    }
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

TEST(gpu_near, "顯示卡 貼到鏡頭前的東西不畫：一片葉子飄過來，不會糊掉半個畫面；拍很近的東西照樣看得到") {
    Renderer R; std::string err; if (!R.init(&err)) { LOG("  （跳過：%s）", err.c_str()); return; }      // 一塊紅板子擋在鏡頭前，後面三公尺是白牆；中間那幾個像素有多紅
    auto red = [&](f32 off, f32 wall, const char* more = "") { Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(strf(R"({"title":"x","fps":24,"duration":1,"size":[64,36],"sky":{"elevation":50},"models":{"牆":{"make":"shape","parts":[{"box":[9,9,0.1],"color":"#d8d8d8"}]},"板":{"make":"shape","parts":[{"box":[%g,%g,0.004],"color":"#c01010"}]},"窗":{"make":"shape","parts":[{"box":[4,4,0.006],"material":"glass"}]}},"place":[%s{"model":"牆","at":[0,1,%g]},{"model":"板","at":[0,1,%g]}],"shots":[{"from":0,"to":1,"at":[0,1,0],"look":[0,1,-1],"fov":40,"fstop":4,"focus":%g}]})", off, off, more, -wall, -off, wall), &e); CHECK(e.empty(), "%s", e.c_str());
        if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return 0.0; } Stage S; if (!S.attach(R, F, &err)) { CHECK(false, "%s", err.c_str()); return 0.0; } RenderJob j; j.w = 64; j.h = 36; j.spp = 16; Image im; renderFrame(S, 0, j, im); f64 r = 0, g = 0; const size_t ch = im.px.size() / (64 * 36); for (int y = 14; y < 22; y++) for (int x = 28; x < 36; x++) { const size_t i = (size_t)(y * 64 + x) * ch; r += im.px[i]; g += im.px[i + 1]; } return r / (r + g + 1); };
    const f64 leaf = red(0.08f, 3), hand = red(0.6f, 3), macro = red(0.08f, 0.25f), pane = red(1.6f, 3, R"({"model":"窗","at":[0,1,-1.5]},)"); CHECK(leaf < 0.55 && hand > 0.7 && macro > 0.7 && pane > 0.7, "鏡頭前 8 公分 %.2f（要看得到後面的白牆）、60 公分 %.2f、對焦在 25 公分時的 8 公分 %.2f、玻璃後面 10 公分 %.2f（都要是紅的）", leaf, hand, macro, pane);
}

TEST(gpu_side, "顯示卡 烘光分得出起點在外面、還是埋在實心的東西裡") {
    Film F; if (!F.load(mex("objects"))) { CHECK(false, "讀不了範例"); return; }
    Renderer R; std::string err; if (!R.init(&err)) { LOG("  （跳過：%s）", err.c_str()); return; }
    Stage S; if (!S.attach(R, F, &err)) { CHECK(false, "%s", err.c_str()); return; }
    std::vector<BakePoint> p; std::vector<BakeLight> b; Rng r(5);       // 一半在柏油路上方往下看，一半在磚房子（實心的）裡面往四面八方看（會有一成看到窗戶的玻璃，不算實心）
    for (int i = 0; i < 400; i++) { const Vec3 d(r.f() - 0.5f, r.f() - 0.5f, r.f() - 0.5f); BakePoint q; q.mode = i & 1; q.p = (i & 1 ? Vec3(-4.6f, 1.5f, -4.5f) : Vec3(0, 1.5f, 5)) + d; q.n = Vec3(0, -1, 0); p.push_back(q); }
    RenderOpt o; S.frame(0); R.bake(p, 32, b, o); f64 in[2] = {0, 0}; for (int i = 0; i < 400; i++) in[i & 1] += b[(size_t)i].inside / 200;
    CHECK(in[0] < 0.05, "在路面上方，卻有 %.0f%% 的光線以為自己埋在東西裡", in[0] * 100); CHECK(in[1] > 0.8, "埋在房子裡，只有 %.0f%% 的光線知道", in[1] * 100);
}

TEST(soft_tree, "包圍盒樹 每個三角形剛好在一片葉子裡、盒子包得住、要記幾個算得對") {
    Rng r(7); std::vector<Vec3> p; std::vector<u32> ix; for (u32 i = 0; i < 20000; i++) { const Vec3 c(r.f() * 40, r.f() * 6, r.f() * 40); for (int k = 0; k < 3; k++) { p.push_back(c + Vec3(r.f(), r.f(), r.f()) * (i % 97 ? 0.3f : 8.0f)); ix.push_back(i * 3 + (u32)k); } }
    std::vector<Box3> boxes; for (size_t i = 0; i < ix.size(); i += 3) { Box3 b; for (int k = 0; k < 3; k++) b.add(p[ix[i + (size_t)k]]); boxes.push_back(b); }
    for (int one = 0; one < 2; one++) {                      // 0：三角形的樹；1：很多盒子的樹（上層用，每片葉子只裝一個）
        SoftTree t; if (one) softTree(boxes, t); else softTree(p, ix, t);
        std::vector<int> seen(boxes.size(), 0); std::vector<int> need(t.node.size(), 0); int bad = 0, fat = 0, order = 0; std::vector<Box3> all(t.node.size());
        for (size_t n = t.node.size(); n--;) {               // 照層排：孩子的編號一定比較大，倒著走就是從底層往上
            const SoftNode& q = t.node[n]; int kids = 0, deep = 0;
            for (int k = 0; k < 4; k++) if (q.c[k] != SOFT_NONE) {
                Box3 in; kids++; if (q.c[k] & SOFT_LEAF) { const u32 a = q.c[k] & 0x07ffffffu, m = (q.c[k] >> 27 & 15u) + 1; fat += one && m > 1; for (u32 i = a; i < a + m; i++) { seen[t.order[i]]++; in.add(boxes[t.order[i]]); } } else { order += q.c[k] <= n; in = all[q.c[k]]; deep = std::max(deep, need[q.c[k]]); }
                const Vec3 lo(q.lx[k], q.ly[k], q.lz[k]), hi(q.hx[k], q.hy[k], q.hz[k]); bad += in.lo.x < lo.x || in.lo.y < lo.y || in.lo.z < lo.z || in.hi.x > hi.x || in.hi.y > hi.y || in.hi.z > hi.z; all[n].add(in);
            }
            need[n] = std::max(0, kids - 1) + deep;
        }
        int miss = 0; for (int s : seen) miss += s != 1;
        CHECK(!miss && !bad && !fat && !order, "%s：%d 個沒有剛好出現一次、%d 個盒子包不住、%d 片葉子裝太多、%d 個次序不對", one ? "盒子" : "三角形", miss, bad, fat, order);
        CHECK(t.stack == need[0] && t.stack < SOFT_STACK && t.level.back() == t.node.size() && t.level.front() == 0, "要記 %d 個，算出來是 %d", need[0], t.stack);
    }
    SoftTree t; softTree(std::vector<Box3>(), t); CHECK(t.node.size() == 1 && t.order.empty() && !t.stack, "什麼都沒有的時候應該只有一個根"); for (u32 c : t.node[0].c) CHECK(c == SOFT_NONE, "空的樹不該有孩子");
}

TEST(gpu_soft, "顯示卡 沒有光追電路的卡自己走包圍盒樹，畫出來、烘出來都和硬體光追一樣") {
    const char* was = getenv("I2M_SOFT"); const std::string keep = was ? was : ""; bool skip = false;
    for (const char* n : {"objects", "people"}) {             // people：人物、衣服和頭髮每格都在動（樹的排法不變，只更新盒子）
        Image im[2]; std::vector<BakeLight> b[2]; std::vector<BakePoint> pts; Rng r(3); for (int i = 0; i < 3000; i++) { BakePoint p; p.p = Vec3(r.f() * 8 - 4, r.f() * 2 + 0.05f, r.f() * 8 - 4); p.mode = 1; p.r = 0.05f; pts.push_back(p); }
        for (int m = 0; m < 2 && !skip; m++) {
            setenv("I2M_SOFT", m ? "1" : "0", 1); Film F; if (!F.load(mex(n))) { CHECK(false, "讀不了 %s", n); break; }
            Renderer R; std::string err; if (!R.init(&err) || (!m && R.vk.soft)) { LOG("  （跳過：%s）", err.empty() ? "這張卡沒有光追電路，沒得比" : err.c_str()); skip = true; break; }
            Stage S; if (!S.attach(R, F, &err)) { CHECK(false, "%s", err.c_str()); break; }
            RenderJob j; j.w = 320; j.h = 180; j.spp = 16; for (f64 t : {1.0, 1.04, 1.08}) renderFrame(S, t, j, im[m]);
            RenderOpt o; o.bounces = F.bounces; R.bake(pts, 64, b[m], o);
        }
        if (skip || im[0].px.empty() || im[0].px.size() != im[1].px.size()) break;
        size_t off = 0; f64 sum = 0; for (size_t i = 0; i < im[0].px.size(); i++) { const int d = std::abs((int)im[0].px[i] - (int)im[1].px[i]); off += d > 2; sum += d; }
        CHECK(off < im[0].px.size() / 200 && sum < (f64)im[0].px.size() * 0.05, "%s：%.2f%% 的顏色差超過 2（滿分 255），平均差 %.3f", n, 100.0 * (f64)off / (f64)im[0].px.size(), sum / (f64)im[0].px.size());
        f64 e = 0, all = 0; for (size_t i = 0; i < pts.size(); i++) { e += len(b[0][i].c[0] - b[1][i].c[0]); all += len(b[0][i].c[0]); } CHECK(e < all * 0.005 && all > 0, "%s：烘出來的光差了 %.2f%%", n, 100 * e / all);
    }
    if (was) setenv("I2M_SOFT", keep.c_str(), 1); else unsetenv("I2M_SOFT");
}
