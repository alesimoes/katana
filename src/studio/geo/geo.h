/* ---------- studio/geo/geo.h: API do nucleo de geometria (docs/studio/geometry.md) ----------
 * Metros, Y para cima, mao direita, triangulos anti-horarios vistos de fora. Tudo static, prefixo geo_/Geo.
 * Convencoes: funcao que cria devolve GeoMesh* (soltar com geo_free) ou NULL com o motivo em geo_err(); funcao que altera devolve
 * 1/0 do mesmo jeito. Nada imprime, nada sai do processo por entrada ruim; o mesmo pedido da sempre os mesmos bytes. */
#ifndef KATANA_GEO_H
#define KATANA_GEO_H
#include <stdint.h>
#include <stddef.h>
#define GEO_API static __attribute__((unused))

typedef struct { double x, y, z; } GV3;
typedef struct { double x, y; } GV2;
typedef struct { double m[12]; } GeoXf;             /* 3x4 por linhas: p' = R p + t, com t em m[3], m[7], m[11] */

/* Malha indexada. Vertice = posicao unica (topologia); atributo de superficie fica no CANTO (3 por triangulo), entao costura de UV
 * ou aresta viva nunca duplica posicao. O GLB duplica so na hora de gravar. */
typedef struct GeoMesh {
    int nv, nt, cv, ct;                             /* usados e capacidade */
    GV3 *p;                                         /* nv: posicao */
    int (*t)[3];                                    /* nt: indices */
    int *mat;                                       /* nt: material (0 se nao dito) */
    int *grp;                                       /* nt: grupo de suavizacao; -1 = decidido pelo angulo */
    float (*uv)[2];                                 /* 3*nt ou NULL; v cresce para baixo, como no glTF */
    float (*nr)[3];                                 /* 3*nt ou NULL */
    float (*tg)[4];                                 /* 3*nt ou NULL */
    float (*col)[4];                                /* nv ou NULL: cor linear do vertice */
    uint16_t (*jn)[4]; float (*wt)[4];              /* nv ou NULL: ossos e pesos */
} GeoMesh;
enum { GEO_UV = 1, GEO_NR = 2, GEO_TG = 4, GEO_COL = 8, GEO_SKIN = 16 };

GEO_API const char *geo_err(void);                  /* motivo da ultima falha nesta thread */

/* ---- malha (core.c) ---- */
GEO_API GeoMesh *geo_new(void);
GEO_API void geo_free(GeoMesh *m);
GEO_API GeoMesh *geo_copy(const GeoMesh *m);
GEO_API int geo_vert(GeoMesh *m, GV3 p);                               /* devolve o indice */
GEO_API int geo_tri(GeoMesh *m, int a, int b, int c, int mat);         /* devolve o indice */
GEO_API int geo_quad(GeoMesh *m, int a, int b, int c, int d, int mat); /* 2 triangulos; devolve o primeiro */
GEO_API void geo_attr(GeoMesh *m, int flags);                          /* cria (zerados) os atributos pedidos */
GEO_API void geo_drop(GeoMesh *m, int flags);
GEO_API void geo_append(GeoMesh *m, const GeoMesh *o, const GeoXf *xf);/* junta sem operacao booleana; xf pode ser NULL */
GEO_API GeoXf geo_xf_id(void);
GEO_API GeoXf geo_xf_mul(GeoXf a, GeoXf b);                            /* primeiro b, depois a */
GEO_API GeoXf geo_xf_trs(GV3 t, const double quat[4], GV3 s);          /* quat xyzw ou NULL */
GEO_API GeoXf geo_xf_axis(GV3 axis, double rad);
GEO_API void geo_transform(GeoMesh *m, GeoXf xf);                      /* espelho corrige a orientacao */
GEO_API void geo_bounds(const GeoMesh *m, GV3 *lo, GV3 *hi);
GEO_API int geo_weld(GeoMesh *m, double eps);                          /* funde posicoes a ate eps; devolve quantas sumiram */
GEO_API int geo_compact(GeoMesh *m);                                   /* tira vertices sem uso */
GEO_API void geo_flip(GeoMesh *m);
GEO_API double geo_volume(const GeoMesh *m);
GEO_API double geo_area(const GeoMesh *m);

