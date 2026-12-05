# gatelimit

Rate limiter of the eu-3 gateway (fixed window per client). `make`, then `./gatelimit -l 5 -w 1000 < traces/<file>.trace`.
Ticks are the device's 32-bit millisecond counter, which wraps around every ~49.7 days.
