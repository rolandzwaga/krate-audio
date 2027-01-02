#!/bin/bash
# ==============================================================================
# Run Clang-Tidy on Krate Audio Codebase
# ==============================================================================
# Usage:
#   ./tools/run-clang-tidy.sh --target dsp # Analyze what changed in the DSP library (the default)
#   ./tools/run-clang-tidy.sh --full       # Analyze every file (tidy-full-ok: audits/setup only)
#   ./tools/run-clang-tidy.sh --fix        # Apply automatic fixes
#   ./tools/run-clang-tidy.sh --help       # Show help
# ==============================================================================

set -e

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
NC='\033[0m' # No Color

info() { echo -e "${CYAN}[INFO]${NC} $1"; }
success() { echo -e "${GREEN}[OK]${NC} $1"; }
warn() { echo -e "${YELLOW}[WARN]${NC} $1"; }
error() { echo -e "${RED}[ERROR]${NC} $1"; }

# Default values
BUILD_DIR=""
TARGET="all"
FIX=0
QUIET=0
FULL=0
BASE="HEAD"
PARALLEL=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        --build-dir)
            BUILD_DIR="$2"
            shift 2
            ;;
        --target)
            TARGET="$2"
            shift 2
            ;;
        --fix)
            FIX=1
            shift
            ;;
        --quiet)
            QUIET=1
            shift
            ;;
        --parallel)
            PARALLEL="$2"
            shift 2
            ;;
        --file-timeout)
            FILE_TIMEOUT="$2"
            shift 2
            ;;
        --full)
            FULL=1
            shift
            ;;
        --base)
            BASE="$2"
            shift 2
            ;;
        --help|-h)
            echo "Usage: $0 [OPTIONS]"
            echo ""
            echo "Options:"
            echo "  --build-dir DIR   Build directory with compile_commands.json"
            echo "                    (auto-detected if not specified)"
            echo "  --target TARGET   Target to analyze: all, dsp, shared, iterum, disrumpo,"
            echo "                    ruinae, innexus, gradus, membrum, seraphis, vorago,"
            echo "                    profundum, generators, membrum-fit"
            echo "                    ('all' covers dsp + every plugin + generators, not membrum-fit). Default: all"
            echo "  --fix             Apply automatic fixes (use with caution)"
            echo "  --quiet           Suppress progress output"
            echo "  --parallel N      Number of parallel processes (default: $PARALLEL)"
            echo "  --file-timeout S  Kill clang-tidy on one file after S seconds, report it"
            echo "                    as an error, continue (default: 600; 0 = no ceiling)"
            echo "  --full            Analyze EVERY file of the target. Default: only what changed"
            echo "                    (changed .cpp files + one includer per changed header,"
            echo "                    tools/tidy-changed-files.js). Agent commands need a"
            echo "                    '# tidy-full-ok: <reason>' comment (tools/hooks/guard-tidy-scope.js)"
            echo "  --base REF        Measure the changed set from REF (default HEAD)"
            echo "  --help            Show this help message"
            exit 0
            ;;
        *)
            error "Unknown option: $1"
            exit 1
            ;;
    esac
done

# Find project root
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
cd "$PROJECT_ROOT"

# Auto-detect build directory if not specified
if [[ -z "$BUILD_DIR" ]]; then
    if [[ -f "build/linux-release/compile_commands.json" ]]; then
        BUILD_DIR="build/linux-release"
    elif [[ -f "build/linux-debug/compile_commands.json" ]]; then
        BUILD_DIR="build/linux-debug"
    elif [[ -f "build/macos-release/compile_commands.json" ]]; then
        BUILD_DIR="build/macos-release"
    elif [[ -f "build/macos-debug/compile_commands.json" ]]; then
        BUILD_DIR="build/macos-debug"
    elif [[ -f "build/compile_commands.json" ]]; then
        BUILD_DIR="build"
    else
        error "Could not find compile_commands.json"
        info "Run CMake first, e.g.: cmake --preset linux-release"
        exit 1
    fi
fi

# Check compile_commands.json exists
if [[ ! -f "$BUILD_DIR/compile_commands.json" ]]; then
    error "compile_commands.json not found at: $BUILD_DIR/compile_commands.json"
    info "Run CMake first to generate it"
    exit 1
fi

