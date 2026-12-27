#pragma once

#include "iowqbench/affinity.hpp"
#include "iowqbench/common.hpp"

#include <liburing.h>
#include <string>

namespace iowq {

struct IowqState {
    bool affinity_registered = false;
    CpuSet requested_mask;
    CpuSet expected_effective_mask;
    bool narrowed_by_user_mask = false;
    bool limits_modified = false;
    unsigned previous_bounded = 0;
    unsigned previous_unbounded = 0;
    unsigned requested_bounded = 0;   // 0 = leave unchanged
    unsigned requested_unbounded = 0; // 0 = leave unchanged
    unsigned effective_bounded = 0;
    unsigned effective_unbounded = 0;
};

bool init_ring(unsigned entries, io_uring* ring, std::string* error);
bool register_iowq_affinity(io_uring* ring, const CpuSet& mask, std::string* error);
bool query_iowq_max_workers(io_uring* ring, unsigned& bounded, unsigned& unbounded,
                            std::string* error);
bool apply_iowq_max_workers(io_uring* ring, unsigned requested_bounded,
                            unsigned requested_unbounded, IowqState& state,
                            std::string* error);

// Mirrors __set_cpus_allowed_ptr(): the saved userspace mask narrows the
// kernel-requested io-wq mask only when their intersection is non-empty.
CpuSet expected_effective_iowq_mask(const CpuSet& requested,
                                    const CpuSet& submitter_user_mask);

}  // namespace iowq
