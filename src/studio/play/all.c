/* ---------- studio/play/all.c: o que o jogo em C usa em comum: play.h e o recipiente .kpak (docs/studio/pack.md) ----------
 * Modulo plugavel: so depende da libc; sem o include dele em katana.c o resto compila. Sem comando, sem thread, sem nada aberto parado. */
#include "studio/play/play.h"
#ifndef _WIN32
#include "studio/play/pack.c"
#endif
