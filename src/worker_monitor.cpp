#include "iowqbench/worker_monitor.hpp"

#include <dirent.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace iowq {

std::string to_string(RunPhase p) {
    switch (p) {
        case RunPhase::Setup: return "setup";
        case RunPhase::Warmup: return "warmup";
        case RunPhase::Measurement: return "measurement";
        case RunPhase::Cooldown: return "cooldown";
        case RunPhase::Shutdown: return "shutdown";
        case RunPhase::Done: return "done";
    }
    return "unknown";
}

std::string format_affinity_masks(const std::set<std::string>& masks) {
    std::string out;
    for (const auto& m : masks) {
        if (!out.empty()) out += ';';
        out += m;
    }
    return out;
}

namespace {

struct StatFields {
    bool ok = false;
    char state = '?';
    unsigned long utime = 0;
    unsigned long stime = 0;
    unsigned long long starttime = 0;
    int processor = -1;
};

StatFields read_task_stat(int tid) {
    StatFields sf;
    std::string path = "/proc/self/task/" + std::to_string(tid) + "/stat";
    std::string text = read_file(path);
    if (text.empty()) return sf;
    size_t close = text.rfind(')');
    if (close == std::string::npos || close + 2 >= text.size()) return sf;
    std::string rest = text.substr(close + 2);
    std::vector<std::string> tok = split(rest, ' ');
    // tok[0] is field 3 (state). Field 22 (starttime) is tok[19].
    // Field 39 (processor) is tok[36].
    if (tok.size() < 37) return sf;
    if (tok[0].empty()) return sf;
    sf.state = tok[0][0];
    uint64_t v = 0;
    if (parse_u64(tok[11], v)) sf.utime = static_cast<unsigned long>(v);
    if (parse_u64(tok[12], v)) sf.stime = static_cast<unsigned long>(v);
    if (parse_u64(tok[19], v)) sf.starttime = static_cast<unsigned long long>(v);
    int proc_cpu = -1;
    if (parse_int(tok[36], proc_cpu)) sf.processor = proc_cpu;
    sf.ok = true;
    return sf;
}

struct StatusFields {
    std::string cpus_allowed_list;
    uint64_t voluntary = 0;
    uint64_t nonvoluntary = 0;
    bool ok = false;
};

StatusFields read_status(int tid) {
    StatusFields sf;
    std::ifstream f("/proc/self/task/" + std::to_string(tid) + "/status");
    if (!f) return sf;
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("Cpus_allowed_list:", 0) == 0) {
            sf.cpus_allowed_list = trim(line.substr(std::string("Cpus_allowed_list:").size()));
        } else if (line.rfind("voluntary_ctxt_switches:", 0) == 0) {
            uint64_t v = 0;
            if (parse_u64(trim(line.substr(24)), v)) sf.voluntary = v;
        } else if (line.rfind("nonvoluntary_ctxt_switches:", 0) == 0) {
            uint64_t v = 0;
            if (parse_u64(trim(line.substr(27)), v)) sf.nonvoluntary = v;
        }
    }
    sf.ok = !sf.cpus_allowed_list.empty();
    return sf;
}

struct SchedStat {
    uint64_t runtime_ns = 0;
    uint64_t wait_ns = 0;
    uint64_t pcount = 0;
    bool ok = false;
};

SchedStat read_schedstat(int tid) {
    SchedStat ss;
    std::string text = read_first_line("/proc/self/task/" + std::to_string(tid) + "/schedstat");
    if (text.empty()) return ss;
    auto tok = split(text, ' ');
    if (tok.size() < 3) return ss;
    parse_u64(tok[0], ss.runtime_ns);
    parse_u64(tok[1], ss.wait_ns);
    parse_u64(tok[2], ss.pcount);
    ss.ok = true;
    return ss;
}

bool is_worker_comm(const std::string& comm, const std::string& prefix, int /*target_pid*/) {
    // io-wq names workers "iou-wrk-<pid>", where <pid> is the task that
    // created the io-wq (the process TGID for a single submitting thread, or a
    // worker thread's TID in the multi-ring configuration). Every task under
    // /proc/self/task belongs to this thread group, so matching the prefix is
    // both necessary and sufficient. task comm is limited to 15 characters.
    if (comm.rfind(prefix, 0) != 0) return false;
    for (size_t i = prefix.size(); i < comm.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(comm[i]))) return false;
    }
    return comm.size() > prefix.size();
}

}  // namespace

