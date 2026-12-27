"""API keys (stored hashed) and signed webhooks."""
import hashlib, hmac, secrets, time

def new_key(prefix="app"):
    """(key shown once, id and hash to store). The prefix lets secret scanners recognise a leaked key."""
    kid, secret = secrets.token_hex(6), secrets.token_urlsafe(32)
    key = f"{prefix}_{kid}_{secret}"
    return key, kid, hashlib.sha256(key.encode()).hexdigest()

def find_key(table, key, scope, now=None):
    """table: kid -> {hash, scopes, expires}. 256 random bits need no slow hash."""
    parts = key.split("_", 2)
    row = table.get(parts[1]) if len(parts) == 3 else None
    good = hmac.compare_digest(hashlib.sha256(key.encode()).hexdigest(), row["hash"] if row else "0" * 64)
    return row if row and good and scope in row["scopes"] and (now or time.time()) < row["expires"] else None

def sign_webhook(secret, raw, ts): return hmac.new(secret, str(ts).encode() + b"." + raw, "sha256").hexdigest()

def check_webhook(secret, raw, ts, signature, now=None, max_age=300):
    """raw: the bytes received, before any JSON parsing. Also store the event id to refuse a repeat."""
    if not (str(ts).isascii() and str(ts).isdigit()) or abs((now or time.time()) - int(ts)) > max_age: return False
    return hmac.compare_digest(sign_webhook(secret, raw, ts).encode(), signature.encode())
# --- tests ---
key, kid, h = new_key(); T = {kid: {"hash": h, "scopes": ["read"], "expires": 100}}
assert find_key(T, key, "read", 50) and not find_key(T, key, "write", 50) and not find_key(T, key, "read", 100)
assert not find_key(T, key[:-1] + "!", "read", 50) and not find_key(T, "junk", "read", 50)
sig = sign_webhook(b"s", b"{}", 1000)
assert check_webhook(b"s", b"{}", "1000", sig, 1100) and not check_webhook(b"s", b"{} ", "1000", sig, 1100)
assert not check_webhook(b"s", b"{}", "1000", sig, 2000) and not check_webhook(b"s", b"{}", "x", sig, 1100)
