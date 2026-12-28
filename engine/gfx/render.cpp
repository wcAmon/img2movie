#include "render.h"

#include <functional>
#include <stdexcept>

#include "shaders.inc"                                      // 建置時產生：SPV_pt、SPV_filter、SPV_post…（Mac 上內容是 Metal 的著色器原始碼）

namespace i2m {

const char* const MAT_KIND_NAME[K_COUNT] = {"plain", "stone", "ground", "bark", "leaf", "grass", "skin", "hair", "coat", "cloth", "leather", "metal", "eye", "hoof", "moss", "petal", "wood", "tile", "glass", "water", "light"};

static u16 half(f32 f) {
    u32 x; memcpy(&x, &f, 4);
    u32 s = (x >> 16) & 0x8000; i32 e = (i32)((x >> 23) & 255) - 112; u32 m = x & 0x7fffff;
    if (e <= 0) { if (e < -10) return (u16)s; m |= 0x800000; u32 t = (u32)(14 - e); return (u16)(s | ((m + (1u << (t - 1))) >> t)); }
    if (e >= 31) return (u16)(s | 0x7bff);
    u32 r = s | (u32)e << 10 | m >> 13; if (m & 0x1000) r++;
    return (u16)r;
}
u32 packHalf2(Vec2 v) { return (u32)half(v.x) | (u32)half(v.y) << 16; }
u32 packSnorm2(Vec2 v) { auto q = [](f32 x) { return (u32)(u16)(i16)lrintf(mclamp(x, -1.0f, 1.0f) * 32767); }; return q(v.x) | q(v.y) << 16; }

namespace {
struct GInst { u64 pos, prev, attr, idx, rest, pad8; u32 matBase, seed, flags, pad; Vec4 tint, p0, p1, p2; };
static_assert(sizeof(GInst) == 128);
static_assert(sizeof(Material) == 96);
static_assert(sizeof(SoftNode) == 112 && sizeof(SoftTri) == 40 && sizeof(SoftInst) == 128);
struct FrameU {
    Vec4 camPos, camR, camU, camF, prvPos, prvR, prvU, prvF, sunDir, sunE, fogA, fogB, fogC, post0, post1, lift, gain, misc;
    u32 size[4], opt[4];
    u64 insts, mats;
    Vec4 skyAvg;
    u64 lamps; u32 nLamps, glow0; Vec4 sky2;
    u64 sTop, sWho;                                         // 只有 vk.soft 的著色器會看
};
struct Push { i32 a[4]; union { f32 b[4]; u32 u[4]; }; };
const VkFormat F32 = VK_FORMAT_R32G32B32A32_SFLOAT, F16 = VK_FORMAT_R16G16B16A16_SFLOAT;
enum { I_ACC_C, I_ACC_S, I_ACC_F, I_ACC_A, I_ACC_N, I_MV, I_C0, I_C1, I_S0, I_S1, I_F0, I_F1, I_HDR, I_HC, I_HS, I_HF, I_HN, I_HM, I_BLOOM0, I_COUNT = 24 };
const u32 QN = 8;
}  // namespace

VkPipeline Renderer::pipeline(const u32* code, size_t bytes) {
    VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, bytes, code};
    VkShaderModule m; vkCheck(vkCreateShaderModule(vk.dev, &si, nullptr, &m), "著色器");
    VkComputePipelineCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main", nullptr};
    ci.layout = pl_;
    VkPipeline p; vkCheck(vkCreateComputePipelines(vk.dev, vk.pcache, 1, &ci, nullptr, &p), "計算管線");
    vkDestroyShaderModule(vk.dev, m, nullptr);
    return p;
}

bool Renderer::init(std::string* err) {
    if (!vk.init(err)) return false;
    try {
        VkDescriptorSetLayoutBinding b[9] = {
            {0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, {1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, {5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 24, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
        const u32 skip = vk.soft;                           // 沒有光追的卡連「加速結構」這種東西都沒有：第一項不寫
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 9 - skip, b + skip};
        vkCheck(vkCreateDescriptorSetLayout(vk.dev, &li, nullptr, &dsl_), "描述子配置");
        VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 32};
        VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &dsl_, 1, &pr};
        vkCheck(vkCreatePipelineLayout(vk.dev, &pi, nullptr, &pl_), "管線配置");
        VkDescriptorPoolSize ps[5] = {{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 2}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 20}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 48}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2}};
        VkDescriptorPoolCreateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 2, 5 - skip, ps + skip};
        vkCheck(vkCreateDescriptorPool(vk.dev, &di, nullptr, &dp_), "描述子池");
        VkDescriptorSetLayout ls[2] = {dsl_, dsl_};
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, dp_, 2, ls};
        vkCheck(vkAllocateDescriptorSets(vk.dev, &ai, ds_), "描述子");
        auto samp = [&](VkSamplerAddressMode u, VkSamplerAddressMode v) {
            VkSamplerCreateInfo s{}; s.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO; s.magFilter = s.minFilter = VK_FILTER_LINEAR; s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; s.addressModeU = u; s.addressModeV = v; s.addressModeW = u; s.maxLod = 16;
            VkSampler r; vkCheck(vkCreateSampler(vk.dev, &s, nullptr, &r), "取樣器"); return r;
        };
        sampRepeat_ = samp(VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_REPEAT);
        sampSky_ = samp(VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
        sampClamp_ = samp(VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
        f64 t0 = nowSec();
        pt_ = vk.soft ? pipeline(SPV_pt_soft, sizeof SPV_pt_soft) : pipeline(SPV_pt, sizeof SPV_pt); if (vk.soft) refit_ = pipeline(SPV_refit, sizeof SPV_refit); flt_ = pipeline(SPV_filter, sizeof SPV_filter); post_ = pipeline(SPV_post, sizeof SPV_post); hair_ = pipeline(SPV_hair, sizeof SPV_hair);
        VLOG("著色器：%.2f 秒", nowSec() - t0);
        for (int i = 0; i < 2; i++) {
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
            vkCheck(vkCreateFence(vk.dev, &fi, nullptr, &fence_[i]), "柵欄");
            VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, vk.pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
            vkCheck(vkAllocateCommandBuffers(vk.dev, &ca, &cb_[i]), "指令緩衝");
            frameU_[i] = vk.buffer(sizeof(FrameU) * 64, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, MEM_UPLOAD); lampB_[i] = vk.buffer(40 * sizeof(Lamp), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, MEM_UPLOAD);
        }
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, QN * 2, 0};
        vkCheck(vkCreateQueryPool(vk.dev, &qi, nullptr, &qp_), "計時器");
        makeNoise();
        sky_ = vk.image(512, 256, 1, F16, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        SkyMap s; bakeSky(SkyDesc(), s); setSky(s);
        setMaterials({Material()});
        ready_ = true;
    } catch (std::exception& e) { if (err) *err = e.what(); return false; }
    return true;
}
void Renderer::freeMesh(GMesh& g) {
    if (g.as) vkDestroyAccelerationStructureKHR(vk.dev, g.as, nullptr);
    for (Buf* b : {&g.pos, &g.pos2, &g.attr, &g.idx, &g.blas, &g.scratch, &g.up[0], &g.up[1], &g.strands, &g.guide, &g.rest, &g.node, &g.tri, &g.par[0], &g.par[1]}) vk.free(*b);
}
void Renderer::clearScene() { if (!vk.dev) return; wait(); vkDeviceWaitIdle(vk.dev); for (auto& g : gm_) freeMesh(g); gm_.clear(); }
Renderer::~Renderer() {
    if (!vk.dev) { vk.destroy(); return; }
    vkDeviceWaitIdle(vk.dev);
    for (auto& g : gm_) freeMesh(g);
    if (tlas_) vkDestroyAccelerationStructureKHR(vk.dev, tlas_, nullptr);
    for (Buf* b : {&mats_, &insts_[0], &insts_[1], &tinst_[0], &tinst_[1], &tlasBuf_, &tlasScratch_, &scratch_, &frameU_[0], &frameU_[1], &lampB_[0], &lampB_[1], &out_, &read_[0], &read_[1], &instGpu_, &softNode_[0], &softNode_[1], &softInst_[0], &softInst_[1], &softTop_, &softWho_, &bakeIn_, &bakeAcc_, &bakeRd_}) vk.free(*b);
    for (auto& i : img_) vk.free(i);
    vk.free(noiseN_); vk.free(noiseW_); vk.free(sky_);
    for (VkSampler s : {sampRepeat_, sampSky_, sampClamp_}) if (s) vkDestroySampler(vk.dev, s, nullptr);
    for (VkPipeline p : {pt_, bake_, flt_, post_, hair_, refit_}) if (p) vkDestroyPipeline(vk.dev, p, nullptr);
    if (pl_) vkDestroyPipelineLayout(vk.dev, pl_, nullptr);
    if (dsl_) vkDestroyDescriptorSetLayout(vk.dev, dsl_, nullptr);
    if (dp_) vkDestroyDescriptorPool(vk.dev, dp_, nullptr);
    if (qp_) vkDestroyQueryPool(vk.dev, qp_, nullptr);
    for (VkFence f : fence_) if (f) vkDestroyFence(vk.dev, f, nullptr);
    vk.destroy();
}