WorkerMonitor::WorkerMonitor(MonitorConfig cfg) : cfg_(std::move(cfg)) {
    if (cfg_.target_pid <= 0) cfg_.target_pid = static_cast<int>(getpid());
}

WorkerMonitor::~WorkerMonitor() { stop(); }

void WorkerMonitor::start() {
    std::lock_guard<std::mutex> lock(mu_);
    if (started_) return;
    started_ = true;
    stopped_ = false;
    stop_.store(false, std::memory_order_release);
    thread_ = std::thread([this] {
        if (cfg_.monitor_cpu >= 0) {
            std::string err;
            pin_current_thread(cfg_.monitor_cpu, &err);
        }
        run();
    });
}

void WorkerMonitor::set_phase(RunPhase phase) { phase_.store(phase, std::memory_order_relaxed); }

void WorkerMonitor::stop() {
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!started_ || stopped_) return;
        stopped_ = true;
        stop_.store(true, std::memory_order_release);
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void WorkerMonitor::run() {
    while (!stop_.load(std::memory_order_acquire)) {
        scan();
        std::unique_lock<std::mutex> lock(mu_);
        cv_.wait_for(lock, std::chrono::milliseconds(cfg_.poll_ms), [this] {
            return stop_.load(std::memory_order_acquire);
        });
    }
    scan();
    uint64_t now = now_monotonic_ns();
    uint64_t wall = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    RunPhase p = phase_.load(std::memory_order_relaxed);
    for (auto& [tid, rec] : live_) {
        rec.alive_at_end = true;
        rec.last_seen_ns = std::max(rec.last_seen_ns, now);
        rec.last_seen_wall_ns = std::max(rec.last_seen_wall_ns, wall);
        (void)p;
    }
}

void WorkerMonitor::observe_live(WorkerRecord& rec, int tid, unsigned long long starttime,
                                 RunPhase phase, uint64_t now, uint64_t wall_now) {
    (void)tid;
    StatFields sf = read_task_stat(rec.tid);
    StatusFields st = read_status(rec.tid);
    SchedStat ss = read_schedstat(rec.tid);
    ThreadSchedInfo ts = get_tid_sched(rec.tid);
    CpuSet mask;
    std::string aff_err;
    bool have_mask = get_tid_affinity(rec.tid, mask, &aff_err);

    bool first = rec.observed_samples == 0;
    if (first) {
        rec.starttime_ticks = starttime;
        rec.first_seen_ns = now;
        rec.first_seen_wall_ns = wall_now;
        rec.creation_phase = to_string(phase);
        rec.schedstat_runtime_ns_start = ss.runtime_ns;
        rec.schedstat_wait_ns_start = ss.wait_ns;
        rec.schedstat_pcount_start = ss.pcount;
        rec.voluntary_ctx_switches_start = st.voluntary;
        rec.nonvoluntary_ctx_switches_start = st.nonvoluntary;
    }
    rec.observed_samples++;
    rec.last_seen_ns = std::max(rec.last_seen_ns, now);
    rec.last_seen_wall_ns = std::max(rec.last_seen_wall_ns, wall_now);
    if (sf.ok) rec.last_cpu = sf.processor;
    if (ss.ok) {
        rec.schedstat_runtime_ns_start = first ? rec.schedstat_runtime_ns_start
                                               : rec.schedstat_runtime_ns_start;
        rec.cpu_time_ns = std::max(rec.cpu_time_ns, ss.runtime_ns);
        rec.schedstat_wait_ns_end = ss.wait_ns;
    } else if (sf.ok) {
        long ticks = sysconf(_SC_CLK_TCK);
        if (ticks > 0) {
            uint64_t ns = (static_cast<uint64_t>(sf.utime) + sf.stime) * 1000000000ULL /
                          static_cast<uint64_t>(ticks);
            rec.cpu_time_ns = std::max(rec.cpu_time_ns, ns);
        }
    }
    if (st.ok) {
        rec.voluntary_ctx_switches_end = st.voluntary;
        rec.nonvoluntary_ctx_switches_end = st.nonvoluntary;
    }
    if (have_mask) {
        std::string ms = mask.to_string();
        if (std::find(rec.affinity_masks.begin(), rec.affinity_masks.end(), ms) ==
            rec.affinity_masks.end()) {
            rec.affinity_masks.push_back(ms);
        }
        rec.final_affinity = ms;
        bool ok = false;
        bool narrowed = false;
        for (const auto& expected : cfg_.expected_effective_masks) {
            if (mask == expected) {
                ok = true;
                break;
            }
            if (!mask.empty() && mask.is_subset_of(expected)) {
                ok = true;
                narrowed = true;
                break;
            }
        }
        if (cfg_.expected_effective_masks.empty()) ok = true;
        if (!ok) {
            rec.affinity_ok = false;
        }
        if (narrowed) rec.affinity_narrowed = true;
    } else {
        // A worker can disappear between enumeration and sched_getaffinity.
        // Do not count a vanished TID as a mismatch.
        if (rec.final_affinity.empty()) rec.final_affinity = "unreadable";
    }
    if (ts.ok) {
        rec.policy = policy_name(ts.policy);
        rec.nice = ts.nice;
        if (cfg_.expect_producer_other_nice0) {
            const auto& allowed = cfg_.expected_nices;
            const bool nice_ok = std::find(allowed.begin(), allowed.end(), ts.nice) != allowed.end();
            if (ts.policy != SCHED_OTHER || !nice_ok) rec.policy_ok = false;
        }
    }
}

