/* ---------- studio/play/play.h: o unico cabecalho comum a sim, draw, see, bot, actor e pack (docs/studio/pack.md) ----------
 * CONGELADO em 2026-12-27 (tarefa T0 de docs/studio.md). Quem precisa mudar algo aqui: muda PL_FORMAT, docs/studio/pack.md e todos os
 * leitores no mesmo commit, feito por quem junta as partes, nunca pelo autor de uma parte. Secao nova no pacote nao e mudanca de formato:
 * quem nao a conhece a ignora.
 *
 * Convencoes: metros, Y para cima, mao direita, triangulo anti-horario visto de fora, a frente de uma peca e +Z. Quaternio x, y, z, w.
 * Posicao na simulacao e no mundo em inteiros: 1 m = PL_UNIT; quaternio em inteiros: 1 = PL_ONE. Tudo little-endian. Sem dependencias
 * do resto do katana: o jogador que acompanha um jogo e compilado so com estas partes. */
#ifndef KATANA_PLAY_H
#define KATANA_PLAY_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define PL_API static __attribute__((unused))
#define PL_FORMAT 1u
#define PL_UNIT   8192            /* unidades por metro, a mesma das mecanicas (docs/studio/gameplay.md) */
#define PL_ONE    (1 << 30)       /* 1,0 de um componente de quaternio */
#define PL_HZ     60              /* passos por segundo */
#define PL_NONE   0xFFFFFFFFu     /* indice ausente */

/* ======== pacote (.kpak): cabecalho, tabela de secoes, secoes ======== */
#define PL_TAG(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)
#define PL_MAGIC   PL_TAG('K', 'P', 'A', 'K')
#define PL_ALIGN   256u           /* toda secao comeca num multiplo disto, com zeros no meio */
#define PL_MAX_SEC 64u
typedef struct { uint32_t magic, format, nsec, reserved; uint64_t bytes, hash; } PlHead;            /* bytes: arquivo inteiro; hash: pl_hash64 da tabela de secoes */
typedef struct { uint32_t tag, stride; uint64_t off, count, hash; } PlSec;                          /* tamanho = stride * count; hash: pl_hash64 dos bytes da secao */

/* nomes: deslocamento em STRS (UTF-8 terminado em zero; 0 = nome vazio) */
typedef struct {                  /* MESH: uma peca; as partes de todos os niveis ficam juntas em PART, do nivel 0 em diante */
    uint32_t name, part0, npart, nlod;
    float lo[3], hi[3];           /* caixa em repouso */
    uint32_t skel, reserved;      /* SKEL ou PL_NONE */
} PlMesh;
typedef struct {                  /* PART: um material num nivel de detalhe */
    uint32_t lod, mat, clus0, nclus;
    float err;                    /* erro geometrico do nivel, em metros; 0 no nivel 0 */
    uint32_t reserved[3];
} PlPart;
typedef struct {                  /* CLUS: ate 128 triangulos e 256 vertices, seguidos em VERT (e SKIN) e em TRIS */
    uint32_t vert0, tri0; uint16_t nvert, ntri; uint32_t skin0;      /* tri0 em triangulos; skin0 em SKIN ou PL_NONE */
    float ball[4];                /* centro e raio, em repouso */
    float cone[4];                /* eixo e corte: invisivel se dot(normalize(centro - olho), eixo) >= corte; corte 2 = nunca descartar */
    float err, up_err, up_ball[4];/* corte continuo de detalhe: desenha se err serve e up_err nao serve. Sem hierarquia: up_err = PL_ERR_TOP, up_ball = ball */
    uint32_t group, reserved;     /* grupo de simplificacao ou PL_NONE */
} PlCluster;
#define PL_ERR_TOP 1e30f
#define PL_CLUS_TRI 128
#define PL_CLUS_VERT 256
typedef struct {                  /* VERT, 32 bytes */
    float pos[3]; int16_t nrm[2]; /* normal octaedrica, snorm16 */
    int16_t tan[2];               /* tangente octaedrica; o bit mais baixo de tan[1] e o sinal da bitangente (1 = negativo) */
    float uv[2]; uint8_t col[4];  /* cor linear do vertice; 255 = 1 */
} PlVert;
typedef struct { uint16_t joint[4], weight[4]; } PlSkin;      /* SKIN: indice de junta na propria SKEL; pesos somam 65535 */
/* TRIS: 3 bytes por triangulo, indices dentro do cluster (stride 3) */

