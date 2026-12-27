#pragma once

#include "iowqbench/common.hpp"
#include "iowqbench/competitor.hpp"
#include "iowqbench/iowq.hpp"
#include "iowqbench/options.hpp"
#include "iowqbench/workload.hpp"

#include <atomic>
#include <liburing.h>

namespace iowq {

class CachedReadWorkload {
public:
    CachedReadWorkload() = default;
    ~CachedReadWorkload();

    CachedReadWorkload(const CachedReadWorkload&) = delete;
    CachedReadWorkload& operator=(const CachedReadWorkload&) = delete;

    bool setup(const Config& cfg, int producer_cpu, const CpuSet& original_cpus,
               const CpuSet& iowq_mask, std::string* error);
    bool run_phase(double seconds, Competitor* competitor,
                   const std::atomic<bool>& external_stop, double watchdog_seconds,
                   WorkloadStats& out, std::string* error);
    void cleanup();

    const IowqState& iowq_state() const { return iowq_state_; }
    bool uses_ring() const { return use_ring_; }
    const std::string& temp_file_path() const { return temp_path_; }
    uint64_t file_size_bytes() const { return file_size_; }
    unsigned ring_entries() const {
        if (!use_ring_) return 0;
        return static_cast<unsigned>(std::max(32, cfg_.queue_depth * 2 + 16));
    }

private:
    bool create_and_warm_file(std::string* error);
    bool allocate_buffers(std::string* error);
    uint64_t offset_for(uint64_t seq) const;
    bool verify_buffer(int slot) const;
    void run_sync_phase(uint64_t deadline_ns, double watchdog_seconds,
                        const std::atomic<bool>& external_stop, WorkloadStats& out);
    void run_async_phase(uint64_t deadline_ns, double watchdog_seconds,
                         Competitor* competitor,
                         const std::atomic<bool>& external_stop, WorkloadStats& out);

    struct Slot {
        uint64_t offset = 0;
        uint64_t seq = 0;
        uint64_t t_prep = 0;
        uint64_t t_submit = 0;
        bool in_flight = false;
        int next_verify_seq = 0;
    };

    Config cfg_;
    bool sync_ = false;
    bool use_ring_ = false;
    int fd_ = -1;
    std::string temp_path_;
    bool temp_unlinked_ = false;
    uint64_t file_size_ = 0;
    uint64_t nblocks_ = 0;
    std::vector<void*> buffers_;
    std::vector<Slot> slots_;
    std::vector<int> free_slots_;
    io_uring ring_{};
    bool ring_initialized_ = false;
    IowqState iowq_state_;
    uint64_t seq_counter_ = 0;
    uint64_t checksum_ = 0;
};

}  // namespace iowq
