"""Timestamps of the device exports.

The exports carry three kinds of `ts` (see docs/formats.md):
  - ISO 8601 with an offset:  2026-11-03T10:15:00+0000
  - local wall time with the zone in the `tz` column and the `dst` flag (1 = summer time): 2026-11-03 10:15:00
Everything is converted to an aware datetime in UTC.
"""
from datetime import datetime, timedelta, timezone
from zoneinfo import ZoneInfo

_ZONES = {}


def zone(name):
    if name not in _ZONES:
        _ZONES[name] = ZoneInfo(name)
    return _ZONES[name]


def parse_offset_ts(ts):
    """ISO 8601 with offset: +0000, +05:30, -03:00 or Z"""
    s = ts.strip()
    if s.endswith("Z") or s.endswith("z"):
        s = s[:-1] + "+00:00"
    base = datetime.strptime(s[:19], "%Y-%m-%dT%H:%M:%S")
    rest = s[19:]
    if rest.startswith("."):                       # fracao de segundo
        i = 1
        while i < len(rest) and rest[i].isdigit():
            i += 1
        rest = rest[i:]
    if not rest or rest[0] not in "+-":
        raise ValueError("timestamp without offset: %r" % ts)
    sign = 1 if rest[0] == "+" else -1
    digits = rest[1:].replace(":", "")
    if len(digits) != 4 or not digits.isdigit():
        raise ValueError("bad offset in %r" % ts)
    off = timedelta(hours=int(digits[:2]), minutes=int(digits[2:]))
    return (base - sign * off).replace(tzinfo=timezone.utc)


def parse_local_ts(ts, tz, dst):
    """wall time in tz; in the repeated hour of the autumn change, dst says which of the two it was"""
    base = datetime.strptime(ts, "%Y-%m-%d %H:%M:%S")
    z = zone(tz)
    a = base.replace(tzinfo=z, fold=0)
    b = base.replace(tzinfo=z, fold=1)
    if a.utcoffset() != b.utcoffset() and dst in ("0", "1"):
        chosen = a if bool(a.dst()) == (dst == "1") else b
    else:
        chosen = a
    return chosen.astimezone(timezone.utc)


def to_utc(ts, tz="", dst=""):
    ts = ts.strip()
    if "T" in ts:
        return parse_offset_ts(ts)
    if not tz:
        raise ValueError("local timestamp without tz: %r" % ts)
    return parse_local_ts(ts, tz, dst)


def hour_bucket(dt):
    return dt.replace(minute=0, second=0, microsecond=0).strftime("%Y-%m-%dT%H:00Z")
