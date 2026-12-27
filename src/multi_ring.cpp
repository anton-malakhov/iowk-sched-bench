#include "iowqbench/multi_ring.hpp"

#include "iowqbench/json.hpp"
#include "iowqbench/system_info.hpp"

#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace iowq {

namespace {

inline uint8_t read_pattern_byte(uint64_t off) {
    uint64_t x = off * 1315423911ULL + (off >> 7) * 2654435761ULL + 0x5aULL;
    return static_cast<uint8_t>((x ^ (x >> 32) ^ (x >> 16)) & 0xffULL);
}

inline uint64_t mix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

bool pwrite_all(int fd, const void* buf, size_t len, uint64_t off) {
    const auto* p = static_cast<const uint8_t*>(buf);
    size_t done = 0;
    while (done < len) {
        ssize_t r = pwrite(fd, p + done, len - done, static_cast<off_t>(off + done));
        if (r < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (r == 0) return false;
        done += static_cast<size_t>(r);
    }
    return true;
}

}  // namespace

MultiRingWorkload::~MultiRingWorkload() {
    finish();
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
    if (!temp_path_.empty() && !temp_unlinked_) {
        unlink(temp_path_.c_str());
        temp_unlinked_ = true;
    }
}

int MultiRingWorkload::app_worker_count() const {
    return static_cast<int>(workers_.size());
}

int MultiRingWorkload::opportunistic_worker_index() const {
    for (const auto& w : workers_) {
        if (w->role == "opportunistic") return w->index;
    }
    return -1;
}

bool MultiRingWorkload::create_and_warm_file(std::string* error) {
    std::string dir = cfg_.work_dir;
    if (dir.empty()) {
        const char* tmp = std::getenv("TMPDIR");
        dir = (tmp && *tmp) ? tmp : "/tmp";
    }
    if (!dir.empty() && dir.back() != '/') dir.push_back('/');
    std::string tmpl = dir + "iowq-bench-multiring-XXXXXX";
    std::vector<char> name(tmpl.begin(), tmpl.end());
    name.push_back('\0');
    int fd = mkstemp(name.data());
    if (fd < 0) {
        if (error) *error = "mkstemp failed: " + std::string(std::strerror(errno));
        return false;
    }
    fd_ = fd;
    temp_path_ = name.data();
    if (unlink(temp_path_.c_str()) == 0) temp_unlinked_ = true;
    const uint64_t raw_size = static_cast<uint64_t>(cfg_.effective_file_size_mib()) *
                              1024ULL * 1024ULL;
    const uint64_t bs = static_cast<uint64_t>(cfg_.block_size);
    file_size_ = (raw_size / bs) * bs;
    if (file_size_ == 0) {
        if (error) *error = "file size is smaller than block size";
        return false;
    }
    nblocks_ = file_size_ / bs;
    if (ftruncate(fd_, static_cast<off_t>(file_size_)) != 0) {
        if (error) *error = std::string("ftruncate failed: ") + std::strerror(errno);
        return false;
    }
    constexpr size_t kChunk = 1024 * 1024;
    std::vector<uint8_t> buf(kChunk);
    for (uint64_t base = 0; base < file_size_; base += kChunk) {
        size_t len = static_cast<size_t>(std::min<uint64_t>(kChunk, file_size_ - base));
        for (size_t i = 0; i < len; ++i) buf[i] = read_pattern_byte(base + i);
        if (!pwrite_all(fd_, buf.data(), len, base)) {
            if (error) *error = "writing multi-ring file failed: " + std::string(std::strerror(errno));
            return false;
        }
    }
    uint64_t pos = 0;
    while (pos < file_size_) {
        ssize_t r = pread(fd_, buf.data(), static_cast<size_t>(std::min<uint64_t>(kChunk, file_size_ - pos)),
                          static_cast<off_t>(pos));
        if (r < 0) {
            if (errno == EINTR) continue;
            if (error) *error = "warming multi-ring file failed: " + std::string(std::strerror(errno));
            return false;
        }
        if (r == 0) break;
        pos += static_cast<uint64_t>(r);
    }
    if (pos != file_size_) {
        if (error) *error = "short read warming multi-ring file";
        return false;
    }
    posix_fadvise(fd_, 0, 0, POSIX_FADV_WILLNEED);
    return true;
}

bool MultiRingWorkload::setup(const Config& cfg, const std::vector<int>& cores, int io_core_cpu,
                              std::string* error) {
    cfg_ = cfg;
    cores_ = cores;
    io_core_cpu_ = io_core_cpu;
    abort_.store(false);
    started_ = false;
    if (cfg_.warmup_seconds > 0) { /* warmup handled by engine */ }

    const int n = cfg_.workers;
    int total_cores_needed = n;
    if (static_cast<int>(cores_.size()) < total_cores_needed) {
        if (error) {
            *error = "multi-ring requires " + std::to_string(total_cores_needed) +
                     " distinct physical cores, got " + std::to_string(cores_.size());
        }
        return false;
    }
    if (cfg_.multi_ring_mode == MultiRingMode::Dedicated) {
        io_core_cpu_ = cores_[static_cast<size_t>(n - 1)];
        if (io_core_cpu_ < 0) io_core_cpu_ = io_core_cpu;
    } else if (cfg_.multi_ring_mode == MultiRingMode::Opportunistic) {
        io_core_cpu_ = cores_[static_cast<size_t>(n - 1)];
    }

    if (!create_and_warm_file(error)) return false;
    file_created_ = true;

    auto add_worker = [&](int index, int cpu, const std::string& role,
                          const std::string& policy, int nice) {
        auto ws = std::make_unique<WorkerState>();
        ws->index = index;
        ws->cpu = cpu;
        ws->role = role;
        ws->policy_requested = policy;
        ws->nice = nice;
        ws->result.index = index;
        ws->result.cpu = cpu;
        ws->result.role = role;
        ws->result.policy_requested = policy;
        workers_.push_back(std::move(ws));
    };

    if (cfg_.multi_ring_mode == MultiRingMode::Shared) {
        for (int i = 0; i < n; ++i) add_worker(i, cores_[static_cast<size_t>(i)], "ordinary", "OTHER", 0);
    } else if (cfg_.multi_ring_mode == MultiRingMode::Dedicated) {
        for (int i = 0; i < n - 1; ++i)
            add_worker(i, cores_[static_cast<size_t>(i)], "ordinary", "OTHER", 0);
    } else {  // Opportunistic: N-1 ordinary workers + one nice+19 worker on the I/O core.
        for (int i = 0; i < n - 1; ++i)
            add_worker(i, cores_[static_cast<size_t>(i)], "ordinary", "OTHER", 0);
        add_worker(n - 1, io_core_cpu_, "opportunistic", "OTHER", 19);
    }
    return true;
}

uint64_t MultiRingWorkload::offset_for(int worker_index, uint64_t seq) const {
    if (nblocks_ == 0) return 0;
    uint64_t idx = 0;
    if (cfg_.read_pattern == ReadPattern::Sequential) {
        uint64_t span = nblocks_ / static_cast<uint64_t>(std::max(1, cfg_.workers));
        if (span == 0) span = 1;
        idx = (seq + static_cast<uint64_t>(worker_index) * span) % nblocks_;
    } else {
        idx = mix64(cfg_.seed ^ (static_cast<uint64_t>(worker_index + 1) * 0x9e3779b97f4a7c15ULL) ^ seq) %
              nblocks_;
    }
    return idx * static_cast<uint64_t>(cfg_.block_size);
}

bool MultiRingWorkload::verify_buffer(const WorkerState& ws, size_t slot) const {
    if (slot >= ws.slots.size() || slot >= ws.buffers.size()) return true;
    const auto* buf = static_cast<const uint8_t*>(ws.buffers[slot]);
    const uint64_t off = ws.slots[slot].offset;
    const size_t len = static_cast<size_t>(cfg_.block_size);
    if (len == 0) return true;
    bool ok = buf[0] == read_pattern_byte(off) &&
              buf[len / 2] == read_pattern_byte(off + len / 2) &&
              buf[len - 1] == read_pattern_byte(off + len - 1);
    if (len >= 64) {
        ok = ok && buf[7] == read_pattern_byte(off + 7) &&
             buf[len - 8] == read_pattern_byte(off + len - 8);
    }
    return ok;
}

bool MultiRingWorkload::init_worker(WorkerState* ws, std::string* error) {
    int tid = static_cast<int>(syscall(SYS_gettid));
    ws->result.tid = tid;
    char name[16];
    std::snprintf(name, sizeof(name), "iowq-w%d", ws->index);
    pthread_setname_np(pthread_self(), name);

    std::string err;
    if (!pin_current_thread(ws->cpu, &err)) {
        ws->result.affinity_ok = false;
        if (error) *error = err;
        return false;
    }
    ws->result.affinity_ok = current_affinity().contains(ws->cpu);
    if (!ws->result.affinity_ok) {
        if (error) *error = "worker affinity verification failed";
        return false;
    }
    if (ws->nice != 0) {
        if (!set_current_policy_and_nice(ws->policy_requested, ws->nice, &err)) {
            ws->result.policy_ok = false;
            if (error) *error = err;
            return false;
        }
    }
    ThreadSchedInfo ts = get_tid_sched(tid);
    if (!ts.ok) {
        ws->result.policy_ok = false;
        if (error) *error = ts.error;
        return false;
    }
    ws->result.policy_effective = policy_name(ts.policy);
    ws->result.nice = ts.nice;
    if (ts.policy != SCHED_OTHER || ts.nice != ws->nice) {
        ws->result.policy_ok = false;
        if (error) {
            *error = "worker " + std::to_string(ws->index) + " scheduling mismatch: got " +
                     policy_name(ts.policy) + " nice " + std::to_string(ts.nice) +
                     ", expected OTHER nice " + std::to_string(ws->nice);
        }
        return false;
    }

    unsigned entries = static_cast<unsigned>(std::max(32, cfg_.queue_depth * 2 + 16));
    if (!init_ring(entries, &ws->ring, &err)) {
        if (error) *error = err;
        return false;
    }
    ws->ring_initialized = true;

    CpuSet requested;
    if (cfg_.multi_ring_mode == MultiRingMode::Shared) requested.insert(ws->cpu);
    else requested.insert(io_core_cpu_);
    if (!register_iowq_affinity(&ws->ring, requested, &err)) {
        if (error) *error = err;
        return false;
    }
    ws->iowq_state.affinity_registered = true;
    ws->iowq_state.requested_mask = requested;
    CpuSet user_mask;
    user_mask.insert(ws->cpu);
    ws->iowq_state.expected_effective_mask = expected_effective_iowq_mask(requested, user_mask);
    ws->iowq_state.narrowed_by_user_mask =
        ws->iowq_state.expected_effective_mask != requested;
    if (!apply_iowq_max_workers(&ws->ring,
                                static_cast<unsigned>(cfg_.bounded_worker_limit),
                                static_cast<unsigned>(cfg_.unbounded_worker_limit),
                                ws->iowq_state, &err)) {
        if (error) *error = err;
        return false;
    }

    const int depth = cfg_.queue_depth;
    ws->buffers.resize(static_cast<size_t>(depth), nullptr);
    ws->slots.resize(static_cast<size_t>(depth));
    for (int i = 0; i < depth; ++i) {
        void* p = nullptr;
        int r = posix_memalign(&p, 4096, static_cast<size_t>(cfg_.block_size));
        if (r != 0 || !p) {
            if (error) *error = "posix_memalign failed for multi-ring buffer";
            return false;
        }
        std::memset(p, 0, static_cast<size_t>(cfg_.block_size));
        ws->buffers[static_cast<size_t>(i)] = p;
    }
    ws->result.role = ws->role;
    ws->result.policy_requested = ws->policy_requested;
    return true;
}

void MultiRingWorkload::run_worker_phase(WorkerState* ws, uint64_t phase_start,
                                         double seconds, double watchdog_seconds) {
    MultiRingWorkerResult& res = ws->result;
    res.completed_operations = 0;
    res.failed_operations = 0;
    res.logical_read_bytes = 0;
    res.work_units = 0;
    res.checksum = 0;
    res.content_checks = 0;
    res.content_mismatches = 0;
    res.latency_samples = 0;
    res.latency_ns.clear();
    res.elapsed_seconds = 0.0;
    res.error.clear();

    const int depth = cfg_.queue_depth;
    ws->free_slots.clear();
    for (int i = depth - 1; i >= 0; --i) ws->free_slots.push_back(i);
    for (auto& s : ws->slots) s = WorkerState::Slot{};
    int in_flight = 0;
    uint64_t seq_counter = 0;
    uint64_t work_units = 0;
    uint64_t checksum = 0;
    const uint64_t deadline = phase_start + static_cast<uint64_t>(seconds * 1e9);
    const uint64_t watchdog_ns = watchdog_seconds > 0
                                     ? static_cast<uint64_t>(watchdog_seconds * 1e9)
                                     : 0;
    uint64_t last_progress = now_monotonic_ns();
    std::vector<int> touched;
    touched.reserve(static_cast<size_t>(depth));
    std::string local_error;

    auto process_cqe = [&](struct io_uring_cqe* cqe) {
        const uint64_t now_c = now_monotonic_ns();
        const int slot = static_cast<int>(cqe->user_data);
        if (slot < 0 || slot >= depth) {
            res.failed_operations++;
            return;
        }
        auto& sl = ws->slots[static_cast<size_t>(slot)];
        if (sl.in_flight) {
            sl.in_flight = false;
            in_flight--;
        }
        if (cqe->res == cfg_.block_size) {
            res.completed_operations++;
            res.logical_read_bytes += static_cast<uint64_t>(cfg_.block_size);
            if ((sl.seq % static_cast<uint64_t>(cfg_.sample_every)) == 0) {
                uint64_t lat = now_c >= sl.t_submit ? now_c - sl.t_submit : 0;
                res.latency_ns.add(lat);
                res.latency_samples++;
            }
            if (sl.seq < 4 || (sl.seq & 65535ULL) == 0) {
                res.content_checks++;
                if (!verify_buffer(*ws, static_cast<size_t>(slot))) res.content_mismatches++;
            }
        } else {
            res.failed_operations++;
        }
        ws->free_slots.push_back(slot);
        last_progress = now_c;
    };

    auto do_work = [&]() {
        uint64_t x = checksum ^ 0x9e3779b97f4a7c15ULL;
        x += work_units * 0xbf58476d1ce4e5b9ULL;
        for (uint64_t i = 0; i < 128; ++i) {
            x ^= x >> 12;
            x ^= x << 25;
            x ^= x >> 27;
            x *= 0x2545F4914F6CDD1DULL;
        }
        checksum += x;
        work_units++;
    };

    auto service_ring = [&]() {
        touched.clear();
        while (in_flight < depth && !ws->free_slots.empty() &&
               io_uring_sq_space_left(&ws->ring) > 0) {
            int slot = ws->free_slots.back();
            ws->free_slots.pop_back();
            struct io_uring_sqe* sqe = io_uring_get_sqe(&ws->ring);
            if (!sqe) {
                ws->free_slots.push_back(slot);
                break;
            }
            auto& sl = ws->slots[static_cast<size_t>(slot)];
            sl.offset = offset_for(ws->index, seq_counter);
            sl.seq = seq_counter++;
            sl.t_prep = now_monotonic_ns();
            sl.in_flight = true;
            io_uring_prep_read(sqe, fd_, ws->buffers[static_cast<size_t>(slot)],
                               static_cast<unsigned>(cfg_.block_size), sl.offset);
            sqe->flags |= IOSQE_ASYNC;
            sqe->user_data = static_cast<uint64_t>(slot);
            touched.push_back(slot);
            in_flight++;
        }
        if (!touched.empty()) {
            const uint64_t t_submit = now_monotonic_ns();
            for (int s : touched) ws->slots[static_cast<size_t>(s)].t_submit = t_submit;
            int ret = io_uring_submit(&ws->ring);
            if (ret < 0) {
                local_error = std::string("io_uring_submit failed: ") + std::strerror(-ret);
                return;
            }
            last_progress = now_monotonic_ns();
        }
        bool got = false;
        for (;;) {
            struct io_uring_cqe* cqes[64];
            unsigned n = io_uring_peek_batch_cqe(&ws->ring, cqes, 64);
            if (n > 0) {
                for (unsigned i = 0; i < n; ++i) process_cqe(cqes[i]);
                io_uring_cq_advance(&ws->ring, n);
                got = true;
                continue;
            }
            break;
        }
        if (!got && in_flight > 0 && ws->free_slots.empty()) {
            struct __kernel_timespec ts {};
            ts.tv_sec = 0;
            ts.tv_nsec = 100 * 1000;  // up to 100 us while the queue is full
            struct io_uring_cqe* cqe = nullptr;
            int w = io_uring_wait_cqe_timeout(&ws->ring, &cqe, &ts);
            if (w == 0) {
                process_cqe(cqe);
                io_uring_cqe_seen(&ws->ring, cqe);
            } else if (w < 0 && w != -ETIME && w != -EINTR) {
                local_error = std::string("io_uring_wait_cqe_timeout failed: ") +
                              std::strerror(-w);
            }
        }
    };

    while (!abort_.load(std::memory_order_relaxed)) {
        const uint64_t now = now_monotonic_ns();
        if (now >= deadline) break;
        for (int u = 0; u < cfg_.app_burst_units; ++u) {
            if (abort_.load(std::memory_order_relaxed)) break;
            if (now_monotonic_ns() >= deadline) break;
            do_work();
        }
        if (abort_.load(std::memory_order_relaxed)) break;
        service_ring();
        if (!local_error.empty()) break;
        const uint64_t now2 = now_monotonic_ns();
        if (watchdog_ns > 0 && in_flight > 0 && now2 - last_progress > watchdog_ns) {
            local_error = "multiring watchdog: no completion with requests in flight";
            break;
        }
    }

    // Drain outstanding requests for this phase unless aborted.
    while (in_flight > 0 && !abort_.load(std::memory_order_relaxed)) {
        bool got = false;
        for (;;) {
            struct io_uring_cqe* cqes[64];
            unsigned n = io_uring_peek_batch_cqe(&ws->ring, cqes, 64);
            if (n == 0) break;
            for (unsigned i = 0; i < n; ++i) process_cqe(cqes[i]);
            io_uring_cq_advance(&ws->ring, n);
            got = true;
        }
        if (got) continue;
        struct __kernel_timespec ts {};
        ts.tv_sec = 0;
        ts.tv_nsec = 20 * 1000 * 1000;
        struct io_uring_cqe* cqe = nullptr;
        int w = io_uring_wait_cqe_timeout(&ws->ring, &cqe, &ts);
        if (w == 0) {
            process_cqe(cqe);
            io_uring_cqe_seen(&ws->ring, cqe);
        } else if (w == -ETIME) {
            if (watchdog_ns > 0 && now_monotonic_ns() - last_progress > watchdog_ns) {
                local_error = "multiring watchdog: drain stalled";
                break;
            }
        } else if (w != -EINTR) {
            local_error = std::string("io_uring_wait_cqe_timeout failed: ") + std::strerror(-w);
            break;
        }
    }

    res.work_units = work_units;
    res.checksum = checksum;
    res.elapsed_seconds = ns_to_s(now_monotonic_ns() - phase_start);
    if (!local_error.empty()) {
        res.error = local_error;
        std::lock_guard<std::mutex> lock(shared_.mu);
        if (shared_.error.empty()) shared_.error = "worker " + std::to_string(ws->index) + ": " + local_error;
        abort_.store(true, std::memory_order_relaxed);
    }
}

void MultiRingWorkload::worker_main(WorkerState* ws) {
    std::string err;
    bool ok = init_worker(ws, &err);
    {
        std::lock_guard<std::mutex> lock(shared_.mu);
        if (!ok && shared_.init_error.empty()) {
            shared_.init_error = "worker " + std::to_string(ws->index) + ": " + err;
        }
        shared_.initialized++;
    }
    shared_.cv.notify_all();
    if (!ok) {
        std::unique_lock<std::mutex> lock(shared_.mu);
        shared_.cv.wait(lock, [this] { return shared_.stop; });
    } else {
        uint64_t seen_phase = 0;
        for (;;) {
            uint64_t phase_start = 0;
            double seconds = 0.0;
            {
                std::unique_lock<std::mutex> lock(shared_.mu);
                shared_.cv.wait(lock, [&] {
                    return shared_.stop || shared_.phase_id != seen_phase;
                });
                if (shared_.stop) break;
                seen_phase = shared_.phase_id;
                phase_start = shared_.phase_start_ns;
                seconds = shared_.phase_seconds;
            }
            run_worker_phase(ws, phase_start, seconds, cfg_.watchdog_seconds);
            {
                std::lock_guard<std::mutex> lock(shared_.mu);
                shared_.done++;
            }
            shared_.cv.notify_all();
        }
    }
    if (ws->ring_initialized) {
        io_uring_queue_exit(&ws->ring);
        ws->ring_initialized = false;
    }
    for (void* p : ws->buffers) std::free(p);
    ws->buffers.clear();
}

bool MultiRingWorkload::start_workers(std::string* error) {
    if (started_) return true;
    started_ = true;
    for (auto& w : workers_) {
        w->thread = std::thread([this, ptr = w.get()] { worker_main(ptr); });
    }
    std::unique_lock<std::mutex> lock(shared_.mu);
    shared_.cv.wait(lock, [this] {
        return shared_.initialized >= static_cast<int>(workers_.size()) ||
               !shared_.init_error.empty();
    });
    if (!shared_.init_error.empty()) {
        if (error) *error = shared_.init_error;
        return false;
    }
    return true;
}

bool MultiRingWorkload::run_phase(double seconds, const std::atomic<bool>& external_stop,
                                  double watchdog_seconds, MultiRingOutcome& outcome,
                                  std::string* error) {
    outcome = MultiRingOutcome{};
    const uint64_t phase_start = now_monotonic_ns();
    {
        std::lock_guard<std::mutex> lock(shared_.mu);
        shared_.done = 0;
        shared_.phase_start_ns = phase_start;
        shared_.phase_seconds = seconds;
        shared_.phase_id++;
        shared_.error.clear();
    }
    shared_.cv.notify_all();

    const double wait_limit_s = seconds + std::max(watchdog_seconds, 0.0) + 10.0;
    const uint64_t wait_deadline = now_monotonic_ns() + static_cast<uint64_t>(wait_limit_s * 1e9);
    bool interrupted = false;
    bool timed_out = false;
    {
        std::unique_lock<std::mutex> lock(shared_.mu);
        while (shared_.done < static_cast<int>(workers_.size()) && shared_.error.empty()) {
            if (external_stop.load(std::memory_order_relaxed)) {
                interrupted = true;
                abort_.store(true, std::memory_order_relaxed);
                shared_.cv.notify_all();
                lock.unlock();
                lock.lock();
                break;
            }
            if (now_monotonic_ns() > wait_deadline) {
                timed_out = true;
                abort_.store(true, std::memory_order_relaxed);
                if (shared_.error.empty()) shared_.error = "multi-ring phase wait timeout";
                shared_.cv.notify_all();
                break;
            }
            shared_.cv.wait_for(lock, std::chrono::milliseconds(100));
        }
        // Give interrupted workers a short moment to leave their phase.
        if (interrupted) {
            shared_.cv.wait_for(lock, std::chrono::milliseconds(500), [this] {
                return shared_.done >= static_cast<int>(workers_.size());
            });
        }
    }
    const uint64_t phase_end = now_monotonic_ns();
    outcome.elapsed_seconds = ns_to_s(phase_end - phase_start);
    outcome.wall_clock_seconds = outcome.elapsed_seconds;

    for (auto& w : workers_) {
        outcome.workers.push_back(w->result);
        outcome.merged_latency_ns.merge(w->result.latency_ns);
        outcome.completed_operations += w->result.completed_operations;
        outcome.failed_operations += w->result.failed_operations;
        outcome.logical_read_bytes += w->result.logical_read_bytes;
        outcome.work_units += w->result.work_units;
        outcome.content_checks += w->result.content_checks;
        outcome.content_mismatches += w->result.content_mismatches;
        outcome.latency_samples += w->result.latency_samples;
    }
    if (timed_out) {
        if (error) *error = "multi-ring phase timed out";
        return false;
    }
    if (interrupted) {
        if (error) *error = "interrupted by signal";
        return false;
    }
    if (!shared_.error.empty()) {
        if (error) *error = shared_.error;
        return false;
    }
    for (const auto& w : workers_) {
        if (!w->result.error.empty()) {
            if (error) *error = w->result.error;
            return false;
        }
    }
    return true;
}

void MultiRingWorkload::finish() {
    {
        std::lock_guard<std::mutex> lock(shared_.mu);
        shared_.stop = true;
        abort_.store(true, std::memory_order_relaxed);
    }
    shared_.cv.notify_all();
    for (auto& w : workers_) {
        if (w->thread.joinable()) w->thread.join();
    }
}

void MultiRingWorkload::cleanup_workers() {
    finish();
    workers_.clear();
}

const IowqState& MultiRingWorkload::first_iowq_state() const {
    static const IowqState empty;
    if (workers_.empty()) return empty;
    return workers_.front()->iowq_state;
}

CpuSet MultiRingWorkload::requested_mask_union() const {
    CpuSet out;
    for (const auto& w : workers_) out = out.union_with(w->iowq_state.requested_mask);
    return out;
}

CpuSet MultiRingWorkload::effective_mask_union() const {
    CpuSet out;
    for (const auto& w : workers_) out = out.union_with(w->iowq_state.expected_effective_mask);
    return out;
}

std::vector<CpuSet> MultiRingWorkload::expected_worker_masks() const {
    std::vector<CpuSet> out;
    for (const auto& w : workers_) {
        if (!w->iowq_state.expected_effective_mask.empty()) {
            bool dup = false;
            for (const auto& m : out) {
                if (m == w->iowq_state.expected_effective_mask) { dup = true; break; }
            }
            if (!dup) out.push_back(w->iowq_state.expected_effective_mask);
        }
    }
    return out;
}

std::string MultiRingWorkload::multi_ring_json(const MultiRingOutcome& outcome,
                                               double measurement_elapsed) const {
    JsonBuilder jb;
    jb.begin_object();
    jb.kv("mode", to_string(cfg_.multi_ring_mode));
    jb.kv("workers_requested", cfg_.workers);
    jb.kv("app_workers", app_worker_count());
    jb.kv("io_core_cpu", io_core_cpu_);
    jb.key("cores");
    jb.value_array(cores_);
    jb.kv("app_burst_units", cfg_.app_burst_units);
    jb.kv("useful_compute_units", static_cast<unsigned long long>(outcome.work_units));
    jb.kv("useful_compute_rate",
          measurement_elapsed > 0.0 ? static_cast<double>(outcome.work_units) / measurement_elapsed : 0.0);
    jb.kv("completed_operations", static_cast<unsigned long long>(outcome.completed_operations));
    jb.kv("failed_operations", static_cast<unsigned long long>(outcome.failed_operations));
    auto ls = summarize_ns(outcome.merged_latency_ns);
    jb.kv("latency_p50_us", ls.p50_us);
    jb.kv("latency_p99_us", ls.p99_us);
    jb.key("workers");
    jb.begin_array();
    for (const auto& w : outcome.workers) {
        jb.begin_object();
        jb.kv("index", w.index);
        jb.kv("cpu", w.cpu);
        jb.kv("role", w.role);
        jb.kv("tid", w.tid);
        jb.kv("policy_requested", w.policy_requested);
        jb.kv("policy_effective", w.policy_effective);
        jb.kv("nice", w.nice);
        jb.kv("affinity_ok", w.affinity_ok);
        jb.kv("policy_ok", w.policy_ok);
        jb.kv("completed_operations", static_cast<unsigned long long>(w.completed_operations));
        jb.kv("failed_operations", static_cast<unsigned long long>(w.failed_operations));
        jb.kv("useful_compute_units", static_cast<unsigned long long>(w.work_units));
        jb.kv("useful_compute_rate",
              measurement_elapsed > 0.0 ? static_cast<double>(w.work_units) / measurement_elapsed : 0.0);
        auto wls = summarize_ns(w.latency_ns);
        jb.kv("latency_p50_us", wls.p50_us);
        jb.kv("latency_p99_us", wls.p99_us);
        jb.kv("error", w.error);
        jb.end_object();
    }
    jb.end_array();
    jb.end_object();
    return jb.str();
}

}  // namespace iowq