void WorkerMonitor::scan() {
    const uint64_t now = now_monotonic_ns();
    const uint64_t wall_now = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    const RunPhase phase = phase_.load(std::memory_order_relaxed);

    DIR* dir = opendir("/proc/self/task");
    if (!dir) {
        std::lock_guard<std::mutex> lock(mu_);
        scan_errors_++;
        return;
    }
    struct Seen {
        int tid;
        unsigned long long starttime;
        std::string comm;
    };
    std::vector<Seen> workers;
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        if (ent->d_name[0] < '0' || ent->d_name[0] > '9') continue;
        int tid = std::atoi(ent->d_name);
        if (tid <= 0) continue;
        std::string comm = trim(read_first_line("/proc/self/task/" + std::string(ent->d_name) + "/comm"));
        if (!is_worker_comm(comm, cfg_.worker_comm_prefix, cfg_.target_pid)) continue;
        StatFields sf = read_task_stat(tid);
        if (!sf.ok) continue;
        workers.push_back({tid, sf.starttime, comm});
    }
    closedir(dir);

    std::lock_guard<std::mutex> lock(mu_);
    scans_++;
    std::set<int> seen_tids;
    for (const auto& w : workers) {
        seen_tids.insert(w.tid);
        auto it = live_.find(w.tid);
        if (it != live_.end() && it->second.starttime_ticks != w.starttime) {
            // TID was reused by a new worker.
            maybe_record_exit(it->second, phase, now, wall_now);
            exited_.push_back(it->second);
            live_.erase(it);
            it = live_.end();
        }
        if (it == live_.end()) {
            WorkerRecord rec;
            rec.tid = w.tid;
            rec.starttime_ticks = w.starttime;
            rec.creation_phase = to_string(phase);
            rec.first_seen_ns = now;
            rec.last_seen_ns = now;
            rec.first_seen_wall_ns = wall_now;
            rec.last_seen_wall_ns = wall_now;
            // Fill observed fields before insertion.
            observe_live(rec, w.tid, w.starttime, phase, now, wall_now);
            if (rec.affinity_masks.empty()) rec.first_seen_ns = now;
            live_[w.tid] = rec;
            creations_total_++;
            if (phase == RunPhase::Measurement) creations_measurement_++;
        } else {
            observe_live(it->second, w.tid, w.starttime, phase, now, wall_now);
        }
    }
    // Detect exits for TIDs that were not seen in this snapshot.
    for (auto it = live_.begin(); it != live_.end();) {
        if (seen_tids.count(it->first) == 0) {
            maybe_record_exit(it->second, phase, now, wall_now);
            exited_.push_back(it->second);
            it = live_.erase(it);
        } else {
            ++it;
        }
    }
    int live_count = static_cast<int>(live_.size());
    peak_overall_ = std::max(peak_overall_, live_count);
    if (phase == RunPhase::Measurement) peak_measurement_ = std::max(peak_measurement_, live_count);
}