typedef struct {
    int nv, nt, edges, components, euler;           /* euler = V - E + F, so vertices usados */
    int open_edges, nonmanifold_edges, nonmanifold_verts, flipped_edges;   /* arestas com 1 face; com >2; leques multiplos; mesmo sentido */
    int degenerate, duplicate, bad_index, nonfinite;
    int self_hits;                                  /* pares de triangulos que se cruzam; -1 se nao foi pedido */
    int closed;                                     /* 1 = variedade fechada e orientada */
    double volume, area;
} GeoCheck;
GEO_API GeoCheck geo_check(const GeoMesh *m, int self_hits);

/* meia-aresta: halfedge h = 3*t+k vai de t[k] a t[(k+1)%3]; opp[h] = oposta, -1 borda, -2 nao variedade. Soltar com free. */
GEO_API int *geo_opposites(const GeoMesh *m);

/* ---- poligonos, extrusao, varredura (poly.c) ---- */
typedef struct { int n; const GV2 *p; } GeoLoop;    /* contorno; o primeiro e o de fora, os outros sao furos; sentido livre */
GEO_API int geo_triangulate(const GeoLoop *loops, int nloops, int (**tri)[3], int *ntri);   /* indices na concatenacao dos contornos */
typedef struct { double depth, bevel; int bevel_steps, steps; double twist, scale; int cap_mat, side_mat; } GeoExtrude;   /* zeros = simples; scale 0 = 1 */
GEO_API GeoMesh *geo_extrude(const GeoLoop *loops, int nloops, const GeoExtrude *o);     /* contorno em XY, cresce em +Z a partir de 0 */
GEO_API GeoMesh *geo_lathe(const GV2 *prof, int n, int seg, double angle);               /* perfil (raio, altura) girado em Y; fecha no eixo; angle 0 = volta inteira */
GEO_API GeoMesh *geo_sweep(const GV2 *sec, int nsec, const GV3 *path, int npath, const double *scale, const double *twist, int closed);  /* secao por transporte paralelo */
GEO_API GeoMesh *geo_loft(const GV3 *rings, int nring, int per, int cap0, int cap1);     /* aneis com o mesmo numero de pontos */

/* ---- primitivas (prim.c): fechadas, com UV; em pe, centradas em X e Z e apoiadas em y=0, salvo as esferas/toro (centradas) ---- */
GEO_API GeoMesh *geo_box(double x, double y, double z, int div);
GEO_API GeoMesh *geo_round_box(double x, double y, double z, double r, int seg);
GEO_API GeoMesh *geo_plane(double x, double z, int nx, int nz);          /* aberta */
GEO_API GeoMesh *geo_sphere(double r, int seg, int rings);
GEO_API GeoMesh *geo_icosphere(double r, int level);
GEO_API GeoMesh *geo_cylinder(double r, double h, int seg);
GEO_API GeoMesh *geo_cone(double r0, double r1, double h, int seg);
GEO_API GeoMesh *geo_capsule(double r, double h, int seg);               /* h = altura total */
GEO_API GeoMesh *geo_torus(double R, double r, int seg, int sides);
GEO_API GeoMesh *geo_tube(double r_out, double r_in, double h, int seg);
GEO_API GeoMesh *geo_wedge(double x, double y, double z);
GEO_API GeoMesh *geo_stairs(double x, double y, double z, int steps);
GEO_API GeoMesh *geo_heightfield(const float *h, int nx, int nz, double x, double z, double base);   /* solido com fundo em base */

