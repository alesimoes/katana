// distancia ate o corpo (buffer so, sn, sd): igual a sg_push de groom.c
float cell(ivec3 c) { return sd[(c.z * sn.y + c.y) * sn.x + c.x]; }
vec3 push(vec3 p, float gap) {
    if (sn.x == 0) return p; vec3 q = (p - so.xyz) / so.w; if (any(lessThan(q, vec3(0))) || any(greaterThanEqual(q, vec3(sn.xyz - 1)))) return p; ivec3 c = ivec3(q); vec3 t = q - vec3(c);
    float a = cell(c), b = cell(c + ivec3(1, 0, 0)), d = cell(c + ivec3(0, 1, 0)), e = cell(c + ivec3(1, 1, 0)), a2 = cell(c + ivec3(0, 0, 1)), b2 = cell(c + ivec3(1, 0, 1)), d2 = cell(c + ivec3(0, 1, 1)), e2 = cell(c + ivec3(1, 1, 1));
    float a0 = mix(a, b, t.x), a1 = mix(d, e, t.x), b0 = mix(a2, b2, t.x), b1 = mix(d2, e2, t.x), l0 = mix(a0, a1, t.y), l1 = mix(b0, b1, t.y), v = mix(l0, l1, t.z); if (v >= gap) return p;
    vec3 g = nrm(vec3(mix(mix(b - a, e - d, t.y), mix(b2 - a2, e2 - d2, t.y), t.z), mix(a1 - a0, b1 - b0, t.z), l1 - l0)); return p + g * (gap - v);
}
