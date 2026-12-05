#!/bin/sh
# One training run on the working model from a folder made by generate.sh, through `katana specialize` (the production recipe:
# request windows of up to 2048 tokens, 4 windows per step, lr 1e-4, gradient clipping, KL anchor against the base model,
# validation on the holdout validation.jsonl, a checkpoint every 200 steps).
# usage: sh train.sh <folder made by generate.sh> [steps (default 300)] [output folder (default <folder>/run)]
# Environment: KATANA_MODEL (the .gguf to specialize), KATANA_BIN (default: ./katana), APPROVED (results file of
# `katana codebench run --sessions`: the sessions that passed join as the `code` source).
# Every model run on this machine goes through the GPU lock.
D=${1:?folder made by generate.sh}; STEPS=${2:-300}; OUT=${3:-$D/run}
M=${KATANA_MODEL:?set KATANA_MODEL to the model .gguf}; K=${KATANA_BIN:-./katana}
K=$(cd "$(dirname "$K")" && pwd)/$(basename "$K")
D=$(cd "$D" && pwd)
[ -s "$D/train.jsonl" ] || gunzip -c "$D/train.jsonl.gz" > "$D/train.jsonl" || exit 1
[ -s "$D/validation.jsonl" ] || gunzip -c "$D/validation.jsonl.gz" > "$D/validation.jsonl" || exit 1
export KATANA_THINK=0
set -- specialize "$M" all --curriculum "$D/train.jsonl" --steps "$STEPS" --fresh --out "$OUT"
[ -n "${APPROVED:-}" ] && set -- "$@" --approved "$APPROVED"
exec "$(dirname "$0")/../heavy.sh" "$K" "$@"
