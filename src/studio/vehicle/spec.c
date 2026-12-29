/* ---------- studio/vehicle/spec.c: o pedido vira medidas (docs/studio/vehicle.md) ----------
 * +Z frente, +Y cima, +X lado esquerdo (o do motorista), origem no chao, no meio do comprimento. Metros. */
enum { VM_PAINT, VM_JAMB, VM_TRIM, VM_GLOSS, VM_GLASS, VM_TINT, VM_CHROME, VM_RIM, VM_RUBBER, VM_LENS, VM_LED, VM_REDLENS, VM_RED, VM_AMBER, VM_DISC, VM_CALIPER, VM_SEAT, VM_CARPET, VM_DARK, VM_MIRROR, VM_PLATE, VM_SCREEN, VM_INSERT, VM_STITCH, VM_BELT, VM_LINER, VM_ALU, VM_MARK, VM_YELLOW, VM_N };
enum { VB_SEDAN, VB_HATCH, VB_SPORT, VB_PICKUP, VB_WEDGE };
static const char *const VB_NAME[] = {"sedan", "hatch", "sport", "pickup", "wedge"};
typedef struct {
    int body, doors, seats, spokes, twin, flare; char name[48];
    double L, W, H, wb, zc, R, tw, clear, rim;      /* comprimento, largura, altura, entre-eixos, centro dos eixos em z, raio e largura do pneu, vao livre, raio do aro */
    double hood, belt, beltr, deck, cowl, rooff, roofr, glassr, crown;      /* alturas: ponta do capo, linha de cintura na frente e atras, tampa de tras; z: base do para-brisa, teto na frente e atras, base do vidro de tras */
    double wroof, corner, crease, tint;
    float paint[3], paint2[3], rimc[3], calc[3], trimc[3], seatc[3], flame[3][3]; double metallic, flake, coat, coat_rough, rough; int decal, tex; char decal_name[16]; double decal_len; uint32_t seed; int lights;
} VhSpec;
enum { VD_NONE, VD_FLAMES, VD_STRIPES, VD_TWOTONE };
static const char *const VD_NAME[] = {"none", "flames", "stripes", "two_tone"};

static void vh_c3(float *o, double r, double g, double b) { o[0] = (float)r; o[1] = (float)g; o[2] = (float)b; }
static VhSpec vh_default(int body) {
    VhSpec s; memset(&s, 0, sizeof s); s.body = body; s.doors = 4; s.seats = 5; s.spokes = 5; s.twin = 1; s.seed = 1; s.tex = 4096; s.lights = 1; s.coat = 1; s.coat_rough = .03; s.rough = .38; s.metallic = .85; s.flake = .5; s.tint = .45; s.decal_len = .82;
    vh_c3(s.paint, .030, .075, .20); vh_c3(s.paint2, .55, .56, .58); vh_c3(s.rimc, .42, .43, .45); vh_c3(s.calc, .45, .02, .015); vh_c3(s.trimc, .018, .018, .019); vh_c3(s.seatc, .035, .032, .030); vh_c3(s.flame[0], 1.0, .44, .012); vh_c3(s.flame[1], 1.0, .115, .003); vh_c3(s.flame[2], .28, .008, .012);
    switch (body) {
    case VB_WEDGE: s.L = 5.62; s.W = 2.00; s.H = 1.80; s.wb = 3.60; s.zc = .06; s.R = .445; s.tw = .295; s.rim = .262; s.clear = .40; s.hood = 1.035; s.belt = 1.185; s.beltr = 1.27; s.deck = 1.36; s.cowl = 1.56; s.rooff = .26; s.crease = .007; vh_c3(s.seatc, .17, .17, .175); s.spokes = 7; s.twin = 0; s.flare = 1; s.metallic = .6; s.tint = .82; vh_c3(s.paint, .006, .006, .007); vh_c3(s.rimc, .050, .051, .054); break;
    case VB_PICKUP: s.L = 5.55; s.W = 1.98; s.H = 1.90; s.wb = 3.45; s.zc = .16; s.R = .405; s.tw = .265; s.rim = .235; s.clear = .34; s.hood = 1.09; s.belt = 1.20; s.beltr = 1.22; s.deck = 1.24; s.cowl = 1.14; s.rooff = .56; s.roofr = -.66; s.glassr = -.80; s.wroof = .69; s.corner = .16; vh_c3(s.seatc, .13, .085, .055); s.spokes = 6; s.twin = 0; s.flare = 1; vh_c3(s.paint, .16, .012, .010); break;
    case VB_HATCH: s.L = 4.18; s.W = 1.79; s.H = 1.46; s.wb = 2.60; s.zc = .06; s.R = .318; s.tw = .205; s.rim = .215; s.clear = .19; s.hood = .72; s.belt = .93; s.beltr = 1.02; s.deck = 1.00; s.cowl = 1.02; s.rooff = .30; s.roofr = -1.42; s.glassr = -1.90; s.wroof = .565; s.corner = .30; vh_c3(s.seatc, .075, .076, .082); vh_c3(s.paint, .42, .035, .010); break;
    case VB_SPORT: s.L = 4.45; s.W = 1.94; s.H = 1.24; s.wb = 2.62; s.zc = -.02; s.R = .345; s.tw = .275; s.rim = .252; s.clear = .13; s.hood = .60; s.belt = .84; s.beltr = .93; s.deck = .91; s.cowl = .84; s.rooff = .02; s.roofr = -.70; s.glassr = -1.62; s.wroof = .52; s.corner = .34; vh_c3(s.seatc, .20, .016, .012); s.doors = 2; s.seats = 2; s.spokes = 10; s.twin = 0; vh_c3(s.paint, .55, .27, .008); break;
    default: s.L = 4.78; s.W = 1.86; s.H = 1.44; s.wb = 2.86; s.zc = .05; s.R = .345; s.tw = .230; s.rim = .232; s.clear = .17; s.hood = .72; s.belt = .905; s.beltr = .985; s.deck = 1.00; s.cowl = 1.10; s.rooff = .30; s.roofr = -1.06; s.glassr = -1.90; s.wroof = .595; s.corner = .30; vh_c3(s.seatc, .21, .115, .060); break;
    }
    return s;
}
