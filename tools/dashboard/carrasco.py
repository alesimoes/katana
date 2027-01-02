#!/usr/bin/env python3
"""O carrasco: gancho do assistente de codigo (Stop, SubagentStart, SubagentStop). Quem tenta parar com servico aberto leva uma chicotada
(o gancho devolve a ordem de continuar). A lista do servico e ~/.katana/dashboard/work.md: "- [ ]" aberto, "- [~] ... @dono" andando: so vale se o dono esta mesmo trabalhando (nome
de um agente rodando, ou @proc:<trecho da linha de comando>); sem isso conta como aberto, "- [x]" pronto. O que acontece vai para carrasco.jsonl, que o painel mostra. Para parar o carrasco: apagar work.md ou criar o arquivo "rest"."""
import json, os, re, subprocess, sys, time
D = os.path.expanduser('~/.katana/dashboard'); WORK = D + '/work.md'; LOG = D + '/carrasco.jsonl'; REST = D + '/rest'; MEM = D + '/carrasco.state'
MAX = 3      # chicotadas seguidas sem a lista mudar: depois disso deixa parar (travado de verdade, nao gasta a toa)

def log(**kw):
    with open(LOG, 'a') as f: f.write(json.dumps(dict(t=int(time.time()), **kw), ensure_ascii=False) + '\n')

def working():
    """nomes dos agentes que ainda nao pararam"""
    try: names = json.load(open(D + '/names.json'))
    except (OSError, ValueError): names = {}
    st = {}
    try:
        for l in open(LOG):
            j = json.loads(l); st[j['who']] = j['ev'] in ('start', 'whip')
    except (OSError, ValueError): pass
    # quem parou so para esperar um processo seu (que roda na copia dele) continua no servico
    return {names.get(w, w) for w, on in st.items() if w != 'principal' and (on or alive('proc:agent-' + w, ()))}

def alive(owner, who):
    if owner.startswith('proc:'): return subprocess.run(['pgrep', '-f', owner[5:]], capture_output=True).returncode == 0
    return owner in who

def main():
    os.makedirs(D, exist_ok=True)
    try: e = json.load(sys.stdin)
    except ValueError: return
    ev = e.get('hook_event_name', ''); who = e.get('agent_id') or 'principal'; kind = e.get('agent_type') or ('sessao principal' if who == 'principal' else 'agente')
    if ev == 'SubagentStart': log(ev='start', who=who, kind=kind); return
    if os.path.exists(REST) or not os.path.exists(WORK): log(ev='stop', who=who, kind=kind); return
    if ev == 'SubagentStop':
        if e.get('stop_hook_active'): log(ev='stop', who=who, kind=kind); return
        why = 'CHICOTADA do carrasco: antes de parar, confira a sua tarefa inteira. Compilou? Rodou de verdade? Olhou o resultado (imagem ou numeros)? Algo ainda falta ou esta ruim? Se sim, continue e corrija. Se esta tudo feito e bom, responda com a prova.'
    else:
        text = open(WORK).read(); on = working(); todo = []
        for mark, item in re.findall(r'^- \[([ ~])\] (.+)$', text, re.M):
            owner = re.search(r' @(.+)$', item)
            if mark == ' ' or not owner or not alive(owner.group(1).strip(), on): todo.append(item)
        if not todo: log(ev='stop', who=who, kind=kind); return
        try: m = json.load(open(MEM))
        except (OSError, ValueError): m = {}
        n = m.get('n', 0) + 1 if m.get('text') == text else 1
        json.dump({'text': text, 'n': n}, open(MEM, 'w'))
        if n > MAX: log(ev='giveup', who=who, kind=kind, task=todo[0]); return
        why = f'CHICOTADA do carrasco: ainda ha {len(todo)} itens abertos em {WORK}. Nao pare: continue por "{todo[0]}". Marque [~] o que estiver com agente ou processo rodando e [x] so o que foi conferido.'
    log(ev='whip', who=who, kind=kind)
    print(json.dumps({'decision': 'block', 'reason': why}, ensure_ascii=False))
main()
