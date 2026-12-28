/* ---------- studio/gpu/vk.c: camada Vulkan do renderizador (docs/studio/renderer.md) ----------
 * No padrao de vk/kvk.h (carregada em tempo de execucao, sem SDK, sem exit: 0 em falha e sv_err diz o motivo), mas separada: aqui ha
 * imagens, triangulos e texturas. Vulkan 1.3. Todas as pipelines usam o mesmo arranjo: conjunto 0 empurrado na hora (buffers 0..15,
 * texturas 16..19), conjunto 1 com as texturas da cena, 128 bytes de constantes. Um envio por vez, sempre esperado, com prazo:
 * a placa e a mesma da tela, entao quem desenha reparte o trabalho em envios curtos (sv_cut). */
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include "vulkan/vulkan.h"
#include <dlfcn.h>
#define SV_NB 16
#define SV_NT 4
#define SV_NTEX 2048
#define SV_NTS 512
#define SV_FNI(X) X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties2) X(GetPhysicalDeviceFeatures2) X(GetPhysicalDeviceQueueFamilyProperties) X(GetPhysicalDeviceMemoryProperties) \
    X(EnumerateDeviceExtensionProperties) X(CreateDevice) X(GetDeviceProcAddr) X(DestroyInstance)
#define SV_FND(X) X(GetDeviceQueue) X(DestroyDevice) X(DeviceWaitIdle) X(CreateBuffer) X(DestroyBuffer) X(GetBufferMemoryRequirements) X(AllocateMemory) X(FreeMemory) X(BindBufferMemory) X(MapMemory) \
    X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements) X(BindImageMemory) X(CreateImageView) X(DestroyImageView) X(CreateSampler) X(DestroySampler) X(CreateShaderModule) X(DestroyShaderModule) \
    X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreateComputePipelines) X(CreateGraphicsPipelines) X(DestroyPipeline) X(CreateDescriptorPool) \
    X(DestroyDescriptorPool) X(AllocateDescriptorSets) X(UpdateDescriptorSets) X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) X(QueueSubmit) \
    X(CreateFence) X(DestroyFence) X(WaitForFences) X(ResetFences) X(CreateQueryPool) X(DestroyQueryPool) X(GetQueryPoolResults) X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdPushConstants) X(CmdDispatch) \
    X(CmdDispatchIndirect) X(CmdCopyBuffer) X(CmdFillBuffer) X(CmdUpdateBuffer) X(CmdCopyBufferToImage) X(CmdPipelineBarrier) X(CmdResetQueryPool) X(CmdWriteTimestamp) X(CmdBeginRendering) X(CmdEndRendering) \
    X(CmdSetViewport) X(CmdSetScissor) X(CmdDrawIndirect) X(CmdDraw)
typedef struct { VkBuffer b; VkDeviceMemory m; size_t n; void *map; } SvBuf;
typedef struct { VkImage i; VkDeviceMemory m; VkImageView v; int w, h, mips; VkFormat f; size_t bytes; } SvImg;
typedef struct { VkPipeline p; int gfx; const char *name; } SvPipe;
static struct {
    void *lib; VkInstance inst; VkPhysicalDevice pd; VkDevice dev; VkQueue q; uint32_t fam; VkPhysicalDeviceMemoryProperties mp; char name[256]; int soft; float tick; uint64_t vram, used, maxbuf;
    PFN_vkGetInstanceProcAddr gipa;
#define X(n) PFN_vk##n n;
    SV_FNI(X) SV_FND(X)
#undef X
    PFN_vkCmdPushDescriptorSetKHR CmdPush;
    VkDescriptorSetLayout l0, l1; VkPipelineLayout pl; VkDescriptorPool dp; VkDescriptorSet tex; VkSampler smp, smpc;
    VkCommandPool cp; VkCommandBuffer cb; VkFence fence; int rec, fail; VkQueryPool qp; int nts; const char *tsn[SV_NTS]; double ms_max;
    SvBuf up; size_t upo; struct { const char *n; double ms; int c; } prof[96]; int nprof; char err[400];
} SV;
static int sv_bad(const char *f, ...) { if (!SV.err[0]) { va_list a; va_start(a, f); vsnprintf(SV.err, sizeof SV.err, f, a); va_end(a); } SV.fail = 1; return 0; }
static void sv_close(void);

