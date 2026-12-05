import datetime, json, urllib.parse
from bench_lib import http_get


def latest(prod):
    d = json.loads(http_get("https://endoflife.date/api/%s.json" % prod))
    top = d[0]
    return top["latest"], datetime.date.fromisoformat(top["latestReleaseDate"])


def setup(work):
    pv, pd = latest("python")
    gv, gd = latest("go")
    who = "mesmo dia" if pd == gd else ("Python" if pd > gd else "Go")
    days = abs((pd - gd).days)
    return dict(vars={"pv": pv, "gv": gv, "who": who, "days": days, "ref": "1: %s\n2: %s\n3: %s\n4: %d" % (pv, gv, who, days)})
