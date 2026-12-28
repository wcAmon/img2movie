#include "vk.h"

#include <dlfcn.h>
#include <stdlib.h>

#include <mutex>
#include <stdexcept>

namespace i2m {

#define X(n) PFN_##n n = nullptr;
I2M_VK_GLOBAL(X) I2M_VK_INSTANCE(X) I2M_VK_DEVICE(X)
#undef X

void vkCheck(VkResult r, const char* what) {
    if (r == VK_SUCCESS) return;
    const char* n = r == VK_ERROR_OUT_OF_DEVICE_MEMORY ? "顯示卡記憶體不足" : r == VK_ERROR_DEVICE_LOST ? "顯示卡失去回應（device lost）" : r == VK_ERROR_OUT_OF_HOST_MEMORY ? "主記憶體不足" : "Vulkan 錯誤";
    throw std::runtime_error(strf("%s：%s（%d）", what, n, (int)r));
}

#if !defined(__APPLE__) || defined(I2M_VULKAN)              // Mac 用 Metal：這一段的對應在 metal/vk.mm（-DI2M_VULKAN=ON：在 Mac 上用 MoltenVK 檢查這一段）
static VkDeviceSize deviceFree(VkPhysicalDevice pd, VkDeviceSize* total) {
    VkPhysicalDeviceMemoryBudgetPropertiesEXT bud{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT, nullptr, {}, {}};
    VkPhysicalDeviceMemoryProperties2 m{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &bud, {}};
    vkGetPhysicalDeviceMemoryProperties2(pd, &m);
    VkDeviceSize best = 0;
    for (u32 i = 0; i < m.memoryProperties.memoryHeapCount; i++) if (m.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
        VkDeviceSize f = bud.heapBudget[i] > bud.heapUsage[i] ? bud.heapBudget[i] - bud.heapUsage[i] : 0;
        if (f > best) { best = f; if (total) *total = m.memoryProperties.memoryHeaps[i].size; }
    }
    return best;
}
VkDeviceSize Vk::freeOnDevice() const { return deviceFree(pd, nullptr); }
f64 Vk::gpuMs(VkFence) const { return 0; }

bool Vk::init(std::string* err) {
    auto fail = [&](const std::string& m) { if (err) *err = m; return false; };
    const char* lib = getenv("I2M_VULKAN_LIB"); if (!lib) lib = "libvulkan.so.1";
    void* so = dlopen(lib, RTLD_NOW | RTLD_LOCAL);
    if (!so) return fail(strf("找不到 %s（要安裝顯示卡驅動與 Vulkan loader）", lib));
    auto gipa = (PFN_vkGetInstanceProcAddr)dlsym(so, "vkGetInstanceProcAddr");
#define X(n) n = (PFN_##n)gipa(nullptr, #n);
    I2M_VK_GLOBAL(X)
#undef X
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "img2movie", 1, "img2movie", 1, VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr, 0, &ai, 0, nullptr, 0, nullptr};
    // 整個程式只連一次，不拆掉：拆了再連會重新載入驅動，Linux（arm64、NVIDIA）十幾次以後就載不進來，真的顯示卡從清單上消失
    static std::mutex once; static VkInstance kept = VK_NULL_HANDLE; { std::lock_guard<std::mutex> lk(once); if (!kept && vkCreateInstance(&ici, nullptr, &kept) != VK_SUCCESS) { kept = VK_NULL_HANDLE; return fail("Vulkan 啟動失敗"); } inst = kept; }
#define X(n) n = (PFN_##n)gipa(inst, #n);
    I2M_VK_INSTANCE(X)
#undef X
    u32 n = 0;
    vkEnumeratePhysicalDevices(inst, &n, nullptr);
    std::vector<VkPhysicalDevice> pds(n);
    vkEnumeratePhysicalDevices(inst, &n, pds.data());
    const char* need[] = {VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME, VK_KHR_RAY_QUERY_EXTENSION_NAME, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME};
    int want = getenv("I2M_GPU") ? atoi(getenv("I2M_GPU")) : -1;
    const bool force = getenv("I2M_SOFT") && atoi(getenv("I2M_SOFT"));
    f64 bestScore = -1; bool fake = false;
    std::string seen;
    for (u32 i = 0; i < n; i++) {
        VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, nullptr, {}};
        vkGetPhysicalDeviceProperties2(pds[i], &p);
        u32 ne = 0;
        vkEnumerateDeviceExtensionProperties(pds[i], nullptr, &ne, nullptr);
        std::vector<VkExtensionProperties> ex(ne);
        vkEnumerateDeviceExtensionProperties(pds[i], nullptr, &ne, ex.data());
        bool rt = true;
        for (auto* q : need) { bool f = false; for (auto& e : ex) if (!strcmp(e.extensionName, q)) f = true; rt = rt && f; }
        bool ok = p.properties.apiVersion >= VK_API_VERSION_1_2; std::string lack = ok ? "" : "　要 Vulkan 1.2 以後";      // 不管有沒有光追都要有的
        if (ok) {
            VkPhysicalDeviceVulkan12Features g{}; g.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES; VkPhysicalDeviceFeatures2 f{}; f.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2; f.pNext = &g; vkGetPhysicalDeviceFeatures2(pds[i], &f);
            const std::pair<VkBool32, const char*> must[] = {{g.bufferDeviceAddress, "bufferDeviceAddress"}, {g.scalarBlockLayout, "scalarBlockLayout"}, {f.features.shaderInt64, "shaderInt64"}, {f.features.shaderStorageImageReadWithoutFormat, "shaderStorageImageReadWithoutFormat"}, {f.features.shaderStorageImageWriteWithoutFormat, "shaderStorageImageWriteWithoutFormat"}};
            for (auto& m : must) if (!m.first) { ok = false; lack += strf("　缺 %s", m.second); }
        }
        const bool cpu = p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU; VkDeviceSize fr = deviceFree(pds[i], nullptr);
        seen += strf("\n  [%u] %s：%s，剩 %.1f GB%s", i, p.properties.deviceName, !ok ? "不能用" : rt ? "硬體光追" : "沒有光追電路，可以自己走包圍盒樹（慢很多）", fr / 1e9, lack.c_str());
        if (!ok) continue;
        f64 s = (f64)fr / 1e9 + (cpu ? 0 : p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000 : 500) + (rt && !cpu ? 10000 : 0);
        if (want >= 0 ? (int)i == want : s > bestScore) { bestScore = s; pd = pds[i]; soft = force || !rt; fake = cpu; name = p.properties.deviceName; tsPeriod = p.properties.limits.timestampPeriod; }
    }
    if (!pd) return fail("沒有可以用的顯示卡：" + seen);
    VLOG("顯示卡：%s", seen.c_str());
    if (fake) LOG("找不到真的顯示卡，改用 CPU 假裝的（%s）：慢非常多，也可能算到一半當掉。檢查顯示卡的驅動", name.c_str());
    if (soft) { if (!force) LOG("這張顯示卡（%s）沒有光追電路：改用自己走包圍盒樹的方法，畫面一樣，會慢很多", name.c_str()); sliceMs = 50; if (const char* m = getenv("I2M_SLICE_MS")) sliceMs = atof(m); }      // 慢的卡一次派太多，驅動會以為當掉了
    VkPhysicalDeviceAccelerationStructurePropertiesKHR asp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR, nullptr, 0, 0, 0, 0, 0, 0, 0, 0};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, soft ? nullptr : &asp, {}};
    vkGetPhysicalDeviceProperties2(pd, &p2);
    scratchAlign = mmax(asp.minAccelerationStructureScratchOffsetAlignment, 128u);

    u32 nq = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, nullptr);
    std::vector<VkQueueFamilyProperties> qs(nq);
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, qs.data());
    qf = ~0u;
    for (u32 i = 0; i < nq; i++) if ((qs[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && (qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) { qf = i; break; }
    if (qf == ~0u) for (u32 i = 0; i < nq; i++) if (qs[i].queueFlags & VK_QUEUE_COMPUTE_BIT) { qf = i; break; }
    f32 prio = 0.5f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, qf, 1, &prio};
    VkPhysicalDeviceRayQueryFeaturesKHR frq{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR, nullptr, VK_TRUE};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR fas{};
    fas.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR; fas.pNext = &frq; fas.accelerationStructure = VK_TRUE;
    VkPhysicalDeviceVulkan12Features f12{};
    f12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES; if (!soft) f12.pNext = &fas;
    f12.bufferDeviceAddress = VK_TRUE; f12.scalarBlockLayout = VK_TRUE; f12.descriptorIndexing = VK_TRUE;
    VkPhysicalDeviceFeatures2 f2{};
    f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2; f2.pNext = &f12;
    f2.features.shaderInt64 = VK_TRUE; f2.features.shaderStorageImageReadWithoutFormat = VK_TRUE; f2.features.shaderStorageImageWriteWithoutFormat = VK_TRUE; f2.features.shaderStorageImageArrayDynamicIndexing = VK_TRUE; f2.features.shaderSampledImageArrayDynamicIndexing = VK_TRUE;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f2, 0, 1, &qci, 0, nullptr, soft ? 0u : 3u, need, nullptr};
    vkCheck(vkCreateDevice(pd, &dci, nullptr, &dev), "建立裝置");
#define X(n) n = (PFN_##n)vkGetDeviceProcAddr(dev, #n);
    I2M_VK_DEVICE(X)
#undef X
    vkGetDeviceQueue(dev, qf, 0, &queue);
    VkPhysicalDeviceMemoryProperties2 m2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, nullptr, {}};
    vkGetPhysicalDeviceMemoryProperties2(pd, &m2);
    mp = m2.memoryProperties;
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, qf};
    vkCheck(vkCreateCommandPool(dev, &pci, nullptr, &pool), "建立指令池");
    // 驅動編好的著色器存起來，下次開得快
    std::string cache;
    if (const char* h = getenv("HOME")) readFile(std::string(h) + "/.cache/img2movie/pipeline.bin", cache);
    VkPipelineCacheCreateInfo cci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, nullptr, 0, cache.size(), cache.data()};
    if (vkCreatePipelineCache(dev, &cci, nullptr, &pcache) != VK_SUCCESS) { cci.initialDataSize = 0; vkCreatePipelineCache(dev, &cci, nullptr, &pcache); }
    // 顯示卡常常還有別的服務在用：最多拿剩下的八成五
    budgetCap = (VkDeviceSize)(freeOnDevice() * 0.85);
    if (const char* e = getenv("I2M_VRAM_MB")) budgetCap = (VkDeviceSize)atoll(e) << 20;
    return true;
}
void Vk::destroy() {
    if (!dev) { inst = VK_NULL_HANDLE; return; }
    vkDeviceWaitIdle(dev);
    size_t n = 0;
    if (pcache && vkGetPipelineCacheData(dev, pcache, &n, nullptr) == VK_SUCCESS && n) {
        std::string d(n, 0);
        if (vkGetPipelineCacheData(dev, pcache, &n, &d[0]) == VK_SUCCESS) if (const char* h = getenv("HOME")) { std::string dir = std::string(h) + "/.cache/img2movie"; if (makeDirs(dir)) writeFile(dir + "/pipeline.bin", d); }
    }
    vkDestroyPipelineCache(dev, pcache, nullptr);
    for (auto& b : blocks_) if (b->mem) vkFreeMemory(dev, b->mem, nullptr);
    blocks_.clear();
    vkDestroyCommandPool(dev, pool, nullptr);
    vkDestroyDevice(dev, nullptr);
    dev = VK_NULL_HANDLE; inst = VK_NULL_HANDLE;
}
MemBlock* Vk::alloc(const VkMemoryRequirements& r, MemKind kind, VkDeviceSize& off, bool image) {
    const bool tmp = kind == MEM_GPU_TMP; if (tmp) kind = MEM_GPU;
    VkMemoryPropertyFlags wantF = kind == MEM_GPU ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : kind == MEM_UPLOAD ? (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
                                                                                     : (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    u32 type = ~0u;
    for (int pass = 0; pass < 2 && type == ~0u; pass++) for (u32 i = 0; i < mp.memoryTypeCount; i++) {
        VkMemoryPropertyFlags f = mp.memoryTypes[i].propertyFlags;
        if (!(r.memoryTypeBits & (1u << i)) || (f & wantF) != wantF) continue;
        if (pass == 0 && kind != MEM_GPU && (f & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) continue;     // 上傳區不要佔顯存
        type = i; break;
    }
    if (type == ~0u) throw std::runtime_error("沒有合適的記憶體種類");
    const VkDeviceSize BS = 64ull << 20; const bool share = r.size < (image ? BS / 8 : BS / 2);      // 小的擠在 64 MB 的大塊裡，大的自己一塊
    if (share) for (auto& b : blocks_) if (b->mem && b->type == type && b->size == BS && b->tmp == tmp) {
        VkDeviceSize a = (b->used + mmax<VkDeviceSize>(r.alignment, image ? 65536 : 256) - 1) / mmax<VkDeviceSize>(r.alignment, image ? 65536 : 256) * mmax<VkDeviceSize>(r.alignment, image ? 65536 : 256);
        if (a + r.size <= b->size) { off = a; b->used = a + r.size; if (image) b->used = (b->used + 65535) / 65536 * 65536; b->live++; return b.get(); }
    }
    auto nb = std::make_unique<MemBlock>();
    nb->size = share ? BS : r.size; nb->type = type; nb->tmp = tmp;
    if (kind == MEM_GPU && budgetCap && allocated + nb->size > budgetCap)
        throw std::runtime_error(strf("場景需要的顯存超過上限（已用 %.2f GB，上限 %.2f GB）。關掉其他佔用顯示卡的程式，或用環境變數 I2M_VRAM_MB 放寬", allocated / 1e9, budgetCap / 1e9));
    VkMemoryAllocateFlagsInfo fi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, nullptr, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &fi, nb->size, type};
    vkCheck(vkAllocateMemory(dev, &ai, nullptr, &nb->mem), "配置記憶體");
    if (kind == MEM_GPU) allocated += nb->size;
    if (kind != MEM_GPU) { void* p = nullptr; vkCheck(vkMapMemory(dev, nb->mem, 0, VK_WHOLE_SIZE, 0, &p), "對應記憶體"); nb->map = (u8*)p; }
    off = 0; nb->used = r.size; nb->live = 1;
    blocks_.push_back(std::move(nb));
    return blocks_.back().get();
}
void Vk::release(MemBlock*& b) {
    if (!b) return;
    if (--b->live == 0) {
        if (!b->map) allocated -= b->size;
        vkFreeMemory(dev, b->mem, nullptr);
        for (size_t i = 0; i < blocks_.size(); i++) if (blocks_[i].get() == b) { blocks_.erase(blocks_.begin() + (long)i); break; }
    }
    b = nullptr;
}
Buf Vk::buffer(VkDeviceSize size, VkBufferUsageFlags usage, MemKind kind) {
    Buf r; r.size = mmax<VkDeviceSize>(size, 16); if (soft) usage &= ~(VkBufferUsageFlags)(VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR);
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, r.size, usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
    vkCheck(vkCreateBuffer(dev, &ci, nullptr, &r.b), "建立緩衝區");
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, r.b, &mr);
    VkDeviceSize off = 0;
    r.blk = alloc(mr, kind, off, false);
    vkCheck(vkBindBufferMemory(dev, r.b, r.blk->mem, off), "綁定緩衝區");
    if (r.blk->map) r.map = r.blk->map + off;
    VkBufferDeviceAddressInfo ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, nullptr, r.b};
    r.addr = vkGetBufferDeviceAddress(dev, &ai);
    return r;
}
void Vk::free(Buf& b) { if (b.b) { vkDestroyBuffer(dev, b.b, nullptr); release(b.blk); } b = Buf(); }
Img Vk::image(int w, int h, int d, VkFormat f, VkImageUsageFlags usage, int mips) {
    Img r; r.w = w; r.h = h; r.d = d; r.f = f; r.mips = mips;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr, 0, d > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D, f, {(u32)w, (u32)h, (u32)d}, (u32)mips, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, usage, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr, VK_IMAGE_LAYOUT_UNDEFINED};
    vkCheck(vkCreateImage(dev, &ci, nullptr, &r.i), "建立影像");
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev, r.i, &mr);
    VkDeviceSize off = 0;
    r.blk = alloc(mr, MEM_GPU, off, true);
    vkCheck(vkBindImageMemory(dev, r.i, r.blk->mem, off), "綁定影像");
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, r.i, d > 1 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D, f, {}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, (u32)mips, 0, 1}};
    vkCheck(vkCreateImageView(dev, &vi, nullptr, &r.v), "建立影像檢視");
    return r;
}
void Vk::free(Img& i) { if (i.i) { vkDestroyImageView(dev, i.v, nullptr); vkDestroyImage(dev, i.i, nullptr); release(i.blk); } i = Img(); }
#endif
VkCommandBuffer Vk::begin() {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer cb; vkCheck(vkAllocateCommandBuffers(dev, &ai, &cb), "配置指令緩衝");
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    vkBeginCommandBuffer(cb, &bi);
    return cb;
}
void Vk::submit(VkCommandBuffer cb, VkFence fence) {
    vkCheck(vkEndCommandBuffer(cb), "結束指令緩衝");
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &cb, 0, nullptr};
    vkCheck(vkQueueSubmit(queue, 1, &si, fence), "送出指令");
}
void Vk::endWait(VkCommandBuffer cb) {
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
    VkFence f; vkCheck(vkCreateFence(dev, &fi, nullptr, &f), "建立柵欄");
    submit(cb, f);
    VkResult r = vkWaitForFences(dev, 1, &f, VK_TRUE, 60ull * 1000000000ull);
    vkDestroyFence(dev, f, nullptr);
    vkCheck(r == VK_TIMEOUT ? VK_ERROR_DEVICE_LOST : r, "等顯示卡");
    vkFreeCommandBuffers(dev, pool, 1, &cb);
}
void barrierAll(VkCommandBuffer cb) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
}

}  // namespace i2m
