#include "engine.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>
#include <vector>

namespace {

std::optional<LogRecord> parse_line(const std::string& line) {
    std::string s = line;
    auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return std::nullopt;
    auto end = s.find_last_not_of(" \t\r\n");
    s = s.substr(start, end - start + 1);
    if (s.empty() || s.front() != '{' || s.back() != '}') return std::nullopt;

    LogRecord rec;
    rec.status = 0;
    rec.latency = 0.0;

    auto extract_string = [&](const char* key, std::string& out) -> bool {
        std::string search = "\"" + std::string(key) + "\"";
        size_t pos = s.find(search);
        if (pos == std::string::npos) return false;
        size_t colon = s.find(':', pos);
        if (colon == std::string::npos) return false;
        size_t q1 = s.find('"', colon + 1);
        if (q1 == std::string::npos) return false;
        size_t q2 = s.find('"', q1 + 1);
        if (q2 == std::string::npos) return false;
        out = s.substr(q1 + 1, q2 - q1 - 1);
        return true;
    };

    auto extract_int = [&](const char* key, int& out) -> bool {
        std::string search = "\"" + std::string(key) + "\"";
        size_t pos = s.find(search);
        if (pos == std::string::npos) return false;
        size_t colon = s.find(':', pos);
        if (colon == std::string::npos) return false;
        size_t p = colon + 1;
        while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
        size_t endp = p;
        while (endp < s.size() && (std::isdigit(static_cast<unsigned char>(s[endp])) || s[endp] == '-')) ++endp;
        if (endp == p) return false;
        out = std::stoi(s.substr(p, endp - p));
        return true;
    };

    auto extract_double = [&](const char* key, double& out) -> bool {
        std::string search = "\"" + std::string(key) + "\"";
        size_t pos = s.find(search);
        if (pos == std::string::npos) return false;
        size_t colon = s.find(':', pos);
        if (colon == std::string::npos) return false;
        size_t p = colon + 1;
        while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
        size_t endp = p;
        while (endp < s.size() && (std::isdigit(static_cast<unsigned char>(s[endp])) || s[endp] == '.' || s[endp] == '-' || s[endp] == 'e' || s[endp] == 'E' || s[endp] == '+')) ++endp;
        if (endp == p) return false;
        out = std::stod(s.substr(p, endp - p));
        return true;
    };

    if (!extract_string("timestamp", rec.timestamp)) return std::nullopt;
    if (!extract_string("service", rec.service)) return std::nullopt;
    if (!extract_int("status", rec.status)) return std::nullopt;
    if (!extract_double("latency", rec.latency)) return std::nullopt;

    return rec;
}

bool matches_filters(const LogRecord& rec,
                     const std::optional<std::string>& service,
                     const std::optional<int>& status,
                     const std::optional<std::string>& start,
                     const std::optional<std::string>& end) {
    if (service && rec.service != *service) return false;
    if (status && rec.status != *status) return false;
    if (start && rec.timestamp < *start) return false;
    if (end && rec.timestamp > *end) return false;
    return true;
}

double nearest_rank_percentile(const std::vector<double>& values, double p) {
    if (values.empty()) return 0.0;
    std::vector<double> sorted = values;
    std::sort(sorted.begin(), sorted.end());
    size_t n = sorted.size();
    double rank = std::ceil(p / 100.0 * static_cast<double>(n));
    size_t idx = static_cast<size_t>(rank);
    if (idx < 1) idx = 1;
    if (idx > n) idx = n;
    return sorted[idx - 1];
}

double avg_value(const std::vector<double>& values) {
    if (values.empty()) return 0.0;
    double sum = 0.0;
    for (double v : values) sum += v;
    return sum / static_cast<double>(values.size());
}

std::string format_double(double value, int precision) {
    std::ostringstream oss;
    oss << std::fixed;
    oss.precision(precision);
    oss << value;
    std::string str = oss.str();
    size_t dot = str.find('.');
    if (dot != std::string::npos) {
        size_t last = str.find_last_not_of('0');
        if (last == dot) {
            str = str.substr(0, dot) + ".0";
        } else {
            str = str.substr(0, last + 1);
        }
    }
    return str;
}

} // namespace

void AggregationState::add(const LogRecord& rec) {
    total_records++;
    latencies.push_back(rec.latency);

    if (rec.status >= 400) error_count++;

    ServiceStats& svc = by_service[rec.service];
    svc.count++;
    svc.latencies.push_back(rec.latency);
    if (rec.status >= 400) svc.errors++;

    std::string status_key = std::to_string(rec.status);
    StatusStats& st = by_status[status_key];
    st.count++;
    st.latencies.push_back(rec.latency);
}

