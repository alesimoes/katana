# Export formats

Each device vendor exports a CSV with the columns `event_id,device,ts,tz,dst,value`.

- Vendor A (old firmware): `ts` is ISO 8601 with a numeric offset, `2026-11-03T10:15:00+0000`; `tz` and `dst` empty.
- Vendor A (firmware 5+, since November): ISO 8601 as produced by most libraries: `2026-11-03T10:15:00Z`,
  `2026-11-03T15:45:00+05:30`, `2026-11-03T07:15:00-03:00`.
- Vendor B: local wall time `2026-11-03 10:15:00`, the IANA zone in `tz` (e.g. `Europe/Berlin`) and `dst`
  = 1 when the device clock was on summer time, 0 otherwise.

Events are re-sent after network errors with the same `event_id`; only the first copy counts.
