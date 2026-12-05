import datetime, json, urllib.parse
from bench_lib import http_get


def strongest():
    d = json.loads(http_get("https://earthquake.usgs.gov/earthquakes/feed/v1.0/summary/2.5_day.geojson"))
    f = max(d["features"], key=lambda x: x["properties"]["mag"] or 0)["properties"]
    return float(f["mag"]), f["place"] or ""


def setup(work):
    m, p = strongest()
    return dict(vars={"mag": m, "place": p, "ref": "1: %.1f\n2: %s" % (m, p)})
