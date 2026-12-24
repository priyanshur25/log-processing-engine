#include "engine.h"

#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static void print_usage(const char* prog) {
    std::cerr << "Usage: " << prog << " <file1.jsonl> [file2.jsonl ...]\n"
              << "Options:\n"
              << "  --service <name>   Filter by service name\n"
              << "  --status <code>    Filter by HTTP status code\n"
              << "  --start <ts>       Filter timestamp >= (ISO-8601)\n"
              << "  --end <ts>         Filter timestamp <= (ISO-8601)\n"
              << "  --percentile <p>   Latency percentile (default: 95)\n"
              << "  --output <file>    Write JSON to file (default: stdout)\n"
              << "  --no-concurrent    Disable concurrent file processing\n";
}

int main(int argc, char** argv) {
    std::vector<std::string> files;
    std::optional<std::string> service;
    std::optional<int> status;
    std::optional<std::string> start_ts;
    std::optional<std::string> end_ts;
    double percentile = 95.0;
    std::optional<std::string> output_file;
    bool concurrent = true;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--service" && i + 1 < argc) { service = argv[++i]; }
        else if (arg == "--status" && i + 1 < argc) { status = std::stoi(argv[++i]); }
        else if (arg == "--start" && i + 1 < argc) { start_ts = argv[++i]; }
        else if (arg == "--end" && i + 1 < argc) { end_ts = argv[++i]; }
        else if (arg == "--percentile" && i + 1 < argc) { percentile = std::stod(argv[++i]); }
        else if (arg == "--output" && i + 1 < argc) { output_file = argv[++i]; }
        else if (arg == "--no-concurrent") { concurrent = false; }
        else if (arg == "--help" || arg == "-h") { print_usage(argv[0]); return 0; }
        else { files.push_back(arg); }
    }

    if (files.empty()) {
        print_usage(argv[0]);
        return 1;
    }

    AggregationState state;
    if (concurrent && files.size() > 1) {
        state = process_files_concurrent(files, service, status, start_ts, end_ts);
    } else {
        for (const auto& f : files) {
            state.merge(process_file(f, service, status, start_ts, end_ts));
        }
    }

    std::string json = state.to_json(percentile);

    if (output_file) {
        std::ofstream out(*output_file);
        if (!out) {
            std::cerr << "Error: cannot write to " << *output_file << std::endl;
            return 1;
        }
        out << json;
    } else {
        std::cout << json;
    }
    return 0;
}
