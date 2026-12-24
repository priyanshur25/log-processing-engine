"""Command-line interface for the Python log processing engine."""

from __future__ import annotations

import argparse
import json
import sys
from typing import List, Optional

from engine import DEFAULT_PERCENTILE, run


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="High-performance log processing engine (Python reference)"
    )
    parser.add_argument(
        "files",
        nargs="+",
        help="One or more JSONL log files to process",
    )
    parser.add_argument(
        "--service",
        help="Filter by service name",
    )
    parser.add_argument(
        "--status",
        type=int,
        help="Filter by HTTP status code",
    )
    parser.add_argument(
        "--start",
        help="Filter records with timestamp >= this value (ISO-8601)",
    )
    parser.add_argument(
        "--end",
        help="Filter records with timestamp <= this value (ISO-8601)",
    )
    parser.add_argument(
        "--percentile",
        type=float,
        default=DEFAULT_PERCENTILE,
        help="Percentile for latency calculation (default: 95)",
    )
    parser.add_argument(
        "--output",
        help="Write result JSON to this file (default: stdout)",
    )
    parser.add_argument(
        "--no-concurrent",
        action="store_true",
        help="Disable concurrent file processing",
    )
    return parser


def main(argv: Optional[List[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    result = run(
        paths=args.files,
        service=args.service,
        status=args.status,
        start=args.start,
        end=args.end,
        percentile=args.percentile,
        concurrent=not args.no_concurrent,
    )

    output = json.dumps(result, indent=2)
    if args.output:
        with open(args.output, "w", encoding="utf-8") as fh:
            fh.write(output)
            fh.write("\n")
    else:
        print(output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
