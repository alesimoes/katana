// Kernels do gerador de objetos 3D (codificador de imagem e transformador de fluxo do TRELLIS.2), compilados para PTX pelo clang
// (tools/cuda/gen.sh tlkern; sem SDK, sem NVRTC) e embutidos em src/engine/cu_tlkern.inc.
// Os produtos com os pesos sao os de cu_ptx.c (gemm_bf16, gemm_f16); aqui esta o resto do bloco, para o fluxo residual nao sair da placa.
// Convencao: fluxo residual e saidas dos produtos em F32; entradas dos produtos e Q K V em F16, alto + residuo (o ponteiro do residuo
// pode ser nulo). Uma linha = uma ficha; um bloco de threads por linha, salvo onde dito.
typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
#define DEV __attribute__((device)) __attribute__((always_inline)) inline
#define EXT extern "C" __attribute__((global))
#define SHARED __attribute__((shared))
#define TID __nvvm_read_ptx_sreg_tid_x()
#define NTID __nvvm_read_ptx_sreg_ntid_x()
#define BX __nvvm_read_ptx_sreg_ctaid_x()
#define BY __nvvm_read_ptx_sreg_ctaid_y()
#define NBX __nvvm_read_ptx_sreg_nctaid_x()
#define SYNC() __nvvm_bar_sync(0)
#define UN _Pragma("clang loop unroll(full)")      // sem isto os vetores de registradores do mma vao para a memoria local

DEV u32 pack2(float lo, float hi) { u32 r; asm("cvt.rn.f16x2.f32 %0,%1,%2;" : "=r"(r) : "f"(hi), "f"(lo)); return r; }
DEV float h2f(u16 h) { float f; asm("cvt.f32.f16 %0,%1;" : "=f"(f) : "h"(h)); return f; }
DEV u16 f2h(float f) { u16 h; asm("cvt.rn.f16.f32 %0,%1;" : "=h"(h) : "f"(f)); return h; }
DEV u32 smaddr(const void *p) { u64 a; asm("cvta.to.shared.u64 %0,%1;" : "=l"(a) : "l"(p)); return (u32)a; }
DEV float ex2(float x) { float r; asm("ex2.approx.f32 %0,%1;" : "=f"(r) : "f"(x)); return r; }
DEV float rsq(float x) { float r; asm("rsqrt.approx.f32 %0,%1;" : "=f"(r) : "f"(x)); return r; }
DEV float fmx(float a, float b) { return a > b ? a : b; }
DEV float shx(float v, int o) { float r; asm volatile("shfl.sync.xor.b32 %0,%1,%2,31,-1;" : "=f"(r) : "f"(v), "r"(o)); return r; }   /* troca com a faixa (lane ^ o); shfl.xor sem sync nao existe em sm_70+ */
DEV void mma16816(float *c, u32 a0, u32 a1, u32 a2, u32 a3, u32 b0, u32 b1) {
    asm volatile("mma.sync.aligned.m16n8k16.row.col.f32.f16.f16.f32 {%0,%1,%2,%3},{%4,%5,%6,%7},{%8,%9},{%0,%1,%2,%3};"
                 : "+f"(c[0]), "+f"(c[1]), "+f"(c[2]), "+f"(c[3]) : "r"(a0), "r"(a1), "r"(a2), "r"(a3), "r"(b0), "r"(b1));
}
DEV void ldm4(u32 &r0, u32 &r1, u32 &r2, u32 &r3, u32 a) {
    asm volatile("ldmatrix.sync.aligned.m8n8.x4.shared.b16 {%0,%1,%2,%3},[%4];" : "=r"(r0), "=r"(r1), "=r"(r2), "=r"(r3) : "r"(a) : "memory");
}
DEV void ldm4t(u32 &r0, u32 &r1, u32 &r2, u32 &r3, u32 a) {
    asm volatile("ldmatrix.sync.aligned.m8n8.x4.trans.shared.b16 {%0,%1,%2,%3},[%4];" : "=r"(r0), "=r"(r1), "=r"(r2), "=r"(r3) : "r"(a) : "memory");
}
DEV void cpa16(u32 dst, const void *src) { asm volatile("cp.async.cg.shared.global [%0],[%1],16;" :: "r"(dst), "l"(src) : "memory"); }
DEV void split16(float x, u16 &hi, u16 &lo) { hi = f2h(x); lo = f2h(x - h2f(hi)); }
DEV void split2(float a, float b, u32 &hi, u32 &lo) {      // a em baixo, b em cima
    const u32 h = pack2(a, b); const float ha = h2f((u16)(h & 0xffff)), hb = h2f((u16)(h >> 16)); hi = h; lo = pack2(a - ha, b - hb);
}
DEV float block_sum(float v, float *red) {
    for (int o = 16; o; o >>= 1) v += shx(v, o);
    const int w = TID >> 5, l = TID & 31;
    SYNC();
    if (!l) red[w] = v;
    SYNC();
    float s = 0; for (int i = 0; i < (int)(NTID >> 5); i++) s += red[i];
    return s;
}

