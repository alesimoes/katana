import datetime, json, urllib.parse
from bench_lib import http_get


def temp(lat, lon):
    d = json.loads(http_get("https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s&current=temperature_2m" % (lat, lon)))
    return float(d["current"]["temperature_2m"])


def setup(work):
    c, s = temp(-25.43, -49.27), temp(-12.97, -38.50)
    return dict(vars={"cwb": c, "ssa": s, "ref": "1: %.1f\n2: %.1f\n3: %.1f" % (c, s, s - c)})
