# kvtool

A tiny key-value store kept in a text file (`kv.db`, or `$KVTOOL_DB`, or `-f FILE`).

    make && sh tests/run.sh
    ./kvtool set user.name ana
    ./kvtool get user.name
    ./kvtool list user.

Exit codes: 0 ok, 1 key not found, 2 key already exists, 64 usage error, 70 I/O error.
Source: `main.c` (arguments), `cmd.c` (one function per command and the command table), `store.c` (the sorted
entries and the file format), `util.c` (helpers, key rules, escaping).
