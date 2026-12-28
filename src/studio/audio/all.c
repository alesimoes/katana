/* ---------- studio/audio/all.c: som do estudio de jogos (docs/studio/audio.md), na ordem em que as partes dependem ----------
 * Incluido por src/katana.c antes de studio/all.c e pelo teste isolado tools/studio/audiotest. Nao depende do resto do katana.
 * O katana compila com -ffast-math; aqui as contas precisam sair iguais em toda parte: mesmo pedido, mesmos bytes. */
#include "studio/api.h"
#include <setjmp.h>
#include <errno.h>
#include <stdarg.h>
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"      /* snd_make so tem quem chame quando a espinha esta presente; a conferencia tambem */
#include "core.c"       /* memoria, erros, filtros, osciladores, eventos, JSON */
#include "wav.c"        /* escrita e leitura */
#include "check.c"      /* conferencia por conta */
#include "sfx.c"        /* passos, batidas, objetos, interface */
#include "life.c"       /* animais, motores, ambientes */
#include "space.c"      /* reverberacao, posicao, nivel */
#include "music.c"      /* composicao, camadas, partitura */
#include "make.c"       /* o criador */
#pragma GCC diagnostic pop
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
#define ST_MAKER_AUDIO snd_make, SND_KINDS, \
    "sounds and music (.wav); \"type\" picks the variant and a wrong one lists them all; music has \"mood\" and \"layer\"", \
    "{\"kind\":\"sound_step\",\"type\":\"gravel\"}"
