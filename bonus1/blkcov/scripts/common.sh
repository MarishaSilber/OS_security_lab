ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK="${WORK:-$ROOT/work}"
OUT="$ROOT/out"
LCOV_ORIG="$WORK/lcov-orig"
LCOV_BLK="$WORK/lcov-blk"
GENHTML_ORIG="$LCOV_ORIG/bin/genhtml"
GENHTML="$LCOV_BLK/bin/genhtml"
JOBS="${JOBS:-2}"

find_tool() {
    command -v "$1" 2>/dev/null && return
    for v in 21 20 19 18 17 16 15 14; do
        command -v "$1-$v" 2>/dev/null && return
    done
    echo "$1 not found" >&2
    return 1
}

CC=$(find_tool clang)
CXX=$(find_tool clang++)
PROFDATA=$(find_tool llvm-profdata)
LLVMCOV=$(find_tool llvm-cov)
export LLVM_SYMBOLIZER=$(find_tool llvm-symbolizer)

COV_FLAGS="-g -O0 -fprofile-instr-generate -fcoverage-mapping -fsanitize-coverage=bb,no-prune,inline-bool-flag,pc-table"
RT="$ROOT/runtime/blkcov_rt.o"
MERGE="$ROOT/tools/blkcov-merge"
DATE="2026-01-01 00:00:00"

export CMAKE_POLICY_VERSION_MINIMUM=3.5

lcov_info() {
    local out=$1 dir=$2 first=$3
    shift 3
    local objs=()
    for b in "$@"; do objs+=(-object "$b"); done
    "$PROFDATA" merge -sparse "$dir"/*.profraw -o "$dir/all.profdata"
    "$LLVMCOV" export -format=lcov -instr-profile="$dir/all.profdata" "$first" "${objs[@]}" >"$out"
}

elf_files() {
    find "$1" -type f \( -perm -u+x -o -name '*.so*' \) ! -path '*/CMakeFiles/*' \
        -exec sh -c 'head -c4 "$1" | grep -q ELF && echo "$1"' _ {} \; | sort
}

case "$ROOT" in *" "*) echo "warning: path contains spaces, builds will fail: $ROOT" >&2 ;; esac
