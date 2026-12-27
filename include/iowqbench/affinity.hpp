#pragma once

#include <sched.h>
#include <set>
#include <string>
#include <vector>

namespace iowq {

// A compact CPU set used for parsing/propagation and conversion to cpu_set_t.
class CpuSet {
public:
    CpuSet() = default;

    static bool parse(const std::string& text, CpuSet& out, std::string* error = nullptr);
    static CpuSet from_cpu_set(const cpu_set_t& set, int max_cpu = CPU_SETSIZE);
    static CpuSet range(int begin, int end);

    bool empty() const { return cpus_.empty(); }
    size_t size() const { return cpus_.size(); }
    bool contains(int cpu) const { return cpus_.count(cpu) != 0; }
    void insert(int cpu) { if (cpu >= 0 && cpu < CPU_SETSIZE) cpus_.insert(cpu); }
    void erase(int cpu) { cpus_.erase(cpu); }
    void clear() { cpus_.clear(); }

    const std::set<int>& values() const { return cpus_; }
    std::vector<int> vector() const { return {cpus_.begin(), cpus_.end()}; }
    int first() const { return cpus_.empty() ? -1 : *cpus_.begin(); }

    bool is_subset_of(const CpuSet& other) const;
    CpuSet intersection(const CpuSet& other) const;
    CpuSet union_with(const CpuSet& other) const;
    bool operator==(const CpuSet& other) const { return cpus_ == other.cpus_; }
    bool operator!=(const CpuSet& other) const { return !(*this == other); }

    cpu_set_t to_cpu_set() const;
    std::string to_string() const;  // compact "0-3,8,10-11"

private:
    std::set<int> cpus_;
};

struct ThreadSchedInfo {
    int tid = 0;
    int policy = -1;
    int nice = 0;
    int priority = 0;
    bool ok = false;
    std::string error;
};

CpuSet current_affinity();
bool set_current_affinity(const CpuSet& set, std::string* error = nullptr);
bool pin_current_thread(int cpu, std::string* error = nullptr);
bool get_tid_affinity(int tid, CpuSet& out, std::string* error = nullptr);
ThreadSchedInfo get_tid_sched(int tid);
std::string policy_name(int policy);
bool parse_policy(const std::string& s, int& policy);
bool set_current_policy_and_nice(const std::string& policy, int nice, std::string* error = nullptr);
std::string policy_to_string(int policy);

}  // namespace iowq
