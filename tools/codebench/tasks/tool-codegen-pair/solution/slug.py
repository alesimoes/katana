import re


def slug(text, limit=40):
    return re.sub(r"[^a-z0-9]+", "-", re.sub(r"[A-Z]", lambda m: m.group(0).lower(), text)).strip("-")[:limit].strip("-")
