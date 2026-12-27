#pragma once

#include "iowqbench/histogram.hpp"

#include <cstdint>
#include <string>

namespace iowq {

struct WorkloadStats {
    uint64_t completed_operations = 0;
    uint64_t failed_operations = 0;
    uint64_t write_operations = 0;
    uint64_t fsync_operations = 0;
    uint64_t issued_operations = 0;
    uint64_t write_bytes = 0;
    uint64_t logical_read_bytes = 0;
    uint64_t short_reads = 0;
    uint64_t short_writes = 0;
    uint64_t content_checks = 0;
    uint64_t content_mismatches = 0;
    uint64_t latency_samples = 0;
    Histogram latency_ns;
    Histogram prep_ns;
    Histogram submit_syscall_ns;
    Histogram completion_processing_ns;
    double elapsed_seconds = 0.0;
    double wall_clock_seconds = 0.0;
    bool watchdog_triggered = false;
    bool interrupted = false;
    bool bytes_limit_reached = false;
    std::string stop_reason;
    std::string error;
};

}  // namespace iowq
