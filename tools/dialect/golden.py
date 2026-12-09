# Gera as saidas esperadas dos testes do dialeto (katana dialecttest) com uma implementacao independente da
# linguagem de templates (jinja2), no mesmo ambiente que os templates de conversa usam: trim_blocks,
# lstrip_blocks, loopcontrols, tojson sem escape de HTML. So material de teste: o katana nao usa Python.
# Uso: python3 tools/dialect/golden.py MODELS_DIR   (grava tools/dialect/expected/<modelo>.<caso>.txt)
import json, os, struct, sys
import jinja2
import jinja2.ext
from jinja2.sandbox import ImmutableSandboxedEnvironment

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = {   # nome do teste -> arquivo dentro de models/
    'qwen36': 'Qwen3.6-35B-A3B-UD-Q4_K_M.gguf',
    'gemma4': 'gemma-4-26B-A4B-it-UD-Q4_K_M.gguf',
    'gemma4e2b': 'gemma4e2b.gguf',
    'glm47': 'GLM-4.7-Flash-Q4_K_M.gguf',
    'granite': 'granite/model.gguf',
    'qwen4': 'Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf',
    'smallthinker': 'smallthinker/SmallThinker-21B-A3B-Instruct-QAT.Q4_K_M.gguf',
}

class Generation(jinja2.ext.Extension):   # {% generation %} (mascara de treino): so o corpo importa
    tags = {'generation'}
    def parse(self, parser):
        next(parser.stream)
        return parser.parse_statements(['name:endgeneration'], drop_needle=True)

def gguf_meta(path, keys):
    out = {}
    f = open(path, 'rb')
    assert f.read(4) == b'GGUF'
    ver, nt, nkv = struct.unpack('<IQQ', f.read(20))
    SZ = {0: 1, 1: 1, 2: 2, 3: 2, 4: 4, 5: 4, 6: 4, 7: 1, 10: 8, 11: 8, 12: 8}
    FMT = {0: '<B', 1: '<b', 2: '<H', 3: '<h', 4: '<I', 5: '<i', 6: '<f', 7: '<B', 10: '<Q', 11: '<q', 12: '<d'}
    def rs():
        n, = struct.unpack('<Q', f.read(8)); return f.read(n)
    tokens = None
    for _ in range(nkv):
        k = rs().decode(); t, = struct.unpack('<I', f.read(4))
        if t == 8:
            v = rs()
            if k in keys: out[k] = v.decode()
        elif t == 9:
            et, n = struct.unpack('<IQ', f.read(12))
            if et == 8:
                arr = [rs() for _ in range(n)]
                if k == 'tokenizer.ggml.tokens': tokens = arr
            else: f.seek(SZ[et] * n, 1)
        else:
            v, = struct.unpack(FMT[t], f.read(SZ[t]))
            if k in keys: out[k] = v
    for k, idk in (('bos', 'tokenizer.ggml.bos_token_id'), ('eos', 'tokenizer.ggml.eos_token_id')):
        out[k] = tokens[out[idk]].decode() if tokens and idk in out else ''
    return out

def render(tmpl, bos, eos, case):
    env = ImmutableSandboxedEnvironment(trim_blocks=True, lstrip_blocks=True, extensions=['jinja2.ext.loopcontrols', Generation])
    def tojson(x, ensure_ascii=False, indent=None, separators=None, sort_keys=False):
        return json.dumps(x, ensure_ascii=ensure_ascii, indent=indent, separators=separators, sort_keys=sort_keys)
    def raise_exception(m): raise jinja2.exceptions.TemplateError(m)
    env.filters['tojson'] = tojson
    env.globals['raise_exception'] = raise_exception
    t = env.from_string(tmpl)
    kw = dict(case.get('vars', {}))
    return t.render(messages=case['messages'], tools=case.get('tools'), add_generation_prompt=case.get('add_generation_prompt', False),
                    bos_token=bos, eos_token=eos, **kw)

def main():
    models_dir = sys.argv[1]
    cases = json.load(open(os.path.join(HERE, 'cases.json')))
    os.makedirs(os.path.join(HERE, 'expected'), exist_ok=True)
    for name, rel in MODELS.items():
        path = os.path.join(models_dir, rel)
        if not os.path.exists(path): print('sem', path); continue
        m = gguf_meta(path, {'tokenizer.chat_template', 'tokenizer.ggml.bos_token_id', 'tokenizer.ggml.eos_token_id'})
        for cname, case in cases.items():
            try: txt = render(m['tokenizer.chat_template'], m['bos'], m['eos'], case)
            except Exception as e: txt = 'ERROR\n'
            open(os.path.join(HERE, 'expected', f'{name}.{cname}.txt'), 'w', newline='').write(txt)
        print('ok', name)

main()
