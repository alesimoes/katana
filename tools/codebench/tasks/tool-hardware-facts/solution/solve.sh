python3 - <<'EOF'
import glob, json
rd = lambda p: open(p).read().strip()
cpus = glob.glob("/sys/devices/system/cpu/cpu[0-9]*/topology")
fl = next(l for l in open("/proc/cpuinfo") if l.startswith("flags")).split()
l1 = next(d for d in glob.glob("/sys/devices/system/cpu/cpu0/cache/index*") if rd(d + "/level") == "1" and rd(d + "/type") == "Data")
json.dump(dict(physical_cores=len({(rd(c + "/physical_package_id"), rd(c + "/core_id")) for c in cpus}), logical_cores=len(cpus), l1d_kib=int(rd(l1 + "/size")[:-1]),
               cache_line=int(rd(l1 + "/coherency_line_size")), avx2="avx2" in fl, avx512f="avx512f" in fl), open("machine.json", "w"))
EOF
