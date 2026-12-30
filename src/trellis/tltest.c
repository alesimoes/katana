/* ============================ katana trellis: comandos e selftest ===============================
 * katana trellis convert <arquivo.safetensors> <saida.gguf>      trellis/tlconvert.c
 * katana trellis selftest <pasta>                                as pecas contra a referencia em numpy, em modelos minusculos
 *     (a pasta e a de tools/trellis/selftest.sh: tiny_ref.py escreve os checkpoints e as referencias, o conversor faz os GGUF)
 * Cada linha compara o maior erro absoluto com o maior |valor| da referencia; passa abaixo de 2e-4 (as contas sao as mesmas em
 * float32; so a ordem das somas muda). */

static float *tlt_ref(const char *dir, const char *name, size_t want) {
    char p[1300]; snprintf(p, sizeof p, "%s/%s", dir, name);
    int64_t sz = 0; const uint8_t *b = map_file(p, &sz);
    if (!b) { fprintf(stderr, "trellis: nao achei %s\n", p); return NULL; }
    if (want && (size_t)sz != want * 4) { fprintf(stderr, "trellis: %s tem %lld bytes, esperado %zu\n", p, (long long)sz, want * 4); return NULL; }
    float *o = xalloc((size_t)sz, 1); memcpy(o, b, (size_t)sz);
    return o;
}
static int tlt_cmp(const char *dir, const char *what, const char *file, const float *a, size_t n) {
    float *b = tlt_ref(dir, file, n);
    if (!b) { printf("  %-52s FALHOU (sem referencia)\n", what); return 1; }
    double mx = 0, rm = 0;
    for (size_t i = 0; i < n; i++) if (tli_nonfinite(a[i]) || tli_nonfinite(b[i])) { printf("  %-52s FALHOU (infinito ou NaN no valor %zu)\n", what, i); free(b); return 1; }
    for (size_t i = 0; i < n; i++) { const double d = fabs((double)a[i] - b[i]); if (d > mx) mx = d; if (fabs((double)b[i]) > rm) rm = fabs((double)b[i]); }
    const double rel = rm > 0 ? mx / rm : mx; const int ok = rel < 2e-4 && rm > 0;
    printf("  %-52s %s  erro max/|ref|max %.2e\n", what, ok ? "OK    " : "FALHOU", rel);
    free(b);
    return ok ? 0 : 1;
}
static int *tlt_ints(const float *f, size_t n) { int *o = xalloc(n, sizeof(int)); for (size_t i = 0; i < n; i++) o[i] = (int)lrintf(f[i]); return o; }

