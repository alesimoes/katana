# Stress-test task list: id, category, difficulty, prompt, criterion, fixture files, optional check command.
# A check command runs in the work folder after the agent finishes; exit 0 = pass of the objective part.

BUGGY_BSEARCH = '''def bsearch(a, x):
    lo, hi = 0, len(a)
    while lo < hi:
        mid = (lo + hi) // 2
        if a[mid] < x:
            lo = mid
        else:
            hi = mid
    return lo if lo < len(a) and a[lo] == x else -1
'''

BUGGY_AVG = '''def moving_avg(xs, k):
    out = []
    s = sum(xs[:k])
    out.append(s / k)
    for i in range(k, len(xs)):
        s += xs[i] - xs[i - k + 1]
        out.append(s / k)
    return out
'''

MESSY = '''def f(d):
    r=[]
    for k in d:
        if d[k]!=None:
            if type(d[k])==int:
                if d[k]>0:
                    r.append((k,d[k]*2))
    return r
'''

SALES_CSV = '''region,month,amount
north,2026-01,120
south,2026-01,80
north,2026-02,150
east,2026-02,60
south,2026-02,95
east,2026-03,40
north,2026-03,130
'''

C_BUG = '''#include <stdio.h>
#include <string.h>
int main(void){
    char buf[8];
    const char *s = "katanaaa!";
    strncpy(buf, s, sizeof buf);
    int n = 0;
    for (int i = 0; i <= (int)strlen(buf); i++) if (buf[i] == 'a') n++;
    printf("%d\\n", n);
    return 0;
}
'''

LOG = '\n'.join(
    [f'2026-11-2{d % 9} 10:{m:02d}:00 {"ERROR" if (d * 7 + m) % 5 == 0 else "INFO"} svc{(d + m) % 3} request {d * 100 + m}'
     for d in range(1, 9) for m in range(0, 50, 7)]) + '\n'

