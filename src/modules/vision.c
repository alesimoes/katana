/* ---------- modulo vision: imagens na conversa (docs/vision.md). Os decodificadores e o codificador (src/vision/) sao biblioteca do nucleo: o PDF, os jogos e o
 * render tambem usam; o que liga e desliga e a entrada de imagem (vis_ready) ---------- */
#include "app/visiontest.c"            /* katana vision: cabecalho, custo, etapas para o oraculo, fuzz dos decodificadores */

static const ModCmd MOD_VISION_CMDS[] = {
    {"vision", vision_main, "  katana vision info|stages|bench|fuzz ...   codificador de imagem: cabecalho, etapas, custo, teste dos decodificadores\n"},
};
static const Module MOD_vision = {
    .name = "vision",
    .desc = "images in the conversation: the model sees pictures, when there is a projector file next to it",
    MOD_LIST(cmds, MOD_VISION_CMDS),
    .data = "models/*mmproj*.gguf, ~/.katana/cache/img-*.bin",
    .close = vis_close,
};
