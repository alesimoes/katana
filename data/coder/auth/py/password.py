"""Password storage with scrypt (standard library). Record: $scrypt$ln=17,r=8,p=1$salt$hash (PHC format)."""
import base64, hashlib, hmac, os

LN, R, P = 17, 8, 1                                  # 128 MiB; keep in step with OWASP

def _b64(b): return base64.b64encode(b).rstrip(b"=").decode()
def _unb64(s): return base64.b64decode(s + "=" * (-len(s) % 4), validate=True)

def _run(password, salt, ln, r, p):
    return hashlib.scrypt(password.encode(), salt=salt, n=1 << ln, r=r, p=p, maxmem=256 << 20, dklen=32)

def hash_password(password):
    salt = os.urandom(16)
    return f"$scrypt$ln={LN},r={R},p={P}${_b64(salt)}${_b64(_run(password, salt, LN, R, P))}"

_DUMMY = "$scrypt$ln=17,r=8,p=1$" + "A" * 22 + "$" + "A" * 43

def verify_password(record, password):
    """(ok, needs_rehash). Pass record=None for an unknown user: same work, always False."""
    try:
        _, kind, params, salt, digest = (record or _DUMMY).split("$")
        v = {k: int(n) for k, n in (x.split("=") for x in params.split(","))}
        if kind != "scrypt" or not 10 <= v["ln"] <= 18 or not 1 <= v["r"] <= 16 or not 1 <= v["p"] <= 4:
            return False, False
        ok = hmac.compare_digest(_run(password, _unb64(salt), v["ln"], v["r"], v["p"]), _unb64(digest))
    except (ValueError, KeyError):
        return False, False
    ok = ok and record is not None
    return ok, ok and v["ln"] < LN
# --- tests ---
h = hash_password("correct horse battery")
assert verify_password(h, "correct horse battery") == (True, False)
assert verify_password(h, "wrong") == (False, False)
assert verify_password(None, "x") == (False, False)
assert verify_password("5f4dcc3b5aa765d61d8327deb882cf99", "password") == (False, False)
assert h != hash_password("correct horse battery")
