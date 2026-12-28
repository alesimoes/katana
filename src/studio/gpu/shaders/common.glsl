// comum a todos os shaders do renderizador: o quadro (SgFrame de fiber.c, mesma ordem), sorteio e contas pequenas
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_control_flow_attributes : require
#extension GL_EXT_nonuniform_qualifier : require
#define PI 3.14159265358979
#define SLICES 64
struct Light { vec4 dir, col, r, u, f; };      // dir.w: -; col.w: meio lado do mapa em metros; r,u,f .w: centro
struct Frame { vec4 eye, R, U, F, sky, gnd, sigma, v, alpha, grid; ivec4 gdim, img, cnt; vec4 z; Light light[4]; vec4 tab[32], tabb[32]; };
// img: w, h, lampadas, lado do mapa; cnt: fios, pontos por fio, partes por trecho, fatias; z: perto, longe, escala de largura, -
#define FRAME(b) layout(set = 0, binding = b, std430) readonly buffer FrameB { Frame f; };
uint hash(uint v) { v = v * 747796405u + 2891336453u; v = ((v >> ((v >> 28) + 4u)) ^ v) * 277803737u; return (v >> 22) ^ v; }
float rnd(uint seed, uint k) { return float(hash(seed ^ hash(k)) >> 8) * (1.0 / 16777216.0); }
float smooth01(float a, float b, float x) { x = clamp((x - a) / (b - a), 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }
vec3 nrm(vec3 a) { float l = length(a); return l > 1e-18 ? a / l : vec3(0); }
