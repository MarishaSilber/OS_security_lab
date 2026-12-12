#!/usr/bin/env bash

set -euo pipefail
cd "$(dirname "$0")/.."

if [ "${NO_APT:-0}" != 1 ]; then
    sudo apt-get update
    sudo apt-get install -y clang llvm lcov cmake ninja-build git python3 make \
        libdatetime-perl libcapture-tiny-perl libtimedate-perl
    v=$(clang -dumpversion | cut -d. -f1)
    for p in libclang-rt-$v-dev libclang-common-$v-dev; do
        apt-cache show "$p" >/dev/null 2>&1 && sudo apt-get install -y "$p" && break
    done
fi

source scripts/common.sh
mkdir -p "$WORK"
[ -d "$LCOV_ORIG/.git" ] || git clone -q https://github.com/linux-test-project/lcov.git "$LCOV_ORIG"
git -C "$LCOV_ORIG" checkout -q v2.0
rm -rf "$LCOV_BLK"
cp -a "$LCOV_ORIG" "$LCOV_BLK"
git -C "$LCOV_BLK" apply "$ROOT/patch/genhtml-block-cov.patch"

make -C runtime CC="$CC"
chmod +x tools/blkcov-merge scripts/*.sh
"$GENHTML" --help | grep -- --block-cov
echo done
