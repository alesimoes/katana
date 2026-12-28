/* provisorio: sem volume ainda */
static int tq_medium(const TqScene *s, TqRay *r, float t, TqSmp *S, TqV *T, TqV *e, int spec, float *bp) { (void)s; (void)r; (void)t; (void)S; (void)T; (void)spec; (void)bp; *e = tq_g(0); return 0; }
static float tq_vol_tr(const TqVol *v, TqV o, TqV d, float t, TqSmp *S) { (void)v; (void)o; (void)d; (void)t; (void)S; return 1; }
static TqV tq_fire_light(const TqScene *s, TqV p, TqV ng, const TqBsdf *f, float g, TqV wo, TqSmp *S) { (void)s; (void)p; (void)ng; (void)f; (void)g; (void)wo; (void)S; return tq_g(0); }
