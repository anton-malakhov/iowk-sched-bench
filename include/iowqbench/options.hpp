#pragma once

#include "iowqbench/affinity.hpp"
#include "iowqbench/common.hpp"

#include <optional>
#include <string>

namespace iowq {

enum class Workload {
    CachedRead,
    MultiRing,
    WriteOnly,
    WriteFsync,
    MultiFileFsync,
    SameFileFsync,
    MixedWriteFsync,
};

enum class IoMode { Sync, Uring, ForcedAsync, Natural };
enum class CompetitorMode {
    None, Compute, Spin, Pause, Yield, ComputeYield, Sleep, Park, Adaptive
};
enum class ReadPattern { Sequential, Random };
enum class Placement { Shared, Dedicated };
enum class IowqAffinity { Io, Submitter, All, Explicit };
enum class TraceMode { Off, Perf, Bpf };
enum class MultiRingMode { Shared, Dedicated, Opportunistic };

std::string to_string(Workload w);
std::string to_string(IoMode m);
std::string to_string(CompetitorMode m);
std::string to_string(ReadPattern p);
std::string to_string(Placement p);
std::string to_string(IowqAffinity a);
std::string to_string(TraceMode t);
std::string to_string(MultiRingMode m);

bool parse_workload(const std::string& s, Workload& out);
bool parse_io_mode(const std::string& s, IoMode& out);
bool parse_competitor_mode(const std::string& s, CompetitorMode& out);
bool parse_read_pattern(const std::string& s, ReadPattern& out);
bool parse_placement(const std::string& s, Placement& out);
bool parse_iowq_affinity(const std::string& s, IowqAffinity& out);
bool parse_trace_mode(const std::string& s, TraceMode& out);
bool parse_multi_ring_mode(const std::string& s, MultiRingMode& out);

inline bool is_write_workload(Workload w) {
    return w == Workload::WriteOnly || w == Workload::WriteFsync ||
           w == Workload::MultiFileFsync || w == Workload::SameFileFsync ||
           w == Workload::MixedWriteFsync;
}

inline bool is_cached_read_workload(Workload w) {
    return w == Workload::CachedRead || w == Workload::MultiRing;
}

struct Config {
    bool inspect = false;
    bool inspect_json = false;
    bool help = false;
    bool version = false;

    Workload workload = Workload::CachedRead;
    IoMode io_mode = IoMode::Uring;
    bool io_mode_set = false;
    ReadPattern read_pattern = ReadPattern::Sequential;
    uint64_t seed = 1;
    std::string submission_mode = "batch";
    int queue_depth = 1;
    int block_size = 4096;

    int producer_cpu = -1;
    int io_cpu = -1;
    int competitor_cpu = -1;
    int control_cpu = -1;
    int competitor_mode = -1;  // internal CompetitorMode
    std::string competitor_policy = "OTHER";
    int competitor_nice = 0;
    double duty_cycle = 100.0;
    int burst_us = 100;
    int sleep_us = 1000;
    int spin_us = 100;
    int adaptive_notify_every = 1;
    Placement placement = Placement::Shared;
    bool placement_set = false;

    IowqAffinity iowq_affinity = IowqAffinity::Io;
    std::string iowq_affinity_text = "io";
    CpuSet explicit_iowq_cpus;
    int bounded_worker_limit = 0;    // 0 = leave unchanged
    int unbounded_worker_limit = 0;  // 0 = leave unchanged

    double warmup_seconds = 5.0;
    double measurement_seconds = 30.0;
    double cooldown_seconds = 0.0;
    int repetition = 1;
    double watchdog_seconds = 30.0;
    int worker_poll_ms = 25;
    int sample_every = 1;

    int file_size_mib = 0;  // 0 = workload default (read 64, write 16)
    int file_count = 1;
    int fsync_frequency = 16;
    bool allow_write_tests = false;
    std::string test_directory;
    uint64_t max_write_bytes = 8ULL * 1024 * 1024 * 1024;
    double burst_seconds = 0.0;
    double idle_seconds = 0.0;

    std::string suite = "single";
    std::string run_id;
    std::string output_dir = "results";
    std::string config_id;
    std::string config_label;
    std::string baseline_id;
    std::string machine_id;
    std::string git_commit;
    std::string binary_sha256;
    std::string work_dir;
    std::string compiler_version;
    std::string liburing_version;

    TraceMode trace = TraceMode::Off;
    int startup_delay_ms = 0;

    int workers = 4;
    MultiRingMode multi_ring_mode = MultiRingMode::Shared;
    int app_burst_units = 50;
    bool allow_smt_sharing = false;
    std::string core_class = "auto";

    int effective_file_size_mib() const {
        if (file_size_mib > 0) return file_size_mib;
        return is_write_workload(workload) ? 16 : 64;
    }
};

struct ParseResult {
    bool ok = false;
    bool exit_early = false;  // help/version
    int exit_code = 0;
    std::string error;
    Config config;
};

ParseResult parse_cli(int argc, char** argv);
std::string usage_text();
std::string version_text();
bool validate_config(Config& cfg, std::string* error, std::vector<std::string>* warnings);

}  // namespace iowq
