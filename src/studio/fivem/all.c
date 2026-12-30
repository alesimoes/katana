/* ---------- studio/fivem: um .glb vira recurso de servidor FiveM (docs/studio/fivem.md) ----------
 * Tudo aqui dentro, sem programa externo: confere o modelo, grava os arquivos que o jogo carrega (.yft, .ydr, .ytd), o manifesto e os metas,
 * e le de volta o que gravou. Prefixos: fv_ comum, fr_/fi_ recipiente, ft_ texturas, fs_/fk_/fx_ malha e ossos, fh_ materiais, fd_/fdl_
 * desenho, fb_ colisao, fg_ peca inteira, fz_ o que faz caber, fvm_ arquivos de mapa, fvi_ interiores, fvc_ mapa de mundo aberto, sk_ malha com pele,
 * pv_ .ymt, pd_ pessoa e roupa. */
#include "studio/fivem/check.c"      /* o modelo contra os limites */
#include "studio/fivem/rsc.c"        /* recipiente: paginas, ponteiros, deflate */
#include "studio/fivem/tex.c"        /* compressao de texturas e .ytd */
#include "studio/fivem/src.c"        /* geometria, materiais e ossos do .glb */
#include "studio/fivem/bones.c"      /* os ossos da pessoa do jogo e o caminho dos nossos ate eles */
#include "studio/fivem/shade.c"      /* materiais do jogo */
#include "studio/fivem/drw.c"        /* malha e esqueleto */
#include "studio/fivem/bnd.c"        /* colisao */
#include "studio/fivem/frag.c"       /* .yft e .ydr */
#include "studio/fivem/fit.c"        /* texturas e malha que passam de 16 MB */
#include "studio/fivem/read.c"       /* leitor, conferencia, volta para .glb */
#include "studio/fivem/map.c"        /* .ytyp, .ymap e .ymf, nos dois sentidos */
#include "studio/fivem/meta.c"       /* fxmanifest.lua, os .meta e os scripts */
#include "studio/fivem/mlo.c"        /* interiores: corte em salas, vaos, portas, colisao, conferencia */
#include "studio/fivem/district.c"  /* mapa de mundo aberto: blocos, niveis de longe, texturas comuns */
#include "studio/fivem/skin.c"       /* malha com pele: juntas, pose, mudanca de corpo */
#include "studio/fivem/ymt.c"        /* a lista de pecas de uma pessoa (.ymt), nos dois sentidos */
#include "studio/fivem/slim.c"       /* pessoa e roupa no peso de um jogo, e as copias para longe */
#include "studio/fivem/yed.c"        /* capa, saia e cabelo que balancam: ossos a mais e o .yed */
#include "studio/fivem/ped.c"        /* pessoa, roupa, armadura e objetos presos: .ydd, .yft, metas, conferencia */
#include "studio/fivem/cmd.c"        /* katana studio fivem */
#include "studio/fivem/tool.c"       /* ferramenta StudioFivem */
