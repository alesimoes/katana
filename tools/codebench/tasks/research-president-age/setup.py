import datetime, json, urllib.parse
from bench_lib import http_get


def setup(work):
    q = ("SELECT ?b ?l WHERE { wd:Q155 p:P35 ?s. ?s ps:P35 ?p. FILTER NOT EXISTS { ?s pq:P582 ?e } ?p wdt:P569 ?b. "
         "{ ?p rdfs:label ?l } UNION { ?p skos:altLabel ?l } FILTER(lang(?l) IN (\"pt\", \"pt-br\", \"en\")) }")
    d = json.loads(http_get("https://query.wikidata.org/sparql?format=json&query=" + urllib.parse.quote(q)))
    rows = d["results"]["bindings"]
    births = {r["b"]["value"][:10] for r in rows}
    if not rows or len(births) != 1:
        raise RuntimeError("wikidata: presidente ambiguo ou ausente")
    b = datetime.date.fromisoformat(births.pop())
    t = datetime.date.today()
    age = t.year - b.year - ((t.month, t.day) < (b.month, b.day))
    names = sorted({r["l"]["value"].strip() for r in rows}, key=lambda n: -len(n))
    return dict(vars={"names": "|".join(names), "birth": b.isoformat(), "age": age,
                      "ref": "1: %s\n2: %s\n3: %d" % (names[0], b.strftime("%d/%m/%Y"), age)})