# A test precompiled header (KRATE_TEST_PCH, ON by default) is a .gch that clang-tidy cannot read. Every
# krate_test_pch() target is a *_tests target; VSTGUI's own cmake_pch is not matched.
if grep -qE '_tests\.dir/[^" ]*cmake_pch' "$BUILD_DIR/compile_commands.json"; then
    error "$BUILD_DIR was configured with precompiled test headers, which clang-tidy cannot read."
    info "Reconfigure it with -DKRATE_TEST_PCH=OFF"
    exit 1
fi
# A unity build (KRATE_TEST_UNITY, ON by default) lists batch files, not the test files clang-tidy must analyse.
if grep -qE '_tests\.dir/[^" ]*unity_[0-9]+_cxx' "$BUILD_DIR/compile_commands.json"; then
    error "$BUILD_DIR was configured with unity test builds; its compile database names batch files, not test files."
    info "Reconfigure it with -DKRATE_TEST_UNITY=OFF"
    exit 1
fi

# Find clang-tidy
CLANG_TIDY=$(command -v clang-tidy || true)
if [[ -z "$CLANG_TIDY" ]]; then
    error "clang-tidy not found. Please install LLVM/Clang tools."
    info "  Ubuntu/Debian: sudo apt install clang-tidy"
    info "  macOS: brew install llvm"
    info "  Arch: sudo pacman -S clang"
    exit 1
fi

if [[ $QUIET -eq 0 ]]; then
    info "Using clang-tidy: $CLANG_TIDY"
    info "Build directory: $BUILD_DIR"
fi

# Determine source directories ($ROOT_SOURCE_DIRS: only the files directly in them)
declare -a SOURCE_DIRS
declare -a ROOT_SOURCE_DIRS=()
case $TARGET in
    dsp)
        SOURCE_DIRS=("dsp/include" "dsp/tests")
        ;;
    shared)
        SOURCE_DIRS=("plugins/shared/src" "plugins/shared/tests")
        ;;
    iterum)
        SOURCE_DIRS=("plugins/iterum/src" "plugins/iterum/tests")
        ;;
    disrumpo)
        SOURCE_DIRS=("plugins/disrumpo/src" "plugins/disrumpo/tests")
        ;;
    ruinae)
        SOURCE_DIRS=("plugins/ruinae/src" "plugins/ruinae/tests")
        ;;
    innexus)
        SOURCE_DIRS=("plugins/innexus/src" "plugins/innexus/tests")
        ;;
    gradus)
        SOURCE_DIRS=("plugins/gradus/src" "plugins/gradus/tests")
        ;;
    membrum)
        SOURCE_DIRS=("plugins/membrum/src" "plugins/membrum/tests")
        ;;
    seraphis)
        SOURCE_DIRS=("plugins/seraphis/src" "plugins/seraphis/tests")
        ;;
    vorago)
        SOURCE_DIRS=("plugins/vorago/src" "plugins/vorago/tests")
        ;;
    profundum)
        SOURCE_DIRS=("plugins/profundum/src" "plugins/profundum/tests")
        ;;
    membrum-fit)
        # Offline fitter tool, not a plugin: not part of `all`. Same file set as run-clang-tidy.ps1's case.
        SOURCE_DIRS=("tools/membrum-fit/src" "tools/membrum-fit/tests")
        ;;
    generators)
        # The factory-preset generators: the files directly in tools/. Same file set as run-clang-tidy.ps1's case.
        SOURCE_DIRS=()
        ROOT_SOURCE_DIRS=("tools")
        ;;
    all)
        # MUST cover dsp + shared + EVERY plugin, or Linux/macOS pre-commit lint
        # silently skips code the .ps1 (and CI) would analyze. Keep in sync with
        # the plugin roster in run-clang-tidy.ps1 and trust plugins/ as the source.
        SOURCE_DIRS=(
            "dsp/include"
            "plugins/shared/src"
            "plugins/iterum/src"
            "plugins/disrumpo/src"
            "plugins/ruinae/src"
            "plugins/innexus/src"
            "plugins/gradus/src"
            "plugins/membrum/src"
            "plugins/seraphis/src"
            "plugins/vorago/src"
            "plugins/vorago/tests"
            "plugins/profundum/src"
            "plugins/profundum/tests"
        )
        ROOT_SOURCE_DIRS=("tools")  # the preset generators, as the `generators` target
        ;;
    *)
        error "Unknown target: $TARGET"
        exit 1
        ;;
esac

