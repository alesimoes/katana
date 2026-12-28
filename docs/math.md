# Advanced mathematics (`src/math/`, tool `AdvancedMath`)

The upper layer of katana's mathematics: algebra, number theory, symbolic calculus, elliptic curves, lattices, logic, codes,
optimization and differential geometry, computed exactly in C inside the binary, with no third-party library. The basic and
numeric layer (expression calculator, statistics, numeric linear algebra, FFT, numeric ODE/PDE, local optimization) lives in
`src/compute/` (another branch). This module carries its own big integers and rationals, so it does not depend on that one;
merging the two big-integer cores is a follow-up.

The depth matrix (base, upper and research level, and what is implemented and tested, catalog only, or out) is in
[`docs/compute/math-levels.md`](compute/math-levels.md).

## Using it

One tool, called by name: `AdvancedMath(op, ...)`. The prompt carries only the short signature. A call with no `op`
returns every operation with its arguments, grouped by area. The arguments of the operation go at the top level or inside
`input` (an object, or a text holding JSON). An unknown op gets the closest name back ("did you mean ...").

```
katana tool AdvancedMath '{"op":"factor","n":"2^67-1"}'
katana tool AdvancedMath '{"op":"integrate","expr":"(3*x+5)/((x-1)^2*(x^2+4))"}'
katana tool AdvancedMath '{"op":"ec_order","a":-3,"b":5,"p":"10^15+37"}'
katana mathtest            # the whole self test (-v shows every case)
katana mathtest lll '{"basis":[[1,1,1],[-1,0,2],[3,5,6]]}'
```

Numbers may be written as expressions (`2^127-1`, `10^15+37`, `0x...`, `100!`). Symbolic expressions use `+ - * / ^`,
`sqrt`, `exp`, `log`, `sin`, `cos`, `tan`, their inverses and hyperbolics, `abs`, `pi` and `e`.

### Limits and errors

- Time: `time_ms` per call (default `KATANA_MATH_MS` or 20000, at most 120000). It counts the CPU time of the calling thread,
  so a busy machine does not cut a computation short; wall time is capped at four times the limit.
- Memory: every allocation goes through one counted allocator, capped by `KATANA_MATH_MB` (default 1024). Reaching the cap,
  or the time limit, ends the call through `longjmp` and frees everything that call allocated.
- Every error starts with `error:`, says what to change (a smaller input, a larger `time_ms`, the argument that is missing),
  and is followed by the operation's usage line. Partial output (for example the factors found before the time ran out)
  is kept after the error.
- `KATANA_MODULES=-math` turns the tool off and removes it from the tool list.

### Checked results

Results that could be wrong are checked before they are shown, and the output says so:
antiderivatives are differentiated and compared at five points; ODE solutions are substituted back into the equation;
SAT models are evaluated against every clause; Reed-Solomon and BCH decoding recompute the syndromes; LLL-found minimal
polynomials and integer relations must agree at two precisions and the minimal polynomial must be irreducible;
the elliptic-curve point count is the only multiple of the point orders in the Hasse interval. Anything numeric is marked
numeric; a curvature component that only vanishes numerically is reported as such.

## Operations

