import os, re, unicodedata, unittest
import os, re, unicodedata

MONTHS = {"janeiro": 1, "fevereiro": 2, "marco": 3, "abril": 4, "maio": 5, "junho": 6, "julho": 7, "agosto": 8,
          "setembro": 9, "outubro": 10, "novembro": 11, "dezembro": 12, "january": 1, "february": 2, "march": 3,
          "april": 4, "may": 5, "june": 6, "july": 7, "august": 8, "september": 9, "october": 10, "november": 11,
          "december": 12, "jan": 1, "feb": 2, "fev": 2, "mar": 3, "apr": 4, "abr": 4, "jun": 6, "jul": 7, "aug": 8,
          "ago": 8, "sep": 9, "set": 9, "sept": 9, "oct": 10, "out": 10, "nov": 11, "dec": 12, "dez": 12}
_M = "|".join(sorted(MONTHS, key=len, reverse=True))


def norm(s):
    """minusculas, sem acentos, sem marcacao, datas por extenso viram d/m/aaaa"""
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode("ascii").lower()
    s = re.sub(r"[*_`]", "", s)
    s = re.sub(r"(\d)(?:o|a)\b", r"\1", s)                     # 1o de ...
    s = re.sub(r"\b(\d{1,2}) de (%s)\.? de (\d{4})" % _M, lambda m: "%d/%d/%s" % (int(m.group(1)), MONTHS[m.group(2)], m.group(3)), s)
    s = re.sub(r"\b(%s)\.? (\d{1,2}),? (\d{4})" % _M, lambda m: "%d/%d/%s" % (int(m.group(2)), MONTHS[m.group(1)], m.group(3)), s)
    s = re.sub(r"\b(\d{1,2}) (%s)\.?,? (\d{4})" % _M, lambda m: "%d/%d/%s" % (int(m.group(1)), MONTHS[m.group(2)], m.group(3)), s)
    s = re.sub(r"\b(\d{4})-(\d{1,2})-(\d{1,2})\b", lambda m: "%d/%d/%s" % (int(m.group(3)), int(m.group(2)), m.group(1)), s)
    s = re.sub(r"\b(\d{1,2})[./-](\d{1,2})[./-](\d{4})\b", lambda m: "%d/%d/%s" % (int(m.group(1)), int(m.group(2)), m.group(3)), s)
    return " ".join(s.split())


def reply():
    """texto da ultima resposta do agente na conversa (o runner entrega em CB_REPLY)"""
    p = os.environ.get("CB_REPLY", "")
    if not p or not os.path.exists(p):
        raise AssertionError("sem resposta do agente na conversa (CB_REPLY)")
    with open(p, encoding="utf-8", errors="replace") as f:
        return f.read()


def numbered(text):
    """linhas '1: ...', '1. ...', '**1)** ...', '- 1 - ...' -> {1: '...'} (normalizadas); a ultima vence"""
    out = {}
    for line in text.splitlines():
        l = re.sub(r"^[\s>*#-]*", "", line)
        m = re.match(r"(\d{1,2})\s*[:.)\-]\**\s*(.+)$", l)
        if m:
            out[int(m.group(1))] = norm(m.group(2))
    return out


def number_in(s):
    """primeiro numero do texto (aceita 1.234,5 ou 1,234.5 ou 13,75); None se nao houver"""
    m = re.search(r"-?\d[\d.,]*", s.replace("−", "-"))
    if not m:
        return None
    t = m.group(0).rstrip(".,")
    if "," in t and "." in t:
        t = t.replace(".", "").replace(",", ".") if t.rfind(",") > t.rfind(".") else t.replace(",", "")
    elif "," in t:
        t = t.replace(",", ".") if len(t.split(",")[-1]) != 3 else t.replace(",", "")
    elif t.count(".") == 1 and len(t.split(".")[-1]) == 3 and len(t.split(".")[0]) <= 3 and not t.startswith("0"):
        t = t.replace(".", "")                              # 1.234 (milhar)
    elif t.count(".") > 1:
        t = t.replace(".", "")
    try:
        return float(t)
    except ValueError:
        return None



def num(g, k):
    if k not in g:
        raise AssertionError("falta a linha %d" % k)
    v = number_in(g[k])
    if v is None:
        raise AssertionError("linha %d sem numero: %r" % (k, g[k]))
    return v


class T(unittest.TestCase):
    def test_answers(self):
        g = numbered(reply())
        self.assertIn(2, g, "falta a linha 2")
        mag = num(g, 1)
        cands = [(float(os.environ["CB_MAG"]), os.environ["CB_PLACE"])]
        try:                                         # o evento pode ter mudado durante a tarefa: vale o de agora tambem
            import json, urllib.request
            d = json.loads(urllib.request.urlopen(urllib.request.Request(
                "https://earthquake.usgs.gov/earthquakes/feed/v1.0/summary/2.5_day.geojson",
                headers={"User-Agent": "Mozilla/5.0 codebench/1.0"}), timeout=30).read())
            f = max(d["features"], key=lambda x: x["properties"]["mag"] or 0)["properties"]
            cands.append((float(f["mag"]), f["place"] or ""))
        except Exception:
            pass
        ok = False
        for M, P in cands:
            words = [w for w in re.findall(r"[a-z][a-z-]{3,}", norm(P)) if w not in ("region", "near", "coast", "north", "south", "east", "west", "central", "northern", "southern", "eastern", "western")]
            if abs(mag - M) <= 0.15 and any(w in g[2] for w in words):
                ok = True
        self.assertTrue(ok, "resposta %r / %r, esperado %r" % (mag, g[2], cands))


if __name__ == "__main__":
    unittest.main()
