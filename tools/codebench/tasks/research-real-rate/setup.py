import datetime, json, urllib.parse
from bench_lib import http_get


def setup(work):
    s = float(json.loads(http_get("https://api.bcb.gov.br/dados/serie/bcdata.sgs.432/dados/ultimos/1?formato=json"))[-1]["valor"])
    i = float(json.loads(http_get("https://api.bcb.gov.br/dados/serie/bcdata.sgs.13522/dados/ultimos/1?formato=json"))[-1]["valor"])
    ref = "1: %.2f\n2: %.2f\n3: %.2f" % (s, i, s - i)
    return dict(vars={"selic": s, "ipca": i, "ref": ref})
