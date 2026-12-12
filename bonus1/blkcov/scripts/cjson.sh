#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/common.sh"

SRC="$WORK/cJSON"
B="$SRC/build"
D="$OUT/cjson"
[ -d "$SRC" ] || git -c advice.detachedHead=false clone -q --depth 1 --branch v1.7.18 \
    https://github.com/DaveGamble/cJSON.git "$SRC"

rm -rf "$B"
cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_C_COMPILER="$CC" -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_FLAGS="$COV_FLAGS" -DCMAKE_EXE_LINKER_FLAGS="$RT" \
    -DENABLE_CUSTOM_COMPILER_FLAGS=OFF -DENABLE_CJSON_UTILS=ON -DENABLE_CJSON_TEST=ON >/dev/null
cmake --build "$B" -j "$JOBS"

rm -rf "$D"; mkdir -p "$D/raw"
export LLVM_PROFILE_FILE="$D/raw/%p.profraw" BLKCOV_FILE="$D/raw/blk-%p.json"
(cd "$B" && ctest --output-on-failure)
unset LLVM_PROFILE_FILE
BLKCOV_LIST_ONLY=1 LLVM_PROFILE_FILE=/dev/null "$B/fuzzing/fuzz_main" || true
unset BLKCOV_FILE

mapfile -t BINS < <(elf_files "$B")
lcov_info "$D/coverage.info" "$D/raw" "${BINS[@]}"
"$MERGE" -o "$D/blocks.json" "$D/raw"
"$GENHTML" "$D/coverage.info" --branch-coverage --block-cov "$D/blocks.json" \
    --current-date "$DATE" -o "$D/html" | sed -n '/Overall/,$p'
"$ROOT/scripts/compat.sh" "$D/coverage.info" "$D/compat"

P="$SRC/build-plain"
rm -rf "$P"; mkdir -p "$D/plain"
cmake -S "$SRC" -B "$P" -G Ninja -DCMAKE_C_COMPILER="$CC" -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_FLAGS="-g -O0 -fprofile-instr-generate -fcoverage-mapping" \
    -DENABLE_CUSTOM_COMPILER_FLAGS=OFF -DENABLE_CJSON_UTILS=ON -DENABLE_CJSON_TEST=ON >/dev/null
cmake --build "$P" -j "$JOBS" >/dev/null
(cd "$P" && LLVM_PROFILE_FILE="$D/plain/%p.profraw" ctest >/dev/null)
mapfile -t PB < <(elf_files "$P")
lcov_info "$D/plain/coverage.info" "$D/plain" "${PB[@]}"
if cmp -s <(sort "$D/plain/coverage.info") <(sort "$D/coverage.info"); then
    echo "coverage.info without block instrumentation: same"
else
    echo "coverage.info without block instrumentation: DIFFERENT"
fi
echo "report: $D/html/index.html"