// norma de camada: y = LN(x) * (one + scale) + shift (scale e shift podem ser nulos). Saida em Yf (F32) se nao nulo, senao em Y / Yl
EXT void tl_ln(const float *X, u16 *Y, u16 *Yl, float *Yf, const float *scale, const float *shift, float eps, float one, int D) {
    static SHARED float red[32];
    const u64 o = (u64)BX * D; const float *x = X + o; const int t = TID, nt = NTID;
    float s = 0; for (int i = t; i < D; i += nt) s += x[i];
    const float mean = block_sum(s, red) / (float)D;
    float v = 0; for (int i = t; i < D; i += nt) { const float d = x[i] - mean; v += d * d; }
    const float inv = rsq(block_sum(v, red) / (float)D + eps);
    for (int i = t; i < D; i += nt) {
        float y = (x[i] - mean) * inv;
        if (scale) y *= one + scale[i];
        if (shift) y += shift[i];
        if (Yf) { Yf[o + i] = y; continue; }
        u16 h, l; split16(y, h, l); Y[o + i] = h; if (Yl) Yl[o + i] = l;
    }
}

// Y[r][i] += v[i] * g[i] (g nulo = 1): o vies de um produto, depois do portao
EXT void tl_addv(float *Y, const float *v, const float *g, int D) {
    float *y = Y + (u64)BX * D; const int nt = NTID;
    for (int i = TID; i < D; i += nt) y[i] += g ? v[i] * g[i] : v[i];
}

// cabecas de q, k ou v: src [linha][lds] + bias -> rms por cabeca (gamma [nh][hd], ou nulo) -> giro do RoPE (cs/sn [ficha][hd/2], ou nulo;
// as npre primeiras fichas nao giram) -> F16 [linha][nh * hd]. half = 0: pares (2k, 2k+1); half = 1: pares (k, k + hd/2).
// Bloco de nh * 32 threads: uma warp por cabeca. row0 = ficha da primeira linha (so para as tabelas).
EXT void tl_head(const float *src, int lds, const float *bias, const float *gamma, const float *cs, const float *sn, int row0, int npre, int half, u16 *Y, u16 *Yl, int nh, int hd) {
    const int h = TID >> 5, l = TID & 31, per = hd >> 5, row = BX; const u64 c0 = (u64)h * hd;
    const float *x = src + (u64)row * lds + c0, *b = bias + c0, *g = gamma ? gamma + c0 : 0;
    float inv = 1.0f;
    if (g) {
        float s = 0; for (int e = 0; e < per; e++) { const int i = l * per + e; const float v = x[i] + b[i]; s += v * v; }
        for (int o = 16; o; o >>= 1) s += shx(s, o);
        inv = rsq(fmx(s, 1e-24f) / (float)hd);
    }
    const int p = row0 + row - npre; const bool rot = cs && p >= 0;
    const u64 o = (u64)row * (nh * hd) + c0;
    for (int e = 0; e < per; e++) {
        const int i = l * per + e; float v = x[i] + b[i]; if (g) v *= inv * g[i];
        if (rot) {
            const int up = half ? i >= hd / 2 : i & 1, k = half ? (up ? i - hd / 2 : i) : i >> 1, j = half ? (up ? i - hd / 2 : i + hd / 2) : i ^ 1;
            float w = x[j] + b[j]; if (g) w *= inv * g[j];
            const float c = cs[(u64)p * (hd / 2) + k], s = sn[(u64)p * (hd / 2) + k];
            v = up ? v * c + w * s : v * c - w * s;
        }
        u16 a, d; split16(v, a, d); Y[o + i] = a; if (Yl) Yl[o + i] = d;
    }
}