static int sv_memtype(uint32_t bits, VkMemoryPropertyFlags want, VkMemoryPropertyFlags no) { for (uint32_t i = 0; i < SV.mp.memoryTypeCount; i++) if ((bits >> i & 1) && (SV.mp.memoryTypes[i].propertyFlags & want) == want && !(SV.mp.memoryTypes[i].propertyFlags & no)) return (int)i; return -1; }
static int sv_alloc(VkMemoryRequirements r, int host, VkDeviceMemory *m) {
    int t = host ? sv_memtype(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | (host == 2 ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT : 0), 0) : sv_memtype(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0);
    if (t < 0) t = sv_memtype(r.memoryTypeBits, host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : 0, 0);
    VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, r.size, (uint32_t)t}; const VkResult e = t < 0 ? VK_ERROR_UNKNOWN : SV.AllocateMemory(SV.dev, &a, NULL, m); if (e) return sv_bad("no memory for %zu MB on %s (%d)", (size_t)r.size >> 20, SV.name, e); return 1;
}
/* host: 0 so a placa, 1 a CPU escreve, 2 a CPU le */
static SvBuf sv_buf(size_t n, int host) {
    SvBuf b = {0}; if (n < 16) n = 16; n = (n + 15) & ~(size_t)15; if (n > SV.maxbuf) { sv_bad("a buffer of %zu MB is over the limit of %s", n >> 20, SV.name); return b; }
    VkBufferCreateInfo c = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; c.size = n; c.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    if (SV.CreateBuffer(SV.dev, &c, NULL, &b.b)) { sv_bad("vkCreateBuffer failed"); return b; } VkMemoryRequirements r; SV.GetBufferMemoryRequirements(SV.dev, b.b, &r);
    if (!sv_alloc(r, host, &b.m)) { SV.DestroyBuffer(SV.dev, b.b, NULL); b.b = 0; return b; }
    SV.BindBufferMemory(SV.dev, b.b, b.m, 0); b.n = n; if (host) SV.MapMemory(SV.dev, b.m, 0, VK_WHOLE_SIZE, 0, &b.map); else SV.used += r.size; return b;
}
static void sv_free(SvBuf *b) { if (!b->b) return; if (!b->map) SV.used -= b->n; SV.DestroyBuffer(SV.dev, b->b, NULL); SV.FreeMemory(SV.dev, b->m, NULL); memset(b, 0, sizeof *b); }