static void toGeneral(VkCommandBuffer cb, Img& im) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, im.layout, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, im.i, {VK_IMAGE_ASPECT_COLOR_BIT, 0, (u32)im.mips, 0, 1}};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    im.layout = VK_IMAGE_LAYOUT_GENERAL;
}
void Renderer::uploadImage(Img& im, const void* data, size_t bytes) {
    Buf s = vk.buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD);
    memcpy(s.map, data, bytes);
    VkCommandBuffer cb = vk.begin();
    toGeneral(cb, im);
    VkBufferImageCopy r{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {(u32)im.w, (u32)im.h, (u32)im.d}};
    vkCmdCopyBufferToImage(cb, s.b, im.i, VK_IMAGE_LAYOUT_GENERAL, 1, &r);
    for (int m = 1; m < im.mips; m++) {
        barrierAll(cb);
        auto sz = [&](int v, int l) { return mmax(1, v >> l); };
        VkImageBlit bl{{VK_IMAGE_ASPECT_COLOR_BIT, (u32)m - 1, 0, 1}, {{0, 0, 0}, {sz(im.w, m - 1), sz(im.h, m - 1), sz(im.d, m - 1)}}, {VK_IMAGE_ASPECT_COLOR_BIT, (u32)m, 0, 1}, {{0, 0, 0}, {sz(im.w, m), sz(im.h, m), sz(im.d, m)}}};
        vkCmdBlitImage(cb, im.i, VK_IMAGE_LAYOUT_GENERAL, im.i, VK_IMAGE_LAYOUT_GENERAL, 1, &bl, VK_FILTER_LINEAR);
    }
    barrierAll(cb);
    vk.endWait(cb);
    vk.free(s);
}
void Renderer::makeNoise() {
    // 兩張可以無縫重複的 3D 噪聲（128³，週期 8 個單位）：RGBA＝值、三個方向的斜率。材質的凹凸只要查一次表
    const int N = 128, P = 8;
    std::vector<u16> d((size_t)N * N * N * 4);
    auto wrap = [&](int a) { return ((a % P) + P) % P; };
    auto H = [&](int x, int y, int z, u32 s) { return hash32((u32)wrap(x) * 73856093U ^ (u32)wrap(y) * 19349663U ^ (u32)wrap(z) * 83492791U ^ s * 0x9e3779b9U); };
    for (int which = 0; which < 2; which++) {
        parallelFor((size_t)N, [&](size_t zi) {
            for (int yi = 0; yi < N; yi++) for (int xi = 0; xi < N; xi++) {
                Vec3 p = Vec3((xi + 0.5f), (yi + 0.5f), ((f32)zi + 0.5f)) * ((f32)P / N);
                f32 v = 0; Vec3 g;
                if (which == 0) {
                    int X = (int)floorf(p.x), Y = (int)floorf(p.y), Z = (int)floorf(p.z);
                    f32 f[3] = {p.x - X, p.y - Y, p.z - Z}, u[3], du[3];
                    for (int k = 0; k < 3; k++) { f32 t = f[k]; u[k] = t * t * t * (t * (t * 6 - 15) + 10); du[k] = 30 * t * t * (t * (t - 2) + 1); }
                    for (int c = 0; c < 8; c++) {
                        int i = c & 1, j = (c >> 1) & 1, k = c >> 2;
                        u32 h = H(X + i, Y + j, Z + k, 11);
                        f32 z = hashf(h) * 2 - 1, a = hashf(hash32(h)) * TAU, r = sqrtf(mmax(0.0f, 1 - z * z));
                        Vec3 G(r * cosf(a), r * sinf(a), z), o(f[0] - i, f[1] - j, f[2] - k);
                        f32 wx = i ? u[0] : 1 - u[0], wy = j ? u[1] : 1 - u[1], wz = k ? u[2] : 1 - u[2], dt = dot(G, o);
                        v += wx * wy * wz * dt;
                        g += G * (wx * wy * wz) + Vec3((i ? du[0] : -du[0]) * wy * wz, wx * (j ? du[1] : -du[1]) * wz, wx * wy * (k ? du[2] : -du[2])) * dt;
                    }
                    v *= 1.6f; g = g * 1.6f;
                } else {
                    int X = (int)floorf(p.x), Y = (int)floorf(p.y), Z = (int)floorf(p.z);
                    f32 best = 1e9f; Vec3 bd;
                    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) {
                        u32 h = H(X + i, Y + j, Z + k, 29);
                        Vec3 q(X + i + hashf(h), Y + j + hashf(hash32(h)), Z + k + hashf(hash32(h + 5)));
                        Vec3 e = p - q; f32 l = len2(e);
                        if (l < best) { best = l; bd = e; }
                    }
                    v = sqrtf(best); g = bd / mmax(v, 1e-4f);
                }
                u16* o = &d[((zi * (size_t)N + (size_t)yi) * (size_t)N + (size_t)xi) * 4];
                o[0] = half(v); o[1] = half(g.x); o[2] = half(g.y); o[3] = half(g.z);
            }
        });
        Img& im = which ? noiseW_ : noiseN_;
        im = vk.image(N, N, N, F16, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 6);
        uploadImage(im, d.data(), d.size() * 2);
    }
}
void Renderer::setSky(const SkyMap& s) {
    wait();
    skyInfo_ = s; skyInfo_.px.clear();
    std::vector<u16> d((size_t)s.w * s.h * 4);
    for (size_t i = 0; i < s.px.size(); i++) { d[i * 4] = half(s.px[i].x); d[i * 4 + 1] = half(s.px[i].y); d[i * 4 + 2] = half(s.px[i].z); d[i * 4 + 3] = half(s.px[i].w); }
    if (sky_.w != s.w || sky_.h != s.h) { vkDeviceWaitIdle(vk.dev); vk.free(sky_); sky_ = vk.image(s.w, s.h, 1, F16, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); dsDirty_ = true; }
    uploadImage(sky_, d.data(), d.size() * 2);
}
void Renderer::setMaterials(const std::vector<Material>& m) {
    wait();
    size_t n = m.size() * sizeof(Material);
    if (mats_.size < n) { vkDeviceWaitIdle(vk.dev); vk.free(mats_); mats_ = vk.buffer(n + 4096, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, MEM_UPLOAD); }
    memcpy(mats_.map, m.data(), n);
    matCount_ = (u32)m.size();
}

