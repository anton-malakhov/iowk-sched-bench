#include "iowqbench/competitor.hpp"

#include <cerrno>
#include <cstring>
#include <linux/futex.h>
#include <sys/eventfd.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>
#endif

namespace iowq {

namespace {

uint64_t thread_cpu_ns() {
    struct timespec ts {};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000000ULL +
           static_cast<uint64_t>(ts.tv_nsec);
}

long futex_wait(std::atomic<uint32_t>* addr, uint32_t expected) {
    return syscall(SYS_futex, reinterpret_cast<uint32_t*>(addr), FUTEX_WAIT,
                   expected, nullptr, nullptr, 0);
}

long futex_wake_addr(std::atomic<uint32_t>* addr, int n) {
    return syscall(SYS_futex, reinterpret_cast<uint32_t*>(addr), FUTEX_WAKE, n,
                   nullptr, nullptr, 0);
}

}  // namespace

Competitor::Competitor(CompetitorConfig cfg) : cfg_(std::move(cfg)) {}

Competitor::~Competitor() { stop(); }

bool Competitor::start() {
    if (cfg_.mode == CompetitorMode::None) {
        started_once_ = true;
        return true;
    }
    if (started_once_) return init_ok_;
    started_once_ = true;
    if (cfg_.cpu < 0) {
        init_ok_ = false;
        init_error_ = "competitor CPU is not configured";
        return false;
    }
    if (cfg_.mode == CompetitorMode::Park) {
        eventfd_ = eventfd(0, EFD_CLOEXEC);
        if (eventfd_ < 0) {
            init_ok_ = false;
            init_error_ = std::string("eventfd() failed: ") + std::strerror(errno);
            return false;
        }
    }
    started_.store(true, std::memory_order_release);
    thread_ = std::thread([this] { run(); });
    std::unique_lock<std::mutex> lock(ready_mu_);
    ready_cv_.wait(lock, [this] { return ready_; });
    return init_ok_;
}

void Competitor::stop() {
    if (!started_.load(std::memory_order_acquire)) return;
    stop_.store(true, std::memory_order_seq_cst);
    if (cfg_.mode == CompetitorMode::Adaptive) {
        generation_.fetch_add(1, std::memory_order_seq_cst);
        sys_futex_wake();
    }
    if (eventfd_ >= 0) {
        uint64_t one = 1;
        ssize_t r = write(eventfd_, &one, sizeof(one));
        (void)r;
    }
    if (thread_.joinable()) thread_.join();
    if (eventfd_ >= 0) {
        close(eventfd_);
        eventfd_ = -1;
    }
}

void Competitor::sys_futex_wake() {
    futex_wake_addr(&generation_, 1);
}

void Competitor::publish_work(uint64_t units) {
    work_units_.store(units, std::memory_order_relaxed);
}

uint64_t Competitor::do_work_unit() {
    // A small private integer kernel with no allocation and no shared cache-line
    // writes. The result is folded into a checksum kept in this thread's state.
    uint64_t x = checksum_local_ ^ 0x9e3779b97f4a7c15ULL;
    x += work_local_ * 0xbf58476d1ce4e5b9ULL;
    for (uint64_t i = 0; i < kWorkUnitRounds; ++i) {
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        x *= 0x2545F4914F6CDD1DULL;
    }
    checksum_local_ += x;
    work_local_++;
    if ((work_local_ - work_published_) >= 16) {
        work_units_.store(work_local_, std::memory_order_relaxed);
        work_published_ = work_local_;
    }
    return x;
}

void Competitor::interruptible_sleep_ns(uint64_t ns) {
    constexpr uint64_t kMaxChunk = 5000000ULL;  // keep shutdown responsive
    while (ns > 0 && !stop_.load(std::memory_order_relaxed)) {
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

void Competitor::run_compute_loop(bool yield_after_burst, bool fixed_sleep) {
    const uint64_t burst_ns = static_cast<uint64_t>(cfg_.burst_us) * 1000ULL;
    const double duty = cfg_.duty_cycle;
    const bool throttle = !fixed_sleep && duty < 100.0;

    if (!yield_after_burst && !fixed_sleep && duty >= 100.0) {
        while (!stop_.load(std::memory_order_relaxed)) {
            do_work_unit();
        }
        return;
    }
    if (!fixed_sleep && duty <= 0.0) {
        while (!stop_.load(std::memory_order_relaxed)) {
            interruptible_sleep_ns(10000000ULL);
        }
        return;
    }
    uint64_t period_ns = 0;
    if (throttle && duty > 0.0) {
        period_ns = static_cast<uint64_t>(
            static_cast<double>(burst_ns) * 100.0 / duty);
        if (period_ns < burst_ns) period_ns = burst_ns;
    }
    while (!stop_.load(std::memory_order_relaxed)) {
        uint64_t cycle_start = now_monotonic_ns();
        // Burst is measured in CPU time, not elapsed time, so preemption does
        // not silently shorten the competitor's requested work quantum.
        uint64_t cpu_start = thread_cpu_ns();
        while (!stop_.load(std::memory_order_relaxed)) {
            do_work_unit();
            do_work_unit();
            do_work_unit();
            do_work_unit();
            if (thread_cpu_ns() - cpu_start >= burst_ns) break;
        }
        if (stop_.load(std::memory_order_relaxed)) break;
        if (yield_after_burst) {
            sched_yield();
            yield_local_++;
            if ((yield_local_ - yield_published_) >= 1024) {
                yield_calls_.store(yield_local_, std::memory_order_relaxed);
                yield_published_ = yield_local_;
            }
        }
        if (fixed_sleep) {
            sleep_calls_local_++;
            sleep_calls_.store(sleep_calls_local_, std::memory_order_relaxed);
            interruptible_sleep_ns(static_cast<uint64_t>(cfg_.sleep_us) * 1000ULL);
        } else if (period_ns > 0) {
            uint64_t elapsed = now_monotonic_ns() - cycle_start;
            if (elapsed < period_ns) {
                sleep_calls_local_++;
                sleep_calls_.store(sleep_calls_local_, std::memory_order_relaxed);
                interruptible_sleep_ns(period_ns - elapsed);
            }
        }
    }
}

void Competitor::run_adaptive() {
    uint32_t seen = generation_.load(std::memory_order_acquire);
    const uint64_t spin_ns = static_cast<uint64_t>(cfg_.spin_us) * 1000ULL;
    while (!stop_.load(std::memory_order_relaxed)) {
        uint64_t cpu_start = thread_cpu_ns();
        while (!stop_.load(std::memory_order_relaxed)) {
            do_work_unit();
            if (generation_.load(std::memory_order_relaxed) != seen) break;
            if (thread_cpu_ns() - cpu_start >= spin_ns) break;
        }
        if (stop_.load(std::memory_order_relaxed)) break;
        uint32_t g = generation_.load(std::memory_order_acquire);
        if (g != seen) {
            seen = g;
            continue;
        }
        // Race-free parking protocol:
        //   worker: parked=1 (seq_cst); recheck generation/stop; futex_wait(gen, seen)
        //   notifier: gen++ (seq_cst); if parked==1 futex_wake(gen)
        // futex_wait itself checks the word atomically, closing the window
        // between the recheck and sleeping. Stop uses the same wake path.
        parked_.store(1, std::memory_order_seq_cst);
        if (stop_.load(std::memory_order_seq_cst)) {
            parked_.store(0, std::memory_order_release);
            break;
        }
        g = generation_.load(std::memory_order_seq_cst);
        if (g != seen) {
            seen = g;
            parked_.store(0, std::memory_order_release);
            continue;
        }
        parks_local_++;
        adaptive_parks_.store(parks_local_, std::memory_order_relaxed);
        futex_wait(&generation_, seen);
        parked_.store(0, std::memory_order_release);
        wakeups_local_++;
        adaptive_wakeups_.store(wakeups_local_, std::memory_order_relaxed);
        seen = generation_.load(std::memory_order_acquire);
    }
}

void Competitor::run_park() {
    while (!stop_.load(std::memory_order_relaxed)) {
        uint64_t value = 0;
        ssize_t r = read(eventfd_, &value, sizeof(value));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
    }
}

void Competitor::run() {
    int tid = static_cast<int>(syscall(SYS_gettid));
    tid_.store(tid, std::memory_order_release);

    std::string err;
    if (!pin_current_thread(cfg_.cpu, &err)) {
        init_ok_ = false;
        init_error_ = err;
        affinity_ok_ = false;
    } else {
        CpuSet mask = current_affinity();
        affinity_effective_ = mask.to_string();
        affinity_ok_ = mask.contains(cfg_.cpu);
    }
    ThreadSchedInfo before = get_tid_sched(tid);
    if (init_ok_ && cfg_.mode != CompetitorMode::None) {
        if (!set_current_policy_and_nice(cfg_.policy, cfg_.nice, &err)) {
            init_ok_ = false;
            init_error_ = err;
            policy_ok_ = false;
        }
    }
    ThreadSchedInfo after = get_tid_sched(tid);
    if (!after.ok) {
        if (init_ok_) {
            init_ok_ = false;
            init_error_ = "could not read competitor scheduling state: " + after.error;
        }
        policy_ok_ = false;
    } else {
        policy_effective_ = policy_name(after.policy);
        nice_effective_ = after.nice;
        int want_policy = SCHED_OTHER;
        parse_policy(cfg_.policy, want_policy);
        if (after.policy != want_policy) {
            policy_ok_ = false;
            if (init_ok_) {
                init_ok_ = false;
                init_error_ = "competitor policy mismatch: requested " + cfg_.policy +
                              ", effective " + policy_effective_;
            }
        }
        if (want_policy != SCHED_IDLE && after.nice != cfg_.nice) {
            policy_ok_ = false;
            if (init_ok_) {
                init_ok_ = false;
                init_error_ = "competitor nice mismatch: requested " +
                              std::to_string(cfg_.nice) + ", effective " +
                              std::to_string(after.nice);
            }
        }
    }
    (void)before;

    {
        std::lock_guard<std::mutex> lock(ready_mu_);
        ready_ = true;
    }
    ready_cv_.notify_all();
    if (!init_ok_) {
        publish_work(work_local_);
        checksum_.store(checksum_local_, std::memory_order_relaxed);
        return;
    }

    switch (cfg_.mode) {
        case CompetitorMode::None:
            break;
        case CompetitorMode::Compute:
            run_compute_loop(false, false);
            break;
        case CompetitorMode::ComputeYield:
            run_compute_loop(true, false);
            break;
        case CompetitorMode::Sleep:
            run_compute_loop(false, true);
            break;
        case CompetitorMode::Spin: {
            uint64_t x = 0x123456789abcdefULL;
            while (!stop_.load(std::memory_order_relaxed)) {
                x = x * 6364136223846793005ULL + 1442695040888963407ULL;
                asm volatile("" : "+r"(x));
            }
            checksum_local_ += x;
            break;
        }
        case CompetitorMode::Pause:
            while (!stop_.load(std::memory_order_relaxed)) {
#if defined(__x86_64__) || defined(__i386__)
                _mm_pause();
#else
                asm volatile("nop");
#endif
            }
            break;
        case CompetitorMode::Yield:
            while (!stop_.load(std::memory_order_relaxed)) {
                sched_yield();
                yield_local_++;
                if ((yield_local_ - yield_published_) >= 1024) {
                    yield_calls_.store(yield_local_, std::memory_order_relaxed);
                    yield_published_ = yield_local_;
                }
            }
            break;
        case CompetitorMode::Park:
            run_park();
            break;
        case CompetitorMode::Adaptive:
            run_adaptive();
            break;
    }
    work_units_.store(work_local_, std::memory_order_relaxed);
    yield_calls_.store(yield_local_, std::memory_order_relaxed);
    adaptive_parks_.store(parks_local_, std::memory_order_relaxed);
    adaptive_wakeups_.store(wakeups_local_, std::memory_order_relaxed);
    sleep_calls_.store(sleep_calls_local_, std::memory_order_relaxed);
    checksum_.store(checksum_local_, std::memory_order_relaxed);
}

CompetitorStats Competitor::stats() const {
    CompetitorStats s;
    s.started = started_.load(std::memory_order_acquire);
    s.init_ok = init_ok_;
    s.error = init_error_;
    s.tid = tid_.load(std::memory_order_acquire);
    s.policy_requested = cfg_.policy;
    s.policy_effective = policy_effective_;
    s.nice_requested = cfg_.nice;
    s.nice_effective = nice_effective_;
    s.cpu_requested = cfg_.cpu;
    s.affinity_effective = affinity_effective_;
    s.affinity_ok = affinity_ok_;
    s.policy_ok = policy_ok_;
    s.work_units_total = work_units_.load(std::memory_order_relaxed);
    s.checksum = checksum_.load(std::memory_order_relaxed);
    s.yield_calls_total = yield_calls_.load(std::memory_order_relaxed);
    s.sleep_calls_total = sleep_calls_.load(std::memory_order_relaxed);
    s.adaptive_parks_total = adaptive_parks_.load(std::memory_order_relaxed);
    s.adaptive_wakeups_total = adaptive_wakeups_.load(std::memory_order_relaxed);
    s.notification_count = notification_count_;
    s.notification_cost_ns_total = notification_cost_ns_total_;
    return s;
}

}  // namespace iowq
