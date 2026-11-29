#!/usr/bin/env python3
# Roda as tarefas de tasks.py no agente headless do katana (CPU), uma pasta de trabalho por modelo.
# Uso: run.py MODELO.gguf LABEL OUTDIR [ids...]   (env TIMEOUT=segundos por tarefa)
import os, sys, json, shutil, subprocess, time, signal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tasks import TASKS

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
model, label, outdir = sys.argv[1], sys.argv[2], sys.argv[3]
only = set(sys.argv[4:])
timeout = int(os.environ.get('TIMEOUT', '1500'))
# a pasta de trabalho fica longe dos resultados: a pasta-mae aparece no prompt e, se mudar a cada tarefa,
# o bloco de ambiente do prefixo nunca e reaproveitado do disco
work = os.path.join(os.environ.get('WORKROOT', os.path.join(outdir, 'work')), label)
os.makedirs(outdir, exist_ok=True)
env = dict(os.environ, KATANA_CPU='1', KATANA_BACKEND='cpu')
env.pop('KATANA_GPU', None)

def reset(d):
    # mantem a pasta (o prefixo do sistema e guardado por pasta), apaga o conteudo
    os.makedirs(d, exist_ok=True)
    for n in os.listdir(d):
        if n.startswith('.katana'): continue
        p = os.path.join(d, n)
        shutil.rmtree(p) if os.path.isdir(p) and not os.path.islink(p) else os.remove(p)

for t in TASKS:
    if only and t['id'] not in only: continue
    res_path = os.path.join(outdir, f"{label}-{t['id']}.json")
    if os.path.exists(res_path) and not only: continue
    cwd = REPO if t.get('repo') else work
    if not t.get('repo'):
        reset(work)
        for name, body in t.get('files', {}).items():
            p = os.path.join(work, name); os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'w').write(body)
    cmd = [os.path.join(REPO, 'katana'), '--model', model, '--no-session', '--max-turns', '16',
           '--cwd', cwd, '-p', t['prompt']]
    t0 = time.time()
    fo = open(os.path.join(outdir, 'live.out'), 'w'); fe = open(os.path.join(outdir, 'live.err'), 'w')
    p = subprocess.Popen(cmd, cwd=cwd, env=env, stdout=fo, stderr=fe,
                         stdin=subprocess.DEVNULL, start_new_session=True)
    # o relogio da tarefa comeca quando o prefixo de sistema esta pronto: o aquecimento (lento na CPU e refeito
    # quando a pasta muda) nao deve contar contra o modelo
    timed_out = False; t_ready = None; warm_s = None
    while p.poll() is None:
        time.sleep(2)
        if t_ready is None:
            try: e = open(os.path.join(outdir, 'live.err'), errors='replace').read()
            except OSError: e = ''
            if '[prefixo do cache' in e or '[entrada:' in e: t_ready = time.time(); warm_s = round(t_ready - t0)
        lim = (t_ready + timeout) if t_ready else (t0 + 3 * timeout)
        if time.time() > lim:
            os.killpg(p.pid, signal.SIGKILL); p.wait(); timed_out = True
    fo.close(); fe.close()
    out = open(os.path.join(outdir, 'live.out'), errors='replace').read()
    err = open(os.path.join(outdir, 'live.err'), errors='replace').read()
    secs = time.time() - t0
    chk = None
    if t.get('check') and not t.get('repo'):
        c = subprocess.run(['bash', '-c', t['check']], cwd=work, capture_output=True, text=True, timeout=120)
        chk = dict(rc=c.returncode, out=(c.stdout + c.stderr)[-1500:])
    listing = None if t.get('repo') else sorted(
        os.path.relpath(os.path.join(r, f), work) for r, _, fs in os.walk(work) for f in fs if '.katana' not in r)
    rec = dict(id=t['id'], label=label, rc=p.returncode, timed_out=timed_out, seconds=round(secs), warm_s=warm_s,
               stdout=out[-20000:], stderr=err[-20000:], check=chk, files=listing)
    json.dump(rec, open(res_path, 'w'), indent=1)
    print(f"{label} {t['id']} rc={p.returncode} to={timed_out} {secs:.0f}s check={chk and chk['rc']}", flush=True)
    if t.get('repo'):
        subprocess.run(['git', 'status', '--short'], cwd=REPO)
