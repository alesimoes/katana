/* ---------- math/all.c: a matematica avancada (ferramenta AdvancedMath, docs/math.md), na ordem em que as partes dependem ----------
 * Incluido por src/katana.c e pelo teste isolado tools/mathtest/main.c (o modulo nao depende do resto do katana).
 * O katana compila com -ffast-math; aqui as contas precisam de NaN, infinito e ordem das somas como escritas. */
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "core.c"       /* alocador contado, prazo, saida, JSON dos argumentos */
#include "bigint.c"     /* inteiros grandes e racionais exatos, avaliador de expressoes numericas */
#include "ntheory.c"    /* primalidade, fatoracao, logaritmo discreto, raizes modulares, contagem de primos */
#include "poly.c"       /* polinomios em Q, Z e F_p; fatoracao; resultante; raizes numericas */
#include "ops_nt.c"     /* operacoes da ferramenta: teoria dos numeros */
#include "expr.c"       /* expressoes simbolicas: forma canonica, leitura, impressao, derivada */
#include "calculus.c"   /* integracao simbolica, series, limites, integral numerica */
#include "ops_calc.c"   /* operacoes: simbolico, polinomios, calculo, EDOs */
#include "ec.c"         /* curvas elipticas sobre F_p e Q */
#include "lattice.c"    /* reticulados: LLL, SVP/CVP, Hermite, Smith, relacoes inteiras */
#include "algebra.c"    /* grupos de permutacoes, permutacoes, GF(p^k), (Z/n)^* */
#include "logic.c"      /* SAT (CDCL), tautologia, equivalencia, tabela verdade, Quine-McCluskey */
#include "codes.c"      /* entropia, capacidade, Huffman, Hamming, Reed-Solomon, BCH, LDPC */
#include "opt.c"        /* LP exato, programacao inteira, QP convexo */
#include "tensor.c"     /* curvatura (Christoffel, Riemann, Ricci), einsum */
#include "groebner.c"   /* polinomios em varias variaveis, bases de Groebner, sistemas polinomiais */
#include "tool.c"       /* tabela de operacoes, entrada da ferramenta, autoteste */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
