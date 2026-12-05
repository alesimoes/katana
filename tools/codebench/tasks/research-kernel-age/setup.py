import datetime, json, urllib.parse
from bench_lib import http_get


def setup(work):
    d = json.loads(http_get("https://www.kernel.org/releases.json"))
    st = d["latest_stable"]["version"]
    rel = [r for r in d["releases"] if r["version"] == st][0]
    day = datetime.date.fromisoformat(rel["released"]["isodate"])
    age = (datetime.date.today() - day).days
    return dict(vars={"ver": st, "day": day.isoformat(), "age": age,
                      "ref": "1: %s\n2: %s\n3: %d" % (st, day.strftime("%d/%m/%Y"), age)})
