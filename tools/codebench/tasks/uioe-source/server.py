import json, sys
# small MCP server over stdio: a read-only sales database, answered from a text file (customer|month|total|updated)
ROWS = [l.strip().split('|') for l in open(sys.argv[1], encoding='utf-8') if l.strip()]
PROPS = {k: {'type': 'string'} for k in ('name', 'customer', 'from', 'to')}
TOOLS = [{'name': 'run_named', 'description': 'Run a named query: customers, revenue_by_customer(customer, from, to), orders_by_period(from, to)', 'inputSchema': {'type': 'object', 'properties': PROPS, 'required': ['name']}, 'annotations': {'readOnlyHint': True}}]
def run(a):
    q = a.get('name')
    if q == 'customers':
        return sorted({r[0] for r in ROWS})
    hit = [r for r in ROWS if a.get('from', '')[:7] <= r[1] <= a.get('to', '')[:7] and (q != 'revenue_by_customer' or r[0] == a.get('customer'))]
    if not hit:
        return []
    if q == 'revenue_by_customer':
        return [{'customer': a.get('customer'), 'total': sum(int(r[2]) for r in hit), 'updated_at': max(r[3] for r in hit)}]
    return {'rows': [{'orders': len(hit)}]}
for line in sys.stdin:
    if not line.strip():
        continue
    m = json.loads(line)
    if 'id' not in m:
        continue
    meth, p = m.get('method'), m.get('params') or {}
    if meth == 'initialize':
        r = {'protocolVersion': p.get('protocolVersion', '2024-11-05'), 'capabilities': {'tools': {}}, 'serverInfo': {'name': 'sales', 'version': '1'}}
    elif meth == 'tools/list':
        r = {'tools': TOOLS}
    elif meth == 'tools/call':
        r = {'content': [{'type': 'text', 'text': json.dumps(run(p.get('arguments') or {}))}]}
    else:
        r = {}
    print(json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'result': r}), flush=True)
