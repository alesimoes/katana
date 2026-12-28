/* ---------- modulo render: imagens: Stable Diffusion, FLUX.2 e Krea 2 (docs/render.md) ---------- */
#include "tools/render.c"                /* Render: katana render generate como ferramenta do agente */
#include "render/sdconvert.c"           /* katana render convert: pesos do Stable Diffusion 1.5 -> GGUF (docs/render.md) */
#include "render/sdgguf.c"              /* render: leitor de GGUF (tensores por nome, sem copiar) */
#include "render/sdops.c"               /* render: convolucao, norma por grupos, SiLU, ampliacao (CPU, NHWC) */
#include "render/sdclip.c"              /* render: tokenizador e codificador de texto CLIP */
#include "render/sdunet.c"              /* render: UNet e ControlNet (CPU) */
#include "render/sdvae.c"               /* render: VAE, codificador e decodificador (CPU) */
#include "render/sdmask.c"              /* render: mascara de inpaint e tela de outpaint (katana render mask) */
#include "render/sdgen.c"               /* render: amostrador, PNG, bordas e o comando katana render generate */
#include "render/sdbrief.c"             /* render: o briefing e o prompt, sem reescrita nem corte; conta tokens e recusa o que passa do limite (katana render brief) */
#include "render/sdlogo.c"               /* render: logo (PNG com alfa) composto no render gerado (katana render logo) */
#include "render/fxconvert_text.c"      /* render: conversor do codificador de texto do FLUX.2 klein (katana render flux-convert-text) */
#include "render/fxtext.c"              /* render: texto do FLUX.2 klein, Qwen3-4B camadas 9/18/27 (katana render flux-text) */
#include "render/sdspec.c"              /* render: pedido -> especificacao de imagem -> prompt do Stable Diffusion (katana render spec) */
#include "render/sdtest.c"              /* katana render selftest: as operacoes contra os tensores de referencia */
#include "render/sdvk.c"               /* render: Stable Diffusion 1.5 na GPU (Vulkan): arena, kernels GLSL */
#include "render/sdcu.c"               /* render: Stable Diffusion 1.5 na GPU (CUDA): UNet, ControlNet, VAE */
#include "render/fxconvert_vae.c"        /* render: VAE do FLUX.2 klein, conversor (katana render flux-vae convert) */
#include "render/fxvk.c"              /* render: FLUX.2 na GPU (Vulkan): produtos Q4_K/Q5_K, blocos do transformador */
#include "render/fxvaegpu.c"        /* render: VAE do FLUX.2 na GPU (Vulkan): convolucao, GroupNorm */
#include "render/fxvae.c"                /* render: VAE do FLUX.2 klein na CPU (katana render flux-vae selftest) */
#include "render/fxdit.c"              /* render: transformador do FLUX.2 klein (katana render flux-dit) */
#include "render/krdit.c"              /* render: transformador do Krea 2 Turbo, ida na CPU (katana render krea-dit) */
#include "render/krvae.c"              /* render: VAE do Krea 2, conversor e decodificador na CPU (katana render krea-vae) */
#include "render/fxlora.c"             /* render: adaptadores LoRA do transformador do FLUX.2 klein (.fxlora) */
#include "render/fxback.c"             /* render: volta (gradientes) das pecas do transformador, para o treino de LoRA */
#include "render/fxblocks.c"           /* render: ida guardada e volta dos blocos do FLUX.2 klein, passo de treino */
#include "render/fxgen.c"              /* render: FLUX.2 klein completo, amostrador e referencias (katana render generate --engine flux) */
#include "render/krgen.c"              /* render: Krea 2 completo, texto, amostrador e testes (katana render generate --engine krea) */
#include "render/fxgrad.c"             /* render: testes de gradiente do treino (katana render flux-train selftest-grad) */
#include "render/fxtrain.c"            /* render: treino de LoRA do FLUX.2 klein (katana flux-train) */

/* treino de LoRA do FLUX.2 klein: o mesmo que `katana render flux-train ...` (argv[-1] e o proprio nome do comando) */
static int flux_train_cmd(int argc, char **argv) { return render_main(argc + 1, argv - 1); }
/* nota de capacidade: so com os modelos de imagem na maquina */
static size_t mod_render_prompt(char *out, size_t cap) {
    const int st = render_have(0), fx = render_have(1);
    if (!st && !fx) return 0;
    return (size_t)snprintf(out, cap,
        "- This machine can generate images (Render tool). Engines: %s%s%s. A follow-up about a picture already made (darker, same character, the final version): Render with from=\"last\" and the whole new prompt.\n",
        st ? "stable = fast preview (about 25 s for 768x448 on the CPU)" : "", st && fx ? "; " : "", fx ? "flux = final quality (GPU if free)" : "");
}
static const CtTool MOD_RENDER_TOOLS[] = {
    {"Render", ct_render, 0, CT_RENDER_DESC, CT_RENDER_PROPS, CT_RENDER_REQ, 0, "request,brief"},
};
static const ModCmd MOD_RENDER_CMDS[] = {
    {"render", render_main, "  katana render generate|...   gera e edita imagens (katana render sem argumentos mostra os subcomandos)\n"},
    {"flux-train", flux_train_cmd, NULL},
};
static const Module MOD_render = {
    .name = "render",
    .desc = "image generation and editing (Stable Diffusion, FLUX.2, Krea 2)",
    MOD_LIST(tools, MOD_RENDER_TOOLS),
    MOD_LIST(cmds, MOD_RENDER_CMDS),
    .data = "models/render, models/flux2klein, models/krea2",
    .prompt = mod_render_prompt,
};
