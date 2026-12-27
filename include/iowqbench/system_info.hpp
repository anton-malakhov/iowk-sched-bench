#pragma once

#include "iowqbench/common.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace iowq {

struct IoSnapshot {
    uint64_t rchar = 0;
    uint64_t wchar = 0;
    uint64_t syscr = 0;
    uint64_t syscw = 0;
    uint64_t read_bytes = 0;
    uint64_t write_bytes = 0;
    uint64_t cancelled_write_bytes = 0;
    uint64_t minor_faults = 0;
    uint64_t major_faults = 0;
    uint64_t voluntary_ctx_switches = 0;
    uint64_t nonvoluntary_ctx_switches = 0;
    bool proc_io_ok = false;
};

IoSnapshot read_io_snapshot();
uint64_t process_cpu_time_ns();
std::optional<uint64_t> process_cpu_migrations();
std::string kernel_release();
std::string hostname_string();
std::string default_machine_id();
std::string read_os_pretty_name();
std::optional<uint64_t> read_task_schedstat_runtime_ns(int tid);
std::optional<uint64_t> read_task_schedstat_wait_ns(int tid);
uint64_t read_int_file(const std::string& path, uint64_t fallback = 0);

}  // namespace iowq
