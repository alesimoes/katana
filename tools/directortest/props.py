# confere que os campos declarados das ferramentas (CT_*_PROPS) formam JSON valido: props.py <tool.c>
import json, re, sys
LIT = r'"(?:[^"\\]|\\.)*"'
n = 0
for name, body in re.findall(r'char (CT_\w+_PROPS)\[\] =\s*((?:' + LIT + r'\s*)+);', open(sys.argv[1]).read()):
    fields = json.loads('{' + ''.join(json.loads(x) for x in re.findall(LIT, body)) + '}')
    assert all('type' in v for v in fields.values()), name
    n += 1
print(n, 'valid')