enum { PL_OPAQUE, PL_MASK, PL_BLEND };
enum { PL_MAT_DOUBLE = 1, PL_MAT_UNLIT = 2 };
typedef struct {                  /* MATL: metal e rugosidade, como no glTF */
    uint32_t name, alpha, flags;  /* alpha: PL_OPAQUE.. */
    uint32_t tex_base, tex_normal, tex_orm, tex_emissive;      /* TEXT ou PL_NONE; orm: oclusao, rugosidade, metal em R, G, B */
    float base[4], emissive[3], metal, rough, normal_scale, occlusion, cutoff, clearcoat, clearcoat_rough, specular;
    float uv[6];                  /* u' = uv0 u + uv1 v + uv2;  v' = uv3 u + uv4 v + uv5 */
    uint32_t reserved[4];
} PlMat;
enum { PL_RGBA8 = 1, PL_BC7 = 2, PL_BC5 = 3 };                /* BC5: x e y da normal, z refeito */
enum { PL_REPEAT, PL_CLAMP, PL_MIRROR };
typedef struct {                  /* TEXT: imagem distinta, uma vez so no pacote */
    uint32_t name, format; uint16_t w, h; uint8_t nmip, srgb, wrap_u, wrap_v;
    uint64_t off, bytes;          /* em TDAT; do menor nivel para o maior, sem espaco entre eles: carregar o comeco ja da uma imagem */
    uint64_t source;              /* pl_hash64 dos pontos RGBA8 de origem: a chave que junta imagens iguais */
} PlTex;
/* bytes do nivel l, 0 = o maior */
static inline uint64_t pl_mip_bytes(const PlTex *t, int l) {
    const uint64_t w = t->w >> l ? t->w >> l : 1, h = t->h >> l ? t->h >> l : 1; return t->format == PL_RGBA8 ? w * h * 4 : (w + 3) / 4 * ((h + 3) / 4) * 16;
}
/* TDAT: bytes das texturas (stride 1); cada textura comeca num multiplo de 16 */

typedef struct { uint32_t name, joint0, njoint, reserved; } PlSkel;                                  /* SKEL */
typedef struct { uint32_t name, parent; float t[3], q[4], s[3], bind[12]; } PlJoint;                 /* JONT: pai antes do filho, indice na SKEL; bind: inversa de repouso, 3x4 por linhas */
typedef struct { uint32_t name, skel, key0, nframe; float rate; uint32_t loop; } PlClip;             /* CLIP: quadros iguais no tempo; duracao = (nframe - 1) / rate */
typedef struct { float t[3], s[3]; int16_t q[4]; } PlKey;                                            /* CKEY: quadro * njoint + junta; q em snorm16 */

enum { PL_BOX, PL_BALL, PL_CAPSULE, PL_TRIMESH };
typedef struct {                  /* COLL: em unidades inteiras e nos eixos da instancia, com a escala dela ja aplicada */
    uint32_t shape, inst;         /* os colisores estao em ordem de instancia */
    int32_t c[3], h[3];           /* centro e meia caixa; PL_BALL: h[0] = raio; PL_CAPSULE: em pe, h[0] = raio, h[1] = meia altura total */
    uint32_t tri0, ntri, flags, reserved;      /* PL_TRIMESH: em CTRI; c e h sao a caixa que envolve */
} PlColl;
enum { PL_COLL_STAIR = 1, PL_COLL_WATER = 2, PL_COLL_TRIGGER = 4 };
typedef struct { int32_t v[3][3]; } PlCTri;                   /* CTRI: relativo a origem da instancia, nos eixos dela */

