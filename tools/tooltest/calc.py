#!/usr/bin/env python3
# Teste da ferramenta Calc (src/compute/) contra o python3 (fractions, math, cmath, decimal, statistics, datetime), com casos aleatorios.
# Uso: python3 tools/tooltest/calc.py /caminho/do/katana [semente] [casos por grupo]
import cmath, datetime, decimal, itertools, json, math, os, random, re, statistics, subprocess, sys, tempfile
from fractions import Fraction as F

K = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else sys.exit("usage: calc.py /path/to/katana [seed] [cases]")
SEED = int(sys.argv[2]) if len(sys.argv) > 2 else random.randrange(10**6)
N = int(sys.argv[3]) if len(sys.argv) > 3 else 60
R = random.Random(SEED)
sys.set_int_max_str_digits(0)
tmp = tempfile.mkdtemp(); env = dict(os.environ, KATANA_LOG=os.path.join(tmp, "log"), KATANA_MEM=os.path.join(tmp, "mem"))
cases = []      # (grupo, argumentos, conferencia)


def add(group, expr, check, **kw):
    cases.append((group, dict(expression=expr, **kw), check))


def parse(s):
    """texto do resultado -> int/Fraction/complex/bool/lista/str"""
    s = re.sub(r"\nnote: .*", "", s, flags=re.S).strip()
    s = re.sub(r" \((approx; frac\(x\) gives the exact fraction|(approx|=) [^()]*)\)$", "", s)
    pos = 0

    def item():
        nonlocal pos
        while s[pos] in " \n":
            pos += 1
        if s[pos] in "[{":
            close = "]" if s[pos] == "[" else "}"; rec = close == "}"; pos += 1; out = {} if rec else []
            while True:
                while s[pos] in " \n,":
                    pos += 1
                if s[pos] == close:
                    pos += 1; return out
                if rec:
                    m = re.match(r"(\w+): ", s[pos:]); pos += m.end(); out[m[1]] = item()
                else:
                    out.append(item())
        m = re.compile(r'"[^"]*"|[^,\]}\n]+').match(s, pos); pos = m.end(); return scalar(m[0].strip())
    if s[:1] in "[{":
        v = item()
        assert not s[pos:].strip(), "sobra: " + s[pos:]
        return v
    return scalar(s)


def scalar(t):
    if t in ("true", "false"):
        return t == "true"
    if re.fullmatch(r"-?\d+", t):
        return int(t)
    if re.fullmatch(r"-?\d+/\d+", t) or re.fullmatch(r"-?\d*\.?\d+(e[+-]?\d+)?", t):
        return F(t)
    if re.fullmatch(r"[-+0-9.e]*i", t):
        return complex(re.sub(r"(^|[+-])j$", r"\g<1>1j", t.replace("i", "j")))
    return t.strip('"')


def num(x):
    return x if isinstance(x, complex) else float(x)


def near(want, tol=1e-12, abs_=1e-13):
    def f(got, w=want):
        if isinstance(w, (list, tuple)):
            return isinstance(got, list) and len(got) == len(w) and all(f(a, b) for a, b in zip(got, w))
        if isinstance(w, dict):
            return all(f(got[k], w[k]) for k in w)
        return abs(num(got) - w) <= tol * abs(w) + abs_
    return f


def eq(want):
    def f(got, w=want):
        if isinstance(w, list):
            return isinstance(got, list) and len(got) == len(w) and all(f(a, b) for a, b in zip(got, w))
        return got == w
    return f


def digits_eq(want, d):      # want: Decimal com folga
    return lambda got, raw: abs(decimal.Decimal(raw.split("\n")[0]) - want) <= abs(want) * decimal.Decimal(10) ** (1 - d)


def rint(b):
    return R.getrandbits(R.randint(1, b)) * R.choice((1, -1))


def lit(x):
    x = F(x); return "(%d/%d)" % (x.numerator, x.denominator) if x.denominator != 1 else "(%d)" % x


def mat(a):
    return "[" + ", ".join("[" + ", ".join(lit(x) for x in r) + "]" for r in a) + "]"


def vec(v):
    return "[" + ", ".join(repr(x) if isinstance(x, float) else lit(x) for x in v) + "]"


def mm(a, b):
    return [[sum(x * y for x, y in zip(r, c)) for c in zip(*b)] for r in a]


def det(a):
    a = [list(map(F, r)) for r in a]; n = len(a); d = F(1)
    for c in range(n):
        p = next((i for i in range(c, n) if a[i][c]), None)
        if p is None:
            return F(0)
        if p != c:
            a[p], a[c] = a[c], a[p]; d = -d
        d *= a[c][c]
        for i in range(c + 1, n):
            k = a[i][c] / a[c][c]; a[i] = [x - k * y for x, y in zip(a[i], a[c])]
    return d


def trial(n):
    f = []; p = 2
    while p * p <= n:
        e = 0
        while n % p == 0:
            n //= p; e += 1
        if e:
            f.append([p, e])
        p += 1
    return f + ([[n, 1]] if n > 1 else [])


