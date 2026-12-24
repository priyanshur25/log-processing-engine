# High-Performance Log Processing Engine

A streaming log analytics engine that reads JSONL server logs and performs analytical queries.
Built in three languages for comparison:

| Language | Role | Binary |
|----------|------|--------|
| **Python** | Reference implementation | `python/src/cli.py` |
| **C++** | High-performance implementation | `cpp/bin/log_engine` |
| **Rust** | Memory-safe high-performance implementation | `rust/target/release/log_engine_rust` |

All three implementations produce **equivalent outputs** for identical inputs.

## Features

- **Filtering** by service, HTTP status code, and timestamp range
- **Grouping & aggregation** by service and status code
- **Average & percentile latency** calculations (nearest-rank method)
- **Error-frequency analysis** (status >= 400)
- **Concurrent file processing** across multiple JSONL files
- **Streaming** — line-by-line I/O, never loads the full dataset into memory

## Input Format (JSONL)

```jsonl
{"timestamp":"2026-12-01T10:00:00","service":"api","status":200,"latency":120}
{"timestamp":"2026-12-01T10:00:01","service":"database","status":500,"latency":850}
```

## CLI Usage

```
log_engine <file1.jsonl> [file2.jsonl ...] [options]
```

Options:
- `--service <name>` — filter by service name
- `--status <code>` — filter by HTTP status code
- `--start <ts>` — filter timestamp >= value (ISO-8601)
- `--end <ts>` — filter timestamp <= value (ISO-8601)
- `--percentile <p>` — latency percentile (default: 95)
- `--output <file>` — write JSON to file (default: stdout)
- `--no-concurrent` — disable concurrent file processing

## Output Schema

```json
{
  "total_records": 10,
  "filtered_records": 10,
  "avg_latency": 430.5,
  "p95_latency": 1500.0,
  "error_count": 4,
  "error_rate": 0.4,
  "by_service": {
    "api": { "count": 4, "avg_latency": 500.0, "p95_latency": 1500.0, "errors": 1 }
  },
  "by_status": {
    "200": { "count": 6, "avg_latency": 167.5 }
  }
}
```

## Build & Run

### Python (no build required)
```bash
python3 python/src/cli.py shared/test-data/sample1.jsonl
```

### C++
```bash
cd cpp
SDK=$(xcrun --show-sdk-path)
g++ -std=c++17 -O2 -isysroot "$SDK" -I "$SDK/usr/include/c++/v1" \
    -o bin/log_engine src/main.cpp src/engine.cpp -I include -pthread
./bin/log_engine shared/test-data/sample1.jsonl
```

### Rust
```bash
cd rust
cargo build --release
./target/release/log_engine_rust ../shared/test-data/sample1.jsonl
```

## Cross-Language Equivalence Test

```bash
bash run_tests.sh
```

Runs all three implementations on 9 test cases and verifies identical output.

## Harbor Integration

Harbor is a CNCF container registry for storing, signing, and scanning container images.
This project includes Dockerfiles for all three implementations and a Harbor development
compose file at `harbor/docker-compose.yml`.

Typical CI/CD flow:
1. Build images: `python/Dockerfile`, `cpp/Dockerfile`, `rust/Dockerfile`
2. Push to Harbor project (e.g., `harbor.company.com/log-engine/python`)
3. Harbor scans each image for vulnerabilities (Trivy)
4. Sign images for supply-chain verification
5. Deploy only signed, vulnerability-free images

### Start Harbor locally
```bash
cd harbor
docker compose up -d
```

Then push images to `localhost:8080` (or configure your Harbor instance).

## Project Structure

```
log-processing-engine/
├── python/          # Python reference implementation
├── cpp/             # C++ high-performance implementation
├── rust/            # Rust memory-safe implementation
├── shared/          # Shared test data & expected outputs
├── harbor/          # Harbor registry configuration
├── run_tests.sh     # Cross-language equivalence tests
└── README.md
```

## License

MIT
