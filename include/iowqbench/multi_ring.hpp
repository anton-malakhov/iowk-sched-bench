#pragma once

#include "iowqbench/common.hpp"
#include "iowqbench/iowq.hpp"
#include "iowqbench/options.hpp"
#include "iowqbench/workload.hpp"

#include <atomic>
#include <condition_variable>
#include <liburing.h>
#include <memory>
#include <mutex>
#include <thread>

namespace iowq {

struct MultiRingWorkerResult {
    int index = 0;
    int cpu = -1;
    std::string role;
    std::string policy_requested;
    std::string policy_effective;
    int nice = 0;
    int tid = 0;
    bool affinity_ok = true;
    bool policy_ok = true;
    uint64_t completed_operations = 0;
    uint64_t failed_operations = 0;
    uint64_t logical_read_bytes = 0;
    uint64_t work_units = 0;
    uint64_t checksum = 0;
    uint64_t content_checks = 0;
    uint64_t content_mismatches = 0;
    uint64_t latency_samples = 0;
    Histogram latency_ns;
    double elapsed_seconds = 0.0;
    std::string error;
};

struct MultiRingOutcome {
    double elapsed_seconds = 0.0;
    std::vector<MultiRingWorkerResult> workers;
    Histogram merged_latency_ns;
    uint64_t completed_operations = 0;
    uint64_t failed_operations = 0;
    uint64_t logical_read_bytes = 0;
    uint64_t work_units = 0;
    uint64_t content_checks = 0;
    uint64_t content_mismatches = 0;
    uint64_t latency_samples = 0;
    double wall_clock_seconds = 0.0;
};

class MultiRingWorkload {
public:
    MultiRingWorkload() = default;
    ~MultiRingWorkload();

    MultiRingWorkload(const MultiRingWorkload&) = delete;
    MultiRingWorkload& operator=(const MultiRingWorkload&) = delete;

    bool setup(const Config& cfg, const std::vector<int>& cores, int io_core_cpu,
               std::string* error);
    bool start_workers(std::string* error);
    bool run_phase(double seconds, const std::atomic<bool>& external_stop,
                   double watchdog_seconds, MultiRingOutcome& outcome, std::string* error);
    void finish();

    bool uses_ring() const { return true; }
    const IowqState& first_iowq_state() const;
    CpuSet requested_mask_union() const;
    CpuSet effective_mask_union() const;
    std::vector<CpuSet> expected_worker_masks() const;
    const std::vector<int>& cores() const { return cores_; }
    int io_core_cpu() const { return io_core_cpu_; }
    const std::string& temp_file_path() const { return temp_path_; }
    uint64_t file_size_bytes() const { return file_size_; }
    int app_worker_count() const;
    int opportunistic_worker_index() const;
    std::string multi_ring_json(const MultiRingOutcome& outcome, double measurement_elapsed) const;

private:
    struct WorkerState {
        int index = 0;
        int cpu = -1;
        std::string role;
        std::string policy_requested = "OTHER";
        int nice = 0;
        MultiRingWorkerResult result;
        io_uring ring{};
        bool ring_initialized = false;
        IowqState iowq_state;
        std::vector<void*> buffers;
        struct Slot {
            uint64_t offset = 0;
            uint64_t seq = 0;
            uint64_t t_prep = 0;
            uint64_t t_submit = 0;
            bool in_flight = false;
        };
        std::vector<Slot> slots;
        std::vector<int> free_slots;
        std::thread thread;
    };

    struct Shared {
        std::mutex mu;
        std::condition_variable cv;
        int initialized = 0;
        int done = 0;
        uint64_t phase_id = 0;
        uint64_t phase_start_ns = 0;
        double phase_seconds = 0.0;
        bool stop = false;
        std::string init_error;
        std::string error;
    };

    bool create_and_warm_file(std::string* error);
    void worker_main(WorkerState* ws);
    bool init_worker(WorkerState* ws, std::string* error);
    void run_worker_phase(WorkerState* ws, uint64_t phase_start, double seconds,
                          double watchdog_seconds);
    bool verify_buffer(const WorkerState& ws, size_t slot) const;
    uint64_t offset_for(int worker_index, uint64_t seq) const;
    void cleanup_workers();

    Config cfg_;
    std::vector<int> cores_;
    int io_core_cpu_ = -1;
    int fd_ = -1;
    std::string temp_path_;
    bool temp_unlinked_ = false;
    uint64_t file_size_ = 0;
    uint64_t nblocks_ = 0;
    std::vector<std::unique_ptr<WorkerState>> workers_;
    Shared shared_;
    std::atomic<bool> abort_{false};
    bool started_ = false;
    bool file_created_ = false;
};

}  // namespace iowq
