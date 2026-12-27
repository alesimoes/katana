# The calculation engine (`src/compute/`, tool `Calc`)

A language model is unreliable at arithmetic. `Calc` lets it write the expression and get the value computed inside the
katana binary: no Python, no external program, no third-party library. It is on by default, listed by name in the prompt
(not declared, so it costs one signature and one line in "How to work") and available on the command line:

```
./katana tool Calc '{"expression": "a = 19.99*3; a*(1 + 8/100)"}'
./katana tool Calc '{"expression": "pi", "digits": 50}'
./katana tool Calc '{"expression": "help(\"calculus\")"}'
```

Arguments: `expression`; `digits` (significant digits for results that are not exact, up to 10000); `timeout_ms`
(default 10000, up to 120000). `help()` lists every function by group, `help("group")` shows the arguments, `help("name")` one of them.

## Rules of the language

- Steps are separated by `;` or a new line. `name = value` keeps a value, `f(x) = expression` defines a function (recursion is
  allowed, `if(condition, a, b)` evaluates only the chosen side). `#` starts a comment.
- **Literals are exact**: `0.1 + 0.2` is exactly `0.3`. A result stays an integer or a fraction for as long as the operations allow, and
  becomes a double (about 16 digits) or, with `digits` or `N(expression, digits)`, a decimal of the chosen precision. A decimal that ends is
  shown as a decimal; a fraction is shown with its approximate value; `frac(x)` always gives the fraction and `full(n)` every digit of a long integer.
- `^` is power (right-associative, before the sign: `-2^2` is -4), `%` after a number is percent (`15% of 80`), between two values it is the
  floor remainder, `//` is floor division, `!` factorial. Angles are in radians; `30 deg` works.
- Lists and matrices use brackets; indexes start at 0 and may be negative. Results with several parts are records: `eig(A).values`.
- What has two readings is refused with the way to write each one: `1/2x`, `200 + 15%`, `1,234`.
- A single letter without a value is symbolic; any other unknown name is an error with the closest names.
- Random numbers start from the same seed in every call, so a result can be repeated; `seed(n)` changes it.

## What it does

| Group | Functions |
|---|---|
| numbers | big integers, exact fractions, decimals up to 10000 digits, complex, bases, bit operations, continued fractions |
| number theory | `isprime`, `factor`, `nextprime`, `primepi`, `modpow`, `modinv`, `egcd`, `crt`, `totient`, `order`, `primroot`, `sqrtmod`, `dlog`, ... |
| finite fields | polynomials over GF(p), GF(p^n), GF(2^n), matrices modulo a prime |
| combinatorics | `binomial`, `perm`, `multinomial`, `fib`, `catalan`, `bell`, `stirling1`, `stirling2`, `partitions`, `bernoulli`, ... |
| statistics, probability | descriptive, `linreg`, `polyfit`, `ttest`, `chi2test`; pdf, cdf and inverse of 8 distributions; `montecarlo`, `mcintegral` |
| matrices | exact `det`, `inv`, `solve`, `rref`, `lu`, `nullspace`, `charpoly`; numeric `qr`, `svd`, `eig`, `cholesky`, `lstsq`, `pinv`, `expm`; sparse `spsolve` |
| algebra | `simplify`, `expand`, `factor`, `subst`, `coeffs`, `polydiv`, `polygcd` |
| calculus | `diff`, `integral` (closed form or numeric, infinite limits), `limit`, `taylor`, `sum`, `prod`, `grad`, `jacobian`, `hessian` |
| equations | `solve` (exact for linear and quadratic, systems, numeric search), `roots` |
| optimization | `minimize`, `maximize`, `linprog` and `linprogmax` (exact simplex), `fit` (least squares of any model) |
| differential equations | `ode` (adaptive Runge-Kutta), `odestiff`, `heat`, `wave`, `poisson` |
| signals | `fft` (any length), `ifft`, `convolve`, `interp`, `spline`, `interpoly`, `trapz` |
| units, dates, finance | `5 km + 300 m to mile`, `25 degC to degF`, `constant("...")`; `days`, `workdays`, `addmonths`, `age`, ...; `pmt`, `pv`, `fv`, `npv`, `irr` |

## Files

`base.c` (errors, deadline, memory arena), `bigint.c`, `bigfloat.c`, `value.c` (value types and arithmetic between them), `parse.c` (text to tree),
`symbolic.c`, `numtheory.c`, `linalg.c`, `units.c`, `stats.c`, `numeric.c`, `calculus.c` (functions that receive the expression, not its value),
`funcs.c` (table of the other functions), `eval.c` (evaluator and `kc_run`). `src/tools/calc.c` is the tool. The `algo_*.c` files in the same
folder belong to `RunAlgorithm` and `AlgorithmRef` (`docs/tools.md`). To add a function: write it in `funcs.c` and add its row to `kc_tab`; `help`, the
argument check and the error messages come from the row.

These files are compiled with `no-fast-math` (a pragma in `base.c`, closed in `eval.c`): the rest of the program uses `-ffast-math`, which
breaks infinities and the order of operations that some of these methods need.

## Limits and errors

Each call has its own memory arena (384 MB at most) and deadline; both are checked inside the long loops, and everything is freed at the end. Integers go up
to 4,000,000 bits. Every error starts with `error: ` and has a `Next:` part that says what to do; results of earlier steps are kept after the error.

Known limits:

- Special functions, statistics, matrices with decompositions, integrals and equations are computed in double precision even when `digits` is given;
  only the elementary functions, `gamma`, `zeta`, `erf` and constants follow `digits`.
- `integral(f, x)` finds common closed forms (polynomials, rational functions with linear and quadratic factors, products with `exp`, `sin`, `cos`, `ln`, simple substitutions);
  there is no general algorithm behind it, and it says so when it finds nothing.
- `isprime` above 64 bits is a probable-prime test and the result carries a note. `factor` is for numbers whose second largest prime has up to about 13
  digits; beyond that it usually reaches the time limit.
- `minimize`, `fit` and systems in `solve` find one local answer from the starting point; the note says so.
- Convergence of an infinite sum or of an improper integral is judged numerically: it can refuse something that converges very slowly.
- `heat`, `wave` and `poisson` are second-order schemes on a regular grid, one space dimension (two for `poisson`), fixed boundary values.
- Dates have no time zones (`now()` is local time, `unixtime` and `fromunix` are UTC) and `workdays` knows no holidays.

## Test

`python3 tools/tooltest/calc.py ./katana [seed] [cases]` compares the tool with python3 (`fractions`, `decimal`, `math`, `cmath`, `statistics`, `datetime`) on
random cases, checks the numeric methods against known values, and checks that every error says what to do next. No model is needed.
