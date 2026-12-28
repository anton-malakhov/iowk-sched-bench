#include "iowqbench/cached_read.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>

namespace iowq {

namespace {

inline uint8_t pattern_byte(uint64_t off) {
    uint64_t x = off * 1315423911ULL + (off >> 7) * 2654435761ULL + 0x5aULL;
    return static_cast<uint8_t>((x ^ (x >> 32) ^ (x >> 16)) & 0xffULL);
}

inline uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

bool write_all_at(int fd, const void* buf, size_t len, uint64_t offset) {
    const auto* p = static_cast<const uint8_t*>(buf);
    size_t done = 0;
    while (done < len) {
        ssize_t r = pwrite(fd, p + done, len - done, static_cast<off_t>(offset + done));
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

CachedReadWorkload::~CachedReadWorkload() { cleanup(); }

void CachedReadWorkload::cleanup() {
    if (ring_initialized_) {
        io_uring_queue_exit(&ring_);
        ring_initialized_ = false;
    }
    for (void* p : buffers_) {
        std::free(p);
    }
    buffers_.clear();
    slots_.clear();
    free_slots_.clear();
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
    if (!temp_path_.empty() && !temp_unlinked_) {
        unlink(temp_path_.c_str());
        temp_unlinked_ = true;
    }
}

bool CachedReadWorkload::allocate_buffers(std::string* error) {
    int slots = std::max(1, cfg_.queue_depth);
    buffers_.resize(static_cast<size_t>(slots), nullptr);
    slots_.resize(static_cast<size_t>(slots));
    for (int i = 0; i < slots; ++i) {
        void* p = nullptr;
        int r = posix_memalign(&p, 4096, static_cast<size_t>(cfg_.block_size));
        if (r != 0 || !p) {
            if (error) *error = "posix_memalign failed for read buffer " + std::to_string(i);
            return false;
        }
        // Prefault the aligned buffer.
        std::memset(p, 0, static_cast<size_t>(cfg_.block_size));
        buffers_[static_cast<size_t>(i)] = p;
    }
    return true;
}

bool CachedReadWorkload::create_and_warm_file(std::string* error) {
    std::string dir = cfg_.work_dir;
    if (dir.empty()) {
        const char* tmp = std::getenv("TMPDIR");
        dir = (tmp && *tmp) ? tmp : "/tmp";
    }
    if (!dir.empty() && dir.back() != '/') dir.push_back('/');
    std::string tmpl = dir + "iowq-bench-read-XXXXXX";
    std::vector<char> name(tmpl.begin(), tmpl.end());
    name.push_back('\0');
    int fd = mkstemp(name.data());
    if (fd < 0) {
        if (error) {
            *error = "mkstemp in " + dir + " failed: " + std::strerror(errno);
        }
        return false;
    }
    fd_ = fd;
    temp_path_ = name.data();
    // Unlink immediately: the open file remains a regular page-cache-backed
    // file, and abnormal termination cannot leave a stale file behind.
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
        if (error) {
            *error = std::string("ftruncate failed: ") + std::strerror(errno);
        }
        return false;
    }

    constexpr size_t kChunk = 1024 * 1024;
    std::vector<uint8_t> buf(kChunk);
    uint64_t fill_checksum = 0;
    for (uint64_t base = 0; base < file_size_; base += kChunk) {
        size_t len = static_cast<size_t>(std::min<uint64_t>(kChunk, file_size_ - base));
        for (size_t i = 0; i < len; ++i) {
            buf[i] = pattern_byte(base + i);
            fill_checksum += buf[i];
        }
        if (!write_all_at(fd_, buf.data(), len, base)) {
            if (error) {
                *error = std::string("writing cached-read test file failed: ") +
                         std::strerror(errno);
            }
            return false;
        }
    }

    // Read the whole file back to warm it into the page cache and verify it.
    uint64_t read_checksum = 0;
    uint64_t pos = 0;
    while (pos < file_size_) {
        ssize_t r = pread(fd_, buf.data(), static_cast<size_t>(std::min<uint64_t>(kChunk, file_size_ - pos)),
                          static_cast<off_t>(pos));
        if (r < 0) {
            if (errno == EINTR) continue;
            if (error) {
                *error = std::string("warming cached-read test file failed: ") +
                         std::strerror(errno);
            }
            return false;
        }
        if (r == 0) break;
        for (ssize_t i = 0; i < r; ++i) read_checksum += buf[static_cast<size_t>(i)];
        pos += static_cast<uint64_t>(r);
    }
    if (pos != file_size_) {
        if (error) *error = "short read while warming cached-read test file";
        return false;
    }
    if (read_checksum != fill_checksum) {
        if (error) *error = "content checksum mismatch after warming cached-read test file";
        return false;
    }
    checksum_ = fill_checksum;
    posix_fadvise(fd_, 0, 0, POSIX_FADV_WILLNEED);
    return true;
}

bool CachedReadWorkload::setup(const Config& cfg, int producer_cpu,
                               const CpuSet& original_cpus, const CpuSet& iowq_mask,
                               std::string* error) {
    cleanup();
    cfg_ = cfg;
    (void)original_cpus;
    sync_ = cfg_.io_mode == IoMode::Sync;
    use_ring_ = !sync_;

    if (!create_and_warm_file(error)) return false;
    if (!allocate_buffers(error)) return false;

    if (use_ring_) {
        unsigned entries = static_cast<unsigned>(std::max(32, cfg_.queue_depth * 2 + 16));
        if (!init_ring(entries, &ring_, error)) return false;
        ring_initialized_ = true;

        if (!register_iowq_affinity(&ring_, iowq_mask, error)) return false;
        iowq_state_.affinity_registered = true;
        iowq_state_.requested_mask = iowq_mask;
        CpuSet user_mask;
        user_mask.insert(producer_cpu);
        iowq_state_.expected_effective_mask =
            expected_effective_iowq_mask(iowq_mask, user_mask);
        iowq_state_.narrowed_by_user_mask =
            iowq_state_.expected_effective_mask != iowq_mask;
        if (!apply_iowq_max_workers(&ring_,
                                    static_cast<unsigned>(cfg_.bounded_worker_limit),
                                    static_cast<unsigned>(cfg_.unbounded_worker_limit),
                                    iowq_state_, error)) {
            return false;
        }
    } else {
        iowq_state_ = IowqState{};
    }
    return true;
}

uint64_t CachedReadWorkload::offset_for(uint64_t seq) const {
    if (nblocks_ == 0) return 0;
    uint64_t idx = 0;
    if (cfg_.read_pattern == ReadPattern::Sequential) {
        idx = seq % nblocks_;
    } else {
        idx = splitmix64(cfg_.seed ^ (seq * 0x9e3779b97f4a7c15ULL)) % nblocks_;
    }
    return idx * static_cast<uint64_t>(cfg_.block_size);
}

bool CachedReadWorkload::verify_buffer(int slot) const {
    if (slot < 0 || static_cast<size_t>(slot) >= slots_.size() ||
        static_cast<size_t>(slot) >= buffers_.size())
        return true;
    const auto* buf = static_cast<const uint8_t*>(buffers_[static_cast<size_t>(slot)]);
    const uint64_t off = slots_[static_cast<size_t>(slot)].offset;
    const size_t len = static_cast<size_t>(cfg_.block_size);
    if (len == 0) return true;
    bool ok = buf[0] == pattern_byte(off) &&
              buf[len / 2] == pattern_byte(off + len / 2) &&
              buf[len - 1] == pattern_byte(off + len - 1);
    if (len >= 64) {
        ok = ok && buf[7] == pattern_byte(off + 7) &&
             buf[len - 8] == pattern_byte(off + len - 8);
    }
    return ok;
}

void CachedReadWorkload::run_sync_phase(uint64_t deadline_ns, double watchdog_seconds,
                                        const std::atomic<bool>& external_stop,
                                        WorkloadStats& out) {
    seq_counter_ = 0;
    uint64_t phase_start = now_monotonic_ns();
    uint64_t last_progress = phase_start;
    const uint64_t watchdog_ns = watchdog_seconds > 0
                                     ? static_cast<uint64_t>(watchdog_seconds * 1e9)
                                     : 0;
    void* buf = buffers_[0];
    while (!external_stop.load(std::memory_order_relaxed)) {
        uint64_t now = now_monotonic_ns();
        if (now >= deadline_ns) break;
        const uint64_t off = offset_for(seq_counter_);
        const uint64_t t0 = now_monotonic_ns();
        ssize_t r = 0;
        do {
            r = pread(fd_, buf, static_cast<size_t>(cfg_.block_size), static_cast<off_t>(off));
        } while (r < 0 && errno == EINTR && !external_stop.load(std::memory_order_relaxed));
        const uint64_t t1 = now_monotonic_ns();
        if (r == cfg_.block_size) {
            out.completed_operations++;
            out.logical_read_bytes += static_cast<uint64_t>(cfg_.block_size);
            if ((seq_counter_ % static_cast<uint64_t>(cfg_.sample_every)) == 0) {
                out.latency_ns.add(t1 - t0);
                out.latency_samples++;
            }
            if (seq_counter_ < 4 || (seq_counter_ & 65535ULL) == 0) {
                slots_[0].offset = off;
                out.content_checks++;
                if (!verify_buffer(0)) out.content_mismatches++;
            }
        } else {
            out.failed_operations++;
            if (r >= 0) out.short_reads++;
        }
        seq_counter_++;
        last_progress = t1;
        if (watchdog_ns > 0 && (t1 - t0) > watchdog_ns) {
            out.watchdog_triggered = true;
            out.error = "watchdog: synchronous read exceeded watchdog interval";
            break;
        }
    }
    if (external_stop.load(std::memory_order_relaxed)) {
        out.interrupted = true;
        out.stop_reason = "signal";
    }
    uint64_t phase_end = now_monotonic_ns();
    (void)last_progress;
    out.elapsed_seconds = ns_to_s(phase_end - phase_start);
}

void CachedReadWorkload::run_async_phase(uint64_t deadline_ns, double watchdog_seconds,
                                         Competitor* competitor,
                                         const std::atomic<bool>& external_stop,
                                         WorkloadStats& out) {
    seq_counter_ = 0;
    uint64_t phase_start = now_monotonic_ns();
    uint64_t last_progress = phase_start;
    const uint64_t watchdog_ns = watchdog_seconds > 0
                                     ? static_cast<uint64_t>(watchdog_seconds * 1e9)
                                     : 0;
    const int depth = cfg_.queue_depth;
    free_slots_.clear();
    for (int i = depth - 1; i >= 0; --i) free_slots_.push_back(i);
    for (auto& s : slots_) {
        s.in_flight = false;
        s.offset = 0;
        s.seq = 0;
        s.t_prep = 0;
        s.t_submit = 0;
    }
    int in_flight = 0;
    std::vector<int> new_slots;
    new_slots.reserve(static_cast<size_t>(depth));
    std::string loop_error;

    auto process_cqe = [&](struct io_uring_cqe* cqe) {
        const uint64_t now_c = now_monotonic_ns();
        const int slot = static_cast<int>(cqe->user_data);
        if (slot < 0 || slot >= depth) {
            out.failed_operations++;
            return;
        }
        Slot& sl = slots_[static_cast<size_t>(slot)];
        if (sl.in_flight) {
            sl.in_flight = false;
            in_flight--;
        }
        if (cqe->res == cfg_.block_size) {
            out.completed_operations++;
            out.logical_read_bytes += static_cast<uint64_t>(cfg_.block_size);
            if ((sl.seq % static_cast<uint64_t>(cfg_.sample_every)) == 0) {
                uint64_t lat = now_c >= sl.t_submit ? now_c - sl.t_submit : 0;
                out.latency_ns.add(lat);
                out.latency_samples++;
            }
            if (sl.seq < 4 || (sl.seq & 65535ULL) == 0) {
                out.content_checks++;
                if (!verify_buffer(slot)) out.content_mismatches++;
            }
        } else {
            out.failed_operations++;
            if (cqe->res >= 0) out.short_reads++;
        }
        free_slots_.push_back(slot);
        last_progress = now_c;
        if (competitor) competitor->notify_completion(sl.seq);
    };

    bool stop_loop = false;
    const bool continuous = cfg_.submission_mode == "continuous";
    while (!stop_loop && !external_stop.load(std::memory_order_relaxed)) {
        const uint64_t now = now_monotonic_ns();
        if (now >= deadline_ns && in_flight == 0) break;

        new_slots.clear();
        if (now < deadline_ns) {
            while (in_flight < depth && !free_slots_.empty()) {
                if (now_monotonic_ns() >= deadline_ns) break;
                struct io_uring_sqe* sqe = io_uring_get_sqe(&ring_);
                if (!sqe) break;
                const int slot = free_slots_.back();
                free_slots_.pop_back();
                Slot& sl = slots_[static_cast<size_t>(slot)];
                const uint64_t off = offset_for(seq_counter_);
                sl.offset = off;
                sl.seq = seq_counter_;
                sl.t_prep = now_monotonic_ns();
                sl.in_flight = true;
                io_uring_prep_read(sqe, fd_, buffers_[static_cast<size_t>(slot)],
                                   static_cast<unsigned>(cfg_.block_size), off);
                if (cfg_.io_mode == IoMode::ForcedAsync) sqe->flags |= IOSQE_ASYNC;
                sqe->user_data = static_cast<uint64_t>(slot);
                new_slots.push_back(slot);
                seq_counter_++;
                in_flight++;
                out.issued_operations++;
            }
        }
        if (!new_slots.empty()) {
            const uint64_t t_submit = now_monotonic_ns();
            for (int s : new_slots) {
                Slot& sl = slots_[static_cast<size_t>(s)];
                sl.t_submit = t_submit;
                if (sl.t_submit >= sl.t_prep) out.prep_ns.add(sl.t_submit - sl.t_prep);
            }
            const uint64_t ts0 = now_monotonic_ns();
            int ret = io_uring_submit(&ring_);
            const uint64_t ts1 = now_monotonic_ns();
            if (ts1 >= ts0) out.submit_syscall_ns.add(ts1 - ts0);
            if (ret < 0) {
                loop_error = std::string("io_uring_submit failed: ") + std::strerror(-ret);
                break;
            }
            if (ret == 0 && !new_slots.empty()) {
                // No SQEs were consumed. Treat as an error rather than spin.
                loop_error = "io_uring_submit returned 0 with queued SQEs";
                break;
            }
            last_progress = now_monotonic_ns();
        }

        bool progress_this_round = false;
        while (!stop_loop) {
            // Refill freed slots before waiting for the rest of the batch.
            if (continuous && progress_this_round) break;
            struct io_uring_cqe* cqes[64];
            unsigned n = io_uring_peek_batch_cqe(&ring_, cqes, 64);
            if (n > 0) {
                const uint64_t tr0 = now_monotonic_ns();
                for (unsigned i = 0; i < n; ++i) process_cqe(cqes[i]);
                io_uring_cq_advance(&ring_, n);
                const uint64_t tr1 = now_monotonic_ns();
                if (tr1 >= tr0) out.completion_processing_ns.add(tr1 - tr0);
                progress_this_round = true;
                if (now_monotonic_ns() >= deadline_ns && in_flight == 0) break;
                continue;
            }
            if (in_flight == 0) break;
            struct __kernel_timespec ts {};
            ts.tv_sec = 0;
            ts.tv_nsec = 20 * 1000 * 1000;  // 20 ms watchdog/stop tick
            struct io_uring_cqe* cqe = nullptr;
            int w = io_uring_wait_cqe_timeout(&ring_, &cqe, &ts);
            if (w == 0) {
                const uint64_t tr0 = now_monotonic_ns();
                process_cqe(cqe);
                io_uring_cqe_seen(&ring_, cqe);
                const uint64_t tr1 = now_monotonic_ns();
                if (tr1 >= tr0) out.completion_processing_ns.add(tr1 - tr0);
                progress_this_round = true;
                continue;
            }
            if (w == -EINTR) continue;
            if (w == -ETIME) {
                const uint64_t now2 = now_monotonic_ns();
                if (watchdog_ns > 0 && in_flight > 0 &&
                    now2 - last_progress > watchdog_ns) {
                    out.watchdog_triggered = true;
                    out.error = "watchdog: no I/O completion for " +
                                std::to_string(watchdog_seconds) + " s with " +
                                std::to_string(in_flight) + " requests in flight";
                    stop_loop = true;
                }
                break;
            }
            loop_error = std::string("io_uring_wait_cqe_timeout failed: ") +
                         std::strerror(-w);
            stop_loop = true;
            break;
        }
        if (!loop_error.empty()) {
            stop_loop = true;
        }
        if (external_stop.load(std::memory_order_relaxed)) {
            out.interrupted = true;
            out.stop_reason = "signal";
            stop_loop = true;
        }
        if (now_monotonic_ns() >= deadline_ns && in_flight == 0) break;
        (void)progress_this_round;
        if (in_flight > 0 && watchdog_ns > 0 &&
            now_monotonic_ns() - last_progress > watchdog_ns) {
            out.watchdog_triggered = true;
            out.error = "watchdog: no progress with requests in flight";
            break;
        }
    }
    if (!loop_error.empty() && out.error.empty()) out.error = loop_error;
    uint64_t phase_end = now_monotonic_ns();
    out.elapsed_seconds = ns_to_s(phase_end - phase_start);
}

bool CachedReadWorkload::run_phase(double seconds, Competitor* competitor,
                                   const std::atomic<bool>& external_stop,
                                   double watchdog_seconds, WorkloadStats& out,
                                   std::string* error) {
    out = WorkloadStats{};
    if (seconds <= 0) {
        if (error) *error = "phase duration must be > 0";
        return false;
    }
    const uint64_t phase_start = now_monotonic_ns();
    const uint64_t deadline = phase_start +
        static_cast<uint64_t>(seconds * 1e9);
    if (sync_) {
        run_sync_phase(deadline, watchdog_seconds, external_stop, out);
    } else {
        run_async_phase(deadline, watchdog_seconds, competitor, external_stop, out);
    }
    if (!out.error.empty()) {
        if (error) *error = out.error;
        return false;
    }
    if (out.content_mismatches > 0) {
        if (error) {
            *error = "read content verification failed in " +
                     std::to_string(out.content_mismatches) + " sampled requests";
        }
        return false;
    }
    return true;
}

}  // namespace iowq
