#!/usr/bin/env python3
"""Generate large JSONL test files for benchmarking."""
import json
import random
import sys
import argparse

SERVICES = ["api", "database", "auth", "cache", "payment"]
STATUSES = [200, 201, 400, 401, 403, 404, 500, 502, 503]

def generate(path, num_records, seed=42):
    random.seed(seed)
    base_ts = "2026-12-01T10:00:00"
    with open(path, "w") as f:
        for i in range(num_records):
            sec = i % 60
            ts = f"2026-12-01T10:00:{sec:02d}"
            rec = {
                "timestamp": ts,
                "service": random.choice(SERVICES),
                "status": random.choice(STATUSES),
                "latency": random.randint(10, 5000),
            }
            f.write(json.dumps(rec) + "\n")
    print(f"Generated {num_records} records -> {path}")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", help="Output JSONL file path")
    parser.add_argument("-n", "--num-records", type=int, default=10000)
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()
    generate(args.output, args.num_records, args.seed)
