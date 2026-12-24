#ifndef LOG_ENGINE_H
#define LOG_ENGINE_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct LogRecord {
    std::string timestamp;
    std::string service;
    int status;
    double latency;
};

struct ServiceStats {
    int64_t count = 0;
    std::vector<double> latencies;
    int64_t errors = 0;
};

struct StatusStats {
    int64_t count = 0;
    std::vector<double> latencies;
};

struct AggregationState {
    int64_t total_records = 0;
    std::vector<double> latencies;
    int64_t error_count = 0;
    std::map<std::string, ServiceStats> by_service;
    std::map<std::string, StatusStats> by_status;

    void add(const LogRecord& rec);
    void merge(const AggregationState& other);

    // Emit JSON string matching the Python reference output schema.
    std::string to_json(double percentile = 95.0) const;
};

// Stream a single JSONL file, applying optional filters.
AggregationState process_file(
    const std::string& path,
    std::optional<std::string> service = std::nullopt,
    std::optional<int> status = std::nullopt,
    std::optional<std::string> start = std::nullopt,
    std::optional<std::string> end = std::nullopt
);

// Process multiple files concurrently and merge results.
#include <thread>
AggregationState process_files_concurrent(
    const std::vector<std::string>& paths,
    std::optional<std::string> service = std::nullopt,
    std::optional<int> status = std::nullopt,
    std::optional<std::string> start = std::nullopt,
    std::optional<std::string> end = std::nullopt,
    size_t max_workers = 0
);

#endif // LOG_ENGINE_H
