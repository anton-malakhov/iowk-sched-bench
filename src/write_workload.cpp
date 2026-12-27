#include "iowqbench/write_workload.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace iowq {

namespace {

std::string unescape_mount_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 3 < s.size() &&
            std::isdigit(static_cast<unsigned char>(s[i + 1])) &&
            std::isdigit(static_cast<unsigned char>(s[i + 2])) &&
            std::isdigit(static_cast<unsigned char>(s[i + 3]))) {
            int v = (s[i + 1] - '0') * 64 + (s[i + 2] - '0') * 8 + (s[i + 3] - '0');
            out.push_back(static_cast<char>(v));
            i += 3;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

void query_mount_info(const std::string& path, std::string& fs_type,
                      std::string& mount_point, std::string& device) {
    std::error_code ec;
    std::string canon = std::filesystem::weakly_canonical(path, ec).string();
    if (canon.empty()) canon = path;
    std::ifstream f("/proc/self/mountinfo");
    std::string line;
    size_t best_len = 0;
    while (std::getline(f, line)) {
        auto fields = split(line, ' ');
        size_t dash = fields.size();
        for (size_t i = 0; i < fields.size(); ++i) {
            if (fields[i] == "-") { dash = i; break; }
        }
        if (fields.size() < 7 || dash == fields.size() || dash + 2 >= fields.size()) continue;
        std::string mp = unescape_mount_field(fields[4]);
        bool match = canon == mp || (mp == "/") ||
                     (canon.rfind(mp, 0) == 0 && canon.size() > mp.size() &&
                      canon[mp.size()] == '/');
        if (!match) continue;
        if (mp.size() >= best_len) {
            best_len = mp.size();
            mount_point = mp;
            fs_type = fields[dash + 1];
            device = fields[dash + 2];
        }
    }
}

inline uint8_t write_pattern_byte(uint64_t off) {
    uint64_t x = off * 2654435761ULL + (off >> 5) * 40503ULL + 0x3cULL;
    return static_cast<uint8_t>((x ^ (x >> 16)) & 0xffULL);
}

void sleep_ns_interruptible(uint64_t ns, const std::atomic<bool>& external_stop) {
    constexpr uint64_t kMaxChunk = 5000000ULL;
    while (ns > 0 && !external_stop.load(std::memory_order_relaxed)) {
        uint64_t chunk = std::min(ns, kMaxChunk);
        struct timespec ts {};
        ts.tv_sec = static_cast<time_t>(chunk / 1000000000ULL);
        ts.tv_nsec = static_cast<long>(chunk % 1000000000ULL);
        int r = clock_nanosleep(CLOCK_MONOTONIC, 0, &ts, nullptr);
        if (r == EINTR) continue;
        if (r != 0) break;
        ns -= chunk;
    }
}

}  // namespace

WriteWorkload::~WriteWorkload() { cleanup(); }

const char* WriteWorkload::workload_name() const {
    switch (cfg_.workload) {
        case Workload::WriteOnly: return "write-only";
        case Workload::WriteFsync: return "write-fsync";
        case Workload::MultiFileFsync: return "multi-file-fsync";
        case Workload::SameFileFsync: return "same-file-fsync";
        case Workload::MixedWriteFsync: return "mixed-write-fsync";
        default: return "write";
    }
}

void WriteWorkload::cleanup() {
    if (ring_initialized_) {
        io_uring_queue_exit(&ring_);
        ring_initialized_ = false;
    }
    for (void* p : buffers_) std::free(p);
    buffers_.clear();
    slots_.clear();
    free_slots_.clear();
    for (auto& fs : files_) {
        if (fs.fd >= 0) {
            close(fs.fd);
            fs.fd = -1;
        }
    }
    if (test_directory_created_) {
        bool ok = true;
        for (const auto& p : created_paths_) {
            if (unlink(p.c_str()) != 0 && errno != ENOENT) ok = false;
        }
        if (!run_dir_.empty() && rmdir(run_dir_.c_str()) != 0 && errno != ENOENT) ok = false;
        fs_cleaned_ = ok;
        created_paths_.clear();
    }
    files_.clear();
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
}

