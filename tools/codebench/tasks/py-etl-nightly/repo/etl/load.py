"""Writes the aggregate CSV atomically."""
import csv
import os


def write_csv(path, header, rows):
    tmp = path + ".part"
    with open(tmp, "w", newline="", encoding="utf-8") as f:
        wr = csv.writer(f, lineterminator="\n")
        wr.writerow(header)
        n = 0
        for r in rows:
            wr.writerow(r)
            n += 1
    os.replace(tmp, path)
    return n
