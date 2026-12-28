#version 460
#include "common.glsl"
#include "mesh.glsl"
layout(set = 0, binding = 1, std430) readonly buffer C { Clus c[]; };
layout(set = 0, binding = 5, std430) readonly buffer M { Mat m[]; };
layout(set = 1, binding = 0) uniform sampler2D tex[];
layout(location = 0) flat in uvec2 id; layout(location = 1) in vec2 uv; layout(location = 0) out uvec2 o;
void main() { Mat q = m[c[id.x].mat]; if ((q.flags & 2u) != 0 && q.tb >= 0 && texture(tex[nonuniformEXT(q.tb)], uv).a * q.base.a < q.cutoff) discard; o = id; }