# Find source files
SOURCE_FILES=()
for dir in "${SOURCE_DIRS[@]}"; do
    if [[ -d "$dir" ]]; then
        while IFS= read -r -d '' file; do
            SOURCE_FILES+=("$file")
        done < <(find "$dir" -type f \( -name "*.cpp" -o -name "*.h" -o -name "*.hpp" \) -print0 2>/dev/null)
    fi
done
for dir in "${ROOT_SOURCE_DIRS[@]}"; do
    if [[ -d "$dir" ]]; then
        while IFS= read -r -d '' file; do
            SOURCE_FILES+=("$file")
        done < <(find "$dir" -maxdepth 1 -type f \( -name "*.cpp" -o -name "*.h" -o -name "*.hpp" \) -print0 2>/dev/null)
    fi
done

# A .cpp the build does not compile on this platform (e.g. the Linux-only libcurl fetch on macOS) has no
# compile_commands.json entry; clang-tidy would guess its flags and report a missing include as an error.
COMPILED_FILES=()
for file in "${SOURCE_FILES[@]}"; do
    if [[ "$file" == *.cpp ]] && ! grep -qF "\"file\": \"$(cd "$(dirname "$file")" && pwd)/$(basename "$file")\"" "$BUILD_DIR/compile_commands.json"; then
        [[ $QUIET -eq 0 ]] && info "Skipping (not in compile_commands.json on this platform): $file"
        continue
    fi
    COMPILED_FILES+=("$file")
done
SOURCE_FILES=("${COMPILED_FILES[@]}")