/* ---- gravacao ---- */
static int sv_begin(void) {
    if (SV.rec) return 1; if (SV.fail) return 0; VkCommandBufferBeginInfo b = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; if (SV.BeginCommandBuffer(SV.cb, &b)) return sv_bad("vkBeginCommandBuffer failed");
    SV.rec = 1; SV.nts = 0; SV.CmdResetQueryPool(SV.cb, SV.qp, 0, SV_NTS); SV.CmdWriteTimestamp(SV.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, SV.qp, 0); SV.tsn[SV.nts++] = "";
    VkMemoryBarrier m = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT}; SV.CmdPipelineBarrier(SV.cb, VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &m, 0, NULL, 0, NULL); return 1;
}
static void sv_mark(const char *n) { if (SV.nts < SV_NTS) { SV.CmdWriteTimestamp(SV.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, SV.qp, (uint32_t)SV.nts); SV.tsn[SV.nts++] = n; } }
static void sv_sync(void) { VkMemoryBarrier m = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT}; SV.CmdPipelineBarrier(SV.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &m, 0, NULL, 0, NULL); }
/* envia o que foi gravado e espera. O maior tempo de um envio fica em SV.ms_max */
static int sv_cut(void) {
    if (!SV.rec) return !SV.fail; SV.rec = 0; VkMemoryBarrier m = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_HOST_READ_BIT}; SV.CmdPipelineBarrier(SV.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &m, 0, NULL, 0, NULL);
    VkSubmitInfo s = {VK_STRUCTURE_TYPE_SUBMIT_INFO}; s.commandBufferCount = 1; s.pCommandBuffers = &SV.cb; VkResult r = SV.EndCommandBuffer(SV.cb); if (!r) r = SV.QueueSubmit(SV.q, 1, &s, SV.fence); if (!r) r = SV.WaitForFences(SV.dev, 1, &SV.fence, VK_TRUE, (SV.soft ? 600 : 10) * 1000000000ull);
    if (r) return sv_bad(r == VK_TIMEOUT ? "the card did not finish in time" : r == VK_ERROR_DEVICE_LOST ? "the card was lost" : "submit failed (%d)", r);
    SV.ResetFences(SV.dev, 1, &SV.fence); SV.upo = 0; uint64_t t[SV_NTS]; if (SV.nts > 1 && !SV.GetQueryPoolResults(SV.dev, SV.qp, 0, (uint32_t)SV.nts, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT)) {
        const double tot = (double)(t[SV.nts - 1] - t[0]) * SV.tick * 1e-6; if (tot > SV.ms_max) SV.ms_max = tot;
        for (int i = 1; i < SV.nts; i++) { int k = 0; while (k < SV.nprof && strcmp(SV.prof[k].n, SV.tsn[i])) k++; if (k == 96) continue; if (k == SV.nprof) { SV.nprof++; SV.prof[k].n = SV.tsn[i]; SV.prof[k].ms = 0; SV.prof[k].c = 0; } SV.prof[k].ms += (double)(t[i] - t[i - 1]) * SV.tick * 1e-6; SV.prof[k].c++; }
    }
    return 1;
}
static void sv_prof(FILE *f) { double s = 0; for (int i = 0; i < SV.nprof; i++) { fprintf(f, "  %-14s %8.2f ms  x%d\n", SV.prof[i].n, SV.prof[i].ms, SV.prof[i].c); s += SV.prof[i].ms; } fprintf(f, "  %-14s %8.2f ms, longest submit %.1f ms, %llu MB on the card\n", "total", s, SV.ms_max, (unsigned long long)SV.used >> 20); }
static int sv_put(SvBuf b, size_t off, const void *src, size_t n) {      /* pela area de subida; grande vai em varios envios */
    const char *p = src; while (n) { if (SV.upo + 16 > SV.up.n && !sv_cut()) return 0; if (!sv_begin()) return 0; size_t k = SV.up.n - SV.upo; if (k > n) k = n; memcpy((char *)SV.up.map + SV.upo, p, k); VkBufferCopy c = {SV.upo, off, k}; SV.CmdCopyBuffer(SV.cb, SV.up.b, b.b, 1, &c); SV.upo = (SV.upo + k + 15) & ~(size_t)15; off += k; p += k; n -= k; if (SV.upo >= SV.up.n) { if (!sv_cut()) return 0; } }
    if (SV.rec) sv_sync(); return !SV.fail;
}
static SvBuf sv_buf_with(const void *src, size_t n) { SvBuf b = sv_buf(n, 0); if (b.b && src) sv_put(b, 0, src, n); return b; }
static int sv_get(SvBuf b, size_t off, void *dst, size_t n) {
    SvBuf h = sv_buf(n, 2); if (!h.b || !sv_begin()) return 0; VkBufferCopy c = {off, 0, n}; SV.CmdCopyBuffer(SV.cb, b.b, h.b, 1, &c); const int ok = sv_cut(); if (ok) memcpy(dst, h.map, n); sv_free(&h); return ok;
}
static void sv_fill(SvBuf b, size_t off, size_t n, uint32_t v) { if (!sv_begin()) return; SV.CmdFillBuffer(SV.cb, b.b, off, (n + 3) & ~(size_t)3, v); }