bool WriteWorkload::create_private_directory(std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(cfg_.test_directory, ec)) {
        if (error) *error = "test directory does not exist or is not a directory: " +
                            cfg_.test_directory;
        return false;
    }
    std::string tmpl = cfg_.test_directory;
    if (!tmpl.empty() && tmpl.back() != '/') tmpl.push_back('/');
    tmpl += "iowq-bench-XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    char* made = mkdtemp(buf.data());
    if (!made) {
        if (error) {
            *error = "mkdtemp in " + cfg_.test_directory + " failed: " +
                     std::strerror(errno);
        }
        return false;
    }
    run_dir_ = made;
    test_directory_created_ = true;
    return true;
}

bool WriteWorkload::create_files(std::string* error) {
    struct statvfs vfs {};
    if (statvfs(cfg_.test_directory.c_str(), &vfs) != 0) {
        if (error) {
            *error = std::string("statvfs(") + cfg_.test_directory + ") failed: " +
                     std::strerror(errno);
        }
        return false;
    }
    uint64_t avail = static_cast<uint64_t>(vfs.f_bavail) * static_cast<uint64_t>(vfs.f_frsize);
    uint64_t need = static_cast<uint64_t>(cfg_.file_count) * file_size_ + 256ULL * 1024 * 1024;
    if (avail < need) {
        if (error) {
            *error = "insufficient free space in test directory: need at least " +
                     std::to_string(need / (1024 * 1024)) + " MiB, available " +
                     std::to_string(avail / (1024 * 1024)) + " MiB";
        }
        return false;
    }
    files_.resize(static_cast<size_t>(cfg_.file_count));
    for (int i = 0; i < cfg_.file_count; ++i) {
        std::string path = run_dir_ + "/file-" + std::to_string(i) + ".dat";
        int fd = open(path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (fd < 0) {
            if (error) {
                *error = "creating private test file " + path + " failed: " +
                         std::strerror(errno);
            }
            return false;
        }
        created_paths_.push_back(path);
        if (ftruncate(fd, static_cast<off_t>(file_size_)) != 0) {
            close(fd);
            if (error) {
                *error = "ftruncate(" + path + ") failed: " + std::strerror(errno);
            }
            return false;
        }
        files_[static_cast<size_t>(i)].fd = fd;
        files_[static_cast<size_t>(i)].path = path;
    }
    return true;
}

bool WriteWorkload::allocate_buffers(std::string* error) {
    int n = std::max(1, cfg_.queue_depth);
    buffers_.resize(static_cast<size_t>(n), nullptr);
    slots_.resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        void* p = nullptr;
        int r = posix_memalign(&p, 4096, static_cast<size_t>(cfg_.block_size));
        if (r != 0 || !p) {
            if (error) *error = "posix_memalign failed for write buffer";
            return false;
        }
        std::memset(p, 0, static_cast<size_t>(cfg_.block_size));
        auto* bytes = static_cast<uint8_t*>(p);
        for (int j = 0; j < cfg_.block_size; ++j) {
            bytes[j] = write_pattern_byte(static_cast<uint64_t>(j));
        }
        buffers_[static_cast<size_t>(i)] = p;
    }
    return true;
}

