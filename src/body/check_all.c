/* ---------- body/check_all.c: katana body check, conferencia de personagens 3D (docs/body/check.md) ---------- */
#include "body/check_glb.c"           /* leitor de GLB: malhas no mundo, pesos, ossos */
#include "body/check_rig.c"           /* papel de cada osso, especie */
#include "body/check_mesh.c"          /* arvore de caixas, arestas, amostras */
#include "body/check_rules.c"         /* escala, chao, esqueleto, proporcoes, pesos, malha */
#include "body/check_shape.c"         /* pecas soltas, simetria, membros e roupa que atravessam */
#include "body/check_view.c"          /* prancha de imagens */
static int bck_selftest(const char *dir, const char *one);
#include "body/check_main.c"
#include "body/check_test.c"          /* corpos feitos por formula, bons e estragados de proposito */
