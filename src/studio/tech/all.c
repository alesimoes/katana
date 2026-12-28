/* ---------- studio/tech: as tecnicas da tabela do estudio que nao sao cabelo nem malha em pedacos (docs/studio/techniques.md) ----------
 * Referencia na CPU. Cada tecnica tem uma funcao tq_* pequena (para outras partes do estudio) e um comando (tq_main). Prefixos tq_/Tq/TQ_. */
#include "studio/tech/core.c"       /* vetores, sorteio, ruido, imagem */
#include "studio/tech/mesh.c"       /* malha, formas neutras, GLB */
#include "studio/tech/bvh.c"        /* raio e ponto mais proximo */
#include "studio/tech/layer.c"      /* A: sombreamento em camadas e o catalogo de materiais */
#include "studio/tech/fluid.c"      /* V: grade, fumaca e fogo simulados, nuvem */
#include "studio/tech/trace.c"      /* imagem de referencia */
#include "studio/tech/displace.c"   /* D: microrrelevo por deslocamento */
#include "studio/tech/cloth.c"      /* T simulado: tecido */
#include "studio/tech/splat.c"      /* G: manchas gaussianas */
#include "studio/tech/particle.c"   /* P: particulas */
#include "studio/tech/cmd.c"        /* katana studio-tech */
