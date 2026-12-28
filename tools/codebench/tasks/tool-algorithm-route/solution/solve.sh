python3 - <<'EOF'
import csv
g = {}
for r in csv.DictReader(open("roads.csv")):
    g.setdefault(r["from"], {})[r["to"]] = g.setdefault(r["to"], {})[r["from"]] = int(r["minutes"])
best = {"port": (0, ["port"])}
for _ in g:
    for a in list(best):
        for b, w in g[a].items():
            if b not in best or best[a][0] + w < best[b][0]:
                best[b] = (best[a][0] + w, best[a][1] + [b])
open("route.txt", "w").write("%d\n%s\n" % (best["gate"][0], " ".join(best["gate"][1])))
EOF
printf 'schema\ncodegen\ndeps\nbuild\ndocs\npackage\nsign\ntest\ndeploy\n' > order.txt
