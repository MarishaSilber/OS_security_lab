#!/usr/bin/env bash

set -euo pipefail
source "$(dirname "$0")/common.sh"

SRC="$ROOT/tests/example/src"
D="$OUT/example"
rm -rf "$D"; mkdir -p "$D/raw"

"$CC" $COV_FLAGS "$SRC/main.c" "$SRC/conv/temp.c" "$SRC/text/words.c" "$RT" -o "$D/example"

export LLVM_PROFILE_FILE="$D/raw/%p.profraw" BLKCOV_FILE="$D/raw/blk-%p.json"
"$D/example" temp 20
"$D/example" temp -5
"$D/example" text "hello basic blocks"
"$D/example" foo bar || true
"$D/example" || true
unset LLVM_PROFILE_FILE BLKCOV_FILE

lcov_info "$D/coverage.info" "$D/raw" "$D/example"
"$MERGE" -o "$D/blocks.json" "$D/raw"
"$GENHTML" "$D/coverage.info" --branch-coverage --block-cov "$D/blocks.json" \
    --current-date "$DATE" -o "$D/html" | sed -n '/Overall/,$p'
"$ROOT/scripts/compat.sh" "$D/coverage.info" "$D/compat"
echo "report: $D/html/index.html"