# Default: only what changed (tools/tidy-changed-files.js: the changed .cpp files and one includer per changed
# header, within this target's directories). --full analyzes everything.
if [[ $FULL -eq 0 ]]; then
    ROOT_LIST=("${SOURCE_DIRS[@]}")
    for dir in "${ROOT_SOURCE_DIRS[@]}"; do ROOT_LIST+=("$dir!"); done  # "!" = non-recursive root
    ROOTS=$(IFS=,; echo "${ROOT_LIST[*]}")
    SELECTED=$(node tools/tidy-changed-files.js --roots "$ROOTS" --base "$BASE" --compile-db "$BUILD_DIR/compile_commands.json") || {
        error "tools/tidy-changed-files.js failed"
        exit 1
    }
    CHANGED_FILES=()
    for file in "${SOURCE_FILES[@]}"; do
        if grep -qxF "$file" <<< "$SELECTED"; then
            CHANGED_FILES+=("$file")
        fi
    done
    SOURCE_FILES=("${CHANGED_FILES[@]}")
    if [[ ${#SOURCE_FILES[@]} -eq 0 ]]; then
        success "Nothing changed in target '$TARGET' since $BASE: 0 files to analyze (use --full for a whole-target sweep)"
        echo "  Files analyzed: 0"
        exit 0
    fi
fi

if [[ ${#SOURCE_FILES[@]} -eq 0 ]]; then
    warn "No source files found for target: $TARGET"
    exit 0
fi

if [[ $QUIET -eq 0 ]]; then
    info "Found ${#SOURCE_FILES[@]} source files to analyze"
    info "Running with $PARALLEL parallel processes..."
fi

# Build clang-tidy arguments. No --config-file: it switches off the per-directory lookup that finds the test
# overrides in dsp/tests/.clang-tidy (same note in run-clang-tidy.ps1).
TIDY_ARGS=("-p" "$BUILD_DIR")
if [[ $FIX -eq 1 ]]; then
    TIDY_ARGS+=("-fix")
    warn "Fix mode enabled - files will be modified!"
fi

# Per-TU wall-clock ceiling (2026-10-13: one TU hung a dsp sweep for 15 h with an
# empty log). Uses coreutils timeout when present (Linux; macOS via brew gtimeout).
: "${FILE_TIMEOUT:=600}"
TIMEOUT_CMD=""
if [[ "$FILE_TIMEOUT" != "0" ]]; then
    if command -v timeout >/dev/null 2>&1; then TIMEOUT_CMD="timeout";
    elif command -v gtimeout >/dev/null 2>&1; then TIMEOUT_CMD="gtimeout";
    else warn "no timeout/gtimeout on PATH: per-file ceiling disabled"; fi
fi

# Run clang-tidy
ERROR_COUNT=0
WARNING_COUNT=0
FILE_COUNT=0
TEMP_DIR=$(mktemp -d)
trap "rm -rf $TEMP_DIR" EXIT

# Process files: $PARALLEL workers, each takes the next file nobody has claimed (mkdir is atomic) and writes its
# result to $TEMP_DIR/<index>.out. Plain bash jobs, because macOS has bash 3.2 (no wait -n). With --fix one worker:
# two files that fix the same header at the same time would corrupt it.
[[ $FIX -eq 1 ]] && PARALLEL=1

# Drops the Catch2 macro false positives of test files, each with its notes and code lines: the same two checks as
# run-clang-tidy.ps1 ($Catch2FalsePositives).
drop_catch2_false_positives() {
    awk '/: (warning|error): / { skip = /\[(bugprone-chained-comparison|cppcoreguidelines-avoid-do-while)[],]/ } !skip'
}

# Drops the warnings located in third-party code (the vendored SDK in extern/, the fetched libraries in _deps/), each
# with its notes and code lines. HeaderFilterRegex does not stop all of them: misc-confusable-identifiers reports in a
# header it was told to skip. run-clang-tidy.ps1 keeps only the repository's own paths. Errors stay.
drop_third_party_warnings() {
    awk '/: (warning|error): / { skip = /^([^:]*\/)?(extern|_deps)\/[^:]*:[0-9]+:[0-9]+: warning: / } !skip'
}

analyze_file() {
    local index=$1 file=$2 output rc=0
    if [[ $QUIET -eq 0 ]]; then
        echo -e "\033[0;37mAnalyzing: $file\033[0m"
    fi
    if [[ -n "$TIMEOUT_CMD" ]]; then
        output=$("$TIMEOUT_CMD" -k 10 "$FILE_TIMEOUT" "$CLANG_TIDY" "${TIDY_ARGS[@]}" "$file" 2>&1) || rc=$?
        if [[ $rc -eq 124 || $rc -eq 137 ]]; then
            output="$output"$'\n'"$file: error: clang-tidy exceeded ${FILE_TIMEOUT} s and was killed (hung translation unit; diagnose it alone)"
        fi
    else
        output=$("$CLANG_TIDY" "${TIDY_ARGS[@]}" "$file" 2>&1) || rc=$?
    fi
    if [[ $rc -ne 0 && "$output" != *"error:"* ]]; then
        output="$output"$'\n'"$file: error: clang-tidy ended with exit code $rc"
    fi
    if [[ "$file" == *tests/* ]]; then
        output=$(printf '%s\n' "$output" | drop_catch2_false_positives)
    fi
    printf '%s\n' "$output" | drop_third_party_warnings > "$TEMP_DIR/$index.out"
}

worker() {
    local i
    for i in "${!SOURCE_FILES[@]}"; do
        if mkdir "$TEMP_DIR/$i.claim" 2>/dev/null; then
            analyze_file "$i" "${SOURCE_FILES[$i]}"
        fi
    done
}

for ((w = 0; w < PARALLEL && w < ${#SOURCE_FILES[@]}; w++)); do
    worker &
done
wait

# Results, in file order
for i in "${!SOURCE_FILES[@]}"; do
    if [[ -f "$TEMP_DIR/$i.out" ]]; then
        OUTPUT=$(cat "$TEMP_DIR/$i.out")
    else
        OUTPUT="${SOURCE_FILES[$i]}: error: no result (its worker was killed)"
    fi

    WARNINGS=$(echo "$OUTPUT" | grep -c "warning:" || true)
    ERRORS=$(echo "$OUTPUT" | grep -c "error:" || true)
    WARNING_COUNT=$((WARNING_COUNT + WARNINGS))
    ERROR_COUNT=$((ERROR_COUNT + ERRORS))

    if [[ $WARNINGS -gt 0 || $ERRORS -gt 0 ]]; then
        echo "$OUTPUT"
    fi

    FILE_COUNT=$((FILE_COUNT + 1))
done

# Summary
echo ""
echo "============================================================"
info "Clang-Tidy Analysis Complete"
echo "  Files analyzed: $FILE_COUNT"

if [[ $ERROR_COUNT -gt 0 ]]; then
    error "  Errors: $ERROR_COUNT"
else
    success "  Errors: 0"
fi

if [[ $WARNING_COUNT -gt 0 ]]; then
    warn "  Warnings: $WARNING_COUNT"
else
    success "  Warnings: 0"
fi

echo "============================================================"

# Exit with error code if issues found
if [[ $ERROR_COUNT -gt 0 ]]; then
    exit 1
fi

exit 0
