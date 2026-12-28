#version 460
#include "common.glsl"
#include "mesh.glsl"
FRAME(0)
layout(set = 0, binding = 1, std430) readonly buffer C { Clus c[]; };
layout(set = 0, binding = 2, std430) readonly buffer V { uint vis[]; };
layout(set = 0, binding = 3, std430) readonly buffer VB { Vert v[]; };
layout(set = 0, binding = 4, std430) readonly buffer IB { uint ix[]; };
layout(push_constant) uniform PC { int light; float zn; };
layout(location = 0) flat out uvec2 id; layout(location = 1) out vec2 uv;
void main() {
    uint k = vis[gl_InstanceIndex], t = gl_VertexIndex / 3; id = uvec2(k, t); uv = vec2(0); if (t >= c[k].count) { gl_Position = vec4(2, 2, -1, 1); return; }
    Vert q = v[ix[c[k].first + gl_VertexIndex]]; vec3 p = vec3(q.x, q.y, q.z); uv = vec2(q.u, q.v);
    if (light >= 0) { Light L = f.light[light]; gl_Position = vec4((dot(p, L.r.xyz) - L.r.w) / L.col.w, (dot(p, L.u.xyz) - L.u.w) / L.col.w, 1 - (dot(p, L.f.xyz) - L.f.w) / (2.2 * L.col.w), 1); return; }
    p -= f.eye.xyz; float z = dot(p, f.F.xyz), w = float(f.img.x) * .5, h = float(f.img.y) * .5; gl_Position = vec4(dot(p, f.R.xyz) * f.F.w / w + (f.R.w / w - 1) * z, -dot(p, f.U.xyz) * f.F.w / h + (f.U.w / h - 1) * z, zn, z);
}
