"""Reference log processing engine (Python).

Streaming JSONL log analyzer that supports filtering, grouping,
aggregation, average/percentile latency, and error-frequency analysis.
All output is deterministic so it can serve as the reference for the
C++ and Rust implementations.
"""

from __future__ import annotations

import json
import math
import os
from concurrent.futures import ProcessPoolExecutor, as_completed
from dataclasses import dataclass, field
from datetime import datetime, timezone
from typing import Any, Dict, Iterable, List, Optional

DEFAULT_PERCENTILE = 95


@dataclass
class LogRecord:
    """A single parsed log record."""

    timestamp: str
    service: str
    status: int
    latency: float

    @classmethod
    def from_dict(cls, d: dict) -> "LogRecord":
        return cls(
            timestamp=d["timestamp"],
            service=d["service"],
            status=int(d["status"]),
            latency=float(d["latency"]),
        )


@dataclass
class AggregationState:
    """Accumulated aggregation state for a set of records."""

    total_records: int = 0
    latencies: List[float] = field(default_factory=list)
    error_count: int = 0
    by_service: Dict[str, Dict[str, Any]] = field(default_factory=dict)
    by_status: Dict[str, Dict[str, Any]] = field(default_factory=dict)

    def add(self, record: LogRecord) -> None:
        self.total_records += 1
        self.latencies.append(record.latency)

        if record.status >= 400:
            self.error_count += 1

        # by_service
        svc = self.by_service.setdefault(
            record.service,
            {"count": 0, "latencies": [], "errors": 0},
        )
        svc["count"] += 1
        svc["latencies"].append(record.latency)
        if record.status >= 400:
            svc["errors"] += 1

        # by_status
        st = self.by_status.setdefault(
            str(record.status),
            {"count": 0, "latencies": []},
        )
        st["count"] += 1
        st["latencies"].append(record.latency)

    def merge(self, other: "AggregationState") -> None:
        """Merge another state into this one (for concurrent reduction)."""
        self.total_records += other.total_records
        self.latencies.extend(other.latencies)
        self.error_count += other.error_count

        for svc, data in other.by_service.items():
            target = self.by_service.setdefault(
                svc, {"count": 0, "latencies": [], "errors": 0}
            )
            target["count"] += data["count"]
            target["latencies"].extend(data["latencies"])
            target["errors"] += data["errors"]

        for st, data in other.by_status.items():
            target = self.by_status.setdefault(st, {"count": 0, "latencies": []})
            target["count"] += data["count"]
            target["latencies"].extend(data["latencies"])

    def _percentile(self, values: List[float], p: float) -> float:
        """Nearest-rank percentile."""
        if not values:
            return 0.0
        sorted_vals = sorted(values)
        rank = math.ceil(p / 100.0 * len(sorted_vals))
        idx = max(0, min(rank - 1, len(sorted_vals) - 1))
        return round(sorted_vals[idx], 2)

    def _avg(self, values: List[float]) -> float:
        return round(sum(values) / len(values), 2) if values else 0.0

    def to_dict(self, percentile: float = DEFAULT_PERCENTILE) -> dict:
        filtered = self.total_records
        avg_latency = self._avg(self.latencies)
        p_latency = self._percentile(self.latencies, percentile)
        error_rate = round(self.error_count / filtered, 4) if filtered else 0.0

        by_service_out: Dict[str, dict] = {}
        for svc, data in sorted(self.by_service.items()):
            by_service_out[svc] = {
                "count": data["count"],
                "avg_latency": self._avg(data["latencies"]),
                "p95_latency": self._percentile(data["latencies"], percentile),
                "errors": data["errors"],
            }

        by_status_out: Dict[str, dict] = {}
        for st, data in sorted(self.by_status.items(), key=lambda kv: int(kv[0])):
            by_status_out[st] = {
                "count": data["count"],
                "avg_latency": self._avg(data["latencies"]),
            }

        return {
            "total_records": filtered,
            "filtered_records": filtered,
            "avg_latency": avg_latency,
            f"p{int(percentile)}_latency": p_latency,
            "error_count": self.error_count,
            "error_rate": error_rate,
            "by_service": by_service_out,
            "by_status": by_status_out,
        }


def _parse_line(line: str) -> Optional[LogRecord]:
    """Parse a single JSONL line into a LogRecord, or None if invalid."""
    line = line.strip()
    if not line:
        return None
    try:
        return LogRecord.from_dict(json.loads(line))
    except (json.JSONDecodeError, KeyError, ValueError, TypeError):
        return None


def _matches_filters(
    record: LogRecord,
    service: Optional[str],
    status: Optional[int],
    start: Optional[str],
    end: Optional[str],
) -> bool:
    if service is not None and record.service != service:
        return False
    if status is not None and record.status != status:
        return False
    if start is not None and record.timestamp < start:
        return False
    if end is not None and record.timestamp > end:
        return False
    return True


def process_file(
    path: str,
    service: Optional[str] = None,
    status: Optional[int] = None,
    start: Optional[str] = None,
    end: Optional[str] = None,
) -> AggregationState:
    """Stream a single JSONL file and return aggregation state.

    Reads line-by-line so the entire file is never loaded into memory.
    """
    state = AggregationState()
    with open(path, "r", encoding="utf-8") as fh:
        for line in fh:
            record = _parse_line(line)
            if record is None:
                continue
            if not _matches_filters(record, service, status, start, end):
                continue
            state.add(record)
    return state


def process_files_concurrent(
    paths: List[str],
    service: Optional[str] = None,
    status: Optional[int] = None,
    start: Optional[str] = None,
    end: Optional[str] = None,
    max_workers: Optional[int] = None,
) -> AggregationState:
    """Process multiple files concurrently and merge results."""
    combined = AggregationState()
    if not paths:
        return combined

    with ProcessPoolExecutor(max_workers=max_workers) as executor:
        futures = {
            executor.submit(
                process_file, path, service, status, start, end
            ): path
            for path in paths
        }
        for future in as_completed(futures):
            file_state = future.result()
            combined.merge(file_state)
    return combined


def run(
    paths: List[str],
    service: Optional[str] = None,
    status: Optional[int] = None,
    start: Optional[str] = None,
    end: Optional[str] = None,
    percentile: float = DEFAULT_PERCENTILE,
    concurrent: bool = True,
) -> dict:
    """Run the engine on one or more files and return a result dict."""
    if concurrent and len(paths) > 1:
        state = process_files_concurrent(
            paths, service, status, start, end
        )
    else:
        state = AggregationState()
        for path in paths:
            state.merge(process_file(path, service, status, start, end))
    return state.to_dict(percentile=percentile)
