#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string>

namespace iowq {

// Log-linear histogram with 16 sub-buckets per power-of-two octave.
// Values below 16 are exact. Above that, the reporting error of returning a
// bucket upper bound is at most 1/16 (6.25%) of the value.
class Histogram {
public:
    static constexpr int kSubBits = 4;
    static constexpr uint64_t kSubCount = 1ULL << kSubBits;
    static constexpr int kMaxMagnitude = 63;
    static constexpr size_t kExactBuckets = 16;
    static constexpr size_t kBucketCount =
        kExactBuckets + static_cast<size_t>(kMaxMagnitude - kSubBits + 1) * kSubCount;

    Histogram() { clear(); }

    void clear() {
        counts_.fill(0);
        count_ = 0;
        min_ = std::numeric_limits<uint64_t>::max();
        max_ = 0;
        sum_ = 0.0L;
        sum_sq_ = 0.0L;
    }

    void add(uint64_t v) {
        counts_[index(v)]++;
        count_++;
        if (v < min_) min_ = v;
        if (v > max_) max_ = v;
        sum_ += static_cast<long double>(v);
        sum_sq_ += static_cast<long double>(v) * static_cast<long double>(v);
    }

    void merge(const Histogram& other) {
        for (size_t i = 0; i < kBucketCount; ++i) counts_[i] += other.counts_[i];
        count_ += other.count_;
        if (other.count_ > 0) {
            min_ = std::min(min_, other.min_);
            max_ = std::max(max_, other.max_);
        }
        sum_ += other.sum_;
        sum_sq_ += other.sum_sq_;
    }

    uint64_t count() const { return count_; }
    uint64_t min() const { return count_ ? min_ : 0; }
    uint64_t max() const { return count_ ? max_ : 0; }
    double mean() const {
        return count_ ? static_cast<double>(sum_ / static_cast<long double>(count_)) : 0.0;
    }
    double stddev() const {
        if (count_ == 0) return 0.0;
        long double n = static_cast<long double>(count_);
        long double m = sum_ / n;
        long double var = sum_sq_ / n - m * m;
        if (var < 0.0L) var = 0.0L;
        return static_cast<double>(std::sqrt(var));
    }

    // p in [0,1]. Returns the upper bound of the bucket containing the
    // requested rank. Exact for values below 16 ns.
    uint64_t percentile(double p) const {
        if (count_ == 0) return 0;
        if (p <= 0.0) return min_;
        if (p >= 1.0) return max_;
        double rank_d = p * static_cast<double>(count_);
        uint64_t rank = static_cast<uint64_t>(std::ceil(rank_d));
        if (rank == 0) rank = 1;
        if (rank > count_) rank = count_;
        uint64_t acc = 0;
        for (size_t i = 0; i < kBucketCount; ++i) {
            if (counts_[i] == 0) continue;
            acc += counts_[i];
            if (acc >= rank) return bucket_upper(i);
        }
        return max_;
    }

    uint64_t percentile_us(double p) const {
        // Convert after selecting the bucket so quantisation stays explicit.
        return percentile(p);
    }

    static size_t index(uint64_t v) {
        if (v < kExactBuckets) return static_cast<size_t>(v);
        int m = 63 - __builtin_clzll(v);
        uint64_t sub = (v >> (m - kSubBits)) & (kSubCount - 1);
        return kExactBuckets +
               static_cast<size_t>(m - kSubBits) * static_cast<size_t>(kSubCount) +
               static_cast<size_t>(sub);
    }

    static uint64_t bucket_lower(size_t idx) {
        if (idx < kExactBuckets) return idx;
        size_t t = idx - kExactBuckets;
        int m = kSubBits + static_cast<int>(t / kSubCount);
        uint64_t sub = static_cast<uint64_t>(t % kSubCount);
        return (1ULL << m) + (sub << (m - kSubBits));
    }

    static uint64_t bucket_upper(size_t idx) {
        if (idx < kExactBuckets) return idx;
        size_t t = idx - kExactBuckets;
        int m = kSubBits + static_cast<int>(t / kSubCount);
        uint64_t sub = static_cast<uint64_t>(t % kSubCount);
        uint64_t lower = (1ULL << m) + (sub << (m - kSubBits));
        uint64_t width = 1ULL << (m - kSubBits);
        return lower + width - 1;
    }

    const std::array<uint64_t, kBucketCount>& counts() const { return counts_; }

    bool write_csv(const std::string& path) const {
        std::ofstream f(path);
        if (!f) return false;
        f << "bucket,lower_ns,upper_ns,count\n";
        for (size_t i = 0; i < kBucketCount; ++i) {
            if (counts_[i] == 0) continue;
            f << i << ',' << bucket_lower(i) << ',' << bucket_upper(i) << ',' << counts_[i] << '\n';
        }
        return static_cast<bool>(f);
    }

    static double max_relative_quantization_error() {
        // Bucket upper bound can overshoot the true value by at most width.
        // For buckets starting at 2^m, width / lower <= 2^(m-4)/2^m = 1/16.
        return 1.0 / static_cast<double>(kSubCount);
    }

private:
    std::array<uint64_t, kBucketCount> counts_{};
    uint64_t count_ = 0;
    uint64_t min_ = 0;
    uint64_t max_ = 0;
    long double sum_ = 0.0L;
    long double sum_sq_ = 0.0L;
};

struct LatencySummaryUs {
    uint64_t count = 0;
    double min_us = 0.0;
    double mean_us = 0.0;
    double stddev_us = 0.0;
    double p50_us = 0.0;
    double p90_us = 0.0;
    double p95_us = 0.0;
    double p99_us = 0.0;
    double p999_us = 0.0;
    double p9999_us = 0.0;
    double max_us = 0.0;
};

inline LatencySummaryUs summarize_ns(const Histogram& h) {
    LatencySummaryUs s;
    s.count = h.count();
    if (s.count == 0) return s;
    s.min_us = h.min() / 1000.0;
    s.mean_us = h.mean() / 1000.0;
    s.stddev_us = h.stddev() / 1000.0;
    s.p50_us = h.percentile(0.50) / 1000.0;
    s.p90_us = h.percentile(0.90) / 1000.0;
    s.p95_us = h.percentile(0.95) / 1000.0;
    s.p99_us = h.percentile(0.99) / 1000.0;
    s.p999_us = h.percentile(0.999) / 1000.0;
    s.p9999_us = h.percentile(0.9999) / 1000.0;
    s.max_us = h.max() / 1000.0;
    return s;
}

}  // namespace iowq
