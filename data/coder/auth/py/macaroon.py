"""Macaroon: anyone holding the token can add restrictions, nobody can remove them. Send it as JSON or base64url."""
import hashlib, hmac

def _mac(key, msg): return hmac.new(key, msg.encode(), hashlib.sha256).digest()
def _root(key, ident): return _mac(hmac.new(b"macaroons-key-generator".ljust(32, b"\0"), key, hashlib.sha256).digest(), ident)

def mint(key, ident): return {"id": ident, "caveats": [], "sig": _root(key, ident)}
def restrict(m, caveat): return {"id": m["id"], "caveats": m["caveats"] + [caveat], "sig": _mac(m["sig"], caveat)}

def _met(caveat, ctx):
    try: name, op, value = caveat.split(" ", 2)
    except ValueError: return False
    have = ctx.get(name)
    if have is None: return False                                # unknown restriction: deny
    if op == "=": return str(have) == value
    if op == "in": return str(have) in value.split(",")
    if op == "<": return isinstance(have, (int, float)) and value.isdigit() and have < int(value)
    return False

def verify(m, key, ctx):
    sig = _root(key, m["id"])
    for c in m["caveats"]: sig = _mac(sig, c)
    return hmac.compare_digest(sig, m["sig"]) and all(_met(c, ctx) for c in m["caveats"])
# --- tests ---
K = b"this is our super secret key; only we should know it"
m = mint(K, "we used our secret key"); assert m["sig"].hex() == "e3d9e02908526c4c0039ae15114115d97fdd68bf2ba379b342aaf0f617d0552f"
m = restrict(m, "account = 3735928559"); assert m["sig"].hex() == "1efe4763f290dbce0c1d08477367e11f4eee456a64933cf662d79772dbb82128"
m = restrict(m, "time < 2000"); ok = {"account": 3735928559, "time": 1000}
assert verify(m, K, ok) and not verify(m, K, {**ok, "time": 2000}) and not verify(m, K, {"time": 1})
assert not verify({**m, "caveats": m["caveats"][:1]}, K, ok) and not verify(restrict(m, "strange ~ 1"), K, ok)
