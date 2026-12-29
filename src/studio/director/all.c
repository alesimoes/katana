/* ---------- studio/director/all.c: o projeto de jogo (docs/studio/director.md) ----------
 * Junta o que as outras ferramentas do estudio fazem: lugares, elenco, veiculos, itens e a historia (capitulos na linha do tempo, missoes com
 * objetivos, dependencias, dialogos e escolhas) ficam em arquivos pequenos na pasta do projeto; daqui saem o jogo (Godot, navegador ou Unreal) e o recurso de FiveM.
 *   store.c    arquivos do projeto, nomes, campos aceitos       story.c   conferencia da historia: referencias, ciclos, missoes alcancaveis
 *   ground.c   o chao de um lugar: colisao e onde da para andar  make.c    recursos pelas ferramentas que ja existem
 *   build.c    projeto -> dados do jogo                          fivem.c   recurso em Lua          cmd.c   katana studio project
 *   target.c   o jogo neutro e um exportador por motor: godot, web, unreal
 * Prefixos dr_/Dr/DR_. O que outro modulo precisa oferecer para entrar aqui esta em docs/studio/director.md, "Interfaces". */
#include <dirent.h>
#include "studio/director/store.c"
#include "studio/director/story.c"
#include "studio/director/ground.c"
#include "studio/director/make.c"
#include "studio/director/build.c"
#include "studio/director/target.c"
#include "studio/director/fivem.c"
#include "studio/director/cmd.c"