# ---------------- inteiros e racionais ----------------
for _ in range(N):
    b = R.choice((8, 64, 70, 400, 5000)); x, y = rint(b), rint(R.choice((8, 40, 64, b)))
    add("int", f"({x}) + ({y})", eq(x + y)); add("int", f"({x}) - ({y})", eq(x - y)); add("int", f"({x}) * ({y})", eq(x * y))
    if y:
        add("int", f"divmod({x}, {y})", eq([x // y, x % y])); add("int", f"gcd({x}, {y})", eq(math.gcd(x, y)))
        r = F(x, y); add("int", f"frac(({x})/({y}))", eq(r if r.denominator > 1 else str(f"{r.numerator}/1")) if r.denominator > 1 else eq(F(r.numerator)))
    e = R.randint(0, 60); add("int", f"({x})^{e} % 10^50", eq(pow(x, e, 10**50)))
    m = abs(rint(b)) + 2; add("int", f"modpow({x}, {abs(y)}, {m})", eq(pow(x, abs(y), m)))
    if math.gcd(x, m) == 1:
        add("int", f"modinv({x}, {m})", eq(pow(x, -1, m)))
    add("int", f"isqrt({abs(x)})", eq(math.isqrt(abs(x)))); add("int", f"bitand({x}, {y})", eq(x & y)); add("int", f"bitxor({x}, {y})", eq(x ^ y)); add("int", f"bitor({x}, {y})", eq(x | y))
    add("int", f"shr({x}, 7)", eq(x >> 7))
x, y = R.getrandbits(200000), R.getrandbits(150001)
add("int", f"p = 1; p = ({hex(x)}) * ({hex(y)}); p % (10^40+7); p // 10^105300; digitsum(p)", lambda got, raw, x=x, y=y: raw.split("\n")[2:] == [f"p % (10^40+7) = {x * y % (10**40 + 7)}", f"p // 10^105300 = {x * y // 10**105300}", f"digitsum(p) = {sum(map(int, str(x * y)))}"])


def tree(d):
    if d == 0 or R.random() < 0.15:
        c = R.random()
        if c < 0.5:
            v = R.randint(-50, 50); return (f"({v})" if v < 0 else str(v)), F(v)
        v = F(R.randint(1, 9999), 10 ** R.randint(1, 4)); return format(decimal.Decimal(v.numerator) / v.denominator, "f"), v
    o = R.choice("+-*/^"); a, x = tree(d - 1); b, y = tree(d - 1)
    if o == "^":
        k = R.randint(-3, 4)
        if x == 0 and k <= 0:
            k = 2
        return f"({a})^({k})", x ** k
    if o == "/" and y == 0:
        o = "+"
    return f"({a} {o} {b})", {"+": x + y, "-": x - y, "*": x * y, "/": x / y if y else 0}[o]


for _ in range(3 * N):
    s, v = tree(R.randint(1, 5)); add("rational", f"z = {s}; if(z == {lit(v)}, 1, 0)", lambda got, raw: raw.split("\n")[-1].endswith("= 1"))
    if len(str(v)) < 200:
        add("rational", f"frac({s})", eq(F(v)))
for _ in range(N):
    v = F(rint(40), 10 ** R.randint(0, 9)); p = R.randint(0, 5); q = abs(v) * 10**p; w = F(math.floor(q + F(1, 2)), 10**p) * (1 if v >= 0 else -1)
    add("rational", f"round({lit(v)}, {p})", eq(w)); add("rational", f"floor({lit(v)}); ceil({lit(v)})", lambda got, raw, v=v: raw.split("\n")[0].endswith("= %d" % math.floor(v)) and raw.split("\n")[1].endswith("= %d" % math.ceil(v)))
    z = R.uniform(-100, 100); d = R.randint(1, 5000); add("rational", f"frac(rationalize({z!r}, {d}))", eq(F(z).limit_denominator(d)))

# ---------------- funcoes em double e com muitos digitos ----------------
F1 = {"sin": (-20, 20), "cos": (-20, 20), "tan": (-1.5, 1.5), "asin": (-1, 1), "acos": (-1, 1), "atan": (-50, 50), "sinh": (-20, 20), "cosh": (-20, 20), "tanh": (-3, 3), "exp": (-50, 50), "ln": (1e-9, 1e9), "log10": (1e-9, 1e9), "log2": (1e-9, 1e9), "sqrt": (0, 1e9), "erf": (-3, 3), "erfc": (-3, 6), "gamma": (0.1, 50), "lgamma": (0.1, 1e5), "asinh": (-50, 50), "acosh": (1, 50), "atanh": (-0.99, 0.99), "cbrt": (0, 1e6)}
for f, (a, b) in F1.items():
    g = {"ln": math.log, "cbrt": lambda x: x ** (1 / 3)}.get(f) or getattr(math, f)
    for _ in range(max(4, N // 6)):
        x = R.uniform(a, b); add("double", f"{f}({x!r})", near(g(x), 1e-14 if f != "cbrt" else 1e-13, 1e-15))
decimal.getcontext().prec = 420
D = decimal.Decimal


def dpi():
    def at(k):
        t = s = 10**450 // k; n = 1
        while t:
            t //= -k * k if False else k * k; n += 2; s += -(t // n) if n % 4 == 3 else t // n
        return s
    return D(16 * at(5) - 4 * at(239)) / D(10) ** 450


def dsin(x, c=0):
    s = t = D(1) if c else x; n = 0 if c else 1
    while abs(t) > D(10) ** -410:
        t = -t * x * x / ((n + 1) * (n + 2)); n += 2; s += t
    return s


PI = dpi()
for _ in range(N):
    d = R.choice((20, 35, 50, 100, 300)); x = F(R.randint(1, 10**6), R.randint(1, 10**4)); X = D(x.numerator) / D(x.denominator); s = lit(x)
    add("digits", f"sqrt({s} + 1/7)", digits_eq((X + D(1) / 7).sqrt(), d), digits=d); add("digits", f"ln({s})", digits_eq(X.ln() if X != 1 else D(0), d), digits=d)
    y = F(R.randint(-10**5, 10**5), 1009); Y = D(y.numerator) / D(y.denominator); add("digits", f"exp({lit(y)})", digits_eq(Y.exp(), d), digits=d)
    y = F(R.randint(1, 10**5), 10007); Y = D(y.numerator) / D(y.denominator); add("digits", f"sin({lit(y)})", digits_eq(dsin(Y), d), digits=d); add("digits", f"cos({lit(y)})", digits_eq(dsin(Y, 1), d), digits=d)
    add("digits", f"{s}^(3/7)", digits_eq((X.ln() * 3 / 7).exp(), d), digits=d)
add("digits", "pi", digits_eq(PI, 400), digits=400); add("digits", "4*atan(1/2) + 4*atan(1/3)", digits_eq(PI, 200), digits=200); add("digits", "gamma(1/2)^2", digits_eq(PI, 100), digits=100)
add("digits", "6*zeta(2)", digits_eq(PI * PI, 100), digits=100); add("digits", "2*asin(1)", digits_eq(PI, 60), digits=60); add("digits", "sin(pi)", eq(0), digits=50); add("digits", "N(pi, 40)", digits_eq(PI, 40))
add("digits", "gamma(20/3)", lambda g, r: abs(float(g) - math.gamma(20 / 3)) < 1e-11, digits=60); add("digits", "erf(1) + erfc(1)", digits_eq(D(1), 50), digits=50); add("digits", "e^(pi*sqrt(163))", digits_eq(D("262537412640768743.99999999999925007259719818568887935385633733699086270753741037821064791011860731295118134618606450419308388794975386404490572871447719681485232243203911647829148864228272013117831706501045222687801444841770346969463355707681723887681000923706539519386506362757657888558223948114276912100830886651107284710623465811298183012459132836100064982665923651726178830863710786"), 100), digits=100)
for _ in range(N):
    a, b = complex(R.uniform(-5, 5), R.uniform(-5, 5)), complex(R.uniform(-5, 5), R.uniform(-5, 5)); s = lambda z: "(%r + (%r)*i)" % (z.real, z.imag)
    add("complex", f"{s(a)} * {s(b)}", near(a * b, 1e-14, 1e-13)); add("complex", f"{s(a)} / {s(b)}", near(a / b, 1e-13, 1e-13)); add("complex", f"exp({s(a)})", near(cmath.exp(a), 1e-13)); add("complex", f"sqrt({s(a)})", near(cmath.sqrt(a), 1e-14, 1e-14)); add("complex", f"ln({s(a)})", near(cmath.log(a), 1e-13)); add("complex", f"{s(a)}^{s(b)}", near(a**b, 1e-11, 1e-12)); add("complex", f"abs({s(a)})", near(abs(a), 1e-14))

# ---------------- teoria dos numeros, combinatoria ----------------
sieve = [n for n in range(2, 5000) if all(n % p for p in range(2, int(n**0.5) + 1))]; ps = set(sieve)
for _ in range(N):
    n = R.randint(0, 4999); add("number", f"isprime({n})", eq(n in ps))
    n = R.randint(1, 10**7); f = trial(n); add("number", f"factor({n})", eq(f)); phi = n
    for p, _e in f:
        phi = phi // p * (p - 1)
    add("number", f"totient({n})", eq(phi)); add("number", f"sigma({n})", eq(math.prod((p ** (e + 1) - 1) // (p - 1) for p, e in f)))
    n = R.randint(1, 3000); add("number", f"divisors({n})", eq([d for d in range(1, n + 1) if n % d == 0]))
    p = R.choice(sieve[1:]); a = R.randint(1, p - 1); j = pow(a, (p - 1) // 2, p); add("number", f"jacobi({a}, {p})", eq(1 if j == 1 else -1))
    if j == 1:
        add("number", f"sqrtmod({a}, {p})", lambda g, r, a=a, p=p: g * g % p == a)
    o, x = 1, a
    while x != 1:
        x = x * a % p; o += 1
    add("number", f"order({a}, {p})", eq(o)); k = R.randint(0, 10**6); add("number", f"dlog({a}, {pow(a, k, p)}, {p})", eq(k % o)); add("number", f"primroot({p})", lambda g, r, p=p: len({pow(g, i, p) for i in range(p - 1)}) == p - 1)
    ms = [R.randint(2, 200) for _ in range(3)]; x = R.randint(0, 10**6); l = math.lcm(*ms); add("number", f"crt([{x % ms[0]}, {x % ms[1]}, {x % ms[2]}], {ms})", lambda g, r, x=x, l=l: g == {"x": x % l, "modulus": l})
    a, b = rint(300), rint(300); add("number", f"egcd({a}, {b})", lambda g, r, a=a, b=b: g["gcd"] == math.gcd(a, b) == a * g["x"] + b * g["y"])
    n, k = R.randint(0, 400), R.randint(0, 400); add("combinatorics", f"binomial({n}, {k})", eq(math.comb(n, k))); add("combinatorics", f"perm({n}, {k})", eq(math.perm(n, k)))
add("number", "factor(2^64 + 1)", eq([[274177, 1], [67280421310721, 1]])); add("number", "factor(2^101 - 1)", eq([[7432339208719, 1], [341117531003194129, 1]])); add("number", "isprime(2^521 - 1)", eq(True)); add("number", "isprime(2^523 - 1)", eq(False)); add("number", "isprime(3215031751)", eq(False)); add("number", "isprime(3317044064679887385961981)", eq(False)); add("number", "nextprime(10^30)", eq(10**30 + 57)); add("number", "primepi(10^7)", eq(664579)); add("number", "nthprime(10000)", eq(104729))
add("combinatorics", "500!", eq(math.factorial(500))); add("combinatorics", "full(3000!)", eq(math.factorial(3000)))
fa, fb = 0, 1
for i in range(1000):
    fa, fb = fb, fa + fb
add("combinatorics", "fib(1000)", eq(fa)); pt = [1] + [0] * 300
for k in range(1, 301):
    for i in range(k, 301):
        pt[i] += pt[i - k]
bell = [1]
for i in range(60):
    bell.append(sum(math.comb(i, k) * bell[k] for k in range(i + 1)))
ber = [F(1)]
for m in range(1, 61):
    ber.append(-sum(math.comb(m + 1, k) * ber[k] for k in range(m)) / (m + 1))
for n in R.sample(range(1, 60), 12):
    add("combinatorics", f"partitions({5 * n})", eq(pt[5 * n])); add("combinatorics", f"bell({n})", eq(bell[n])); add("combinatorics", f"frac(bernoulli({n}))", eq(ber[n])); add("combinatorics", f"catalan({n})", eq(math.comb(2 * n, n) // (n + 1)))
    s2 = lambda n, k: sum((-1) ** (k - j) * math.comb(k, j) * j**n for j in range(k + 1)) // math.factorial(k); k = R.randint(1, n); add("combinatorics", f"stirling2({n}, {k})", eq(s2(n, k)))


def gmul(a, b, m=0x11B):
    r = 0
    while b:
        if b & 1:
            r ^= a
        a <<= 1; b >>= 1
        if a & 256:
            a ^= m
    return r


for _ in range(N // 3):
    a, b = R.randrange(256), R.randrange(256); add("fields", f"gf2mul({a}, {b}, 0x11b)", eq(gmul(a, b))); p = R.choice((5, 7, 101, 65537)); n = 3
    A = [[R.randrange(p) for _ in range(n)] for _ in range(n)]; add("fields", f"detmod({A}, {p})", eq(int(det(A)) % p))
    if det(A) % p:
        add("fields", f"invmod({A}, {p})", lambda g, r, A=A, p=p: [[x % p for x in r] for r in mm(A, g)] == [[int(i == j) for j in range(3)] for i in range(3)])
        b = [R.randrange(p) for _ in range(n)]; add("fields", f"solvemod({A}, {b}, {p})", lambda g, r, A=A, p=p, b=b: [sum(x * y for x, y in zip(q, g)) % p for q in A] == b)
    x = [R.randrange(1, 7)] + [R.randrange(7) for _ in range(2)]; add("fields", f"gfmul({x}, gfinv({x}, [1, 0, 0, 2], 7), [1, 0, 0, 2], 7)", eq([1])); add("fields", f"gfpow({x}, 342, [1, 0, 0, 2], 7)", eq([1]))
add("fields", "gfirreducible([1,0,0,0,1,1,0,1,1], 2)", eq(True)); add("fields", "gfirreducible([1,0,0,0,0,0,0,0,1], 2)", eq(False)); add("fields", "gfirreducible([1, 0, 1], 5)", eq(False)); add("fields", "gfirreducible([1, 0, 1], 7)", eq(True))

# ---------------- estatistica ----------------
for _ in range(N):
    n = R.randint(3, 25); v = [F(R.randint(-10**4, 10**4), R.choice((1, 10, 100))) for _ in range(n)]; w = [R.randint(-50, 50) for _ in range(n)]; s, fl = vec(v), [float(x) for x in v]
    add("statistics", f"frac(mean({s}))", eq(statistics.mean(v))); add("statistics", f"frac(median({s}))", eq(F(statistics.median(v)))); add("statistics", f"frac(var({s}))", eq(statistics.variance(v))); add("statistics", f"stdev({s})", near(statistics.stdev(fl))); add("statistics", f"pstdev({s})", near(statistics.pstdev(fl)))
    q = R.randint(1, 99); add("statistics", f"percentile({s}, {q})", near(statistics.quantiles(fl, n=100, method="inclusive")[q - 1], 1e-11, 1e-9))
    if len(set(w)) > 1:
        add("statistics", f"corr({vec(w)}, {s})", near(statistics.correlation(w, fl), 1e-10, 1e-12)); l = statistics.linear_regression(w, fl); add("statistics", f"linreg({vec(w)}, {s})", near({"slope": l.slope, "intercept": l.intercept}, 1e-9, 1e-9))
    mu, sd = R.uniform(-5, 5), R.uniform(0.1, 9); nd = statistics.NormalDist(mu, sd); x = R.uniform(mu - 4 * sd, mu + 4 * sd); add("probability", f"normcdf({x!r}, {mu!r}, {sd!r})", near(nd.cdf(x), 1e-11)); add("probability", f"normpdf({x!r}, {mu!r}, {sd!r})", near(nd.pdf(x), 1e-13)); p = R.uniform(0.001, 0.999); add("probability", f"norminv({p!r}, {mu!r}, {sd!r})", near(nd.inv_cdf(p), 1e-9, 1e-9))
    n, k, p = R.randint(1, 60), R.randint(0, 60), F(R.randint(1, 99), 100); pm = lambda i: math.comb(n, i) * p**i * (1 - p) ** (n - i); add("probability", f"binompmf({k}, {n}, {lit(p)})", near(float(pm(k)))); add("probability", f"binomcdf({k}, {n}, {float(p)!r}*1.0)", near(float(sum(pm(i) for i in range(min(k, n) + 1))), 1e-11))
    l = R.uniform(0.1, 30); add("probability", f"poissoncdf({k}, {l!r})", near(math.fsum(math.exp(-l + i * math.log(l) - math.lgamma(i + 1)) for i in range(k + 1)), 1e-11)); d = 2 * R.randint(1, 15); x = R.uniform(0.1, 40)
    add("probability", f"chi2cdf({x!r}, {d})", near(1 - math.exp(-x / 2) * math.fsum((x / 2) ** i / math.factorial(i) for i in range(d // 2)), 1e-10, 1e-13))      # gl par: forma fechada
    t = R.uniform(-6, 6); add("probability", f"tcdf({t!r}, 1)", near(0.5 + math.atan(t) / math.pi, 1e-11)); add("probability", f"tcdf({t!r}, 2)", near(0.5 + t / (2 * math.sqrt(2 + t * t)), 1e-11)); p = R.uniform(0.01, 0.99); g = R.randint(1, 40); add("probability", f"tcdf(tinv({p!r}, {g}), {g})", near(p, 1e-10)); add("probability", f"chi2cdf(chi2inv({p!r}, {g}), {g})", near(p, 1e-10)); add("probability", f"fcdf(finv({p!r}, {g}, {d}), {g}, {d})", near(p, 1e-10)); add("probability", f"betacdf({p!r}, 2, 3)", near(6 * p**2 - 8 * p**3 + 3 * p**4, 1e-11))
add("probability", "montecarlo(4*if(rand()^2 + rand()^2 < 1, 1, 0), 400000, 7)", lambda g, r: abs(float(g["mean"]) - math.pi) < 6 * float(g["stderr"]) < 0.05); add("probability", "mcintegral(x*y^2, [x, y], [[0, 1], [0, 2]], 400000)", lambda g, r: abs(float(g["mean"]) - 4 / 3) < 6 * float(g["stderr"]) < 0.05); add("probability", "montecarlo(randn(3, 2), 200000).mean", near(3, 0, 0.05))

# ---------------- algebra linear ----------------
eye = lambda n: [[F(int(i == j)) for j in range(n)] for i in range(n)]
for _ in range(N // 2):
    n = R.randint(1, 6); A = [[F(R.randint(-9, 9), R.choice((1, 1, 2, 3))) for _ in range(n)] for _ in range(n)]; B = [[F(R.randint(-9, 9)) for _ in range(n)] for _ in range(n)]
    add("matrix", f"frac(det({mat(A)}))", eq(F(det(A)))); add("matrix", f"{mat(A)} * {mat(B)} - {mat(mm(A, B))}", lambda g, r: all(x == 0 for q in g for x in q))
    if det(A):
        x = [F(R.randint(-9, 9), 7) for _ in range(n)]; b = [sum(p * q for p, q in zip(r, x)) for r in A]; add("matrix", f"solve({mat(A)}, {vec(b)})", eq(x)); add("matrix", f"inv({mat(A)})", lambda g, r, A=A, n=n: mm(A, g) == eye(n))
    m = R.randint(1, 6); A = [[R.randint(-5, 5) for _ in range(n)] for _ in range(m)]; fa_ = [[float(x) for x in r] for r in A]
    add("matrix", f"svd({mat(A)})", lambda g, r, A=fa_: near(A, 1e-12, 1e-12)([[float(x) for x in q] for q in mm([[u * s for u, s in zip(q, g["S"])] for q in g["U"]], list(map(list, zip(*g["V"]))))])); add("matrix", f"qr({mat(A)})", lambda g, r, A=fa_: near(A, 1e-12, 1e-12)([[float(x) for x in q] for q in mm(g["Q"], g["R"])]) and all(abs(float(g["R"][i][j])) < 1e-12 for i in range(len(A)) for j in range(min(i, len(A[0])))))
    A = [[R.randint(-9, 9) for _ in range(n)] for _ in range(n)]

    def eigok(g, r, A=None, n=n):
        for l, v in zip(g["values"], g["vectors"]):
            v = [num(x) for x in v]; l = num(l); w = [sum(a * b for a, b in zip(q, v)) for q in A]
            if max(abs(p - l * q) for p, q in zip(w, v)) > 1e-7 * (1 + abs(l)) or abs(sum(abs(x) ** 2 for x in v) - 1) > 1e-9:
                return False
        return abs(sum(num(l) for l in g["values"]) - sum(A[i][i] for i in range(n))) < 1e-8 * (1 + n * 10) and abs(math.prod([num(l) for l in g["values"]]) - float(det(A))) < 1e-6 * (1 + abs(float(det(A))))
    add("matrix", f"eig({mat(A)})", lambda g, r, A=A, f=eigok: f(g, r, A)); S = [[A[min(i, j)][max(i, j)] for j in range(n)] for i in range(n)]; add("matrix", f"eig({mat(S)})", lambda g, r, A=S, f=eigok: f(g, r, A)); add("matrix", f"lu({mat(A)})", lambda g, r, A=A: mm(g["P"], A) == mm(g["L"], g["U"]))
    T = [[F(i == j) * 5 + (abs(i - j) == 1) * -1 for j in range(8)] for i in range(8)]; x = [F(R.randint(-5, 5)) for _ in range(8)]; b = [sum(p * q for p, q in zip(r, x)) for r in T]; add("matrix", f"spsolve(spband(8, [-1, 0, 1], [-1, 5, -1]), {vec(b)})", near([float(v) for v in x], 1e-10, 1e-10))
    U = [[F(R.randint(-5, 5) if abs(i - j) < 3 else 0) + 20 * (i == j) for j in range(9)] for i in range(9)]; x = [F(R.randint(-5, 5)) for _ in range(9)]; b = [sum(p * q for p, q in zip(r, x)) for r in U]; add("matrix", f"spsolve(sparse({mat(U)}), {vec(b)})", near([float(v) for v in x], 1e-9, 1e-9))
add("matrix", "expm([[0, 1], [-1, 0]])", near([[math.cos(1), math.sin(1)], [-math.sin(1), math.cos(1)]], 1e-13)); add("matrix", "rank([[1, 2, 3], [2, 4, 6], [1, 1, 1]])", eq(2)); add("matrix", "nullspace([[1, 2, 3], [4, 5, 6]])", eq([[1, -2, 1]])); add("matrix", "cholesky([[4, 2], [2, 5]])", eq([[2, 0], [1, 2]]))

# ---------------- simbolico, calculo, equacoes ----------------
SAFE = {k: getattr(math, k) for k in ("sin", "cos", "tan", "exp", "sqrt", "atan", "sinh", "cosh", "tanh", "pi", "e", "asin", "acos", "erf")}; SAFE.update(ln=lambda x: math.log(x), abs=abs)
pev = lambda s, **v: eval(s.replace("^", "**"), {"__builtins__": {}}, dict(SAFE, **v))


def sexpr(d):
    if d == 0 or R.random() < 0.15:
        return R.choice(["x", "x", str(R.randint(1, 5)), "x^2"])
    o = R.random()
    if o < 0.6:
        return f"({sexpr(d - 1)} {R.choice('+-*')} {sexpr(d - 1)})"
    if o < 0.7:
        return f"({sexpr(d - 1)})/(x^2 + {R.randint(1, 5)})"
    if o < 0.8:
        return f"({sexpr(d - 1)})^{R.randint(2, 3)}"
    return R.choice(("sin(%s)", "cos(%s)", "atan(%s)", "ln(3 + (%s)^2)", "sqrt(2 + (%s)^2)", "exp(sin(%s))", "tanh(%s)")) % sexpr(d - 1)


def dcheck(s):      # derivada simbolica contra diferenca central em varios pontos
    def f(g, raw):
        for x in (0.31, 0.77, 1.23):
            h = 1e-4; a = lambda t: pev(s, x=t); n = (a(x - 2 * h) - 8 * a(x - h) + 8 * a(x + h) - a(x + 2 * h)) / (12 * h); v = pev(raw.split("\n")[0].split(" (approx")[0], x=x)
            if abs(n - v) > 1e-6 * (1 + abs(v)) + 1e-9 * abs(a(x)):
                return False
        return True
    return f


same = lambda s: lambda g, raw: all(abs(pev(s, x=x) - pev(raw.split("\n")[0].split(" (approx")[0], x=x)) <= 1e-8 * (1 + abs(pev(s, x=x))) for x in (0.31, 0.77, 1.23))
prim = lambda s: lambda g, raw: all(abs(pev(s, x=x) - (pev(raw.split("\n")[0], x=x + 1e-5) - pev(raw.split("\n")[0], x=x - 1e-5)) / 2e-5) <= 1e-6 * (1 + abs(pev(s, x=x))) for x in (0.31, 0.77, 1.83))
for _ in range(2 * N):
    s = sexpr(3)
    try:
        ok = all(abs(pev(s, x=x)) < 1e6 for x in (0.31, 0.77, 1.23))
    except Exception:
        ok = False
    if ok:
        add("symbolic", f"diff({s}, x)", dcheck(s)); add("symbolic", f"simplify({s})", same(s)); add("symbolic", f"expand({s})", same(s))
for s in ["x*exp(2*x)", "x^2*sin(3*x)", "x^3*cos(x)", "x*ln(x)", "x^2*ln(x)", "1/(x^2+4)", "1/(x^2+3*x+2)", "(2*x+3)/(x^2+x+1)", "exp(2*x)*sin(3*x)", "sin(x)^2", "cos(3*x)^2", "x*exp(-x^2)", "sin(x)*cos(x)", "ln(x)/x", "x/(x^2+1)", "tan(x/2)", "x*atan(x)", "sqrt(3*x+1)", "1/(x^3+x)", "(x^4+1)/(x^2+1)", "exp(x)/(1+exp(x))", "cos(x)*sin(x)^3", "x^5-3*x+2", "1/(3*x+1)^2", "x*sqrt(x^2+1)", "2^x"]:
    add("calculus", f"integral({s}, x)", prim(s))
for e, v in [("exp(-x^2), x, -inf, inf", math.sqrt(math.pi)), ("1/(1+x^2), x, 0, inf", math.pi / 2), ("ln(x), x, 0, 1", -1), ("1/sqrt(x), x, 0, 1", 2), ("sin(x)/x, x, 0, pi", 1.8519370519824661), ("sqrt(1-x^2), x, -1, 1", math.pi / 2), ("abs(x-1/3), x, 0, 1", 5 / 18), ("exp(-x)*x^4, x, 0, inf", 24), ("sin(50*x), x, 0, 1", (1 - math.cos(50)) / 50), ("integral(x*y, x, 0, y), y, 0, 1", 1 / 8), ("1/(1+x^4), x, 0, inf", math.pi / 2 / math.sqrt(2))]:
    add("calculus", f"integral({e})", near(v, 1e-9))
for e, v in [("sin(x)/x, x, 0", 1), ("(1-cos(x))/x^2, x, 0", 0.5), ("(1+1/x)^x, x, inf", math.e), ("(x^2-4)/(x-2), x, 2", 4), ("(exp(x)-1-x)/x^2, x, 0", 0.5), ('abs(x)/x, x, 0, "-"', -1), ("(3x^2+1)/(2x^2-5), x, inf", 1.5)]:
    add("calculus", f"limit({e})", near(v, 1e-9))
for e, v in [("1/k^2, k, 1, inf", math.pi**2 / 6), ("1/k^1.5, k, 1, inf", 2.612375348685488), ("k/(k^4+1), k, 0, inf", math.fsum(k / (k**4 + 1) for k in range(20000)) + 0.5 / 19999.5**2), ("1/2^k, k, 0, inf", 2), ("(-1)^k/(2k+1), k, 0, inf", math.pi / 4), ("1/k!, k, 0, inf", math.e), ("k^5, k, 1, 1000", sum(k**5 for k in range(1001))), ("k*2^k, k, 1, 50", sum(k * 2**k for k in range(51)))]:
    add("calculus", f"sum({e})", near(v, 1e-9))
add("calculus", "sum(k^3, k, 1, 10^18)", eq((10**18 * (10**18 + 1) // 2) ** 2)); add("calculus", "integral(x*y, x, 0, y)", lambda g, r: r.startswith("y^3/2")); add("calculus", "derivative(x^x, x, 2)", near(4 * (1 + math.log(2)))); add("calculus", "derivative(gamma(x), x, 1)", near(-0.5772156649015329, 1e-8)); add("calculus", "taylor(exp(x), x, 0, 5)", same("1+x+x^2/2+x^3/6+x^4/24+x^5/120")); add("calculus", "prod(1 + 1/k, k, 1, 100)", eq(101))


def pol(c):
    return " + ".join(f"({a})*x^{len(c) - 1 - i}" for i, a in enumerate(c))


def pmulp(a, b):
    r = [0] * (len(a) + len(b) - 1)
    for i, x in enumerate(a):
        for j, y in enumerate(b):
            r[i + j] += x * y
    return r


for _ in range(N):
    rs = sorted({F(R.randint(-9, 9), R.randint(1, 4)) for _ in range(R.randint(1, 5))}); c = [R.randint(1, 5)]
    for r in rs:
        c = pmulp(c, [r.denominator, -r.numerator])
    add("equations", f"solve({pol(c)} = 0, x)", eq(rs) if len(rs) > 0 else None); p, q = [R.randint(1, 4)] + [R.randint(-6, 6) for _ in range(2)], [1] + [R.randint(-6, 6) for _ in range(3)]; c = pmulp(p, q)
    add("symbolic", f"factor({pol(c)})", same(pol(c))); add("symbolic", f"coeffs(({pol(p)})*({pol(q)}), x)", eq(c)); c = [R.randint(1, 9)] + [R.randint(-9, 9) for _ in range(R.randint(1, 9))]

    def rok(g, r, c=c):
        if len(g) > len(c) - 1:
            return False
        for z in g:
            z = pev(z) if isinstance(z, str) else num(z); v = 0; s = 0
            for a in c:
                v = v * z + a; s = s * abs(z) + abs(a)
            if abs(v) > 1e-8 * s + 1e-12:
                return False
        return True
    add("equations", f"roots({c})", rok); n = R.randint(2, 3); x = [R.randint(-9, 9) for _ in range(n)]; vs = "xyz"[:n]; A = [[R.randint(-5, 5) for _ in range(n)] for _ in range(n)]
    if det(A):
        add("equations", "solve([" + ", ".join(" + ".join(f"({a})*{v}" for a, v in zip(r, vs)) + f" = {sum(a * b for a, b in zip(r, x))}" for r in A) + f"], [{', '.join(vs)}])", lambda g, r, x=x, vs=vs: [g[v] for v in vs] == x)
add("equations", "solve(cos(x) = x, x, 1)", near(0.7390851332151607)); add("equations", "solve(x^2 = 2, x)", lambda g, r: [round(pev(z), 9) for z in g] == [-1.414213562, 1.414213562]); add("equations", "solve(exp(x) = 5, x, 0, 3)", near([math.log(5)])); add("equations", "solve([x^2 + y^2 = 25, x - y = 1], [x, y], [3, 3])", near({"x": 4, "y": 3}, 1e-9)); add("equations", "solve(x^2 + 1 = 0, x)", eq([-1j, 1j]))

# ---------------- metodos numericos ----------------
for _ in range(N // 3):
    n = R.randint(1, 40); v = [round(R.uniform(-9, 9), 3) for _ in range(n)]; ft = [sum(v[k] * cmath.exp(-2j * math.pi * k * q / n) for k in range(n)) for q in range(n)]; add("numeric", f"fft({v})", near(ft, 1e-11, 1e-11)); add("numeric", f"ifft(fft({v}))", near(v, 1e-12, 1e-12)); a, b = [R.randint(-9, 9) for _ in range(n)], [R.randint(-9, 9) for _ in range(5)]; add("numeric", f"convolve({a}, {b})", eq(pmulp(a, b)))
    k = R.randint(1, 5); xs = R.sample(range(-9, 10), k + 1); c = [R.randint(-9, 9) for _ in range(k + 1)]; val = lambda x: sum(a * F(x) ** (k - i) for i, a in enumerate(c)); add("numeric", f"interpoly({xs}, {vec([val(x) for x in xs])}, 1/3)", eq(val(F(1, 3)))); xs = R.sample(range(-20, 21), k + 3); add("numeric", f"polyfit({xs}, {vec([val(x) for x in xs])}, {k})", eq(c))
    A = [[R.randint(1, 9) for _ in range(2)] for _ in range(3)]; b = [R.randint(5, 60) for _ in range(3)]; c = [R.randint(1, 9) for _ in range(2)]; L = A + [[-1, 0], [0, -1]]; rb = b + [0, 0]; best = 0
    for p, q in itertools.combinations(range(5), 2):
        d = L[p][0] * L[q][1] - L[p][1] * L[q][0]
        if d:
            x, y = F(rb[p] * L[q][1] - L[p][1] * rb[q], d), F(L[p][0] * rb[q] - rb[p] * L[q][0], d)
            if all(u[0] * x + u[1] * y <= w for u, w in zip(L, rb)):
                best = max(best, c[0] * x + c[1] * y)
    add("numeric", f"linprogmax({c}, {A}, {b})", lambda g, r, best=best: g["value"] == best); a, b = R.uniform(-3, 3), R.uniform(-3, 3); add("numeric", f"minimize((x-({a!r}))^2 + 3*(y-({b!r}))^2 + 1, [x, y], [0, 0])", near({"value": 1, "x": [a, b]}, 1e-7, 1e-7))
    a, b = R.uniform(-2, 2), R.uniform(0.2, 3); add("numeric", f"ode(({a!r})*y, t, y, 0, {b!r}, 2)", near(b * math.exp(2 * a), 1e-8)); xs = [0, 0.5, 1, 1.5, 2, 3]; add("numeric", f"fit(p*exp(q*x), x, [p, q], {xs}, {[b * math.exp(a * x) for x in xs]}).params", near({"p": b, "q": a}, 1e-6, 1e-6))
for e, v, t in [("ode([v, -x], t, [x, v], 0, [1, 0], 10)", [math.cos(10), -math.sin(10)], 1e-8), ("odestiff(-1000*(y - cos(t)), t, y, 0, 0, 1)", (1e6 * math.cos(1) + 1e3 * math.sin(1)) / (1e6 + 1), 1e-6), ("odestiff([-0.04*a + 10^4*b*c, 0.04*a - 10^4*b*c - 3*10^7*b^2, 3*10^7*b^2], t, [a, b, c], 0, [1, 0, 0], 40)", [0.7158270688, 9.185534765e-6, 0.2841637457], 1e-6), ("heat(1, sin(pi*x), x, 1, 0.1, 0, 0)[5]", math.exp(-math.pi**2 / 10), 1e-4), ("wave(1, sin(pi*x), x, 0, 1, 0.5)[5]", 0, 1e-3), ("wave(2, sin(pi*x), x, 0, 1, 0.3)[5]", math.cos(0.6 * math.pi), 1e-3), ("poisson(-2*pi^2*sin(pi*x)*sin(pi*y), 0, [x, y], 1, 1)[2][2]", 1, 1e-3), ("minimize((1-x)^2 + 100*(y-x^2)^2, [x, y], [-1.2, 1])", {"value": 0, "x": [1, 1]}, 1e-5), ("minimize(x^4 - 3x^2 + x, x, -3, 3).x", -1.3008395659415772, 1e-8), ("maximize(x*exp(-x), x, 0, 10)", {"value": 1 / math.e, "x": 1}, 1e-8), ("spline([0, 1, 2, 3], [0, 1, 4, 9], 1.5)", 2.2, 1e-12), ("trapz([0, 1, 3], [0, 2, 2])", 5, 1e-12), ("irr([-100, 60, 60])", 0.13066238629180749, 1e-9), ("pmt(0.01, 12, 1000)", -88.84878867834166, 1e-12)]:
    add("numeric", e, near(v, t, t))

# ---------------- unidades e datas ----------------
for e, v in [("60 mile/hour to km/h", 96.56064), ("25 degC to degF", 77), ("-40 degF to degC", -40), ("5 km + 300 m to mile", 5300 / 1609.344), ("1 GiB to MB", 1073.741824), ("100 kWh to MJ", 360), ("convert(1, \"atm\", \"psi\")", 14.695948775), ("180 deg to rad", math.pi), ("num(2 hour + 30 min, \"min\")", 150), ("9.8 m/s^2 * 70 kg to N", 686), ("72 km/h to m/s", 20), ("3 gallon to L", 11.356235352), ("0 K to degC", -273.15), ("5 km in miles", 5000 / 1609.344), ("10 L/100 km to mm^2", 0.1), ("8 Mbps to MB/s", 1)]:
    add("units", e, lambda g, r, v=v: abs(float(re.match(r"[-0-9.e/+]+", r.split(" (")[0])[0] if "/" not in r.split(" ")[0] else F(r.split(" ")[0])) - v) < 1e-8 * (1 + abs(v)))
for _ in range(N):
    a = datetime.date(1, 1, 1) + datetime.timedelta(R.randrange(3000000)); b = datetime.date(1900, 1, 1) + datetime.timedelta(R.randrange(60000)); k = R.randint(-9999, 9999)
    add("dates", f'days("{a.isoformat()}", "{b.isoformat()}")', eq((b - a).days)); add("dates", f'weekday("{a.isoformat()}")', eq(a.strftime("%A"))); c = b + datetime.timedelta(k); add("dates", f'date("{b.isoformat()}") + ({k} days)', eq(c.isoformat())); i = b.isocalendar(); add("dates", f'week("{b.isoformat()}")', eq("%04d-W%02d" % (i[0], i[1]))); add("dates", f'yearday("{b.isoformat()}")', eq(b.timetuple().tm_yday))
    c = b + datetime.timedelta(R.randint(0, 60)); add("dates", f'workdays("{b.isoformat()}", "{c.isoformat()}")', eq(sum((b + datetime.timedelta(i)).weekday() < 5 for i in range((c - b).days))))
add("dates", 'addmonths("2026-01-31", 1)', eq("2026-02-28")); add("dates", 'age("1990-05-15", "2026-12-27")', eq({"years": 36, "months": 7, "days": 12})); add("dates", 'date("2026-12-27 10:30") + 90 min', eq("2026-12-27 12:00:00"))

# ---------------- linguagem e erros ----------------
for e, v in [("-2^2", -4), ("2^3^2", 512), ("2^-1", F(1, 2)), ("7 % 3", 1), ("-7 % 3", 2), ("-7 // 2", -4), ("50% of 80", 40), ("15% - 3%", F(12, 100)), ("5!", 120), ("0x1F + 0b101", 36), ("1_000_000 * 2", 2000000), ("2(3+4)", 14), ("8^(1/3)", 2), ("(9/4)^0.5", F(3, 2)), ("sin(30 deg)", F(1, 2)), ("cos(pi/2)", 0), ("log(1000, 10)", 3), ("log2(2^100)", 100), ("min(3, 1, 2)", 1), ("[1, 2, 3][-1]", 3), ("round(2.675, 2)", F(268, 100)), ("19.99*3 + 0.01", F(5998, 100)), ("3 \u00d7 4 \u2212 2", 10), ("1 < 2 and not 3 < 2", True), ("root(-27, 3)", -3), ("0.1 + 0.2 == 0.3", True), ("sum([1, 2, 3])", 6), ("frombase(\"ff\", 16)", 255)]:
    add("language", e, eq(v))
last = lambda v: lambda g, r: r.split("\n")[-1].endswith(" = " + v)
add("language", "f(x) = a*x^2; a = 3; f(2)", eq(12) if False else lambda g, r: r.split("\n")[-1] == "f(2) = 12" or r == "a = 3\nf(2) = 12"); add("language", "f(n) = if(n < 2, n, f(n-1) + f(n-2)); f(20)", lambda g, r: r.endswith("6765")); add("language", "x = 5\ny = x*2  # dobro\ny + 1", last("11")); add("language", "g(y) = y + x; x = 1; f(x) = g(2*x); f(10)", last("21")); add("language", "help()", lambda g, r: "calculus:" in r and "eigvals" in r); add("language", 'help("calculus")', lambda g, r: "integral(f, x, a, b)" in r)
ERR = ["1/0", "foo(3)", "10 +", "1,234 + 5", "200 + 15%", "1/2x", "2x + 3 = 7", "sine(3)", "2^(10^12)", "sqrt(", "[1, 2] * [3, 4]", "inv([[1, 2], [2, 4]])", "5 km + 3 kg", "5 km to kg", "date(\"27/12/2026\")", "date(\"2026-02-30\")", "integral(1/x, x, 0, 1)", "sum(1/k, k, 1, inf)", "solve(x^2 = x^2 + 1, x)", "limit(1/x, x, 0)", "limit(abs(x)/x, x, 0)", "modinv(2, 4)", "f(x) = f(x) + 1; f(1)", "3 4", "abc", "", "tan(pi/2)", "asin(\"x\")", "(1, 2)", "factor(x*y)", "mean([])", "[1, 2][5]", "$5 + 3", "ln(0)", "0^0^-1", "2 +* 3", "solve([[1, 1], [1, 1]], [1, 2])", "linprog([-1], [[-1]], [0])", "(" * 3000, "[" * 3000, "-" * 3000 + "1", "1" + "+(1" * 2000]
for e in ERR:
    add("errors", e, lambda g, r: r.startswith("error: ") and "Next: " in r)
add("errors", "a = 2^10; a/0", lambda g, r: r.startswith("error: division by zero") and "a = 1024" in r); add("errors", "missing", lambda g, r: r.startswith("error: "))
add("limits", "sum(sin(k)*exp(cos(k)), k, 1, 200000000)", lambda g, r: "time limit" in r and "Next: " in r, timeout_ms=400); add("limits", "f(n) = if(n < 2, n, f(n-1) + f(n-2)); f(60)", lambda g, r: "time limit" in r, timeout_ms=400); add("limits", "factor(nextprime(10^40) * nextprime(10^41))", lambda g, r: "time limit" in r, timeout_ms=400)
add("limits", "a = table(k, k, 1, 200000); b = table(a, j, 1, 100) ; c = b + b; c = c + c; len(c)", lambda g, r: "memory" in r or "time limit" in r or r.endswith("100"), timeout_ms=20000)


def run(batch):
    a = [K, "tool"]
    for c in batch:
        a += ["Calc", json.dumps(c[1])]
    p = subprocess.run(a, stdin=subprocess.DEVNULL, capture_output=True, text=True, env=env, cwd=tmp); o = p.stdout
    r = [x[:-1] if x.endswith("\n") else x for x in o.split("=== Calc\n")[1:]] if len(batch) > 1 else [o.rstrip("\n")]
    return r + [f"(sem saida; codigo {p.returncode})"] * (len(batch) - len(r))


bad = 0; count = {}; i = 0
while i < len(cases):
    n = size = 0
    while i + n < len(cases) and n < 80 and size < 100000:
        size += len(json.dumps(cases[i + n][1])) + 10; n += 1
    for (g, a, chk), raw in zip(cases[i:i + n], run(cases[i:i + n])):
        t = count.setdefault(g, [0, 0]); t[0] += 1
        try:
            try:
                v = parse(raw)
            except Exception:
                v = raw
            ok = chk(v, raw) if chk.__code__.co_argcount - len(chk.__defaults__ or ()) == 2 else chk(v)
        except Exception as e:
            ok = False; raw += f"   [{type(e).__name__}: {e}]"
        if not ok:
            t[1] += 1; bad += 1
            if t[1] <= 8:
                print(f"FAIL {g}: {json.dumps(a)[:300]}\n  -> {raw[:300]}")
    i += n
for g, (n, f) in count.items():
    print(f"{'ok  ' if not f else 'FAIL'} {g}: {n - f}/{n}")
print(f"{len(cases)} casos, {bad} falhas (semente {SEED})")
subprocess.run(["rm", "-rf", tmp]); sys.exit(bad > 0)