bool WriteWorkload::setup(const Config& cfg, int producer_cpu, const CpuSet& iowq_mask,
                          std::string* error) {
    cleanup();
    cfg_ = cfg;
    files_.clear();
    created_paths_.clear();
    run_dir_.clear();
    test_directory_created_ = false;
    fs_cleaned_ = false;
    ring_initialized_ = false;
    iowq_state_ = IowqState{};
    seq_counter_ = 0;
    completion_counter_ = 0;
    next_file_ = 0;
    bytes_submitted_total_ = 0;
    bytes_limit_reached_ = false;
    writes_since_fsync_ = 0;
    in_flight_slots_ = 0;
    in_flight_ops_ = 0;
    ring_ = io_uring{};

    if (!cfg_.allow_write_tests) {
        if (error) *error = "write workload requires --allow-write-tests";
        return false;
    }
    file_size_ = static_cast<uint64_t>(cfg_.effective_file_size_mib()) * 1024ULL * 1024ULL;
    const uint64_t bs = static_cast<uint64_t>(cfg_.block_size);
    file_size_ = (file_size_ / bs) * bs;
    nblocks_ = file_size_ / bs;
    if (nblocks_ == 0) {
        if (error) *error = "write file size is smaller than block size";
        return false;
    }
    if (!create_private_directory(error)) return false;
    if (!create_files(error)) return false;
    query_mount_info(cfg_.test_directory, fs_type_, fs_mount_point_, fs_device_);

    switch (cfg_.workload) {
        case Workload::WriteFsync:
        case Workload::MultiFileFsync:
            fsync_order_ = "durable_batch_explicit_tracking";
            break;
        case Workload::SameFileFsync:
            fsync_order_ = "durable_linked_write_fsync_pairs";
            break;
        case Workload::MixedWriteFsync:
            fsync_order_ = "unordered_pool_stress_no_durability_ordering";
            break;
        default:
            fsync_order_ = "none";
            break;
    }

    if (!allocate_buffers(error)) return false;

    unsigned per_slot = (cfg_.workload == Workload::SameFileFsync) ? 4u : 2u;
    unsigned entries = static_cast<unsigned>(
        std::max(32, cfg_.queue_depth * static_cast<int>(per_slot) + 16));
    if (!init_ring(entries, &ring_, error)) return false;
    ring_initialized_ = true;
    if (!register_iowq_affinity(&ring_, iowq_mask, error)) return false;
    iowq_state_.affinity_registered = true;
    iowq_state_.requested_mask = iowq_mask;
    CpuSet user_mask;
    user_mask.insert(producer_cpu);
    iowq_state_.expected_effective_mask = expected_effective_iowq_mask(iowq_mask, user_mask);
    iowq_state_.narrowed_by_user_mask = iowq_state_.expected_effective_mask != iowq_mask;
    if (!apply_iowq_max_workers(&ring_, static_cast<unsigned>(cfg_.bounded_worker_limit),
                                static_cast<unsigned>(cfg_.unbounded_worker_limit),
                                iowq_state_, error)) {
        return false;
    }
    return true;
}

bool WriteWorkload::cap_allows_write() const {
    return bytes_submitted_total_ + static_cast<uint64_t>(cfg_.block_size) <=
           cfg_.max_write_bytes;
}

bool WriteWorkload::active_at(uint64_t phase_start, uint64_t now) const {
    if (cfg_.burst_seconds <= 0.0 && cfg_.idle_seconds <= 0.0) return true;
    double period = cfg_.burst_seconds + cfg_.idle_seconds;
    if (period <= 0.0) return true;
    double rel = static_cast<double>(now - phase_start) / 1e9;
    double pos = std::fmod(rel, period);
    return pos < cfg_.burst_seconds;
}

bool WriteWorkload::submit_write(int slot_idx, int file, bool linked, uint64_t now,
                                 WorkloadStats& out) {
    struct io_uring_sqe* sqe = io_uring_get_sqe(&ring_);
    if (!sqe) {
        free_slots_.push_back(slot_idx);
        return false;
    }
    Slot& sl = slots_[static_cast<size_t>(slot_idx)];
    const bool first = !sl.in_use;
    FileState& fs = files_[static_cast<size_t>(file)];
    const uint64_t offset = (fs.next_write_index % nblocks_) *
                            static_cast<uint64_t>(cfg_.block_size);
    fs.next_write_index++;
    io_uring_prep_write(sqe, fs.fd, buffers_[static_cast<size_t>(slot_idx)],
                        static_cast<unsigned>(cfg_.block_size), offset);
    sqe->flags = 0;
    if (cfg_.io_mode == IoMode::ForcedAsync) sqe->flags |= IOSQE_ASYNC;
    if (linked) sqe->flags |= IOSQE_IO_LINK;
    sqe->user_data = (static_cast<uint64_t>(slot_idx) << 4) | kOpWrite;
    if (first) {
        sl.in_use = true;
        sl.file = file;
        sl.seq = seq_counter_++;
        sl.t_prep = now;
        sl.t_submit = 0;
        in_flight_slots_++;
        touched_slots_.push_back(slot_idx);
    }
    sl.pending_cqes++;
    in_flight_ops_++;
    bytes_submitted_total_ += static_cast<uint64_t>(cfg_.block_size);
    out.issued_operations++;
    (void)linked;
    return true;
}

