/* ============================ trellis: convolucao 3D por tabela de vizinhos e o decodificador da estrutura ===============================
 * Uma convolucao 3x3x3 sobre n voxels e um produto de matrizes depois de juntar, para cada voxel, os valores dos 27 vizinhos:
 * Y[v] = W [vizinhos de v, 27 * entrada] + vies, com o peso guardado no GGUF como [saida][27][entrada] (o conversor ja deixa assim).
 * A tabela viz[n][27] da o indice de cada vizinho, ou -1 quando ele nao existe (borda da grade, ou voxel vazio no caso esparso).
 * O vizinho k = (a*3 + b)*3 + c esta no deslocamento (a-1, b-1, c-1) nos eixos (0, 1, 2). A mesma funcao serve a grade densa
 * (tabela da grade inteira) e a convolucao esparsa "submanifold" (tabela montada so com os voxels ocupados).
 *
 * Decodificador da estrutura (ss_dec_conv3d_16l8, do TRELLIS-image-large): latente 16^3 x 8 -> logitos de ocupacao 64^3.
 *   input_layer (conv) -> middle_block.i (resnets) -> blocks.b: resnet (norm1, conv1, norm2, conv2) ou ampliacao (conv para 8x canais e
 *   rearranjo em 2x2x2) -> out_layer.0 (norma) + SiLU + out_layer.2 (conv). A norma e de camada sobre os canais de cada voxel (eps 1e-5).
 *   Rearranjo: saida[2d+a][2h+b][2w+e][c] = entrada[d][h][w][c*8 + a*4 + b*2 + e].
 * Dados: [voxel][canal], voxel = (d*R + h)*R + w.  A sequencia de blocos e lida dos nomes dos tensores.
 *
 * Estado: confere com a referencia em numpy num modelo minusculo de pesos aleatorios. Com os pesos de verdade nada foi rodado. */

/* tabela de vizinhos da grade densa R^3 (memoria nova) */
static int *tlv_grid_nb(int R) {
    int *nb = xalloc((size_t)R * R * R * 27, sizeof(int));
    for (int d = 0; d < R; d++) for (int h = 0; h < R; h++) for (int w = 0; w < R; w++) {
        int *row = nb + (((size_t)d * R + h) * R + w) * 27;
        for (int k = 0; k < 27; k++) {
            const int dd = d + k / 9 - 1, hh = h + k / 3 % 3 - 1, ww = w + k % 3 - 1;
            row[k] = (dd < 0 || dd >= R || hh < 0 || hh >= R || ww < 0 || ww >= R) ? -1 : (dd * R + hh) * R + ww;
        }
    }
    return nb;
}
typedef struct { float *col; const float *X; const int *nb; int ci, r0; } TlvGather;
static void tlv_gather_job(void *cx, int i0, int i1) {
    const TlvGather *j = cx; const int ci = j->ci;
    for (int r = i0; r < i1; r++) {
        const int *nb = j->nb + (size_t)(j->r0 + r) * 27; float *row = j->col + (size_t)r * 27 * ci;
        for (int k = 0; k < 27; k++) {
            if (nb[k] < 0) memset(row + (size_t)k * ci, 0, (size_t)ci * 4);
            else memcpy(row + (size_t)k * ci, j->X + (size_t)nb[k] * ci, (size_t)ci * 4);
        }
    }
}
static int tsc_conv(const SdgFile *g, const char *base, float *Y, const float *X, int n, const int *nb, int ci, int silu, const char *tail);      /* tlshape_vk.c: a mesma conta na placa (CUDA ou Vulkan) */
/* Y[n][saida] = convolucao de X[n][ci] com <base>.weight e <base>.bias; devolve a largura da saida, 0 se falhou. Y nao pode ser X.
 * Na placa quando ha uma e cabe (tlshape_vk.c); senao aqui, na CPU */
