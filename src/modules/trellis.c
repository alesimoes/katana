/* ---------- modulo trellis: objetos 3D a partir de uma foto (TRELLIS.2, docs/trellis.md). Em construcao: so conversor e pecas ---------- */
#include "trellis/tlconvert.c"           /* katana trellis convert: checkpoints (safetensors) -> GGUF */
#include "trellis/tlflow.c"              /* transformador de fluxo (denso e esparso) e amostrador, CPU */
#include "trellis/tldino.c"              /* codificador de imagem (DINOv3 ViT), CPU */
#include "trellis/tlvox.c"               /* convolucao 3D por tabela de vizinhos e decodificador da estrutura, CPU */
#include "trellis/tltest.c"              /* katana trellis selftest e a entrada dos comandos */

static const ModCmd MOD_TRELLIS_CMDS[] = {
    {"trellis", trellis_main, "  katana trellis convert|selftest   objetos 3D a partir de uma foto, em construcao (docs/trellis.md)\n"},
};
static const Module MOD_trellis = {
    .name = "trellis",
    .desc = "3D objects from one photo (TRELLIS.2); under construction: weight converter and verified parts only",
    .needs = "render",
    MOD_LIST(cmds, MOD_TRELLIS_CMDS),
    .data = "models/trellis2",
};
