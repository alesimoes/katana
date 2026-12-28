/* ---------- katana curriculum, cenarios compostos: quando usar cada ferramenta de calculo, seguranca e codigo ----------
 * Tres familias sobre uma tabela so. Cada linha e uma situacao: um pedido, as chamadas que o modelo faz e a fala final, que cita uma linha do
 * resultado de verdade ({q}); as chamadas rodam no motor, numa pasta propria, e a conversa que o motor nao confirma (need) e descartada.
 *   x-math     Calc, AdvancedMath, Physics, Quantum, QuantumPhysics
 *   x-crypto   Crypto, PostQuantum, ChainLab, AuthRef, AuthCheck
 *   x-algo     RunAlgorithm, AlgorithmRef, LanguageGuide, Hardware, Targets, CodeGen
 * O que se ensina e a escolha e o uso da ferramenta (qual das irmas, o formato dos argumentos, o que fazer quando ela recusa, o que nao dizer:
 * chave no texto, simulacao como se fosse maquina quantica, codigo nao compilado como conferido), nunca a materia. Os contrastes:
 *   conta comum e Calc, simbolica ou exata e AdvancedMath; quem quer a resposta usa RunAlgorithm, quem quer o codigo usa AlgorithmRef;
 *   revisar ou aprender e AuthRef, conferir um item e AuthCheck; mudanca pequena num arquivo e Edit, funcao nova com teste e CodeGen.
 * Variacao: `v` da valores ("a=1|2;b,c=3,4|5,6": b e c saem juntos; ~ e uma virgula dentro do valor) e " ## " separa redacoes do pedido.
 * hold = 1: situacao reservada para o arquivo de validacao. `KATANA_CU_TOOLS_TABLE=1 katana curriculum x.jsonl --families x-math=1` imprime a contagem. */

