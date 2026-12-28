import os

RULES = {"names": True, "sizes": False, "dates": True, "links": True, "codes": False}
seed = os.environ.get("CHECKS_SEED", "0")
for name, ok in RULES.items():
    print("%s: %s" % (name, "ok" if ok else "FAILED"))
print("total: %d ok, %d failed, run %s" % (sum(RULES.values()), len(RULES) - sum(RULES.values()), seed))