/* ---- pipelines ---- */
static void sv_push(VkPipelineBindPoint bp, const SvBuf *b, int nb, const VkImageView *t, int nt, const void *pc, int pn) {
    VkWriteDescriptorSet w[SV_NB + SV_NT]; VkDescriptorBufferInfo bi[SV_NB]; VkDescriptorImageInfo ii[SV_NT]; uint32_t n = 0; memset(w, 0, sizeof w);
    for (int i = 0; i < nb; i++) { if (!b[i].b) continue; bi[i] = (VkDescriptorBufferInfo){b[i].b, 0, VK_WHOLE_SIZE}; w[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[n].dstBinding = (uint32_t)i; w[n].descriptorCount = 1; w[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[n++].pBufferInfo = &bi[i]; }
    for (int i = 0; i < nt; i++) { ii[i] = (VkDescriptorImageInfo){SV.smpc, t[i], VK_IMAGE_LAYOUT_GENERAL}; w[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[n].dstBinding = (uint32_t)(SV_NB + i); w[n].descriptorCount = 1; w[n].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[n++].pImageInfo = &ii[i]; }
    SV.CmdPush(SV.cb, bp, SV.pl, 0, n, w); SV.CmdBindDescriptorSets(SV.cb, bp, SV.pl, 1, 1, &SV.tex, 0, NULL); if (pn) SV.CmdPushConstants(SV.cb, SV.pl, VK_SHADER_STAGE_ALL, 0, (uint32_t)pn, pc);
}
static void sv_run(SvPipe p, const SvBuf *b, int nb, const VkImageView *t, int nt, const void *pc, int pn, uint32_t x, uint32_t y, uint32_t z) {
    if (!p.p || !sv_begin()) return; SV.CmdBindPipeline(SV.cb, VK_PIPELINE_BIND_POINT_COMPUTE, p.p); sv_push(VK_PIPELINE_BIND_POINT_COMPUTE, b, nb, t, nt, pc, pn); SV.CmdDispatch(SV.cb, x, y, z); sv_sync(); sv_mark(p.name);
}
static void sv_run_ind(SvPipe p, const SvBuf *b, int nb, const VkImageView *t, int nt, const void *pc, int pn, SvBuf ind, size_t off) {
    if (!p.p || !sv_begin()) return; SV.CmdBindPipeline(SV.cb, VK_PIPELINE_BIND_POINT_COMPUTE, p.p); sv_push(VK_PIPELINE_BIND_POINT_COMPUTE, b, nb, t, nt, pc, pn); SV.CmdDispatchIndirect(SV.cb, ind.b, off); sv_sync(); sv_mark(p.name);
}
static VkShaderModule sv_mod(const uint32_t *c, size_t n) { VkShaderModuleCreateInfo m = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; m.codeSize = n; m.pCode = c; VkShaderModule s = 0; if (SV.CreateShaderModule(SV.dev, &m, NULL, &s)) sv_bad("vkCreateShaderModule failed"); return s; }
static SvPipe sv_comp(const char *name, const uint32_t *c, size_t n) {
    SvPipe p = {0, 0, name}; if (SV.fail) return p; VkComputePipelineCreateInfo i = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO}; i.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; i.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; i.stage.pName = "main"; i.layout = SV.pl; i.stage.module = sv_mod(c, n); if (!i.stage.module) return p;
    if (SV.CreateComputePipelines(SV.dev, 0, 1, &i, NULL, &p.p)) { p.p = 0; sv_bad("the driver refused the shader %s", name); } SV.DestroyShaderModule(SV.dev, i.stage.module, NULL); return p;
}
#define SV_COMP(n) sv_comp(#n, sgs_##n, sizeof sgs_##n)
/* triangulos sem vertex buffer (o shader le os buffers); color 0: so profundidade. cull: 0 nenhum, 1 costas */
static SvPipe sv_gfx(const char *name, const uint32_t *v, size_t vn, const uint32_t *f, size_t fn, VkFormat color, VkCompareOp cmp, int cull, float bias, float slope) {
    SvPipe p = {0, 1, name}; if (SV.fail) return p; VkPipelineShaderStageCreateInfo st[2]; memset(st, 0, sizeof st); for (int i = 0; i < 2; i++) { st[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; st[i].pName = "main"; } st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = sv_mod(v, vn); st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; if (f) st[1].module = sv_mod(f, fn);
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.lineWidth = 1; rs.cullMode = cull ? VK_CULL_MODE_BACK_BIT : 0; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.depthBiasEnable = bias != 0 || slope != 0; rs.depthBiasConstantFactor = bias; rs.depthBiasSlopeFactor = slope;
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT; VkPipelineDepthStencilStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO}; ds.depthTestEnable = ds.depthWriteEnable = VK_TRUE; ds.depthCompareOp = cmp;
    VkPipelineColorBlendAttachmentState ba = {0}; ba.colorWriteMask = 15; VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; cb.attachmentCount = color ? 1 : 0; cb.pAttachments = &ba; const VkDynamicState dy[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR}; VkPipelineDynamicStateCreateInfo di = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; di.dynamicStateCount = 2; di.pDynamicStates = dy;
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; ri.colorAttachmentCount = color ? 1 : 0; ri.pColorAttachmentFormats = &color; ri.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    VkGraphicsPipelineCreateInfo g = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri}; g.stageCount = f ? 2 : 1; g.pStages = st; g.pVertexInputState = &vi; g.pInputAssemblyState = &ia; g.pViewportState = &vp; g.pRasterizationState = &rs; g.pMultisampleState = &ms; g.pDepthStencilState = &ds; g.pColorBlendState = &cb; g.pDynamicState = &di; g.layout = SV.pl;
    if (!SV.fail && SV.CreateGraphicsPipelines(SV.dev, 0, 1, &g, NULL, &p.p)) { p.p = 0; sv_bad("the driver refused the shader %s", name); } for (int i = 0; i < 2; i++) if (st[i].module) SV.DestroyShaderModule(SV.dev, st[i].module, NULL); return p;
}
static void sv_pipe_free(SvPipe *p) { if (p->p) SV.DestroyPipeline(SV.dev, p->p, NULL); p->p = 0; }

/* ---- imagens ---- */
static void sv_layout(VkImage i, VkImageAspectFlags a, VkImageLayout from, VkImageLayout to) { VkImageMemoryBarrier m = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i, {a, 0, VK_REMAINING_MIP_LEVELS, 0, 1}}; SV.CmdPipelineBarrier(SV.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &m); }
static void sv_img_free(SvImg *m) { if (!m->i) return; SV.used -= m->bytes; SV.DestroyImageView(SV.dev, m->v, NULL); SV.DestroyImage(SV.dev, m->i, NULL); SV.FreeMemory(SV.dev, m->m, NULL); memset(m, 0, sizeof *m); }
static SvImg sv_img(int w, int h, int mips, VkFormat f) {      /* D32: alvo de profundidade; UINT: alvo de cor; o resto: textura */
    SvImg m = {.w = w, .h = h, .mips = mips, .f = f}; const int d = f == VK_FORMAT_D32_SFLOAT, tgt = d || f == VK_FORMAT_R32G32_UINT || f == VK_FORMAT_R32_UINT; VkImageCreateInfo c = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; c.imageType = VK_IMAGE_TYPE_2D; c.format = f; c.extent = (VkExtent3D){(uint32_t)w, (uint32_t)h, 1}; c.mipLevels = (uint32_t)mips; c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT; c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | (!tgt ? 0 : d ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    if (SV.CreateImage(SV.dev, &c, NULL, &m.i)) { m.i = 0; sv_bad("vkCreateImage %dx%d failed", w, h); return m; } VkMemoryRequirements r; SV.GetImageMemoryRequirements(SV.dev, m.i, &r); if (!sv_alloc(r, 0, &m.m)) { SV.DestroyImage(SV.dev, m.i, NULL); m.i = 0; return m; }
    SV.BindImageMemory(SV.dev, m.i, m.m, 0); SV.used += m.bytes = r.size; VkImageViewCreateInfo v = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; v.image = m.i; v.viewType = VK_IMAGE_VIEW_TYPE_2D; v.format = f; v.subresourceRange = (VkImageSubresourceRange){d ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, 1}; if (SV.CreateImageView(SV.dev, &v, NULL, &m.v)) sv_bad("vkCreateImageView failed");
    if (sv_begin()) sv_layout(m.i, v.subresourceRange.aspectMask, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL); return m;
}
static int sv_img_put(SvImg *m, int mip, const void *src, size_t n) {
    if (n > SV.up.n) return sv_bad("a texture level of %zu MB is too large", n >> 20); if (SV.upo + n > SV.up.n && !sv_cut()) return 0; if (!sv_begin()) return 0; memcpy((char *)SV.up.map + SV.upo, src, n); const int w = m->w >> mip > 1 ? m->w >> mip : 1, h = m->h >> mip > 1 ? m->h >> mip : 1;
    VkBufferImageCopy c = {0}; c.bufferOffset = SV.upo; c.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)mip, 0, 1}; c.imageExtent = (VkExtent3D){(uint32_t)w, (uint32_t)h, 1}; SV.CmdCopyBufferToImage(SV.cb, SV.up.b, m->i, VK_IMAGE_LAYOUT_GENERAL, 1, &c); SV.upo = (SV.upo + n + 15) & ~(size_t)15; return 1;
}
static void sv_tex_set(int slot, VkImageView v) { VkDescriptorImageInfo i = {SV.smp, v, VK_IMAGE_LAYOUT_GENERAL}; VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = SV.tex; w.dstArrayElement = (uint32_t)slot; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &i; SV.UpdateDescriptorSets(SV.dev, 1, &w, 0, NULL); }
/* abre um desenho de triangulos; clear: apaga antes. color pode ser NULL */
static int sv_pass(SvImg *color, SvImg *depth, int clear, float zclear) {
    if (!sv_begin()) return 0; VkRenderingAttachmentInfo c = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, d = c; c.imageView = color ? color->v : 0; c.imageLayout = d.imageLayout = VK_IMAGE_LAYOUT_GENERAL; c.loadOp = d.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; c.storeOp = d.storeOp = VK_ATTACHMENT_STORE_OP_STORE; for (int k = 0; k < 4; k++) c.clearValue.color.uint32[k] = 0xffffffffu; d.imageView = depth->v; d.clearValue.depthStencil.depth = zclear;
    VkRenderingInfo r = {VK_STRUCTURE_TYPE_RENDERING_INFO}; r.renderArea.extent = (VkExtent2D){(uint32_t)depth->w, (uint32_t)depth->h}; r.layerCount = 1; r.colorAttachmentCount = color ? 1 : 0; r.pColorAttachments = &c; r.pDepthAttachment = &d; SV.CmdBeginRendering(SV.cb, &r); const VkViewport v = {0, 0, (float)depth->w, (float)depth->h, 0, 1}; SV.CmdSetViewport(SV.cb, 0, 1, &v); SV.CmdSetScissor(SV.cb, 0, 1, &r.renderArea); return 1;
}
static void sv_draw_ind(SvPipe p, const SvBuf *b, int nb, const void *pc, int pn, SvBuf ind, size_t off, uint32_t n) { if (!SV.rec || !p.p) return; SV.CmdBindPipeline(SV.cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p.p); sv_push(VK_PIPELINE_BIND_POINT_GRAPHICS, b, nb, NULL, 0, pc, pn); SV.CmdDrawIndirect(SV.cb, ind.b, off, n, 16); }
static void sv_pass_end(const char *n) { if (!SV.rec) return; SV.CmdEndRendering(SV.cb); sv_sync(); sv_mark(n); }

