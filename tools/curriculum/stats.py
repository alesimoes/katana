# Statistics of a curriculum file (train.jsonl or .gz): system prompt, TodoWrite share, text before calls, Bash shapes, Write and Edit sizes, [katana: next] lines.
# usage: python3 tools/curriculum/stats.py <train.jsonl[.gz]>
import json, sys, re, collections, gzip
p = sys.argv[1]
f = gzip.open(p, 'rt') if p.endswith('.gz') else open(p)
n = 0; calls = collections.Counter(); fam_todo = collections.Counter(); fam_calls = collections.Counter(); fam_n = collections.Counter()
turns = 0; turns_text = 0; first_todo = 0; modes = collections.Counter(); sysk = collections.Counter(); bash = collections.Counter(); compound = 0; nbash = 0
done_after_fail = 0; nextline = 0; toolres = 0; convs_next = 0; ureq_next = 0; descs = collections.Counter()
wlines = []; elines = []; pyw = 0; testlay = collections.Counter(); syslen = []
for line in f:
    d = json.loads(line); n += 1; fam = d.get('family', '?'); fam_n[fam] += 1
    ms = d['messages']; s = ms[0]['content'] if ms and ms[0]['role'] == 'system' else ''
    syslen.append(len(s))
    sysk['you-are-katana' if s.startswith('You are katana') else 'env-only' if s.startswith('# Environment') or s.startswith('# MCP') else 'other'] += 1
    sysk['has-tools-decl'] += '<tools>' in s
    modes[str(d.get('scn', {}).get('mode'))] += 1
    first = True; lastfail = False; hasnext = False
    for m in ms:
        if m['role'] == 'user' and '[katana: next' in m['content']: ureq_next += 1; hasnext = True
        if m['role'] == 'tool':
            toolres += 1
            c = m['content']
            if '[katana: next' in c: nextline += 1; hasnext = True
            if m.get('name') != 'TodoWrite': lastfail = c.startswith('error:') or bool(re.search(r'Exit code [1-9]', c)) or 'FAILED' in c[:400]
        if m['role'] == 'assistant' and m.get('train', True):
            tc = m.get('tool_calls') or []
            if tc:
                turns += 1; turns_text += bool(m.get('content', '').strip())
                for k, c in enumerate(tc):
                    nm = c['function']['name']; calls[nm] += 1; fam_calls[fam] += 1
                    a = c['function']['arguments']; a = a if isinstance(a, dict) else json.loads(a) if isinstance(a, str) else {}
                    if nm == 'TodoWrite':
                        fam_todo[fam] += 1
                        if first and k == 0: first_todo += 1
                        if 'done' in a and lastfail: done_after_fail += 1
                    if nm == 'Bash':
                        cmd = a.get('command', ''); nbash += 1
                        shape = re.sub(r'"[^"]*"|\'[^\']*\'', 'S', cmd); shape = re.sub(r'[\w./-]*[/.][\w./-]*', 'P', shape); shape = re.sub(r'\d+', 'N', shape)
                        bash[shape] += 1; compound += bool(re.search(r'&&|\|\||;|\|', cmd)); descs[a.get('description', '')] += 1
                    if nm == 'Write':
                        ct = a.get('content', ''); wlines.append(ct.count('\n') + 1); pyw += a.get('file_path', '').endswith('.py')
                    if nm == 'Edit': elines.append((a.get('new_string') or a.get('edits') or '').count('\n') + 1)
                first = False
    convs_next += hasnext
tot = sum(calls.values())
def med(x): x = sorted(x); return x[len(x) // 2] if x else 0
print('conversas', n, 'chamadas', tot)
print('sistema:', dict(sysk), 'modos scn:', dict(modes), 'tamanho mediano', med(syslen))
print('TodoWrite: %.1f%% das chamadas (%d); primeira chamada em %d conversas; done depois de falha %d' % (100.0 * calls['TodoWrite'] / max(tot, 1), calls['TodoWrite'], first_todo, done_after_fail))
print('falas com chamada: %d; com texto antes: %d (%.1f%%)' % (turns, turns_text, 100.0 * turns_text / max(turns, 1)))
print('Bash: %d comandos, %d formas; 5 mais comuns = %.0f%%; compostos %d (%.1f%%)' % (nbash, len(bash), 100.0 * sum(c for _, c in bash.most_common(5)) / max(nbash, 1), compound, 100.0 * compound / max(nbash, 1)))
print('descricoes mais comuns:', descs.most_common(6))
print('Write: %d, mediana %d linhas, .py %d; Edit: %d, mediana %d linhas' % (len(wlines), med(wlines), pyw, len(elines), med(elines)))
print('linha [katana: next: em %d de %d resultados (%.1f%%), em %d pedidos; conversas com alguma: %d (%.1f%%)' % (nextline, toolres, 100.0 * nextline / max(toolres, 1), ureq_next, convs_next, 100.0 * convs_next / max(n, 1)))
print('ferramentas:', calls.most_common(12))
print('TodoWrite por familia (parte das chamadas da familia):', sorted(((f, fam_todo[f], round(100.0 * fam_todo[f] / max(fam_calls[f], 1))) for f in fam_todo), key=lambda x: -x[1])[:25])
