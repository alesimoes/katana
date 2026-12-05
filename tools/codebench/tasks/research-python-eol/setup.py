import datetime, json, urllib.parse
from bench_lib import http_get


def setup(work):
    t = datetime.date.today()
    d = json.loads(http_get("https://endoflife.date/api/python.json"))
    live = [(datetime.date.fromisoformat(x["eol"]), x["cycle"]) for x in d if isinstance(x["eol"], str) and datetime.date.fromisoformat(x["eol"]) >= t]
    eol, cyc = min(live)
    left = (eol - t).days
    return dict(vars={"cyc": cyc, "eol": eol.isoformat(), "left": left, "ref": "1: %s\n2: %s\n3: %d" % (cyc, eol.strftime("%d/%m/%Y"), left)})
