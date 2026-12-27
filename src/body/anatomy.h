/* ---------- body/anatomy.h: o corpo em memoria, partilhado pelos modulos de src/body (docs/body/rig.md) ----------
 * Metros, quilogramas, Y para cima, personagem olhando para +Z, esquerda do personagem em +X.
 * Quem monta e an_build; quem consome (deform_*, motion_*, check_*) le esta estrutura ou o GLB, que leva os mesmos dados. */
#ifndef KATANA_BODY_ANATOMY_H
#define KATANA_BODY_ANATOMY_H
#include <stdint.h>

#define AN_MAXBONE 96
#define AN_MAXMUSC 128
#define AN_MAXMARK 64

enum { AN_HUMAN = 0, AN_DOG, AN_CAT, AN_HORSE, AN_BIRD, AN_NSPECIES };
/* origem de um numero: publicado, derivado por conta de numeros publicados, ou escolhido por nos (sem fonte) */
enum { AN_SRC_PUBLISHED = 0, AN_SRC_DERIVED, AN_SRC_CHOSEN };

typedef struct {                    /* pedido; 0 = usar o padrao da especie/variedade */
    int species;
    char breed[24];                 /* variedade: labrador, draft, pigeon...; vazio = padrao */
    double age;                     /* anos; animal: 0 = adulto */
    double female;                  /* 0 = homem, 1 = mulher; intermediario mistura */
    double height;                  /* m: estatura; quadrupede: cernelha; ave: 0 (usa a massa) */
    double mass;                    /* kg */
    double fat;                     /* fracao 0..1; <0 = estimar */
    double muscle;                  /* fator sobre o musculo previsto; 1 = medio */
    long max_tris;
    int no_mesh;                    /* so esqueleto, composicao e musculos */
} AnParams;

typedef struct {
    char name[24], role[20];        /* role: o mesmo nome de funcao em todas as especies (rig.md) */
    int parent;                     /* indice menor que o do filho; -1 = raiz */
    float head[3], tail[3];         /* mundo, pose de repouso */
    float rot[9];                   /* eixos locais no mundo, por coluna: X = flexao, Y = ao longo do osso, Z = X x Y */
    float lim[3][2];                /* graus a partir do repouso, [eixo X,Y,Z][min,max] */
    int lim_src;                    /* AN_SRC_* */
    float mass;                     /* kg do segmento que se move com o osso */
    float com[3];                   /* centro de massa no referencial do osso */
    float radius;                   /* raio medio da carne em volta do osso: capsula de colisao */
} AnBone;

typedef struct {
    char name[28];
    int b0, b1;                     /* osso de origem e de insercao */
    float p0[3], p1[3];             /* pontos no referencial desses ossos */
    float vol;                      /* m3 */
    float len;                      /* m, na pose de repouso */
    float belly;                    /* raio maximo do ventre, m */
    int src;                        /* AN_SRC_* do volume */
} AnMuscle;

typedef struct { char name[24]; int bone; float p[3]; float girth; } AnMark;      /* ponto de referencia (mundo) e perimetro medido na malha (0 = nao se aplica) */

typedef struct {
    int nv, nt;
    float *pos, *nrm, *uv;          /* 3, 3, 2 por vertice */
    uint8_t *col;                   /* RGBA, linear */
    uint16_t *joint; float *weight; /* 4 por vertice, peso em ordem decrescente, soma 1 */
    float *fat;                     /* gordura subcutanea sob o vertice, m */
    uint32_t *idx;                  /* 3 por triangulo, anti-horario por fora */
    uint8_t *part;                  /* por triangulo: 0 pele, 1 olho, 2 pena, 3 unha/casco/bico */
} AnMesh;

typedef struct {
    AnParams par;
    int nb; AnBone bone[AN_MAXBONE];
    int nm; AnMuscle musc[AN_MAXMUSC];
    int nk; AnMark mark[AN_MAXMARK];
    double mass, fat_kg, muscle_kg, other_kg, density;      /* density: kg/m3 do corpo inteiro */
    double height;
    AnMesh mesh;
} AnBody;

/* 1 = pronto; 0 = err explica. O corpo e grande: aloque com calloc, e solte com an_free. */
static int an_build(const AnParams *p, AnBody *b, char *err, size_t errcap);
static void an_free(AnBody *b);
static int an_bone(const AnBody *b, const char *name);      /* indice pelo nome, -1 se nao ha */
#endif
