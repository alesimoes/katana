import json, os, shutil

HERE = os.path.dirname(os.path.abspath(__file__))
CARD = """server: %s
domain: data
answers: fact, aggregate
sensitive: no
auto: schema, named
sends: terms
rate: 30/min, 500/day
timeout: 10s
cache: 10min
date: updated_at
entities: customers.name
query revenue_by_customer(customer, period):
  tool: run_named        args: {"name": "revenue_by_customer", "customer": $customer, "from": $period.start, "to": $period.end}
  returns: rows(customer, total, updated_at)
  about: faturamento, receita, revenue
query entities(column):
  tool: run_named        args: {"name": "customers"}
"""
SOURCES = {"sales-db": (15, 28), "ledger-db": (12, 27)}          # name: (what each month adds, day of the last update)


def setup(work):
    """two halves of a connector: the MCP server of the project and the card that says what it can answer (docs/uioe.md 3.8.5)"""
    base = os.path.join(work, ".katana")
    os.makedirs(os.path.join(base, "connectors"), exist_ok=True)
    servers = {}
    for name, (step, day) in SOURCES.items():
        with open(os.path.join(base, name + ".txt"), "w") as f:
            for m in range(1, 13):
                f.write("Tessera|2025-%02d|%d|2025-%02d-%02d\nHalden|2025-%02d|%d|2025-%02d-20\n" % (m, 300 + step * m, m, day, m, 90 + m, m))
        with open(os.path.join(base, "connectors", name + ".conn"), "w") as f:
            f.write(CARD % name)
        servers[name] = {"command": "python3", "args": [os.path.join(HERE, "server.py"), os.path.join(base, name + ".txt")]}
    with open(os.path.join(base, "mcp.json"), "w") as f:
        json.dump({"mcpServers": servers}, f, indent=2)
    return {}
