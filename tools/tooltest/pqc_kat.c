/* Confere ML-KEM, ML-DSA e SLH-DSA (src/compute/pq_*.c) com os vetores oficiais do NIST (servidor ACVP), convertidos por
 * pqc_vectors.py. Programa a parte: inclui so os arquivos de criptografia pos-quantica, sem o resto do katana.
 * Uso: pqc_kat <vetores.txt> [filtro de tipo, ex. slh-] [maximo de casos lentos por conjunto]. Ver pqc_kat.sh. */
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
static void die(const char *m) { fprintf(stderr, "die: %s\n", m); exit(2); }
#include "../../src/compute/cybase.c"
#include "../../src/compute/hash.c"
#include "../../src/compute/kdf.c"
#include "../../src/compute/pq_hash.c"
#include "../../src/compute/pq_mlkem.c"
#include "../../src/compute/pq_mldsa.c"
#include "../../src/compute/pq_slhdsa.c"

/* valor da chave key na linha (termina em espaco); NULL se nao houver */
static const char *field(const char *line, const char *key, size_t *len) {
    char pat[40]; snprintf(pat, sizeof pat, " %s=", key);
    const char *p = strstr(line, pat);
    if (!p) return NULL;
    p += strlen(pat); *len = strcspn(p, " \n");
    return p;
}
static unsigned char *hexf(const char *line, const char *key, size_t *n) {
    size_t l; const char *p = field(line, key, &l);
    *n = 0;
    if (!p || (l == 1 && p[0] == '-')) return calloc(1, 1);
    unsigned char *b = malloc(l / 2 + 1);
    for (size_t i = 0; i + 1 < l; i += 2) { unsigned v; sscanf(p + i, "%2x", &v); b[i / 2] = (unsigned char)v; }
    *n = l / 2;
    return b;
}
static void strf(const char *line, const char *key, char *out, size_t cap) {
    size_t l; const char *p = field(line, key, &l);
    snprintf(out, cap, "%.*s", p ? (int)l : 0, p ? p : "");
}
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: pqc_kat vectors.txt [kind-prefix] [max slow cases per set]\n"); return 2; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 2; }
    const char *filter = argc > 2 ? argv[2] : ""; const int maxslow = argc > 3 ? atoi(argv[3]) : 1 << 30;
    char *line = NULL; size_t cap = 0; int total = 0, fail = 0, skipped = 0;
    struct { char key[64]; int n, bad; } st[160]; int ns = 0;
    while (getline(&line, &cap, f) > 0) {
        char kind[24], set[24], tc[16], iface[16], ph[20], key[64]; int ok = 0;
        sscanf(line, "%23s", kind);
        if (strncmp(kind, filter, strlen(filter))) continue;
        strf(line, "set", set, sizeof set); strf(line, "tc", tc, sizeof tc); strf(line, "iface", iface, sizeof iface); strf(line, "ph", ph, sizeof ph);
        snprintf(key, sizeof key, "%s %s", kind, set);
        int si = 0; while (si < ns && strcmp(st[si].key, key)) si++;
        if (si == ns) { snprintf(st[ns].key, sizeof st[ns].key, "%s", key); st[ns].n = st[ns].bad = 0; ns++; }
        size_t n1, n2, n3, n4, n5, n6;
        if (!strncmp(kind, "kem-", 4)) {
            MlkemP p; mlkem_params(atoi(set), &p);
            unsigned char ek[1568], dk[3168], c[1568], K[32];
            if (!strcmp(kind, "kem-keygen")) {
                unsigned char *d = hexf(line, "d", &n1), *z = hexf(line, "z", &n2), *e = hexf(line, "ek", &n3), *k = hexf(line, "dk", &n4);
                mlkem_keygen_internal(&p, d, z, ek, dk);
                ok = n3 == mlkem_ek_len(&p) && n4 == mlkem_dk_len(&p) && !memcmp(ek, e, n3) && !memcmp(dk, k, n4);
                free(d); free(z); free(e); free(k);
            } else if (!strcmp(kind, "kem-encap")) {
                unsigned char *e = hexf(line, "ek", &n1), *m = hexf(line, "m", &n2), *cc = hexf(line, "c", &n3), *k = hexf(line, "k", &n4);
                mlkem_encaps_internal(&p, e, m, c, K);
                ok = mlkem_ek_check(&p, e, n1) && n3 == mlkem_ct_len(&p) && !memcmp(c, cc, n3) && !memcmp(K, k, 32);
                free(e); free(m); free(cc); free(k);
            } else if (!strcmp(kind, "kem-decap")) {
                unsigned char *d = hexf(line, "dk", &n1), *cc = hexf(line, "c", &n2), *k = hexf(line, "k", &n3);
                ok = mlkem_decaps(&p, d, n1, cc, n2, K) && !memcmp(K, k, 32);
                free(d); free(cc); free(k);
            } else if (!strcmp(kind, "kem-ekcheck")) {
                unsigned char *e = hexf(line, "ek", &n1); size_t l; const char *o = field(line, "ok", &l);
                ok = mlkem_ek_check(&p, e, n1) == (o[0] == '1'); free(e);
            } else if (!strcmp(kind, "kem-dkcheck")) {
                unsigned char *d = hexf(line, "dk", &n1); size_t l; const char *o = field(line, "ok", &l);
                ok = mlkem_dk_check(&p, d, n1) == (o[0] == '1'); free(d);
            }
        } else if (!strcmp(kind, "dsa-keygen")) {
            MldsaP p; mldsa_params(atoi(set), &p);
            unsigned char *s = hexf(line, "seed", &n1), *pk = hexf(line, "pk", &n2), *sk = hexf(line, "sk", &n3), mypk[2592], mysk[4896];
            mldsa_keygen_internal(&p, s, mypk, mysk);
            ok = n2 == mldsa_pk_len(&p) && n3 == mldsa_sk_len(&p) && !memcmp(pk, mypk, n2) && !memcmp(sk, mysk, n3);
            free(s); free(pk); free(sk);
        } else if (!strcmp(kind, "slh-keygen")) {
            const SlhP *p = slh_params(set);
            if (strchr(set, 's') == set + strlen(set) - 1 && st[si].n >= maxslow) { skipped++; continue; }
            unsigned char *a = hexf(line, "skseed", &n1), *b = hexf(line, "skprf", &n2), *c = hexf(line, "pkseed", &n3), *sk = hexf(line, "sk", &n4), *pk = hexf(line, "pk", &n5), mysk[128], mypk[64];
            slh_keygen_internal(p, a, b, c, mysk, mypk);
            ok = n4 == (size_t)4 * p->n && !memcmp(sk, mysk, n4) && !memcmp(pk, mypk, n5);
            free(a); free(b); free(c); free(sk); free(pk);
        } else {
            const int slh = !strncmp(kind, "slh-", 4), gen = !strcmp(kind + 4, "siggen"), internal = !strcmp(iface, "internal");
            const SlhP *sp = slh ? slh_params(set) : NULL; MldsaP dp; if (!slh) mldsa_params(atoi(set), &dp);
            if (slh && gen && set[strlen(set) - 1] == 's' && st[si].n >= maxslow) { skipped++; continue; }
            unsigned char *pk = hexf(line, "pk", &n1), *sk = hexf(line, "sk", &n2), *msg = hexf(line, "msg", &n3), *mu = hexf(line, "mu", &n4), *ctx = hexf(line, "ctx", &n5), *sig = hexf(line, "sig", &n6);
            unsigned char *fm = NULL; size_t fn = 0; const unsigned char *mm = msg; size_t mn = n3;
            if (!internal) { fm = pq_format_msg(msg, n3, ctx, n5, strcmp(ph, "none") ? ph : NULL, &fn); mm = fm; mn = fn; }
            if (!internal && !fm) ok = 0;
            else if (gen) {
                size_t rn; unsigned char *rnd = hexf(line, "rnd", &rn), zero[32] = {0};
                const size_t sl = slh ? slh_sig_len(sp) : mldsa_sig_len(&dp); unsigned char *my = malloc(sl);
                if (slh) slh_sign_internal(sp, mm, mn, sk, rn ? rnd : NULL, my);
                else mldsa_sign_internal(&dp, sk, mm, mn, n4 ? mu : NULL, rn ? rnd : zero, my);
                ok = n6 == sl && !memcmp(my, sig, sl);
                free(my); free(rnd);
            } else {
                size_t l; const char *o = field(line, "ok", &l);
                const int v = slh ? slh_verify_internal(sp, mm, mn, sig, n6, pk) : mldsa_verify_internal(&dp, pk, mm, mn, n4 ? mu : NULL, sig, n6);
                ok = v == (o[0] == '1');
            }
            free(pk); free(sk); free(msg); free(mu); free(ctx); free(sig); free(fm);
        }
        total++; st[si].n++;
        if (!ok) { fail++; st[si].bad++; if (st[si].bad <= 3) printf("FAIL %s %s tc=%s iface=%s ph=%s\n", kind, set, tc, iface, ph); }
        fflush(stdout);
    }
    for (int i = 0; i < ns; i++) if (st[i].n) printf("%-28s %4d cases, %d failed\n", st[i].key, st[i].n, st[i].bad);
    printf("total: %d cases, %d failed, %d slow cases skipped\n", total, fail, skipped);
    return fail != 0;
}
