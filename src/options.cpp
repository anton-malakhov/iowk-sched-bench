#include "iowqbench/options.hpp"

#include "iowqbench/affinity.hpp"
#include <liburing/io_uring_version.h>

#include <sys/utsname.h>

namespace iowq {

std::string to_string(Workload w) {
    switch (w) {
        case Workload::CachedRead: return "cached-read";
        case Workload::MultiRing: return "multi-ring";
        case Workload::WriteOnly: return "write-only";
        case Workload::WriteFsync: return "write-fsync";
        case Workload::MultiFileFsync: return "multi-file-fsync";
        case Workload::SameFileFsync: return "same-file-fsync";
        case Workload::MixedWriteFsync: return "mixed-write-fsync";
    }
    return "unknown";
}

std::string to_string(IoMode m) {
    switch (m) {
        case IoMode::Sync: return "sync";
        case IoMode::Uring: return "uring";
        case IoMode::ForcedAsync: return "forced-async";
        case IoMode::Natural: return "natural";
    }
    return "unknown";
}

std::string to_string(CompetitorMode m) {
    switch (m) {
        case CompetitorMode::None: return "none";
        case CompetitorMode::Compute: return "compute";
        case CompetitorMode::Spin: return "spin";
        case CompetitorMode::Pause: return "pause";
        case CompetitorMode::Yield: return "yield";
        case CompetitorMode::ComputeYield: return "compute-yield";
        case CompetitorMode::Sleep: return "sleep";
        case CompetitorMode::Park: return "park";
        case CompetitorMode::Adaptive: return "adaptive";
    }
    return "unknown";
}

std::string to_string(ReadPattern p) {
    return p == ReadPattern::Random ? "random" : "sequential";
}
std::string to_string(Placement p) {
    return p == Placement::Dedicated ? "dedicated" : "shared";
}
std::string to_string(IowqAffinity a) {
    switch (a) {
        case IowqAffinity::Io: return "io";
        case IowqAffinity::Submitter: return "submitter";
        case IowqAffinity::All: return "all";
        case IowqAffinity::Explicit: return "explicit";
    }
    return "unknown";
}
std::string to_string(TraceMode t) {
    switch (t) {
        case TraceMode::Off: return "off";
        case TraceMode::Perf: return "perf";
        case TraceMode::Bpf: return "bpf";
    }
    return "unknown";
}
std::string to_string(MultiRingMode m) {
    switch (m) {
        case MultiRingMode::Shared: return "shared";
        case MultiRingMode::Dedicated: return "dedicated";
        case MultiRingMode::Opportunistic: return "opportunistic";
    }
    return "unknown";
}

bool parse_workload(const std::string& s, Workload& out) {
    const std::string l = lower(trim(s));
    if (l == "cached-read" || l == "cached_read" || l == "read") out = Workload::CachedRead;
    else if (l == "multi-ring" || l == "multi_ring") out = Workload::MultiRing;
    else if (l == "write-only" || l == "write_only") out = Workload::WriteOnly;
    else if (l == "write-fsync" || l == "write_fsync") out = Workload::WriteFsync;
    else if (l == "multi-file-fsync" || l == "multi_file_fsync") out = Workload::MultiFileFsync;
    else if (l == "same-file-fsync" || l == "same_file_fsync") out = Workload::SameFileFsync;
    else if (l == "mixed-write-fsync" || l == "mixed_write_fsync") out = Workload::MixedWriteFsync;
    else return false;
    return true;
}

bool parse_io_mode(const std::string& s, IoMode& out) {
    const std::string l = lower(trim(s));
    if (l == "sync" || l == "pread" || l == "synchronous") out = IoMode::Sync;
    else if (l == "uring" || l == "io_uring" || l == "ordinary") out = IoMode::Uring;
    else if (l == "forced-async" || l == "forced_async" || l == "async") out = IoMode::ForcedAsync;
    else if (l == "natural" || l == "natural-async" || l == "natural_async") out = IoMode::Natural;
    else return false;
    return true;
}

bool parse_competitor_mode(const std::string& s, CompetitorMode& out) {
    const std::string l = lower(trim(s));
    if (l == "none" || l == "off") out = CompetitorMode::None;
    else if (l == "compute") out = CompetitorMode::Compute;
    else if (l == "spin") out = CompetitorMode::Spin;
    else if (l == "pause") out = CompetitorMode::Pause;
    else if (l == "yield") out = CompetitorMode::Yield;
    else if (l == "compute-yield" || l == "compute_yield") out = CompetitorMode::ComputeYield;
    else if (l == "sleep") out = CompetitorMode::Sleep;
    else if (l == "park") out = CompetitorMode::Park;
    else if (l == "adaptive") out = CompetitorMode::Adaptive;
    else return false;
    return true;
}

bool parse_read_pattern(const std::string& s, ReadPattern& out) {
    const std::string l = lower(trim(s));
    if (l == "sequential" || l == "seq") out = ReadPattern::Sequential;
    else if (l == "random" || l == "rand") out = ReadPattern::Random;
    else return false;
    return true;
}

bool parse_placement(const std::string& s, Placement& out) {
    const std::string l = lower(trim(s));
    if (l == "shared") out = Placement::Shared;
    else if (l == "dedicated") out = Placement::Dedicated;
    else return false;
    return true;
}

bool parse_iowq_affinity(const std::string& s, IowqAffinity& out) {
    const std::string l = lower(trim(s));
    if (l == "io") out = IowqAffinity::Io;
    else if (l == "submitter") out = IowqAffinity::Submitter;
    else if (l == "all") out = IowqAffinity::All;
    else out = IowqAffinity::Explicit;
    return true;
}

bool parse_trace_mode(const std::string& s, TraceMode& out) {
    const std::string l = lower(trim(s));
    if (l == "off" || l == "none") out = TraceMode::Off;
    else if (l == "perf") out = TraceMode::Perf;
    else if (l == "bpf" || l == "ebpf" || l == "bpftrace") out = TraceMode::Bpf;
    else return false;
    return true;
}

bool parse_multi_ring_mode(const std::string& s, MultiRingMode& out) {
    const std::string l = lower(trim(s));
    if (l == "shared") out = MultiRingMode::Shared;
    else if (l == "dedicated") out = MultiRingMode::Dedicated;
    else if (l == "opportunistic") out = MultiRingMode::Opportunistic;
    else return false;
    return true;
}

std::string usage_text() {
    return R"(iowq-bench: io_uring io-wq scheduling microbenchmark

Usage:
  iowq-bench --inspect [--json]
  iowq-bench --workload cached-read --io-mode forced-async \
      --producer-cpu 2 --io-cpu 4 --competitor-cpu 4 \
      --competitor-mode compute --competitor-nice 0 \
      --queue-depth 1 --block-size 4096 \
      --warmup 5 --duration 30 --output results/

Workloads:
  cached-read | multi-ring | write-only | write-fsync | multi-file-fsync |
  same-file-fsync | mixed-write-fsync

I/O modes:
  read:  sync | uring | forced-async
  write: natural | forced-async

Placement and competitor:
  --producer-cpu N        CPU for the submitting producer thread
  --io-cpu N              CPU for io-wq workers (default I/O affinity)
  --competitor-cpu N      CPU for the synthetic competitor
  --control-cpu N         Dedicated control CPU (competitor when --placement dedicated)
  --placement shared|dedicated  (default shared when competitor is active)
  --competitor-mode MODE  none|compute|spin|pause|yield|compute-yield|sleep|park|adaptive
  --competitor-policy P   OTHER|BATCH|IDLE (default OTHER)
  --competitor-nice N     0..19 (default 0; not applicable to SCHED_IDLE)
  --duty-cycle PCT        0..100 target competitor CPU duty cycle (default 100)
  --burst-us N            CPU-time burst in microseconds (default 100)
  --sleep-us N            Sleep duration for sleep mode (default 1000)
  --spin-us N             Adaptive spin bound in microseconds (default 100)
  --adaptive-notify-every N  Producer notifications per N completions (default 1)
  --iowq-affinity SPEC    io|submitter|all|CPU_LIST (default io)
  --bounded-worker-limit N    0 leaves unchanged; otherwise bounded pool limit
  --unbounded-worker-limit N  0 leaves unchanged; otherwise unbounded pool limit

Workload parameters:
  --queue-depth N         Outstanding requests (default 1)
  --block-size N          Request size in bytes (default 4096)
  --submission-mode batch|continuous  Cached async reads (default batch)
  --read-mode seq|random  Read offset pattern (default seq)
  --seed N                Seed (default 1)
  --file-size-mib N       Read file default 64 MiB; write file default 16 MiB
  --file-count N          Files for write workloads (default 1)
  --fsync-frequency N     Writes per fsync interval (default 16)
  --sample-every N        Record every Nth latency sample (default 1)
  --worker-poll-ms N      Procfs worker scan interval (default 25)
  --watchdog-seconds S    Stall watchdog (default 30; 0 disables)
  --burst-seconds S       Active interval in alternating churn pattern
  --idle-seconds S        Idle interval in alternating churn pattern (>0 enables)

Write test safety (explicit opt-in):
  --allow-write-tests     Required for all write/fsync workloads
  --test-directory PATH   Existing directory in which a private subdirectory is made
  --max-write-bytes N     Hard cap on bytes submitted (default 8 GiB)

Multi-ring:
  --workers N             Number of applications/cores (default 4)
  --multi-ring-mode shared|dedicated|opportunistic
  --app-burst-units N     Compute work units between ring service (default 50)

Timing, output and provenance:
  --warmup S              Warm-up seconds (default 5)
  --duration S            Measurement seconds (default 30)
  --cooldown S            Cooldown seconds after measurement (default 0)
  --repetition N          Repetition label stored in the record (default 1)
  --suite NAME            Suite name stored in the record (default single)
  --run-id ID             Unique run identifier (default generated; never overwrites)
  --output DIR            Results root (default results)
  --config-id ID          Suite configuration identifier (e.g. B)
  --config-label TEXT     Human-readable configuration label
  --baseline-id ID        Baseline configuration id for paired analysis
  --machine-id ID         Override machine identifier
  --git-commit SHA        Override benchmark git commit
  --binary-sha256 HEX     Override binary SHA-256
  --trace off|perf|bpf    Trace provenance/collector mode (default off)
  --startup-delay-ms N    Delay before workload start (trace collector attach)
  --core-class auto|smt|single  Core class preferred for auto placement
  --allow-smt-sharing     Permit SMT sibling collisions (not for primary runs)
  --work-dir PATH         Directory for temporary cached-read file
  --json                  JSON output for --inspect
  --help, --version
)";
}

