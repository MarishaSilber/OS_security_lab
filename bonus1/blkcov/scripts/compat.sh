#!/usr/bin/env bash

set -uo pipefail
source "$(dirname "$0")/common.sh"
export PERL_HASH_SEED=0 PERL_PERTURB_KEYS=0

INFO=$(realpath "$1")
mkdir -p "$2"; DIR=$(realpath "$2")
REF="${REF_GENHTML:-$GENHTML_ORIG}"
IGN=()
[ "$REF" != "$GENHTML_ORIG" ] && IGN=(-I 'LCOV version')

SETS=("" "--branch-coverage" "--branch-coverage --show-details"
      "--branch-coverage --hierarchical" "--branch-coverage --flat"
      "--branch-coverage --missed --legend" "--branch-coverage --no-sort"
      "--branch-coverage --no-sourceview")
rc=0 i=0
for o in "${SETS[@]}"; do
    i=$((i + 1)); d="$DIR/$i"
    rm -rf "$d"; mkdir -p "$d/a" "$d/b"
    (cd "$d/a" && "$REF" -q $o --current-date "$DATE" "$INFO" -o html >log 2>&1)
    (cd "$d/b" && "$GENHTML" -q $o --current-date "$DATE" "$INFO" -o html >log 2>&1)
    if diff -r "${IGN[@]}" "$d/a/html" "$d/b/html" >"$d/diff" 2>&1 && diff -q "$d/a/log" "$d/b/log" >/dev/null; then
        printf '  same  %-38s %d files\n' "${o:-(no options)}" "$(find "$d/a/html" -type f | wc -l)"
    else
        printf '  DIFF  %-38s see %s\n' "${o:-(no options)}" "$d/diff"; rc=1
    fi
done
exit $rc
