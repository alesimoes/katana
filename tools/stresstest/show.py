#!/usr/bin/env python3
# Mostra um resumo de cada resultado: tempo, check, ferramentas chamadas e a resposta final.
# Uso: show.py OUTDIR LABEL [ids...]
import json, os, re, sys
d, label = sys.argv[1], sys.argv[2]
ids = sys.argv[3:]
for f in sorted(os.listdir(d)):
    if not f.startswith(label + '-') or not f.endswith('.json'): continue
    r = json.load(open(os.path.join(d, f)))
    if ids and r['id'] not in ids: continue
    tools = [l for l in r['stderr'].splitlines() if l.startswith('[ferramenta') or 'erro' in l.lower() or 'katana:' in l]
    print(f"=== {r['id']} rc={r['rc']} timeout={r['timed_out']} {r['seconds']}s check={r['check'] and r['check']['rc']}")
    if r['check'] and r['check']['rc']: print('  check-out:', r['check']['out'][-300:].replace('\n', ' | '))
    for l in tools[:14]: print('  ', l[:220])
    print('  ANSWER:', r['stdout'].strip()[-900:].replace('\n', '\n    '))