void AggregationState::merge(const AggregationState& other) {
    total_records += other.total_records;
    latencies.insert(latencies.end(), other.latencies.begin(), other.latencies.end());
    error_count += other.error_count;

    for (const auto& kv : other.by_service) {
        ServiceStats& target = by_service[kv.first];
        target.count += kv.second.count;
        target.latencies.insert(target.latencies.end(), kv.second.latencies.begin(), kv.second.latencies.end());
        target.errors += kv.second.errors;
    }
    for (const auto& kv : other.by_status) {
        StatusStats& target = by_status[kv.first];
        target.count += kv.second.count;
        target.latencies.insert(target.latencies.end(), kv.second.latencies.begin(), kv.second.latencies.end());
    }
}

std::string AggregationState::to_json(double percentile) const {
    int64_t filtered = total_records;
    double avg_lat = avg_value(latencies);
    double p_lat = nearest_rank_percentile(latencies, percentile);
    double err_rate = filtered > 0 ? static_cast<double>(error_count) / static_cast<double>(filtered) : 0.0;

    std::ostringstream oss;
    oss << "{\n";
    oss << "  \"total_records\": " << total_records << ",\n";
    oss << "  \"filtered_records\": " << filtered << ",\n";
    oss << "  \"avg_latency\": " << format_double(avg_lat, 2) << ",\n";
    oss << "  \"p" << static_cast<int>(percentile) << "_latency\": " << format_double(p_lat, 2) << ",\n";
    oss << "  \"error_count\": " << error_count << ",\n";
    oss << "  \"error_rate\": " << format_double(err_rate, 4) << ",\n";

    oss << "  \"by_service\": {\n";
    bool first_svc = true;
    for (const auto& kv : by_service) {
        if (!first_svc) oss << ",\n";
        first_svc = false;
        const auto& data = kv.second;
        oss << "    \"" << kv.first << "\": {\n";
        oss << "      \"count\": " << data.count << ",\n";
        oss << "      \"avg_latency\": " << format_double(avg_value(data.latencies), 2) << ",\n";
        oss << "      \"p95_latency\": " << format_double(nearest_rank_percentile(data.latencies, 95.0), 2) << ",\n";
        oss << "      \"errors\": " << data.errors << "\n";
        oss << "    }";
    }
    oss << "\n  },\n";

    oss << "  \"by_status\": {\n";
    bool first_st = true;
    for (const auto& kv : by_status) {
        if (!first_st) oss << ",\n";
        first_st = false;
        const auto& data = kv.second;
        oss << "    \"" << kv.first << "\": {\n";
        oss << "      \"count\": " << data.count << ",\n";
        oss << "      \"avg_latency\": " << format_double(avg_value(data.latencies), 2) << "\n";
        oss << "    }";
    }
    oss << "\n  }\n";
    oss << "}\n";

    return oss.str();
}

AggregationState process_file(const std::string& path,
                              std::optional<std::string> service,
                              std::optional<int> status,
                              std::optional<std::string> start,
                              std::optional<std::string> end) {
    AggregationState state;
    std::ifstream fh(path);
    if (!fh.is_open()) {
        std::cerr << "Error: cannot open file: " << path << std::endl;
        return state;
    }
    std::string line;
    while (std::getline(fh, line)) {
        auto rec = parse_line(line);
        if (!rec) continue;
        if (!matches_filters(*rec, service, status, start, end)) continue;
        state.add(*rec);
    }
    return state;
}

AggregationState process_files_concurrent(const std::vector<std::string>& paths,
                                          std::optional<std::string> service,
                                          std::optional<int> status,
                                          std::optional<std::string> start,
                                          std::optional<std::string> end,
                                          size_t max_workers) {
    AggregationState combined;
    if (paths.empty()) return combined;

    size_t workers = max_workers;
    if (workers == 0 || workers > paths.size()) workers = paths.size();

    std::vector<AggregationState> results(paths.size());
    std::vector<std::thread> threads;

    for (size_t i = 0; i < paths.size(); ++i) {
        threads.emplace_back([&, i]() {
            results[i] = process_file(paths[i], service, status, start, end);
        });
        if (threads.size() >= workers || i + 1 == paths.size()) {
            for (auto& t : threads) t.join();
            threads.clear();
        }
    }

    for (size_t i = 0; i < results.size(); ++i) {
        combined.merge(results[i]);
    }
    return combined;
}
