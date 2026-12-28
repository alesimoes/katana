/* ---------- studio/gpu: o renderizador do estudio (docs/studio/renderer.md) ----------
 * Cabelo em curvas com massa interna de triangulos, malhas em clusters, pele, sombras. A camada Vulkan (vk.c) segue o padrao de
 * vk/kvk.h e e outra: tem imagens e triangulos, e vive em processo proprio. Prefixos sg_/Sg. Usa studio/view (vetores e GLB). */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#include "studio/gpu/groom.c"      /* penteado: estilos, guias, fios, arquivo */
#include "studio/gpu/fiber.c"      /* luz no fio, densidade, mapas de opacidade */
#include "studio/gpu/mass.c"       /* massa interna */
#include "studio/gpu/mat.c"        /* classe de material por parte e tecnica que a desenha */
#include "studio/gpu/char.c"       /* personagem de fora, sem o cabelo em malha */
#include "studio/gpu/surf.c"       /* luz nas superficies: pele, olho, resto */
#include "studio/gpu/ref.c"        /* desenho de referencia na CPU */
#include "studio/gpu/sim.c"        /* movimento das guias */
#include "studio/gpu/vk.c"         /* camada Vulkan */
#include "studio/gpu/hair.c"       /* cabelo na placa */
#include "studio/gpu/tex.c"        /* texturas comprimidas, sob demanda */
#include "studio/gpu/mesh.c"       /* clusters e niveis de detalhe */
#include "studio/gpu/cmd.c"        /* katana studio draw */
#pragma GCC diagnostic pop