bool WriteWorkload::submit_fsync(int slot_idx, int file, bool second_of_pair, uint64_t now,
                                 WorkloadStats& out) {
    struct io_uring_sqe* sqe = io_uring_get_sqe(&ring_);
    if (!sqe) {
        if (!second_of_pair) free_slots_.push_back(slot_idx);
        return false;
    }
    Slot& sl = slots_[static_cast<size_t>(slot_idx)];
    const bool first = !sl.in_use;
    FileState& fs = files_[static_cast<size_t>(file)];
    io_uring_prep_fsync(sqe, fs.fd, 0);
    sqe->flags = 0;
    if (cfg_.io_mode == IoMode::ForcedAsync) sqe->flags |= IOSQE_ASYNC;
    sqe->user_data = (static_cast<uint64_t>(slot_idx) << 4) | kOpFsync;
    if (first) {
        sl.in_use = true;
        sl.file = file;
        sl.seq = seq_counter_++;
        sl.t_prep = now;
        sl.t_submit = 0;
        in_flight_slots_++;
        touched_slots_.push_back(slot_idx);
    }
    sl.pending_cqes++;
    in_flight_ops_++;
    out.issued_operations++;
    return true;
}

void WriteWorkload::process_cqe(struct io_uring_cqe* cqe, uint64_t now,
                                Competitor* competitor, WorkloadStats& out) {
    const uint64_t ud = cqe->user_data;
    const int slot_idx = static_cast<int>(ud >> 4);
    const uint64_t kind = ud & 0xfULL;
    if (slot_idx < 0 || static_cast<size_t>(slot_idx) >= slots_.size()) {
        out.failed_operations++;
        return;
    }
    Slot& sl = slots_[static_cast<size_t>(slot_idx)];
    const uint64_t lat = (sl.t_submit > 0 && now >= sl.t_submit) ? now - sl.t_submit : 0;
    bool success = false;
    if (kind == kOpWrite) {
        if (cqe->res == cfg_.block_size) {
            success = true;
            out.write_operations++;
            out.write_bytes += static_cast<uint64_t>(cfg_.block_size);
        } else {
            out.failed_operations++;
            if (cqe->res >= 0) out.short_writes++;
        }
        if ((cfg_.workload == Workload::WriteFsync ||
             cfg_.workload == Workload::MultiFileFsync) && sl.file >= 0 &&
            static_cast<size_t>(sl.file) < files_.size()) {
            FileState& fs = files_[static_cast<size_t>(sl.file)];
            if (fs.writes_pending > 0) fs.writes_pending--;
            if (fs.writes_pending == 0 && fs.writes_in_batch >= cfg_.fsync_frequency &&
                !fs.fsync_inflight && !fs.fsync_pending) {
                fs.fsync_pending = true;
            }
        }
    } else if (kind == kOpFsync) {
        if (cqe->res == 0) {
            success = true;
            out.fsync_operations++;
        } else {
            out.failed_operations++;
        }
        if (sl.file >= 0) {
            if ((cfg_.workload == Workload::WriteFsync ||
                 cfg_.workload == Workload::MultiFileFsync) &&
                static_cast<size_t>(sl.file) < files_.size()) {
                FileState& fs = files_[static_cast<size_t>(sl.file)];
                fs.fsync_inflight = false;
                fs.fsync_pending = false;
                fs.writes_in_batch = 0;
                fs.batch_id++;
            }
        }
    } else {
        out.failed_operations++;
    }
    if (success) {
        out.completed_operations++;
        if ((sl.seq % static_cast<uint64_t>(cfg_.sample_every)) == 0) {
            out.latency_ns.add(lat);
            out.latency_samples++;
        }
    }
    sl.pending_cqes--;
    if (in_flight_ops_ > 0) in_flight_ops_--;
    if (sl.pending_cqes <= 0) {
        sl.pending_cqes = 0;
        sl.in_use = false;
        free_slots_.push_back(slot_idx);
        if (in_flight_slots_ > 0) in_flight_slots_--;
    }
    last_progress_ns_ = now;
    if (competitor) competitor->notify_completion(completion_counter_++);
}

