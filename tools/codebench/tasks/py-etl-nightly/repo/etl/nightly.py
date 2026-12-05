"""python3 -m etl.nightly INPUT_DIR OUTPUT.csv

Reads every export in INPUT_DIR, converts timestamps to UTC, drops re-sent events and writes hourly aggregates.
Exit code 0 on success, 1 when the job aborts (bad records above the allowed ratio)."""
import logging
import sys

from . import config
from .aggregate import Hourly
from .extract import BadRecord, files, records
from .load import write_csv
from .transform import Deduper, convert

log = logging.getLogger("etl.nightly")


def run(folder, out):
    agg, dd = Hourly(), Deduper()
    total = bad = 0
    for path in files(folder, config.INPUT_GLOB):
        for source, line, rec in records(path):
            total += 1
            try:
                eid, dev, utc, value = convert(source, line, rec)
            except BadRecord as e:
                bad += 1
                log.warning("bad record %s", e)
                continue
            if dd.keep(eid):
                agg.add(dev, utc, value)
    if total and bad / total > config.MAX_BAD_RATIO:
        raise SystemExit("aborting: %d of %d records are bad" % (bad, total))
    n = write_csv(out, config.OUTPUT_HEADER, agg.rows(config.VALUE_DECIMALS))
    log.info("read %d records, %d re-sent dropped, wrote %d rows to %s", total, dd.dropped, n, out)
    return n


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(name)s %(levelname)s %(message)s")
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    run(argv[0], argv[1])
    return 0


if __name__ == "__main__":
    sys.exit(main())