| Area | Ops | Methods |
|---|---|---|
| number theory | `isprime`, `factor`, `next_prime`, `prev_prime`, `prime_pi`, `nth_prime`, `primes`, `divisors`, `totient`, `powmod`, `invmod`, `gcd`, `crt`, `order`, `primitive_root`, `jacobi`, `sqrtmod`, `dlog`, `continued_fraction`, `pell` | deterministic Miller-Rabin below 2^64, BPSW, Lucas-Lehmer, Pocklington certificates; trial division, Pollard rho (Brent), p-1, ECM (Montgomery curves, two stages); Pohlig-Hellman with baby-step giant-step; Tonelli-Shanks, Hensel lifting, CRT; Lucy's prime-counting; segmented sieve |
| symbolic | `simplify`, `expand`, `evaluate` | canonical expression trees (flattened, ordered, like terms merged, exact rationals), exact values of functions at rational multiples of pi |
| calculus | `diff`, `integrate`, `series`, `limit`, `ode` | integration by table with linear arguments, partial fractions over Q (log/atan terms and reduction for powers of quadratics), polynomial times exp/sin/cos, trig products, substitution, parts; double-exponential quadrature (tanh-sinh, exp-sinh, sinh-sinh) for definite integrals; truncated power series with symbolic coefficients and log terms; limits from Laurent series; ODEs with constant coefficients of any order (undetermined coefficients), first-order linear, separable, Cauchy-Euler, initial conditions |
| polynomials | `factor_poly`, `roots`, `poly_gcd`, `poly_div`, `resultant`, `discriminant`, `partial_fractions`, `groebner`, `solve_system` | Yun square-free, Cantor-Zassenhaus over GF(p), Hensel lifting and Zassenhaus recombination over Q, Aberth roots; Buchberger with the product criterion (lex, grlex, grevlex), reduced bases, ideal membership, zero-dimensional systems by lex basis and root extension |
| elliptic curves | `ec_info`, `ec_add`, `ec_mul`, `ec_order`, `ec_dlog`, `ec_torsion`, `ec_add_q` | affine group law over GF(p) and Q; Legendre-symbol count for small p, Shanks-Mestre with the quadratic twist up to p ~ 2^80; point order from the factored group order; ECDLP through the generic Pohlig-Hellman; torsion over Q by Nagell-Lutz and Mazur |
| lattices | `lll`, `svp`, `cvp`, `hnf`, `snf`, `integer_relation`, `minpoly` | exact LLL over rationals; Fincke-Pohst enumeration for shortest and closest vectors (dimension up to 60); Hermite and Smith normal forms (abelian group structure); integer relations and minimal polynomials by LLL at double precision |
| algebra | `perm_group`, `perm`, `gf`, `unit_group` | deterministic Schreier-Sims (order, base, orbits, membership); permutation product, inverse, order, sign, cycle type; GF(p^k) with a given or found irreducible modulus (add, mul, div, inverse, power, order, minimal polynomial, trace, norm); structure of (Z/n)^* |
| logic | `sat`, `tautology`, `equivalent`, `truth_table`, `simplify_bool` | CDCL (two watched literals, first-UIP learning, VSIDS heap, phase saving, Luby restarts), DIMACS or formulas through Tseitin; Quine-McCluskey with exact cover |
| information and codes | `entropy`, `capacity`, `huffman`, `hamming`, `reed_solomon`, `bch`, `ldpc` | Shannon, Renyi-2 and min-entropy, KL divergence; BSC/BEC/AWGN capacity and Blahut-Arimoto; Huffman; Hamming(2^r-1); Reed-Solomon over GF(2^m) or GF(p) with Berlekamp-Massey, Chien and Forney; binary BCH from cyclotomic cosets; LDPC sum-product |
| optimization | `lp`, `ilp`, `qp` | two-phase rational simplex with Bland's rule (exact fractions); branch and bound over the exact LP (integer, binary, mixed); convex QP by active set |
| geometry | `curvature`, `einsum` | metric inverse, Christoffel symbols, Riemann, Ricci, scalar and Gaussian curvature, geodesic equations; numeric Einstein-notation contraction |

## Design

- `src/math/all.c` includes the parts in dependency order; `src/katana.c` includes `all.c` and `src/tools/advancedmath.c`
  (the tool wrapper). The module does not use anything from the rest of katana, so `tools/mathtest/build.sh` compiles it
  alone with the same self test.
- Symbol prefixes are `x*` (`xm_`, `xz_`, `xq_`, `xe_`, `xo_`, ...): nothing collides with the engine.
- katana is compiled with `-ffast-math`; the module is wrapped in `#pragma GCC optimize("no-fast-math")` and tests NaN and
  infinity by their bits, because symbolic evaluation and quadrature rely on them.
- Each area adds its operation rows (`XM_OPS_*`) and its known-answer tests (`XM_TESTS_*`) in its own file; `tool.c`
  joins the tables. A test passes when the output contains the expected text and is not an error.
- Self test: 233 known-answer cases (`katana mathtest`), also run by `tools/tooltest/advancedmath.sh`, which checks the
  tool path (arguments at the top level and in `input`, op suggestions, errors, `KATANA_MODULES=-math`).

## Known gaps

The research-level items in the matrix are not implemented in AdvancedMath: SEA point counting, the number field sieve
(Schoof and the quadratic sieve exist as study code in the advanced cryptography lab, `src/advcrypto/adv_schoof.c` and
`adv_qsieve.c`, not as AdvancedMath operations), ECPP, index calculus, the Risch algorithm, van Hoeij factoring, F4/F5, multivariate polynomial gcd and
factorization, BKZ, multi-precision PSLQ, SMT, interior-point and semidefinite programming, differential forms.
Visible consequences today: integrals whose denominator has an irreducible factor of degree 3 or more over Q are not
done (no RootSum); limits that need Puiseux series fail with a message; multivariate rational expressions (curvature of
metrics with parameters) come out correct but not reduced to a single fraction; factoring over Q is exponential in the
worst case (Zassenhaus recombination); real solutions of polynomial systems are numeric.
