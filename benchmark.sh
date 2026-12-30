#!/usr/bin/env bash
# Benchmark all three implementations on a generated dataset.
# Usage: ./benchmark.sh [num_records]

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TEST_DATA="$ROOT/shared/test-data"
BENCH_FILE="$TEST_DATA/benchmark.jsonl"
RECORDS="${1:-100000}"

echo "=== Generating $RECORDS records ==="
python3 "$TEST_DATA/generate.py" "$BENCH_FILE" -n "$RECORDS"

run_bench() {
    local name="$1"; shift
    local start=$(date +%s%N)
    "$@" "$BENCH_FILE" > /dev/null 2>&1
    local end=$(date +%s%N)
    local ms=$(( (end - start) / 1000000 ))
    echo "$name: ${ms}ms"
}

echo ""
echo "=== Benchmark Results ($RECORDS records) ==="
run_bench "Python" python3 "$ROOT/python/src/cli.py"
run_bench "C++" "$ROOT/cpp/bin/log_engine"
run_bench "Rust" "$ROOT/rust/target/release/log_engine_rust"

rm -f "$BENCH_FILE"
echo ""
echo "Done."