static int tlv_conv(const SdgFile *g, const char *base, float *Y, const float *X, int n, const int *nb, int ci) {
    { const int r = tsc_conv(g, base, Y, X, n, nb, ci, 0, NULL); if (r) return r; }
    const SdgInfo *w = tl_t(g, "%s.weight", base);
    if (!w) return 0;
    if (w->nd != 3 || (int)w->dim[0] != ci || w->dim[1] != 27 || w->type > 1) { fprintf(stderr, "trellis: %s.weight nao e [saida][27][%d] em F32 ou F16\n", base, ci); return 0; }
    const int co = (int)w->dim[2], Kd = 27 * ci;
    float *bias = tl_vec(g, (uint64_t)co, "%s.bias", base);
    if (!bias) return 0;
    const VtMat W = { sdg_data(g, w), w->type == 0 ? VT_F32 : VT_F16, co, Kd };
    float *B = vt_pack(&W);
    size_t blk = ((size_t)64 << 20) / ((size_t)Kd * 4);
    if (blk < 64) blk = 64;
    if (blk > (size_t)n) blk = (size_t)n;
    float *col = vt_alloc(blk * (size_t)Kd * 4);
    for (int r0 = 0; r0 < n; r0 += (int)blk) {
        const int m = r0 + (int)blk > n ? n - r0 : (int)blk;
        TlvGather gj = { col, X, nb, ci, r0 };
        pool_for(tlv_gather_job, &gj, m, 64);
        VtLinJob lj = { Y + (size_t)r0 * co, col, B, bias, m, Kd, co, (size_t)co, (size_t)Kd };
        pool_for(vt_lin_job, &lj, (m + VT_ROWS - 1) / VT_ROWS, 1);
    }
    vt_free(col); vt_free(B); free(bias);
    return co;
}
/* norma de camada por voxel com ganho e vies de <base>, depois SiLU: X[n][C] no lugar. 1 = ok */
static int tlv_norm_silu(const SdgFile *g, const char *base, float *X, int n, int C) {
    float *w = tl_vec(g, (uint64_t)C, "%s.weight", base), *b = tl_vec(g, (uint64_t)C, "%s.bias", base);
    const int ok = w && b;
    if (ok) tl_ln(X, X, n, C, 1e-5, w, b, 1);
    free(w); free(b);
    return ok;
}
/* resnet sem mudanca de canais: x[n][C] no lugar; t e u sao rascunhos [n][C] */
static int tlv_res(const SdgFile *g, const char *pfx, float *x, float *t, float *u, int n, const int *nb, int C) {
    char nm[200];
    memcpy(t, x, (size_t)n * C * 4);
    snprintf(nm, sizeof nm, "%s.norm1", pfx); if (!tlv_norm_silu(g, nm, t, n, C)) return 0;
    snprintf(nm, sizeof nm, "%s.conv1", pfx); if (tlv_conv(g, nm, u, t, n, nb, C) != C) return 0;
    snprintf(nm, sizeof nm, "%s.norm2", pfx); if (!tlv_norm_silu(g, nm, u, n, C)) return 0;
    snprintf(nm, sizeof nm, "%s.conv2", pfx); if (tlv_conv(g, nm, t, u, n, nb, C) != C) return 0;
    for (size_t i = 0; i < (size_t)n * C; i++) x[i] += t[i];
    return 1;
}
/* z [R^3][latente] -> logitos [Ro^3][saida] (memoria nova; NULL se falhou). Devolve o lado e os canais da saida */
static float *tlv_ssdec(const SdgFile *g, const float *z, int R, int *Ro, int *Co) {
    const SdgInfo *in = tl_t(g, "input_layer.weight");
    if (!in || in->nd != 3) return NULL;
    int C = 0, n = R * R * R; char nm[200];
    int *nb = tlv_grid_nb(R);
    float *x = xalloc((size_t)n * (size_t)in->dim[2], 4), *t = NULL, *u = NULL;
    if (!(C = tlv_conv(g, "input_layer", x, z, n, nb, (int)in->dim[0]))) goto fail;
    t = xalloc((size_t)n * C, 4); u = xalloc((size_t)n * C, 4);
    for (int i = 0; i < 64; i++) {
        snprintf(nm, sizeof nm, "middle_block.%d.conv1.weight", i); if (!sdg_find(g, nm)) break;
        snprintf(nm, sizeof nm, "middle_block.%d", i); if (!tlv_res(g, nm, x, t, u, n, nb, C)) goto fail;
    }
    for (int b = 0; b < 256; b++) {
        snprintf(nm, sizeof nm, "blocks.%d.conv1.weight", b);
        if (sdg_find(g, nm)) { snprintf(nm, sizeof nm, "blocks.%d", b); if (!tlv_res(g, nm, x, t, u, n, nb, C)) goto fail; continue; }
        snprintf(nm, sizeof nm, "blocks.%d.conv.weight", b);
        const SdgInfo *up = sdg_find(g, nm);
        if (!up) break;
        const int C8 = (int)up->dim[2], Cn = C8 / 8, R2 = 2 * R;
        if (C8 % 8) { fprintf(stderr, "trellis: %s com %d saidas (nao e multiplo de 8)\n", nm, C8); goto fail; }
        float *y = xalloc((size_t)n * C8, 4), *xn = xalloc((size_t)n * 8 * Cn, 4);
        snprintf(nm, sizeof nm, "blocks.%d.conv", b);
        if (tlv_conv(g, nm, y, x, n, nb, C) != C8) { free(y); free(xn); goto fail; }
        for (int d = 0; d < R; d++) for (int h = 0; h < R; h++) for (int w = 0; w < R; w++) {
            const float *s = y + (((size_t)d * R + h) * R + w) * C8;
            for (int k = 0; k < 8; k++) {
                float *o = xn + (((size_t)(2 * d + (k >> 2)) * R2 + (size_t)(2 * h + ((k >> 1) & 1))) * R2 + (size_t)(2 * w + (k & 1))) * Cn;
                for (int c = 0; c < Cn; c++) o[c] = s[c * 8 + k];
            }
        }
        free(y); free(x); free(t); free(u); free(nb);
        x = xn; R = R2; n = R * R * R; C = Cn;
        nb = tlv_grid_nb(R); t = xalloc((size_t)n * C, 4); u = xalloc((size_t)n * C, 4);
    }
    if (!tlv_norm_silu(g, "out_layer.0", x, n, C)) goto fail;
    {
        const SdgInfo *ow = tl_t(g, "out_layer.2.weight");
        if (!ow) goto fail;
        float *out = xalloc((size_t)n * (size_t)ow->dim[2], 4);
        const int co = tlv_conv(g, "out_layer.2", out, x, n, nb, C);
        free(x); free(t); free(u); free(nb);
        if (!co) { free(out); return NULL; }
        *Ro = R; *Co = co;
        return out;
    }
fail:
    free(x); free(t); free(u); free(nb);
    return NULL;
}