void WriteWorkload::run_phase_impl(uint64_t deadline, double watchdog_seconds,
                                   Competitor* competitor,
                                   const std::atomic<bool>& external_stop,
                                   WorkloadStats& out) {
    const uint64_t phase_start = now_monotonic_ns();
    last_progress_ns_ = phase_start;
    const uint64_t watchdog_ns = watchdog_seconds > 0
                                     ? static_cast<uint64_t>(watchdog_seconds * 1e9)
                                     : 0;
    const int depth = cfg_.queue_depth;
    free_slots_.clear();
    for (int i = depth - 1; i >= 0; --i) free_slots_.push_back(i);
    for (auto& s : slots_) {
        s = Slot{};
    }
    for (auto& fs : files_) {
        fs.writes_in_batch = 0;
        fs.writes_pending = 0;
        fs.fsync_pending = false;
        fs.fsync_inflight = false;
    }
    in_flight_slots_ = 0;
    in_flight_ops_ = 0;
    seq_counter_ = 0;
    completion_counter_ = 0;
    next_file_ = 0;
    writes_since_fsync_ = 0;
    bool cap_stopped = false;
    bool stop_loop = false;
    std::string loop_error;
    const bool same_file_pair = cfg_.workload == Workload::SameFileFsync;
    const bool batch_mode = cfg_.workload == Workload::WriteFsync ||
                            cfg_.workload == Workload::MultiFileFsync;

    auto submit_touched = [&]() -> bool {
        if (touched_slots_.empty()) return true;
        const uint64_t t_submit = now_monotonic_ns();
        for (int s : touched_slots_) {
            Slot& sl = slots_[static_cast<size_t>(s)];
            sl.t_submit = t_submit;
            if (sl.t_submit >= sl.t_prep) out.prep_ns.add(sl.t_submit - sl.t_prep);
        }
        const uint64_t ts0 = now_monotonic_ns();
        int ret = io_uring_submit(&ring_);
        const uint64_t ts1 = now_monotonic_ns();
        if (ts1 >= ts0) out.submit_syscall_ns.add(ts1 - ts0);
        touched_slots_.clear();
        if (ret < 0) {
            loop_error = std::string("io_uring_submit failed: ") + std::strerror(-ret);
            return false;
        }
        if (ret == 0) {
            loop_error = "io_uring_submit returned 0 with queued SQEs";
            return false;
        }
        last_progress_ns_ = now_monotonic_ns();
        return true;
    };

    auto production = [&](bool active) {
        if (!active || cap_stopped) return;
        // Ask for as many SQEs as capacity allows, then submit them in one call.
        for (;;) {
            if (in_flight_slots_ >= depth) break;
            if (bytes_limit_reached_) { cap_stopped = true; break; }
            const unsigned need = same_file_pair ? 2u : 1u;
            if (io_uring_sq_space_left(&ring_) < need) break;
            bool progress = false;

            if (cfg_.workload == Workload::WriteOnly) {
                int f = static_cast<int>(next_file_++ % static_cast<uint64_t>(cfg_.file_count));
                if (!cap_allows_write()) {
                    bytes_limit_reached_ = true;
                    out.bytes_limit_reached = true;
                    out.stop_reason = "max_write_bytes_limit_reached";
                    cap_stopped = true;
                    break;
                }
                if (free_slots_.empty()) break;
                int slot = free_slots_.back();
                free_slots_.pop_back();
                if (!submit_write(slot, f, false, now_monotonic_ns(), out)) break;
                progress = true;
            } else if (batch_mode) {
                for (int f = 0; f < cfg_.file_count && in_flight_slots_ < depth; ++f) {
                    FileState& fs = files_[static_cast<size_t>(f)];
                    if (!fs.fsync_inflight && !fs.fsync_pending &&
                        fs.writes_in_batch < cfg_.fsync_frequency) {
                        if (!cap_allows_write()) {
                            bytes_limit_reached_ = true;
                            out.bytes_limit_reached = true;
                            out.stop_reason = "max_write_bytes_limit_reached";
                            cap_stopped = true;
                            break;
                        }
                        if (free_slots_.empty()) break;
                        int slot = free_slots_.back();
                        free_slots_.pop_back();
                        if (!submit_write(slot, f, false, now_monotonic_ns(), out)) break;
                        fs.writes_in_batch++;
                        fs.writes_pending++;
                        progress = true;
                    } else if (fs.fsync_pending && !fs.fsync_inflight) {
                        if (free_slots_.empty()) break;
                        int slot = free_slots_.back();
                        free_slots_.pop_back();
                        if (!submit_fsync(slot, f, false, now_monotonic_ns(), out)) break;
                        fs.fsync_inflight = true;
                        fs.fsync_pending = false;
                        progress = true;
                    }
                    if (cap_stopped) break;
                }
            } else if (same_file_pair) {
                if (!cap_allows_write()) {
                    bytes_limit_reached_ = true;
                    out.bytes_limit_reached = true;
                    out.stop_reason = "max_write_bytes_limit_reached";
                    cap_stopped = true;
                    break;
                }
                if (free_slots_.empty()) break;
                int slot = free_slots_.back();
                free_slots_.pop_back();
                const uint64_t now = now_monotonic_ns();
                if (!submit_write(slot, 0, true, now, out)) break;
                if (!submit_fsync(slot, 0, true, now, out)) {
                    loop_error = "failed to obtain second SQE for linked write+fsync pair";
                    break;
                }
                progress = true;
            } else {  // MixedWriteFsync: unordered independent writes and fsyncs.
                int f = static_cast<int>(next_file_++ % static_cast<uint64_t>(cfg_.file_count));
                if (writes_since_fsync_ >= static_cast<uint64_t>(cfg_.fsync_frequency)) {
                    if (free_slots_.empty()) break;
                    int slot = free_slots_.back();
                    free_slots_.pop_back();
                    if (!submit_fsync(slot, f, false, now_monotonic_ns(), out)) break;
                    writes_since_fsync_ = 0;
                    progress = true;
                } else {
                    if (!cap_allows_write()) {
                        bytes_limit_reached_ = true;
                        out.bytes_limit_reached = true;
                        out.stop_reason = "max_write_bytes_limit_reached";
                        cap_stopped = true;
                        break;
                    }
                    if (free_slots_.empty()) break;
                    int slot = free_slots_.back();
                    free_slots_.pop_back();
                    if (!submit_write(slot, f, false, now_monotonic_ns(), out)) break;
                    writes_since_fsync_++;
                    progress = true;
                }
            }
            if (!progress || !loop_error.empty()) break;
        }
        if (!loop_error.empty()) stop_loop = true;
    };

    while (!stop_loop && !external_stop.load(std::memory_order_relaxed)) {
        const uint64_t now = now_monotonic_ns();
        if (now >= deadline && in_flight_slots_ == 0) break;
        if (cap_stopped && in_flight_slots_ == 0) break;

        const bool before_deadline = now < deadline;
        const bool active = before_deadline && active_at(phase_start, now);
        production(active);
        if (!stop_loop && !submit_touched()) stop_loop = true;
        if (bytes_limit_reached_) cap_stopped = true;

        bool got_progress = false;
        while (!stop_loop) {
            struct io_uring_cqe* cqes[64];
            unsigned n = io_uring_peek_batch_cqe(&ring_, cqes, 64);
            if (n > 0) {
                const uint64_t tr0 = now_monotonic_ns();
                for (unsigned i = 0; i < n; ++i) {
                    process_cqe(cqes[i], now_monotonic_ns(), competitor, out);
                }
                io_uring_cq_advance(&ring_, n);
                const uint64_t tr1 = now_monotonic_ns();
                if (tr1 >= tr0) out.completion_processing_ns.add(tr1 - tr0);
                got_progress = true;
                continue;
            }
            if (in_flight_slots_ == 0) break;
            struct __kernel_timespec ts {};
            ts.tv_sec = 0;
            ts.tv_nsec = 20 * 1000 * 1000;
            struct io_uring_cqe* cqe = nullptr;
            int w = io_uring_wait_cqe_timeout(&ring_, &cqe, &ts);
            if (w == 0) {
                const uint64_t tr0 = now_monotonic_ns();
                process_cqe(cqe, now_monotonic_ns(), competitor, out);
                io_uring_cqe_seen(&ring_, cqe);
                const uint64_t tr1 = now_monotonic_ns();
                if (tr1 >= tr0) out.completion_processing_ns.add(tr1 - tr0);
                got_progress = true;
                continue;
            }
            if (w == -EINTR) continue;
            if (w == -ETIME) break;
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
        const uint64_t now2 = now_monotonic_ns();
        if (watchdog_ns > 0 && in_flight_slots_ > 0 &&
            now2 - last_progress_ns_ > watchdog_ns) {
            out.watchdog_triggered = true;
            out.error = "watchdog: no write/fsync completion for " +
                        std::to_string(watchdog_seconds) + " s with " +
                        std::to_string(in_flight_slots_) + " requests in flight";
            break;
        }
        if (!got_progress && in_flight_slots_ == 0 && before_deadline && !active) {
            // Idle interval in the alternating churn pattern. Sleep toward the
            // next burst or the deadline in short chunks so stop is responsive.
            double period = cfg_.burst_seconds + cfg_.idle_seconds;
            double rel = static_cast<double>(now2 - phase_start) / 1e9;
            double pos = period > 0.0 ? std::fmod(rel, period) : 0.0;
            double rem = period > 0.0 ? (period - pos) : 0.02;
            uint64_t sleep_ns = static_cast<uint64_t>(std::max(0.0, rem) * 1e9);
            sleep_ns = std::min<uint64_t>(sleep_ns, 5000000ULL);
            sleep_ns = std::min<uint64_t>(sleep_ns, deadline > now2 ? deadline - now2 : 0);
            if (sleep_ns > 0) sleep_ns_interruptible(sleep_ns, external_stop);
        } else if (!got_progress && in_flight_slots_ == 0 && before_deadline &&
                   active && !cap_stopped) {
            // Defensive backoff: production should always be able to submit
            // when the ring is empty and the window is active.
            sleep_ns_interruptible(1000000ULL, external_stop);
        }
    }
    if (bytes_limit_reached_) {
        out.bytes_limit_reached = true;
        if (out.stop_reason.empty()) out.stop_reason = "max_write_bytes_limit_reached";
    }
    if (!loop_error.empty() && out.error.empty()) out.error = loop_error;
    uint64_t phase_end = now_monotonic_ns();
    out.elapsed_seconds = ns_to_s(phase_end - phase_start);
}

bool WriteWorkload::run_phase(double seconds, Competitor* competitor,
                              const std::atomic<bool>& external_stop,
                              double watchdog_seconds, WorkloadStats& out,
                              std::string* error) {
    out = WorkloadStats{};
    if (seconds <= 0) {
        if (error) *error = "phase duration must be > 0";
        return false;
    }
    const uint64_t deadline = now_monotonic_ns() + static_cast<uint64_t>(seconds * 1e9);
    run_phase_impl(deadline, watchdog_seconds, competitor, external_stop, out);
    if (!out.error.empty()) {
        if (error) *error = out.error;
        return false;
    }
    if (out.interrupted) {
        if (error) *error = "interrupted by signal";
        return false;
    }
    return true;
}

}  // namespace iowq