/* ---- abrir e fechar ---- */
static int sv_open(void) {
    memset(&SV, 0, sizeof SV); SV.lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL); if (!SV.lib) return sv_bad("Vulkan is not installed (libvulkan.so.1)"); SV.gipa = (PFN_vkGetInstanceProcAddr)dlsym(SV.lib, "vkGetInstanceProcAddr"); PFN_vkCreateInstance ci = SV.gipa ? (PFN_vkCreateInstance)SV.gipa(NULL, "vkCreateInstance") : NULL; if (!ci) return sv_bad("the Vulkan loader is broken");
    VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO}; ai.pApplicationName = "katana studio"; ai.apiVersion = VK_API_VERSION_1_3; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ic.pApplicationInfo = &ai; if (ci(&ic, NULL, &SV.inst)) return sv_bad("no Vulkan 1.3 driver on this machine");
#define X(n) if (!(SV.n = (PFN_vk##n)SV.gipa(SV.inst, "vk" #n))) return sv_bad("the driver has no vk" #n);
    SV_FNI(X)
#undef X
    uint32_t n = 16; VkPhysicalDevice pd[16]; SV.EnumeratePhysicalDevices(SV.inst, &n, pd); const char *want = getenv("KATANA_STUDIO_CARD"); int best = -1, bs = -1;      /* numero do dispositivo; sem ela, a placa dedicada */
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties2 p = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2}; SV.GetPhysicalDeviceProperties2(pd[i], &p); const int t = p.properties.deviceType; int s = t == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : t == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1; if (p.properties.apiVersion < VK_API_VERSION_1_3) s = -1; if (want && atoi(want) == (int)i && s > 0) s = 9;
        if (s > bs) { bs = s; best = (int)i; snprintf(SV.name, sizeof SV.name, "%s", p.properties.deviceName); SV.soft = t == VK_PHYSICAL_DEVICE_TYPE_CPU; SV.tick = p.properties.limits.timestampPeriod; SV.maxbuf = p.properties.limits.maxStorageBufferRange; }
    }
    if (best < 0) return sv_bad("no Vulkan 1.3 device"); if (SV.soft && SV.maxbuf < 1u << 30) SV.maxbuf = 1u << 30;      /* o driver de software declara 128 MB, mas le alem disso; ele so serve para teste */
    SV.pd = pd[best]; SV.GetPhysicalDeviceMemoryProperties(SV.pd, &SV.mp); for (uint32_t i = 0; i < SV.mp.memoryHeapCount; i++) if (SV.mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT && SV.mp.memoryHeaps[i].size > SV.vram) SV.vram = SV.mp.memoryHeaps[i].size;
    VkQueueFamilyProperties qf[32]; n = 32; SV.GetPhysicalDeviceQueueFamilyProperties(SV.pd, &n, qf); SV.fam = 99; for (uint32_t i = n; i-- > 0;) if ((qf[i].queueFlags & 3) == 3 && qf[i].timestampValidBits) SV.fam = i; if (SV.fam == 99) return sv_bad("%s has no queue for drawing", SV.name);
    VkPhysicalDeviceVulkan13Features f3 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES}, h3; VkPhysicalDeviceVulkan12Features f2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES}, h2 = f2; VkPhysicalDeviceVulkan11Features f1 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES}, h1 = f1; VkPhysicalDeviceFeatures2 f0 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}, h0 = f0; h3 = f3; h0.pNext = &h1; h1.pNext = &h2; h2.pNext = &h3; f0.pNext = &f1; f1.pNext = &f2; f2.pNext = &f3; SV.GetPhysicalDeviceFeatures2(SV.pd, &h0);