enum { PL_FIXED, PL_ACTOR };
enum { PL_INST_HIDDEN = 1, PL_INST_NO_SHADOW = 2, PL_INST_PLAYER = 4 };
typedef struct {                  /* INST: o que esta no mundo. O numero dela + 1 e o valor em ids (pl_draw) */
    uint32_t name, mesh, kind, flags;          /* kind PL_ACTOR: a pose vem do estado, por PlActor.inst */
    int32_t pos[3], rot[4]; float scale[3];
    uint32_t clip, coll0, ncoll, rule;         /* CLIP inicial ou PL_NONE; colisores; rule: nome da coisa em RULE (STRS) */
} PlInst;
enum { PL_MARK_START, PL_MARK_GOAL, PL_MARK_PLACE };
typedef struct { uint32_t name, kind; int32_t pos[3], radius; int32_t yaw; uint32_t reserved; } PlMark;   /* MARK: lugares com nome; yaw em 1/65536 de volta */
typedef struct { uint32_t kind; float pos[3], dir[3], color[3], range, inner, outer; uint32_t inst; } PlLight;   /* LGHT: 0 ponto, 1 cone; cor linear em candela; angulos em radianos; inst ou PL_NONE */
typedef struct {                  /* WRLD: exatamente um */
    float sun_dir[3], sun[3], sky[3], ground[3];      /* sun_dir: do sol para o chao; sun em lux/1000 linear */
    int32_t lo[3], hi[3], gravity;             /* caixa do mundo; gravidade em unidades/s2 (positiva = para baixo) */
    uint32_t reserved[3];
} PlWorld;
/* RULE: JSON das regras em UTF-8 (stride 1), das tarefas T4 e T10; ausente = so andar */

#define PL_SECTIONS(X) \
    X('M','E','S','H', PlMesh, mesh) X('P','A','R','T', PlPart, part) X('C','L','U','S', PlCluster, clus) X('V','E','R','T', PlVert, vert) \
    X('S','K','I','N', PlSkin, skin) X('T','R','I','S', PlTri8, tris) X('M','A','T','L', PlMat, mat)      X('T','E','X','T', PlTex, tex) \
    X('T','D','A','T', uint8_t, tdat) X('S','K','E','L', PlSkel, skel) X('J','O','N','T', PlJoint, joint) X('C','L','I','P', PlClip, clip) \
    X('C','K','E','Y', PlKey, ckey)  X('C','O','L','L', PlColl, coll) X('C','T','R','I', PlCTri, ctri)    X('I','N','S','T', PlInst, inst) \
    X('M','A','R','K', PlMark, mark) X('L','G','H','T', PlLight, light) X('W','R','L','D', PlWorld, world) X('R','U','L','E', char, rule) \
    X('S','T','R','S', char, strs)
typedef struct { uint8_t v[3]; } PlTri8;
typedef struct PlPack {           /* arquivo mapeado, so leitura: ponteiros para dentro dele e quantos ha de cada */
    const uint8_t *base; size_t bytes; uint64_t hash;      /* hash: PlHead.hash, que identifica o conteudo inteiro */
#define PL_X(a, b, c, d, T, f) const T *f; uint32_t n_##f;
    PL_SECTIONS(PL_X)
#undef PL_X
} PlPack;

_Static_assert(sizeof(PlHead) == 32 && sizeof(PlSec) == 32 && sizeof(PlMesh) == 48 && sizeof(PlPart) == 32 && sizeof(PlCluster) == 80, "play.h: formato congelado");
_Static_assert(sizeof(PlVert) == 32 && sizeof(PlSkin) == 16 && sizeof(PlTri8) == 3 && sizeof(PlMat) == 128 && sizeof(PlTex) == 40, "play.h: formato congelado");
_Static_assert(sizeof(PlSkel) == 16 && sizeof(PlJoint) == 96 && sizeof(PlClip) == 24 && sizeof(PlKey) == 32 && sizeof(PlColl) == 48, "play.h: formato congelado");
_Static_assert(sizeof(PlCTri) == 36 && sizeof(PlInst) == 72 && sizeof(PlMark) == 32 && sizeof(PlLight) == 56 && sizeof(PlWorld) == 88, "play.h: formato congelado");

/* ======== estado: um bloco sem ponteiros ======== */
typedef struct {                  /* o que se ve de quem se mexe; o resto do ator fica na area das regras */
    uint32_t inst, flags;         /* INST do pacote; PL_ACT_* */
    int32_t pos[3], rot[4], vel[3];                /* vel em unidades/s */
    uint32_t clip[2]; int32_t frame[2];            /* CLIP ou PL_NONE; quadro em 1/65536 */
    int32_t mix, reserved;                         /* 0 = so clip[0]; 65536 = so clip[1] */
} PlActor;
enum { PL_ACT_HIDDEN = 1, PL_ACT_DEAD = 2, PL_ACT_JUMPED = 4 };      /* JUMPED: mudou de lugar de uma vez, nao interpolar */
enum { PL_PLAYING, PL_WON, PL_LOST };
typedef struct PlState {          /* cabecalho do bloco; copiar = memcpy de bytes, comparar = pl_hash. Espacos sem uso valem zero */
    uint32_t format, bytes; uint64_t pack, step, rng;      /* pack: PlPack.hash de onde nasceu */
    uint32_t actor_off, nactor, rule_off, rule_bytes;      /* deslocamentos a partir do comeco do bloco; a area das regras e so de sim */
    uint32_t player, verdict; int32_t look[2];             /* indice do ator do jogador; PL_PLAYING..; camera: volta e inclinacao em 1/65536 de volta */
} PlState;
_Static_assert(sizeof(PlActor) == 72 && sizeof(PlState) == 64, "play.h: formato congelado");
static inline const PlActor *pl_actors(const PlState *s) { return (const PlActor *)((const uint8_t *)s + s->actor_off); }

