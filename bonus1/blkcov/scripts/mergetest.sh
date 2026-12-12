#!/usr/bin/env bash

set -euo pipefail
source "$(dirname "$0")/common.sh"

T="$OUT/mergetest"
rm -rf "$T"; mkdir -p "$T"
SRC="$ROOT/tests/example/src"
"$CC" $COV_FLAGS "$SRC/main.c" "$SRC/conv/temp.c" "$SRC/text/words.c" "$RT" -o "$T/prog"

run() {
    local d=$1; shift
    mkdir -p "$T/$d"
    LLVM_PROFILE_FILE="$T/$d/%p.profraw" BLKCOV_FILE="$T/$d/blk-%p.json" "$T/prog" "$@" >/dev/null || true
}
sum() { python3 -c 'import json,sys; s=json.load(open(sys.argv[1]))["summary"]; print(s["hit"], s["total"])' "$1"; }
merge() { "$MERGE" -o "$@" 2>/dev/null; }

ok=0 bad=0
check() { if eval "$2"; then echo "  ok    $1"; ok=$((ok+1)); else echo "  FAIL  $1"; bad=$((bad+1)); fi; }

run a temp 30
run a3 temp 30; run a3 temp 30; run a3 temp 30
run b text "one two"
merge "$T/a.json" "$T/a"; merge "$T/a3.json" "$T/a3"; merge "$T/b.json" "$T/b"
merge "$T/ab.json" "$T/a" "$T/b"
read -r ha ta <<<"$(sum "$T/a.json")"
read -r ha3 ta3 <<<"$(sum "$T/a3.json")"
read -r hb tb <<<"$(sum "$T/b.json")"
read -r hab tab <<<"$(sum "$T/ab.json")"
echo "  a=$ha/$ta  a*3=$ha3/$ta3  b=$hb/$tb  a+b=$hab/$tab"

check "same test 3 times = 1 time" "[ $ha3 = $ha ] && [ $ta3 = $ta ]"
check "total does not change" "[ $tab = $ta ] && [ $tab = $tb ]"
check "max(a,b) <= a+b <= a + b" "[ $hab -ge $ha ] && [ $hab -ge $hb ] && [ $hab -le $((ha + hb)) ]"
merge "$T/ab2.json" "$T/a.json" "$T/b.json" "$T/ab.json"
read -r h2 t2 <<<"$(sum "$T/ab2.json")"
check "merging merged files again" "[ $h2 = $hab ] && [ $t2 = $tab ]"

lcov_info "$T/cov.info" "$T/a" "$T/prog" 2>/dev/null
line=$("$GENHTML" -q "$T/cov.info" --block-cov "$T/a.json" --block-cov "$T/b.json" -o "$T/html" 2>&1 | grep "basic blocks")
check "genhtml with two --block-cov = blkcov-merge" "echo '$line' | grep -q '($hab of $tab blocks)'"

python3 - "$T/a.json" "$T/part.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
del d["files"][[k for k in d["files"] if k.endswith("main.c")][0]]
json.dump(d, open(sys.argv[2], "w"))
PY
check "file missing in json" "'$GENHTML' -q '$T/cov.info' --block-cov '$T/part.json' -o '$T/html2' >/dev/null 2>&1 && grep -q 'Basic Block' '$T/html2/index.html'"

echo "$ok ok, $bad failed"
[ $bad = 0 ]
