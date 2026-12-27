"""Opaque server sessions. Replace the dict by a table; keep the shape: only the hash of the id is stored."""
import hashlib, hmac, os, secrets, time

IDLE, ABSOLUTE = 30 * 60, 12 * 3600

class Sessions:
    def __init__(self): self.rows, self.key = {}, os.urandom(32)
    @staticmethod
    def _h(sid): return hashlib.sha256(sid.encode()).digest()

    def create(self, user, now=None):
        now, sid = now or time.time(), secrets.token_urlsafe(32)
        self.rows[self._h(sid)] = {"user": user, "created": now, "seen": now}
        return sid

    def get(self, sid, now=None):
        now, h = now or time.time(), self._h(sid or "")
        row = self.rows.get(h)
        if not row: return None
        if now - row["seen"] >= IDLE or now - row["created"] >= ABSOLUTE:
            del self.rows[h]; return None
        row["seen"] = now
        return row

    def rotate(self, sid, now=None):
        """Call at login, second factor and privilege change: stops session fixation."""
        if not self.get(sid, now): return None
        new = secrets.token_urlsafe(32)
        self.rows[self._h(new)] = self.rows.pop(self._h(sid))
        return new

    def drop(self, sid): self.rows.pop(self._h(sid), None)
    def drop_user(self, user): self.rows = {k: v for k, v in self.rows.items() if v["user"] != user}
    def csrf(self, sid): return hmac.new(self.key, sid.encode(), "sha256").hexdigest()
    def csrf_ok(self, sid, got): return hmac.compare_digest(self.csrf(sid).encode(), (got or "").encode())

def cookie(sid): return f"__Host-sid={sid}; Path=/; Secure; HttpOnly; SameSite=Lax; Max-Age={ABSOLUTE}"
# --- tests ---
s = Sessions(); a = s.create("ann", 1000)
assert s.get(a, 1001)["user"] == "ann" and s.get("x", 1001) is None and s.get(None, 1001) is None
b = s.rotate(a, 1002); assert s.get(a, 1003) is None and s.get(b, 1003)
assert s.csrf_ok(b, s.csrf(b)) and not s.csrf_ok(a, s.csrf(b)) and not s.csrf_ok(b, None)
assert s.get(b, 1003 + IDLE) is None
c = s.create("ann", 1); s.drop_user("ann"); assert s.get(c, 2) is None
assert a not in str(s.rows)
