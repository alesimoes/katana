"""OAuth 2.1 authorization code with PKCE, client side. The caller does the HTTP request to the token endpoint (TLS verified)."""
import base64, hashlib, hmac, secrets
from urllib.parse import parse_qs, urlencode, urlsplit

def _b64(b): return base64.urlsafe_b64encode(b).rstrip(b"=").decode()
def challenge(verifier): return _b64(hashlib.sha256(verifier.encode()).digest())

def start(provider, client_id, redirect_uri, scope="openid"):
    """(address to open, pending). Keep pending in the browser session, delete it after one use."""
    pending = {"state": secrets.token_urlsafe(32), "nonce": secrets.token_urlsafe(32), "verifier": secrets.token_urlsafe(32), "issuer": provider["issuer"], "redirect_uri": redirect_uri}
    q = {"response_type": "code", "client_id": client_id, "redirect_uri": redirect_uri, "scope": scope, "state": pending["state"],
         "nonce": pending["nonce"], "code_challenge": challenge(pending["verifier"]), "code_challenge_method": "S256"}
    return provider["authorization_endpoint"] + "?" + urlencode(q), pending

def finish(provider, client_id, pending, callback_url):
    """Form to POST to provider['token_endpoint']. Then verify the ID token: signature, iss, aud, exp and nonce == pending['nonce']."""
    q = parse_qs(urlsplit(callback_url).query)
    if any(len(v) != 1 for v in q.values()): raise ValueError("repeated parameter")
    one = lambda k: q.get(k, [""])[0]
    if not pending or not hmac.compare_digest(one("state").encode(), pending["state"].encode()): raise ValueError("state does not match")
    if provider["issuer"] != pending["issuer"]: raise ValueError("another provider")
    if one("iss") != pending["issuer"] and (one("iss") or provider.get("authorization_response_iss_parameter_supported")): raise ValueError("response from another issuer")
    if one("error"): raise ValueError("authorization failed: " + one("error")[:80])
    if not one("code"): raise ValueError("no code")
    return {"grant_type": "authorization_code", "code": one("code"), "redirect_uri": pending["redirect_uri"], "client_id": client_id, "code_verifier": pending["verifier"]}
# --- tests ---
assert challenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk") == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"
P = {"issuer": "https://as", "authorization_endpoint": "https://as/a", "authorization_response_iss_parameter_supported": True}
url, pend = start(P, "app", "https://me/cb"); assert "code_challenge_method=S256" in url and pend["verifier"] not in url
cb = "https://me/cb?code=c1&state=" + pend["state"]
assert finish(P, "app", pend, cb + "&iss=https%3A%2F%2Fas")["code_verifier"] == pend["verifier"]
def fails(u):
    try: finish(P, "app", pend, u)
    except ValueError: return True
assert fails(cb) and fails(cb + "&iss=https%3A%2F%2Fevil") and fails("https://me/cb?code=c&state=x&iss=https%3A%2F%2Fas") and fails(cb + "&iss=https%3A%2F%2Fas&code=c2")
