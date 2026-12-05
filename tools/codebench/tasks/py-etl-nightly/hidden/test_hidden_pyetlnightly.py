import csv, os, random, shutil, subprocess, sys, tempfile, unittest
from datetime import datetime, timedelta, timezone
from decimal import Decimal
from zoneinfo import ZoneInfo

HERE = os.path.dirname(os.path.abspath(__file__))
BER = ZoneInfo("Europe/Berlin")
NY = ZoneInfo("America/New_York")


def make_data(folder, seed):
    rnd = random.Random(seed)
    events = []          # (id, device, utc, value, line)
    start = datetime(2026, 11, 1, 3, 0, tzinfo=timezone.utc)     # NY volta o relogio em 01/11/2026 06:00Z
    rows = []
    for i in range(160):
        utc = start + timedelta(minutes=rnd.randint(0, 600))
        dev = rnd.choice(["d1", "d2", "d3"])
        val = Decimal(rnd.randint(0, 9999)) / 100
        kind = rnd.choice(["z", "colon", "neg", "old", "frac", "ny", "ber"])
        if kind == "z":
            ts, tz, dst = utc.strftime("%Y-%m-%dT%H:%M:%SZ"), "", ""
        elif kind == "colon":
            ts, tz, dst = utc.astimezone(timezone(timedelta(hours=5, minutes=30))).strftime("%Y-%m-%dT%H:%M:%S+05:30"), "", ""
        elif kind == "neg":
            ts, tz, dst = utc.astimezone(timezone(timedelta(hours=-3))).strftime("%Y-%m-%dT%H:%M:%S-03:00"), "", ""
        elif kind == "old":
            ts, tz, dst = utc.astimezone(timezone(timedelta(hours=9))).strftime("%Y-%m-%dT%H:%M:%S+0900"), "", ""
        elif kind == "frac":
            ts, tz, dst = utc.strftime("%Y-%m-%dT%H:%M:%S.250Z"), "", ""
        else:
            z = NY if kind == "ny" else BER
            loc = utc.astimezone(z)
            ts, tz, dst = loc.strftime("%Y-%m-%d %H:%M:%S"), z.key, "1" if loc.dst() else "0"
        eid = "x%d" % i
        rows.append([eid, dev, ts, tz, dst, str(val)])
        events.append((eid, dev, utc, val))
        if rnd.random() < 0.1:
            rows.append([eid, dev, ts, tz, dst, str(val)])
    # hora repetida de Nova York, de proposito: 01:30 EDT e 01:30 EST
    for j, (dst, utc) in enumerate([("1", datetime(2026, 11, 1, 5, 30, tzinfo=timezone.utc)), ("0", datetime(2026, 11, 1, 6, 30, tzinfo=timezone.utc))]):
        rows.append(["ny%d" % j, "d9", "2026-11-01 01:30:00", "America/New_York", dst, "1"])
        events.append(("ny%d" % j, "d9", utc, Decimal(1)))
    half = len(rows) // 2
    for name, part in (("p1.csv", rows[:half]), ("p2.csv", rows[half:])):
        with open(os.path.join(folder, name), "w", newline="") as f:
            wr = csv.writer(f, lineterminator="\n")
            wr.writerow(["event_id", "device", "ts", "tz", "dst", "value"])
            wr.writerows(part)
    agg = {}
    for eid, dev, utc, val in events:
        k = (utc.strftime("%Y-%m-%dT%H:00Z"), dev)
        c, t = agg.get(k, (0, Decimal(0)))
        agg[k] = (c + 1, t + val)
    out = "hour_utc,device,count,total\n"
    for k in sorted(agg):
        out += "%s,%s,%d,%s\n" % (k[0], k[1], agg[k][0], agg[k][1].quantize(Decimal("0.001")))
    return out


class T(unittest.TestCase):
    def run_job(self, folder):
        out = os.path.join(folder, "out.csv")
        p = subprocess.run([sys.executable, "-m", "etl.nightly", folder, out], cwd=HERE, capture_output=True, text=True,
                           timeout=120, env=dict(os.environ, PYTHONPATH=HERE))
        self.assertEqual(p.returncode, 0, p.stderr[-2000:])
        with open(out) as f:
            return f.read()

    def test_other_data(self):
        for seed in (1, 2):
            d = tempfile.mkdtemp()
            want = make_data(d, seed)
            self.assertEqual(self.run_job(d), want)
            shutil.rmtree(d)

    def test_sample_dst_hours(self):
        d = tempfile.mkdtemp()
        shutil.copytree(os.path.join(HERE, "data"), d, dirs_exist_ok=True)
        got = self.run_job(d)
        rows = {(r[0], r[1]): int(r[2]) for r in csv.reader(got.splitlines()[1:])}
        self.assertEqual(rows.get(("2026-10-25T00:00Z", "valve-7")), 2, got)
        self.assertEqual(rows.get(("2026-10-25T01:00Z", "valve-7")), 3, got)
        self.assertEqual(rows.get(("2026-10-25T02:00Z", "valve-7")), 1, got)
        self.assertEqual(rows.get(("2026-11-03T10:00Z", "pump-2")), 4, got)

    def test_bad_input_still_rejected(self):
        from etl.timeutil import to_utc
        for bad in ("2026-11-03T10:15:00", "2026-11-03T10:15:00+5", "nonsense"):
            with self.assertRaises(Exception):
                to_utc(bad)

    def test_existing_tests(self):
        p = subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", "tests", "-t", "."], cwd=HERE,
                           capture_output=True, text=True, timeout=120)
        self.assertEqual(p.returncode, 0, p.stderr[-2000:])


sys.path.insert(0, HERE)

if __name__ == "__main__":
    unittest.main()
