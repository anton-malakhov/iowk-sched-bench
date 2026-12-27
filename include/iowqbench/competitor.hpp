#pragma once

#include "iowqbench/affinity.hpp"
#include "iowqbench/common.hpp"
#include "iowqbench/options.hpp"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

namespace iowq {

struct CompetitorConfig {
    CompetitorMode mode = CompetitorMode::None;
    int cpu = -1;
    std::string policy = "OTHER";
    int nice = 0;
    double duty_cycle = 100.0;
    int burst_us = 100;
    int sleep_us = 1000;
    int spin_us = 100;
    int adaptive_notify_every = 1;
};

struct CompetitorStats {
    bool started = false;
    bool init_ok = true;
    std::string error;
    int tid = 0;
    std::string policy_requested;
    std::string policy_effective;
    int nice_requested = 0;
    int nice_effective = 0;
    int cpu_requested = -1;
    std::string affinity_effective;
    bool affinity_ok = true;
    bool policy_ok = true;
    uint64_t work_units_total = 0;
    uint64_t checksum = 0;
    uint64_t yield_calls_total = 0;
    uint64_t sleep_calls_total = 0;
    uint64_t adaptive_parks_total = 0;
    uint64_t adaptive_wakeups_total = 0;
    uint64_t notification_count = 0;
    uint64_t notification_cost_ns_total = 0;
};

class Competitor {
public:
    explicit Competitor(CompetitorConfig cfg);
    ~Competitor();

    bool start();  // returns false if init error; error in init_error()
    void stop();
    const std::string& init_error() const { return init_error_; }
    bool active() const { return cfg_.mode != CompetitorMode::None; }
    int tid() const { return tid_.load(std::memory_order_acquire); }
    CompetitorConfig config() const { return cfg_; }
    uint64_t work_units() const { return work_units_.load(std::memory_order_relaxed); }
    uint64_t yield_calls() const { return yield_calls_.load(std::memory_order_relaxed); }

    // Called by the producer thread when an I/O completion is observed.
    // Only adaptive mode does work; measurement overhead is accumulated.
    inline void notify_completion(uint64_t seq) {
        if (cfg_.mode != CompetitorMode::Adaptive) return;
        if (cfg_.adaptive_notify_every > 1 &&
            (seq % static_cast<uint64_t>(cfg_.adaptive_notify_every)) != 0)
            return;
        uint64_t t0 = now_monotonic_ns();
        generation_.fetch_add(1, std::memory_order_seq_cst);
        if (parked_.load(std::memory_order_seq_cst) != 0) {
            sys_futex_wake();
        }
        uint64_t t1 = now_monotonic_ns();
        notification_count_++;
        notification_cost_ns_total_ += (t1 >= t0 ? t1 - t0 : 0);
    }

    CompetitorStats stats() const;

private:
    void run();
    void run_compute_loop(bool yield_after_burst, bool fixed_sleep);
    void run_adaptive();
    void run_park();
    uint64_t do_work_unit();
    void publish_work(uint64_t units);
    void sys_futex_wake();
    void interruptible_sleep_ns(uint64_t ns);

    CompetitorConfig cfg_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> started_{false};
    std::atomic<int> tid_{0};
    std::mutex ready_mu_;
    std::condition_variable ready_cv_;
    bool ready_ = false;
    bool init_ok_ = true;
    std::string init_error_;
    std::string policy_effective_;
    int nice_effective_ = 0;
    std::string affinity_effective_;
    bool affinity_ok_ = true;
    bool policy_ok_ = true;

    // Worker-owned local counters, published periodically.
    alignas(64) std::atomic<uint64_t> work_units_{0};
    bool started_once_ = false;
    alignas(64) std::atomic<uint64_t> yield_calls_{0};
    alignas(64) std::atomic<uint64_t> adaptive_parks_{0};
    alignas(64) std::atomic<uint64_t> adaptive_wakeups_{0};
    uint64_t checksum_local_ = 0;
    uint64_t work_local_ = 0;
    uint64_t work_published_ = 0;
    uint64_t yield_local_ = 0;
    uint64_t yield_published_ = 0;
    uint64_t parks_local_ = 0;
    uint64_t parks_published_ = 0;
    uint64_t wakeups_local_ = 0;
    uint64_t wakeups_published_ = 0;
    uint64_t sleep_calls_local_ = 0;
    std::atomic<uint64_t> sleep_calls_{0};
    std::atomic<uint64_t> checksum_{0};

    alignas(64) std::atomic<uint32_t> generation_{0};
    alignas(64) std::atomic<uint32_t> parked_{0};
    int eventfd_ = -1;
    uint64_t notification_count_ = 0;
    uint64_t notification_cost_ns_total_ = 0;
    // State used to implement adaptive parking in the competitor thread.
    static constexpr uint64_t kWorkUnitRounds = 128;
};

}  // namespace iowq