enum { PL_KEY_JUMP = 1, PL_KEY_RUN = 2, PL_KEY_CROUCH = 4, PL_KEY_USE = 8, PL_KEY_ATTACK = 16, PL_KEY_AIM = 32, PL_KEY_NEXT = 64, PL_KEY_PREV = 128 };
typedef struct { uint32_t keys; int16_t look[2], move[2]; } PlInput;      /* look: quanto virar neste passo, em 1/65536 de volta (direita, cima); move: -32767..32767 (direita, frente) */
_Static_assert(sizeof(PlInput) == 12, "play.h: formato congelado");      /* uma partida gravada e um vetor de PlInput */

/* ======== funcoes ======== */
/* pack.c. abrir confere cabecalho, tabela e todo indice de uma secao para outra; 0 e o motivo em err se algo nao serve */
PL_API PlPack *pl_pack_open(const char *path, char *err, size_t n);
PL_API int     pl_pack_verify(const PlPack *, char *err, size_t n);       /* confere tambem o hash de cada secao; le o arquivo inteiro */
PL_API void    pl_pack_close(PlPack *);
/* As de baixo sao de outras partes. Aqui esta o TIPO de cada funcao; quem a escreve ou a chama antes de ela aparecer poe a linha
 *     PL_API PlStepFn pl_step;
 * e o compilador recusa uma assinatura diferente da congelada. */
/* sim (T4): pl_state_size, pl_state_init, pl_step, pl_hash */
typedef size_t   PlStateSizeFn(const PlPack *);                           /* bytes que pl_state_init precisa; quem chama aloca, alinhado a 16 */
typedef int      PlStateInitFn(const PlPack *, uint64_t seed, PlState *);
typedef void     PlStepFn(const PlPack *, PlState *, const PlInput *);    /* 1/60 s; sem relogio, sem alocar, sem ler nem gravar */
typedef uint64_t PlHashFn(const PlState *);
/* draw: pl_draw (T3 na placa; na CPU sobre o modulo view). As partes de sim e draw definem PL_HAS_SIM e PL_HAS_DRAW no fim do all.c delas */
enum { PL_VIEW_NO_SHADOW = 1, PL_VIEW_NO_SKY = 2, PL_VIEW_CPU = 4 };
typedef struct { float eye[3], quat[4], fov; int w, h; uint32_t flags; } PlView;      /* a camera olha para -Z dela; fov vertical em radianos */
/* mostra a mistura de a (t = 0) e b (t = 1). rgba: sRGB, linha de cima primeiro; ids: instancia + 1, 0 = nada; depth: metros ao longo do
 * olhar, 0 = nada. Cada saida pode ser NULL. 1 = desenhou */
typedef int PlDrawFn(const PlPack *, const PlState *a, const PlState *b, float t, const PlView *, uint8_t *rgba, uint32_t *ids, float *depth);

/* o hash unico do estudio: 8 bytes por vez, igual em toda maquina little-endian */
static inline uint64_t pl_hash64(const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data; uint64_t h = 0x9E3779B97F4A7C15ull ^ (uint64_t)n * 0xFF51AFD7ED558CCDull, w;
    for (; n >= 8; p += 8, n -= 8) { memcpy(&w, p, 8); h = (h ^ w) * 0xC4CEB9FE1A85EC53ull; h ^= h >> 32; }
    w = 0; if (n) memcpy(&w, p, n);
    h = (h ^ w) * 0xC4CEB9FE1A85EC53ull; h ^= h >> 29; h *= 0xBF58476D1CE4E5B9ull;
    return h ^ h >> 32;
}
#endif
