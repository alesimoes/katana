"""TOTP (RFC 6238). Store last_step per user and limit attempts: the function alone does not stop guessing."""
import base64, hashlib, hmac, os, struct, time
from urllib.parse import quote

def new_secret(): return os.urandom(20)

def hotp(key, counter, digits=6, algo=hashlib.sha1):
    h = hmac.new(key, struct.pack(">Q", counter), algo).digest()
    o = h[-1] & 15
    return str((int.from_bytes(h[o:o + 4], "big") & 0x7FFFFFFF) % 10 ** digits).zfill(digits)

def check(key, code, last_step, now=None, period=30, window=1, digits=6, algo=hashlib.sha1):
    """Accepted step (store it as last_step) or None. The same code is never accepted twice."""
    step, hit = int((time.time() if now is None else now) // period), None
    if not (isinstance(code, str) and code.isascii()): return None
    for s in range(max(0, step - window), step + window + 1):
        if hmac.compare_digest(hotp(key, s, digits, algo), code) and s > last_step: hit = s
    return hit

def uri(key, issuer, account):
    return f"otpauth://totp/{quote(issuer)}:{quote(account)}?secret={base64.b32encode(key).decode().rstrip('=')}&issuer={quote(issuer)}"
# --- tests ---
K = b"12345678901234567890"
assert [hotp(K, i) for i in range(3)] == ["755224", "287082", "359152"]
assert check(K, "94287082", -1, now=59, digits=8) == 1
assert check(K, "94287082", 1, now=59, digits=8) is None
assert check(K, "94287082", -1, now=200, digits=8) is None
assert "secret=GEZDGNBV" in uri(K, "My App", "ann@x.org")