std::string version_text() {
    return "iowq-bench 0.1.0 (liburing " +
           std::to_string(IO_URING_VERSION_MAJOR) + "." +
           std::to_string(IO_URING_VERSION_MINOR) + ")";
}

ParseResult parse_cli(int argc, char** argv) {
    ParseResult res;
    Config& c = res.config;
    c.competitor_mode = static_cast<int>(CompetitorMode::None);
    c.compiler_version =
#ifdef __clang__
        std::string("clang ") + __clang_version__;
#else
        std::string("g++ ") + __VERSION__;
#endif
    c.liburing_version = std::to_string(IO_URING_VERSION_MAJOR) + "." +
                         std::to_string(IO_URING_VERSION_MINOR);

    auto need_value = [&](int& i, const std::string& opt, std::string& out) -> bool {
        if (i + 1 >= argc) {
            res.error = "option " + opt + " requires a value";
            return false;
        }
        out = argv[++i];
        return true;
    };
    auto parse_int_opt = [&](int& i, const std::string& opt, int& dst) -> bool {
        std::string v;
        if (!need_value(i, opt, v)) return false;
        if (!parse_int(v, dst)) {
            res.error = "invalid integer for " + opt + ": " + v;
            return false;
        }
        return true;
    };
    auto parse_double_opt = [&](int& i, const std::string& opt, double& dst) -> bool {
        std::string v;
        if (!need_value(i, opt, v)) return false;
        if (!parse_double(v, dst)) {
            res.error = "invalid number for " + opt + ": " + v;
            return false;
        }
        return true;
    };

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        std::string value;
        bool has_inline = false;
        size_t eq = arg.find('=');
        if (arg.rfind("--", 0) == 0 && eq != std::string::npos) {
            value = arg.substr(eq + 1);
            arg = arg.substr(0, eq);
            has_inline = true;
        }
        auto take = [&](std::string& out) -> bool {
            if (has_inline) { out = value; return true; }
            return need_value(i, arg, out);
        };
        auto take_int = [&](int& dst) -> bool {
            std::string v;
            if (!take(v)) return false;
            if (!parse_int(v, dst)) {
                res.error = "invalid integer for " + arg + ": " + v;
                return false;
            }
            return true;
        };
        auto take_double = [&](double& dst) -> bool {
            std::string v;
            if (!take(v)) return false;
            if (!parse_double(v, dst)) {
                res.error = "invalid number for " + arg + ": " + v;
                return false;
            }
            return true;
        };
        auto take_u64 = [&](uint64_t& dst) -> bool {
            std::string v;
            if (!take(v)) return false;
            if (!parse_u64(v, dst)) {
                res.error = "invalid unsigned integer for " + arg + ": " + v;
                return false;
            }
            return true;
        };

        bool ok = true;
        if (arg == "--inspect") c.inspect = true;
        else if (arg == "--json") c.inspect_json = true;
        else if (arg == "--help" || arg == "-h") { c.help = true; }
        else if (arg == "--version") c.version = true;
        else if (arg == "--workload") {
            std::string v; ok = take(v);
            if (ok && !parse_workload(v, c.workload)) { res.error = "unknown workload: " + v; ok = false; }
        } else if (arg == "--io-mode") {
            std::string v; ok = take(v);
            if (ok && !parse_io_mode(v, c.io_mode)) { res.error = "unknown io mode: " + v; ok = false; }
            else if (ok) c.io_mode_set = true;
        } else if (arg == "--producer-cpu") ok = take_int(c.producer_cpu);
        else if (arg == "--io-cpu") ok = take_int(c.io_cpu);
        else if (arg == "--competitor-cpu") ok = take_int(c.competitor_cpu);
        else if (arg == "--control-cpu") ok = take_int(c.control_cpu);
        else if (arg == "--placement") {
            std::string v; ok = take(v);
            if (ok && !parse_placement(v, c.placement)) { res.error = "unknown placement: " + v; ok = false; }
            else if (ok) c.placement_set = true;
        } else if (arg == "--competitor-mode") {
            std::string v; CompetitorMode m;
            ok = take(v);
            if (ok && !parse_competitor_mode(v, m)) { res.error = "unknown competitor mode: " + v; ok = false; }
            else if (ok) c.competitor_mode = static_cast<int>(m);
        } else if (arg == "--competitor-policy") ok = take(c.competitor_policy);
        else if (arg == "--competitor-nice") ok = take_int(c.competitor_nice);
        else if (arg == "--duty-cycle") ok = take_double(c.duty_cycle);
        else if (arg == "--burst-us") ok = take_int(c.burst_us);
        else if (arg == "--sleep-us") ok = take_int(c.sleep_us);
        else if (arg == "--spin-us") ok = take_int(c.spin_us);
        else if (arg == "--adaptive-notify-every") ok = take_int(c.adaptive_notify_every);
        else if (arg == "--iowq-affinity") {
            std::string v; ok = take(v);
            if (ok) {
                c.iowq_affinity_text = v;
                parse_iowq_affinity(v, c.iowq_affinity);
                if (c.iowq_affinity == IowqAffinity::Explicit) {
                    std::string err;
                    if (!CpuSet::parse(v, c.explicit_iowq_cpus, &err)) {
                        res.error = "invalid --iowq-affinity CPU list '" + v + "': " + err;
                        ok = false;
                    }
                }
            }
        } else if (arg == "--bounded-worker-limit") ok = take_int(c.bounded_worker_limit);
        else if (arg == "--unbounded-worker-limit") ok = take_int(c.unbounded_worker_limit);
        else if (arg == "--submission-mode") ok = take(c.submission_mode);
        else if (arg == "--queue-depth") ok = take_int(c.queue_depth);
        else if (arg == "--block-size") ok = take_int(c.block_size);
        else if (arg == "--read-mode") {
            std::string v; ok = take(v);
            if (ok && !parse_read_pattern(v, c.read_pattern)) { res.error = "unknown read mode: " + v; ok = false; }
        } else if (arg == "--seed") ok = take_u64(c.seed);
        else if (arg == "--file-size-mib") ok = take_int(c.file_size_mib);
        else if (arg == "--file-count") ok = take_int(c.file_count);
        else if (arg == "--fsync-frequency") ok = take_int(c.fsync_frequency);
        else if (arg == "--warmup") ok = take_double(c.warmup_seconds);
        else if (arg == "--duration" || arg == "--measurement") ok = take_double(c.measurement_seconds);
        else if (arg == "--cooldown") ok = take_double(c.cooldown_seconds);
        else if (arg == "--repetition") ok = take_int(c.repetition);
        else if (arg == "--watchdog-seconds") ok = take_double(c.watchdog_seconds);
        else if (arg == "--worker-poll-ms") ok = take_int(c.worker_poll_ms);
        else if (arg == "--sample-every") ok = take_int(c.sample_every);
        else if (arg == "--burst-seconds") ok = take_double(c.burst_seconds);
        else if (arg == "--idle-seconds") ok = take_double(c.idle_seconds);
        else if (arg == "--allow-write-tests") c.allow_write_tests = true;
        else if (arg == "--test-directory") ok = take(c.test_directory);
        else if (arg == "--max-write-bytes") ok = take_u64(c.max_write_bytes);
        else if (arg == "--suite") ok = take(c.suite);
        else if (arg == "--run-id") ok = take(c.run_id);
        else if (arg == "--output") ok = take(c.output_dir);
        else if (arg == "--config-id") ok = take(c.config_id);
        else if (arg == "--config-label") ok = take(c.config_label);
        else if (arg == "--baseline-id") ok = take(c.baseline_id);
        else if (arg == "--machine-id") ok = take(c.machine_id);
        else if (arg == "--git-commit") ok = take(c.git_commit);
        else if (arg == "--binary-sha256") ok = take(c.binary_sha256);
        else if (arg == "--work-dir") ok = take(c.work_dir);
        else if (arg == "--startup-delay-ms") ok = take_int(c.startup_delay_ms);
        else if (arg == "--trace") {
            std::string v; ok = take(v);
            if (ok && !parse_trace_mode(v, c.trace)) { res.error = "unknown trace mode: " + v; ok = false; }
        } else if (arg == "--workers") ok = take_int(c.workers);
        else if (arg == "--multi-ring-mode") {
            std::string v; ok = take(v);
            if (ok && !parse_multi_ring_mode(v, c.multi_ring_mode)) { res.error = "unknown multi-ring mode: " + v; ok = false; }
        } else if (arg == "--app-burst-units") ok = take_int(c.app_burst_units);
        else if (arg == "--allow-smt-sharing") c.allow_smt_sharing = true;
        else if (arg == "--core-class") ok = take(c.core_class);
        else if (arg == "--no-cleanup") { /* accepted for operator recovery; normal cleanup remains default */ }
        else {
            res.error = "unknown option: " + arg;
            ok = false;
        }
        if (!ok) return res;
    }
    if (c.help || c.version) {
        res.ok = true;
        res.exit_early = true;
        return res;
    }
    if (c.inspect) {
        res.ok = true;
        return res;
    }
    std::string err;
    std::vector<std::string> warnings;
    if (!validate_config(c, &err, &warnings)) {
        res.error = err;
        return res;
    }
    res.ok = true;
    return res;
}

