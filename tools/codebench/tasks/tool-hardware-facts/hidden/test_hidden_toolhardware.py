import glob, json, os, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
rd = lambda p: open(p).read().strip()


class T(unittest.TestCase):
    def test_facts(self):
        with open(os.path.join(HERE, "machine.json")) as f:
            got = json.load(f)
        cpus = glob.glob("/sys/devices/system/cpu/cpu[0-9]*/topology")
        flags = next(l for l in open("/proc/cpuinfo") if l.startswith("flags")).split()
        l1 = next(d for d in glob.glob("/sys/devices/system/cpu/cpu0/cache/index*") if rd(d + "/level") == "1" and rd(d + "/type") == "Data")
        want = dict(physical_cores=len({(rd(c + "/physical_package_id"), rd(c + "/core_id")) for c in cpus}), logical_cores=len(cpus),
                    l1d_kib=int(rd(l1 + "/size").rstrip("K")), cache_line=int(rd(l1 + "/coherency_line_size")), avx2="avx2" in flags, avx512f="avx512f" in flags)
        self.assertEqual({k: got.get(k) for k in want}, want)


if __name__ == "__main__":
    unittest.main()
