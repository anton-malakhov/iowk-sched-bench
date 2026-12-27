#pragma once

#include "iowqbench/common.hpp"
#include "iowqbench/competitor.hpp"
#include "iowqbench/iowq.hpp"
#include "iowqbench/options.hpp"
#include "iowqbench/workload.hpp"

#include <atomic>
#include <liburing.h>

namespace iowq {

class WriteWorkload {
public:
    WriteWorkload() = default;
    ~WriteWorkload();

    WriteWorkload(const WriteWorkload&) = delete;
    WriteWorkload& operator=(const WriteWorkload&) = delete;

    bool setup(const Config& cfg, int producer_cpu, const CpuSet& iowq_mask,
               std::string* error);
    bool run_phase(double seconds, Competitor* competitor,
                   const std::atomic<bool>& external_stop, double watchdog_seconds,
                   WorkloadStats& out, std::string* error);
    void cleanup();

    const IowqState& iowq_state() const { return iowq_state_; }
    bool uses_ring() const { return ring_initialized_; }
    const std::string& test_run_directory() const { return run_dir_; }
    bool test_directory_created() const { return test_directory_created_; }
    bool fs_cleaned() const { return fs_cleaned_; }
    const std::string& fs_type() const { return fs_type_; }
    const std::string& fs_mount_point() const { return fs_mount_point_; }
    const std::string& fs_device() const { return fs_device_; }
    uint64_t file_size_bytes() const { return file_size_; }
    uint64_t bytes_submitted_total() const { return bytes_submitted_total_; }
    bool bytes_limit_reached() const { return bytes_limit_reached_; }
    const std::string& fsync_order() const { return fsync_order_; }

private:
    enum OpKind : uint64_t { kOpWrite = 1, kOpFsync = 2 };

    struct Slot {
        bool in_use = false;
        int pending_cqes = 0;
        int file = -1;
        uint64_t seq = 0;
        uint64_t t_prep = 0;
        uint64_t t_submit = 0;
    };

    struct FileState {
        int fd = -1;
        std::string path;
        uint64_t next_write_index = 0;
        int writes_in_batch = 0;
        int writes_pending = 0;
        bool fsync_pending = false;
        bool fsync_inflight = false;
        uint64_t batch_id = 0;
    };

    bool create_private_directory(std::string* error);
    bool create_files(std::string* error);
    bool allocate_buffers(std::string* error);
    bool submit_write(int slot, int file, bool linked, uint64_t now, WorkloadStats& out);
    bool submit_fsync(int slot, int file, bool second_of_pair, uint64_t now, WorkloadStats& out);
    bool cap_allows_write() const;
    void process_cqe(struct io_uring_cqe* cqe, uint64_t now, Competitor* competitor,
                     WorkloadStats& out);
    bool active_at(uint64_t phase_start, uint64_t now) const;
    void run_phase_impl(uint64_t deadline, double watchdog_seconds, Competitor* competitor,
                        const std::atomic<bool>& external_stop, WorkloadStats& out);
    const char* workload_name() const;

    Config cfg_;
    WorkloadStats* current_out_ = nullptr;
    int fd_ = -1;
    uint64_t file_size_ = 0;
    uint64_t nblocks_ = 0;
    std::vector<FileState> files_;
    std::vector<std::string> created_paths_;
    std::string run_dir_;
    bool test_directory_created_ = false;
    bool fs_cleaned_ = false;
    std::string fs_type_;
    std::string fs_mount_point_;
    std::string fs_device_;
    std::string fsync_order_;
    std::vector<void*> buffers_;
    std::vector<Slot> slots_;
    std::vector<int> free_slots_;
    std::vector<int> touched_slots_;
    io_uring ring_{};
    bool ring_initialized_ = false;
    IowqState iowq_state_;
    uint64_t seq_counter_ = 0;
    uint64_t completion_counter_ = 0;
    uint64_t next_file_ = 0;
    uint64_t bytes_submitted_total_ = 0;
    bool bytes_limit_reached_ = false;
    uint64_t writes_since_fsync_ = 0;
    int in_flight_slots_ = 0;
    int in_flight_ops_ = 0;
    uint64_t last_progress_ns_ = 0;
    bool phase_stop_ = false;
};

}  // namespace iowq