static int tlt_dense(const char *dir) {
    char p[1300]; snprintf(p, sizeof p, "%s/ss_flow.gguf", dir);
    TlFlow M; if (!tlf_open(&M, p)) return 1;
    float *meta = tlt_ref(dir, "d_meta.bin", 3); if (!meta) return 1;
    const int R = (int)meta[0], m = (int)meta[1], n = R * R * R, D = M.dim; const float t = meta[2];
    printf("fluxo denso: dim %d, %d cabecas de %d, %d blocos, entrada %d, saida %d, condicao %d x %d, grade %d^3 (resolucao no GGUF %d)\n", D, M.heads, M.hd, M.nblk, M.inc, M.outc, m, M.cond, R, M.res);
    float *x = tlt_ref(dir, "d_x.bin", (size_t)n * M.inc), *cond = tlt_ref(dir, "d_cond.bin", (size_t)m * M.cond);
    if (!x || !cond || M.res != R) { printf("  entradas ausentes ou resolucao diferente\n"); return 1; }
    int *co = xalloc((size_t)n * 3, sizeof(int));
    for (int i = 0; i < n; i++) { co[3 * i] = i / (R * R); co[3 * i + 1] = i / R % R; co[3 * i + 2] = i % R; }
    TlfProbe pr = { xalloc((size_t)6 * D, 4), xalloc((size_t)n * D, 4), xalloc((size_t)n * D, 4) };
    float *out = xalloc((size_t)n * M.outc, 4);
    if (!tlf_forward(&M, x, co, n, t, cond, m, out, &pr)) { printf("  FALHOU (a ida nao rodou)\n"); return 1; }
    int bad = 0;
    bad += tlt_cmp(dir, "modulacao do passo [6 x dim]", "d_ref_mod.bin", pr.mod, (size_t)6 * D);
    bad += tlt_cmp(dir, "entrada na largura do fluxo [n][dim]", "d_ref_emb.bin", pr.emb, (size_t)n * D);
    bad += tlt_cmp(dir, "depois do bloco 0 [n][dim]", "d_ref_blk0.bin", pr.blk0, (size_t)n * D);
    bad += tlt_cmp(dir, "saida (velocidade) [n][saida]", "d_ref_out.bin", out, (size_t)n * M.outc);
    float *sm = tlt_ref(dir, "d_samp_meta.bin", 6); if (!sm) return 1;
    const TlSampler S = { (int)sm[0], sm[1], sm[2], sm[3], sm[4], sm[5], 1e-5f };
    float *neg = xalloc((size_t)m * M.cond, 4);
    const TlfCall call = { &M, co, n, m, NULL };
    if (!tl_sample(tlf_call, (void *)&call, x, (size_t)n * M.inc, cond, neg, &S)) { printf("  FALHOU (o amostrador nao rodou)\n"); return 1; }
    snprintf(p, sizeof p, "amostrador: %d passos, guia %.1f em [%.1f, %.1f], reescala %.1f", S.steps, S.gs, S.lo, S.hi, S.rescale);
    bad += tlt_cmp(dir, p, "d_ref_sample.bin", x, (size_t)n * M.inc);
    return bad;
}
static int tlt_sparse(const char *dir) {
    char p[1300]; snprintf(p, sizeof p, "%s/slat_flow.gguf", dir);
    TlFlow M; if (!tlf_open(&M, p)) return 1;
    float *meta = tlt_ref(dir, "s_meta.bin", 3); if (!meta) return 1;
    const int n = (int)meta[0], m = (int)meta[1], nx = M.outc, nc = M.inc - M.outc; const float t = meta[2];
    printf("fluxo esparso: %d voxels, entrada %d (%d de ruido + %d colados), saida %d\n", n, M.inc, nx, nc, M.outc);
    float *x = tlt_ref(dir, "s_x.bin", (size_t)n * nx), *cc = tlt_ref(dir, "s_concat.bin", (size_t)n * nc), *cf = tlt_ref(dir, "s_coords.bin", (size_t)n * 3), *cond = tlt_ref(dir, "d_cond.bin", (size_t)m * M.cond);
    if (!x || !cc || !cf || !cond) return 1;
    int *co = tlt_ints(cf, (size_t)n * 3);
    float *out = xalloc((size_t)n * M.outc, 4);
    const TlfCall call = { &M, co, n, m, cc };
    if (!tlf_call((void *)&call, x, t, cond, out)) { printf("  FALHOU (a ida nao rodou)\n"); return 1; }
    return tlt_cmp(dir, "saida (velocidade) [n][saida]", "s_ref_out.bin", out, (size_t)n * M.outc);
}
static int tlt_dino(const char *dir) {
    char p[1300]; snprintf(p, sizeof p, "%s/dino.gguf", dir);
    TlDino M; if (!tld_open(&M, p)) return 1;
    float *meta = tlt_ref(dir, "i_meta.bin", 2); if (!meta) return 1;
    const int H = (int)meta[0], W = (int)meta[1], n = tld_tokens(&M, H, W);
    printf("codificador de imagem: dim %d, %d cabecas de %d, %d camadas, MLP %d, %d registros, patch %d, imagem %dx%d -> %d fichas\n", M.dim, M.heads, M.hd, M.layers, M.mlp, M.reg, M.patch, W, H, n);
    float *img = tlt_ref(dir, "i_img.bin", (size_t)H * W * 3); if (!img) return 1;
    float *out = xalloc((size_t)n * M.dim, 4);
    if (!tld_forward(&M, img, H, W, out)) { printf("  FALHOU (a ida nao rodou)\n"); return 1; }
    return tlt_cmp(dir, "fichas da imagem [n][dim]", "i_ref_out.bin", out, (size_t)n * M.dim);
}
static int tlt_ssdec(const char *dir) {
    char p[1300]; snprintf(p, sizeof p, "%s/ss_dec.gguf", dir);
    SdgFile g; if (!sdg_open(&g, p)) return 1;
    float *meta = tlt_ref(dir, "v_meta.bin", 1); if (!meta) return 1;
    const int R = (int)meta[0]; int Ro = 0, Co = 0;
    const SdgInfo *in = sdg_find(&g, "input_layer.weight"); if (!in) return 1;
    float *z = tlt_ref(dir, "v_z.bin", (size_t)R * R * R * (size_t)in->dim[0]); if (!z) return 1;
    float *out = tlv_ssdec(&g, z, R, &Ro, &Co);
    if (!out) { printf("decodificador da estrutura: FALHOU (nao rodou)\n"); return 1; }
    printf("decodificador da estrutura: latente %d^3 x %d -> %d^3 x %d\n", R, (int)in->dim[0], Ro, Co);
    return tlt_cmp(dir, "logitos de ocupacao [voxel][saida]", "v_ref_out.bin", out, (size_t)Ro * Ro * Ro * Co);
}
/* a referencia de coordenadas e indices vem em float: compara como inteiros exatos */
static int tlt_cmp_int(const char *dir, const char *what, const char *file, const int *a, size_t n) {
    float *b = tlt_ref(dir, file, n);
    if (!b) { printf("  %-52s FALHOU (sem referencia ou tamanho diferente)\n", what); return 1; }
    size_t bad = 0; for (size_t i = 0; i < n; i++) bad += (int)lrintf(b[i]) != a[i];
    printf("  %-52s %s  %zu de %zu diferentes\n", what, bad ? "FALHOU" : "OK    ", bad, n);
    free(b);
    return bad ? 1 : 0;
}
static int tlt_shape(const char *dir) {
    char p[1300]; snprintf(p, sizeof p, "%s/shape_dec.gguf", dir);
    FxDit F, T; if (!fxd_open(&F, p)) return 1;
    snprintf(p, sizeof p, "%s/tex_dec.gguf", dir); if (!fxd_open(&T, p)) return 1;
    float *meta = tlt_ref(dir, "p_meta.bin", 6); if (!meta) return 1;
    const int n = (int)meta[0], R = (int)meta[1], no = (int)meta[2], n1 = (int)meta[3], nv = (int)meta[4], nt = (int)meta[5];
    const int L = tls_width(&F.g, "from_latent.weight", 0);
    float *cf = tlt_ref(dir, "p_coords.bin", (size_t)n * 3), *z = tlt_ref(dir, "p_z.bin", (size_t)n * L), *tz = tlt_ref(dir, "p_tz.bin", (size_t)n * L);
    if (!cf || !z || !tz) return 1;
    int *co = tlt_ints(cf, (size_t)n * 3), bad = 0;
    TlsOut o, u, t;
    if (!tls_decode(&F, z, co, n, R, -1, NULL, &o)) { printf("decodificador de forma: FALHOU (nao rodou)\n"); return 1; }
    printf("decodificador esparso: %d voxels em %d^3 x %d -> %d voxels em %d^3 x %d (%d ampliacoes)\n", n, R, L, o.n, o.res, o.C, o.nsub);
    if (o.n != no || o.C != 7) { printf("  FALHOU: a referencia tem %d voxels\n", no); return 1; }
    bad += tlt_cmp_int(dir, "coordenadas dos voxels finais [n][3]", "p_ref_coords.bin", o.co, (size_t)o.n * 3);
    bad += tlt_cmp(dir, "saida da forma [n][7]", "p_ref_out.bin", o.f, (size_t)o.n * 7);
    for (int i = 0; i < o.n; i++) for (int a = 3; a < 6; a++) o.f[(size_t)i * 7 + a] += 1.0f;      /* o mesmo deslocamento das marcas que a referencia usa na malha */
    TlsMesh m; tls_mesh(o.co, o.f, o.n, o.res, &m);
    if (m.nv != nv || m.nt != nt) { printf("  malha: FALHOU, %d vertices e %d triangulos, referencia %d e %d\n", m.nv, m.nt, nv, nt); bad++; }
    else { bad += tlt_cmp(dir, "vertices da malha [nv][3]", "p_ref_verts.bin", m.v, (size_t)m.nv * 3); bad += tlt_cmp_int(dir, "triangulos da malha [nt][3]", "p_ref_tris.bin", m.t, (size_t)m.nt * 3); }
    if (!tls_decode(&F, z, co, n, R, 1, NULL, &u) || u.n != n1) { printf("  so as coordenadas depois de 1 ampliacao: FALHOU\n"); bad++; }
    else bad += tlt_cmp_int(dir, "coordenadas depois de 1 ampliacao [n][3]", "p_ref_up1.bin", u.co, (size_t)u.n * 3);
    if (!tls_decode(&T, tz, co, n, R, -1, &o, &t) || t.n != o.n || t.C != 6) { printf("  decodificador de material guiado: FALHOU\n"); bad++; }
    else bad += tlt_cmp(dir, "saida do material, filhos guiados [n][6]", "p_ref_tex.bin", t.f, (size_t)t.n * 6);
    return bad;
}
static int tlt_selftest(const char *dir) {
    int bad = 0;
    bad += tlt_dino(dir); bad += tlt_dense(dir); bad += tlt_sparse(dir); bad += tlt_ssdec(dir); bad += tlt_shape(dir);
    printf("RESULTADO: %s\n", bad ? "FALHOU" : "todos passaram");
    return bad ? 1 : 0;
}

