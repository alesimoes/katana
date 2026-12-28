python3 - <<'EOF'
import hashlib, hmac
out = [n for a, n, h in (l.split() for l in open("MANIFEST")) if hashlib.new(a.replace("-", "_"), open(n, "rb").read()).hexdigest() != h]
open("altered.txt", "w").write("\n".join(sorted(out)) + "\n")
open("MANIFEST.mac", "w").write(hmac.new(bytes.fromhex(open("mac.key").read().strip()), open("MANIFEST", "rb").read(), hashlib.sha256).hexdigest() + "\n")
EOF