// ───────────────────────────── 網格與加速結構 ─────────────────────────────
int Renderer::addMesh(const Mesh& m, bool dynamic) {
    GMesh g; g.nv = (u32)m.p.size(); g.nt = (u32)m.tris(); g.dynamic = dynamic;
    if (!g.nt) throw std::runtime_error("空的網格");
    if (dynamic) {
        const VkBufferUsageFlags geo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        g.pos = vk.buffer((VkDeviceSize)g.nv * 12, geo, MEM_GPU); if (!thrift) g.pos2 = vk.buffer((VkDeviceSize)g.nv * 12, geo, MEM_GPU);
        g.attr = vk.buffer((VkDeviceSize)g.nv * 16, geo, MEM_GPU); g.idx = vk.buffer((VkDeviceSize)g.nt * 12, geo, MEM_GPU); g.rest = vk.buffer((VkDeviceSize)g.nv * 12, geo, MEM_GPU);
        for (auto& u : g.up) {
            if (thrift && &u != &g.up[slot_]) continue;
            u = vk.buffer((VkDeviceSize)g.nv * 28, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD);
            memcpy(u.map, m.p.data(), (size_t)g.nv * 12);
            DynMap::A* a = (DynMap::A*)(u.map + (size_t)g.nv * 12);
            for (u32 i = 0; i < g.nv; i++) a[i] = {packSnorm2(octEnc(m.n[i])), m.c[i], packHalf2(m.uv[i]), m.aux[i]};
        }
        Buf s = vk.buffer((VkDeviceSize)g.nt * 12, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD);
        memcpy(s.map, m.idx.data(), (size_t)g.nt * 12);
        VkCommandBuffer cb = vk.begin();
        VkBufferCopy c{0, 0, (VkDeviceSize)g.nt * 12}; vkCmdCopyBuffer(cb, s.b, g.idx.b, 1, &c);
        VkBufferCopy c2{0, 0, (VkDeviceSize)g.nv * 12}; const VkBuffer up = g.up[slot_].b; vkCmdCopyBuffer(cb, up, g.pos.b, 1, &c2); if (g.pos2) vkCmdCopyBuffer(cb, up, g.pos2.b, 1, &c2); vkCmdCopyBuffer(cb, up, g.rest.b, 1, &c2);
        barrierAll(cb); vk.endWait(cb); vk.free(s);
        g.dirty = true; if (vk.soft) g.ix = m.idx;
    } else g.host = std::make_unique<Mesh>(m);
    gm_.push_back(std::move(g));
    return (int)gm_.size() - 1;
}
struct HairPar { u64 s, r, g, op, oa; u32 n, P, K, mat, mat2; f32 clump, waveLen, width, taper; };       // 和 hair.comp 的 Par 同一個排法
int Renderer::addHair(const HairDesc& d) {
    GMesh g; g.dynamic = g.hair = true; g.hd = d; size_t S = d.strands.size(), row = (size_t)(d.segs + 1) * 2; if (!S || d.segs < 1 || d.segs > 39) throw std::runtime_error("髮絲的段數要在 1–39");
    g.nv = (u32)(S * row); g.nt = (u32)(S * d.segs * 2);
    const VkBufferUsageFlags geo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    g.pos = vk.buffer((VkDeviceSize)g.nv * 12, geo, MEM_GPU); if (!thrift) g.pos2 = vk.buffer((VkDeviceSize)g.nv * 12, geo, MEM_GPU); g.attr = vk.buffer((VkDeviceSize)g.nv * 16, geo, MEM_GPU); g.idx = vk.buffer((VkDeviceSize)g.nt * 12, geo, MEM_GPU);
    g.strands = vk.buffer(S * sizeof(HairStrandGpu), geo, MEM_GPU); VkDeviceSize gb = 256 + (VkDeviceSize)d.guides * sizeof(HairRootGpu) + (VkDeviceSize)d.guides * d.pts * 12; g.guide = vk.buffer(gb, geo, MEM_GPU);
    for (auto& u : g.up) { u = vk.buffer(gb, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD); memset(u.map, 0, gb); }
    Buf st = vk.buffer((VkDeviceSize)g.nt * 12 + S * sizeof(HairStrandGpu), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD); std::vector<u32> tri((size_t)g.nt * 3); u32* ix = tri.data();
    parallelFor(S, [&](size_t s) { u32 b = (u32)(s * row); for (u32 k = 0; k < d.segs; k++) { u32 a = b + k * 2; u32* q = ix + (s * d.segs + k) * 6; q[0] = a; q[1] = a + 1; q[2] = a + 3; q[3] = a; q[4] = a + 3; q[5] = a + 2; } }, 256);
    memcpy(st.map, ix, (size_t)g.nt * 12); memcpy(st.map + (size_t)g.nt * 12, d.strands.data(), S * sizeof(HairStrandGpu));
    VkCommandBuffer cb = vk.begin(); VkBufferCopy c{0, 0, (VkDeviceSize)g.nt * 12}, c2{(VkDeviceSize)g.nt * 12, 0, S * sizeof(HairStrandGpu)}; vkCmdCopyBuffer(cb, st.b, g.idx.b, 1, &c); vkCmdCopyBuffer(cb, st.b, g.strands.b, 1, &c2); vkCmdFillBuffer(cb, g.pos.b, 0, VK_WHOLE_SIZE, 0); if (g.pos2) vkCmdFillBuffer(cb, g.pos2.b, 0, VK_WHOLE_SIZE, 0); barrierAll(cb); vk.endWait(cb); vk.free(st);
    if (vk.soft) g.ix = std::move(tri); else g.hd.strands.clear();      // 自己走樹的話，排樹時要知道每條髮絲大概在哪裡
    g.dirty = true; gm_.push_back(std::move(g)); return (int)gm_.size() - 1;
}
HairMap Renderer::mapHair(int id) {
    GMesh& g = gm_[(size_t)id]; if (inflight_[slot_]) { vkCheck(vkWaitForFences(vk.dev, 1, &fence_[slot_], VK_TRUE, 30ull * 1000000000ull), "等顯示卡"); inflight_[slot_] = false; }
    g.dirty = true; HairRootGpu* r = (HairRootGpu*)(g.up[slot_].map + 256); return {(Vec3*)(r + g.hd.guides), r};
}
void Renderer::readPositions(int id, std::vector<Vec3>& out) {
    wait(); GMesh& g = gm_[(size_t)id]; Buf b = vk.buffer((VkDeviceSize)g.nv * 12, VK_BUFFER_USAGE_TRANSFER_DST_BIT, MEM_READBACK); VkCommandBuffer cb = vk.begin(); VkBufferCopy c{0, 0, (VkDeviceSize)g.nv * 12}; vkCmdCopyBuffer(cb, g.pos.b, b.b, 1, &c); barrierAll(cb); vk.endWait(cb);
    out.resize(g.nv); memcpy(out.data(), b.map, (size_t)g.nv * 12); vk.free(b);
}
static VkAccelerationStructureGeometryKHR triGeo(const Buf& pos, const Buf& idx, u32 nv) {
    VkAccelerationStructureGeometryKHR g{};
    g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR; g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR; g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    auto& t = g.geometry.triangles; t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT; t.vertexData.deviceAddress = pos.addr; t.vertexStride = 12; t.maxVertex = nv - 1; t.indexType = VK_INDEX_TYPE_UINT32; t.indexData.deviceAddress = idx.addr;
    return g;
}
void Renderer::buildStatic() {
    const VkBufferUsageFlags geo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    std::vector<size_t> todo;
    for (size_t i = 0; i < gm_.size(); i++) if (!gm_[i].dynamic && !gm_[i].built) todo.push_back(i);
    if (todo.empty()) return;
    f64 t0 = nowSec();
    size_t at = 0; u64 raw = 0, comp = 0;
    while (at < todo.size()) {
        // 一批：上傳區約 96 MB 以內
        size_t e = at; VkDeviceSize up = 0;
        while (e < todo.size() && (e == at || up < (96u << 20))) { GMesh& g = gm_[todo[e]]; up += (VkDeviceSize)g.nv * 28 + (VkDeviceSize)g.nt * 12; e++; }
        up = 0; for (size_t k = at; k < e; k++) { GMesh& g = gm_[todo[k]]; up += (VkDeviceSize)g.nv * 28 + (VkDeviceSize)g.nt * 12; }
        size_t n = e - at;
        Buf st = vk.buffer(up, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD);
        std::vector<VkDeviceSize> off(n); VkDeviceSize o = 0;
        for (size_t k = 0; k < n; k++) { GMesh& g = gm_[todo[at + k]]; off[k] = o; o += (VkDeviceSize)g.nv * 28 + (VkDeviceSize)g.nt * 12; g.pos = vk.buffer((VkDeviceSize)g.nv * 12, geo, MEM_GPU); g.attr = vk.buffer((VkDeviceSize)g.nv * 16, geo, MEM_GPU); g.idx = vk.buffer((VkDeviceSize)g.nt * 12, geo, MEM_GPU); }
        parallelFor(n, [&](size_t k) {
            GMesh& g = gm_[todo[at + k]]; const Mesh& m = *g.host; u8* p = st.map + off[k];
            memcpy(p, m.p.data(), (size_t)g.nv * 12); p += (size_t)g.nv * 12;
            DynMap::A* a = (DynMap::A*)p;
            for (u32 i = 0; i < g.nv; i++) a[i] = {packSnorm2(octEnc(m.n[i])), m.c[i], packHalf2(m.uv[i]), m.aux[i]};
            memcpy(p + (size_t)g.nv * 16, m.idx.data(), (size_t)g.nt * 12);
        });
        auto copy = [&](VkCommandBuffer cb) {
            for (size_t k = 0; k < n; k++) {
                GMesh& g = gm_[todo[at + k]];
                VkBufferCopy c0{off[k], 0, (VkDeviceSize)g.nv * 12}, c1{off[k] + (VkDeviceSize)g.nv * 12, 0, (VkDeviceSize)g.nv * 16}, c2{off[k] + (VkDeviceSize)g.nv * 28, 0, (VkDeviceSize)g.nt * 12};
                vkCmdCopyBuffer(cb, st.b, g.pos.b, 1, &c0); vkCmdCopyBuffer(cb, st.b, g.attr.b, 1, &c1); vkCmdCopyBuffer(cb, st.b, g.idx.b, 1, &c2);
            }
            barrierAll(cb);
        };
        if (vk.soft) { VkCommandBuffer cb = vk.begin(); copy(cb); vk.endWait(cb); vk.free(st); comp += softStatic({todo.begin() + (ptrdiff_t)at, todo.begin() + (ptrdiff_t)e}); at = e; continue; }
        std::vector<VkAccelerationStructureGeometryKHR> gs(n);
        std::vector<VkAccelerationStructureBuildGeometryInfoKHR> bi(n);
        std::vector<VkAccelerationStructureBuildRangeInfoKHR> rg(n);
        std::vector<Buf> tmp(n); std::vector<VkAccelerationStructureKHR> tas(n);
        std::vector<VkDeviceSize> scr(n); VkDeviceSize maxS = 0;
        for (size_t k = 0; k < n; k++) {
            GMesh& g = gm_[todo[at + k]];
            gs[k] = triGeo(g.pos, g.idx, g.nv);
            bi[k] = {}; bi[k].sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR; bi[k].type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            bi[k].flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_COMPACTION_BIT_KHR; bi[k].geometryCount = 1; bi[k].pGeometries = &gs[k];
            VkAccelerationStructureBuildSizesInfoKHR sz{}; sz.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
            vkGetAccelerationStructureBuildSizesKHR(vk.dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi[k], &g.nt, &sz);
            tmp[k] = vk.buffer(sz.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, MEM_GPU_TMP);
            raw += sz.accelerationStructureSize;
            VkAccelerationStructureCreateInfoKHR ci{}; ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR; ci.buffer = tmp[k].b; ci.size = sz.accelerationStructureSize; ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            vkCheck(vkCreateAccelerationStructureKHR(vk.dev, &ci, nullptr, &tas[k]), "加速結構");
            bi[k].dstAccelerationStructure = tas[k];
            scr[k] = (sz.buildScratchSize + vk.scratchAlign - 1) / vk.scratchAlign * vk.scratchAlign; maxS = mmax(maxS, scr[k]);
            rg[k] = {g.nt, 0, 0, 0};
        }
        VkDeviceSize ss = mmax<VkDeviceSize>(maxS, 32u << 20);
        Buf sb = vk.buffer(ss + vk.scratchAlign, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, MEM_GPU_TMP);
        VkDeviceAddress sa = (sb.addr + vk.scratchAlign - 1) / vk.scratchAlign * vk.scratchAlign;
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR, (u32)n, 0};
        VkQueryPool qp; vkCheck(vkCreateQueryPool(vk.dev, &qi, nullptr, &qp), "查詢池");
        VkCommandBuffer cb = vk.begin();
        vkCmdResetQueryPool(cb, qp, 0, (u32)n); copy(cb);
        for (size_t k = 0; k < n;) {                        // 共用一塊暫存區：塞得下的一起建
            std::vector<VkAccelerationStructureBuildGeometryInfoKHR> b2; std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> r2; VkDeviceSize u = 0;
            while (k < n && (b2.empty() || u + scr[k] <= ss)) { bi[k].scratchData.deviceAddress = sa + u; u += scr[k]; b2.push_back(bi[k]); r2.push_back(&rg[k]); k++; }
            vkCmdBuildAccelerationStructuresKHR(cb, (u32)b2.size(), b2.data(), r2.data());
            barrierAll(cb);
        }
        vkCmdWriteAccelerationStructuresPropertiesKHR(cb, (u32)n, tas.data(), VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR, qp, 0);
        vk.endWait(cb);
        std::vector<VkDeviceSize> cs(n);
        vkCheck(vkGetQueryPoolResults(vk.dev, qp, 0, (u32)n, n * 8, cs.data(), 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT), "壓縮大小");
        cb = vk.begin();
        for (size_t k = 0; k < n; k++) {
            GMesh& g = gm_[todo[at + k]];
            g.blas = vk.buffer(cs[k], VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, MEM_GPU); comp += cs[k];
            VkAccelerationStructureCreateInfoKHR ci{}; ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR; ci.buffer = g.blas.b; ci.size = cs[k]; ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            vkCheck(vkCreateAccelerationStructureKHR(vk.dev, &ci, nullptr, &g.as), "加速結構");
            VkCopyAccelerationStructureInfoKHR cp{VK_STRUCTURE_TYPE_COPY_ACCELERATION_STRUCTURE_INFO_KHR, nullptr, tas[k], g.as, VK_COPY_ACCELERATION_STRUCTURE_MODE_COMPACT_KHR};
            vkCmdCopyAccelerationStructureKHR(cb, &cp);
            VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR, nullptr, g.as};
            g.asAddr = vkGetAccelerationStructureDeviceAddressKHR(vk.dev, &ai);
            g.built = true; g.host.reset();
        }
        barrierAll(cb);
        vk.endWait(cb);
        for (size_t k = 0; k < n; k++) { vkDestroyAccelerationStructureKHR(vk.dev, tas[k], nullptr); vk.free(tmp[k]); }
        vkDestroyQueryPool(vk.dev, qp, nullptr);
        vk.free(sb); vk.free(st);
        at = e;
    }
    if (vk.soft) VLOG("包圍盒樹：%zu 個網格、%.2f M 三角形，%.0f MB，%.2f 秒；顯存共用了 %.2f GB", todo.size(), totalTris() / 1e6, comp / 1e6, nowSec() - t0, vk.allocated / 1e9);
    else VLOG("加速結構：%zu 個網格、%.2f M 三角形，%.0f MB（壓縮前 %.0f），%.2f 秒；顯存共用了 %.2f GB", todo.size(), totalTris() / 1e6, comp / 1e6, raw / 1e6, nowSec() - t0, vk.allocated / 1e9);
}
Renderer::DynMap Renderer::mapDynamic(int id) {
    GMesh& g = gm_[(size_t)id];
    if (inflight_[slot_]) { vkCheck(vkWaitForFences(vk.dev, 1, &fence_[slot_], VK_TRUE, 30ull * 1000000000ull), "等顯示卡"); inflight_[slot_] = false; }
    g.dirty = true;
    return {(Vec3*)g.up[slot_].map, (DynMap::A*)(g.up[slot_].map + (size_t)g.nv * 12), g.nv};
}