static int trellis_main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);      /* quem acompanha por um cano (studio make-object) ve cada etapa na hora */
    fxv.tried = 1;      /* o caminho Vulkan do FLUX so sabe pesos Q4_K/Q5_K: aqui nao serve, e abrir o Vulkan tomaria VRAM da CUDA */
    if (argc >= 3 && !strcmp(argv[0], "image")) return tlg_image(argv[1], argv[2]);
    if (argc >= 3 && !strcmp(argv[0], "structure")) return tlg_structure(argc - 1, argv + 1);
    if (argc >= 3 && !strcmp(argv[0], "generate")) return tlg_generate(argc - 1, argv + 1);
    if (argc >= 3 && !strcmp(argv[0], "gpucheck") && !strcmp(argv[1], "image")) return tlg_gpucheck_image(argv[2], argc >= 4 ? atoi(argv[3]) : 512);
    if (argc >= 1 && !strcmp(argv[0], "gpucheck")) return tlg_gpucheck(argc >= 2 ? atoi(argv[1]) : 512, argc >= 3 ? atoi(argv[2]) : 320, argc >= 4 && !strcmp(argv[3], "card"));
    if (argc >= 2 && !strcmp(argv[0], "deccheck")) return tlg_deccheck(argv[1]);
    if (argc >= 3 && !strcmp(argv[0], "convert")) return tlc_convert(argv[1], argv[2]);
    if (argc >= 2 && !strcmp(argv[0], "selftest")) return tlt_selftest(argv[1]);
    if (argc >= 3 && !strcmp(argv[0], "check") && !strcmp(argv[1], "dino")) {      /* so o cabecalho: formas e chaves */
        TlDino M; if (!tld_open(&M, argv[2])) return 1;
        printf("codificador de imagem: dim %d, %d cabecas de %d, %d camadas, MLP %d, %d registros, patch %d, theta %.1f, eps %.1e\n", M.dim, M.heads, M.hd, M.layers, M.mlp, M.reg, M.patch, M.theta, M.eps);
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[0], "check") && !strcmp(argv[1], "flow")) {
        TlFlow M; if (!tlf_open(&M, argv[2])) return 1;
        printf("fluxo: dim %d, %d cabecas de %d, %d blocos, entrada %d, saida %d, condicao %d, MLP %d, resolucao %d\n", M.dim, M.heads, M.hd, M.nblk, M.inc, M.outc, M.cond, M.mlp, M.res);
        return 0;
    }
    fprintf(stderr, "uso: katana trellis image <foto> <saida.png>                    o recorte que o codificador de imagem vai ver\n     katana trellis structure <foto> <prefixo> [--seed N] [--steps N]      a primeira etapa: latente da estrutura (e ocupacao, com o decodificador)\n     katana trellis generate <foto> <prefixo> [--mode 512|1024] [--seed N] [--steps N] [--structure sphere|<coords.bin>] [--no-material]      ate a malha pesada (.obj, .glb com cor por vertice)\n     katana trellis gpucheck [fichas] [fichas da condicao] [card]      a rede da estrutura, placa contra CPU (card: so a placa)\n     katana trellis gpucheck image <foto> [512|1024]            o codificador de imagem, placa contra CPU\n     katana trellis deccheck <prefixo>      os decodificadores de forma e material com os latentes guardados (--resume), placa contra CPU\n     katana trellis convert <arquivo.safetensors> <saida.gguf>\n     katana trellis check dino|flow <arquivo.gguf>      so o cabecalho: formas e chaves\n     katana trellis selftest <pasta de tools/trellis/selftest.sh>\n(docs/trellis.md: o gerador de objetos 3D a partir de uma foto ainda nao gera uma malha; so estas pecas existem)\n");
    return 1;
}