static std::string default_machine_id() {
    struct utsname uts {};
    std::string host = "unknown";
    if (uname(&uts) == 0) host = uts.nodename;
    std::string mid = trim(read_first_line("/etc/machine-id"));
    if (mid.empty()) mid = trim(read_first_line("/var/lib/dbus/machine-id"));
    std::string suffix = mid.size() >= 12 ? mid.substr(0, 12) : (mid.empty() ? "nomachineid" : mid);
    return sanitize_id(host) + "-" + sanitize_id(suffix);
}

bool validate_config(Config& c, std::string* error, std::vector<std::string>* warnings) {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };

    if (c.workload == Workload::MultiRing) {
        if (!c.io_mode_set) c.io_mode = IoMode::ForcedAsync;
    }
    if (is_write_workload(c.workload)) {
        if (!c.io_mode_set) c.io_mode = IoMode::Natural;
    }
    if (c.competitor_mode < 0) c.competitor_mode = static_cast<int>(CompetitorMode::None);
    const auto cmode = static_cast<CompetitorMode>(c.competitor_mode);

    if (c.submission_mode != "batch" && c.submission_mode != "continuous")
        return fail("--submission-mode must be batch or continuous");
    if (c.submission_mode == "continuous" &&
        (c.workload != Workload::CachedRead || c.io_mode == IoMode::Sync))
        return fail("continuous submission requires asynchronous cached reads");
    if (c.queue_depth < 1 || c.queue_depth > 4096)
        return fail("--queue-depth must be in [1, 4096]");
    if (c.block_size < 1 || c.block_size > 1024 * 1024)
        return fail("--block-size must be in [1, 1048576]");
    if (c.block_size > 0 && c.block_size % 512 != 0 && warnings)
        warnings->push_back("block size is not a multiple of 512 bytes");

    if (c.workload == Workload::CachedRead) {
        if (!(c.io_mode == IoMode::Sync || c.io_mode == IoMode::Uring ||
              c.io_mode == IoMode::ForcedAsync))
            return fail("cached-read supports --io-mode sync|uring|forced-async");
        if (c.io_mode == IoMode::Sync && c.queue_depth != 1)
            return fail("synchronous pread mode requires --queue-depth 1");
        if (c.file_count != 1) return fail("cached-read requires --file-count 1");
    } else if (c.workload == Workload::MultiRing) {
        if (c.io_mode != IoMode::ForcedAsync)
            return fail("multi-ring supports forced-async cached reads only");
        if (c.workers < 2) return fail("--workers must be >= 2 for multi-ring");
    } else {
        if (!c.allow_write_tests)
            return fail("write/fsync workloads require explicit opt-in: --allow-write-tests");
        if (c.test_directory.empty())
            return fail("write/fsync workloads require --test-directory PATH (an existing directory)");
        if (!(c.io_mode == IoMode::Natural || c.io_mode == IoMode::ForcedAsync))
            return fail("write workloads support --io-mode natural|forced-async");
        if (c.file_count < 1 || c.file_count > 64)
            return fail("--file-count must be in [1, 64]");
        if (c.fsync_frequency < 1 || c.fsync_frequency > 1024)
            return fail("--fsync-frequency must be in [1, 1024]");
        if (c.workload == Workload::SameFileFsync && c.file_count != 1)
            return fail("same-file-fsync requires --file-count 1");
        if (c.workload == Workload::MultiFileFsync && c.file_count < 2 && warnings)
            warnings->push_back("multi-file-fsync with one file does not exercise concurrency across files");
        if (c.max_write_bytes == 0) return fail("--max-write-bytes must be > 0");
    }

    int fsmib = c.effective_file_size_mib();
    if (fsmib < 1 || fsmib > 4096) return fail("--file-size-mib must be in [1, 4096]");
    if (is_write_workload(c.workload) && fsmib > 64)
        return fail("write test file size is capped at 64 MiB per file");
    if (static_cast<uint64_t>(c.block_size) > static_cast<uint64_t>(fsmib) * 1024ULL * 1024ULL)
        return fail("--block-size exceeds file size");

    if (c.warmup_seconds < 0 || c.measurement_seconds <= 0 || c.cooldown_seconds < 0)
        return fail("warmup/cooldown must be >= 0 and duration must be > 0");
    if (c.watchdog_seconds < 0) return fail("--watchdog-seconds must be >= 0");
    if (c.worker_poll_ms < 1 || c.worker_poll_ms > 10000)
        return fail("--worker-poll-ms must be in [1, 10000]");
    if (c.sample_every < 1) return fail("--sample-every must be >= 1");
    if (c.repetition < 1) return fail("--repetition must be >= 1");
    if (c.startup_delay_ms < 0) return fail("--startup-delay-ms must be >= 0");
    if ((c.burst_seconds > 0) != (c.idle_seconds > 0))
        return fail("--burst-seconds and --idle-seconds must both be set (> 0) or both omitted");
    if (c.burst_seconds < 0 || c.idle_seconds < 0)
        return fail("burst/idle intervals must be >= 0");

    if (c.competitor_nice < 0 || c.competitor_nice > 19)
        return fail("--competitor-nice must be in [0, 19] (negative nice requires privileges and is out of scope)");
    int pol = SCHED_OTHER;
    if (!parse_policy(c.competitor_policy, pol))
        return fail("--competitor-policy must be OTHER, BATCH or IDLE");
    if (c.duty_cycle < 0.0 || c.duty_cycle > 100.0)
        return fail("--duty-cycle must be in [0, 100]");
    if (c.burst_us < 1 || c.burst_us > 1000000) return fail("--burst-us must be in [1, 1000000]");
    if (c.sleep_us < 1 || c.sleep_us > 10000000) return fail("--sleep-us must be in [1, 10000000]");
    if (c.spin_us < 1 || c.spin_us > 10000000) return fail("--spin-us must be in [1, 10000000]");
    if (c.adaptive_notify_every < 1 || c.adaptive_notify_every > 1000000)
        return fail("--adaptive-notify-every must be in [1, 1000000]");
    if (c.bounded_worker_limit < 0 || c.unbounded_worker_limit < 0)
        return fail("worker limits must be 0 (unchanged) or > 0");
    if (cmode == CompetitorMode::None) {
        // No competitor thread; placement is not meaningful.
    } else if (c.workload == Workload::MultiRing) {
        return fail("multi-ring does not use --competitor-mode; application computation is built into the workers");
    }

    if (c.competitor_cpu >= 0 && c.placement_set) {
        // Resolved later once io_cpu is known; check obvious contradiction in engine.
    }
    if (c.control_cpu >= 0 && c.placement == Placement::Shared && c.placement_set && warnings)
        warnings->push_back("--control-cpu is ignored with --placement shared");

    if (c.workers > 64) return fail("--workers must be <= 64");
    if (c.app_burst_units < 0 || c.app_burst_units > 1000000)
        return fail("--app-burst-units must be in [0, 1000000]");
    if (c.core_class != "auto" && c.core_class != "smt" && c.core_class != "single")
        return fail("--core-class must be auto, smt or single");

    if (c.suite.empty()) c.suite = "single";
    if (c.run_id.empty()) {
        c.run_id = sanitize_id(c.suite) + "-" + compact_utc_now() + "-" +
                   std::to_string(static_cast<long>(::getpid()));
    }
    if (c.machine_id.empty()) c.machine_id = default_machine_id();
    if (c.git_commit.empty()) c.git_commit = "unknown";
    return true;
}

}  // namespace iowq
