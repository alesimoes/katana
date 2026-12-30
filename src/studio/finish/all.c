/* ---------- studio/finish/all.c: qualquer modelo vira peca pronta para jogo com um comando so (docs/studio/finish.md) ----------
 * A malha de um gerador de foto para 3D vem pesada, desorganizada, sem escala e sem partes. Aqui: lugar e tamanho pela classe, limpeza, malha nova
 * se a original nao fecha, reducao, UV, texturas assadas da malha alta na baixa, niveis de distancia, colisao convexa, pivo e partes.
 * Usa studio_geo (malha) e studio_import (leitura, rodas, imagens). Modulo studio_finish. */
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "studio/finish/class.c"      /* classes: tamanho, direcao, pivo */
#include "studio/finish/prep.c"       /* o que se ve, limpeza, malha nova */
#include "studio/finish/photo.c"      /* a cor da foto de volta no objeto */
#include "studio/finish/bake.c"       /* texturas da alta na baixa */
#include "studio/finish/solid.c"      /* colisao: cascos convexos */
#include "studio/finish/cmd.c"        /* encadeamento, arquivos, comando */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