void WorkerMonitor::maybe_record_exit(WorkerRecord& rec, RunPhase p, uint64_t now,
                                      uint64_t wall_now) {
    rec.exit_observed = true;
    rec.exit_phase = to_string(p);
    rec.last_seen_ns = std::min(rec.last_seen_ns, now);
    rec.last_seen_wall_ns = std::min(rec.last_seen_wall_ns, wall_now);
    exits_total_++;
    if (p == RunPhase::Measurement) exits_measurement_++;
    else if (p == RunPhase::Warmup) exits_warmup_++;
    else if (p == RunPhase::Cooldown) exits_cooldown_++;
    else if (p == RunPhase::Shutdown) exits_shutdown_++;
}

WorkerStats WorkerMonitor::stats() const {
    std::lock_guard<std::mutex> lock(mu_);
    WorkerStats st;
    st.worker_creations = creations_measurement_;
    st.worker_exits = exits_measurement_;
    st.worker_creations_total = creations_total_;
    st.worker_exits_total = exits_total_;
    st.worker_exits_warmup = exits_warmup_;
    st.worker_exits_cooldown = exits_cooldown_;
    st.worker_exits_shutdown = exits_shutdown_;
    st.peak_workers = peak_measurement_;
    st.peak_workers_overall = peak_overall_;
    st.observed_workers_total = creations_total_;
    st.scan_errors = scan_errors_;
    st.scans = scans_;
    st.source = "procfs_snapshot";
    st.monitor_cpu = cfg_.monitor_cpu;
    st.monitor_cpu_unpinned = cfg_.monitor_cpu < 0;
    st.records = exited_;
    for (const auto& [tid, rec] : live_) {
        WorkerRecord r = rec;
        r.alive_at_end = true;
        st.records.push_back(r);
        st.alive_at_end++;
    }
    for (const auto& rec : st.records) {
        if (!rec.affinity_ok) st.affinity_mismatches++;
        if (rec.affinity_narrowed) st.affinity_narrowed++;
        if (!rec.policy_ok) st.policy_mismatches++;
        if (!rec.policy.empty()) observed_policies_.insert(rec.policy);
        if (!rec.policy.empty()) observed_nices_.insert(rec.nice);
        if (!rec.final_affinity.empty()) observed_masks_.insert(rec.final_affinity);
    }
    // observed_policies_ etc. are mutable sets populated during stats().
    st.observed_policies.assign(observed_policies_.begin(), observed_policies_.end());
    st.observed_nices.assign(observed_nices_.begin(), observed_nices_.end());
    for (const auto& m : observed_masks_) {
        CpuSet s;
        if (CpuSet::parse(m, s)) st.observed_masks.push_back(s);
    }
    return st;
}

bool WorkerMonitor::write_workers_csv(const std::string& path) const {
    WorkerStats st = stats();
    std::ofstream f(path);
    if (!f) return false;
    f << "tid,starttime_ticks,first_seen_ns,last_seen_ns,lifetime_seconds,creation_phase,"
         "exit_phase,exit_observed,alive_at_end,cpu_time_ms,policy,nice,last_cpu,"
         "affinity_ok,affinity_narrowed,affinity_masks,voluntary_ctx_switches,"
         "nonvoluntary_ctx_switches,schedstat_wait_ns_delta\n";
    for (const auto& r : st.records) {
        std::string masks;
        for (size_t i = 0; i < r.affinity_masks.size(); ++i) {
            if (i) masks += ';';
            masks += r.affinity_masks[i];
        }
        uint64_t wait_delta = r.schedstat_wait_ns_end >= r.schedstat_wait_ns_start
                                  ? r.schedstat_wait_ns_end - r.schedstat_wait_ns_start
                                  : 0;
        f << r.tid << ',' << r.starttime_ticks << ',' << r.first_seen_ns << ','
          << r.last_seen_ns << ',' << r.lifetime_seconds() << ',' << r.creation_phase << ','
          << r.exit_phase << ',' << (r.exit_observed ? 1 : 0) << ','
          << (r.alive_at_end ? 1 : 0) << ',' << (static_cast<double>(r.cpu_time_ns) / 1e6)
          << ',' << r.policy << ',' << r.nice << ',' << r.last_cpu << ','
          << (r.affinity_ok ? 1 : 0) << ',' << (r.affinity_narrowed ? 1 : 0) << ','
          << masks << ',' << r.voluntary_ctx_switches_end << ','
          << r.nonvoluntary_ctx_switches_end << ',' << wait_delta << '\n';
    }
    return static_cast<bool>(f);
}

}  // namespace iowq