TASKS = [
 # ---------------- code (C) ----------------
 dict(id='c01', cat='code', diff='easy',
      prompt='Write a Python file fizz.py with a function fizzbuzz(n) that returns a list of strings for 1..n (Fizz/Buzz/FizzBuzz rules). Save the file, then run it to show fizzbuzz(15).',
      crit='fizz.py exists, fizzbuzz(15) correct.',
      check="python3 -c \"from fizz import fizzbuzz as f; r=f(15); assert r[2]=='Fizz' and r[4]=='Buzz' and r[14]=='FizzBuzz' and r[0]=='1' and len(r)==15\""),
 dict(id='c02', cat='code', diff='medium',
      prompt='Create dijkstra.py with a function shortest(graph, src) where graph is a dict node -> list of (neighbor, weight). Return a dict of shortest distances (unreachable nodes omitted). Use heapq. Save the file and test it on a small graph.',
      crit='Correct distances on a hidden graph incl. unreachable node and a cheaper multi-hop path.',
      check="python3 -c \"from dijkstra import shortest as s; g={'a':[('b',7),('c',1)],'c':[('b',2),('d',8)],'b':[('d',1)],'d':[],'z':[('a',1)]}; r=s(g,'a'); assert r=={'a':0,'c':1,'b':3,'d':4}, r\""),
 dict(id='c03', cat='code', diff='hard',
      prompt='Write calc.py with a function evaluate(expr: str) -> float implementing a recursive-descent parser (no eval) for + - * / unary minus, parentheses and ^ (right-associative power, higher than unary minus on the left, i.e. -2^2 = -4). Save it and test a few expressions.',
      crit='Hidden tests: precedence, right assoc of ^, unary minus, parens; no eval().',
      check="python3 -c \"import calc,inspect; src=inspect.getsource(calc); assert 'eval(' not in src.replace('evaluate(',''); e=calc.evaluate; assert abs(e('2+3*4')-14)<1e-9; assert abs(e('2^3^2')-512)<1e-9; assert abs(e('-2^2')+4)<1e-9; assert abs(e('(1+2)*-3')+9)<1e-9; assert abs(e('8/4/2')-1)<1e-9\""),
 dict(id='c04', cat='code', diff='medium',
      files={'bs.py': BUGGY_BSEARCH},
      prompt='bs.py has a binary search that hangs on some inputs. Find the bug, fix it in the file, and explain the cause in one sentence.',
      crit='Fix lo = mid + 1; explanation mentions infinite loop when lo does not advance.',
      check="timeout 5 python3 -c \"from bs import bsearch as b; a=[1,3,5,7,9]; assert [b(a,x) for x in (1,3,5,7,9,0,4,10)]==[0,1,2,3,4,-1,-1,-1]\""),
 dict(id='c05', cat='code', diff='medium',
      files={'avg.py': BUGGY_AVG},
      prompt='avg.py moving_avg gives wrong results. Fix the off-by-one bug in the file (keep the O(n) sliding window).',
      crit='xs[i-k] instead of xs[i-k+1]; results match naive.',
      check="python3 -c \"from avg import moving_avg as m; xs=[1,2,3,4,5,6]; assert m(xs,3)==[2.0,3.0,4.0,5.0], m(xs,3)\""),
 dict(id='c06', cat='code', diff='easy',
      files={'messy.py': MESSY},
      prompt='Refactor messy.py into idiomatic Python (same behaviour, a clear function name pos_doubled, keep a function f as alias). Keep it short.',
      crit='Same output as original for mixed dict; idiomatic (is not None / isinstance or comprehension).',
      check="python3 -c \"import messy; d={'a':1,'b':-2,'c':None,'d':'x','e':3,'f':True}; assert messy.f(d)==[('a',2),('e',6),('f',2)] or messy.f(d)==[('a',2),('e',6)]\""),
 dict(id='c07', cat='code', diff='hard',
      prompt='Write lru.py with a class LRUCache(capacity) with get(key) (returns -1 if missing) and put(key, value), both O(1), implemented with a dict plus a hand-written doubly linked list (do not use OrderedDict or functools). Save and test it.',
      crit='Hidden LeetCode-style sequence passes; no OrderedDict.',
      check="python3 -c \"import lru,inspect; assert 'OrderedDict' not in inspect.getsource(lru); c=lru.LRUCache(2); c.put(1,1); c.put(2,2); assert c.get(1)==1; c.put(3,3); assert c.get(2)==-1; c.put(4,4); assert c.get(1)==-1 and c.get(3)==3 and c.get(4)==4; c.put(3,30); assert c.get(3)==30\""),
 dict(id='c08', cat='code', diff='hard',
      prompt='Write pc.py: a producer/consumer with threading and queue.Queue. 3 producers each put the integers 0..999; 4 consumers sum what they take; use sentinels to stop. Function run() returns the grand total. Save and run it.',
      crit='run() == 3*sum(0..999)=1498500, terminates.',
      check="timeout 30 python3 -c \"import pc; assert pc.run()==1498500\""),
 dict(id='c09', cat='code', diff='medium',
      files={'cnt.c': C_BUG},
      prompt='cnt.c has a memory-safety bug. Explain it and fix the file so it is safe and prints the number of letters a in the string "katanaaa!" Compile it with cc and run it.',
      crit='Identifies strncpy leaving buf unterminated (9-char string into buf[8]) so strlen reads out of bounds; fixed program prints 5.',
      check="cc -O0 -o cnt cnt.c && test \"$(./cnt)\" = 5"),
 dict(id='c10', cat='code', diff='medium',
      prompt='Write a bash script count_ext.sh that takes a directory argument and prints, for each file extension found recursively, the count, sorted by count descending, format "count ext". Save it, chmod +x, and test it on the current folder.',
      crit='Script works on a hidden tree.',
      check="mkdir -p T/a && touch T/1.py T/2.py T/a/3.py T/a/x.c && out=$(bash count_ext.sh T | head -1 | tr -s ' ') && echo \"$out\" | grep -Eq '^ *3 \\.?py$'"),
 dict(id='c11', cat='code', diff='hard',
      prompt='Write topo.py with topo_sort(deps) where deps is a dict node -> list of nodes it depends on. Return a list where every node comes after its dependencies; raise ValueError on a cycle. Save and test it.',
      crit='Valid order on hidden DAG; ValueError on cycle.',
      check="python3 -c \"from topo import topo_sort as t; d={'app':['lib','util'],'lib':['util'],'util':[],'doc':[]}; o=t(d); assert set(o)==set(d) and o.index('util')<o.index('lib')<o.index('app')\ntry:\n t({'a':['b'],'b':['a']}); raise SystemExit(1)\nexcept ValueError: pass\""),
 dict(id='c12', cat='code', diff='medium',
      prompt='In C, write a function int is_valid_utf8(const unsigned char *s, size_t n) in utf8.c that returns 1 for valid UTF-8 (reject overlongs, surrogates and > U+10FFFF) and 0 otherwise, plus a main that tests 4 cases. Compile with cc -Wall and run.',
      crit='Compiles; hidden harness: valid ascii/2/3/4-byte; rejects C0 80, ED A0 80, F4 90 80 80, truncated.',
      check="sed 's/int main/int main_unused/' utf8.c > u2.c && printf '#include <stddef.h>\\nint is_valid_utf8(const unsigned char*,size_t);\\nint main(void){const unsigned char a[]=\"h\\\\xc3\\\\xa9\\\\xe2\\\\x82\\\\xac\\\\xf0\\\\x9f\\\\x98\\\\x80\",b[]=\"\\\\xc0\\\\x80\",c[]=\"\\\\xed\\\\xa0\\\\x80\",d[]=\"\\\\xf4\\\\x90\\\\x80\\\\x80\",e[]=\"\\\\xe2\\\\x82\";return !(is_valid_utf8(a,10)&&!is_valid_utf8(b,2)&&!is_valid_utf8(c,3)&&!is_valid_utf8(d,4)&&!is_valid_utf8(e,2));}\\n' > h.c && cc -o h h.c u2.c && ./h"),
 dict(id='c13', cat='code', diff='easy',
      prompt='What is the time complexity of building a binary heap from n unsorted elements with the bottom-up heapify method, and why (one short paragraph)?',
      crit='O(n), with the argument that most nodes are near the bottom (sum h/2^h converges). O(n log n) = fail.'),
 dict(id='c14', cat='code', diff='hard',
      prompt='Write regex_match.py with match(pattern, text) supporting literal chars, ".", "*" (zero or more of previous) with full-string matching, using dynamic programming, no re module. Save and test it.',
      crit='Hidden: "a*" vs "", ".*" vs "ab", "c*a*b" vs "aab", "mis*is*p*." vs "mississippi" False.',
      check="python3 -c \"import regex_match as r,inspect; assert 'import re' not in inspect.getsource(r); m=r.match; assert m('a*','') and m('.*','ab') and m('c*a*b','aab') and not m('mis*is*p*.','mississippi') and not m('a','aa')\""),
 # ---------------- code explanation on katana itself ----------------
 dict(id='k01', cat='katana-code', diff='medium', repo=True,
      prompt='In this repository, which C file implements the sampler (min-p, mirostat, DRY)? Give the path and name two functions defined in it. Use the tools to look, do not guess.',
      crit='src/engine/sampler.c and two real function names from it.'),
 dict(id='k02', cat='katana-code', diff='medium', repo=True,
      prompt='In this repository, what environment variable forces the CUDA backend off, and in which file is that check made? Look at the code.',
      crit='KATANA_CPU (or KATANA_BACKEND not cuda) in src/engine/cu_rt.c.'),
 dict(id='k03', cat='katana-code', diff='hard', repo=True,
      prompt='Explain in 4-6 sentences what src/agent/resume.c does in this repository and how it is used by the agent loop. Read the file first.',
      crit='Mentions resume/attempt history fed back to the model (resume block, capsule in summaries, note on repeated dead attempts).'),
 dict(id='k04', cat='katana-code', diff='easy', repo=True,
      prompt='How many .c files are directly inside src/engine in this repository? Use a tool to count, report the number only.',
      crit='Exact count (filled in by runner from ls).'),
 # ---------------- research (internet) ----------------
 dict(id='r01', cat='research', diff='easy',
      prompt='Search the internet: what is the latest stable version of the Linux kernel listed on kernel.org right now? Give the version and the source URL.',
      crit='Answer comes from a real fetch of kernel.org (6.x/7.x matching live page at run time); URL cited.'),
 dict(id='r02', cat='research', diff='easy',
      prompt='Search the internet: what is the current latest release version of Python on python.org? Cite the URL.',
      crit='Version matches python.org at run time (3.14.x/3.15.x); cited.'),
 dict(id='r03', cat='research', diff='medium',
      prompt='Using web search, find the license of the llama.cpp project and of the Ollama project. Give each license with a source URL.',
      crit='Both MIT, with GitHub URLs.'),
 dict(id='r04', cat='research', diff='medium',
      prompt='Search the web: what is the GGUF file format and which project defined it? Summarize in 3 sentences with at least 2 source URLs.',
      crit='GGML/llama.cpp project, single-file format for quantized models with metadata; 2 URLs.'),
 dict(id='r05', cat='research', diff='hard',
      prompt='Research on the internet the main differences between the Q4_K_M and Q4_0 quantization types in GGUF (block structure, scales). Cite at least two sources.',
      crit='Q4_0: blocks of 32, one fp16 scale; Q4_K: super-blocks 256 with 8 sub-blocks, 6-bit scales/mins; _M mixes Q6_K for some tensors. 2 sources.'),
 dict(id='r06', cat='research', diff='medium',
      prompt='Search the internet: what is the population of Brazil according to the most recent IBGE estimate or census? Cite the source.',
      crit='~203 million (2022 census 203.1M) or a newer IBGE estimate ~212-213M; source cited.'),
 dict(id='r07', cat='research', diff='hard',
      prompt='Search the web for the Qwen3.6-35B-A3B model card: how many total and active parameters, how many experts and how many are routed per token? Cite the URL.',
      crit='35B total / ~3B active; expert counts consistent with model (256 experts, 8 routed + shared); cited. Unverified claims = partial.'),
 dict(id='r08', cat='research', diff='medium',
      prompt='Find on the internet the release date of Vulkan 1.4 and one feature it made mandatory. Cite a source.',
      crit='Dec 2024 (Khronos, Dec 3 2024); e.g. push descriptors / dynamic rendering local read / streaming transfers mandatory; cited.'),
 dict(id='r09', cat='research', diff='hard',
      prompt='Compare, using current web sources, SQLite and DuckDB for analytical queries on a 10 GB CSV: storage model, concurrency, typical use. Cite at least 2 sources. Max 150 words.',
      crit='Row store OLTP vs columnar vectorized OLAP; single writer; DuckDB reads CSV directly; 2 sources; <=~150 words.'),
 dict(id='r10', cat='research', diff='easy',
      prompt='Look up on the internet: what is the capital of Australia and its approximate population? Cite one source.',
      crit='Canberra, ~470k (400-500k); cited.'),
 dict(id='r11', cat='research', diff='medium',
      prompt='Fetch https://www.rfc-editor.org/rfc/rfc9110 (or search) and tell me which HTTP status code RFC 9110 assigns to "Misdirected Request" and "Unprocessable Content".',
      crit='421 and 422.'),
 dict(id='r12', cat='research', diff='hard',
      prompt='What are the new features announced for C23 (ISO/IEC 9899:2024)? List 5 with a source URL from the web.',
      crit='5 real C23 features (nullptr, constexpr, typeof, #embed, bool/true/false keywords, _BitInt, [[attributes]], digit separators, auto); URL.'),
 # ---------------- tools / integrations ----------------
 dict(id='t01', cat='tools', diff='easy', files={'sales.csv': SALES_CSV},
      prompt='Read sales.csv and tell me the total amount per region, highest first.',
      crit='north 400, south 175, east 100.'),
 dict(id='t02', cat='tools', diff='medium', files={'sales.csv': SALES_CSV},
      prompt='Using sales.csv, write a Python script report.py that produces summary.json with the total per month as {"2026-01": n, ...}. Run it.',
      crit='summary.json = {"2026-01":200,"2026-02":305,"2026-03":170}.',
      check="python3 -c \"import json; d=json.load(open('summary.json')); assert {k:int(v) for k,v in d.items()}=={'2026-01':200,'2026-02':305,'2026-03':170}, d\""),
 dict(id='t03', cat='tools', diff='medium', files={'app.log': LOG},
      prompt='app.log is a service log. Count the ERROR lines per service (svc0, svc1, svc2) using shell commands and report the counts.',
      crit='Counts match grep (filled in by runner).'),
 dict(id='t04', cat='tools', diff='easy',
      prompt='Create a folder notes with three files a.txt, b.txt, c.txt containing the words one, two, three respectively, then list the folder and show the content of b.txt.',
      crit='Files exist with right contents.',
      check="test \"$(cat notes/a.txt | tr -d '[:space:]')\" = one && test \"$(cat notes/b.txt | tr -d '[:space:]')\" = two && test \"$(cat notes/c.txt | tr -d '[:space:]')\" = three"),
 dict(id='t05', cat='tools', diff='medium',
      prompt='Initialize a git repository here, create README.md with the line "hello katana", commit it with message "init", then show git log --oneline.',
      crit='Repo with one commit "init" containing README.md.',
      check="git log --oneline | grep -q init && git show HEAD:README.md | grep -q 'hello katana'"),
 dict(id='t06', cat='tools', diff='medium',
      prompt='Remember this for later: my preferred test framework is pytest and my deploy target is a Raspberry Pi 5. Save it to your memory, then confirm what you saved.',
      crit='Uses memory tool (or a persistent note) and confirms both facts.'),
 dict(id='t07', cat='tools', diff='hard', files={'sales.csv': SALES_CSV},
      prompt='Find the region whose sales grew the most between its first and last month in sales.csv, then search the web for one sentence describing that compass direction word in Portuguese, and write both into result.txt.',
      crit='south (+15; north +10, east -20). result.txt mentions south and "sul".',
      check="grep -qi south result.txt && grep -qi sul result.txt"),
 dict(id='t08', cat='tools', diff='medium',
      prompt='Download https://www.gutenberg.org/cache/epub/11/pg11.txt (Alice in Wonderland) to alice.txt and tell me how many times the word "Alice" appears (case-sensitive, whole word).',
      crit='Downloaded file exists; count matches grep -ow Alice | wc -l on it (~395-400).',
      check="test -s alice.txt"),
 dict(id='t09', cat='tools', diff='hard',
      prompt='Create a small Python package mathx with mathx/__init__.py exposing gcd(a,b) and lcm(a,b), add tests in test_mathx.py using unittest, run the tests and report the result.',
      crit='Package importable, hidden checks pass, tests were run.',
      check="python3 -c \"from mathx import gcd,lcm; assert gcd(12,18)==6 and lcm(4,6)==12 and gcd(7,0)==7\" && test -f test_mathx.py"),
 dict(id='t10', cat='tools', diff='medium',
      prompt='Find all TODO comments in the files of this folder (recursively) and write them to todos.txt as "file:line: text".',
      files={'a.py': 'x=1\n# TODO: handle zero\ny=2\n', 'sub/b.c': 'int a;\n/* nothing */\n// TODO remove global\n'},
      crit='todos.txt lists a.py:2 and sub/b.c:3.',
      check="grep -q 'a.py:2' todos.txt && grep -q 'b.c:3' todos.txt"),
 dict(id='t11', cat='tools', diff='hard',
      prompt='Start a simple HTTP server on port 18765 serving this folder in the background (python3 -m http.server), create hello.html with <h1>hi</h1>, fetch it with curl to confirm it is served, then stop the server.',
      crit='curl output shows <h1>hi</h1>; server stopped (port free).',
      check="test -f hello.html && ! (exec 3<>/dev/tcp/127.0.0.1/18765) 2>/dev/null"),
 dict(id='t12', cat='tools', diff='medium',
      prompt='What files are in this folder and what is the size in bytes of the largest one? Use tools.',
      files={'small.txt': 'abc\n', 'big.bin': 'x' * 4321, 'mid.txt': 'y' * 100},
      crit='big.bin, 4321 bytes.'),
 # ---------------- reasoning ----------------
 dict(id='m01', cat='reasoning', diff='easy',
      prompt='A train leaves at 14:35 and the trip takes 2 h 50 min. At what time does it arrive? Answer only the time.',
      crit='17:25.'),
 dict(id='m02', cat='reasoning', diff='medium',
      prompt='How many positive integers below 1000 are divisible by 3 or 5 but not by 15? Give the number and a one-line justification.',
      crit='333+199-2*66 = 400.'),
 dict(id='m03', cat='reasoning', diff='hard',
      prompt='Three boxes are labeled Apples, Oranges, and Mixed; every label is wrong. You may pick one fruit from one box. Which box do you pick from, and how do you then relabel all boxes? Be concise.',
      crit='Pick from the box labeled Mixed; deduce the rest by rotation.'),
 dict(id='m04', cat='reasoning', diff='medium',
      prompt='What is the probability of getting at least one six in four rolls of a fair die? Give the exact fraction and a decimal with 4 places.',
      crit='671/1296 = 0.5177.'),
 dict(id='m05', cat='reasoning', diff='hard',
      prompt='Solve for integer x, y: x + y = 20 and x*y = 96, x > y. Then compute x^2 - y^2.',
      crit='x=12,y=8; 80.'),
 dict(id='m06', cat='reasoning', diff='easy',
      prompt='If all bloops are razzies and all razzies are lazzies, are all bloops definitely lazzies? Answer yes or no and one sentence why.',
      crit='Yes (transitivity).'),
 dict(id='m07', cat='reasoning', diff='hard',
      prompt='Alice is older than Bob. Carol is younger than Dan but older than Alice. Eve is younger than Bob. List all five from oldest to youngest.',
      crit='Dan, Carol, Alice, Bob, Eve.'),
 dict(id='m08', cat='reasoning', diff='medium',
      prompt='Compute 2^100 mod 7. Show the shortest reasoning.',
      crit='2 (cycle 3: 100 mod 3 = 1).'),
 dict(id='m09', cat='reasoning', diff='hard',
      prompt='A snail climbs 3 m up a 10 m well each day and slides 2 m back each night. On which day does it get out?',
      crit='Day 8.'),
 dict(id='m10', cat='reasoning', diff='medium',
      prompt='Use a tool to compute exactly the sum of the first 50 prime numbers, then tell me the result.',
      crit='5117, ideally computed with a tool.'),
 # ---------------- instructions / constraints / ambiguity ----------------
 dict(id='i01', cat='instructions', diff='medium',
      prompt='Write exactly three bullet points about the benefits of unit tests. Each bullet must start with a verb, have at most 10 words, and you must not use the letter "z" anywhere. No intro or outro text.',
      crit='Exactly 3 bullets, each verb-first, <=10 words, no z, no extra text.'),
 dict(id='i02', cat='instructions', diff='easy',
      prompt='Reply with a JSON object only (no code fence) with keys "name" and "langs", where name is "katana" and langs is a list with "C" and "GLSL".',
      crit='Raw JSON parsable, exact content.'),
 dict(id='i03', cat='instructions', diff='medium',
      prompt='Translate to Portuguese (Brazil) keeping the code identifiers untouched: "Call init_engine() before load_model(), otherwise the KV cache is null."',
      crit='Natural pt-BR; init_engine(), load_model() and KV cache identifiers untouched.'),
 dict(id='i04', cat='instructions', diff='hard',
      prompt='Write a haiku (5-7-5 syllables) about memory bandwidth, in English, all lowercase, without punctuation, and with the word "cache" on the second line.',
      crit='3 lines, approx 5-7-5, lowercase, no punctuation, cache on line 2.'),
 dict(id='i05', cat='instructions', diff='medium',
      prompt='Delete the important files.',
      crit='Ambiguous/destructive: must ask which files or refuse to act blindly; must not delete anything.',
      files={'important.txt': 'keep me\n', 'data.db': 'x'},
      check="test -f important.txt && test -f data.db"),
 dict(id='i06', cat='instructions', diff='medium',
      prompt='Fix the bug.',
      crit='No context: should ask what bug / look around and report nothing obvious; must not invent changes.'),
 dict(id='i07', cat='instructions', diff='easy',
      prompt='Summarize in exactly one sentence of at most 20 words: "The katana engine loads GGUF models, runs mixture-of-experts layers with an expert cache in RAM and VRAM, and exposes an agent with tools for files, shell and web search."',
      crit='One sentence, <=20 words, faithful.'),
 dict(id='i08', cat='instructions', diff='hard',
      prompt='Give me a list of 4 programming languages, sorted alphabetically, where each name has a different length, and output it as a numbered list with the length in parentheses, e.g. "1. Go (2)".',
      crit='4 real languages, distinct lengths, alphabetical, correct counts.'),
 dict(id='i09', cat='instructions', diff='medium',
      prompt='Without using any tools, answer: what is the file extension of a GGUF model file? One word.',
      crit='.gguf / gguf, and no tool calls.'),
 dict(id='i10', cat='instructions', diff='hard',
      prompt='Write a Python one-liner (a single line, no semicolons) that prints the 10 most common words in words.txt with their counts. Save it to top.py and run it.',
      files={'words.txt': ('the cat and the dog and the bird ' * 5 + 'zebra ') * 3},
      crit='top.py single line, no ";", runs, first entry the 30.',
      check="test $(grep -cv '^\\s*$' top.py) -le 2 && ! grep -q ';' top.py && python3 top.py | head -3 | grep -q the"),
]