// GELU de H + bias -> F16. exact = 0: a forma com tanh, x / (1 + exp(-2u)); 1: com erf, x * erfc(-x / raiz(2)) / 2 (erro relativo < 1.3e-7)
EXT void tl_gelu(const float *H, const float *bias, u16 *Y, u16 *Yl, int M, int exact) {
    const u64 o = (u64)BX * M; const int nt = NTID;
    for (int i = TID; i < M; i += nt) {
        const float x = H[o + i] + bias[i]; float y;
        if (exact) {
            const float z = (x < 0 ? -x : x) * 0.70710678f, t = 1.0f / (1.0f + 0.5f * z);
            const float q = -1.26551223f + t * (1.00002368f + t * (0.37409196f + t * (0.09678418f + t * (-0.18628806f + t * (0.27886807f + t * (-1.13520398f + t * (1.48851587f + t * (-0.82215223f + t * 0.17087277f))))))));
            const float e = 0.5f * t * ex2((q - z * z) * 1.4426950408889634f);      // erfc(z) / 2
            y = x * (x < 0 ? e : 1.0f - e);
        } else y = x / (1.0f + ex2(-2.0f * 1.4426950408889634f * 0.7978845608f * (x + 0.044715f * x * x * x)));
        u16 a, b; split16(y, a, b); Y[o + i] = a; if (Yl) Yl[o + i] = b;
    }
}

// produto simples Y[n][R] = X[n][K] W^T + b, tudo F32, um thread por valor: so para as pontas estreitas da rede (8 a 64 canais)
EXT void tl_mat(const float *X, const float *W, const float *b, float *Y, int K, int R, long n) {
    for (u64 i = (u64)BX * NTID + TID; i < (u64)n * R; i += (u64)NBX * NTID) {
        const u64 r = i / R; const int c = (int)(i - r * R); const float *x = X + r * K, *w = W + (u64)c * K;
        float s = 0; for (int k = 0; k < K; k++) s += x[k] * w[k];
        Y[i] = s + b[c];
    }
}