/* ---- BVH (bvh.c) ---- */
typedef struct GeoBvh GeoBvh;                        /* guarda copia das posicoes: a malha pode mudar depois */
typedef struct { double t, u, v; int tri; GV3 p; } GeoHit;   /* pesos (1-u-v, u, v) */
GEO_API GeoBvh *geo_bvh(const GeoMesh *m);
GEO_API void geo_bvh_free(GeoBvh *b);
GEO_API int geo_ray(const GeoBvh *b, GV3 o, GV3 d, double tmax, GeoHit *hit);       /* mais proximo; hit NULL = so se ha */
GEO_API double geo_nearest(const GeoBvh *b, GV3 q, double maxd, GeoHit *hit);       /* distancia; <0 se nada ate maxd (<=0 sem teto) */
GEO_API int geo_box_query(const GeoBvh *b, GV3 lo, GV3 hi, int *out, int cap);      /* devolve o total, mesmo acima de cap */
GEO_API double geo_winding(const GeoBvh *b, GV3 q);                                 /* ~1 dentro, ~0 fora; tolera malha aberta */
GEO_API double geo_signed_dist(const GeoBvh *b, GV3 q);                             /* negativo dentro */
GEO_API int geo_self_hits(const GeoMesh *m, int (*pairs)[2], int cap);

/* ---- booleanas exatas (boolean.c): entrada fechada (pode ter partes sobrepostas); a saida sempre fecha ---- */
typedef enum { GEO_UNION, GEO_DIFF, GEO_INTER, GEO_XOR } GeoOp;
GEO_API GeoMesh *geo_bool(const GeoMesh *a, const GeoMesh *b, GeoOp op);            /* material, UV, cor e pesos seguem a origem; normais saem */
GEO_API GeoMesh *geo_union_self(const GeoMesh *m);                                  /* funde partes sobrepostas da propria malha */

/* ---- subdivisao (subdiv.c) ---- */
GEO_API GeoMesh *geo_subdivide(const GeoMesh *m, int levels, int smooth, double crease_deg);   /* smooth 0 = so divide, 1 = Loop; crease <=0 = sem vinco */
typedef struct { int nv, nf; GV3 *p; int *off, *idx, *mat; } GeoPoly;               /* faces de n lados: idx[off[f]..off[f+1]) */
GEO_API void geo_poly_free(GeoPoly *p);
GEO_API GeoPoly *geo_quads(const GeoMesh *m, double max_deg);                       /* junta pares de triangulos em quadrilateros */
GEO_API GeoPoly *geo_catmull(const GeoPoly *p, int levels, double crease_deg);
GEO_API GeoMesh *geo_from_poly(const GeoPoly *p);

/* ---- remesh e campos (remesh.c) ---- */
GEO_API GeoMesh *geo_remesh(const GeoMesh *m, double edge, int iters, double feature_deg);     /* triangulos quase iguais; preserva quinas acima de feature_deg */
typedef double (*GeoField)(GV3 p, void *user);                                       /* <0 dentro */
GEO_API GeoMesh *geo_from_field(GeoField f, void *user, GV3 lo, GV3 hi, double cell);           /* superficie de nivel zero, sempre fechada */
GEO_API GeoMesh *geo_voxel(const GeoMesh *m, double cell, double offset);            /* refaz como solido fechado; aceita malha quebrada */

/* ---- simplificacao e niveis de detalhe (simplify.c) ---- */
typedef struct { int target; double max_err; int lock_border; double max_edge; } GeoSimplify;         /* target em triangulos; max_err e max_edge (aresta mais longa que pode nascer) em metros, 0 = sem teto */
GEO_API int geo_simplify(GeoMesh *m, const GeoSimplify *o, double *err);             /* 1 se chegou ao alvo; 0 = parou antes (malha segue valida) */
GEO_API int geo_lods(const GeoMesh *m, const double *ratio, int n, GeoMesh **out, double *err);

/* ---- UV, normais, tangentes (uv.c, normal.c) ---- */
typedef struct { double angle_deg, margin; int tex; } GeoUnwrap;                     /* 0 = padrao: 60 graus, 4 texels, 1024 */
typedef struct { int charts; double fill, stretch; } GeoUvInfo;                      /* fill = area usada do quadrado; stretch = medio L2 (1 = isometrico) */
GEO_API int geo_unwrap(GeoMesh *m, const GeoUnwrap *o, GeoUvInfo *info);              /* sem sobreposicao, dentro de [0,1] */
GEO_API int geo_uv_check(const GeoMesh *m, int *flipped, int *overlaps);             /* 1 se tudo certo */
GEO_API void geo_uv_box(GeoMesh *m, double metres_per_tile);                         /* projecao cubica para textura repetida */
GEO_API void geo_normals(GeoMesh *m, double crease_deg);                             /* <=0 = tudo suave; 180 = tudo suave; tipico 40 */
GEO_API int geo_tangents(GeoMesh *m);                                                /* precisa de UV e normais */