// ───────────────────────────── 影像與描述子 ─────────────────────────────
void Renderer::resize(int w, int h) { if (w == w_ && h == h_) return; wait(); vkDeviceWaitIdle(vk.dev); w_ = w; h_ = h; createImages(); dsDirty_ = true; }
void Renderer::createImages() {
    for (auto& i : img_) vk.free(i);
    const VkImageUsageFlags u = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkCommandBuffer cb = vk.begin();
    for (int i = 0; i < I_COUNT; i++) {
        int w = w_, h = h_; VkFormat f = F16;
        if (i <= I_ACC_N || i == I_HN) f = F32;
        if (!history && i >= I_HC && i <= I_HM) w = h = 4;      // 上一格的畫面只有即時播放用得到
        if (i >= I_BLOOM0) { int s = i - I_BLOOM0 + 1; w = mmax(2, w_ >> s); h = mmax(2, h_ >> s); }
        img_[i] = vk.image(w, h, 1, f, u);
        toGeneral(cb, img_[i]);
        VkClearColorValue z{}; VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cb, img_[i].i, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &r);
    }
    barrierAll(cb);
    vk.endWait(cb);
}
void Renderer::updateDescriptors() {
    vkDeviceWaitIdle(vk.dev);
    for (int s = 0; s < 2; s++) {
        VkWriteDescriptorSetAccelerationStructureKHR wa{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR, nullptr, 1, &tlas_};
        VkDescriptorBufferInfo ub{frameU_[s].b, 0, sizeof(FrameU)}, ob{out_.b, 0, VK_WHOLE_SIZE};
        VkDescriptorImageInfo nN{sampRepeat_, noiseN_.v, VK_IMAGE_LAYOUT_GENERAL}, nW{sampRepeat_, noiseW_.v, VK_IMAGE_LAYOUT_GENERAL}, sk{sampSky_, sky_.v, VK_IMAGE_LAYOUT_GENERAL}, hd{sampClamp_, img_[I_HDR].v, VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorImageInfo im[24], bl[6];
        for (int i = 0; i < 24; i++) im[i] = {VK_NULL_HANDLE, img_[i].v, VK_IMAGE_LAYOUT_GENERAL};
        for (int i = 0; i < 6; i++) bl[i] = {sampClamp_, img_[I_BLOOM0 + i].v, VK_IMAGE_LAYOUT_GENERAL};
        auto W = [&](u32 b, VkDescriptorType t, u32 n, const VkDescriptorImageInfo* i, const VkDescriptorBufferInfo* bu, const void* nx = nullptr) { return VkWriteDescriptorSet{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nx, ds_[s], b, 0, n, t, i, bu, nullptr}; };
        VkWriteDescriptorSet w[9] = {W(0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, nullptr, nullptr, &wa), W(1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, nullptr, &ub), W(2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &nN, nullptr), W(3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &nW, nullptr),
                                     W(4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &sk, nullptr), W(5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 24, im, nullptr), W(6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &hd, nullptr), W(7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6, bl, nullptr), W(8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, nullptr, &ob)};
        vkUpdateDescriptorSets(vk.dev, 9 - vk.soft, w + vk.soft, 0, nullptr);
    }
    dsDirty_ = false;
}

// ───────────────────────────── 一格 ─────────────────────────────
VkCommandBuffer Renderer::cmd() {
    if (!recording_) {
        if (inflight_[slot_]) { vkCheck(vkWaitForFences(vk.dev, 1, &fence_[slot_], VK_TRUE, 60ull * 1000000000ull), "等顯示卡"); inflight_[slot_] = false; }
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        vkResetCommandBuffer(cb_[slot_], 0);
        vkCheck(vkBeginCommandBuffer(cb_[slot_], &bi), "開始錄指令");
        vkCmdResetQueryPool(cb_[slot_], qp_, (u32)slot_ * QN, QN);
        recording_ = true;
    }
    return cb_[slot_];
}
void Renderer::setCamera(const Camera& c, const Camera* p) { prevCam_ = p ? *p : c; cam_ = c; }
void Renderer::setAir(const FogDesc& f, f32 t) { fog_ = f; time_ = t; }

void Renderer::frameScene(const std::vector<RInst>& insts, bool changed, bool still) {
    f64 t0 = nowSec();
    u32 n = (u32)insts.size();
    if (!n) throw std::runtime_error("場景裡沒有東西");
    if (n > instCap_) {
        wait(); vkDeviceWaitIdle(vk.dev);
        instCap_ = n + n / 4 + 64;
        for (int i = 0; i < 2; i++) {
            vk.free(insts_[i]); vk.free(tinst_[i]);
            insts_[i] = vk.buffer((VkDeviceSize)instCap_ * sizeof(GInst), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD);
            tinst_[i] = vk.buffer((VkDeviceSize)instCap_ * sizeof(VkAccelerationStructureInstanceKHR), VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, MEM_UPLOAD);
        }
        vk.free(instGpu_);
        instGpu_ = vk.buffer((VkDeviceSize)instCap_ * sizeof(GInst), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, MEM_GPU);
        changed = true;
    }
    VkCommandBuffer cb = cmd();
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp_, (u32)slot_ * QN + 0);
    // 動態網格：上傳，然後重建（不用「更新」：可以從任何時間跳過來，樹的品質不會越來越差）
    std::vector<VkAccelerationStructureGeometryKHR> gs; std::vector<VkAccelerationStructureBuildGeometryInfoKHR> bi; std::vector<VkAccelerationStructureBuildRangeInfoKHR> rg;
    size_t nd = 0; for (auto& g : gm_) nd += g.dynamic && g.dirty;
    gs.reserve(nd); bi.reserve(nd); rg.reserve(nd); int born = 0; bool anyHair = false; std::vector<VkDeviceSize> need; VkDeviceSize most = 0;
    for (auto& g : gm_) if (g.dynamic && g.dirty) {
        if (g.pos2) std::swap(g.pos, g.pos2);               // pos2 變成「上一格的位置」
        if (g.hair) {
            const HairDesc& d = g.hd; u64 r = g.guide.addr + 256; HairPar q{g.strands.addr, r, r + (u64)d.guides * sizeof(HairRootGpu), g.pos.addr, g.attr.addr, g.nv / ((d.segs + 1) * 2), d.pts, d.segs, d.mat, d.mat2, d.clump, d.waveLen, d.width, d.taper};
            memcpy(g.up[slot_].map, &q, sizeof q); VkBufferCopy c{0, 0, g.up[slot_].size}; vkCmdCopyBuffer(cb, g.up[slot_].b, g.guide.b, 1, &c); anyHair = true; continue;
        }
        VkBufferCopy c0{0, 0, (VkDeviceSize)g.nv * 12}, c1{(VkDeviceSize)g.nv * 12, 0, (VkDeviceSize)g.nv * 16};
        vkCmdCopyBuffer(cb, g.up[slot_].b, g.pos.b, 1, &c0); vkCmdCopyBuffer(cb, g.up[slot_].b, g.attr.b, 1, &c1);
    }
    if (anyHair) {                                          // 髮絲在顯示卡上展開
        barrierAll(cb); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, hair_);
        for (auto& g : gm_) if (g.hair && g.dirty) { u64 a[4] = {g.guide.addr, 0, 0, 0}; vkCmdPushConstants(cb, pl_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 32, a); vkCmdDispatch(cb, (g.nv / ((g.hd.segs + 1) * 2) + 63) / 64, 1, 1); }
    }
    const bool grown = vk.soft && (softRefit(cb) || !softTop_);      // 第一次一定要排一次，就算什麼東西都沒有
    for (auto& g : gm_) if (g.dynamic && g.dirty && !vk.soft) {
        gs.push_back(triGeo(g.pos, g.idx, g.nv));
        VkAccelerationStructureBuildGeometryInfoKHR b{}; b.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR; b.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        b.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR; b.geometryCount = 1; b.pGeometries = &gs.back();
        bool fresh = !g.as || g.refits >= maxRefit;
        if (!g.as) {
            VkAccelerationStructureBuildSizesInfoKHR sz{}; sz.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
            vkGetAccelerationStructureBuildSizesKHR(vk.dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &b, &g.nt, &sz);
            g.blas = vk.buffer(sz.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, MEM_GPU);
            g.need = (mmax(sz.buildScratchSize, sz.updateScratchSize) + vk.scratchAlign - 1) / vk.scratchAlign * vk.scratchAlign; if (!thrift) g.scratch = vk.buffer(g.need + vk.scratchAlign, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, MEM_GPU);
            VkAccelerationStructureCreateInfoKHR ci{}; ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR; ci.buffer = g.blas.b; ci.size = sz.accelerationStructureSize; ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            vkCheck(vkCreateAccelerationStructureKHR(vk.dev, &ci, nullptr, &g.as), "加速結構");
            VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR, nullptr, g.as};
            g.asAddr = vkGetAccelerationStructureDeviceAddressKHR(vk.dev, &ai);
        }
        // 相鄰的時間只更新包圍盒（快很多）；重建的時機錯開，免得同一格全部一起重建而頓一下
        if (fresh) g.refits = maxRefit > 1 && g.refits < (1 << 19) ? (born++ * 3) % maxRefit : 0; else { g.refits++; b.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR; b.srcAccelerationStructure = g.as; }
        b.dstAccelerationStructure = g.as; b.scratchData.deviceAddress = (g.scratch.addr + vk.scratchAlign - 1) / vk.scratchAlign * vk.scratchAlign;
        bi.push_back(b); rg.push_back({g.nt, 0, 0, 0}); need.push_back(g.need); most = mmax(most, g.need);
        g.built = true; g.dirty = false;
    }
    if (!bi.empty()) {
        barrierAll(cb);
        std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> rp; for (auto& r : rg) rp.push_back(&r);
        if (!thrift) vkCmdBuildAccelerationStructuresKHR(cb, (u32)bi.size(), bi.data(), rp.data());
        else {                                              // 暫存共用一塊：塞得下的一起建，塞不下的等前面建完
            if (scratch_.size < most + vk.scratchAlign) { vk.free(scratch_); scratch_ = vk.buffer(most + vk.scratchAlign, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, MEM_GPU); } const VkDeviceAddress sa = (scratch_.addr + vk.scratchAlign - 1) / vk.scratchAlign * vk.scratchAlign;
            for (size_t k = 0, e; k < bi.size(); k = e) { VkDeviceSize u = 0; for (e = k; e < bi.size() && u + need[e] <= most; e++) bi[e].scratchData.deviceAddress = sa + u, u += need[e]; if (k) barrierAll(cb); vkCmdBuildAccelerationStructuresKHR(cb, (u32)(e - k), &bi[k], &rp[k]); }
        }
        barrierAll(cb);
    }
    if (changed || !bi.empty() || grown) {
        GInst* gi = (GInst*)insts_[slot_].map; auto* ti = (VkAccelerationStructureInstanceKHR*)tinst_[slot_].map;
        parallelFor(n, [&](size_t i) {
            const RInst& r = insts[i]; const GMesh& g = gm_[(size_t)r.mesh];
            GInst q; q.pos = g.pos.addr; q.prev = g.pos2 && !still ? g.pos2.addr : g.pos.addr; q.attr = g.attr.addr; q.idx = g.idx.addr; q.rest = g.rest.size ? g.rest.addr : g.pos.addr; q.pad8 = 0; q.matBase = r.matBase; q.seed = r.seed; q.flags = g.dynamic && g.rest.size; q.pad = 0; q.tint = Vec4(r.tint, 1);
            memcpy(&q.p0, r.prev.m, 48);
            gi[i] = q;
            VkAccelerationStructureInstanceKHR t{}; memcpy(t.transform.matrix, r.xf.m, 48); t.instanceCustomIndex = (u32)i & 0xffffff; t.mask = r.mask; t.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR; t.accelerationStructureReference = g.asAddr;
            ti[i] = t;
        }, 512);
        VkBufferCopy c{0, 0, (VkDeviceSize)n * sizeof(GInst)}; vkCmdCopyBuffer(cb, insts_[slot_].b, instGpu_.b, 1, &c);
        barrierAll(cb);
        if (vk.soft) softPlace(cb, insts); else buildTlas(cb, n);
        barrierAll(cb);
    }
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp_, (u32)slot_ * QN + 1);
    stats.insts = n;
    stats.msUpload = (nowSec() - t0) * 1e3;
}
// ── 自己走樹（vk.soft）──
u64 Renderer::softStatic(const std::vector<size_t>& ids) {
    std::vector<SoftTree> t(ids.size()); parallelFor(ids.size(), [&](size_t k) { const Mesh& m = *gm_[ids[k]].host; softTree(m.p, m.idx, t[k]); });
    u64 all = 0; for (size_t k = 0; k < ids.size(); k++) { GMesh& g = gm_[ids[k]]; softShape(g, t[k], g.host->p, g.host->idx); all += g.node.size + g.tri.size; g.built = true; g.host.reset(); }
    return all;
}
// 一個網格的樹搬上顯示卡。p、ix：這一刻的頂點和三角形
void Renderer::softShape(GMesh& g, SoftTree& t, const std::vector<Vec3>& p, const std::vector<u32>& ix) {
    const VkBufferUsageFlags u = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT; const VkDeviceSize a = t.node.size() * sizeof(SoftNode), b = t.order.size() * sizeof(SoftTri);
    vk.free(g.node); vk.free(g.tri); g.node = vk.buffer(a, u, MEM_GPU); g.tri = vk.buffer(b, u, MEM_GPU); g.level = std::move(t.level); g.box = t.box; softDeep_ = mmax(softDeep_, t.stack);
    Buf s = vk.buffer(a + b, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD); memcpy(s.map, t.node.data(), a); SoftTri* q = (SoftTri*)(s.map + a);
    parallelFor(t.order.size(), [&](size_t i) { const u32 r = t.order[i]; q[i] = {p[ix[r * 3]], p[ix[r * 3 + 1]], p[ix[r * 3 + 2]], r}; }, 4096);
    VkCommandBuffer cb = vk.begin(); VkBufferCopy c0{0, 0, a}, c1{a, 0, b}; vkCmdCopyBuffer(cb, s.b, g.node.b, 1, &c0); if (b) vkCmdCopyBuffer(cb, s.b, g.tri.b, 1, &c1); barrierAll(cb); vk.endWait(cb); vk.free(s);
}
bool Renderer::softRefit(VkCommandBuffer cb) {
    std::vector<GMesh*> v; for (auto& g : gm_) if (g.dynamic && g.dirty) v.push_back(&g);
    if (v.empty()) return false;
    // 第一次、或時間跳走了：照這一刻的形狀重排樹。其餘只更新包圍盒
    std::vector<SoftTree> t(v.size()); std::vector<std::vector<Vec3>> p(v.size()); bool idle = false;
    parallelFor(v.size(), [&](size_t k) {
        GMesh& g = *v[k]; const bool shape = !g.node || g.refits >= (1 << 19); std::vector<Vec3>& P = p[k];
        if (g.hair) {                                       // 髮絲是顯示卡展開的，這裡只知道引導髮：排樹用大概的位置就好，範圍多留一點
            const HairDesc& d = g.hd; const Vec3* q = (const Vec3*)((const HairRootGpu*)(g.up[slot_].map + 256) + d.guides); std::vector<Vec3> gp(q, q + (size_t)d.guides * d.pts); g.box = Box3(); for (Vec3 x : gp) g.box.add(x); g.box = g.box.grow(0.25f);
            if (!shape) return;
            const size_t row = (size_t)(d.segs + 1) * 2; P.resize(g.nv);
            for (size_t s = 0; s < d.strands.size(); s++) for (u32 j = 0; j <= d.segs; j++) {
                const HairStrandGpu& h = d.strands[s]; const f32 x = mmin((f32)j / d.segs * h.len, 1.0f) * (d.pts - 1); const u32 i = mmin((u32)x, d.pts - 2); Vec3 c; for (int n = 0; n < 3; n++) if (h.w[n] > 0) c += lerp(gp[h.g[n] * d.pts + i], gp[h.g[n] * d.pts + i + 1], x - i) * h.w[n];
                P[s * row + j * 2] = P[s * row + j * 2 + 1] = c;
            }
        } else { const Vec3* q = (const Vec3*)g.up[slot_].map; P.assign(q, q + g.nv); g.box = Box3(); for (Vec3 x : P) g.box.add(x); }
        if (shape) { const Box3 b = g.box; softTree(P, g.ix, t[k]); g.box = b; }
    });
    for (size_t k = 0; k < v.size(); k++) if (!t[k].node.empty()) { if (v[k]->node && !idle) { vkDeviceWaitIdle(vk.dev); idle = true; } const Box3 b = v[k]->box; softShape(*v[k], t[k], p[k], v[k]->ix); v[k]->box = b; v[k]->refits = 0; }
    barrierAll(cb); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, refit_); size_t deep = 0;
    auto go = [&](GMesh& g, u32 mode, u32 first, u32 count) {
        for (u32 a = 0, n; a < count; a += n) {             // 一次最多派 65535 組：規格只保證這麼多
            n = mmin(count - a, 65535u * 64); struct { u64 p; u32 mode, first, count, pad[3]; } q{g.par[slot_].addr, mode, first + a, n, {0, 0, 0}}; vkCmdPushConstants(cb, pl_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 32, &q); vkCmdDispatch(cb, (n + 63) / 64, 1, 1);
        }
    };
    for (GMesh* g : v) {
        if (!g->par[slot_]) g->par[slot_] = vk.buffer(32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, MEM_UPLOAD);
        const u64 a[4] = {g->node.addr, g->tri.addr, g->pos.addr, g->idx.addr}; memcpy(g->par[slot_].map, a, 32); go(*g, 0, 0, g->nt); deep = mmax(deep, g->level.size() - 1); g->built = true; g->dirty = false; g->refits++;
    }
    for (size_t l = deep; l--;) { barrierAll(cb); for (GMesh* g : v) if (l + 1 < g->level.size()) go(*g, 1, g->level[l], g->level[l + 1] - g->level[l]); }      // 最深的一層先做
    return true;
}
void Renderer::softPlace(VkCommandBuffer cb, const std::vector<RInst>& insts) {
    const size_t n = insts.size(); std::vector<Box3> b(n); SoftTree t;
    parallelFor(n, [&](size_t i) { const Box3& q = gm_[(size_t)insts[i].mesh].box; if (!q.valid()) { b[i].add(insts[i].xf.col(3)); return; } for (int k = 0; k < 8; k++) b[i].add(insts[i].xf.pt(Vec3(k & 1 ? q.hi.x : q.lo.x, k & 2 ? q.hi.y : q.lo.y, k & 4 ? q.hi.z : q.lo.z))); }, 512);
    softTree(b, t); const VkDeviceSize sa = mmax(instCap_, 1u) * sizeof(SoftNode), sb = mmax(instCap_, 1u) * sizeof(SoftInst);      // 每個節點至少兩個孩子，所以節點不會比東西多
    if (softTop_.size < sa) {
        vkDeviceWaitIdle(vk.dev); vk.free(softTop_); vk.free(softWho_); const VkBufferUsageFlags u = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT; softTop_ = vk.buffer(sa, u, MEM_GPU); softWho_ = vk.buffer(sb, u, MEM_GPU);
        for (int i = 0; i < 2; i++) { vk.free(softNode_[i]); vk.free(softInst_[i]); softNode_[i] = vk.buffer(sa, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD); softInst_[i] = vk.buffer(sb, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_UPLOAD); }
    }
    memcpy(softNode_[slot_].map, t.node.data(), t.node.size() * sizeof(SoftNode)); SoftInst* o = (SoftInst*)softInst_[slot_].map;
    parallelFor(n, [&](size_t i) { const RInst& r = insts[t.order[i]]; const GMesh& g = gm_[(size_t)r.mesh]; SoftInst q{}; const Mat34 w = inverse(r.xf); memcpy(q.w, w.m, 48); memcpy(q.o, r.xf.m, 48); q.node = g.node.addr; q.tri = g.tri.addr; q.id = t.order[i]; q.mask = r.mask; o[i] = q; }, 512);
    VkBufferCopy c0{0, 0, t.node.size() * sizeof(SoftNode)}, c1{0, 0, n * sizeof(SoftInst)}; vkCmdCopyBuffer(cb, softNode_[slot_].b, softTop_.b, 1, &c0); if (n) vkCmdCopyBuffer(cb, softInst_[slot_].b, softWho_.b, 1, &c1);
    if (softDeep_ + t.stack + 1 > SOFT_STACK) { LOG("這個場景的包圍盒樹太深（要記 %d 個，著色器只能記 %d 個），可能會漏掉東西", softDeep_ + t.stack + 1, SOFT_STACK); softDeep_ = -1 << 20; }
}
void Renderer::buildTlas(VkCommandBuffer cb, u32 n) {
    VkAccelerationStructureGeometryKHR g{}; g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR; g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR; g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    g.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR; g.geometry.instances.data.deviceAddress = tinst_[slot_].addr;
    VkAccelerationStructureBuildGeometryInfoKHR b{}; b.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR; b.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR; b.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR; b.geometryCount = 1; b.pGeometries = &g;
    if (n > tlasCap_ || !tlas_) {
        vkDeviceWaitIdle(vk.dev);
        tlasCap_ = instCap_;
        if (tlas_) vkDestroyAccelerationStructureKHR(vk.dev, tlas_, nullptr);
        vk.free(tlasBuf_); vk.free(tlasScratch_);
        VkAccelerationStructureBuildSizesInfoKHR sz{}; sz.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
        vkGetAccelerationStructureBuildSizesKHR(vk.dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &b, &tlasCap_, &sz);
        tlasBuf_ = vk.buffer(sz.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, MEM_GPU);
        tlasScratch_ = vk.buffer(sz.buildScratchSize + vk.scratchAlign, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, MEM_GPU);
        VkAccelerationStructureCreateInfoKHR ci{}; ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR; ci.buffer = tlasBuf_.b; ci.size = sz.accelerationStructureSize; ci.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        vkCheck(vkCreateAccelerationStructureKHR(vk.dev, &ci, nullptr, &tlas_), "加速結構");
        dsDirty_ = true;
    }
    b.dstAccelerationStructure = tlas_; b.scratchData.deviceAddress = (tlasScratch_.addr + vk.scratchAlign - 1) / vk.scratchAlign * vk.scratchAlign;
    VkAccelerationStructureBuildRangeInfoKHR r{n, 0, 0, 0}; const VkAccelerationStructureBuildRangeInfoKHR* rp = &r;
    vkCmdBuildAccelerationStructuresKHR(cb, 1, &b, &rp);
}
void Renderer::writeFrame(int s0, int count, const RenderOpt& o, u32 seed, bool glow) {
    FrameU u{};
    auto cam = [&](const Camera& c, Vec4* v) {
        f32 ty = tanf(c.fovy * DEG * 0.5f), tx = ty * w_ / h_;
        v[0] = Vec4(c.pos, c.lens); v[1] = Vec4(c.right() * tx, 0); v[2] = Vec4(c.up() * ty, 0); v[3] = Vec4(c.fwd(), c.focus);
    };
    cam(cam_, &u.camPos); cam(prevCam_, &u.prvPos);
    u.sunDir = Vec4(skyInfo_.sunDir, 0.01f); u.sunDir.w = sunSize_ > 0 ? sunSize_ * DEG : 0.01f;
    u.sunE = Vec4(skyInfo_.sunE, 0);
    u.fogA = {fog_.density, fog_.base, fog_.height, fog_.g}; u.fogB = Vec4(fog_.color, fog_.maxDist); u.fogC = {fog_.ambient, fog_.noise, fog_.noiseScale, time_};
    u.post0 = {grade_.exposure * cam_.exposure, grade_.bloom, grade_.vignette, grade_.grain}; u.post1 = {grade_.contrast, grade_.saturation, grade_.warmth, grade_.tint};
    u.lift = Vec4(grade_.lift, 0); u.gain = Vec4(grade_.gain, 0);
    u.misc = {2 * tanf(cam_.fovy * DEG * 0.5f) / h_, o.clampIndirect, time_, o.denoise};
    u.size[0] = (u32)w_; u.size[1] = (u32)h_; u.size[2] = (u32)s0; u.size[3] = seed;
    u.opt[0] = (u32)o.bounces; u.opt[1] = (u32)count; u.opt[2] = (o.fogSky ? 1u : 0u) | (o.fast ? 2u : 0u); u.opt[3] = (u32)o.debug;
    u.insts = instGpu_.addr; u.mats = mats_.addr; u.sTop = softTop_.addr; u.sWho = softWho_.addr; u.skyAvg = Vec4(skyInfo_.avg, 0);
    if (!lamps_.empty()) memcpy(lampB_[slot_].map, lamps_.data(), lamps_.size() * sizeof(Lamp)); if (glow && !glows_.empty()) memcpy(lampB_[slot_].map + lamps_.size() * sizeof(Lamp), glows_.data(), glows_.size() * sizeof(Lamp)); u.lamps = lampB_[slot_].addr; u.glow0 = (u32)lamps_.size(); u.nLamps = u.glow0 + (glow ? (u32)glows_.size() : 0); u.sky2 = {skyInfo_.stars, skyInfo_.disc ? 1.0f : 0.0f, 0, 0};
    memcpy(frameU_[slot_].map, &u, sizeof u);
}
void Renderer::trace(int s0, int count, bool clear, const RenderOpt& o, u32 seed) {
    if (dsDirty_ || !out_) {
        if (!out_) out_ = vk.buffer(16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_GPU);
        updateDescriptors();
    }
    // 離線算圖時一格會送很多次：每次大約 0.1 秒以內，讓同一張顯示卡上別的服務插得進來
    writeFrame(s0, count, o, seed);
    if (vk.sliceMs > 0 && !o.fast) { traceSliced(s0, count, clear); return; }
    VkCommandBuffer cb = cmd();
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pt_);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl_, 0, 1, &ds_[slot_], 0, nullptr);
    Push p; p.a[0] = 0; p.a[1] = 0; p.a[2] = w_; p.a[3] = h_; p.u[0] = (u32)s0; p.u[1] = (u32)count; p.u[2] = clear; p.u[3] = 0;
    vkCmdPushConstants(cb, pl_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 32, &p);
    vkCmdDispatch(cb, (u32)(w_ + 7) / 8, (u32)(h_ + 7) / 8, 1);
    barrierAll(cb);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp_, (u32)slot_ * QN + 2);
    if (!o.fast) {                                          // 立刻送出並等：畫質優先的路徑
        vk.submit(cb, fence_[slot_] = (vkResetFences(vk.dev, 1, &fence_[slot_]), fence_[slot_]));
        recording_ = false; inflight_[slot_] = true;
        vkCheck(vkWaitForFences(vk.dev, 1, &fence_[slot_], VK_TRUE, 120ull * 1000000000ull) == VK_SUCCESS ? VK_SUCCESS : VK_ERROR_DEVICE_LOST, "路徑追蹤");
        inflight_[slot_] = false;
        u64 ts[3] = {0, 0, 0};
        if (vkGetQueryPoolResults(vk.dev, qp_, (u32)slot_ * QN + 2, 1, 8, &ts[2], 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && vkGetQueryPoolResults(vk.dev, qp_, (u32)slot_ * QN + 1, 1, 8, &ts[1], 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) stats.msTrace = (f64)(ts[2] - ts[1]) * vk.tsPeriod * 1e-6;
    }
}
// 和桌面、別的程式共用顯示卡（Mac）：工作切成一小段一小段送，每段大約 vk.sliceMs 毫秒，最多兩段在排隊，顯示卡不會空等。
// 一段花多久看顯示卡自己記的：排隊等別人的時間不能算，不然別人在用的時候會以為自己太慢、越切越小、越搶不到
// （讓兩段頭尾疊著跑反而慢三成：它們會搶同一批運算單元）
struct Lane {
    Vk& vk; struct Go { VkCommandBuffer cb; VkFence f; std::function<void(f64)> done; }; std::vector<Go> q; f64 last = nowSec();
    explicit Lane(Vk& v) : vk(v) {}
    ~Lane() { for (auto& g : q) { vkWaitForFences(vk.dev, 1, &g.f, VK_TRUE, 120ull * 1000000000ull); vkDestroyFence(vk.dev, g.f, nullptr); } }      // 正常時已經空了；中途出錯才會走到這裡
    void push(VkCommandBuffer cb, std::function<void(f64)> done) {
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0}; Go g{cb, VK_NULL_HANDLE, std::move(done)}; vkCheck(vkCreateFence(vk.dev, &fi, nullptr, &g.f), "柵欄");
        vk.submit(cb, g.f); q.push_back(std::move(g)); if (q.size() > 1) pop();
    }
    void pop() {
        Go g = std::move(q.front()); q.erase(q.begin()); const VkResult r = vkWaitForFences(vk.dev, 1, &g.f, VK_TRUE, 120ull * 1000000000ull); f64 ms = vk.gpuMs(g.f); const f64 n = nowSec(); if (ms <= 0) ms = (n - last) * 1e3;
        last = n; vkDestroyFence(vk.dev, g.f, nullptr); vkFreeCommandBuffers(vk.dev, vk.pool, 1, &g.cb); vkCheck(r == VK_TIMEOUT ? VK_ERROR_DEVICE_LOST : r, "追光"); g.done(ms);
    }
    void drain() { while (!q.empty()) pop(); }
};
void Renderer::traceSliced(int s0, int count, bool clear) {
    const f64 t0 = nowSec(); const int nb = (h_ + 7) / 8; const VkDescriptorSet set = ds_[slot_];
    if ((int)bandMs_.size() != nb || bandW_ != w_) { bandMs_.assign((size_t)nb, (f32)(w_ * 8 / 2000.0)); bandW_ = w_; }      // 每 8 排、每個取樣幾毫秒；一開始猜每秒兩百萬條
    if (recording_) { vkResetFences(vk.dev, 1, &fence_[slot_]); vk.submit(cb_[slot_], fence_[slot_]); recording_ = false; inflight_[slot_] = true; }
    if (inflight_[slot_]) { vkCheck(vkWaitForFences(vk.dev, 1, &fence_[slot_], VK_TRUE, 120ull * 1000000000ull), "加速結構"); inflight_[slot_] = false; }
    f64 all = 0; for (f32 v : bandMs_) all += v; const int per = mclamp((int)(vk.sliceMs / mmax(all, 1e-3)), 1, count);      // 一段算幾個取樣：重的畫面一次只算一個、涵蓋很多排（每一組執行緒都很快收尾，不會整段在等最慢的那一組）
    Lane lane(vk);
    for (int k = 0, n; k < count; k += n) {
        n = mmin(per, count - k);
        for (int b = 0; b < nb;) {
            int e = b; f64 ms = 0; while (e < nb && (e == b || ms + bandMs_[(size_t)e] * n <= vk.sliceMs)) ms += bandMs_[(size_t)e++] * n;
            VkCommandBuffer cb = vk.begin(); barrierAll(cb); Push p; p.a[0] = 0; p.a[1] = b * 8; p.a[2] = w_; p.a[3] = mmin(e * 8, h_); p.u[0] = (u32)(s0 + k); p.u[1] = (u32)n; p.u[2] = clear && !k; p.u[3] = 0;
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pt_); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl_, 0, 1, &set, 0, nullptr); vkCmdPushConstants(cb, pl_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 32, &p); vkCmdDispatch(cb, (u32)(w_ + 7) / 8, (u32)(e - b), 1);
            lane.push(cb, [this, b, e, n](f64 took) { for (int i = b; i < e; i++) bandMs_[(size_t)i] = (f32)(took / n / (e - b)); }); b = e;
        }
    }
    lane.drain(); stats.msTrace = (nowSec() - t0) * 1e3;
}
const Vec4* Renderer::bakeSum(const BakePoint* pts, size_t N, int samples, const RenderOpt& o, size_t first, int kin) {
    static_assert(sizeof(BakePoint) == 32);
    if (!bake_) bake_ = vk.soft ? pipeline(SPV_bake_soft, sizeof SPV_bake_soft) : pipeline(SPV_bake, sizeof SPV_bake);
    if (!w_) resize(16, 16);
    if (dsDirty_ || !out_) { if (!out_) out_ = vk.buffer(16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_GPU); updateDescriptors(); }
    writeFrame(0, samples, o, 1, true);
    // 每一點的光線分給 SUB 條執行緒，各寫各的小計，再加起來（bake.comp）。結果和怎麼分批無關
    const int PER = 4, SUB = (samples + PER - 1) / PER; const size_t ROOM = SUB > 1 ? 1 << 18 : 0, most = SUB > 1 ? ROOM / (size_t)SUB : N;      // ROOM：小計一次最多放幾格（一格 80 個位元組）；一點只有一條執行緒的話，直接寫在答案那裡
    auto grow = [&](Buf& b, u64 n, VkBufferUsageFlags u, MemKind k) { if (b.size < n) { vk.free(b); b = vk.buffer(n + n / 8, u, k); } };      // 留著下次用：人物身上的光要問幾百次
    grow(bakeIn_, N * 32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, MEM_UPLOAD); grow(bakeAcc_, (N + ROOM) * 80, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_GPU); grow(bakeRd_, N * 80, VK_BUFFER_USAGE_TRANSFER_DST_BIT, MEM_READBACK);
    parallelFor((N + 65535) / 65536, [&](size_t k) { const size_t a = k * 65536; memcpy(bakeIn_.map + a * 32, pts + a, mmin<size_t>(65536, N - a) * 32); });
    const u32 set = (u32)slot_; { VkCommandBuffer cb = cmd(); vk.submit(cb, fence_[slot_] = (vkResetFences(vk.dev, 1, &fence_[slot_]), fence_[slot_])); recording_ = false; inflight_[slot_] = true; wait(); }      // 先把加速結構建好
    {
        const f64 slice = vk.sliceMs > 0 ? vk.sliceMs : 100; Lane lane(vk);                  // 一次送多少照量到的時間調整。桌面和別的服務用同一張顯示卡，送太久整個畫面會卡住
        for (size_t a = 0, k; a < N; a += k) {
            k = mmin(mclamp<size_t>((size_t)(bakeRate_ * slice / samples), 256, mmax<size_t>(256, most)), N - a);
            struct { u64 p, d; u32 first, count, at, how; } q{bakeIn_.addr - (u64)first * 32, bakeAcc_.addr, (u32)(first + a), (u32)k, (u32)(SUB > 1 ? N : a), (u32)samples | (u32)PER << 16 | (u32)kin << 28};      // 著色器用全部裡面的編號，所以位址往前退
            VkCommandBuffer cb = vk.begin(); barrierAll(cb); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, bake_); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl_, 0, 1, &ds_[set], 0, nullptr); vkCmdPushConstants(cb, pl_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 32, &q); vkCmdDispatch(cb, (u32)((k * (size_t)SUB + 63) / 64), 1, 1);
            if (SUB > 1) { q.first = (u32)a; q.how = (u32)SUB; barrierAll(cb); vkCmdPushConstants(cb, pl_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 32, &q); vkCmdDispatch(cb, (u32)((k + 63) / 64), 1, 1); }
            const f64 did = (f64)k * samples; lane.push(cb, [this, did](f64 ms) { bakeRate_ = did / mmax(ms, 0.5); stats.msBake += ms; });
        }
        lane.drain();
    }
    { VkCommandBuffer cb = vk.begin(); barrierAll(cb); VkBufferCopy c{0, 0, N * 80}; vkCmdCopyBuffer(cb, bakeAcc_.b, bakeRd_.b, 1, &c); vk.endWait(cb); } return (const Vec4*)bakeRd_.map;
}
void Renderer::bake(const std::vector<BakePoint>& pts, int samples, std::vector<BakeLight>& out, const RenderOpt& o, size_t first) {
    const size_t N = pts.size(); out.assign(N, BakeLight()); if (!N) return; const Vec4* v = bakeSum(pts.data(), N, samples, o, first);
    parallelFor(N, [&](size_t i) { const Vec4* q = v + i * 5; BakeLight& b = out[i]; const f32 n = q[1].w, k = n > 0 ? 1 / n : 0; b.inside = q[0].w / mmax(1.0f, q[0].w + n); b.near = q[2].w > 0 ? n / q[2].w : 100; b.open = q[3].w * k; const f32 k1 = pts[i].mode & 255 ? 3 * k : k; b.c[0] = Vec3(q[0].x, q[0].y, q[0].z) * k; for (int j = 1; j < 4; j++) b.c[j] = Vec3(q[j].x, q[j].y, q[j].z) * k1; b.glow = Vec3(q[4].x, q[4].y, q[4].z) * k; b.sky = q[4].w * k; }, 4096);
}
void Renderer::finish(int samples, const RenderOpt& o, int ow, int oh, bool resetHistory) {
    VkDeviceSize need = (VkDeviceSize)ow * oh * 4;
    if (out_.size < need || outW_ != ow || outH_ != oh) {
        // 讀回緩衝要換大小：先把正在錄的送完
        if (out_.size < need) {
            if (recording_) { VkCommandBuffer cb = cb_[slot_]; vkResetFences(vk.dev, 1, &fence_[slot_]); vk.submit(cb, fence_[slot_]); recording_ = false; inflight_[slot_] = true; }
            wait(); vkDeviceWaitIdle(vk.dev);
            vk.free(out_); for (auto& r : read_) vk.free(r);
            out_ = vk.buffer(need, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MEM_GPU);
            for (auto& r : read_) r = vk.buffer(need + 64, VK_BUFFER_USAGE_TRANSFER_DST_BIT, MEM_READBACK);
            updateDescriptors();
        }
        outW_ = ow; outH_ = oh;
    }
    if (!o.fast) writeFrame(0, samples, o, 1 + (u32)(time_ * 1000));
    VkCommandBuffer cb = cmd();
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl_, 0, 1, &ds_[slot_], 0, nullptr);
    u32 gx = (u32)(w_ + 7) / 8, gy = (u32)(h_ + 7) / 8;
    auto run = [&](VkPipeline pl, Push p, u32 x, u32 y) { vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl); vkCmdPushConstants(cb, pl_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 32, &p); vkCmdDispatch(cb, x, y, 1); barrierAll(cb); };
    auto P = [&](int a, int b, int c, int d, f32 e = 0, f32 f = 0, f32 g = 0, f32 h = 0) { Push p; p.a[0] = a; p.a[1] = b; p.a[2] = c; p.a[3] = d; p.b[0] = e; p.b[1] = f; p.b[2] = g; p.b[3] = h; return p; };
    run(flt_, P(0, 0, 0, samples), gx, gy);
    int cur = 0;
    if (o.fast) { run(flt_, P(1, 0, 0, samples, resetHistory ? 1.0f : 0.0f, 48, 0.045f), gx, gy); cur = 1; }
    else if (samples < 4) { run(flt_, P(5, 0, 0, samples), gx, gy); cur = 1; }
    if (o.denoise > 0 && !o.debug) {
        int passes = o.fast ? 4 : 5;
        for (int i = 0; i < passes; i++) {
            f32 k = o.denoise;
            run(flt_, P(2, 1 << i, cur, samples, (o.fast ? 4.0f : 2.6f) * k, (o.fast ? 2.0f : 1.8f) * k, 3.0f * k, 9.0f), gx, gy);
            cur ^= 1;
            if (o.fast && i == 0) run(flt_, P(4, 0, cur, samples), gx, gy);
        }
    } else if (o.fast) run(flt_, P(4, 0, cur, samples), gx, gy);
    if (o.fast) run(flt_, P(6, 0, 0, samples), gx, gy);
    run(flt_, P(3, 0, cur, samples), gx, gy);
    for (int i = 0; i < 6; i++) run(post_, P(0, i, ow, oh), (u32)(img_[I_BLOOM0 + i].w + 7) / 8, (u32)(img_[I_BLOOM0 + i].h + 7) / 8);
    for (int i = 4; i >= 0; i--) run(post_, P(1, i, ow, oh), (u32)(img_[I_BLOOM0 + i].w + 7) / 8, (u32)(img_[I_BLOOM0 + i].h + 7) / 8);
    run(post_, P(2, 0, ow, oh), (u32)(ow + 7) / 8, (u32)(oh + 7) / 8);
    VkBufferCopy c{0, 0, need}; vkCmdCopyBuffer(cb, out_.b, read_[slot_].b, 1, &c);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp_, (u32)slot_ * QN + 3);
    barrierAll(cb);
    vkResetFences(vk.dev, 1, &fence_[slot_]);
    vk.submit(cb, fence_[slot_]);
    recording_ = false; inflight_[slot_] = true;
}
void Renderer::readback(Image& im) { collect(flip(), im); }
void Renderer::collect(int s, Image& im) {
    if (inflight_[s]) { vkCheck(vkWaitForFences(vk.dev, 1, &fence_[s], VK_TRUE, 60ull * 1000000000ull) == VK_SUCCESS ? VK_SUCCESS : VK_ERROR_DEVICE_LOST, "等顯示卡"); inflight_[s] = false; }
    u64 ts[4] = {};
    if (vkGetQueryPoolResults(vk.dev, qp_, (u32)s * QN + 2, 2, 16, &ts[2], 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) stats.msFilter = (f64)(ts[3] - ts[2]) * vk.tsPeriod * 1e-6;
    if (vkGetQueryPoolResults(vk.dev, qp_, (u32)s * QN, 2, 16, &ts[0], 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && ts[2] > ts[1]) { stats.msBuild = (f64)(ts[1] - ts[0]) * vk.tsPeriod * 1e-6; stats.msTrace = (f64)(ts[2] - ts[1]) * vk.tsPeriod * 1e-6; stats.msTotal = (f64)(ts[3] - ts[0]) * vk.tsPeriod * 1e-6; }
    if (im.w != outW_ || im.h != outH_) im = Image(outW_, outH_);
    const u32* p = (const u32*)read_[s].map;
    parallelFor((size_t)outH_, [&](size_t y) { u8* d = im.at(0, (int)y); const u32* q = p + y * (size_t)outW_; for (int x = 0; x < outW_; x++, d += 3) { d[0] = (u8)q[x]; d[1] = (u8)(q[x] >> 8); d[2] = (u8)(q[x] >> 16); } }, 32);
}
void Renderer::wait() { for (int i = 0; i < 2; i++) if (inflight_[i]) { vkWaitForFences(vk.dev, 1, &fence_[i], VK_TRUE, 60ull * 1000000000ull); inflight_[i] = false; } }
bool Renderer::pick(int x, int y, Vec3* world, f32* depth) {
    if (x < 0 || y < 0 || x >= w_ || y >= h_ || recording_) return false;
    wait();
    Buf b = vk.buffer(64, VK_BUFFER_USAGE_TRANSFER_DST_BIT, MEM_READBACK);
    VkCommandBuffer cb = vk.begin();
    VkBufferImageCopy r{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {x, y, 0}, {1, 1, 1}};
    vkCmdCopyImageToBuffer(cb, img_[I_ACC_N].i, VK_IMAGE_LAYOUT_GENERAL, b.b, 1, &r);
    VkBufferImageCopy r2 = r; r2.bufferOffset = 16; vkCmdCopyImageToBuffer(cb, img_[I_ACC_A].i, VK_IMAGE_LAYOUT_GENERAL, b.b, 1, &r2);
    vk.endWait(cb);
    f32 v[8]; memcpy(v, b.map, 32); vk.free(b);
    f32 n = v[7];                                           // 打到東西的取樣數
    if (n < 0.5f) return false;
    f32 z = v[3] / n;
    f32 ty = tanf(cam_.fovy * DEG * 0.5f), tx = ty * w_ / h_;
    Vec3 d = norm(cam_.fwd() + cam_.right() * (((x + 0.5f) / w_ * 2 - 1) * tx) - cam_.up() * (((y + 0.5f) / h_ * 2 - 1) * ty));
    if (world) *world = cam_.pos + d * z;
    if (depth) *depth = z * dot(d, cam_.fwd());
    return true;
}

}  // namespace i2m