#define SV_NEED(d, h, m) if (!(h).m) return sv_bad("%s lacks " #m, SV.name); (d).m = VK_TRUE
    SV_NEED(f0.features, h0.features, textureCompressionBC); SV_NEED(f0.features, h0.features, samplerAnisotropy); SV_NEED(f0.features, h0.features, multiDrawIndirect); SV_NEED(f1, h1, shaderDrawParameters); SV_NEED(f2, h2, runtimeDescriptorArray); SV_NEED(f2, h2, shaderSampledImageArrayNonUniformIndexing); SV_NEED(f2, h2, descriptorBindingPartiallyBound); SV_NEED(f2, h2, descriptorBindingSampledImageUpdateAfterBind); SV_NEED(f3, h3, dynamicRendering); f0.features.fragmentStoresAndAtomics = h0.features.fragmentStoresAndAtomics;
    const char *ext[] = {"VK_KHR_push_descriptor"}; const float pr = .3f; VkDeviceQueueCreateInfo qc = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qc.queueFamilyIndex = SV.fam; qc.queueCount = 1; qc.pQueuePriorities = &pr; VkDeviceCreateInfo dc = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f0}; dc.queueCreateInfoCount = 1; dc.pQueueCreateInfos = &qc; dc.enabledExtensionCount = 1; dc.ppEnabledExtensionNames = ext;
    const VkResult r = SV.CreateDevice(SV.pd, &dc, NULL, &SV.dev); if (r) return sv_bad("%s did not open (%d)", SV.name, r);