/* ---- reparo (repair.c) ---- */
typedef struct { int welded, degenerate, duplicate, flipped, split, tjunctions, holes, islands, resolved, revoxel; GeoCheck after; } GeoFix;
GEO_API int geo_repair(GeoMesh **m, double eps, int allow_voxel, GeoFix *r);         /* 1 se terminou fechada; eps 0 = automatico */
GEO_API int geo_fill_holes(GeoMesh *m, int max_edges);                               /* devolve quantos fechou; 0 = sem teto */
GEO_API int geo_orient(GeoMesh *m);                                                  /* sentido coerente e para fora; devolve quantos virou */
GEO_API int geo_split_nonmanifold(GeoMesh *m);                                       /* duplica posicoes ate cada vertice ser um leque so */

/* ---- cena e GLB (glb.c) ---- */
typedef struct { char *name; double t[3], q[4], s[3]; int parent, mesh, skin; char *extras; } GeoNode;          /* parent/mesh/skin -1 = nenhum; extras = texto JSON */
typedef struct { char name[64]; float base[4], metallic, roughness, emissive[3], normal_scale; int double_sided, alpha; float cutoff;
                 int tex_base, tex_mr, tex_normal, tex_occ, tex_emis; float coat, coat_rough, glow; char extras[160]; } GeoMat;      /* alpha 0 opaco 1 recorte 2 mistura; tex_* = imagem ou -1; coat: verniz; glow: forca da emissao, 0 = 1; extras: texto JSON curto */
typedef struct { uint8_t *data; size_t len; char mime[24]; } GeoImage;               /* PNG ou JPEG como no arquivo */
typedef struct { char *name; int nj; int *joint; float (*ibm)[16]; } GeoSkin;        /* joint = indice de no; ibm por colunas */
typedef struct { int node, path, step, nk; float *time, *val; } GeoChan;             /* path 0 posicao 1 rotacao 2 escala; val: 3 ou 4 por chave */
typedef struct { char *name; int nc; GeoChan *ch; } GeoAnim;
typedef struct {
    int nmesh, nnode, nmat, nimg, nskin, nanim;
    GeoMesh **mesh; char **mesh_name; GeoNode *node; GeoMat *mat; GeoImage *img; GeoSkin *skin; GeoAnim *anim;
} GeoScene;
GEO_API GeoScene *geo_scene(void);
GEO_API void geo_scene_free(GeoScene *s);
GEO_API int geo_scene_mesh(GeoScene *s, GeoMesh *m, const char *name);               /* toma posse da malha; devolve o indice */
GEO_API int geo_scene_node(GeoScene *s, const char *name, int parent, int mesh);     /* identidade; ajuste t, q, s depois */
GEO_API int geo_scene_mat(GeoScene *s, const char *name, const float rgba[4], float metallic, float roughness);
GEO_API int geo_scene_image(GeoScene *s, const void *data, size_t n, const char *mime);   /* copia os bytes */
GEO_API int geo_scene_skin(GeoScene *s, const char *name, const int *joint, const float (*ibm)[16], int nj);
GEO_API int geo_scene_anim(GeoScene *s, const char *name);
GEO_API int geo_anim_chan(GeoScene *s, int anim, int node, int path, int step, const float *time, const float *val, int nk);
GEO_API uint8_t *geo_glb_mem(const GeoScene *s, size_t *n);                          /* soltar com free */
GEO_API int geo_glb_save(const GeoScene *s, const char *path);
GEO_API GeoScene *geo_glb_parse(const uint8_t *d, size_t n);
GEO_API GeoScene *geo_glb_load(const char *path);
GEO_API GeoMesh *geo_flatten(const GeoScene *s);                                     /* tudo numa malha so, com as transformacoes dos nos */
#endif
