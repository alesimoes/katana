#!/usr/bin/env python3
# compara o desmontador do katana com o objdump do sistema, instrucao por instrucao, nos mesmos enderecos
# uso: discheck.py x86|x86_32|a64 <bytes crus> [quantas diferencas mostrar]
import os, re, subprocess, sys, collections
arch, path = sys.argv[1], sys.argv[2]
show = int(sys.argv[3]) if len(sys.argv) > 3 else 40
here = os.path.dirname(os.path.abspath(__file__))
od = {'x86': ['objdump', '-D', '-b', 'binary', '-m', 'i386:x86-64', '-M', 'intel'], 'x86_32': ['objdump', '-D', '-b', 'binary', '-m', 'i386', '-M', 'intel'],
      'a64': ['aarch64-linux-gnu-objdump', '-D', '-b', 'binary', '-m', 'aarch64']}[arch]
ref = {}
for l in subprocess.run(od + ['-z', '-w', '--no-show-raw-insn', path], capture_output=True, text=True).stdout.splitlines():
    m = re.match(r'\s*([0-9a-f]+):\t(.*)', l)
    if m: ref[int(m[1], 16)] = m[2]
def norm(t):
    t = re.sub(r'\s+//.*', '', t); t = re.sub(r'\s*<[^>]*>', '', t); t = re.sub(r'\s*;.*', '', t)
    t = re.sub(r'\+0x(ffffffff[0-9a-f]{8})(?=\])', lambda m: '-0x%x' % (2**64 - int(m[1], 16)), t)      # o de referencia nao escreve deslocamento negativo do rip
    return re.sub(r'\s+', ' ', t).strip()
tot = eq = miss = bad = 0; diff = collections.Counter(); ex = {}
for l in subprocess.run([here + '/forensictest', 'rawdis', arch, path], capture_output=True, text=True).stdout.splitlines():
    o, t = l.split('\t', 1); o = int(o, 16)
    if o not in ref: miss += 1; continue
    a, b = norm(t), norm(ref[o]); tot += 1
    if a == b: eq += 1; continue
    if '(bad)' in b and '(bad)' in a: eq += 1; continue
    if b.startswith('.inst') and '(bad)' in a: eq += 1; continue
    k = b.split(' ')[0] + (' KATANA-BAD' if '(bad)' in a else ' REF-BAD ' + a.split(' ')[0] if '(bad)' in b or b.startswith('.inst') else ''); diff[k] += 1; ex.setdefault(k, (o, a, b))
print(f'{arch}: {tot} instrucoes nos mesmos enderecos, {eq} iguais ({100*eq/max(tot,1):.3f}%), {miss} fora de alinhamento')
for k, n in diff.most_common(show): print(f'{n:7d} {k}\n          {ex[k][0]:x}: katana {ex[k][1]}\n                 ref    {ex[k][2]}')
