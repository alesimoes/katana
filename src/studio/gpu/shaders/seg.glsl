// um trecho reto da curva de um fio, ja na tela (igual a sg_seg e sg_cover de ref.c)
struct Seg { vec3 a, b; float ha, hb; };
vec3 proj(vec3 p) { vec3 q = p - f.eye.xyz; float z = dot(q, f.F.xyz), k = f.F.w / (abs(z) < 1e-5 ? 1e-5 : z); return vec3(f.R.w + dot(q, f.R.xyz) * k, f.U.w - dot(q, f.U.xyz) * k, z); }
vec4 cr(uint o, int k, int np, float t) { vec4 a = pt[o + uint(max(k - 1, 0))], b = pt[o + uint(k)], c = pt[o + uint(k + 1)], d = pt[o + uint(min(k + 2, np - 1))]; float t2 = t * t, t3 = t2 * t; return (2 * t3 - 3 * t2 + 1) * b + (t3 - 2 * t2 + t) * .5 * (c - a) + (3 * t2 - 2 * t3) * c + (t3 - t2) * .5 * (d - b); }
bool seg(uint id, out Seg s) {
    int np = f.cnt.y, sub = f.cnt.z; uint per = uint((np - 1) * sub), i = id / per, r = id % per; int k = int(r) / sub, j = int(r) % sub; uint o = i * uint(np); vec4 u = cr(o, k, np, float(j) / float(sub)), v = cr(o, k, np, float(j + 1) / float(sub));
    s.a = proj(u.xyz); s.b = proj(v.xyz); if (s.a.z < f.z.x || s.b.z < f.z.x) return false; s.ha = u.w * f.z.z * f.F.w / s.a.z; s.hb = v.w * f.z.z * f.F.w / s.b.z; return true;
}
