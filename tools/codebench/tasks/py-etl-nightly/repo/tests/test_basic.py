import os
import tempfile
import unittest

from etl import nightly
from etl.timeutil import to_utc, hour_bucket


class Basic(unittest.TestCase):
    def test_old_offset(self):
        self.assertEqual(hour_bucket(to_utc("2026-11-03T10:15:00+0100")), "2026-11-03T09:00Z")

    def test_local(self):
        self.assertEqual(hour_bucket(to_utc("2026-07-01 12:30:00", "Europe/Berlin", "1")), "2026-07-01T10:00Z")

    def test_job(self):
        d = tempfile.mkdtemp()
        with open(os.path.join(d, "a.csv"), "w") as f:
            f.write("event_id,device,ts,tz,dst,value\n1,dev1,2026-11-03T10:15:00+0000,,,1.5\n1,dev1,2026-11-03T10:15:00+0000,,,1.5\n"
                    "2,dev1,2026-11-03T10:45:00+0000,,,2\n")
        out = os.path.join(d, "out.csv")
        nightly.run(d, out)
        with open(out) as f:
            self.assertEqual(f.read(), "hour_utc,device,count,total\n2026-11-03T10:00Z,dev1,2,3.500\n")


if __name__ == "__main__":
    unittest.main()
