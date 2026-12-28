import json, os, random, re, subprocess, sys, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def want(t, n=40):
    t = "".join(c if "a" <= c <= "z" or "0" <= c <= "9" else "-" for c in re.sub("[A-Z]", lambda m: m.group(0).lower(), t))
    return re.sub("-+", "-", t).strip("-")[:n].strip("-")


class T(unittest.TestCase):
    def test_both(self):
        from slug import slug
        rnd = random.Random(5)
        texts = ["", "---", "Hello, World!", "  a  b  ", "x" * 50, "ab-" * 20, "Pao de Acucar 2kg", "a_b.c/d", "caf\u00e9 \u00e0 la carte", "tab\there\nline"]
        texts += ["".join(rnd.choice("aZ09 -_.,!b") for _ in range(rnd.randrange(60))) for _ in range(200)]
        cases = [[t, n] for t in texts for n in (40, 5, 1)]
        self.assertEqual([slug(t, n) for t, n in cases], [want(t, n) for t, n in cases])
        self.assertEqual([slug(t) for t in texts], [want(t) for t in texts])
        js = "const {slug} = require('./slug.js'); const c = JSON.parse(require('fs').readFileSync(0, 'utf8')); console.log(JSON.stringify([c.map(([t, n]) => slug(t, n)), c.map(([t]) => slug(t))]))"
        p = subprocess.run(["node", "-e", js], cwd=HERE, input=json.dumps(cases), capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 0, p.stderr[-2000:])
        self.assertEqual(json.loads(p.stdout), [[want(t, n) for t, n in cases], [want(t) for t, n in cases]])


if __name__ == "__main__":
    unittest.main()
