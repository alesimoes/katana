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
    base = datetime.strptime(ts[:19], "%Y-%m-%dT%H:%M:%S")
    sign = 1 if ts[19] == "+" else -1
    off = timedelta(hours=int(ts[20:22]), minutes=int(ts[22:24]))
    return (base - sign * off).replace(tzinfo=timezone.utc)


def parse_local_ts(ts, tz, dst):
    base = datetime.strptime(ts, "%Y-%m-%d %H:%M:%S")
    return base.replace(tzinfo=zone(tz)).astimezone(timezone.utc)


def to_utc(ts, tz="", dst=""):
    ts = ts.strip()
    if "T" in ts:
        return parse_offset_ts(ts)
    if not tz:
        raise ValueError("local timestamp without tz: %r" % ts)
    return parse_local_ts(ts, tz, dst)


def hour_bucket(dt):
    return dt.replace(minute=0, second=0, microsecond=0).strftime("%Y-%m-%dT%H:00Z")
