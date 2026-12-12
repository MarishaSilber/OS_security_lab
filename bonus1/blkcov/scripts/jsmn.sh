#!/usr/bin/env bash
# минимальный JSON-парсер на C

set -euo pipefail
source "$(dirname "$0")/common.sh"

SRC="$WORK/jsmn"
D="$OUT/jsmn"
DRV="$ROOT/tests/jsmn/jsondump.c"

[ -d "$SRC" ] || git -c advice.detachedHead=false clone -q --depth 1 \
    https://github.com/zserge/jsmn.git "$SRC"

rm -rf "$D"
mkdir -p "$D/raw" "$D/bin" "$D/in"

"$CC" $COV_FLAGS -I"$SRC" "$DRV" "$RT" -o "$D/bin/jsondump"

echo '{"a":1,"b":[true,false],"c":"hi"}' > "$D/in/1.json"
echo '[1,2,{"x":null}]' > "$D/in/2.json"
echo '{}' > "$D/in/3.json"
echo '"just a string"' > "$D/in/4.json"
echo 'not json at all' > "$D/in/bad.json"

export LLVM_PROFILE_FILE="$D/raw/%p.profraw" BLKCOV_FILE="$D/raw/blk-%p.json"
"$D/bin/jsondump" "$D/in/1.json" >/dev/null
"$D/bin/jsondump" "$D/in/2.json" >/dev/null
"$D/bin/jsondump" "$D/in/3.json" >/dev/null
"$D/bin/jsondump" "$D/in/4.json" >/dev/null
"$D/bin/jsondump" "$D/in/bad.json" >/dev/null || true
"$D/bin/jsondump" >/dev/null || true
unset LLVM_PROFILE_FILE BLKCOV_FILE

lcov_info "$D/coverage.info" "$D/raw" "$D/bin/jsondump"
"$MERGE" -o "$D/blocks.json" "$D/raw"
"$GENHTML" "$D/coverage.info" --branch-coverage --block-cov "$D/blocks.json" \
    --current-date "$DATE" -o "$D/html" | sed -n '/Overall/,$p'
"$ROOT/scripts/compat.sh" "$D/coverage.info" "$D/compat"
echo "report: $D/html/index.html"