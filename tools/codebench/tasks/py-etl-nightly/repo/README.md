# etl

Nightly job that turns the device exports into hourly aggregates in UTC.

    python3 -m etl.nightly data/ out/hourly.csv
    python3 -m unittest discover -s tests -t .

Formats: `docs/formats.md`. Modules: `extract` (CSV reading), `timeutil` (timestamps), `transform` (conversion and
re-sent events), `aggregate`, `load`, `nightly` (the job), `config`.
