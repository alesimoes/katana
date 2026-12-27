"""Authorization in one place: roles, attribute rules and relations. Deny by default, deny wins, missing data denies."""
MISSING = object()

class Policy:
    def __init__(self, roles, grants, rules, relations, permits, tuples):
        self.roles, self.grants, self.rules = roles, grants, rules
        self.relations, self.permits, self.tuples = relations, permits, set(tuples)

    def _perms(self, role, seen):
        if role in seen: return set()
        seen.add(role); r = self.roles[role]
        return set(r["can"]).union(*(self._perms(p, seen) for p in r.get("from", [])))

    def related(self, obj, rel, user, path=()):
        if (obj, rel) in path or len(path) > 32: return False
        path += ((obj, rel),)
        for term in self.relations.get((obj.split(":")[0], rel), ["self"]):
            if term == "self":
                for o, r, s in self.tuples:
                    if (o, r) == (obj, rel) and (s == user or ("#" in s and self.related(*s.split("#"), user, path))): return True
            elif "." in term:                                    # parent.viewer: the viewer of my parent
                via, then = term.split(".")
                if any(self.related(s, then, user, path) for o, r, s in self.tuples if (o, r) == (obj, via) and "#" not in s): return True
            elif self.related(obj, term, user, path): return True
        return False

    def decide(self, user, action, obj, attrs):
        """attrs come from the server, never from the request. A rule is (effect, action, needs, test)."""
        def holds(rule):
            values = [attrs.get(n, MISSING) for n in rule[2]]
            if MISSING in values: return rule[0] == "deny"       # deny rule without its data: fail closed
            return bool(rule[3](*values))
        mine = [r for r in self.rules if r[1] == action]
        if any(r[0] == "deny" and holds(r) for r in mine): return False
        if any(r[0] == "allow" and holds(r) for r in mine): return True
        if any(action in self._perms(role, set()) for role in self.grants.get(user, [])): return True
        return any(a == action and self.related(obj, rel, user) for a, rel in self.permits)
# --- tests ---
p = Policy(
    roles={"viewer": {"can": ["doc.read"]}, "editor": {"can": ["doc.write"], "from": ["viewer"]}},
    grants={"user:ann": ["editor"]},
    rules=[("deny", "doc.write", ["locked"], lambda x: x), ("allow", "doc.approve", ["dept", "doc_dept", "level"], lambda a, b, n: a == b and n >= 3)],
    relations={("doc", "viewer"): ["self", "owner", "parent.viewer"]},
    permits=[("doc.read", "viewer")],
    tuples=[("doc:1", "owner", "user:bob"), ("doc:1", "parent", "folder:a"), ("folder:a", "viewer", "group:eng#member"), ("group:eng", "member", "user:dan"), ("group:eng", "member", "group:eng#member")])
assert p.decide("user:ann", "doc.read", "doc:9", {}) and p.decide("user:ann", "doc.write", "doc:9", {"locked": False})
assert not p.decide("user:ann", "doc.write", "doc:9", {"locked": True}) and not p.decide("user:ann", "doc.write", "doc:9", {})
assert p.decide("user:x", "doc.approve", "doc:1", {"dept": "f", "doc_dept": "f", "level": 3}) and not p.decide("user:x", "doc.approve", "doc:1", {"dept": "f", "level": 9})
assert p.decide("user:bob", "doc.read", "doc:1", {}) and p.decide("user:dan", "doc.read", "doc:1", {})
assert not p.decide("user:eve", "doc.read", "doc:1", {}) and not p.decide("user:bob", "doc.write", "doc:1", {"locked": False})
