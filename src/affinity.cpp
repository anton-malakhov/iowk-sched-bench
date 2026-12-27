#include "iowqbench/affinity.hpp"

#include "iowqbench/common.hpp"

#include <cerrno>
#include <cstring>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace iowq {

bool CpuSet::parse(const std::string& text, CpuSet& out, std::string* error) {
    out.clear();
    std::string s = trim(text);
    if (s.empty()) {
        if (error) *error = "empty CPU set";
        return false;
    }
    for (const auto& raw_part : split(s, ',')) {
        std::string part = trim(raw_part);
        if (part.empty()) {
            if (error) *error = "empty component in CPU set";
            return false;
        }
        size_t dash = part.find('-');
        if (dash == std::string::npos) {
            int cpu = -1;
            if (!parse_int(part, cpu) || cpu < 0 || cpu >= CPU_SETSIZE) {
                if (error) *error = "invalid CPU id: " + part;
                return false;
            }
            out.insert(cpu);
        } else {
            std::string a = trim(part.substr(0, dash));
            std::string b = trim(part.substr(dash + 1));
            int lo = -1, hi = -1;
            if (!parse_int(a, lo) || !parse_int(b, hi) || lo < 0 || hi < lo ||
                hi >= CPU_SETSIZE) {
                if (error) *error = "invalid CPU range: " + part;
                return false;
            }
            for (int cpu = lo; cpu <= hi; ++cpu) out.insert(cpu);
        }
    }
    if (out.empty()) {
        if (error) *error = "CPU set is empty";
        return false;
    }
    return true;
}

CpuSet CpuSet::from_cpu_set(const cpu_set_t& set, int max_cpu) {
    CpuSet out;
    int limit = std::min(max_cpu, CPU_SETSIZE);
    for (int cpu = 0; cpu < limit; ++cpu) {
        if (CPU_ISSET(cpu, &set)) out.insert(cpu);
    }
    return out;
}

CpuSet CpuSet::range(int begin, int end) {
    CpuSet out;
    for (int cpu = begin; cpu <= end; ++cpu) out.insert(cpu);
    return out;
}

bool CpuSet::is_subset_of(const CpuSet& other) const {
    for (int cpu : cpus_) {
        if (!other.contains(cpu)) return false;
    }
    return true;
}

CpuSet CpuSet::intersection(const CpuSet& other) const {
    CpuSet out;
    for (int cpu : cpus_) {
        if (other.contains(cpu)) out.insert(cpu);
    }
    return out;
}

CpuSet CpuSet::union_with(const CpuSet& other) const {
    CpuSet out = *this;
    for (int cpu : other.cpus_) out.insert(cpu);
    return out;
}

cpu_set_t CpuSet::to_cpu_set() const {
    cpu_set_t set;
    CPU_ZERO(&set);
    for (int cpu : cpus_) {
        if (cpu >= 0 && cpu < CPU_SETSIZE) CPU_SET(cpu, &set);
    }
    return set;
}

std::string CpuSet::to_string() const {
    if (cpus_.empty()) return "";
    std::ostringstream ss;
    auto it = cpus_.begin();
    bool first = true;
    while (it != cpus_.end()) {
        int start = *it;
        int end = start;
        auto next = std::next(it);
        while (next != cpus_.end() && *next == end + 1) {
            end = *next;
            ++next;
        }
        if (!first) ss << ',';
        first = false;
        if (start == end) ss << start;
        else ss << start << '-' << end;
        it = next;
    }
    return ss.str();
}

CpuSet current_affinity() {
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof(set), &set) != 0) return CpuSet();
    return CpuSet::from_cpu_set(set);
}

bool set_current_affinity(const CpuSet& set, std::string* error) {
    if (set.empty()) {
        if (error) *error = "refusing to set an empty affinity mask";
        return false;
    }
    cpu_set_t cset = set.to_cpu_set();
    if (sched_setaffinity(0, sizeof(cset), &cset) != 0) {
        if (error) *error = std::string("sched_setaffinity(") + set.to_string() +
                            ") failed: " + std::strerror(errno);
        return false;
    }
    return true;
}