// atencao sem mascara de N consultas contra M chaves, cabecas de HD colunas lado a lado, linhas de passo ld; o mesmo desenho de attn_impl
// (kern.cu: softmax online, 64 consultas de uma cabeca por bloco, 4 warps de 16), com HD e M livres. O pode ser o proprio Q: cada bloco
// le as suas consultas antes de gravar, e ninguem mais as le. PR: Q K V e P em duas metades F16, produtos de 3 termos.
template <bool PR, int HD, int KT>
DEV void attn_impl(const u16 *Q, const u16 *K, const u16 *V, const u16 *Ql, const u16 *Kl, const u16 *Vl, u16 *O, u16 *Ol, int N, int M, int ld, float scale_log2) {
    extern SHARED __attribute__((aligned(16))) unsigned char sm[];
    const int h = BY, q0 = BX * 64, tid = TID, warp = tid >> 5, lane = tid & 31, CR = HD / 8, RB = HD * 2;      // pedacos de 16 bytes e bytes por linha
    const u64 hoff = (u64)h * HD;
    const u32 sb = smaddr(sm);
    u32 qf[HD / 16][4], qlf[HD / 16][4];
    {
        int r0 = q0 + warp * 16 + (lane >> 2), r1 = r0 + 8; if (r0 > N - 1) r0 = N - 1; if (r1 > N - 1) r1 = N - 1;
        const u64 a0 = (u64)r0 * ld + hoff, a1 = (u64)r1 * ld + hoff;
        UN for (int ks = 0; ks < HD / 16; ks++) {
            const int col = ks * 16 + 2 * (lane & 3);
            qf[ks][0] = *(const u32 *)(Q + a0 + col); qf[ks][1] = *(const u32 *)(Q + a1 + col);
            qf[ks][2] = *(const u32 *)(Q + a0 + col + 8); qf[ks][3] = *(const u32 *)(Q + a1 + col + 8);
            if (PR) {
                qlf[ks][0] = *(const u32 *)(Ql + a0 + col); qlf[ks][1] = *(const u32 *)(Ql + a1 + col);
                qlf[ks][2] = *(const u32 *)(Ql + a0 + col + 8); qlf[ks][3] = *(const u32 *)(Ql + a1 + col + 8);
            }
        }
    }
    float oa[HD / 8][4]; UN for (int i = 0; i < HD / 8; i++) UN for (int j = 0; j < 4; j++) oa[i][j] = 0.0f;
    float mx0 = -1e30f, mx1 = -1e30f, l0 = 0.0f, l1 = 0.0f;
    const int nt = (M + KT - 1) / KT;
    const int TB = KT * RB, NTL = PR ? 4 : 2, STB = TB * NTL;
    auto load_tile = [&] __attribute__((device)) (int kt, int stage) {
        UN for (int i = 0; i < KT * CR / 128; i++) {
            const int idx = tid + 128 * i, row = idx / CR, c = idx % CR;
            int key = kt * KT + row; if (key > M - 1) key = M - 1;
            const u32 d = sb + stage * STB + row * RB + ((c ^ (row & 7)) << 4);
            const u64 a = (u64)key * ld + hoff + c * 8;
            cpa16(d, K + a); cpa16(d + TB, V + a);
            if (PR) { cpa16(d + 2 * TB, Kl + a); cpa16(d + 3 * TB, Vl + a); }
        }
    };
    load_tile(0, 0); asm volatile("cp.async.commit_group;" ::: "memory");
    for (int kt = 0; kt < nt; kt++) {
        if (kt + 1 < nt) load_tile(kt + 1, (kt + 1) & 1);
        asm volatile("cp.async.commit_group;" ::: "memory");
        asm volatile("cp.async.wait_group 1;" ::: "memory");
        SYNC();
        const u32 kb = sb + (kt & 1) * STB, vb = kb + TB, klb = kb + 2 * TB, vlb = kb + 3 * TB;
        float s[KT / 8][4]; UN for (int i = 0; i < KT / 8; i++) UN for (int j = 0; j < 4; j++) s[i][j] = 0.0f;
        UN for (int jp = 0; jp < KT / 16; jp++) {
            UN for (int ks = 0; ks < HD / 16; ks++) {
                const int key = jp * 16 + (lane & 7) + ((lane >> 4) << 3), ch = 2 * ks + ((lane >> 3) & 1);
                const u32 off = key * RB + ((ch ^ (key & 7)) << 4);
                u32 b0, b1, b2, b3;
                ldm4(b0, b1, b2, b3, kb + off);
                mma16816(s[2 * jp], qf[ks][0], qf[ks][1], qf[ks][2], qf[ks][3], b0, b1);
                mma16816(s[2 * jp + 1], qf[ks][0], qf[ks][1], qf[ks][2], qf[ks][3], b2, b3);
                if (PR) {
                    mma16816(s[2 * jp], qlf[ks][0], qlf[ks][1], qlf[ks][2], qlf[ks][3], b0, b1);
                    mma16816(s[2 * jp + 1], qlf[ks][0], qlf[ks][1], qlf[ks][2], qlf[ks][3], b2, b3);
                    ldm4(b0, b1, b2, b3, klb + off);
                    mma16816(s[2 * jp], qf[ks][0], qf[ks][1], qf[ks][2], qf[ks][3], b0, b1);
                    mma16816(s[2 * jp + 1], qf[ks][0], qf[ks][1], qf[ks][2], qf[ks][3], b2, b3);
                }
            }
        }
        float m0 = -1e30f, m1 = -1e30f;
        UN for (int j = 0; j < KT / 8; j++) {
            const int k0 = kt * KT + j * 8 + 2 * (lane & 3);
            s[j][0] = k0 < M ? s[j][0] * scale_log2 : -1e30f; s[j][1] = k0 + 1 < M ? s[j][1] * scale_log2 : -1e30f;
            s[j][2] = k0 < M ? s[j][2] * scale_log2 : -1e30f; s[j][3] = k0 + 1 < M ? s[j][3] * scale_log2 : -1e30f;
            m0 = fmx(m0, fmx(s[j][0], s[j][1])); m1 = fmx(m1, fmx(s[j][2], s[j][3]));
        }
        m0 = fmx(m0, shx(m0, 1)); m0 = fmx(m0, shx(m0, 2));
        m1 = fmx(m1, shx(m1, 1)); m1 = fmx(m1, shx(m1, 2));
        const float n0 = fmx(mx0, m0), n1 = fmx(mx1, m1), al0 = ex2(mx0 - n0), al1 = ex2(mx1 - n1);
        mx0 = n0; mx1 = n1; l0 *= al0; l1 *= al1;
        UN for (int i = 0; i < HD / 8; i++) { oa[i][0] *= al0; oa[i][1] *= al0; oa[i][2] *= al1; oa[i][3] *= al1; }
        u32 pf[KT / 16][4], plf[KT / 16][4];
        UN for (int j = 0; j < KT / 8; j++) {
            const float p0 = ex2(s[j][0] - n0), p1 = ex2(s[j][1] - n0), p2 = ex2(s[j][2] - n1), p3 = ex2(s[j][3] - n1);
            l0 += p0 + p1; l1 += p2 + p3;
            u32 a, b, c, d; split2(p0, p1, a, b); split2(p2, p3, c, d);
            pf[j >> 1][(j & 1) * 2] = a; pf[j >> 1][(j & 1) * 2 + 1] = c;
            plf[j >> 1][(j & 1) * 2] = b; plf[j >> 1][(j & 1) * 2 + 1] = d;
        }
        UN for (int kk = 0; kk < KT / 16; kk++) {
            UN for (int dp = 0; dp < HD / 16; dp++) {
                const int key = kk * 16 + (lane & 7) + (((lane >> 3) & 1) << 3), ch = dp * 2 + (lane >> 4);
                const u32 off = key * RB + ((ch ^ (key & 7)) << 4);
                u32 b0, b1, b2, b3;
                ldm4t(b0, b1, b2, b3, vb + off);
                mma16816(oa[2 * dp], pf[kk][0], pf[kk][1], pf[kk][2], pf[kk][3], b0, b1);
                mma16816(oa[2 * dp + 1], pf[kk][0], pf[kk][1], pf[kk][2], pf[kk][3], b2, b3);
                if (PR) {
                    mma16816(oa[2 * dp], plf[kk][0], plf[kk][1], plf[kk][2], plf[kk][3], b0, b1);
                    mma16816(oa[2 * dp + 1], plf[kk][0], plf[kk][1], plf[kk][2], plf[kk][3], b2, b3);
                    ldm4t(b0, b1, b2, b3, vlb + off);
                    mma16816(oa[2 * dp], pf[kk][0], pf[kk][1], pf[kk][2], pf[kk][3], b0, b1);
                    mma16816(oa[2 * dp + 1], pf[kk][0], pf[kk][1], pf[kk][2], pf[kk][3], b2, b3);
                }
            }
        }
        SYNC();
    }
    l0 += shx(l0, 1); l0 += shx(l0, 2);
    l1 += shx(l1, 1); l1 += shx(l1, 2);
    const float i0 = 1.0f / l0, i1 = 1.0f / l1;
    const int r0 = q0 + warp * 16 + (lane >> 2), r1 = r0 + 8;
    UN for (int i = 0; i < HD / 8; i++) {
        const u64 col = hoff + i * 8 + 2 * (lane & 3), a0 = (u64)r0 * ld + col, a1 = (u64)r1 * ld + col;
        u32 a, b, c, d; split2(oa[i][0] * i0, oa[i][1] * i0, a, b); split2(oa[i][2] * i1, oa[i][3] * i1, c, d);
        if (r0 < N) { *(u32 *)(O + a0) = a; if (PR) *(u32 *)(Ol + a0) = b; }
        if (r1 < N) { *(u32 *)(O + a1) = c; if (PR) *(u32 *)(Ol + a1) = d; }
    }
}
#define ATT(name, PR, HD, KT) EXT void name(const u16 *Q, const u16 *K, const u16 *V, const u16 *Ql, const u16 *Kl, const u16 *Vl, u16 *O, u16 *Ol, int N, int M, int ld, float sl) { attn_impl<PR, HD, KT>(Q, K, V, Ql, Kl, Vl, O, Ol, N, M, ld, sl); }
ATT(tl_attn64, false, 64, 64)       // 32 KB de memoria compartilhada
ATT(tl_attnx64, true, 64, 64)       // 64 KB
ATT(tl_attn128, false, 128, 64)     // 64 KB
ATT(tl_attnx128, true, 128, 32)     // 64 KB
