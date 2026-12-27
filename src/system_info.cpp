#include "iowqbench/system_info.hpp"

#include <dirent.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace iowq {

uint64_t read_int_file(const std::string& path, uint64_t fallback) {
    std::string s = trim(read_first_line(path));
    uint64_t v = 0;
    if (!parse_u64(s, v)) return fallback;
    return v;
}

IoSnapshot read_io_snapshot() {
    IoSnapshot s;
    std::ifstream f("/proc/self/io");
    if (f) {
        s.proc_io_ok = true;
        std::string line;
        while (std::getline(f, line)) {
            size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string key = line.substr(0, colon);
            uint64_t v = 0;
            if (!parse_u64(trim(line.substr(colon + 1)), v)) continue;
            if (key == "rchar") s.rchar = v;
            else if (key == "wchar") s.wchar = v;
            else if (key == "syscr") s.syscr = v;
            else if (key == "syscw") s.syscw = v;
            else if (key == "read_bytes") s.read_bytes = v;
            else if (key == "write_bytes") s.write_bytes = v;
            else if (key == "cancelled_write_bytes") s.cancelled_write_bytes = v;
        }
    }
    struct rusage ru {};
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        s.minor_faults = static_cast<uint64_t>(ru.ru_minflt);
        s.major_faults = static_cast<uint64_t>(ru.ru_majflt);
        s.voluntary_ctx_switches = static_cast<uint64_t>(ru.ru_nvcsw);
        s.nonvoluntary_ctx_switches = static_cast<uint64_t>(ru.ru_nivcsw);
    }
    return s;
}

uint64_t process_cpu_time_ns() {
    struct rusage ru {};
    if (getrusage(RUSAGE_SELF, &ru) != 0) return 0;
    uint64_t user = static_cast<uint64_t>(ru.ru_utime.tv_sec) * 1000000000ULL +
                    static_cast<uint64_t>(ru.ru_utime.tv_usec) * 1000ULL;
    uint64_t sys = static_cast<uint64_t>(ru.ru_stime.tv_sec) * 1000000000ULL +
                   static_cast<uint64_t>(ru.ru_stime.tv_usec) * 1000ULL;
    return user + sys;
}

std::optional<uint64_t> process_cpu_migrations() {
    DIR* dir = opendir("/proc/self/task");
    if (!dir) return std::nullopt;
    uint64_t total = 0;
    int found = 0;
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        if (ent->d_name[0] < '0' || ent->d_name[0] > '9') continue;
        std::ifstream f(std::string("/proc/self/task/") + ent->d_name + "/sched");
        if (!f) continue;
        std::string line;
        while (std::getline(f, line)) {
            if (line.find("se.nr_migrations") != std::string::npos) {
                size_t colon = line.find(':');
                if (colon == std::string::npos) break;
                uint64_t v = 0;
                if (parse_u64(trim(line.substr(colon + 1)), v)) {
                    total += v;
                    found++;
                }
                break;
            }
        }
    }
    closedir(dir);
    if (!found) return std::nullopt;
    return total;
}

std::string kernel_release() {
    struct utsname uts {};
    if (uname(&uts) == 0) return uts.release;
    return "unknown";
}

std::string hostname_string() {
    struct utsname uts {};
    if (uname(&uts) == 0) return uts.nodename;
    return "unknown";
}

std::string default_machine_id() {
    std::string host = hostname_string();
    std::string mid = trim(read_first_line("/etc/machine-id"));
    if (mid.empty()) mid = trim(read_first_line("/var/lib/dbus/machine-id"));
    std::string suffix = mid.size() >= 12 ? mid.substr(0, 12) : (mid.empty() ? "nomachineid" : mid);
    return sanitize_id(host) + "-" + sanitize_id(suffix);
}

std::string read_os_pretty_name() {
    std::ifstream f("/etc/os-release");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("PRETTY_NAME=", 0) == 0) {
            std::string v = line.substr(12);
            if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
                v = v.substr(1, v.size() - 2);
            return v;
        }
    }
    return "unknown";
}

namespace {
std::optional<uint64_t> task_schedstat_field(int tid, int field) {
    std::string text = read_first_line("/proc/self/task/" + std::to_string(tid) + "/schedstat");
    if (text.empty()) return std::nullopt;
    auto tok = split(text, ' ');
    if (static_cast<int>(tok.size()) <= field) return std::nullopt;
    uint64_t v = 0;
    if (!parse_u64(tok[static_cast<size_t>(field)], v)) return std::nullopt;
    return v;
}
}  // namespace

std::optional<uint64_t> read_task_schedstat_runtime_ns(int tid) {
    return task_schedstat_field(tid, 0);
}

std::optional<uint64_t> read_task_schedstat_wait_ns(int tid) {
    return task_schedstat_field(tid, 1);
}

}  // namespace iowq
