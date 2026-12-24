#!/usr/bin/env bash
# Cross-language equivalence test harness.
# Runs all three implementations on the same inputs and diffs outputs.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TEST_DATA="$ROOT/shared/test-data"
EXPECTED="$ROOT/shared/expected-outputs"
TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT

PYTHON="$ROOT/python/src/cli.py"
CPP="$ROOT/cpp/bin/log_engine"
RUST="$ROOT/rust/target/release/log_engine_rust"

pass=0
fail=0

run_case() {
    local name="$1"; shift
    local args=("$@")

    echo "=== Test: $name ==="

    python3 "$PYTHON" "${args[@]}" > "$TMPDIR/python.json" 2>/dev/null
    "$CPP" "${args[@]}" > "$TMPDIR/cpp.json" 2>/dev/null
    "$RUST" "${args[@]}" > "$TMPDIR/rust.json" 2>/dev/null

    local ok=1
    if ! diff -q "$TMPDIR/python.json" "$TMPDIR/cpp.json" >/dev/null 2>&1; then
        echo "  FAIL: Python vs C++ differ"
        diff "$TMPDIR/python.json" "$TMPDIR/cpp.json" | head -20
        ok=0
    fi
    if ! diff -q "$TMPDIR/python.json" "$TMPDIR/rust.json" >/dev/null 2>&1; then
        echo "  FAIL: Python vs Rust differ"
        diff "$TMPDIR/python.json" "$TMPDIR/rust.json" | head -20
        ok=0
    fi

    if [ "$ok" -eq 1 ]; then
        echo "  PASS: all three implementations match"
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
    fi
}

# Check binaries exist
for bin in "$PYTHON" "$CPP" "$RUST"; do
    if [ ! -f "$bin" ] && [ ! -x "$bin" ]; then
        echo "ERROR: missing binary: $bin"
        exit 1
    fi
done

run_case "sample1 default" "$TEST_DATA/sample1.jsonl"
run_case "sample1 filtered (api, 200)" "$TEST_DATA/sample1.jsonl" --service api --status 200
run_case "sample1 filtered (database, 500)" "$TEST_DATA/sample1.jsonl" --service database --status 500
run_case "sample1 timestamp range" "$TEST_DATA/sample1.jsonl" --start "2026-12-01T10:00:02" --end "2026-12-01T10:00:05"
run_case "sample2 default" "$TEST_DATA/sample2.jsonl"
run_case "sample1+sample2 combined" "$TEST_DATA/sample1.jsonl" "$TEST_DATA/sample2.jsonl"
run_case "sample1+sample2 p99" "$TEST_DATA/sample1.jsonl" "$TEST_DATA/sample2.jsonl" --percentile 99
run_case "sample2 filtered (cache)" "$TEST_DATA/sample2.jsonl" --service cache
run_case "sample2 filtered (status 500)" "$TEST_DATA/sample2.jsonl" --status 500

echo ""
echo "Results: $pass passed, $fail failed"
if [ "$fail" -gt 0 ]; then
    exit 1
fi
