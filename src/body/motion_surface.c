/* ---------- body/motion_surface.c: materiais de superficie ----------
 * O atrito real pertence ao par de superficies; os motores guardam um valor por material e combinam os dois.
 * Os valores abaixo sao de projeto, na ordem de grandeza das tabelas de engenharia, pensados para a media
 * contra o material "sole" (sola de borracha); nao sao medidas. */
typedef enum { MO_AVG, MO_MIN, MO_MULT, MO_MAX, MO_GEO } MoMix;
typedef struct { const char *name; double mus, muk, rest, density; const char *step; } MoSurf;   /* step: som da passada */
static const MoSurf g_mo_surf[] = {
    /* nome        estatico dinam. restit. kg/m3   passada */
    {"default",    0.70, 0.60, 0.10, 1000, "generic"},
    {"concrete",   0.80, 0.65, 0.10, 2400, "hard"},
    {"asphalt",    0.85, 0.70, 0.10, 2300, "hard"},
    {"wood",       0.55, 0.40, 0.25,  650, "wood"},
    {"tile",       0.45, 0.35, 0.15, 2300, "hard"},
    {"wet_tile",   0.10, 0.05, 0.10, 2300, "wet"},
    {"metal",      0.40, 0.30, 0.30, 7850, "metal"},
    {"grass",      0.55, 0.45, 0.05, 1200, "soft"},
    {"dirt",       0.65, 0.55, 0.05, 1500, "soft"},
    {"mud",        0.30, 0.20, 0.00, 1700, "wet"},
    {"sand",       0.55, 0.50, 0.00, 1600, "soft"},
    {"gravel",     0.60, 0.50, 0.05, 1700, "loose"},
    {"snow",       0.25, 0.15, 0.00,  300, "soft"},
    {"ice",        0.03, 0.02, 0.05,  917, "hard"},
    {"rubber",     1.00, 0.85, 0.75, 1100, "soft"},
    {"carpet",     0.70, 0.60, 0.05,  200, "soft"},
    {"cloth",      0.50, 0.40, 0.05,  300, "soft"},
    {"flesh",      0.60, 0.50, 0.10, 1010, "soft"},
    {"sole",       0.90, 0.75, 0.10, 1100, "generic"},
};
#define MO_NSURF ((int)(sizeof g_mo_surf / sizeof g_mo_surf[0]))
static int mo_surf(const char *name) { for (int i = 0; i < MO_NSURF; i++) if (!strcmp(g_mo_surf[i].name, name)) return i; return -1; }
static double mo_mix(double a, double b, MoMix m) {
    return m == MO_MIN ? fmin(a, b) : m == MO_MULT ? a * b : m == MO_MAX ? fmax(a, b) : m == MO_GEO ? sqrt(a * b) : (a + b) / 2;
}
/* dois materiais com modos diferentes: vale o mais forte, max > multiply > min > average */
static MoMix mo_mix_pick(MoMix a, MoMix b) { return a > b ? a : b; }
/* rampa: aceleracao na descida de um corpo parado; 0 = o atrito estatico segura */
static double mo_slope_accel(double ang, double mus, double muk) { return tan(ang) <= mus ? 0 : MO_G * (sin(ang) - muk * cos(ang)); }
static double mo_stop_distance(double v, double muk) { return v * v / (2 * muk * MO_G); }
