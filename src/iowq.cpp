#include "iowqbench/iowq.hpp"

#include <cerrno>
#include <cstring>

namespace iowq {

bool init_ring(unsigned entries, io_uring* ring, std::string* error) {
    if (entries < 2) entries = 2;
    int ret = io_uring_queue_init(entries, ring, 0);
    if (ret < 0) {
        if (error) {
            *error = "io_uring_queue_init(" + std::to_string(entries) +
                     ") failed: " + std::strerror(-ret) + " (" + std::to_string(-ret) + ")";
        }
        return false;
    }
    return true;
}

bool register_iowq_affinity(io_uring* ring, const CpuSet& mask, std::string* error) {
    if (mask.empty()) {
        if (error) *error = "refusing to register an empty io-wq affinity mask";
        return false;
    }
    cpu_set_t set = mask.to_cpu_set();
    int ret = io_uring_register_iowq_aff(ring, sizeof(set), &set);
    if (ret < 0) {
        if (error) {
            *error = "io_uring_register_iowq_aff(" + mask.to_string() +
                     ") failed: " + std::strerror(-ret) + " (" + std::to_string(-ret) + ")";
        }
        return false;
    }
    return true;
}

bool query_iowq_max_workers(io_uring* ring, unsigned& bounded, unsigned& unbounded,
                            std::string* error) {
    unsigned values[2] = {0, 0};
    int ret = io_uring_register_iowq_max_workers(ring, values);
    if (ret < 0) {
        if (error) {
            *error = std::string("io_uring_register_iowq_max_workers(query) failed: ") +
                     std::strerror(-ret) + " (" + std::to_string(-ret) + ")";
        }
        return false;
    }
    bounded = values[0];
    unbounded = values[1];
    return true;
}

bool apply_iowq_max_workers(io_uring* ring, unsigned requested_bounded,
                            unsigned requested_unbounded, IowqState& state,
                            std::string* error) {
    state.requested_bounded = requested_bounded;
    state.requested_unbounded = requested_unbounded;
    unsigned cur_b = 0, cur_u = 0;
    std::string err;
    if (!query_iowq_max_workers(ring, cur_b, cur_u, &err)) {
        if (error) *error = err;
        return false;
    }
    state.previous_bounded = cur_b;
    state.previous_unbounded = cur_u;
    if (requested_bounded == 0 && requested_unbounded == 0) {
        state.effective_bounded = cur_b;
        state.effective_unbounded = cur_u;
        return true;
    }
    unsigned values[2] = {requested_bounded, requested_unbounded};
    int ret = io_uring_register_iowq_max_workers(ring, values);
    if (ret < 0) {
        if (error) {
            *error = std::string("io_uring_register_iowq_max_workers(set ") +
                     std::to_string(requested_bounded) + "," +
                     std::to_string(requested_unbounded) + ") failed: " +
                     std::strerror(-ret) + " (" + std::to_string(-ret) + ")";
        }
        return false;
    }
    // On success values[] contains the previous limits; re-query for the
    // effective values (the kernel may clamp to RLIMIT_NPROC).
    state.limits_modified = true;
    unsigned eff_b = 0, eff_u = 0;
    if (!query_iowq_max_workers(ring, eff_b, eff_u, &err)) {
        if (error) *error = err;
        return false;
    }
    state.effective_bounded = eff_b;
    state.effective_unbounded = eff_u;
    return true;
}

CpuSet expected_effective_iowq_mask(const CpuSet& requested,
                                    const CpuSet& submitter_user_mask) {
    CpuSet inter = requested.intersection(submitter_user_mask);
    if (!inter.empty()) return inter;
    return requested;
}

}  // namespace iowq
