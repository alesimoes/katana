"""Record -> (event_id, device, utc datetime, value); drops re-sent events (same event_id)."""
from decimal import Decimal, InvalidOperation

from .extract import BadRecord
from .timeutil import to_utc


def convert(source, line, rec):
    if not rec["event_id"] or not rec["device"]:
        raise BadRecord(source, line, "empty id or device")
    try:
        value = Decimal(rec["value"])
    except InvalidOperation:
        raise BadRecord(source, line, "bad value %r" % rec["value"])
    utc = to_utc(rec["ts"], rec["tz"], rec["dst"])
    return rec["event_id"], rec["device"], utc, value


class Deduper:
    def __init__(self):
        self.seen = set()
        self.dropped = 0

    def keep(self, event_id):
        if event_id in self.seen:
            self.dropped += 1
            return False
        self.seen.add(event_id)
        return True
