/* ---------- modulo trellis: objetos 3D a partir de uma foto (TRELLIS.2, docs/trellis.md). Em construcao: so conversor e pecas ---------- */
#include "trellis/tlconvert.c"           /* katana trellis convert: checkpoints (safetensors) -> GGUF */
#include "trellis/tlflow.c"              /* transformador de fluxo (denso e esparso) e amostrador */
#include "trellis/tldino.c"              /* codificador de imagem (DINOv3 ViT) */
#include "trellis/tlflow_cu.c"           /* o codificador e o fluxo na placa (CUDA), com o fluxo residual residente */
#include "trellis/tlflow_vk.c"           /* o mesmo pelo Vulkan, para placas sem CUDA */
#include "trellis/tlvox.c"               /* convolucao 3D por tabela de vizinhos e decodificador da estrutura */
#include "trellis/tlshape_cu.c"          /* as convolucoes e o MLP dos decodificadores na placa (CUDA) */
#include "trellis/tlshape_vk.c"          /* o mesmo em Vulkan, para placa sem CUDA, e a escolha entre os dois */
#include "trellis/tlshape.c"             /* decodificador esparso (forma e material) e a malha */
#include "trellis/tlimage.c"             /* entrada da imagem: recorte por alfa ou fundo liso, Lanczos */
#include "trellis/tlgen.c"               /* as etapas do gerador com os pesos de verdade (por enquanto, a estrutura) */
#include "trellis/tltest.c"              /* katana trellis selftest e a entrada dos comandos */

static const ModCmd MOD_TRELLIS_CMDS[] = {
    {"trellis", trellis_main, "  katana trellis image|structure|convert|selftest   objetos 3D a partir de uma foto, em construcao (docs/trellis.md)\n"},
};
static const Module MOD_trellis = {
    .name = "trellis",
    .desc = "3D objects from one photo (TRELLIS.2); under construction: weight converter and verified parts only",
    .needs = "render",
    MOD_LIST(cmds, MOD_TRELLIS_CMDS),
    .data = "models/trellis2",
};
