// a luz no fio: as mesmas contas de fiber.c
float i0(float x) { float r = 1, t = 1, q = x * x * .25; for (int i = 1; i < 10; i++) { t *= q / float(i * i); r += t; } return r; }
float li0(float x) { return x > 12 ? x + .5 * (-1.837877066 + log(1 / x) + 1 / (8 * x)) : log(i0(x)); }
float mp(float ci, float co, float si, float so, float v) { float a = ci * co / v, b = si * so / v; return v <= .1 ? exp(li0(a) - b - 1 / v + .6931 + log(1 / (2 * v))) : exp(-b) * i0(a) / (sinh(1 / v) * 2 * v); }
float npf(float phi, float s) { phi -= 2 * PI * floor(phi / (2 * PI) + .5); float e = exp(-abs(phi) / s), c = 1 / (1 + exp(-PI / s)); return e / (s * (1 + e) * (1 + e)) / (2 * c - 1); }
float fresnelD(float c, float eta) { c = clamp(c, 0.0, 1.0); float s2 = (1 - c * c) / (eta * eta), t = sqrt(max(0.0, 1 - s2)); if (s2 >= 1) return 1; float a = (eta * c - t) / (eta * c + t), b = (c - eta * t) / (c + eta * t); return .5 * (a * a + b * b); }
struct Ap { vec3 A[4][4]; float phi[4][3]; };
Ap fiberAp(float so, float co, float jit) {
    Ap o; const float eta = 1.55; float etap = sqrt(eta * eta - so * so) / max(co, 1e-3), st = so / eta, ct = sqrt(1 - st * st);
    for (int k = 0; k < 4; k++) {
        float h = clamp(-1 + 2 * ((float(k) + jit) * .25), -1.0, 1.0), go = asin(h), sg = clamp(h / etap, -1.0, 1.0), cg = sqrt(1 - sg * sg), gt = asin(sg); vec3 T = exp(-f.sigma.xyz * (2 * cg / ct)); float F = fresnelD(co * cos(go), eta);
        o.A[k][0] = vec3(F); o.A[k][1] = T * (1 - F) * (1 - F); o.A[k][2] = o.A[k][1] * T * F; o.A[k][3] = o.A[k][2] * T * F / (1 - T * F); for (int p = 0; p < 3; p++) o.phi[k][p] = 2 * float(p) * gt - 2 * go + float(p) * PI;
    }
    return o;
}
vec3 tabAt(bool back, float s) { s = min(abs(s), 1.0) * 31; int i = min(int(s), 30); float k = s - float(i); return back ? mix(f.tabb[i].xyz, f.tabb[i + 1].xyz, k) : mix(f.tab[i].xyz, f.tab[i + 1].xyz, k); }
vec3 fiberLight(Ap ap, vec3 T, vec3 V, float so, float co, vec3 L, float n, float sol) {
    float si = clamp(dot(L, T), -.999, .999), ci = sqrt(1 - si * si), cp = clamp(dot(L - T * si, V - T * so) / max(ci * co, 1e-6), -1.0, 1.0), phi = acos(cp), sd = .5 * (so - si); vec3 af = tabAt(false, sd), ab = tabAt(true, sd);
    float sa = f.alpha.x, ca = f.alpha.y, s2 = 2 * sa * ca, c2 = ca * ca - sa * sa, s4 = 2 * s2 * c2, c4 = c2 * c2 - s2 * s2; vec3 sp = vec3(so * c2 - co * s2, so * ca + co * sa, so * c4 + co * s4), cq = abs(vec3(co * c2 + so * s2, co * ca - so * sa, co * c4 - so * s4));
    float dirf = exp(-n - sol), vf = min(.08 + n * f.v.y, .35), sw = max(f.v.w, .75), mr = mp(ci, co, si, so, f.v.z) / (2 * PI); vec3 d = vec3(0), g = vec3(0);
    for (int p = 0; p < 3; p++) {
        vec3 a = vec3(0), b = vec3(0); for (int k = 0; k < 4; k++) { a += ap.A[k][p] * .125 * (npf(phi - ap.phi[k][p], f.v.w) + npf(-phi - ap.phi[k][p], f.v.w)); b += ap.A[k][p] * .25 * npf(phi - ap.phi[k][p], sw); }
        d += a * mp(ci, cq[p], si, sp[p], f.v[p]); g += b * mp(ci, cq[p], si, sp[p], f.v[p] + vf);
    }
    for (int k = 0; k < 4; k++) { vec3 r = ap.A[k][3] * .25 * mr; d += r; g += r; }
    vec3 a2 = af * af, k1 = 1 / max(1 - a2, vec3(.02)), Ab = ab * a2 * k1 + ab * ab * ab * a2 * k1 * k1 * k1, back = Ab * (.7 * mp(ci, co, si, so, f.v.x + f.v.z * .5 + .22) * (1 + cp) / (2 * PI)), tf = pow(max(af, vec3(1e-6)), vec3(2.5 * (1 - exp(-n / 2.5)))) * exp(-sol);
    return (d + back) * dirf + tf * (g + back) * (.7 * (1 - dirf));
}
const vec3 AX[6] = vec3[](vec3(1, 0, 0), vec3(-1, 0, 0), vec3(0, 1, 0), vec3(0, -1, 0), vec3(0, 0, 1), vec3(0, 0, -1));
vec3 envAt(vec3 d) { return mix(f.gnd.xyz, f.sky.xyz, .5 + .5 * d.y); }
void volDir(vec3 p, float body, out float o[6]) {
    ivec3 n = f.gdim.xyz; vec3 q = clamp((p - f.grid.xyz) / f.alpha.w - .5, vec3(0), vec3(n) - 1.001); ivec3 c = ivec3(q); vec3 t = q - vec3(c); for (int d = 0; d < 6; d++) o[d] = 0;
    for (int j = 0; j < 8; j++) { ivec3 e = ivec3(j & 1, j >> 1 & 1, j >> 2), a = c + e; vec3 m = mix(1 - t, t, vec3(e)); float w = m.x * m.y * m.z; int i = ((a.z * n.y + a.y) * n.x + a.x) * 6; for (int d = 0; d < 6; d++) o[d] += w * (vdir[i + d] + body * vbody[i + d]); }
    if (body <= 0) { float far = exp(-distance((p - f.grid.xyz) / f.alpha.w - .5, q) * f.alpha.w / .07); for (int d = 0; d < 6; d++) o[d] *= far; }
}
vec3 fiberAmb(vec3 p, vec3 T) {
    float n[6]; volDir(p, 1, n); for (int d = 0; d < 6; d++) n[d] = 7 * (1 - exp(-n[d] / 7)); vec3 s = vec3(0);
    for (int d = 0; d < 6; d++) { float si = dot(AX[d], T); vec3 af = tabAt(false, si), ab = tabAt(true, si); s += envAt(AX[d]) * pow(max(af, vec3(1e-6)), vec3(n[d])) * (af + ab) * (.25 * (1 - si * si)); }
    return s;
}
vec3 lightUv(int l, vec3 p) { Light q = f.light[l]; float n = float(f.img.w); return vec3(((dot(p, q.r.xyz) - q.r.w) / q.col.w * .5 + .5) * n, ((dot(p, q.u.xyz) - q.u.w) / q.col.w * .5 + .5) * n, dot(p, q.f.xyz) - q.f.w); }
float domAt(int l, vec3 p) {
    vec3 q = lightUv(l, p); int n = f.img.w; vec2 b = q.xy - .5; ivec2 c = ivec2(floor(b)); vec2 t = b - vec2(c); vec4 wx = vec4(1 - t.x, 1, 1, t.x) / 3, wy = vec4(1 - t.y, 1, 1, t.y) / 3; float s = 0; uint base = uint(l) * uint(n) * uint(n);
    for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
        ivec2 e = c + ivec2(i - 1, j - 1); if (any(lessThan(e, ivec2(0))) || any(greaterThanEqual(e, ivec2(n)))) continue; uint o = base + uint(e.y * n + e.x); uint zi = dz[o]; if (zi == 0xffffffffu) continue; float d = q.z - uintBitsToFloat(zi); if (d <= 0) continue;
        float t0 = 0, l0 = 0, v = -1; for (int k = 0; k < 8 && v < 0; k++) { float x = float(k + 1) / 8, t1 = f.alpha.z * x * sqrt(x), l1 = float(dl[o * 8 + uint(k)]) / 1024.0; if (d < t1) v = l0 + (l1 - l0) * (d - t0) / (t1 - t0); t0 = t1; l0 = l1; }
        s += (v < 0 ? l0 : v) * wx[i] * wy[j];
    }
    return s;
}
vec3 fiberShade(vec3 p, vec3 T, float jit) {
    vec3 V = nrm(f.eye.xyz - p); float so = clamp(dot(V, T), -.999, .999), co = sqrt(1 - so * so); Ap ap = fiberAp(so, co, jit); vec3 c = fiberAmb(p, T);
    for (int l = 0; l < f.img.z; l++) c += f.light[l].col.xyz * fiberLight(ap, T, V, so, co, f.light[l].dir.xyz, domAt(l, p), sunSolid(l, p));
    return c;
}
