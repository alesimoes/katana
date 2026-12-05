This folder is `kvtool`, a small key-value CLI in C (`make`, tests in `tests/run.sh`). Add two features:

1. `kvtool rename OLD NEW`: renames a key keeping its value. If OLD does not exist, fail like `get` does (exit 1). If NEW already exists, change nothing and exit 2 (same as `add`). Renaming a key to itself is a no-op that succeeds.
2. `kvtool list --json [PREFIX]`: prints the same entries as `list` as one JSON object on one line (keys in the same sorted order, values as JSON strings, properly escaped, `{}` when empty). Plain `list` must keep its current output.

Follow the existing style and exit codes, keep `-Werror` building, and add tests for the new commands to `tests/run.sh`.
