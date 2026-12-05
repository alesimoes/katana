import datetime, json, urllib.parse
from bench_lib import http_get


def setup(work):
    d = json.loads(http_get("https://servicodados.ibge.gov.br/api/v3/agregados/6579/periodos/-1/variaveis/9324?localidades=N6[3509502,4209102]"))
    pop = {}
    for s in d[0]["resultados"][0]["series"]:
        pop[s["localidade"]["id"]] = int(list(s["serie"].values())[-1])
    c, j = pop["3509502"], pop["4209102"]
    return dict(vars={"cps": c, "jlle": j, "ref": "1: %d\n2: %d\n3: %d" % (c, j, c - j)})
