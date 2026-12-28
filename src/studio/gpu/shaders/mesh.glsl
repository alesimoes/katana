// malha em clusters: as mesmas estruturas de mesh.c
struct Vert { float x, y, z; uint n; float u, v; uint fx, pad; };
struct Clus { vec4 sph, cone, self, par; float eself, epar; uint first, count, mat, level, p0, p1; };
struct Mat { vec4 base; float rough, metal, nscale, occ; int tb, tn, tr, to; uint cls, flags; float cutoff, pad; };
#define C_SKIN 1
#define C_EYE 2
#define C_HAIR 3
vec3 unoct(uint q) { vec2 p = vec2(q & 65535u, q >> 16) / 65535.0 * 2 - 1; vec3 n = vec3(p, 1 - abs(p.x) - abs(p.y)); if (n.z < 0) n.xy = (1 - abs(n.yx)) * vec2(n.x >= 0 ? 1 : -1, n.y >= 0 ? 1 : -1); return normalize(n); }