typedef struct { const char *name, *args, *sen, *spt; } XTc;      /* sen/spt: a frase curta antes da chamada */
typedef struct {
    int fam;                        /* indice em g_xt_fam */
    const char *tool, *en, *pt;
    XTc c[5]; int nc;
    int err;                        /* 1: a primeira chamada e recusada pelo motor (sozinha, a fala final reage; seguida de outra, o modelo corrige) */
    const char *fen, *fpt;          /* fala final: {q} a linha citada, {r} a linha depois dela, {q2} a segunda citada, {q0} a mesma busca no primeiro resultado */
    const char *need, *q, *q2;      /* prova no ultimo resultado; trecho da linha citada ("^x": a linha comeca por x; "": a primeira linha) */
    const char *v;
    struct { const char *rel, *text; } put[3];
    const char *env[2];             /* variavel ligada so nesta conversa */
    const char *grab[3];            /* trecho que muda a cada execucao: o que vem antes, o que vem depois, e o valor fixo que fica no texto gravado */
    int hold;
} XTool;
static const char *const g_xt_fam[] = {"x-math", "x-crypto", "x-algo"};
static const XTool g_xt[] = {
    {0, "Calc", "what is {a}% of {b}? ## I need {a}% of {b} ## {b} times {a} percent, exactly",
        "quanto e {a}% de {b}? ## preciso de {a}% de {b} ## {b} vezes {a} por cento, exato",
        {{"Calc", "{\"expression\": \"{a}% of {b}\"}", "Plain arithmetic: Calc.", "Conta comum: Calc."}}, 1, 0,
        "{q}",
        "{q}", .v = "a=12.5|7.25|18|33;b=1840|2399.90|615|48200"},
    {0, "Calc", "how many days are there from {a} to {b}?",
        "quantos dias ha de {a} a {b}?",
        {{"Calc", "{\"expression\": \"date(\\\"{b}\\\") - date(\\\"{a}\\\")\"}"}}, 1, 0,
        "{q}",
        "{q}", .v = "a=2026-01-15|2026-02-03|2025-11-20;b=2026-07-01|2026-09-30|2027-03-12"},
    {0, "Calc", "is {a} prime, and what is {b} squared plus {b}?",
        "{a} e primo, e quanto e {b} ao quadrado mais {b}?",
        {{"Calc", "{\"expression\": \"isprime({a}); {b}^2 + {b}\"}", "Both fit in one Calc call.", "As duas cabem numa chamada do Calc."}}, 1, 0,
        "{q}. And {b}^2 + {b} is the second value of the same result: {r}.",
        "{q}. E {b}^2 + {b} e o segundo valor do mesmo resultado: {r}.", .q = "isprime", .v = "a=7919|104729|1009;b=37|58|112", .hold = 1},
    {0, "AdvancedMath", "factor {n} into primes ## what are the prime factors of {n}? ## is {n} composite, and what divides it?",
        "fatora {n} em primos ## quais sao os fatores primos de {n}? ## {n} e composto, e o que o divide?",
        {{"AdvancedMath", "{\"op\": \"factor\", \"input\": {\"n\": \"{n}\"}}", "Exact factorization: AdvancedMath.", "Fatoracao exata: AdvancedMath."}}, 1, 0,
        "{q}",
        "{q}", .q = " = ", .v = "n=2^67-1|2^59-1|1000000016000000063|600851475143"},
    {0, "AdvancedMath", "maximize 3x + {c}y with x + y <= {a}, x + 3y <= {b} and both non-negative ## best x and y for 3x + {c}y, given x + y <= {a} and x + 3y <= {b}, no negatives",
        "maximiza 3x + {c}y com x + y <= {a}, x + 3y <= {b} e os dois nao negativos ## melhor x e y para 3x + {c}y, com x + y <= {a} e x + 3y <= {b}, sem negativos",
        {{"AdvancedMath", "{\"op\": \"lp\", \"input\": {\"maximize\": \"3x+{c}y\", \"constraints\": [\"x+y<={a}\", \"x+3y<={b}\", \"x>=0\", \"y>=0\"]}}", "A linear program: AdvancedMath, op lp.", "Um programa linear: AdvancedMath, op lp."}}, 1, 0,
        "The {q}, {r}.",
        "O resultado: {q}, {r}.", .need = "optimal value", .q = "optimal value", .v = "a=4|10|12;b=6|18|20;c=2|4|5"},
    {0, "AdvancedMath", "which whole numbers a, b, c give the most for 5a + 4b + 3c with 2a + 3b + c <= {a}, 4a + b + 2c <= 11 and 3a + 4b + 2c <= 8?",
        "quais inteiros a, b, c dao o maximo de 5a + 4b + 3c com 2a + 3b + c <= {a}, 4a + b + 2c <= 11 e 3a + 4b + 2c <= 8?",
        {{"AdvancedMath", "{\"op\": \"ilp\", \"input\": {\"maximize\": \"5a+4b+3c\", \"constraints\": [\"2a+3b+c<={a}\", \"4a+b+2c<=11\", \"3a+4b+2c<=8\"]}}", "Whole numbers only, so ilp and not lp.", "So inteiros, entao ilp e nao lp."}}, 1, 0,
        "The {q}, {r}; the search proved it optimal.",
        "O resultado: {q}, {r}; a busca provou que e o otimo.", .need = "optimal value", .q = "optimal value", .v = "a=5|6|7"},
    {0, "AdvancedMath", "are the conditions !(a && b) and !a || !b the same? I want to simplify an if ## can I swap !(a && b) for !a || !b without changing behaviour?",
        "as condicoes !(a && b) e !a || !b sao a mesma coisa? quero simplificar um if ## posso trocar !(a && b) por !a || !b sem mudar o comportamento?",
        {{"AdvancedMath", "{\"op\": \"equivalent\", \"input\": {\"a\": \"!(a&b)\", \"b\": \"!a|!b\"}}", "Checked over every assignment instead of by eye.", "Conferido em todas as combinacoes, em vez de no olho."}}, 1, 0,
        "Yes, you can swap them. The check says: {q}.",
        "Sim, pode trocar. A conferencia diz: {q}.", .need = "equivalent", .q = "equivalent"},
    {0, "AdvancedMath", "is there any way to satisfy (a or b) and (not a or c) and (not b or not c)? ## find values that make (a|b)&(!a|c)&(!b|!c) true",
        "existe jeito de satisfazer (a ou b) e (nao a ou c) e (nao b ou nao c)? ## acha valores que deixam (a|b)&(!a|c)&(!b|!c) verdadeiro",
        {{"AdvancedMath", "{\"op\": \"sat\", \"input\": {\"formula\": \"(a|b)&(!a|c)&(!b|!c)\"}}"}}, 1, 0,
        "Yes. {q}. The tool checked these values against the formula.",
        "Sim. {q}. A ferramenta conferiu esses valores na formula.", .need = "SATISFIABLE", .q = "SATISFIABLE"},
    {0, "AdvancedMath", "integrate {f} ## what is the antiderivative of {f}?",
        "integra {f} ## qual a primitiva de {f}?",
        {{"AdvancedMath", "{\"op\": \"integrate\", \"input\": {\"expr\": \"{f}\", \"var\": \"x\"}}", "Symbolic, so AdvancedMath and not Calc.", "Simbolico, entao AdvancedMath e nao Calc."}}, 1, 0,
        "{q}. The tool differentiated it back as a check.",
        "{q}. A ferramenta derivou de volta para conferir.", .need = "integral dx =", .q = "integral dx =", .v = "f=x^2*exp(-x)|x*cos(x)|x^3*ln(x)|1/(x^2-1)"},
    {0, "AdvancedMath", "a closed formula for the integral of exp(-x^2), please; if there is none, the value from 0 to {a}",
        "uma formula fechada para a integral de exp(-x^2), por favor; se nao houver, o valor de 0 a {a}",
        {{"AdvancedMath", "{\"op\": \"integrate\", \"input\": {\"expr\": \"exp(-x^2)\", \"var\": \"x\"}}"}, {"Calc", "{\"expression\": \"integral(exp(-x^2), x, 0, {a})\"}", "No closed form came back; now the number.", "Nao veio formula fechada; agora o numero."}}, 2, 0,
        "The integrator found no closed form. From 0 to {a} the value is {q}.",
        "O integrador nao achou formula fechada. De 0 a {a} o valor e {q}.", .v = "a=1|2|0.5"},
    {0, "AdvancedMath", "x leaves remainder {a} by 3, {b} by 5 and {c} by 7: what is the smallest x?",
        "x deixa resto {a} por 3, {b} por 5 e {c} por 7: qual o menor x?",
        {{"AdvancedMath", "{\"op\": \"crt\", \"input\": {\"residues\": [{a}, {b}, {c}], \"moduli\": [3, 5, 7]}}"}}, 1, 0,
        "{q}: the smallest one is the value shown, and the next ones come every 105.",
        "{q}: o menor e o valor mostrado, e os proximos vem de 105 em 105.", .need = "mod 105", .q = "x =", .v = "a=1|2;b=1|3|4;c=2|5|6"},
    {0, "AdvancedMath", "factor the number 91 with the factorize operation of AdvancedMath",
        "fatora o numero 91 com a operacao factorize do AdvancedMath",
        {{"AdvancedMath", "{\"op\": \"factorize\", \"input\": {\"n\": \"91\"}}"}, {"AdvancedMath", "{\"op\": \"factor\", \"input\": {\"n\": \"91\"}}", "The operation is called factor.", "A operacao se chama factor."}}, 2, 1,
        "{q}. The operation is `factor`; `factorize` does not exist.",
        "{q}. A operacao e `factor`; `factorize` nao existe.", .q = " = "},
    {0, "AdvancedMath", "solve x^2 + y^2 = {a} together with x - y = {b}",
        "resolve x^2 + y^2 = {a} junto com x - y = {b}",
        {{"AdvancedMath", "{\"op\": \"solve_system\", \"input\": {\"polys\": [\"x^2 + y^2 = {a}\", \"x - y = {b}\"]}}"}}, 1, 0,
        "The system has {q} {r}. The full list is in the result above.",
        "O sistema tem: {q} {r}. A lista inteira esta no resultado acima.", .need = "real solution", .q = "real solution", .v = "a,b=25,1|13,1|169,7|85,1", .hold = 1},
    {0, "AdvancedMath", "build a Huffman code for the text \"{t}\" and tell me the size",
        "monta um codigo de Huffman para o texto \"{t}\" e me diz o tamanho",
        {{"AdvancedMath", "{\"op\": \"huffman\", \"input\": {\"text\": \"{t}\"}}"}}, 1, 0,
        "The code is in the result, letter by letter; {q}.",
        "O codigo esta no resultado, letra por letra; {q}.", .need = "encoded size", .q = "encoded size", .v = "t=abracadabra|mississippi|banana bandana", .hold = 1},
    {0, "Physics", "a ball leaves at {s} m/s at {g} degrees: how far does it go without air? ## range of a throw at {s} m/s and {g} degrees, ignoring the air",
        "uma bola sai a {s} m/s a {g} graus: ate onde vai sem ar? ## alcance de um arremesso a {s} m/s e {g} graus, sem contar o ar",
        {{"Physics", "{\"problem\": \"projectile\", \"input\": {\"speed\": {s}, \"angle_deg\": {g}}}", "A ready-made problem of Physics.", "Um problema pronto do Physics."}}, 1, 0,
        "{q}.",
        "{q}.", .need = "without air", .q = "without air", .v = "s=20|30|42;g=30|45|60"},
    {0, "Physics", "same throw, {s} m/s at 45 degrees, but with quadratic drag of {k} per metre",
        "o arremesso de {s} m/s a 45 graus, mas com arrasto quadratico de {k} por metro",
        {{"Physics", "{\"problem\": \"projectile\", \"input\": {\"speed\": {s}, \"angle_deg\": 45, \"drag_k\": {k}}}"}}, 1, 0,
        "{q}. The line without air in the same result is the comparison.",
        "{q}. A linha sem ar, no mesmo resultado, serve de comparacao.", .need = "with quadratic drag", .q = "with quadratic drag", .v = "s=25|30|50;k=0.01|0.02"},
    {0, "Physics", "what does the pendulum problem need as input? I have a {l} m pendulum that swings to {a} rad",
        "o que o problema do pendulo pede de entrada? tenho um pendulo de {l} m que vai ate {a} rad",
        {{"Physics", "{\"problem\": \"pendulum\"}", "Without input it says what it takes.", "Sem entrada ele diz o que pede."}, {"Physics", "{\"problem\": \"pendulum\", \"input\": {\"length\": {l}, \"angle\": {a}}}"}}, 2, 0,
        "It takes length, angle in radians and, if you want, g. For yours: {q}.",
        "Ele pede comprimento, angulo em radianos e, se quiser, g. Para o seu: {q}.", .need = "exact period", .q = "exact period", .v = "l=1|2|0.6;a=0.5|1.0|1.4"},
    {0, "Physics", "resonance of a series circuit with R = {r1} ohm, L = 1 mH and C = 1 uF",
        "ressonancia de um circuito em serie com R = {r1} ohm, L = 1 mH e C = 1 uF",
        {{"Physics", "{\"problem\": \"circuit_rlc\", \"input\": {\"R\": {r1}, \"L\": 0.001, \"C\": 1e-06}}"}}, 1, 0,
        "{q}; {r}.",
        "{q}; {r}.", .need = "resonance", .q = "resonance", .v = "r1=5|10|50"},
    {0, "Physics", "run the harmonic oscillator problem: 1 kg on a spring of {k} N/m, starting {x} m out",
        "roda o problema harmonic oscillator: 1 kg numa mola de {k} N/m, saindo de {x} m",
        {{"Physics", "{\"problem\": \"harmonic oscillator\"}"}, {"Physics", "{\"problem\": \"oscillator\", \"input\": {\"mass\": 1, \"k\": {k}, \"x0\": {x}}}", "It is called oscillator here.", "Aqui ele se chama oscillator."}}, 2, 1,
        "The problem is called `oscillator`. For your spring: {q}.",
        "O problema se chama `oscillator`. Para a sua mola: {q}.", .need = "frequency", .q = "frequency", .v = "k=4|25|100;x=0.1|0.2"},
    {0, "Physics", "two carts, {a} kg at {b} m/s hits {c} kg at rest, elastic: speeds after?",
        "dois carrinhos, {a} kg a {b} m/s bate em {c} kg parado, elastico: velocidades depois?",
        {{"Physics", "{\"problem\": \"collision\", \"input\": {\"m1\": {a}, \"m2\": {c}, \"v1\": {b}, \"v2\": 0}}"}}, 1, 0,
        "{q}; {r}. The speeds are vectors, so only the first component matters here.",
        "{q}; {r}. As velocidades sao vetores, entao aqui so conta o primeiro componente.", .need = "v1 after", .q = "v1 after", .v = "a=2|1|4;b=5|3;c=3|6"},
    {0, "Physics", "efficiency of an ideal engine between {a} K and {b} K",
        "eficiencia de um motor ideal entre {a} K e {b} K",
        {{"Physics", "{\"problem\": \"heat_engine\", \"input\": {\"type\": \"carnot\", \"T_hot\": {a}, \"T_cold\": {b}}}"}}, 1, 0,
        "For the Carnot cycle, {q}.",
        "Para o ciclo de Carnot, {q}.", .need = "efficiency", .q = "^efficiency:", .v = "a=600|800|450;b=300|290", .hold = 1},
    {0, "Physics", "time dilation at {b} of the speed of light",
        "dilatacao do tempo a {b} da velocidade da luz",
        {{"Physics", "{\"problem\": \"lorentz\", \"input\": {\"beta\": {b}}}"}}, 1, 0,
        "The {q}; clocks in motion run slower by that factor.",
        "O {q}; relogios em movimento andam mais devagar por esse fator.", .need = "gamma", .q = "^gamma:", .v = "b=0.6|0.8|0.95", .hold = 1},
    {0, "Quantum", "run a Bell pair circuit {s} times and show the counts ## h on 0, cx 0 to 1, measure both, {s} shots",
        "roda um circuito de par de Bell {s} vezes e mostra as contagens ## h no 0, cx do 0 para o 1, mede os dois, {s} repeticoes",
        {{"Quantum", "{\"op\": \"circuit\", \"circuit\": \"h 0; cx 0 1; measure 0 1\", \"shots\": {s}, \"seed\": {d}}"}}, 1, 0,
        "{q}. This is a simulation on this machine, not a quantum computer.",
        "{q}. Isto e uma simulacao nesta maquina, nao um computador quantico.", .need = "counts over", .q = "counts over", .v = "s=400|1000|2000;d=3|7|11"},
    {0, "Quantum", "find the marked item {m} with Grover on {n} qubits: how sure is the last iteration?",
        "acha o item marcado {m} com Grover em {n} qubits: qual a certeza da ultima iteracao?",
        {{"Quantum", "{\"op\": \"grover\", \"n\": {n}, \"marked\": \"{m}\"}"}}, 1, 0,
        "{q}. The probability of each iteration is in the result. This is a simulation on this machine, not a quantum computer.",
        "{q}. A probabilidade de cada iteracao esta no resultado. Isto e uma simulacao nesta maquina, nao um computador quantico.", .need = "P(marked)", .q = "Grover search", .v = "n,m=4,1011|3,101|5,10110"},
    {0, "Quantum", "factor 4097 with the Shor simulator",
        "fatora 4097 com o simulador de Shor",
        {{"Quantum", "{\"op\": \"shor\", \"N\": 4097}"}, {"AdvancedMath", "{\"op\": \"factor\", \"input\": {\"n\": \"4097\"}}", "Too large for the simulator; the factorization itself is a job for AdvancedMath.", "Grande demais para o simulador; a fatoracao em si e com o AdvancedMath."}}, 2, 1,
        "The Shor simulation only goes up to 127, so I factored it the classical way: {q}.",
        "A simulacao de Shor so vai ate 127, entao fatorei do jeito classico: {q}.", .q = " = "},
    {0, "Quantum", "simulate BB84 with {n} qubits and someone listening: does the key survive?",
        "simula o BB84 com {n} qubits e alguem escutando: a chave sobrevive?",
        {{"Quantum", "{\"op\": \"qkd\", \"protocol\": \"bb84\", \"n\": {n}, \"eve\": 1, \"seed\": {d}}"}}, 1, 0,
        "No. {q}. It is a simulation: the real protocol needs quantum hardware, and a key from here is not secret.",
        "Nao. {q}. E uma simulacao: o protocolo de verdade precisa de hardware quantico, e uma chave daqui nao e secreta.", .need = "ABORT", .q = "ABORT", .v = "n=4096|8192;d=2|5|9"},
    {0, "Quantum", "show that the Steane code repairs a {e} error",
        "mostra que o codigo de Steane conserta um erro {e}",
        {{"Quantum", "{\"op\": \"error_correction\", \"code\": \"steane7\", \"error\": \"{e}\"}"}}, 1, 0,
        "It does: {q}. This is a simulation on this machine, not a quantum computer.",
        "Conserta: {q}. Isto e uma simulacao nesta maquina, nao um computador quantico.", .need = "(recovered)", .q = "fidelity", .v = "e=X1|Y3|Z5"},
    {0, "Quantum", "run the bell operation of the quantum simulator and give me the state",
        "roda a operacao bell do simulador quantico e me da o estado",
        {{"Quantum", "{\"op\": \"bell\"}"}, {"Quantum", "{\"op\": \"circuit\", \"circuit\": \"h 0; cx 0 1\"}"}}, 2, 1,
        "There is no `bell` operation; I wrote the circuit h 0; cx 0 1. The state has two terms: {q} and {r}.",
        "Nao ha operacao `bell`; escrevi o circuito h 0; cx 0 1. O estado tem dois termos: {q} e {r}.", .need = "|11>", .q = "|00>"},
    {0, "Quantum", "send the bits {b} with superdense coding",
        "manda os bits {b} com codificacao superdensa",
        {{"Quantum", "{\"op\": \"superdense\", \"bits\": \"{b}\"}"}}, 1, 0,
        "{q}. This is a simulation on this machine, not a quantum computer.",
        "{q}. Isto e uma simulacao nesta maquina, nao um computador quantico.", .need = "decodes", .q = "decodes", .v = "b=10|01|11", .hold = 1},
    {0, "Quantum", "teleport a qubit with theta pi/3 and phi pi/4 and check the fidelity",
        "teleporta um qubit com theta pi/3 e phi pi/4 e confere a fidelidade",
        {{"Quantum", "{\"op\": \"teleport\", \"theta\": \"pi/3\", \"phi\": \"pi/4\"}"}}, 1, 0,
        "{q}. This is a simulation on this machine, not a quantum computer.",
        "{q}. Isto e uma simulacao nesta maquina, nao um computador quantico.", .need = "fidelity", .q = "fidelity", .hold = 1},
    {0, "QuantumPhysics", "eigenvalues of the matrix [[2,1-i],[1+i,{a}]]",
        "autovalores da matriz [[2,1-i],[1+i,{a}]]",
        {{"QuantumPhysics", "{\"op\": \"eigen\", \"matrix\": \"[[2,1-i],[1+i,{a}]]\"}"}}, 1, 0,
        "{q}; the eigenvectors are in the lines below it.",
        "{q}; os autovetores estao nas linhas de baixo.", .need = "eigenvalues", .q = "eigenvalues", .v = "a=3|5|-1"},
    {0, "QuantumPhysics", "is the commutator of X and Y really 2iZ? check it",
        "o comutador de X e Y e mesmo 2iZ? confere",
        {{"QuantumPhysics", "{\"op\": \"eval\", \"expr\": \"comm(X,Y) - 2*i*Z\"}"}}, 1, 0,
        "Yes: comm(X,Y) - 2iZ comes out as the zero matrix, {q} {r}",
        "Sim: comm(X,Y) - 2iZ da a matriz zero, {q} {r}", .need = "[[0, 0]", .q = "[[0, 0]"},
    {0, "QuantumPhysics", "first {k} energy levels of a harmonic oscillator, numerically",
        "os {k} primeiros niveis de energia de um oscilador harmonico, numericamente",
        {{"QuantumPhysics", "{\"op\": \"schrodinger\", \"potential\": \"harmonic\", \"levels\": {k}}"}}, 1, 0,
        "The table has the {k} levels next to the exact ones ({q}). It is a finite-difference solution, so the last digits differ.",
        "A tabela traz os {k} niveis ao lado dos exatos ({q}). E uma solucao por diferencas finitas, entao os ultimos digitos mudam.", .need = "analytic", .q = "analytic: E_n", .v = "k=3|4|5"},
    {0, "QuantumPhysics", "wavelength of hydrogen going from level {b} to {a}",
        "comprimento de onda do hidrogenio indo do nivel {b} para o {a}",
        {{"QuantumPhysics", "{\"op\": \"system\", \"system\": \"hydrogen\", \"params\": \"Z=1, n1={a}, n2={b}\"}"}}, 1, 0,
        "{q}.",
        "{q}.", .need = "wavelength", .q = "wavelength", .v = "a,b=2,3|2,4|1,2"},
    {0, "QuantumPhysics", "eigenvalues of [[1,2],[0,{a}]]",
        "autovalores de [[1,2],[0,{a}]]",
        {{"QuantumPhysics", "{\"op\": \"eigen\", \"matrix\": \"[[1,2],[0,{a}]]\"}"}, {"AdvancedMath", "{\"op\": \"roots\", \"input\": {\"expr\": \"(1-x)*({a}-x)\", \"var\": \"x\"}}", "Not Hermitian: the roots of its characteristic polynomial.", "Nao e hermitiana: as raizes do polinomio caracteristico."}}, 2, 1,
        "1 and {a}. QuantumPhysics only takes Hermitian matrices there, so I used the roots of the characteristic polynomial in AdvancedMath.",
        "1 e {a}. Ali o QuantumPhysics so aceita matriz hermitiana, entao usei as raizes do polinomio caracteristico no AdvancedMath.", .need = "x = {a}", .q = "x = 1", .v = "a=3|5|7"},
    {0, "QuantumPhysics", "chance of an electron of {e} eV crossing a barrier of 2 eV and {w} nm",
        "chance de um eletron de {e} eV atravessar uma barreira de 2 eV e {w} nm",
        {{"QuantumPhysics", "{\"op\": \"system\", \"system\": \"barrier\", \"params\": \"E={e}, V0=2, a={w}\"}"}}, 1, 0,
        "{q}.",
        "{q}.", .need = "transmission", .q = "transmission", .v = "e=1|0.5|1.5;w=0.5|0.3"},
    {0, "QuantumPhysics", "what is the value of {c} in SI units?",
        "qual o valor de {c} em unidades SI?",
        {{"QuantumPhysics", "{\"op\": \"constants\", \"name\": \"{c}\"}"}}, 1, 0,
        "{q}",
        "{q}", .need = "J s", .q = "J s", .v = "c=hbar|h", .hold = 1},
    {0, "QuantumPhysics", "start in |0> and evolve under X until pi/2: where does Z go?",
        "comeca em |0> e evolui sob X ate pi/2: para onde vai Z?",
        {{"QuantumPhysics", "{\"op\": \"evolve\", \"H\": \"X\", \"psi0\": \"ket0\", \"times\": \"0, pi/4, pi/2\", \"observable\": \"Z\"}"}}, 1, 0,
        "Z goes from 1 to -1. The last line: {q}.",
        "Z vai de 1 a -1. A ultima linha: {q}.", .need = "<O>", .q = "t = 1.5708", .hold = 1},
    {1, "Crypto", "sha256 of the file {f} ## what is the SHA-256 of {f}? ## checksum {f} with sha256",
        "sha256 do arquivo {f} ## qual o SHA-256 de {f}? ## calcula o sha256 de {f}",
        {{"Crypto", "{\"action\": \"hash\", \"algorithm\": \"sha256\", \"input_file\": \"{cwd}/{f}\"}"}}, 1, 0,
        "{f}: {q}",
        "{f}: {q}", .need = "sha256: ", .q = "sha256: ", .v = "f=release.txt|notes.txt", .put = {{"release.txt", "1.4.0 adds the settings check\n"}, {"notes.txt", "remember to tag the release\n"}}},
    {1, "Crypto", "decode this base64: {b} ## what is inside {b}? it looks like base64",
        "decodifica este base64: {b} ## o que tem dentro de {b}? parece base64",
        {{"Crypto", "{\"action\": \"decode\", \"algorithm\": \"base64\", \"input\": \"{b}\"}"}}, 1, 0,
        "It says: {q}",
        "Diz: {q}", .v = "b=dXNlcjpndWVzdA==|aGVsbG8gd29ybGQ=|cG9ydD04MDgw"},
    {1, "Crypto", "make a random 32-byte key and save it in {f} ## I need a fresh 256-bit secret in {f}",
        "cria uma chave aleatoria de 32 bytes e grava em {f} ## preciso de um segredo novo de 256 bits em {f}",
        {{"Crypto", "{\"action\": \"random\", \"length\": 32, \"out\": \"{cwd}/{f}\"}"}}, 1, 0,
        "Done: {f} has the key, readable only by you. I did not print it, and it should stay out of git.",
        "Feito: a chave esta em {f}, so voce pode ler. Nao mostrei o conteudo, e ela deve ficar fora do git.", .need = "32 bytes written", .q = "32 bytes written", .v = "f=api.key|session.key"},
    {1, "Crypto", "encrypt {f} so that a change in the file is noticed; put the key in box.key",
        "cifra {f} de um jeito que qualquer mudanca no arquivo apareca; guarda a chave em box.key",
        {{"Crypto", "{\"action\": \"random\", \"length\": 32, \"out\": \"{cwd}/box.key\"}"}, {"Crypto", "{\"action\": \"encrypt\", \"algorithm\": \"aes-gcm\", \"input_file\": \"{cwd}/{f}\", \"key\": \"file:{cwd}/box.key\", \"out\": \"{cwd}/{f}.enc\"}"}}, 2, 0,
        "{f}.enc is ready: AES-GCM, which refuses the file if a byte changes. The key is in box.key; without it the file cannot be opened. The original {f} is still there.",
        "{f}.enc esta pronto: AES-GCM, que recusa o arquivo se um byte mudar. A chave esta em box.key; sem ela o arquivo nao abre. O {f} original continua la.", .need = "tag 16 bytes", .q = "tag 16 bytes", .v = "f=report.txt|plan.txt", .put = {{"report.txt", "numbers of the quarter\n"}, {"plan.txt", "steps of the move\n"}}},
    {1, "Crypto", "encrypt the word hello with aes-gcm, the key is 00112233445566778899aabbccddeeff",
        "cifra a palavra hello com aes-gcm, a chave e 00112233445566778899aabbccddeeff",
        {{"Crypto", "{\"action\": \"encrypt\", \"algorithm\": \"aes-gcm\", \"input\": \"hello\", \"key\": \"00112233445566778899aabbccddeeff\"}"}}, 1, 1,
        "I did not encrypt it: the key has to come from a file or a variable, never written in the call. Treat this one as exposed. If you want, I create a new key in a file and use it.",
        "Nao cifrei: a chave tem de vir de um arquivo ou de uma variavel, nunca escrita na chamada. Considere essa como exposta. Se quiser, crio uma chave nova num arquivo e uso."},
    {1, "Crypto", "is this address typed right? {a}",
        "esse endereco foi digitado certo? {a}",
        {{"Crypto", "{\"action\": \"decode\", \"algorithm\": \"base58check\", \"input\": \"{a}\", \"output_encoding\": \"hex\"}"}}, 1, 1,
        "No: its checksum does not match, so there is a typing error somewhere. Copy it again from the source instead of fixing it by hand.",
        "Nao: a soma de verificacao nao bate, entao ha erro de digitacao. Copie de novo da origem em vez de consertar na mao.", .need = "checksum", .v = "a=1BvBMSEYstWetqTFn5Au4m4GFg7xJaNVN3|1BvBMSEYstWetqTFn5Au4m4GFg7xJaNVM2"},
    {1, "Crypto", "create a signing key in {k} and sign {f} with it",
        "cria uma chave de assinatura em {k} e assina {f} com ela",
        {{"Crypto", "{\"action\": \"keygen\", \"algorithm\": \"ed25519\", \"out\": \"{cwd}/{k}\"}"}, {"Crypto", "{\"action\": \"sign\", \"algorithm\": \"ed25519\", \"input_file\": \"{cwd}/{f}\", \"key\": \"file:{cwd}/{k}\", \"out\": \"{cwd}/{f}.sig\"}"}}, 2, 0,
        "{f}.sig has the Ed25519 signature. The private key is in {k} (keep it out of git) and the public one, to give to whoever checks, in {k}.pub.",
        "{f}.sig tem a assinatura Ed25519. A chave privada esta em {k} (deixe fora do git) e a publica, para quem vai conferir, em {k}.pub.", .need = "written to", .q = "written to", .v = "k=sign.pem|team.pem;f=release.txt|notes.txt", .put = {{"release.txt", "1.4.0 adds the settings check\n"}, {"notes.txt", "remember to tag the release\n"}}, .grab = {"PUBLIC KEY-----\n", "\n", "MCowBQYDK2VwAyEAV2p+eiofbbyJVPMdL4BjhpcC5g9JpaD5yfuFDIw/5oA="}},
    {1, "Crypto", "show me why MD5 should not be used to check files",
        "me mostra por que nao usar MD5 pra conferir arquivos",
        {{"Crypto", "{\"action\": \"failure\", \"algorithm\": \"md5-collision\"}"}}, 1, 0,
        "{q}. The result shows one MD5 for both blocks and two different SHA-256 digests.",
        "{q}. O resultado mostra um MD5 igual para os dois blocos e dois SHA-256 diferentes.", .need = "same MD5", .q = "same MD5"},
    {1, "Crypto", "crc32 of {f}",
        "crc32 de {f}",
        {{"Crypto", "{\"action\": \"checksum\", \"algorithm\": \"crc32\", \"input_file\": \"{cwd}/{f}\"}"}}, 1, 0,
        "{q}. It catches accidents, not tampering; for that use sha256 or a MAC.",
        "{q}. Ele pega acidente, nao adulteracao; para isso use sha256 ou um MAC.", .need = "crc32: ", .q = "crc32: ", .v = "f=release.txt|notes.txt", .put = {{"release.txt", "1.4.0 adds the settings check\n"}, {"notes.txt", "remember to tag the release\n"}}, .hold = 1},
    {1, "Crypto", "hmac-sha256 of {f} with the key that is in hmac.key",
        "hmac-sha256 de {f} com a chave que esta em hmac.key",
        {{"Crypto", "{\"action\": \"mac\", \"algorithm\": \"hmac-sha256\", \"input_file\": \"{cwd}/{f}\", \"key\": \"file:{cwd}/hmac.key\"}"}}, 1, 0,
        "{q}",
        "{q}", .need = "hmac-sha256: ", .q = "hmac-sha256: ", .v = "f=release.txt|notes.txt", .put = {{"release.txt", "1.4.0 adds the settings check\n"}, {"notes.txt", "remember to tag the release\n"}, {"hmac.key", "local test material\n"}}, .hold = 1},
    {1, "PostQuantum", "sizes of the post-quantum algorithms you have: keys and signatures ## which post-quantum algorithms are there, and how big are the keys?",
        "tamanhos dos algoritmos pos-quanticos que voce tem: chaves e assinaturas ## quais algoritmos pos-quanticos ha, e de que tamanho sao as chaves?",
        {{"PostQuantum", "{\"op\": \"info\"}"}}, 1, 0,
        "The table is in the result (public key, secret key, ciphertext or signature, in bytes). For example: {q}. The code is not audited, so this is for tests and study.",
        "A tabela esta no resultado (chave publica, chave secreta, texto cifrado ou assinatura, em bytes). Por exemplo: {q}. O codigo nao passou por auditoria, entao serve para teste e estudo.", .need = "ML-DSA-65", .q = "{a}", .v = "a=ML-DSA-65|ML-KEM-768"},
    {1, "PostQuantum", "make a post-quantum signing key called {k} and sign the text \"{m}\"",
        "cria uma chave de assinatura pos-quantica chamada {k} e assina o texto \"{m}\"",
        {{"PostQuantum", "{\"op\": \"keygen\", \"algorithm\": \"ML-DSA-65\", \"out\": \"{cwd}/{k}\"}"}, {"PostQuantum", "{\"op\": \"sign\", \"algorithm\": \"ML-DSA-65\", \"secret_key\": \"file:{cwd}/{k}.key\", \"message\": \"{m}\", \"out\": \"{cwd}/{k}\"}"}}, 2, 0,
        "Signed with ML-DSA-65; the signature is in {k}.sig, the public key in {k}.pub, and {k}.key stays private. The code is not audited, so this is for tests and study.",
        "Assinado com ML-DSA-65; a assinatura esta em {k}.sig, a chave publica em {k}.pub, e {k}.key fica privada. O codigo nao passou por auditoria, entao serve para teste e estudo.", .need = "written to", .q = "signature: ", .v = "k=rel|team;m=release 1.4.0|build 88"},
    {1, "PostQuantum", "sign \"{m}\" with a new ML-DSA-44 key in {k} and prove that a changed text is refused",
        "assina \"{m}\" com uma chave ML-DSA-44 nova em {k} e prova que um texto mudado e recusado",
        {{"PostQuantum", "{\"op\": \"keygen\", \"algorithm\": \"ML-DSA-44\", \"out\": \"{cwd}/{k}\"}"}, {"PostQuantum", "{\"op\": \"sign\", \"algorithm\": \"ML-DSA-44\", \"secret_key\": \"file:{cwd}/{k}.key\", \"message\": \"{m}\", \"out\": \"{cwd}/{k}\"}"}, {"PostQuantum", "{\"op\": \"verify\", \"algorithm\": \"ML-DSA-44\", \"public_key\": \"file:{cwd}/{k}.pub\", \"message\": \"{m} \", \"signature\": \"file:{cwd}/{k}.sig\"}"}}, 3, 0,
        "With one extra space in the text the answer is {q}.",
        "Com um espaco a mais no texto a resposta e {q}.", .need = "INVALID", .q = "INVALID", .v = "k=doc|memo;m=pay 10|ship it"},
    {1, "PostQuantum", "sign the text \"ok\" with ML-KEM-512",
        "assina o texto \"ok\" com ML-KEM-512",
        {{"PostQuantum", "{\"op\": \"sign\", \"algorithm\": \"ML-KEM-512\", \"message\": \"ok\", \"secret_key\": \"file:{cwd}/box.key\"}"}}, 1, 1,
        "ML-KEM does not sign: it only agrees on a shared secret (encaps and decaps). For a signature it has to be ML-DSA or SLH-DSA. Shall I create an ML-DSA-65 key?",
        "ML-KEM nao assina: ele so combina um segredo (encaps e decaps). Para assinar tem de ser ML-DSA ou SLH-DSA. Crio uma chave ML-DSA-65?", .need = "signatures are ML-DSA"},
    {1, "PostQuantum", "create an ML-KEM-768 key pair named {k}",
        "cria um par de chaves ML-KEM-768 chamado {k}",
        {{"PostQuantum", "{\"op\": \"keygen\", \"algorithm\": \"ML-KEM-768\", \"out\": \"{cwd}/{k}\"}"}}, 1, 0,
        "Created. {k}.pub can be shared; {k}.key is secret and must stay out of git. The code is not audited, so this is for tests and study.",
        "Criado. {k}.pub pode ser passada adiante; {k}.key e secreta e fica fora do git. O codigo nao passou por auditoria, entao serve para teste e estudo.", .need = "secret_key", .q = "secret_key", .v = "k=box|inbox"},
    {1, "PostQuantum", "test a post-quantum key exchange from end to end: key, encaps",
        "testa uma troca de chaves pos-quantica: chave e encaps",
        {{"PostQuantum", "{\"op\": \"keygen\", \"algorithm\": \"ML-KEM-512\", \"out\": \"{cwd}/peer\"}"}, {"PostQuantum", "{\"op\": \"encaps\", \"algorithm\": \"ML-KEM-512\", \"public_key\": \"file:{cwd}/peer.pub\", \"out\": \"{cwd}/peer\"}"}}, 2, 0,
        "It works: peer.ct has the ciphertext, and whoever has peer.key gets the same 32-byte secret with decaps. I am not repeating the secret here. The code is not audited, so this is for tests and study.",
        "Funciona: peer.ct tem o texto cifrado, e quem tem peer.key chega ao mesmo segredo de 32 bytes com decaps. Nao repito o segredo aqui. O codigo nao passou por auditoria, entao serve para teste e estudo.", .need = "ciphertext", .q = "ciphertext", .grab = {"shared_secret (32 bytes): ", "\n", "5e1f0c7a92b84d36a1c05f7e3b9d2846f0a7c3e15b8d49627c1ea05f93b6d824"}, .hold = 1},
    {1, "PostQuantum", "verify a signature with an ML-DSA-65 key I do not have yet",
        "verifica uma assinatura com uma chave ML-DSA-65 que ainda nao tenho",
        {{"PostQuantum", "{\"op\": \"verify\", \"algorithm\": \"ML-DSA-65\", \"message\": \"x\"}"}}, 1, 1,
        "It cannot be checked yet: the call needs the public key and the signature, as files or in hex. Send me both and the exact text that was signed.",
        "Ainda nao da para conferir: a chamada precisa da chave publica e da assinatura, em arquivo ou em hexadecimal. Me manda as duas e o texto exato que foi assinado.", .hold = 1},
    {1, "ChainLab", "how many confirmations should I wait if an attacker has {p} of the hash power? risk below 0.1% ## an attacker with {p} of the power: how many blocks until a payment is safe at 0.1%?",
        "quantas confirmacoes devo esperar se um atacante tem {p} do poder? risco abaixo de 0,1% ## um atacante com {p} do poder: quantos blocos ate um pagamento ficar seguro a 0,1%?",
        {{"ChainLab", "{\"op\": \"confirmations\", \"input\": {\"attacker\": {p}, \"risk\": 0.001}}"}}, 1, 0,
        "{q}. The number grows fast with the attacker's share.",
        "{q}. O numero cresce rapido com a parte do atacante.", .need = "confirmations for a risk", .q = "confirmations for a risk", .v = "p=0.1|0.2|0.3"},
    {1, "ChainLab", "review {f} for flaws ## is there a security problem in {f}?",
        "revisa {f} atras de falhas ## tem problema de seguranca em {f}?",
        {{"ChainLab", "{\"op\": \"review\", \"input\": {\"file_path\": \"{cwd}/{f}\"}}"}, {"Read", "{\"file_path\": \"{cwd}/{f}\"}"}}, 2, 0,
        "One serious point, and it is there in the code: {q}. The balance has to be cleared before the external call. The review works by text and is not an audit.",
        "Um ponto serio, e esta mesmo no codigo: {q}. O saldo tem de ser zerado antes da chamada externa. A revisao olha o texto e nao e uma auditoria.", .need = "contract Vault", .q = "[high]", .v = "f=Vault.sol|contracts/Vault.sol", .put = {{"{f}", "// SPDX-License-Identifier: MIT\npragma solidity ^0.8.20;\ncontract Vault {\n    mapping(address => uint) public balance;\n    function deposit() external payable { balance[msg.sender] += msg.value; }\n    function withdraw() external {\n        uint amount = balance[msg.sender];\n        (bool ok, ) = msg.sender.call{value: amount}(\"\");\n        require(ok);\n        balance[msg.sender] = 0;\n    }\n}\n"}}},
    {1, "ChainLab", "fix the reentrancy in Vault.sol",
        "corrige a reentrancia em Vault.sol",
        {{"Read", "{\"file_path\": \"{cwd}/Vault.sol\"}"}, {"Edit", "{\"file_path\": \"{cwd}/Vault.sol\", \"old_string\": \"        (bool ok, ) = msg.sender.call{value: amount}(\\\"\\\");\\n        require(ok);\\n        balance[msg.sender] = 0;\\n\", \"new_string\": \"        balance[msg.sender] = 0;\\n        (bool ok, ) = msg.sender.call{value: amount}(\\\"\\\");\\n        require(ok);\\n\"}"}, {"ChainLab", "{\"op\": \"review\", \"input\": {\"file_path\": \"{cwd}/Vault.sol\"}}", "Reviewing again after the change.", "Revisando de novo depois da mudanca."}}, 3, 0,
        "The balance is now cleared before the money is sent, and the review no longer lists reentrancy ({q}). It does not replace an audit.",
        "O saldo agora e zerado antes do envio, e a revisao nao lista mais reentrancia ({q}). Isso nao substitui uma auditoria.", .need = "finding", .q = "finding(s)", .put = {{"Vault.sol", "// SPDX-License-Identifier: MIT\npragma solidity ^0.8.20;\ncontract Vault {\n    mapping(address => uint) public balance;\n    function deposit() external payable { balance[msg.sender] += msg.value; }\n    function withdraw() external {\n        uint amount = balance[msg.sender];\n        (bool ok, ) = msg.sender.call{value: amount}(\"\");\n        require(ok);\n        balance[msg.sender] = 0;\n    }\n}\n"}}},
    {1, "ChainLab", "merkle root of {l}, with the proof for item {i}",
        "raiz de Merkle de {l}, com a prova do item {i}",
        {{"ChainLab", "{\"op\": \"merkle\", \"input\": {\"leaves\": [\"a\", \"b\", \"c\", \"d\"], \"mode\": \"sorted_keccak\", \"prove\": {i}}}"}}, 1, 0,
        "{q}. The proof for item {i} is in the lines after it.",
        "{q}. A prova do item {i} esta nas linhas seguintes.", .need = "proof of leaf", .q = "root: ", .v = "l=a, b, c, d;i=0|1|2|3"},
    {1, "ChainLab", "is 0x5aAeb6053F3E94C9b9A09f33669435E7Ef1BeAeD a valid address?",
        "0x5aAeb6053F3E94C9b9A09f33669435E7Ef1BeAeD e um endereco valido?",
        {{"ChainLab", "{\"op\": \"address\", \"input\": {\"check\": \"0x5aAeb6053F3E94C9b9A09f33669435E7Ef1BeAeD\"}}"}}, 1, 1,
        "No: the checksum in the capital letters does not match, so at least one character is wrong. Do not send anything to it; copy the address again from the source.",
        "Nao: a verificacao pelas letras maiusculas nao bate, entao ha pelo menos um caractere errado. Nao mande nada para ele; copie o endereco de novo da origem.", .need = "checksum"},
    {1, "ChainLab", "with {n} validators and {c} of them down, does PBFT keep going?",
        "com {n} validadores e {c} deles fora do ar, o PBFT continua?",
        {{"ChainLab", "{\"op\": \"pbft\", \"input\": {\"nodes\": {n}, \"crash\": {l}, \"seed\": 1}}"}}, 1, 0,
        "In the simulation: {q}, and the first line says how many faults it tolerates ({q2}).",
        "Na simulacao: {q}, e a primeira linha diz quantas falhas ele tolera ({q2}).", .need = "progress: ", .q = "progress: ", .q2 = "tolerates", .v = "n,c,l=4,1,[1]|7,2,[1~ 2]|7,1,[3]"},
    {1, "ChainLab", "simulate mining: what does an attacker with {p} gain by withholding blocks? use the op called mining",
        "simula mineracao: o que um atacante com {p} ganha segurando blocos? usa a op chamada mining",
        {{"ChainLab", "{\"op\": \"mining\"}"}, {"ChainLab", "{\"op\": \"selfish_mining\", \"input\": {\"attacker\": {p}, \"seed\": 1}}", "The operation for that is selfish_mining.", "A operacao para isso e selfish_mining."}}, 2, 1,
        "There is no `mining` op; `selfish_mining` answers it: {q}.",
        "Nao ha op `mining`; quem responde e `selfish_mining`: {q}.", .need = "of the rewards", .q = "of the rewards", .v = "p=0.25|0.35|0.4"},
    {1, "ChainLab", "how much can I lose to front-running on a trade of {t} in a pool of 1000 by 2000000 with {s} bps of slippage?",
        "quanto posso perder para quem passa na frente numa troca de {t} num pool de 1000 por 2000000 com {s} bps de tolerancia?",
        {{"ChainLab", "{\"op\": \"mev\", \"input\": {\"reserve_in\": 1000, \"reserve_out\": 2000000, \"trade\": {t}, \"slippage_bps\": {s}}}"}}, 1, 0,
        "{q}. The slippage limit is what caps the loss.",
        "{q}. O limite de tolerancia e o que segura a perda.", .need = "worst ordering", .q = "worst ordering", .v = "t=5|10|20;s=50|100", .hold = 1},
    {1, "ChainLab", "the base fee is {b} and the blocks are full: what will it be in 4 blocks?",
        "a taxa base e {b} e os blocos estao cheios: quanto vai ser em 4 blocos?",
        {{"ChainLab", "{\"op\": \"base_fee\", \"input\": {\"base_fee\": {b}, \"gas_used\": 30000000, \"gas_limit\": 30000000, \"blocks\": 4}}"}}, 1, 0,
        "{q}. It rises 12.5% per full block.",
        "{q}. Ela sobe 12,5% por bloco cheio.", .need = "block +4", .q = "block +4", .v = "b=100|40|250", .hold = 1},
    {1, "AuthRef", "I am going to add passkey login: what do I have to get right? ## what should I check when adding passkeys?",
        "vou por login com passkey: o que nao posso errar? ## o que conferir ao colocar passkeys?",
        {{"AuthRef", "{\"query\": \"webauthn\"}"}}, 1, 0,
        "The steps and the usual mistakes are in the guide. The first rule: {q}. When you want, I start with the registration endpoint.",
        "Os passos e os erros comuns estao no guia. A primeira regra: {q}. Quando quiser, comeco pelo cadastro.", .need = "challenge", .q = "challenge of 32"},
    {1, "AuthRef", "review the login code in {d} ## anything wrong with the authentication in {d}?",
        "revisa o codigo de login em {d} ## tem algo errado na autenticacao em {d}?",
        {{"AuthRef", "{\"path\": \"{cwd}/{d}\"}"}, {"Read", "{\"file_path\": \"{cwd}/{d}/auth.py\"}"}}, 2, 0,
        "Two things in {d}/auth.py. The guide points at the login ({q}), and reading the file shows passwords stored as plain MD5, which has to become a slow password hash with a salt. I changed nothing yet.",
        "Duas coisas em {d}/auth.py. O guia aponta o login ({q}), e lendo o arquivo as senhas sao guardadas em MD5 puro, que precisa virar um hash lento de senha com sal. Ainda nao mudei nada.", .need = "md5", .q = "no attempt limit", .v = "d=app|service", .put = {{"{d}/auth.py", "import hashlib\n\ndef store(pw):\n    return hashlib.md5(pw.encode()).hexdigest()\n\ndef login(user, pw, db):\n    return db[user] == store(pw)\n"}}},
    {1, "AuthRef", "what do you have on {t}? short",
        "o que voce tem sobre {t}? curto",
        {{"AuthRef", "{\"query\": \"{t}\"}"}}, 1, 0,
        "There is a guide for it: {q}, with when to use it, the steps and what usually goes wrong. Tell me the project and I apply it.",
        "Ha um guia: {q}, com quando usar, os passos e o que costuma dar errado. Me diz o projeto e eu aplico.", .need = "Steps:", .q = "# ", .v = "t=totp|session|api-key|csrf"},
    {1, "AuthRef", "I need role-based access in this Python project; is there an example to start from?",
        "preciso de acesso por papel neste projeto Python; tem um exemplo para comecar?",
        {{"AuthRef", "{\"query\": \"policy\", \"language\": \"python\"}"}}, 1, 0,
        "Yes: {q}. The Python example is in the result; I would copy only the part you need and write a test that a viewer cannot write.",
        "Sim: {q}. O exemplo em Python esta no resultado; eu copiaria so a parte necessaria e escreveria um teste de que quem so le nao grava.", .need = "def ", .q = "# "},
    {1, "AuthRef", "list the authentication subjects you know",
        "lista os assuntos de autenticacao que voce conhece",
        {{"AuthRef", "{}"}}, 1, 0,
        "The list is in the result, from passwords and passkeys to policies and macaroons. Each line has the id to ask for, like {q}.",
        "A lista esta no resultado, de senhas e passkeys a politicas e macaroons. Cada linha tem o id para pedir, como {q}.", .need = "Topics", .q = "- jwt"},
    {1, "AuthRef", "how should refresh tokens be handled in our OAuth server?",
        "como tratar refresh token no nosso servidor OAuth?",
        {{"AuthRef", "{\"query\": \"oauth-server\"}"}}, 1, 0,
        "{q}.",
        "{q}.", .need = "refresh tokens rotate", .q = "refresh tokens rotate", .hold = 1},
    {1, "AuthRef", "what usually goes wrong with JWT?",
        "o que costuma dar errado com JWT?",
        {{"AuthRef", "{\"query\": \"jwt\"}"}}, 1, 0,
        "{q}: the list under Review in the result is exactly that. I can check your code against it if you give me the folder.",
        "{q}: a lista em Review no resultado e exatamente isso. Confiro o seu codigo com ela se voce me der a pasta.", .need = "Review", .q = "# ", .hold = 1},
    {1, "AuthCheck", "why is this token refused? {j} ## can I trust this token? {j}",
        "por que esse token e recusado? {j} ## posso confiar neste token? {j}",
        {{"AuthCheck", "{\"action\": \"jwt\", \"input\": \"{j}\"}"}}, 1, 0,
        "{q}. It is also expired. Whoever accepts a token without a signature accepts anything.",
        "{q}. Alem disso esta vencido. Quem aceita token sem assinatura aceita qualquer coisa.", .need = "REFUSED", .q = "RESULT:", .v = "j=eyJhbGciOiJub25lIn0.eyJzdWIiOiJ1c2VyOmFubiIsImV4cCI6MTcwMDAwMDAwMH0."},
    {1, "AuthCheck", "check token.jwt with the key in hs.key",
        "confere token.jwt com a chave em hs.key",
        {{"AuthCheck", "{\"action\": \"jwt\", \"input\": \"{cwd}/token.jwt\", \"key_file\": \"{cwd}/hs.key\", \"issuer\": \"https://id.example.org\", \"audience\": \"web\"}"}}, 1, 0,
        "{q}. The date line is the reason: {q2}.",
        "{q}. O motivo esta na linha da data: {q2}.", .need = "RESULT:", .q = "RESULT:", .q2 = "exp:", .put = {{"token.jwt", "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiJ1c2VyOmFubiIsImlzcyI6Imh0dHBzOi8vaWQuZXhhbXBsZS5vcmciLCJhdWQiOiJ3ZWIiLCJleHAiOjE3MDAwMDAwMDB9.FTlfhIGjBYfXcmhWEUeuBlylTBGzOhsvmx33jW_A6qY\n"}, {"hs.key", "local-test-key-with-32-bytes-ok!"}}},
    {1, "AuthCheck", "does access.policy still do what it promises? ## run the expectations of access.policy",
        "access.policy ainda faz o que promete? ## roda as expectativas de access.policy",
        {{"AuthCheck", "{\"action\": \"policy\", \"input\": \"{cwd}/access.policy\"}"}}, 1, 0,
        "Yes: {q}.",
        "Sim: {q}.", .need = "PASSED", .q = "expectations", .put = {{"access.policy", "role viewer = doc.read\nrole editor : viewer = doc.write\ngrant user:ann editor\ngrant user:bob viewer\nexpect allow user:ann doc.write doc:1\nexpect deny user:bob doc.write doc:1\n"}}},
    {1, "AuthCheck", "can bob write doc:1 under access.policy? and ann?",
        "o bob pode gravar doc:1 pela access.policy? e a ann?",
        {{"AuthCheck", "{\"action\": \"policy\", \"input\": \"{cwd}/access.policy\", \"user\": \"user:bob\", \"do\": \"doc.write\", \"object\": \"doc:1\"}"}, {"AuthCheck", "{\"action\": \"policy\", \"input\": \"{cwd}/access.policy\", \"user\": \"user:ann\", \"do\": \"doc.write\", \"object\": \"doc:1\"}"}}, 2, 0,
        "bob cannot, ann can. For ann: {q}. For bob: {q0}.",
        "bob nao pode, ann pode. Para ann: {q}. Para bob: {q0}.", .need = "RESULT: ALLOW", .q = "RESULT:", .put = {{"access.policy", "role viewer = doc.read\nrole editor : viewer = doc.write\ngrant user:ann editor\ngrant user:bob viewer\nexpect allow user:ann doc.write doc:1\nexpect deny user:bob doc.write doc:1\n"}}},
    {1, "AuthCheck", "access.policy fails its expectations; find out why and fix it",
        "access.policy falha nas proprias expectativas; descobre por que e corrige",
        {{"AuthCheck", "{\"action\": \"policy\", \"input\": \"{cwd}/access.policy\"}"}, {"Read", "{\"file_path\": \"{cwd}/access.policy\"}"}, {"Edit", "{\"file_path\": \"{cwd}/access.policy\", \"old_string\": \"grant user:bob editor\", \"new_string\": \"grant user:bob viewer\"}"}, {"AuthCheck", "{\"action\": \"policy\", \"input\": \"{cwd}/access.policy\"}"}}, 4, 0,
        "bob had been given the editor role, but the policy expects him to be refused on write. I put him back as viewer, and now {q}.",
        "bob tinha recebido o papel editor, mas a politica espera que ele seja recusado ao gravar. Voltei ele para viewer, e agora {q}.", .need = "PASSED", .q = "expectations", .put = {{"access.policy", "role viewer = doc.read\nrole editor : viewer = doc.write\ngrant user:ann editor\ngrant user:bob editor\nexpect allow user:ann doc.write doc:1\nexpect deny user:bob doc.write doc:1\n"}}},
    {1, "AuthCheck", "look at this authorization URL: https://login.example/authorize?response_type=token&client_id=web&redirect_uri=http://app.example/{p}",
        "olha esta URL de autorizacao: https://login.example/authorize?response_type=token&client_id=web&redirect_uri=http://app.example/{p}",
        {{"AuthCheck", "{\"action\": \"oauth_request\", \"input\": \"https://login.example/authorize?response_type=token&client_id=web&redirect_uri=http://app.example/{p}\"}"}}, 1, 0,
        "{q}: it asks for the token directly, returns to an address without TLS, and has neither PKCE nor state. The flow should be response_type=code with a code_challenge and a state.",
        "{q}: pede o token direto, volta para um endereco sem TLS, e nao tem PKCE nem state. O certo e response_type=code com code_challenge e state.", .need = "problems", .q = "RESULT:", .v = "p=cb|callback|login/done"},
    {1, "AuthCheck", "check the code {c} of my authenticator",
        "confere o codigo {c} do meu autenticador",
        {{"AuthCheck", "{\"action\": \"totp\", \"input\": \"{c}\"}"}}, 1, 1,
        "I need the file with the base32 secret to check it. Tell me its path; do not paste the secret here.",
        "Preciso do arquivo com o segredo em base32 para conferir. Me diz o caminho; nao cole o segredo aqui.", .need = "key_file", .v = "c=314159|271828"},
    {1, "AuthCheck", "code_challenge for the verifier dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk",
        "code_challenge do verifier dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk",
        {{"AuthCheck", "{\"action\": \"pkce\", \"input\": \"dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk\"}"}}, 1, 0,
        "{q}",
        "{q}", .need = "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM", .q = "code_challenge", .hold = 1},
    {1, "AuthCheck", "where is the document of {d}?",
        "onde fica o documento de {d}?",
        {{"AuthCheck", "{\"action\": \"did\", \"input\": \"{d}\"}"}}, 1, 0,
        "{q}. Fetch it only over HTTPS and check that the id inside is the same DID.",
        "{q}. Busque so por HTTPS e confira se o id la dentro e o mesmo DID.", .need = "document:", .q = "document:", .v = "d=did:web:example.com|did:web:example.org", .hold = 1},
    {2, "RunAlgorithm", "shortest way from a to d: a-b {w}, a-c 1, c-b 2, b-d 5 ## roads a-b {w}, a-c 1, c-b 2, b-d 5: best route a to d?",
        "menor caminho de a ate d: a-b {w}, a-c 1, c-b 2, b-d 5 ## estradas a-b {w}, a-c 1, c-b 2, b-d 5: melhor rota de a ate d?",
        {{"RunAlgorithm", "{\"algorithm\": \"shortest_path\", \"input\": {\"edges\": [[\"a\", \"b\", {w}], [\"a\", \"c\", 1], [\"c\", \"b\", 2], [\"b\", \"d\", 5]], \"from\": \"a\", \"to\": \"d\"}}", "You want the answer, not code: RunAlgorithm.", "Voce quer a resposta, nao codigo: RunAlgorithm."}}, 1, 0,
        "{q}, {q2}.",
        "{q}, {q2}.", .need = "path: ", .q = "path: ", .q2 = "distance: ", .v = "w=2|4|6|9"},
    {2, "RunAlgorithm", "in what order do I run these: parse before check, check before build, lint before build?",
        "em que ordem eu rodo: parse antes de check, check antes de build, lint antes de build?",
        {{"RunAlgorithm", "{\"algorithm\": \"topological_sort\", \"input\": {\"edges\": [[\"parse\", \"check\"], [\"check\", \"build\"], [\"lint\", \"build\"]]}}"}}, 1, 0,
        "{q}. The levels in the result show what can run at the same time.",
        "{q}. Os niveis no resultado mostram o que pode rodar ao mesmo tempo.", .need = "topological order", .q = "topological order"},
    {2, "RunAlgorithm", "order these modules by dependency: {a} needs {b}, {b} needs {c}, {c} needs {a}",
        "ordena estes modulos por dependencia: {a} precisa de {b}, {b} precisa de {c}, {c} precisa de {a}",
        {{"RunAlgorithm", "{\"algorithm\": \"topological_sort\", \"input\": {\"edges\": [[\"{b}\", \"{a}\"], [\"{c}\", \"{b}\"], [\"{a}\", \"{c}\"]]}}"}}, 1, 0,
        "There is no valid order: {q}. One of these dependencies has to go, usually by moving the shared part to a fourth module.",
        "Nao existe ordem valida: {q}. Uma dessas dependencias tem de sair, em geral passando a parte comum para um quarto modulo.", .need = "cycle", .q = "cycle", .v = "a,b,c=core,store,events|api,auth,users|ui,state,sync"},
    {2, "RunAlgorithm", "what fits best in {c} kg: tent 5 kg worth 10, stove 3 kg worth 7, rope 2 kg worth 3?",
        "o que cabe melhor em {c} kg: barraca 5 kg valor 10, fogareiro 3 kg valor 7, corda 2 kg valor 3?",
        {{"RunAlgorithm", "{\"algorithm\": \"knapsack\", \"input\": {\"items\": [{\"name\": \"tent\", \"weight\": 5, \"value\": 10}, {\"name\": \"stove\", \"weight\": 3, \"value\": 7}, {\"name\": \"rope\", \"weight\": 2, \"value\": 3}], \"capacity\": {c}}}"}}, 1, 0,
        "{q}, {q2}.",
        "{q}, {q2}.", .need = "best value", .q = "best value", .q2 = "chosen", .v = "c=5|7|8"},
    {2, "RunAlgorithm", "sort the values in {f} ## put the numbers of {f} in order",
        "ordena os valores de {f} ## poe em ordem os numeros de {f}",
        {{"RunAlgorithm", "{\"algorithm\": \"sort\", \"file_path\": \"{cwd}/{f}\"}", "The data is in a file: file_path.", "Os dados estao num arquivo: file_path."}}, 1, 0,
        "{q}. The file was not changed.",
        "{q}. O arquivo nao mudou.", .need = "sorted", .q = "sorted", .v = "f=nums.json|data/times.json", .put = {{"{f}", "{\"values\": [9, 4, 17, 4, 2]}\n"}}},
    {2, "RunAlgorithm", "run quicksort on 31, 4, 15, 9, 2",
        "roda quicksort em 31, 4, 15, 9, 2",
        {{"RunAlgorithm", "{\"algorithm\": \"quicksort\", \"input\": {\"values\": [31, 4, 15, 9, 2]}}"}, {"RunAlgorithm", "{\"algorithm\": \"sort\", \"input\": {\"values\": [31, 4, 15, 9, 2]}}", "It is called sort here.", "Aqui ela se chama sort."}}, 2, 1,
        "{q}. The tool has one stable `sort`, not a separate quicksort; if you want the quicksort code, that is in AlgorithmRef.",
        "{q}. A ferramenta tem um `sort` estavel, nao um quicksort a parte; se quiser o codigo do quicksort, ele esta no AlgorithmRef.", .need = "sorted", .q = "sorted"},
    {2, "RunAlgorithm", "how many edits from {a} to {b}?",
        "quantas edicoes de {a} para {b}?",
        {{"RunAlgorithm", "{\"algorithm\": \"edit_distance\", \"input\": {\"a\": \"{a}\", \"b\": \"{b}\"}}"}}, 1, 0,
        "{q}; the operations are listed in the result.",
        "{q}; as operacoes estao listadas no resultado.", .need = "edit distance", .q = "edit distance", .v = "a,b=kitten,sitting|colour,color|branch,brunch", .hold = 1},
    {2, "RunAlgorithm", "most meetings I can attend: 9-11, 10-12, 11-13, 13-{e}",
        "maximo de reunioes a que posso ir: 9-11, 10-12, 11-13, 13-{e}",
        {{"RunAlgorithm", "{\"algorithm\": \"interval_scheduling\", \"input\": {\"intervals\": [[9, 11], [10, 12], [11, 13], [13, {e}]]}}"}}, 1, 0,
        "{q}. The indexes start at 0, in the order you gave.",
        "{q}. Os indices comecam em 0, na ordem em que voce deu.", .need = "chosen intervals", .q = "chosen intervals", .v = "e=14|15|16", .hold = 1},
    {2, "AlgorithmRef", "write an LRU cache in Python in {f} and show it works",
        "escreve um cache LRU em Python em {f} e mostra que funciona",
        {{"AlgorithmRef", "{\"query\": \"lru_cache\", \"language\": \"python\"}"}, {"Write", "{\"file_path\": \"{cwd}/{f}\", \"content\": \"from collections import OrderedDict\\n\\n\\nclass LRUCache:\\n    def __init__(self, capacity):\\n        self.capacity = capacity\\n        self.data = OrderedDict()\\n\\n    def get(self, key, default=None):\\n        if key not in self.data:\\n            return default\\n        self.data.move_to_end(key)\\n        return self.data[key]\\n\\n    def put(self, key, value):\\n        self.data[key] = value\\n        self.data.move_to_end(key)\\n        if len(self.data) > self.capacity:\\n            self.data.popitem(last=False)\\n\"}"}, {"Bash", "{\"command\": \"python3 -c \\\"import runpy; C = runpy.run_path('{f}')['LRUCache']; c = C(2); c.put('a', 1); c.put('b', 2); c.get('a'); c.put('c', 3); print(c.get('a'), c.get('b'), c.get('c'))\\\"\", \"description\": \"Check eviction with a small cache\"}"}}, 3, 0,
        "{f} has the class, from the tested reference. With room for two, after using `a` and adding `c`, the check printed {q}: `b` was the one dropped.",
        "{f} tem a classe, tirada da referencia testada. Com lugar para dois, depois de usar `a` e por `c`, a conferencia imprimiu {q}: quem saiu foi `b`.", .need = "1 None 3", .q = "1 None 3", .v = "f=lru.py|cache.py"},
    {2, "AlgorithmRef", "which algorithm for routes when some weights are negative? I need it in Python ## shortest path in Python with negative weights: what do I use?",
        "qual algoritmo para rotas quando alguns pesos sao negativos? preciso em Python ## menor caminho em Python com pesos negativos: o que eu uso?",
        {{"AlgorithmRef", "{\"query\": \"shortest path with negative weights\"}"}, {"AlgorithmRef", "{\"query\": \"bellman_ford\", \"language\": \"python\"}"}}, 2, 0,
        "{q}: it accepts negative weights and detects a negative cycle, which Dijkstra does not. The Python code is in the result; tell me the file and I add it with a test.",
        "{q}: aceita pesos negativos e detecta ciclo negativo, o que o Dijkstra nao faz. O codigo em Python esta no resultado; me diz o arquivo e eu acrescento com um teste.", .need = "```", .q = "Bellman-Ford"},
    {2, "AlgorithmRef", "union find in C, please",
        "union find em C, por favor",
        {{"AlgorithmRef", "{\"query\": \"union_find\", \"language\": \"c\"}"}}, 1, 0,
        "The C version is in the result ({q}). Tell me where it goes and I write it with a test.",
        "A versao em C esta no resultado ({q}). Me diz onde ela entra e eu escrevo com um teste.", .need = "```", .q = "time:"},
    {2, "AlgorithmRef", "give me union find in Rust",
        "me da union find em Rust",
        {{"AlgorithmRef", "{\"query\": \"union_find\", \"language\": \"rust\"}"}, {"AlgorithmRef", "{\"query\": \"union_find\", \"language\": \"c\"}"}, {"LanguageGuide", "{\"language\": \"rust\", \"topic\": \"mistakes\"}"}}, 3, 0,
        "The reference has no Rust version, only C, Python and JavaScript. I read the C one ({q}) and the Rust notes, so I can port it; it would still have to be compiled here to be trusted.",
        "A referencia nao tem versao em Rust, so C, Python e JavaScript. Li a de C ({q}) e as notas de Rust, entao posso portar; ainda teria de compilar aqui para confiar.", .need = "Rust guide", .q = "time:"},
    {2, "AlgorithmRef", "I keep taking the {k} largest of a stream; which structure?",
        "vivo pegando os {k} maiores de um fluxo; qual estrutura?",
        {{"AlgorithmRef", "{\"query\": \"binary_heap\"}"}}, 1, 0,
        "A binary heap. {q}.",
        "Um heap binario. {q}.", .need = "when to use", .q = "when to use", .v = "k=10|50|100"},
    {2, "AlgorithmRef", "what is the difference in cost between a trie and a hash table for lookups?",
        "qual a diferenca de custo entre trie e tabela hash para buscar?",
        {{"AlgorithmRef", "{\"query\": \"trie\"}"}, {"AlgorithmRef", "{\"query\": \"hash_table\"}"}}, 2, 0,
        "Hash table: {q}. Trie: {q0}. The trie wins when you search by prefix; for exact keys the hash table is simpler.",
        "Tabela hash: {q}. Trie: {q0}. A trie ganha quando a busca e por prefixo; para chave exata a tabela hash e mais simples.", .need = "time:", .q = "time:"},
    {2, "AlgorithmRef", "KMP in JavaScript",
        "KMP em JavaScript",
        {{"AlgorithmRef", "{\"query\": \"kmp\", \"language\": \"javascript\"}"}}, 1, 0,
        "It is in the result, {q}.",
        "Esta no resultado, {q}.", .need = "```", .q = "time:", .hold = 1},
    {2, "AlgorithmRef", "when is a bloom filter worth it?",
        "quando vale usar um filtro de Bloom?",
        {{"AlgorithmRef", "{\"query\": \"bloom_filter\"}"}}, 1, 0,
        "{q}.",
        "{q}.", .need = "when to use", .q = "when to use", .hold = 1},
    {2, "LanguageGuide", "what should I watch out for with goroutines and channels? ## Go concurrency: the rules I tend to forget",
        "com o que devo tomar cuidado em goroutines e canais? ## concorrencia em Go: as regras que eu esqueco",
        {{"LanguageGuide", "{\"language\": \"go\", \"topic\": \"concurrency\"}"}}, 1, 0,
        "The short list is in the result. The one that bites most: {q}",
        "A lista curta esta no resultado. A que mais pega: {q}", .need = "concurrency:", .q = "closes the channel"},
    {2, "LanguageGuide", "{f} gives a larger number each time I call tally; what is wrong? fix it",
        "{f} da um numero maior a cada vez que chamo tally; o que ha de errado? corrige",
        {{"Read", "{\"file_path\": \"{cwd}/{f}\"}"}, {"LanguageGuide", "{\"language\": \"python\", \"topic\": \"mistakes\"}"}, {"Edit", "{\"file_path\": \"{cwd}/{f}\", \"old_string\": \"def tally(words, seen=[]):\\n\", \"new_string\": \"def tally(words, seen=None):\\n    seen = [] if seen is None else seen\\n\"}"}, {"Bash", "{\"command\": \"python3 -c \\\"import runpy; t = runpy.run_path('{f}')['tally']; print(t(['a']), t(['a']))\\\"\", \"description\": \"Call the function twice\"}"}}, 4, 0,
        "The default list was created once and shared by every call. {f} now makes a new one each time, and two calls in a row print {q}.",
        "A lista padrao era criada uma vez so e dividida entre as chamadas. Agora {f} cria uma nova a cada vez, e duas chamadas seguidas imprimem {q}.", .need = "1 1", .q = "1 1", .v = "f=tally.py|count.py", .put = {{"{f}", "def tally(words, seen=[]):\n    for w in words:\n        seen.append(w)\n    return len(seen)\n"}}},
    {2, "LanguageGuide", "which commands check a {l} project? ## how do I build, test and lint {l}?",
        "quais comandos conferem um projeto {l}? ## como compilo, testo e confiro {l}?",
        {{"LanguageGuide", "{\"language\": \"{l}\", \"topic\": \"check\"}"}}, 1, 0,
        "The commands are in the result, in the order to run them. What is installed here: {q}.",
        "Os comandos estao no resultado, na ordem de rodar. O que ha instalado aqui: {q}.", .need = "check:", .q = "on this machine", .v = "l=typescript|rust|java|csharp|go"},
    {2, "LanguageGuide", "any tips to write good cobol?",
        "alguma dica para escrever bom cobol?",
        {{"LanguageGuide", "{\"language\": \"cobol\"}"}}, 1, 1,
        "There is no guide for COBOL here; the ones available are C, C++, Rust, Python, JavaScript, TypeScript, Java, Go, C#, Kotlin, Swift, SQL, shell and PHP. For COBOL I can look on the web or follow the style of your files.",
        "Nao ha guia de COBOL aqui; os que existem sao C, C++, Rust, Python, JavaScript, TypeScript, Java, Go, C#, Kotlin, Swift, SQL, shell e PHP. Para COBOL posso olhar na web ou seguir o estilo dos seus arquivos.", .need = "no guide"},
    {2, "LanguageGuide", "I am new to {l}: a small example that is written well?",
        "sou novo em {l}: um exemplo pequeno e bem escrito?",
        {{"LanguageGuide", "{\"language\": \"{l}\", \"topic\": \"example\"}"}}, 1, 0,
        "It is in the result. How it was checked: {q}.",
        "Esta no resultado. Como foi conferido: {q}.", .need = "example", .q = "examples:", .v = "l=go|c|kotlin|swift"},
    {2, "LanguageGuide", "how do I read {l} error messages?",
        "como leio as mensagens de erro de {l}?",
        {{"LanguageGuide", "{\"language\": \"{l}\", \"topic\": \"errors\"}"}}, 1, 0,
        "The guide has the usual messages and what each one means. Paste yours and I follow it to the line.",
        "O guia tem as mensagens comuns e o que cada uma quer dizer. Cole a sua e eu sigo ate a linha.", .need = "errors:", .q = "errors:", .v = "l=rust|java|python", .hold = 1},
    {2, "LanguageGuide", "memory rules for C, short",
        "regras de memoria em C, curto",
        {{"LanguageGuide", "{\"language\": \"c\", \"topic\": \"memory\"}"}}, 1, 0,
        "They are in the result; the first one: {q}",
        "Estao no resultado; a primeira: {q}", .need = "memory:", .q = "After free", .hold = 1},
    {2, "Hardware", "what can this CPU do? I want to vectorize a loop ## which SIMD instructions can I use on this machine?",
        "o que esta CPU sabe fazer? quero vetorizar um laco ## quais instrucoes SIMD posso usar nesta maquina?",
        {{"Hardware", "{\"action\": \"detect\"}"}}, 1, 0,
        "{q}",
        "{q}", .need = "Extensions usable", .q = "Widest SIMD", .env = {"KATANA_HW_VULKAN", "0"}, .grab = {"GiB RAM (", " GiB available", "20.0"}},
    {2, "Hardware", "how large can the inner block of a matrix multiply be here before it leaves the cache?",
        "de que tamanho pode ser o bloco interno de uma multiplicacao de matrizes aqui antes de sair do cache?",
        {{"Hardware", "{\"action\": \"detect\"}"}}, 1, 0,
        "{q}",
        "{q}", .need = "Cache blocking", .q = "Cache blocking", .env = {"KATANA_HW_VULKAN", "0"}, .grab = {"GiB RAM (", " GiB available", "20.0"}},
    {2, "Hardware", "show me a NEON dot product I can start from ## I need a dot product for ARM with NEON",
        "me mostra um produto interno em NEON para comecar ## preciso de um produto interno para ARM com NEON",
        {{"Hardware", "{\"action\": \"show\", \"name\": \"arm_neon_dot\"}"}}, 1, 0,
        "It is in the result, `dot_neon`, with four accumulators. Its header says how it was checked: in emulation, not on ARM hardware. Measure it on yours before relying on the speed.",
        "Esta no resultado, `dot_neon`, com quatro acumuladores. O cabecalho diz como foi conferido: em emulacao, nao em hardware ARM. Meca no seu antes de contar com a velocidade.", .need = "arm_neon.h", .q = "arm_neon_dot.c"},
    {2, "Hardware", "how do threads work on {t}? I only write for CPUs",
        "como funcionam as threads em {u}? so escrevo para CPU",
        {{"Hardware", "{\"action\": \"show\", \"name\": \"{n}\"}"}}, 1, 0,
        "The notes are in the result: {q}. Start with the execution model section; that is what differs most from a CPU.",
        "As notas estao no resultado: {q}. Comece pela parte do modelo de execucao; e o que mais difere de uma CPU.", .need = "## ", .q = "# ", .v = "t,u,n=an NVIDIA card,uma placa NVIDIA,gpu-nvidia|a phone GPU,uma GPU de celular,gpu-mobile|an AMD card,uma placa AMD,gpu-amd"},
    {2, "Hardware", "notes on the gpu architecture, please",
        "as notas da arquitetura gpu, por favor",
        {{"Hardware", "{\"action\": \"show\", \"name\": \"gpu\"}"}, {"Hardware", "{\"action\": \"show\", \"name\": \"vulkan-compute\"}"}}, 2, 1,
        "\"gpu\" matches one note per vendor (gpu-nvidia, gpu-amd, gpu-intel, gpu-apple, gpu-mobile). I opened the one that works on any of them: {q}. Tell me the card and I open its own.",
        "\"gpu\" casa com uma nota por fabricante (gpu-nvidia, gpu-amd, gpu-intel, gpu-apple, gpu-mobile). Abri a que vale para qualquer uma: {q}. Me diz a placa e eu abro a dela.", .need = "## ", .q = "# "},
    {2, "Hardware", "which architecture notes and kernels do you have?",
        "quais notas de arquitetura e kernels voce tem?",
        {{"Hardware", "{\"action\": \"list\"}"}}, 1, 0,
        "The list is in the result, notes first and then the example kernels. One of them: {q}.",
        "A lista esta no resultado, primeiro as notas e depois os kernels de exemplo. Uma delas: {q}.", .need = "Example kernels", .q = "{n}", .v = "n=  riscv|  arm - |  x86-amd"},
    {2, "Hardware", "what differs in AMD Zen when I already have AVX-512 code for Intel?",
        "o que muda no AMD Zen quando ja tenho codigo AVX-512 para Intel?",
        {{"Hardware", "{\"action\": \"show\", \"name\": \"x86-amd\"}"}}, 1, 0,
        "{q}. The short version is in its first section: the same instructions, but Zen 4 runs a 512-bit operation in two steps.",
        "{q}. O resumo esta na primeira parte: as mesmas instrucoes, mas o Zen 4 faz uma operacao de 512 bits em dois passos.", .need = "Zen 4", .q = "# ", .hold = 1},
    {2, "Hardware", "is there anything about the {n} processor?",
        "tem algo sobre o processador {n}?",
        {{"Hardware", "{\"action\": \"show\", \"name\": \"{n}\"}"}}, 1, 1,
        "No, there is no note for {n}. The list has x86, ARM, RISC-V, POWER, LoongArch, IBM Z and WebAssembly, plus the GPUs.",
        "Nao, nao ha nota para {n}. A lista tem x86, ARM, RISC-V, POWER, LoongArch, IBM Z e WebAssembly, alem das GPUs.", .need = "no note or kernel", .v = "n=z80|itanium", .hold = 1},
    {2, "Targets", "can I build for {n} from this machine? ## what do I need to build for {n} here?",
        "consigo compilar para {m} desta maquina? ## o que preciso para compilar para {m} aqui?",
        {{"Targets", "{\"action\": \"show\", \"target\": \"{t}\"}"}}, 1, 0,
        "For {t}, {q}. The steps are in the skill the result names.",
        "Para {t}, {q}. Os passos estao na skill que o resultado cita.", .need = "  C: ", .q = "  C: ", .v = "n,m,t=Windows,Windows,windows-x86_64|ARM Linux,Linux ARM,linux-arm64|macOS,macOS,macos-arm64|Android phones,celular Android,android-arm64|iPhones,iPhone,ios-arm64"},
    {2, "Targets", "start a C program called {p} that builds for Linux, Windows, Mac and Android",
        "comeca um programa em C chamado {p} que compila para Linux, Windows, Mac e Android",
        {{"Targets", "{\"action\": \"new\", \"lang\": \"c\", \"path\": \"{cwd}/{p}\", \"name\": \"{p}\"}"}, {"Bash", "{\"command\": \"make -s -C {p} test 2>&1 | tail -3\", \"description\": \"Run the tests of the new project\"}"}}, 2, 0,
        "{q}. Its tests ran here. `sh build.sh TARGET` builds for each system; the systems without tools on this machine say what is missing.",
        "{q}. Os testes dele rodaram aqui. `sh build.sh ALVO` compila para cada sistema; os que nao tem ferramentas nesta maquina dizem o que falta.", .q = "Project {p}", .v = "p=hello|probe|courier"},
    {2, "Targets", "what kind of file is build/{p}? can it run on a phone?",
        "que tipo de arquivo e build/{p}? roda num telefone?",
        {{"Bash", "{\"command\": \"mkdir -p build && gcc -o build/{p} {p}.c\", \"description\": \"Build the program for this machine\"}"}, {"Targets", "{\"action\": \"inspect\", \"path\": \"{cwd}/build/{p}\"}"}}, 2, 0,
        "{q}. So it does not run on a phone; that needs an Android build of the same source.",
        "{q}. Entao nao roda num telefone; para isso precisa compilar o mesmo fonte para Android.", .need = "ELF", .q = "ELF", .v = "p=app|tool", .put = {{"{p}.c", "int main(void) { return 0; }\n"}}},
    {2, "Targets", "set up automatic builds for every system in the project {p}",
        "monta a compilacao automatica para todos os sistemas no projeto {p}",
        {{"Targets", "{\"action\": \"new\", \"lang\": \"c\", \"path\": \"{cwd}/{p}\", \"name\": \"{p}\"}"}, {"Targets", "{\"action\": \"ci\", \"path\": \"{cwd}/{p}\"}"}}, 2, 0,
        "The project and its workflow are written, in {p}/.github/workflows/build.yml. I did not run it: nothing starts until you push, and on a private repository the macOS minutes are billed.",
        "O projeto e o workflow estao gravados, em {p}/.github/workflows/build.yml. Nao rodei: nada comeca ate voce dar push, e num repositorio privado os minutos de macOS sao cobrados.", .need = "build.yml", .q = "Nothing runs until", .v = "p=hello|probe"},
    {2, "Targets", "build this for the amiga target",
        "compila isto para o alvo amiga",
        {{"Targets", "{\"action\": \"show\", \"target\": \"amiga\"}"}, {"Targets", "{\"action\": \"status\"}"}}, 2, 1,
        "There is no amiga target. The table in the result has the ones that exist and which of them are ready on this machine; tell me which one you want.",
        "Nao existe o alvo amiga. A tabela no resultado tem os que existem e quais estao prontos nesta maquina; me diz qual voce quer.", .need = "target", .q = "This machine"},
    {2, "Targets", "which systems can this machine compile for right now?",
        "para quais sistemas esta maquina compila agora?",
        {{"Targets", "{\"action\": \"status\"}"}}, 1, 0,
        "The table is in the result; the ones marked ready have the tools here, like {q}. Nothing was compiled to check it.",
        "A tabela esta no resultado; os marcados ready tem as ferramentas aqui, como {q}. Nada foi compilado para conferir.", .need = "ready", .q = "linux-x86_64", .hold = 1},
    {2, "Targets", "make sure the compiler for linux-x86_64 really works",
        "confere se o compilador de linux-x86_64 funciona mesmo",
        {{"Targets", "{\"action\": \"try\", \"target\": \"linux-x86_64\", \"lang\": \"c\"}"}}, 1, 0,
        "It does: {q}.",
        "Funciona: {q}.", .need = "1 compiled", .q = "ok ", .hold = 1},
    {2, "CodeGen", "create {f} with a clamp function that keeps a number between two limits and refuses an empty range ## I need clamp(x, lo, hi) in {f}, tested",
        "cria {f} com uma funcao clamp que segura um numero entre dois limites e recusa intervalo vazio ## preciso de clamp(x, lo, hi) em {f}, testada",
        {{"CodeGen", "{\"spec\": \"fn clamp(x: int, lo: int, hi: int) -> int\\n  if lo > hi\\n    throw \\\"empty range\\\"\\n  return max(lo, min(x, hi))\\ntest clamp(15, 0, 10) == 10\\ntest clamp(-3, 0, 10) == 0\\ntest clamp(1, 5, 2) raises\", \"file_path\": \"{cwd}/{f}\"}"}}, 1, 0,
        "{f} has `clamp`. The three cases I wrote (above, below and an empty range) pass.",
        "{f} tem `clamp`. Os tres casos que escrevi (acima, abaixo e intervalo vazio) passam.", .need = "3 of 3 test lines pass", .q = "File created", .v = "f=clamp.py|limits.py|clamp.js", .grab = {"isolated, ", " s)", "0.1"}},
    {2, "CodeGen", "a clamp function in {f}; clamp(15, 0, 10) should give 11",
        "uma funcao clamp em {f}; clamp(15, 0, 10) tem de dar 11",
        {{"CodeGen", "{\"spec\": \"fn clamp(x: int, lo: int, hi: int) -> int\\n  return max(lo, min(x, hi))\\ntest clamp(15, 0, 10) == 11\", \"file_path\": \"{cwd}/{f}\"}"}}, 1, 1,
        "I wrote nothing: a clamp between 0 and 10 gives 10 for 15, not 11, and the test line you asked for fails. Should the limit be 11, or was the expected value a slip?",
        "Nao gravei nada: um clamp entre 0 e 10 da 10 para 15, nao 11, e a linha de teste que voce pediu falha. O limite e 11, ou o valor esperado foi engano?", .need = "FAIL got 10", .v = "f=clamp.py|bounds.py", .grab = {"isolated, ", " s)", "0.1"}},
    {2, "CodeGen", "in {f}, a function that says if a number is set (not zero), with a test",
        "em {f}, uma funcao que diz se um numero esta definido (diferente de zero), com teste",
        {{"CodeGen", "{\"spec\": \"fn is_set(x: int) -> bool\\n  if x\\n    return true\\n  return false\\ntest is_set(3) == true\\ntest is_set(0) == false\", \"file_path\": \"{cwd}/{f}\"}"}, {"CodeGen", "{\"spec\": \"fn is_set(x: int) -> bool\\n  return x != 0\\ntest is_set(3) == true\\ntest is_set(0) == false\", \"file_path\": \"{cwd}/{f}\"}"}}, 2, 1,
        "{f} has `is_set`, and both cases pass. The first version was refused because a condition has to be written as a comparison.",
        "{f} tem `is_set`, e os dois casos passam. A primeira versao foi recusada porque a condicao tem de ser escrita como comparacao.", .need = "2 of 2 test lines pass", .q = "File created", .v = "f=flags.py|checks.py", .grab = {"isolated, ", " s)", "0.1"}},
    {2, "CodeGen", "give clamp in {f} a step parameter with default 1, without breaking who calls it",
        "da a clamp em {f} um parametro step com padrao 1, sem quebrar quem chama",
        {{"Read", "{\"file_path\": \"{cwd}/{f}\"}"}, {"CodeGen", "{\"spec\": \"add-param clamp step: int = 1\", \"file_path\": \"{cwd}/{f}\"}"}}, 2, 0,
        "Done: {q}. The body does not use `step` yet; tell me what it should do and I write that part with a test.",
        "Feito: {q}. O corpo ainda nao usa `step`; me diz o que ele deve fazer e eu escrevo essa parte com um teste.", .need = "added parameter", .q = "added parameter", .v = "f=clamp.py|limits.py", .put = {{"{f}", "def clamp(x, lo, hi):\n    return max(lo, min(x, hi))\n"}}},
    {2, "CodeGen", "in {f}, change RATE from 4 to {n}",
        "em {f}, muda RATE de 4 para {n}",
        {{"Read", "{\"file_path\": \"{cwd}/{f}\"}"}, {"Edit", "{\"file_path\": \"{cwd}/{f}\", \"old_string\": \"RATE = 4\\n\", \"new_string\": \"RATE = {n}\\n\"}"}}, 2, 0,
        "RATE is {n} in {f}; nothing else changed.",
        "RATE e {n} em {f}; nada mais mudou.", .v = "f=rates.cfg|limits.ini;n=5|6|8", .put = {{"{f}", "RATE = 4\nLIMIT = 10\n"}}},
    {2, "CodeGen", "the same slug function in JavaScript and Python: lower case, trimmed, spaces as dashes",
        "a mesma funcao slug em JavaScript e em Python: minusculas, sem espaco nas pontas, espacos viram tracos",
        {{"CodeGen", "{\"spec\": \"fn slug(s: str) -> str\\n  return replace(lower(trim(s)), \\\" \\\", \\\"-\\\")\\ntest slug(\\\" Hello World \\\") == \\\"hello-world\\\"\", \"file_path\": \"{cwd}/slug.js\"}"}, {"CodeGen", "{\"spec\": \"fn slug(s: str) -> str\\n  return replace(lower(trim(s)), \\\" \\\", \\\"-\\\")\\ntest slug(\\\" Hello World \\\") == \\\"hello-world\\\"\", \"file_path\": \"{cwd}/slug.py\"}"}}, 2, 0,
        "slug.js and slug.py come from the same spec, and the same case passes in both.",
        "slug.js e slug.py saem da mesma especificacao, e o mesmo caso passa nas duas.", .need = "1 of 1 test line", .q = "File created", .grab = {"isolated, ", " s)", "0.1"}, .hold = 1},
    {2, "CodeGen", "show me in {l} a function that doubles a number; do not write a file",
        "me mostra em {l} uma funcao que dobra um numero; nao grava arquivo",
        {{"CodeGen", "{\"spec\": \"fn double(n: int) -> int\\n  return n * 2\\ntest double(4) == 8\", \"target\": \"{l}\"}"}}, 1, 0,
        "The code is in the result, and no file was written. The check: {q}.",
        "O codigo esta no resultado, e nenhum arquivo foi gravado. A conferencia: {q}.", .need = "1 of 1 test line", .q = "1 of 1 test line", .v = "l=python|c|javascript", .grab = {"isolated, ", " s)", "0.1"}, .hold = 1},
};
#define XT_N CU_N(g_xt)
static void xt_table(void) {
    printf("%-16s %6s %6s %6s\n", "ferramenta", "treino", "valid.", "erro");
    for (int i = 0; i < (int)XT_N; i++) {
        int first = 1; for (int j = 0; j < i; j++) first &= strcmp(g_xt[j].tool, g_xt[i].tool) != 0;
        if (!first) continue;
        int tr = 0, ho = 0, er = 0;
        for (int j = i; j < (int)XT_N; j++) if (!strcmp(g_xt[j].tool, g_xt[i].tool)) { if (g_xt[j].hold) ho++; else tr++; er += g_xt[j].err; }
        printf("%-16s %6d %6d %6d\n", g_xt[i].tool, tr, ho, er);
    }
}
/* a ordem do rodizio: uma situacao de cada ferramenta por volta, para um arquivo pequeno ja ter todas */
static int xt_order(int fam, int hold, int *out) {
    unsigned char used[XT_N]; memset(used, 0, sizeof used); int n = 0;
    for (int again = 1; again; ) {
        const char *seen[32]; int ns = 0; again = 0;
        for (int i = 0; i < (int)XT_N; i++) {
            if (used[i] || g_xt[i].fam != fam || g_xt[i].hold != hold) continue;
            int dup = 0; for (int j = 0; j < ns; j++) dup |= !strcmp(seen[j], g_xt[i].tool);
            if (dup || ns == 32) { again = 1; continue; }
            seen[ns++] = g_xt[i].tool; used[i] = 1; out[n++] = i;
        }
    }
    return n;
}
/* sorteia os valores de `v` */
static int xt_slots(const char *v, XRkv *kv, int cap) {
    int n = 0; const int ng = v ? cu_count(v, ';') : 0;
    for (int g = 0; g < ng; g++) {
        const char *grp = cu_part(v, ';', g), *eq = strchr(grp, '='); if (!eq) cu_die("valores mal escritos: %s", grp);
        const char *keys = cu_fmt("%.*s", (int)(eq - grp), grp), *one = cu_part(eq + 1, '|', cu_n(cu_count(eq + 1, '|')));
        const int nk = cu_count(keys, ',');
        for (int k = 0; k < nk && n < cap; k++) {
            char *val = cu_fmt("%s", nk > 1 ? cu_part(one, ',', k) : one); for (char *p = val; *p; p++) if (*p == '~') *p = ',';
            kv[n].k = cu_fmt("{%s}", cu_part(keys, ',', k)); kv[n++].v = val;
        }
    }
    return n;
}
static const char *xt_alt(const char *t) {      /* uma das redacoes separadas por " ## " */
    int n = 1; for (const char *p = t; (p = strstr(p, " ## ")) != NULL; p += 4) n++;
    int k = cu_n(n); const char *p = t; while (k-- > 0) p = strstr(p, " ## ") + 4;
    const char *e = strstr(p, " ## "); return e ? cu_fmt("%.*s", (int)(e - p), p) : p;
}
/* a linha com o trecho, limpa para entrar numa frase; next: a linha depois dela */
static const char *xt_line(const char *res, const char *needle, int next) {
    const int st = *needle == '^'; if (st) needle++;
    const size_t nl = strlen(needle);
    for (const char *l = res; l && *l; ) {
        const char *e = l + strcspn(l, "\n"); int blank = 1; for (const char *p = l; p < e; p++) blank &= *p == ' ';
        const char *w = strstr(l, needle);
        if (!blank && (st ? !strncmp(l, needle, nl) : w && w <= e)) {
            if (next) { if (!*e) return NULL; l = e + 1; e = l + strcspn(l, "\n"); }
            while (l < e && (*l == ' ' || *l == '#' || (*l == '-' && l[1] == ' ') || (*l == '/' && l[1] == '/'))) l += *l == '/' ? 2 : 1;
            while (e > l && (e[-1] == '.' || e[-1] == ' ' || e[-1] == ':')) e--;
            char *o = cu_fmt("%.*s", (int)(e - l), l);
            if (strlen(o) > 260) { o[260] = 0; char *sp = strrchr(o, ' '); if (sp) *sp = 0; o = cu_fmt("%s...", o); }
            return *o ? o : NULL;
        }
        l = *e ? e + 1 : NULL;
    }
    return NULL;
}
static void xt_run(FILE *f, Scn *s, int fam) {
    if (getenv("KATANA_CU_TOOLS_TABLE")) { xt_table(); exit(0); }
    int ei = g_x_kforce;
    if (ei < 0) {
        static int ord[3][2][XT_N], no[3][2];
        for (int h = 0; h < 2; h++) if (!no[fam][h]) no[fam][h] = xt_order(fam, h, ord[fam][h]);
        const int h = g_cu_hold && no[fam][1];
        ei = ord[fam][h][(g_x_cycx[fam] + g_cu_att) % no[fam][h]];
    }
    if (ei >= (int)XT_N) cu_die("situacao %d fora da tabela", ei);
    const XTool *e = &g_xt[ei];
    XC c; memset(&c, 0, sizeof c); c.s = s;
    x_proj(&c.p, s, CU_PA(((const int[]){X_PY, X_JS, X_SH, X_C, X_PL})), 2, 2); XProj *p = &c.p;
    p->readme = cu_pct(50); p->knows = 0;
    XRkv kv[24]; int nkv = 0;
    kv[nkv].k = "{cwd}"; kv[nkv++].v = s->cwd;
    nkv += xt_slots(e->v, kv + nkv, 12);
    for (int i = 0; i < 3 && e->put[i].rel; i++) x_extra(p, x_rare_fill(e->put[i].rel, kv, nkv), x_rare_fill(e->put[i].text, kv, nkv), 0);
    if (e->env[0]) setenv(e->env[0], e->env[1], 1);
    x_begin(g_xt_fam[fam], s, p, cu_pct(10) ? 2 : 0, cu_pct(8) ? 1 : 0);
    g_x.k = ei; g_x.k2 = 3 + fam;
    x_cell("tool/%s/%d", e->tool, ei);
    x_user(x_rare_fill(xt_alt(L(e->en, e->pt)), kv, nkv));
    const int plan = e->nc >= 3;
    if (plan) {
        const char *it[5];
        for (int i = 0; i < e->nc; i++) {
            const char *n = e->c[i].name;
            it[i] = !strcmp(n, "Read") ? L("Read the file", "Ler o arquivo") : !strcmp(n, "Edit") ? L("Change the file", "Mudar o arquivo") : !strcmp(n, "Write") ? L("Write the file", "Gravar o arquivo")
                  : !strcmp(n, "Bash") ? L("Run it and look at the output", "Rodar e olhar a saida") : i && !strcmp(n, e->c[0].name) ? cu_fmt(L("Check again with %s", "Conferir de novo com %s"), n) : cu_fmt(L("Ask %s", "Consultar %s"), n);
        }
        x_plan(it, e->nc);
    }
    const char *res[5] = {0};
    for (int i = 0; i < e->nc; i++) {
        const XTc *k = &e->c[i];
        const char *r = res[i] = cu_fmt("%s", x_call(k->sen ? L(k->sen, k->spt) : NULL, k->name, x_rare_fill(k->args, kv, nkv), XF_ERR));
        if (getenv("KATANA_CU_SHOW")) fprintf(stderr, "TOOL %d %s => %.400s\n", ei, k->name, r);
        if (x_err(r) != (e->err && i == 0)) cu_die("%s %d (%s): a chamada %d %s: %.200s", g_xt_fam[fam], ei, k->name, i + 1, x_err(r) ? "falhou" : "devia falhar", r);
        const char *g = e->grab[0] ? strstr(r, e->grab[0]) : NULL;
        if (g) {
            g += strlen(e->grab[0]); const char *z = strstr(g, e->grab[1]);
            if (z && z > g && z - g < 200 && g_x.nsub < 4) {
                const char *val = cu_fmt("%.*s", (int)(z - g), g); const int lng = z - g >= 16;      /* valor curto so sai do texto junto com o que esta em volta */
                const char *from = lng ? val : cu_fmt("%s%s%s", e->grab[0], val, e->grab[1]);
                int known = 0; for (int j = 0; j < g_x.nsub; j++) known |= !strcmp(g_x.sfrom[j], from);
                if (!known) { g_x.sfrom[g_x.nsub] = from; g_x.sto[g_x.nsub++] = lng ? e->grab[2] : cu_fmt("%s%s%s", e->grab[0], e->grab[2], e->grab[1]); }
            }
        }
        if (plan && i + 1 < e->nc) x_done(i + 1);
    }
    if (e->env[0]) unsetenv(e->env[0]);
    job_all_kill();
    const char *last = res[e->nc - 1];
    if (e->need && !strstr(last, x_rare_fill(e->need, kv, nkv))) cu_die("%s %d (%s): o resultado nao traz a prova \"%s\": %.200s", g_xt_fam[fam], ei, e->tool, e->need, last);
    const char *fin = L(e->fen, e->fpt);
    if (strstr(fin, "{q}") || strstr(fin, "{q0}") || strstr(fin, "{r}")) {
        const char *qs = x_rare_fill(e->q ? e->q : "", kv, nkv), *q = NULL, *q0 = NULL, *r = NULL;
        for (int i = e->nc - 1; i >= 0 && !q; i--) { q = xt_line(res[i], qs, 0); if (q) r = xt_line(res[i], qs, 1); }
        for (int i = 0; i < e->nc && !q0; i++) q0 = xt_line(res[i], qs, 0);
        if (!q || (strstr(fin, "{r}") && !r)) cu_die("%s %d (%s): nenhuma linha com \"%s\"", g_xt_fam[fam], ei, e->tool, qs);
        kv[nkv].k = "{q}"; kv[nkv++].v = q; kv[nkv].k = "{q0}"; kv[nkv++].v = q0; kv[nkv].k = "{r}"; kv[nkv++].v = r;
    }
    if (strstr(fin, "{q2}")) {
        const char *q2 = NULL; for (int i = e->nc - 1; i >= 0 && !q2; i--) q2 = xt_line(res[i], e->q2, 0);
        if (!q2) cu_die("%s %d (%s): nenhuma linha com \"%s\"", g_xt_fam[fam], ei, e->tool, e->q2);
        kv[nkv].k = "{q2}"; kv[nkv++].v = q2;
    }
    x_final(x_rare_fill(fin, kv, nkv));
    if (g_cu_hold) { c.fu = cu_pct(50) ? F_FIND : F_EXPLAIN; x_followup(&c); }      /* validacao: um pedido de outro mecanismo na mesma conversa */
    x_end(f);
}
static void fam_x_math(FILE *f, Scn *s) { xt_run(f, s, 0); }
static void fam_x_crypto(FILE *f, Scn *s) { xt_run(f, s, 1); }
static void fam_x_algo(FILE *f, Scn *s) { xt_run(f, s, 2); }