#define X(n) if (!(SV.n = (PFN_vk##n)SV.GetDeviceProcAddr(SV.dev, "vk" #n))) return sv_bad("the driver has no vk" #n);
    SV_FND(X)
#undef X
    if (!(SV.CmdPush = (PFN_vkCmdPushDescriptorSetKHR)SV.GetDeviceProcAddr(SV.dev, "vkCmdPushDescriptorSetKHR"))) return sv_bad("the driver has no push descriptors"); SV.GetDeviceQueue(SV.dev, SV.fam, 0, &SV.q);
    VkDescriptorSetLayoutBinding b[SV_NB + SV_NT]; memset(b, 0, sizeof b); for (int i = 0; i < SV_NB + SV_NT; i++) { b[i].binding = (uint32_t)i; b[i].descriptorCount = 1; b[i].stageFlags = VK_SHADER_STAGE_ALL; b[i].descriptorType = i < SV_NB ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; }
    VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; lc.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR; lc.bindingCount = SV_NB + SV_NT; lc.pBindings = b; if (SV.CreateDescriptorSetLayout(SV.dev, &lc, NULL, &SV.l0)) return sv_bad("descriptor layout 0 failed");
    VkDescriptorSetLayoutBinding tb = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SV_NTEX, VK_SHADER_STAGE_ALL, NULL}; const VkDescriptorBindingFlags bf = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT; VkDescriptorSetLayoutBindingFlagsCreateInfo fl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO, NULL, 1, &bf}; lc.pNext = &fl; lc.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT; lc.bindingCount = 1; lc.pBindings = &tb; if (SV.CreateDescriptorSetLayout(SV.dev, &lc, NULL, &SV.l1)) return sv_bad("descriptor layout 1 failed");
    const VkDescriptorSetLayout ls[2] = {SV.l0, SV.l1}; const VkPushConstantRange pc = {VK_SHADER_STAGE_ALL, 0, 128}; VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pi.setLayoutCount = 2; pi.pSetLayouts = ls; pi.pushConstantRangeCount = 1; pi.pPushConstantRanges = &pc; if (SV.CreatePipelineLayout(SV.dev, &pi, NULL, &SV.pl)) return sv_bad("pipeline layout failed");
    const VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SV_NTEX}; VkDescriptorPoolCreateInfo dp = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; dp.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT; dp.maxSets = 1; dp.poolSizeCount = 1; dp.pPoolSizes = &ps; if (SV.CreateDescriptorPool(SV.dev, &dp, NULL, &SV.dp)) return sv_bad("descriptor pool failed");
    VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, SV.dp, 1, &SV.l1}; if (SV.AllocateDescriptorSets(SV.dev, &da, &SV.tex)) return sv_bad("descriptor set failed");
    VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; sc.magFilter = sc.minFilter = VK_FILTER_LINEAR; sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; sc.maxLod = 16; sc.anisotropyEnable = VK_TRUE; sc.maxAnisotropy = 8; if (SV.CreateSampler(SV.dev, &sc, NULL, &SV.smp)) return sv_bad("sampler failed"); sc.anisotropyEnable = VK_FALSE; sc.magFilter = sc.minFilter = VK_FILTER_NEAREST; sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST; sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; if (SV.CreateSampler(SV.dev, &sc, NULL, &SV.smpc)) return sv_bad("sampler failed");
    VkCommandPoolCreateInfo cc = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, SV.fam}; if (SV.CreateCommandPool(SV.dev, &cc, NULL, &SV.cp)) return sv_bad("command pool failed"); VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, SV.cp, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}; if (SV.AllocateCommandBuffers(SV.dev, &ca, &SV.cb)) return sv_bad("command buffer failed");
    VkFenceCreateInfo fc = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkQueryPoolCreateInfo qi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO}; qi.queryType = VK_QUERY_TYPE_TIMESTAMP; qi.queryCount = SV_NTS; if (SV.CreateFence(SV.dev, &fc, NULL, &SV.fence) || SV.CreateQueryPool(SV.dev, &qi, NULL, &SV.qp)) return sv_bad("fence failed"); SV.up = sv_buf((size_t)48 << 20, 1); return SV.up.b != 0;
}
static void sv_close(void) {
    if (SV.dev) {
        if (SV.DeviceWaitIdle) SV.DeviceWaitIdle(SV.dev); sv_free(&SV.up); if (SV.qp) SV.DestroyQueryPool(SV.dev, SV.qp, NULL); if (SV.fence) SV.DestroyFence(SV.dev, SV.fence, NULL); if (SV.cp) SV.DestroyCommandPool(SV.dev, SV.cp, NULL); if (SV.smp) SV.DestroySampler(SV.dev, SV.smp, NULL); if (SV.smpc) SV.DestroySampler(SV.dev, SV.smpc, NULL);
        if (SV.dp) SV.DestroyDescriptorPool(SV.dev, SV.dp, NULL); if (SV.pl) SV.DestroyPipelineLayout(SV.dev, SV.pl, NULL); if (SV.l0) SV.DestroyDescriptorSetLayout(SV.dev, SV.l0, NULL); if (SV.l1) SV.DestroyDescriptorSetLayout(SV.dev, SV.l1, NULL); if (SV.DestroyDevice) SV.DestroyDevice(SV.dev, NULL);
    }
    if (SV.inst && SV.DestroyInstance) SV.DestroyInstance(SV.inst, NULL);
    if (SV.lib) dlclose(SV.lib);
    SV.dev = 0; SV.inst = 0; SV.lib = NULL;
}