bool pin_current_thread(int cpu, std::string* error) {
    CpuSet set;
    set.insert(cpu);
    if (!set_current_affinity(set, error)) return false;
    CpuSet actual = current_affinity();
    if (actual != set) {
        if (error) {
            *error = "affinity verification failed after pinning to CPU " +
                     std::to_string(cpu) + ": effective mask is " + actual.to_string();
        }
        return false;
    }
    return true;
}

bool get_tid_affinity(int tid, CpuSet& out, std::string* error) {
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(tid, sizeof(set), &set) != 0) {
        if (error) {
            *error = "sched_getaffinity(" + std::to_string(tid) +
                     ") failed: " + std::strerror(errno);
        }
        return false;
    }
    out = CpuSet::from_cpu_set(set);
    return true;
}

ThreadSchedInfo get_tid_sched(int tid) {
    ThreadSchedInfo info;
    info.tid = tid;
    errno = 0;
    int pol = sched_getscheduler(tid);
    if (pol < 0) {
        info.error = std::string("sched_getscheduler: ") + std::strerror(errno);
        return info;
    }
    struct sched_param sp {};
    if (sched_getparam(tid, &sp) != 0) {
        info.error = std::string("sched_getparam: ") + std::strerror(errno);
        return info;
    }
    errno = 0;
    int nice_val = getpriority(PRIO_PROCESS, static_cast<id_t>(tid));
    if (nice_val == -1 && errno != 0) {
        info.error = std::string("getpriority: ") + std::strerror(errno);
        return info;
    }
    info.policy = pol & ~SCHED_RESET_ON_FORK;
    info.priority = sp.sched_priority;
    info.nice = nice_val;
    info.ok = true;
    return info;
}

std::string policy_name(int policy) {
    switch (policy & ~SCHED_RESET_ON_FORK) {
        case SCHED_OTHER: return "OTHER";
        case SCHED_BATCH: return "BATCH";
        case SCHED_IDLE: return "IDLE";
        case SCHED_FIFO: return "FIFO";
        case SCHED_RR: return "RR";
        default: return "UNKNOWN(" + std::to_string(policy) + ")";
    }
}

bool parse_policy(const std::string& s, int& policy) {
    const std::string l = lower(trim(s));
    if (l == "other" || l == "sched_other" || l == "normal") policy = SCHED_OTHER;
    else if (l == "batch" || l == "sched_batch") policy = SCHED_BATCH;
    else if (l == "idle" || l == "sched_idle") policy = SCHED_IDLE;
    else return false;
    return true;
}

std::string policy_to_string(int policy) { return policy_name(policy); }

bool set_current_policy_and_nice(const std::string& policy, int nice,
                                 std::string* error) {
    int pol = SCHED_OTHER;
    if (!parse_policy(policy, pol)) {
        if (error) *error = "unsupported scheduling policy: " + policy;
        return false;
    }
    if (nice < -20 || nice > 19) {
        if (error) *error = "nice value out of range [-20, 19]";
        return false;
    }
    // Apply nice first, then policy, so that SCHED_IDLE/ BATCH transitions
    // are verified against the requested values. Lowering priority (nice >= 0)
    // does not require privileges.
    errno = 0;
    if (setpriority(PRIO_PROCESS, 0, nice) != 0) {
        if (error) *error = std::string("setpriority(") + std::to_string(nice) +
                            ") failed: " + std::strerror(errno);
        return false;
    }
    struct sched_param sp {};
    sp.sched_priority = 0;
    if (sched_setscheduler(0, pol, &sp) != 0) {
        if (error) *error = std::string("sched_setscheduler(") + policy +
                            ") failed: " + std::strerror(errno);
        return false;
    }
    ThreadSchedInfo actual = get_tid_sched(static_cast<int>(syscall(SYS_gettid)));
    if (!actual.ok) {
        if (error) *error = "could not verify scheduler state: " + actual.error;
        return false;
    }
    if (actual.policy != pol) {
        if (error) *error = "policy verification failed: expected " + policy_name(pol) +
                            ", got " + policy_name(actual.policy);
        return false;
    }
    if (pol != SCHED_IDLE && actual.nice != nice) {
        if (error) *error = "nice verification failed: expected " + std::to_string(nice) +
                            ", got " + std::to_string(actual.nice);
        return false;
    }
    return true;
}

}  // namespace iowq
