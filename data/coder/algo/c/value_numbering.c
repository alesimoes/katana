/* Numeracao local de valores: num bloco basico, acha contas repetidas, dobra constantes e simplifica identidades. Dois resultados com
 * o mesmo numero tem o mesmo valor. Aritmetica de 32 bits com volta. */
#include <stdint.h>

#define VN_MAX 256
typedef enum { VN_CONST, VN_ARG, VN_ADD, VN_SUB, VN_MUL } VnOp;
typedef struct { VnOp op; int32_t a, b; } VnIns;              /* CONST: a = valor; ARG: a = numero; senao a, b = instrucoes anteriores */

/* same[i] = instrucao que calcula o mesmo valor que i (a primeira), ja com as instrucoes reescritas em out.
 * Devolve quantas ficaram necessarias (same[i] == i) */
int value_number(const VnIns *in, int n, VnIns *out, int *same) {
    int keep = 0;
    for (int i = 0; i < n; i++) {
        VnIns x = in[i];
        if (x.op >= VN_ADD) {
            x.a = same[x.a]; x.b = same[x.b]; const VnIns p = out[x.a], q = out[x.b];
            uint32_t u = (uint32_t)p.a, v = (uint32_t)q.a; int alias = -1;
            if (p.op == VN_CONST && q.op == VN_CONST) x = (VnIns){VN_CONST, (int32_t)(x.op == VN_ADD ? u + v : x.op == VN_SUB ? u - v : u * v), 0};
            else if (x.op == VN_SUB && x.a == x.b) x = (VnIns){VN_CONST, 0, 0};
            else if (q.op == VN_CONST && ((x.op != VN_MUL && !q.a) || (x.op == VN_MUL && q.a == 1))) alias = x.a;      /* x+0, x-0, x*1 */
            else if (p.op == VN_CONST && ((x.op == VN_ADD && !p.a) || (x.op == VN_MUL && p.a == 1))) alias = x.b;
            else if (x.op == VN_MUL && ((q.op == VN_CONST && !q.a) || (p.op == VN_CONST && !p.a))) x = (VnIns){VN_CONST, 0, 0};
            else if (x.op != VN_SUB && x.a > x.b) { int32_t t = x.a; x.a = x.b; x.b = t; }       /* comutativa: ordem unica */
            if (alias >= 0) { same[i] = alias; out[i] = out[alias]; continue; }
        } else x.b = 0;
        out[i] = x; same[i] = i;
        for (int j = 0; j < i; j++) if (same[j] == j && out[j].op == x.op && out[j].a == x.a && out[j].b == x.b) { same[i] = j; break; }    /* em blocos grandes, tabela de dispersao */
        keep += same[i] == i;
    }
    return keep;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static void run(const VnIns *v, int n, const int32_t *arg, int32_t *r) {
    for (int i = 0; i < n; i++) { uint32_t a = v[i].op >= VN_ADD ? (uint32_t)r[v[i].a] : 0, b = v[i].op >= VN_ADD ? (uint32_t)r[v[i].b] : 0; r[i] = v[i].op == VN_CONST ? v[i].a : v[i].op == VN_ARG ? arg[v[i].a] : (int32_t)(v[i].op == VN_ADD ? a + b : v[i].op == VN_SUB ? a - b : a * b); }
}
int main(void) {
    VnIns in[VN_MAX] = {{VN_ARG, 0, 0}, {VN_ARG, 1, 0}, {VN_ADD, 0, 1}, {VN_ADD, 1, 0}, {VN_SUB, 2, 3}, {VN_ADD, 0, 4}}, out[VN_MAX]; int same[VN_MAX];
    value_number(in, 6, out, same); assert(same[3] == 2 && out[4].op == VN_CONST && out[4].a == 0 && same[5] == 0);      /* a+b = b+a; x-x = 0; x+0 = x */
    unsigned s = 1; int saved = 0;
    for (int t = 0; t < 500; t++) {
        int n = 60; int32_t arg[3], r[VN_MAX], q[VN_MAX];
        for (int i = 0; i < n; i++) { s = s * 1103515245u + 12345u; int op = i < 4 ? (int)(s >> 8) % 2 : (int)((s >> 8) % 5); s = s * 1103515245u + 12345u; in[i].op = (VnOp)op; in[i].a = op == VN_CONST ? (int)((s >> 8) % 4) - 1 : op == VN_ARG ? (int)((s >> 8) % 3) : (int)((s >> 8) % (unsigned)i); in[i].b = op >= VN_ADD ? (int)((s >> 18) % (unsigned)i) : 0; }
        int k = value_number(in, n, out, same); saved += n - k;
        for (int e = 0; e < 5; e++) { for (int i = 0; i < 3; i++) { s = s * 1103515245u + 12345u; arg[i] = (int32_t)(s ^ s << 13); } run(in, n, arg, r); run(out, n, arg, q); for (int i = 0; i < n; i++) assert(r[i] == q[i] && r[i] == r[same[i]]); }
    }
    assert(saved > 1000); puts("ok"); return 0;
}
