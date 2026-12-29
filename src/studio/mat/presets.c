/* ---------- studio/mat/presets.c: materiais prontos, escritos na mesma linguagem do grafo que o modelo usa (graph.c) ----------
 * Nome, palavras que o pedido pode usar (portugues e ingles), texto do grafo. size_m = quantos metros a textura cobre.
 * Metais: cor = refletancia medida em incidencia normal. Os outros: cor difusa entre 30 e 240 em sRGB. */
typedef struct { const char *name, *words, *graph; } MtlPreset;
static const MtlPreset g_mtl_presets[] = {
{"skin", "pele skin human humano rosto face corpo body",
"param melanin 0.25 // 0 very light, 1 very dark\nparam blood 0.4\nset size_m=0.12 height_m=0.0003 ior=1.4 density=1050 friction=0.8 bounce=0.1\n"
"wx = noise scale=10 octaves=3\nwy = noise scale=10 octaves=3 seed=2\n"
"big = cells wx wy scale=52 out=edge warp=0.03\nsml = cells wx wy scale=104 out=edge warp=0.03\npore = scatter shape=disc count=1500 size=0.008 vary=0.6 out=mask\npsoft = blur pore r=0.0012\n"
"g1 = smooth big lo=0 hi=0.35\ng2 = smooth sml lo=0 hi=0.4\nund = noise scale=6 octaves=4\n"
"a = mul g1 0.45\nb = mul g2 0.3\nc = mul und 0.2\nd = mul psoft -0.35\nheight = add a b c d 0.1\n"
"spots = noise scale=9 octaves=5\nsp = levels spots lo=0.62 hi=0.85 to0=0 to1=0.10\nmv = levels und lo=0.2 hi=0.8 to0=-0.03 to1=0.03\nmp = mul psoft 0.06\nmel = add $melanin sp mv mp\n"
"flush = noise scale=4 octaves=4\nfl = levels flush lo=0.25 hi=0.8 to0=-0.1 to1=0.28\nfine = noise scale=60 octaves=3\nff = levels fine lo=0.2 hi=0.8 to0=-0.08 to1=0.08\nbl = add $blood fl ff\n"
"sk = skintone mel bl\nalbedo = tone sk g1 vary=0.08\nrr = levels und lo=0.2 hi=0.8 to0=0.42 to1=0.56\npr = mul psoft 0.15\nrough = add rr pr\n"},
{"scales", "escama escamas skin pele reptil reptile lizard lagarto cobra snake dragon dragao fish peixe",
"param color #5c7040\nset size_m=0.2 height_m=0.004 density=1100 friction=0.5\n"
"wx = noise scale=5 octaves=2\nwy = noise scale=5 octaves=2 seed=1\ne = cells wx wy sx=16 sy=22 jitter=0.45 out=edge warp=0.03\nid = cells wx wy sx=16 sy=22 jitter=0.45 out=id warp=0.03\n"
"cone = cells wx wy sx=16 sy=22 jitter=0.45 out=cone warp=0.03\ndome = smooth e lo=0.02 hi=0.55\nfine = noise scale=80 octaves=3\nf = mul fine 0.08\nd = mul dome 0.7\nk = mul cone 0.2\nheight = add d k f\n"
"pat = noise scale=4 octaves=4\np2 = smooth pat lo=0.45 hi=0.58\nbase = tone $color id vary=0.45\ndark = tone $color bright=0.45 sat=0.8\nc1 = mix base dark p2\nalbedo = mix #15150f c1 dome\nrough = levels dome lo=0 hi=1 to0=0.85 to1=0.38\n"},
{"cotton", "algodao cotton tecido fabric cloth pano linho linen camisa shirt lona canvas",
"param color #b9b2a2\nparam threads 64\nset size_m=0.05 height_m=0.0004 sheen=#404040 sheen_rough=0.6 density=400 friction=0.7 bounce=0.05 rough0=0.9\n"
"wx = noise scale=8 octaves=3\nwy = noise scale=8 octaves=3 seed=1\nh = weave wx wy scale=$threads twist=0.6 width=0.95 warp=0.012\nid = weave wx wy scale=$threads out=id width=0.95 warp=0.012\n"
"fz = noise scale=128 octaves=3\nf = mul fz 0.12\nh1 = mul h 0.85\nheight = add h1 f\nyarn = levels h lo=0.1 hi=0.7\nt1 = tone $color id vary=0.1\nshade = tone t1 fz vary=0.2\ndk = tone $color bright=0.35\nalbedo = mix dk shade yarn\nrough = levels h lo=0 hi=1 to0=0.98 to1=0.85\n"},
{"denim", "jeans denim brim calca",
"param color #33496f\nset size_m=0.04 height_m=0.0006 sheen=#303030 sheen_rough=0.6 density=450 friction=0.75 bounce=0.05\n"
"wx = noise scale=6 octaves=3\nwy = noise scale=6 octaves=3 seed=1\nh = weave wx wy sx=48 sy=40 pattern=denim twist=0.7 width=0.96 warp=0.012\nup = weave wx wy sx=48 sy=40 pattern=denim out=warp width=0.96 warp=0.012\nid = weave wx wy sx=48 sy=40 pattern=denim out=id width=0.96 warp=0.012\n"
"slub = noise sx=48 sy=5 octaves=4\nfz = noise scale=120 octaves=2\nf = mul fz 0.12\nh1 = mul h 0.85\nheight = add h1 f\nblue = tone $color id vary=0.3\nb2 = tone blue slub vary=1.1\nwhite = tone #8b95a3 id vary=0.15\ntop = mix white b2 up\nwear = smooth h lo=0.55 hi=0.85 to1=0.28\nw1 = mix top #8fa0b8 wear\ndk = tone $color bright=0.3\nyarn = levels h lo=0.05 hi=0.5\nalbedo = mix dk w1 yarn\nrough = levels fz to0=0.85 to1=0.98\n"},
{"silk", "seda silk cetim satin",
"param color #8f2338\nset size_m=0.03 height_m=0.00006 sheen=#606060 sheen_rough=0.3 density=350 friction=0.3 bounce=0.05\n"
"h = weave scale=120 pattern=satin width=1 wave=0.4\nid = weave scale=120 pattern=satin width=1 out=id\nfold = noise scale=3 octaves=3\nheight = mul h 1\nalbedo = tone $color id vary=0.12\nrr = levels id to0=0.28 to1=0.38\nf2 = levels fold to0=-0.03 to1=0.05\nrough = add rr f2\n"},
{"knit", "trico malha knit wool la sweater sueter croche",
"param color #7d3b2e\nset size_m=0.12 height_m=0.004 sheen=#505050 sheen_rough=0.7 density=250 friction=0.8 bounce=0.1\n"
"wx = noise scale=8 octaves=3\nwy = noise scale=8 octaves=3 seed=1\nh = knit wx wy sx=16 sy=20 warp=0.02\nfib = knit wx wy sx=16 sy=20 warp=0.02 out=fiber\nfuzz = strands count=9000 length=0.03 width=0.0016 angle=0 spread=360 curl=160 out=mask\nfm = blur fuzz r=0.001\nfine = noise scale=90 octaves=3\n"
"a = mul h 0.75\nb = mul fib 0.07\nc = mul fm 0.1\nd = mul fine 0.08\nheight = add a b c d\nt = tone $color fine vary=0.5\nt2 = tone t fib vary=0.25\nlit = tone $color bright=1.35 sat=0.85\nt3 = mix t2 lit fm amount=0.35\ndk = tone $color bright=0.28\nm = smooth h lo=0 hi=0.55\nalbedo = mix dk t3 m\nrough = levels fine to0=0.88 to1=1\n"},
{"leather", "couro leather bolsa sela bota boot jacket jaqueta",
"param color #5a3420\nset size_m=0.15 height_m=0.0008 density=900 friction=0.6 bounce=0.1 clearcoat=0.12 clearcoat_rough=0.45\n"
"wx = noise scale=12 octaves=3\nwy = noise scale=12 octaves=3 seed=1\ne1 = cells wx wy scale=34 out=edge warp=0.045\ne2 = cells wx wy scale=80 out=edge warp=0.03\ng1 = smooth e1 lo=0 hi=0.4\ng2 = smooth e2 lo=0 hi=0.5\n"
"cr = noise wx wy scale=3 octaves=5 type=ridged warp=0.1\ncrease = smooth cr lo=0.72 hi=0.95\npores = scatter shape=disc count=1800 size=0.006 out=mask\npo = blur pores r=0.001\nund = noise scale=5 octaves=4\n"
"a = mul g1 0.5\nb = mul g2 0.2\nc = mul und 0.25\nd = mul crease -0.25\ne = mul po -0.15\nheight = add a b c d e 0.2\n"
"base = tone $color und vary=0.7\nwear = curv height r=0.012 gain=3\nlight = tone $color bright=1.55 sat=0.9\ndark = tone $color bright=0.62\nwm = smooth wear lo=0.5 hi=0.8\nc1 = mix dark base g1\nc2 = mix c1 light wm amount=0.45\nalbedo = mix c2 dark crease amount=0.4\nr1 = levels g1 to0=0.72 to1=0.42\nr2 = levels und to0=-0.06 to1=0.1\nrough = add r1 r2\n"},
{"steel", "aco steel ferro iron metal metalico escovado brushed inox",
"param color #c4c6c8\nparam roughness 0.34\nset size_m=0.4 height_m=0.00008 density=7850 friction=0.4 bounce=0.3\n"
"br = noise sx=3 sy=320 octaves=2 gain=0.7\nb2 = noise sx=1 sy=110 octaves=3 seed=3\nscr = strands count=260 length=0.25 width=0.0014 angle=0 spread=24 curl=8 out=mask\nsmu = noise scale=4 octaves=5\nh1 = mul br 0.5\nh2 = mul b2 0.3\nh3 = mul scr -0.4\nheight = add h1 h2 h3 0.3\n"
"albedo = tone $color b2 vary=0.1\nr1 = levels br to0=-0.09 to1=0.09\nr2 = levels smu lo=0.3 hi=0.75 to0=-0.06 to1=0.13\nr3 = mul scr 0.12\nrough = add $roughness r1 r2 r3\nmetal = 1\n"},
{"gold", "ouro gold dourado golden",
"param color #ffe39d\nparam roughness 0.22\nset size_m=0.2 height_m=0.0006 density=19300 friction=0.4 bounce=0.2\n"
"dent = cells scale=9 out=f1\nds = smooth dent lo=0 hi=0.9\nfine = noise scale=40 octaves=4\nsmu = noise scale=5 octaves=5\nscr = strands count=300 length=0.12 width=0.0012 angle=0 spread=360 curl=20 out=mask\na = mul ds 0.75\nb = mul fine 0.03\nc = mul scr -0.02\nheight = add a b c\nalbedo = tone $color smu vary=0.06\nr1 = levels smu lo=0.3 hi=0.75 to0=-0.06 to1=0.12\nr2 = mul scr 0.1\nrough = add $roughness r1 r2\nmetal = 1\n"},
{"copper", "cobre copper bronze patina latao brass",
"param color #facfbd\nparam patina 0.35 // 0 clean, 1 all green\nset size_m=0.5 height_m=0.0015 density=8900 friction=0.45 bounce=0.25\n"
"n = noise scale=4 octaves=7 gain=0.6\nn2 = noise scale=22 octaves=4\nq = norm n\ninvp = inv $patina\nlow = sub q invp 0.05\nm0 = add low 0.0\nmask = smooth m0 lo=-0.06 hi=0.1\nmetal = smooth m0 lo=0.0 hi=0.04 to0=1 to1=0\ngr = ramp n2 0.2:#2f6d62 0.5:#5da392 0.8:#8cc4b0\nbrown = ramp q 0:#fbd3c0 0.45:#e2a283 0.9:#8d5a44\nbase = mul brown $color\nalbedo = mix base gr mask\ncrust = mul mask n2 0.5\nh0 = mul n2 0.08\nheight = add crust h0 0.1\nr = levels q to0=0.2 to1=0.48\nrough = mix r 0.88 mask\n"},
{"rust", "ferrugem rust rusty enferrujado oxidado",
"param rust 0.55 // 0 none, 1 all\nset size_m=1 height_m=0.004 density=7700 friction=0.65 bounce=0.2\n"
"n = noise scale=4 octaves=8 gain=0.62\nq = norm n\nn2 = noise scale=26 octaves=5\nn3 = noise scale=9 octaves=5 seed=4\nk = inv $rust\ns = sub q k\nmask = smooth s lo=-0.05 hi=0.08\npit = cells scale=48 out=f1\npb = levels pit lo=0 hi=0.7 to0=0 to1=1\nrc = ramp n2 0.15:#3a1a0e 0.4:#6e3115 0.62:#9a4e1f 0.85:#b8752f\nrc2 = tone rc n3 vary=0.7\nst = tone #a9aaab n3 vary=0.25\nalbedo = mix st rc2 mask\nmetal = smooth s lo=0.0 hi=0.03 to0=1 to1=0\na = mul mask 0.35\nb = mul mask n2 0.45\nc = mul mask pb 0.15\nheight = add a b c 0.05\nr = levels n3 to0=0.35 to1=0.55\nrough = mix r 0.93 mask\n"},
{"painted_metal", "pintado painted tinta paint lataria chipped descascado",
"param color #2f6f8f\nparam wear 0.3\nset size_m=1 height_m=0.0012 density=7800 friction=0.5 bounce=0.25\n"
"n = noise scale=5 octaves=8 gain=0.62\nq = norm n\nk = inv $wear\ns = sub q k\nmask = smooth s lo=0.0 hi=0.02\nnear = smooth s lo=-0.09 hi=0.0\npeel = noise scale=70 octaves=2\nn3 = noise scale=7 octaves=6 seed=3\nrc = ramp peel 0.2:#4a2313 0.6:#84451f 0.9:#a4683a\npa = tone $color n3 vary=0.22\nedge = mix pa #7a4a30 near amount=0.35\nalbedo = mix edge rc mask\nbare = smooth s lo=0.1 hi=0.16\nsteel = tone #b4b6b8 n3 vary=0.2\nalbedo = mix albedo steel bare\nmetal = max bare 0\np1 = mul peel 0.05\np2 = inv mask\np3 = mul p2 0.7\nheight = add p1 p3 0.05\nr = levels n3 lo=0.2 hi=0.8 to0=0.28 to1=0.46\nr1 = mix r 0.9 mask\nrough = mix r1 0.4 bare\n"},
{"wood", "madeira wood carvalho oak nogueira walnut pinho pine tabua",
"param color #a9774a\nparam rings 13\nset size_m=0.6 height_m=0.0009 density=700 friction=0.5 bounce=0.3\n"
"wx = noise sx=6 sy=2 octaves=4\nring = wood wx rings=$rings warp=0.035 seed=1\nlate = wood wx rings=$rings warp=0.035 out=late seed=1\n"
"fib = noise sx=170 sy=5 octaves=3 gain=0.6\npores = strands count=5200 length=0.028 width=0.0016 angle=90 spread=3 out=mask\nray = strands count=1400 length=0.05 width=0.003 angle=90 spread=4 out=mask seed=5\nbig = noise sx=5 sy=2 octaves=4\n"
"early = tone $color bright=1.13\ndark = tone $color bright=0.52 sat=1.08\nc1 = mix early dark ring amount=0.42\nc2 = mix c1 dark late amount=0.55\nc3 = tone c2 fib vary=0.42\nc4 = tone c3 big vary=0.4 warm=0.25\nc5 = mix c4 dark ray amount=0.12\nalbedo = mix c5 #2b1a10 pores amount=0.42\n"
"a = mul fib 0.3\nb = mul pores -0.45\nc = mul late 0.12\nheight = add a b c 0.55\nr1 = levels fib to0=0.5 to1=0.62\nr2 = mul pores 0.18\nr3 = mul late -0.08\nrough = add r1 r2 r3\n"},
{"planks", "tabuas planks assoalho deck piso floorboards taco",
"param color #8b6544\nparam boards 6\nset size_m=1.2 height_m=0.006 density=650 friction=0.55 bounce=0.3\n"
"wx = noise sx=12 sy=2 octaves=4\nring = wood wx boards=$boards rings=7 warp=0.012 seed=1\nlate = wood wx boards=$boards rings=7 warp=0.012 out=late seed=1\ngap = bricks cols=1 rows=$boards dir=v gap=0.004 bevel=0.004 shift=random out=height\nid = bricks cols=1 rows=$boards dir=v shift=random out=id\n"
"fib = noise sx=220 sy=5 octaves=3 gain=0.6\npores = strands count=6000 length=0.025 width=0.0011 angle=90 spread=3 out=mask\ndirt = noise scale=5 octaves=6\n"
"dark = tone $color bright=0.5 sat=1.05\nc1 = mix $color dark ring amount=0.4\nc2 = mix c1 dark late amount=0.5\nc3 = tone c2 fib vary=0.4\nc4 = tone c3 id vary=0.55 warm=0.35\nc5 = mix c4 #24160d pores amount=0.4\nc6 = tone c5 dirt vary=0.45\nalbedo = mix #0f0a07 c6 gap\n"
"lift = mul id 0.12\na = mul fib 0.05\nb = mul pores -0.05\nc = add 0.75 lift a b\nheight = mul gap c\nr = levels dirt lo=0.2 hi=0.8 to0=0.48 to1=0.75\nrough = mix 0.95 r gap\n"},
{"parquet", "parquet taco assoalho encerado polido polished hardwood floor",
"param color #a97c50\nparam boards 8\nset size_m=1.2 height_m=0.0012 density=700 friction=0.45 bounce=0.3 clearcoat=0.2 clearcoat_rough=0.25\n"
"wx = noise sx=10 sy=2 octaves=3\nring = wood wx boards=$boards rings=5 warp=0.012 seed=1\ngap = bricks cols=1 rows=$boards dir=v gap=0.0016 bevel=0.0016 shift=random out=height\nid = bricks cols=1 rows=$boards dir=v shift=random out=id\n"
"fib = noise sx=220 sy=5 octaves=3 gain=0.6\npores = strands count=5000 length=0.022 width=0.0008 angle=90 spread=3 out=mask\ndark = tone $color bright=0.72 sat=1.05\nc1 = mix $color dark ring amount=0.3\nc2 = tone c1 fib vary=0.16\nc3 = tone c2 id vary=0.24 warm=0.15\nc4 = mix c3 #4a3020 pores amount=0.16\nalbedo = mix #3a2616 c4 gap\n"
"a = mul fib 0.04\nc = add 0.9 a\nheight = mul gap c\nr = levels fib to0=0.34 to1=0.44\nrough = mix 0.8 r gap\n"},
{"timber", "madeira lisa folheada veneer envernizada movel moveis furniture",
"param color #b08256\nset size_m=0.8 height_m=0.0003 density=700 friction=0.45 bounce=0.3 clearcoat=0.15 clearcoat_rough=0.3\n"
"wx = noise sx=5 sy=1 octaves=4\nring = wood wx rings=10 warp=0.03 seed=1\nfib = noise sx=180 sy=4 octaves=3 gain=0.6\npores = strands count=4200 length=0.024 width=0.001 angle=90 spread=2 out=mask\nbig = noise sx=4 sy=1 octaves=3\n"
"dark = tone $color bright=0.7 sat=1.05\nc1 = mix $color dark ring amount=0.34\nc2 = tone c1 fib vary=0.18\nc3 = tone c2 big vary=0.16 warm=0.1\nalbedo = mix c3 dark pores amount=0.3\na = mul fib 0.4\nb = mul pores -0.3\nheight = add a b 0.5\nrough = levels fib to0=0.38 to1=0.5\n"},
{"wall_paint", "tinta parede interna lisa interior paint matte fosca",
"param color #ece8e0\nset size_m=1.5 height_m=0.0006 density=1300 friction=0.7 bounce=0.15\n"
"fine = noise scale=110 octaves=3\nmid = noise scale=40 octaves=3\nbig = noise scale=2 octaves=4\na = mul fine 0.6\nb = mul mid 0.4\nheight = add a b\nalbedo = tone $color big vary=0.035\nrough = levels fine to0=0.82 to1=0.92\n"},
{"bark", "casca bark tronco trunk arvore tree",
"param color #6b5440\nset size_m=0.6 height_m=0.03 density=500 friction=0.9 bounce=0.1\n"
"wx = noise sx=6 sy=4 octaves=4\nwy = noise sx=6 sy=4 octaves=4 seed=1\ne = cells wx wy sx=11 sy=4 out=edge warp=0.13\nplate = smooth e lo=0.02 hi=0.4\nfib = noise wx wy sx=60 sy=12 octaves=4 type=ridged warp=0.06\nfine = noise scale=30 octaves=5\nid = cells wx wy sx=11 sy=4 out=id warp=0.13\n"
"a = mul plate 0.6\nb = mul plate fib 0.25\nc = mul fine 0.15\nheight = add a b c\nc1 = tone $color id vary=0.35\nc2 = tone c1 fib vary=0.7\nc3 = tone c2 fine vary=0.6\ndk = tone $color bright=0.25\nc4 = mix dk c3 plate\nmoss = noise scale=3 octaves=6 seed=8\nmm = smooth moss lo=0.58 hi=0.75\nalbedo = mix c4 #56612c mm amount=0.45\nrough = levels fine to0=0.85 to1=1\n"},
{"granite", "granito granite pedra stone polida",
"param color #a39a92\nset size_m=0.5 height_m=0.0003 density=2700 friction=0.55 bounce=0.3\n"
"wx = noise scale=20 octaves=3\nwy = noise scale=20 octaves=3 seed=1\nid = cells wx wy scale=52 out=id warp=0.03\nid2 = cells wx wy scale=95 out=id warp=0.02\ne = cells wx wy scale=52 out=edge warp=0.03\nbig = noise scale=4 octaves=4\n"
"gr = ramp id 0:#6f6a68 0.3:#8f8a88 0.55:#b9b2ac 0.8:#d6cec6 1:#c49c88\nm1 = smooth id2 lo=0.8 hi=0.83\nc1 = mix gr #23211f m1\nc2 = overlay c1 $color\nc2b = mix c1 c2 0.5\nalbedo = tone c2b big vary=0.25\nheight = mul id 0.6\nr = levels id to0=0.25 to1=0.42\nrough = add r 0\n"},
{"marble", "marmore marble",
"param color #e4e1dc\nparam vein #6a6a70\nset size_m=1 height_m=0.0002 density=2700 friction=0.4 bounce=0.3 clearcoat=0.3 clearcoat_rough=0.1\n"
"wx = noise scale=3 octaves=6 gain=0.55\nwy = noise scale=3 octaves=6 gain=0.55 seed=1\nv1 = noise wx wy scale=2 octaves=2 type=ridged warp=0.7\nv2 = noise wx wy scale=5 octaves=3 type=ridged warp=0.4 seed=3\na = smooth v1 lo=0.86 hi=0.99\nb = smooth v2 lo=0.84 hi=0.99 to1=0.55\ncl = noise wx wy scale=2 octaves=5 warp=0.5\nc0 = tone $color cl vary=0.28\nm = max a b\nfade = noise scale=3 octaves=3 seed=9\nff = smooth fade lo=0.3 hi=0.7\nmm = mul m ff\nalbedo = mix c0 $vein mm amount=0.8\nheight = mul cl 0.5\nrough = levels cl to0=0.14 to1=0.26\n"},
{"rock", "rocha rock penhasco cliff pedregulho boulder montanha",
"param color #7d766c\nset size_m=3 height_m=0.25 density=2600 friction=0.8 bounce=0.2\n"
"wx = noise scale=4 octaves=5\nwy = noise scale=4 octaves=5 seed=1\nf1 = cells wx wy scale=4 out=f1 warp=0.2\nf2 = cells wx wy scale=9 out=f1 warp=0.15\nn = noise scale=5 octaves=9 gain=0.55\nr = noise wx wy scale=4 octaves=6 type=ridged warp=0.1\n"
"a = mul f1 0.42\nb = mul f2 0.18\nc = mul n 0.3\nd = mul r 0.12\nh0 = add a b c d\nheight = norm h0 cut=0.001\ncv = curv height r=0.02 gain=5\nsed = noise wx wy sx=2 sy=10 octaves=5 warp=0.1\nc1 = tone $color n vary=0.6\nc2 = tone c1 sed vary=0.6 warm=0.35\nlt = tone $color bright=1.35 sat=0.7\ndk = tone $color bright=0.45\nhi = smooth cv lo=0.55 hi=0.9\nlo = smooth cv lo=0.1 hi=0.45\nc3 = mix c2 lt hi amount=0.5\nc4 = mix dk c3 lo\nlic = noise scale=6 octaves=7 seed=7\nlm = smooth lic lo=0.62 hi=0.7\nalbedo = mix c4 #8d9068 lm amount=0.35\nrough = levels n to0=0.78 to1=0.97\n"},
{"cobblestone", "paralelepipedo cobblestone calcada pavimento cobble rua antiga",
"param color #7c7a77\nset size_m=1.5 height_m=0.04 density=2500 friction=0.75 bounce=0.2\n"
"wx = noise scale=6 octaves=4\nwy = noise scale=6 octaves=4 seed=1\ne = cells wx wy scale=11 jitter=0.55 out=edge warp=0.035\nid = cells wx wy scale=11 jitter=0.55 out=id warp=0.035\nst = smooth e lo=0.07 hi=0.5\nflat = pow st exp=0.6\nn = noise scale=14 octaves=7\nsand = noise scale=60 octaves=4\n"
"a = mul flat 0.7\nb = mul flat id 0.12\nc = mul n 0.18\nheight = add a b c\nc1 = tone $color id vary=0.6 warm=0.3\nc2 = tone c1 n vary=0.6\nso = ramp sand 0.2:#3a3128 0.8:#6d5f4d\nm = smooth e lo=0.05 hi=0.14\nalbedo = mix so c2 m\nr = levels n to0=0.6 to1=0.85\nrough = mix 0.97 r m\n"},
{"brick", "tijolo brick alvenaria parede wall muro",
"param color #94492f\nset size_m=1 height_m=0.012 density=1900 friction=0.8 bounce=0.2\n"
"wx = noise scale=16 octaves=4\nwy = noise scale=16 octaves=4 seed=1\nh = bricks wx wy cols=4 rows=12 gap=0.012 bevel=0.008 round=0.006 warp=0.008\nid = bricks wx wy cols=4 rows=12 out=id warp=0.008\nn = noise scale=20 octaves=6\nn2 = noise scale=5 octaves=6\npit = scatter shape=pebble count=900 size=0.012 vary=0.8 out=mask\nsand = noise scale=110 octaves=3\n"
"lift = mul id 0.12\na = mul n 0.14\nb = mul pit -0.14\nc = add 0.62 lift a b\nbr = mul h c\nmo = mul sand 0.14\nheight = max br mo\nc1 = tone $color id vary=0.7 warm=0.25\nc2 = tone c1 n vary=0.55\nc3 = tone c2 n2 vary=0.45\nc4 = mix c3 #3a1d14 pit amount=0.35\nmc = ramp sand 0.2:#8f877b 0.8:#b9b1a4\nm = smooth h lo=0.25 hi=0.6\nalbedo = mix mc c4 m\nrough = levels n to0=0.8 to1=0.96\n"},
{"concrete", "concreto concrete cimento cement",
"param color #9a9893\nset size_m=2 height_m=0.004 density=2400 friction=0.75 bounce=0.2\n"
"n = noise scale=3 octaves=8 gain=0.55\nq = norm n\nfine = noise scale=70 octaves=4\nholes = scatter shape=pebble count=420 size=0.009 vary=0.85 out=mask\nho = blur holes r=0.0007\nwx = noise scale=5 octaves=6\nwy = noise scale=5 octaves=6 seed=1\ncr = cells wx wy scale=2 out=edge warp=0.4\nc1 = smooth cr lo=0 hi=0.008\nck = inv c1\ncm = noise scale=3 octaves=3 seed=5\ncmm = smooth cm lo=0.5 hi=0.62\ncrack = mul ck cmm\n"
"a = mul q 0.25\nb = mul fine 0.16\nc = mul ho -0.4\nd = mul crack -0.5\nheight = add a b c d 0.5\nt1 = tone $color q vary=0.36\nt2 = tone t1 fine vary=0.22\nstain = noise sx=7 sy=2 octaves=6 seed=6\ns = smooth stain lo=0.55 hi=0.85\nt3 = mix t2 #6f6a60 s amount=0.35\nt4 = mix t3 #4a4742 ho amount=0.6\nalbedo = mix t4 #2a2826 crack amount=0.85\nrough = levels fine to0=0.78 to1=0.95\n"},
{"asphalt", "asfalto asphalt estrada road rua street pista",
"param color #46464a\nset size_m=1 height_m=0.005 density=2300 friction=0.9 bounce=0.15\n"
"s1 = scatter shape=chip count=15000 size=0.026 vary=0.7 layers=0.5\nid = scatter shape=chip count=15000 size=0.026 vary=0.7 layers=0.5 out=id\ntar = noise scale=60 octaves=4\nbig = noise scale=3 octaves=6\na = mul s1 0.75\nb = mul tar 0.25\nheight = add a b\nst = ramp id 0:#4a4a4c 0.5:#68686a 0.85:#85827d 1:#a09c96\nc1 = overlay st $color\nc1b = mix st c1 0.55\ntop = smooth s1 lo=0.3 hi=0.65\nc2 = mix #1d1d1f c1b top\nalbedo = tone c2 big vary=0.5\nr = levels tar to0=0.8 to1=0.95\nrough = add r 0\n"},
{"plaster", "reboco plaster gesso stucco parede pintada painted wall",
"param color #d3c9b4\nset size_m=2 height_m=0.004 density=1300 friction=0.7 bounce=0.15\n"
"wx = noise scale=5 octaves=3\nwy = noise scale=5 octaves=3 seed=1\ntr = noise wx wy scale=7 octaves=5 type=billow warp=0.12\nfine = noise scale=90 octaves=3\nbig = noise scale=2 octaves=6\na = mul tr 0.7\nb = mul fine 0.15\nheight = add a b\nc1 = tone $color big vary=0.2\ncv = curv height r=0.01 gain=3\nalbedo = tone c1 cv vary=0.22\nrough = levels fine to0=0.85 to1=0.96\n"},
{"soil", "terra soil dirt solo chao earth ground lama mud barro",
"param color #5f452f\nparam wet 0 // 0 dry, 1 mud\nset size_m=2 height_m=0.05 density=1500 friction=0.8 bounce=0.05\n"
"n = noise scale=5 octaves=9 gain=0.56\ncl = cells n n scale=26 out=cone warp=0.12\npeb = scatter shape=pebble count=750 size=0.022 vary=0.8 layers=0.3\npm = scatter shape=pebble count=750 size=0.022 vary=0.8 layers=0.3 out=mask\npid = scatter shape=pebble count=750 size=0.022 vary=0.8 layers=0.3 out=id\nroots = strands count=320 length=0.07 width=0.0022 angle=0 spread=360 curl=120 out=mask\n"
"a = mul n 0.6\nb = mul cl 0.16\nc = mul peb 0.2\nd = mul roots 0.05\nheight = add a b c d\nc1 = tone $color n vary=1.0\nfine = noise scale=60 octaves=4\nc2 = tone c1 fine vary=0.6 warm=0.15\npc = ramp pid 0:#5b5348 0.6:#857b6d 1:#a39786\nc3 = mix c2 pc pm amount=0.85\nc4 = mix c3 #3a2a1b roots amount=0.6\nwetc = tone c4 bright=0.5 sat=1.15\nalbedo = mix c4 wetc $wet\nr1 = levels fine to0=0.86 to1=1\nhn = norm height\nlow = smooth hn lo=0.25 hi=0.7\nrw = levels low to0=0.1 to1=0.55\nrough = mix r1 rw $wet\n"},
{"sand", "areia sand praia beach deserto desert duna dune",
"param color #c9a877\nset size_m=1.5 height_m=0.03 density=1600 friction=0.7 bounce=0.02\n"
"wx = noise scale=3 octaves=4\nwy = noise scale=3 octaves=4 seed=1\nrp = wave wx wy fx=1 fy=14 warp=0.3\nr2 = pow rp exp=1.5\ngrain = noise scale=200 octaves=2\nw = white\nbig = noise scale=3 octaves=5\na = mul r2 0.55\nb = mul big 0.35\nc = mul grain 0.05\nheight = add a b c\nc1 = tone $color big vary=0.25\nc2 = tone c1 grain vary=0.3\nc3 = tone c2 w vary=0.3\nalbedo = tone c3 rp vary=0.16\nrough = levels grain to0=0.86 to1=0.98\n"},
{"gravel", "cascalho gravel brita pedrinhas pebbles seixo",
"param color #8a857d\nset size_m=1 height_m=0.035 density=1700 friction=0.8 bounce=0.1\n"
"h1 = scatter shape=pebble count=1500 size=0.075 vary=0.6 layers=0.6\nid = scatter shape=pebble count=1500 size=0.075 vary=0.6 layers=0.6 out=id\nid2 = tile id nx=1 ny=1\nn = noise scale=30 octaves=5\nb = mul n 0.06\na = mul h1 0.94\nheight = add a b\nc1 = ramp id 0:#5d5a57 0.35:#837d75 0.6:#a39a8d 0.8:#8b7664 1:#bdb7ad\nc2 = overlay c1 $color\nc2b = mix c1 c2 0.4\nc3 = tone c2b n vary=0.5\nlow = smooth h1 lo=0.15 hi=0.6\nalbedo = mix #2c2620 c3 low\nrough = levels n to0=0.65 to1=0.9\n"},
{"grass", "grama grass gramado relva lawn vegetacao vegetation campo mato",
"param color #55752b\nparam dry 0.2\nset size_m=0.8 height_m=0.035 density=300 friction=0.75 bounce=0.05 twosided=no\n"
"f = noise scale=5 octaves=3\nh = strands f count=16000 length=0.12 width=0.011 angle=90 spread=300 curl=22 turn=80 taper=1 layers=0.75\nid = strands f count=16000 length=0.12 width=0.011 angle=90 spread=300 curl=22 turn=80 taper=1 layers=0.75 out=id\nal = strands f count=16000 length=0.12 width=0.011 angle=90 spread=300 curl=22 turn=80 taper=1 layers=0.75 out=along\nac = strands f count=16000 length=0.12 width=0.011 angle=90 spread=300 curl=22 turn=80 taper=1 layers=0.75 out=across\n"
"height = max h 0\nbig = noise scale=3 octaves=5\nc1 = tone $color id vary=0.7 warm=0.25\nc2 = tone c1 al vary=0.6\nc3 = tone c2 ac vary=0.25\nk = inv $dry\ns = sub id k\ndm = smooth s lo=0 hi=0.05\nc4 = mix c3 #a08d4e dm amount=0.75\nlow = smooth h lo=0.1 hi=0.6\nc5 = mix #1c1d0d c4 low\nalbedo = tone c5 big vary=0.45\nrough = levels ac to0=0.75 to1=0.55\n"},
{"moss", "musgo moss",
"param color #4d6124\nset size_m=0.3 height_m=0.009 density=200 friction=0.8 bounce=0.05 sheen=#2a3010 sheen_rough=0.6\n"
"wx = noise scale=6 octaves=3\nwy = noise scale=6 octaves=3 seed=1\nb1 = cells wx wy scale=7 out=cone warp=0.12\nb2 = cells wx wy scale=16 out=cone warp=0.06\nst = scatter shape=blade count=20000 size=0.032 vary=0.5 layers=0.6 aspect=0.28\nid = scatter shape=blade count=20000 size=0.032 vary=0.5 layers=0.6 aspect=0.28 out=id\na = mul b1 0.35\nb = mul b2 0.2\nc = mul st 0.45\nheight = add a b c\nq = norm height\nc1 = tone $color id vary=0.7 warm=0.3\nc2 = tone c1 st vary=0.7\nlow = smooth q lo=0.05 hi=0.6\nalbedo = mix #12160a c2 low\nrough = 0.92\n"},
{"leaves", "folhas leaves foliage folhagem outono autumn litter floresta forest",
"param color #7c6a2c\nset size_m=1 height_m=0.04 density=150 friction=0.7 bounce=0.05\n"
"h = scatter shape=leaf count=1300 size=0.15 vary=0.45 layers=0.8\nid = scatter shape=leaf count=1300 size=0.15 vary=0.45 layers=0.8 out=id\nve = scatter shape=leaf count=1300 size=0.15 vary=0.45 layers=0.8 out=vein\nn = noise scale=24 octaves=5\nheight = max h 0\nc1 = ramp id 0:#4a3318 0.3:#7a4a1e 0.5:#9a6a26 0.7:#8a7a30 0.85:#5e6a2a 1:#a4461f\nc2 = overlay c1 $color\nc2b = mix c1 c2 0.35\nc3 = tone c2b n vary=0.7\nlt = tone c3 bright=1.4\nc4 = mix c3 lt ve amount=0.5\nlow = smooth h lo=0.2 hi=0.75\nalbedo = mix #171009 c4 low\nr = levels n to0=0.55 to1=0.8\nrough = add r 0\n"},
{"fur", "pelo fur pelagem cachorro dog gato cat cavalo horse urso bear lobo wolf animal coat",
"param color #8a6440\nparam length 0.12\nset size_m=0.2 height_m=0.006 density=300 friction=0.7 bounce=0.1 sheen=#4a4038 sheen_rough=0.45\n"
"f = noise scale=3 octaves=3\nh = strands f count=26000 length=$length width=0.0042 angle=90 spread=16 curl=18 turn=70 taper=0.95 layers=0.55\nid = strands f count=26000 length=$length width=0.0042 angle=90 spread=16 curl=18 turn=70 taper=0.95 layers=0.55 out=id\nal = strands f count=26000 length=$length width=0.0042 angle=90 spread=16 curl=18 turn=70 taper=0.95 layers=0.55 out=along\n"
"cl = noise f f sx=14 sy=4 octaves=3 warp=0.2\na = mul h 0.8\nb = mul cl 0.2\nheight = add a b\nroot = tone $color bright=0.4\ntip = tone $color bright=1.3 sat=0.9\nc1 = mix root tip al\nc2 = tone c1 id vary=0.7 warm=0.12\nc3 = tone c2 cl vary=0.45\nlow = smooth h lo=0.15 hi=0.6\nalbedo = mix root c3 low\nrough = levels id to0=0.5 to1=0.72\n"},
{"rubber", "borracha rubber pneu tire",
"param color #2b2b2d\nset size_m=0.3 height_m=0.0004 density=1100 friction=1 bounce=0.7\n"
"n = noise scale=60 octaves=4\nbig = noise scale=4 octaves=5\nheight = max n 0\nalbedo = tone $color big vary=0.3\nr = levels big to0=0.72 to1=0.9\nrough = add r 0\n"},
{"plastic", "plastico plastic toy brinquedo",
"param color #d0402a\nparam roughness 0.35\nset size_m=0.3 height_m=0.00015 density=1050 friction=0.4 bounce=0.5\n"
"n = noise scale=50 octaves=2\nsmu = noise scale=4 octaves=5\nheight = max n 0\nalbedo = tone $color smu vary=0.05\nr = levels smu lo=0.3 hi=0.8 to0=-0.04 to1=0.1\nrough = add $roughness r\n"},
{"ice", "gelo ice frozen congelado",
"param color #b5d3de\nset size_m=2 height_m=0.004 density=917 friction=0.05 bounce=0.2 ior=1.31 clearcoat=0.6 clearcoat_rough=0.08\n"
"wx = noise scale=4 octaves=5\nwy = noise scale=4 octaves=5 seed=1\ne = cells wx wy scale=4 out=edge warp=0.3\nc1 = smooth e lo=0 hi=0.02\nck = inv c1\nn = noise scale=4 octaves=7\nfr = noise scale=9 octaves=7 type=ridged\na = mul n 0.5\nb = mul ck -0.3\nheight = add a b 0.4\nt = tone $color n vary=0.4\nt2 = mix t #eef6f8 ck amount=0.7\nfm = smooth fr lo=0.6 hi=0.95\nalbedo = mix t2 #f0f5f6 fm amount=0.5\nr = levels n to0=0.08 to1=0.2\nr2 = mul fm 0.3\nrough = add r r2\n"},
{"snow", "neve snow",
"param color #e6ebf0\nset size_m=2 height_m=0.04 density=300 friction=0.25 bounce=0.02\n"
"n = noise scale=3 octaves=7 gain=0.45\ng = noise scale=160 octaves=2\na = mul n 0.9\nb = mul g 0.05\nheight = add a b\nalbedo = tone $color n vary=0.08\nrough = levels g to0=0.75 to1=0.95\n"},
{"lava", "lava magma",
"param heat 1\nset size_m=2 height_m=0.12 density=2500 friction=0.8 bounce=0 emissive=6\n"
"wx = noise scale=4 octaves=5\nwy = noise scale=4 octaves=5 seed=1\ne = cells wx wy scale=5 out=edge warp=0.22\nn = noise scale=8 octaves=7\nup = smooth e lo=0.02 hi=0.35\na = mul up 0.7\nb = mul up n 0.3\nheight = add a b\nalbedo = ramp n 0.2:#1f1b1a 0.8:#3b3432\nhot = inv up\ng = mul hot hot $heat\nemissive = ramp g 0:#000000 0.35:#5a0800 0.7:#ff4a08 1:#ffc860\nrough = levels n to0=0.7 to1=0.95\n"},
/* cartoes com recorte: vegetacao, cabelo e pelo em malha de poucas faces. A textura repete so na horizontal */
{"grass_card", "tufo tuft capim blades",
"param color #55752b\nset size_m=0.5 height_m=0.004 density=300 alpha=cut cutoff=0.4 twosided=yes\n"
"h = strands count=90 length=0.9 width=0.028 angle=-90 spread=34 curl=40 taper=0.97 layers=0.6 wrapy=no\nid = strands count=90 length=0.9 width=0.028 angle=-90 spread=34 curl=40 taper=0.97 layers=0.6 wrapy=no out=id\nal = strands count=90 length=0.9 width=0.028 angle=-90 spread=34 curl=40 taper=0.97 layers=0.6 wrapy=no out=along\nopacity = strands count=90 length=0.9 width=0.028 angle=-90 spread=34 curl=40 taper=0.97 layers=0.6 wrapy=no out=mask\n"
"height = max h 0\nc1 = tone $color id vary=0.6 warm=0.25\nc2 = tone c1 al vary=0.9\nalbedo = mix $color c2 opacity\nao = levels al to0=0.35 to1=1\nrough = 0.65\n"},
{"rubble_wall", "muralha castelo castle rubble fieldstone muro pedra stone wall medieval alvenaria",
"param color #716a5d\nset size_m=2.6 height_m=0.045 density=2300 friction=0.8 bounce=0.2\n"
"wx = noise scale=7 octaves=5\nwy = noise scale=7 octaves=5 seed=1\n"
"e = cells wx wy sx=7 sy=13 jitter=0.72 out=edge warp=0.03\nid = cells wx wy sx=7 sy=13 jitter=0.72 out=id warp=0.03\ne2 = cells wx wy sx=19 sy=27 jitter=0.9 out=edge warp=0.02 seed=4\nst = smooth e lo=0.05 hi=0.2\nflat = pow st exp=0.45\nchip = smooth e2 lo=0 hi=0.12\nn = noise scale=12 octaves=8 gain=0.58\nbig = noise scale=2 octaves=6 seed=7\nsand = noise scale=90 octaves=4\nstain = noise sx=7 sy=2 octaves=6 seed=6\n"
"a = mul flat 0.55\nb = mul flat id 0.2\nc = mul n 0.26\nd = mul chip 0.04\nheight = add a b c d\nc1 = tone $color id vary=0.39 warm=0.10\nc2 = tone c1 n vary=0.75\nc3 = tone c2 big vary=0.35 warm=0.05\ns = smooth stain lo=0.52 hi=0.8\nc4 = mix c3 #4b4639 s amount=0.42\nli = scatter shape=pebble count=260 size=0.03 vary=0.9 out=mask\nlb = mul li n 1.2\nc5 = mix c4 #a7a58a lb amount=0.4\n"
"so = ramp sand 0.2:#6f675a 0.8:#857c6c\n"
"m = smooth e lo=0.045 hi=0.11\nalbedo = mix so c5 m\nr = levels n to0=0.76 to1=0.95\nrough = mix 0.97 r m\n"},
{"ashlar", "cantaria silhar ashlar dressed stone block bloco castelo castle",
"param color #80786a\nset size_m=2 height_m=0.014 density=2400 friction=0.75 bounce=0.2\n"
"wx = noise scale=9 octaves=5\nwy = noise scale=9 octaves=5 seed=1\nh = bricks wx wy cols=4 rows=7 gap=0.008 bevel=0.014 round=0.012 shift=random warp=0.006\nid = bricks wx wy cols=4 rows=7 shift=random out=id warp=0.006\nn = noise scale=9 octaves=8 gain=0.6\nbig = noise scale=2 octaves=6 seed=7\npit = scatter shape=pebble count=900 size=0.01 vary=0.9 out=mask\ntool = strands count=2600 length=0.05 width=0.0022 angle=62 spread=9 out=mask\nsand = noise scale=110 octaves=3\n"
"a = mul id 0.14\nb = mul n 0.3\nc = mul pit -0.16\nd = mul tool -0.07\nt = add 0.55 a b c d\nbr = mul h t\nmo = mul sand 0.16\nheight = max br mo\nc1 = tone $color id vary=0.22 warm=0.08\nc2 = tone c1 n vary=0.6\nc3 = tone c2 big vary=0.4 warm=0.04\nc4 = mix c3 #4d473c pit amount=0.35\nmc = ramp sand 0.2:#746c5e 0.8:#8a8171\nm = smooth h lo=0.2 hi=0.6\nalbedo = mix mc c4 m\nrough = levels n to0=0.76 to1=0.94\n"},
{"daub", "taipa pau a pique adobe daub cob barro caiado limewash cal enxaimel",
"param color #cdbf9f\nset size_m=2.4 height_m=0.02 density=1500 friction=0.7 bounce=0.1\n"
"n = noise scale=2 octaves=8 gain=0.55\nq = norm n\nlump = noise scale=6 octaves=3 seed=3\nfine = noise scale=60 octaves=5\ntrow = noise sx=5 sy=16 octaves=5 seed=8\nstraw = strands count=1500 length=0.03 width=0.0014 angle=20 spread=80 curl=20 out=mask\nwx = noise scale=5 octaves=6\nwy = noise scale=5 octaves=6 seed=1\ncr = cells wx wy scale=5 out=edge warp=0.25\nc1 = smooth cr lo=0 hi=0.012\nck = inv c1\ncm = noise scale=3 octaves=3 seed=5\ncmm = smooth cm lo=0.52 hi=0.64\ncrack = mul ck cmm\n"
"a = mul lump 0.42\nb = mul fine 0.1\nc = mul straw 0.07\nd = mul crack -0.3\ne = mul trow 0.2\nheight = add a b c d e 0.2\nt1 = tone $color q vary=0.3 warm=0.05\nt2 = tone t1 fine vary=0.14\nstain = noise sx=8 sy=2 octaves=6 seed=6\ns = smooth stain lo=0.55 hi=0.9\nt3 = mix t2 #8d7a5c s amount=0.4\nt4 = mix t3 #a48a56 straw amount=0.3\nalbedo = mix t4 #4a3c2a crack amount=0.75\nrough = levels fine to0=0.86 to1=0.97\n"},
{"thatch", "palha colmo sape thatch telhado straw roof cobertura",
"param color #8f7a55\nset size_m=1.6 height_m=0.05 density=250 friction=0.8 bounce=0.1\n"
"h1 = strands count=9000 length=0.2 width=0.0042 angle=90 spread=9 curl=12 layers=0.8 out=height\nid1 = strands count=9000 length=0.2 width=0.0042 angle=90 spread=9 curl=12 layers=0.8 out=id\nh2 = strands count=2600 length=0.14 width=0.0032 angle=90 spread=24 curl=30 layers=0.8 out=height seed=4\nid2 = strands count=2600 length=0.14 width=0.0032 angle=90 spread=24 curl=30 layers=0.8 out=id seed=4\nm2 = strands count=2600 length=0.14 width=0.0032 angle=90 spread=24 curl=30 layers=0.8 out=mask seed=4\nbig = noise sx=5 sy=3 octaves=6\nlay = noise sx=3 sy=9 octaves=4 seed=3\nfine = noise sx=120 sy=8 octaves=3\n"
"a = mul h1 0.5\nb = mul h2 0.22\nc = mul lay 0.35\nheight = add a b c\nc1 = tone $color id1 vary=0.52 warm=0.05\nc2 = tone $color id2 vary=0.42 bright=1.25\nc3 = mix c1 c2 m2\nc4 = tone c3 big vary=0.6 warm=0.03\nao = smooth h1 lo=0.05 hi=0.6\nc5 = mix #2a2116 c4 ao\nalbedo = tone c5 fine vary=0.3\nrough = 0.97\n"},
{"clay_tiles", "telha barro clay tile plana telhado roof ceramica",
"param color #75432f\nset size_m=1.28 height_m=0.018 density=1900 friction=0.7 bounce=0.2\n"
"wx = noise scale=9 octaves=4\nwy = noise scale=9 octaves=4 seed=1\nh = bricks wx wy cols=7 rows=8 gap=0.005 bevel=0.004 round=0.006 warp=0.004\nid = bricks wx wy cols=7 rows=8 out=id warp=0.004\nv = bricks wx wy cols=7 rows=8 out=v warp=0.004\nn = noise scale=16 octaves=7\nbig = noise scale=3 octaves=6 seed=4\nmoss = noise scale=7 octaves=7 seed=9\n"
"a = mul v 0.4\nb = mul n 0.12\nc = mul id 0.22\nd = add 0.2 a b c\nheight = mul h d\nc1 = tone $color id vary=0.49 warm=0.10\nc2 = tone c1 n vary=0.5\nc3 = tone c2 big vary=0.5\nmm = smooth moss lo=0.58 hi=0.78\nc4 = mix c3 #55543a mm amount=0.55\ns = smooth h lo=0.15 hi=0.6\nalbedo = mix #21130d c4 s\nrough = levels n to0=0.76 to1=0.95\n"},
{"shingles", "telha madeira shingle shake cavaco ripa telhado roof wood",
"param color #675b4d\nset size_m=1.28 height_m=0.016 density=600 friction=0.6 bounce=0.2\n"
"h = bricks cols=9 rows=8 gap=0.006 bevel=0.003 shift=random out=height\nid = bricks cols=9 rows=8 shift=random out=id\nv = bricks cols=9 rows=8 shift=random out=v\nfib = noise sx=150 sy=6 octaves=4 gain=0.6\nsplit = strands count=1500 length=0.07 width=0.0018 angle=90 spread=3 out=mask\nbig = noise scale=3 octaves=6 seed=4\nmoss = noise scale=7 octaves=7 seed=9\n"
"a = mul v 0.35\nb = mul fib 0.16\nc = mul id 0.25\ns1 = mul split -0.14\nd = add 0.24 a b c s1\nheight = mul h d\nc1 = tone $color id vary=0.47 warm=0.07\nc2 = tone c1 fib vary=0.6\nc3 = tone c2 big vary=0.45\nc4 = mix c3 #2b241c split amount=0.6\nmm = smooth moss lo=0.58 hi=0.78\nc5 = mix c4 #5a5b42 mm amount=0.5\ns = smooth h lo=0.15 hi=0.6\nalbedo = mix #17120d c5 s\nrough = 0.93\n"},
{"slate_tiles", "ardosia slate telha telhado roof lousa",
"param color #5b6068\nset size_m=1.28 height_m=0.01 density=2700 friction=0.6 bounce=0.2\n"
"wx = noise scale=14 octaves=4\nwy = noise scale=14 octaves=4 seed=1\nh = bricks wx wy cols=6 rows=8 gap=0.004 bevel=0.003 warp=0.004\nid = bricks wx wy cols=6 rows=8 out=id warp=0.004\nv = bricks wx wy cols=6 rows=8 out=v warp=0.004\nn = noise sx=9 sy=14 octaves=8 gain=0.6\nbig = noise scale=3 octaves=6 seed=4\nli = scatter shape=pebble count=300 size=0.014 vary=0.9 out=mask\n"
"a = mul v 0.4\nb = mul n 0.2\nc = mul id 0.25\nd = add 0.16 a b c\nheight = mul h d\nc1 = tone $color id vary=0.36 warm=0.09\nc2 = tone c1 n vary=0.55\nc3 = tone c2 big vary=0.4 warm=0.04\nlb = mul li n 1.3\nc4 = mix c3 #8b8c74 lb amount=0.5\ns = smooth h lo=0.15 hi=0.6\nalbedo = mix #101113 c4 s\nrough = levels n to0=0.5 to1=0.8\n"},
{"flagstones", "laje flagstone lajeado piso pedra stone floor paving",
"param color #756d5f\nset size_m=2.4 height_m=0.012 density=2500 friction=0.7 bounce=0.2\n"
"wx = noise scale=6 octaves=5\nwy = noise scale=6 octaves=5 seed=1\ne = cells wx wy sx=5 sy=6 jitter=0.62 out=edge warp=0.04\nid = cells wx wy sx=5 sy=6 jitter=0.62 out=id warp=0.04\nst = smooth e lo=0.02 hi=0.075\nn = noise scale=6 octaves=8 gain=0.58\nwear = noise scale=2 octaves=5 seed=7\nsand = noise scale=90 octaves=4\n"
"a = mul st 0.5\nb = mul st id 0.12\nc = mul n 0.22\nheight = add a b c\nc1 = tone $color id vary=0.31 warm=0.09\nc2 = tone c1 n vary=0.55\nc3 = tone c2 wear vary=0.4\nso = ramp sand 0.2:#40382d 0.8:#6d6352\nm = smooth e lo=0.018 hi=0.04\nalbedo = mix so c3 m\nr1 = levels n to0=0.62 to1=0.9\nrough = mix 0.95 r1 m\n"},
{"oak_beam", "viga beam carvalho oak old velho antigo hewn madeira rustica",
"param color #6a5238\nset size_m=1 height_m=0.012 density=720 friction=0.55 bounce=0.3\n"
"wx = noise sx=7 sy=2 octaves=5\nring = wood wx boards=1 rings=9 warp=0.03\nfib = noise sx=130 sy=4 octaves=5 gain=0.62\nchk = strands count=60 length=0.36 width=0.0022 angle=90 spread=3 curl=5 taper=1 out=mask\nfine = strands count=3800 length=0.05 width=0.0011 angle=90 spread=3 out=mask\nhew = noise sx=5 sy=11 octaves=2 seed=5\nbig = noise scale=3 octaves=6 seed=3\n"
"a = mul fib 0.24\nb = mul chk -0.5\nc = mul hew 0.4\nd = mul ring 0.08\ne = mul fine -0.08\nheight = add 0.5 a b c d e\ndark = tone $color bright=0.55\nc1 = mix $color dark ring amount=0.5\nc2 = tone c1 fib vary=0.75\nc3 = tone c2 big vary=0.5 warm=0.06\nc4 = mix c3 #1d130b chk amount=0.6\nalbedo = mix c4 #2a1d12 fine amount=0.4\nrough = levels fib to0=0.72 to1=0.95\n"},
{"straw", "palha straw feno hay capim seco",
"param color #b39355\nset size_m=0.8 height_m=0.03 density=120 friction=0.7 bounce=0.1\n"
"h = strands count=3600 length=0.16 width=0.0036 angle=0 spread=180 curl=22 layers=0.8 out=height\nid = strands count=3600 length=0.16 width=0.0036 angle=0 spread=180 curl=22 layers=0.8 out=id\nn = noise scale=5 octaves=6\nheight = add h 0\nc1 = tone $color id vary=0.49 warm=0.04\nc2 = tone c1 n vary=0.45\nao = smooth h lo=0.05 hi=0.6\nalbedo = mix #3a2a14 c2 ao\nrough = 0.95\n"},
{"hair_card", "cabelo hair mecha crina mane",
"param color #3a2417\nset size_m=0.25 height_m=0.002 density=300 alpha=cut cutoff=0.35 twosided=yes\n"
"h = strands count=420 length=1.05 width=0.0085 angle=-90 spread=7 curl=14 taper=0.8 layers=0.6 wrapy=no\nid = strands count=420 length=1.05 width=0.0085 angle=-90 spread=7 curl=14 taper=0.8 layers=0.6 wrapy=no out=id\nal = strands count=420 length=1.05 width=0.0085 angle=-90 spread=7 curl=14 taper=0.8 layers=0.6 wrapy=no out=along\nopacity = strands count=420 length=1.05 width=0.0085 angle=-90 spread=7 curl=14 taper=0.8 layers=0.6 wrapy=no out=mask\n"
"height = max h 0\nc1 = tone $color id vary=0.9 warm=0.15\ntip = tone $color bright=1.5\nc2 = mix c1 tip al amount=0.4\nalbedo = mix $color c2 opacity\nao = levels al to0=0.5 to1=1\nrough = levels id to0=0.35 to1=0.5\n"},
};
#define MTL_NPRE (int)(sizeof g_mtl_presets / sizeof g_mtl_presets[0])
/* nome exato; senao a palavra do pedido que mais combina ("a mesa de madeira escura" -> wood). NULL: nada combina */
static const MtlPreset *mtl_preset(const char *q) {
    char t[400]; size_t n = 0; for (; q[n] && n < sizeof t - 1; n++) t[n] = (char)tolower((unsigned char)q[n]);
    t[n] = 0;
    static const char *const AC[][2] = { {"á","a"},{"à","a"},{"ã","a"},{"â","a"},{"é","e"},{"ê","e"},{"í","i"},{"ó","o"},{"ô","o"},{"õ","o"},{"ú","u"},{"ç","c"},{"Á","a"},{"Ç","c"},{"É","e"} };
    for (size_t i = 0; i < sizeof AC / sizeof AC[0]; i++) for (char *p; (p = strstr(t, AC[i][0])); ) { p[0] = AC[i][1][0]; memmove(p + 1, p + 2, strlen(p + 2) + 1); }
    for (char *p = t; *p; p++) if (!isalnum((unsigned char)*p) && *p != '_') *p = ' ';
    for (int i = 0; i < MTL_NPRE; i++) if (!strcmp(g_mtl_presets[i].name, t)) return &g_mtl_presets[i];
    int bs = 0; const MtlPreset *b = NULL;
    for (int i = 0; i < MTL_NPRE; i++) {
        char w[60]; int s = 0, pos = 0;
        for (const char *p = t; *p; ) {
            while (*p == ' ') p++;
            const size_t l = strcspn(p, " "); if (!l) break;
            if (l < 40) {
                pos++;
                char L[400]; snprintf(L, sizeof L, " %s %s ", g_mtl_presets[i].name, g_mtl_presets[i].words); snprintf(w, sizeof w, " %.*s ", (int)l, p);
                int hit = strstr(L, w) != NULL; if (!hit && l > 3 && p[l - 1] == 's') { snprintf(w, sizeof w, " %.*s ", (int)l - 1, p); hit = strstr(L, w) != NULL; }
                if (hit) s += strncmp(L + 1, p, l) || L[1 + l] != ' ' ? 10 : 14;
                if (hit && s < 15) s += pos == 1 ? 1 : 0;      /* empate: a primeira palavra do pedido decide */
            }
            p += l;
        }
        if (s > bs) { bs = s; b = &g_mtl_presets[i]; }
    }
    return b;
}
