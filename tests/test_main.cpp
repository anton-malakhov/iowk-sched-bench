#include "iowqbench/affinity.hpp"
#include "iowqbench/common.hpp"
#include "iowqbench/histogram.hpp"
#include "iowqbench/iowq.hpp"
#include "iowqbench/json.hpp"
#include "iowqbench/options.hpp"
#include "iowqbench/result.hpp"
#include "iowqbench/topology.hpp"
#include "iowqbench/worker_monitor.hpp"

#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace iowq;

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool cond, const std::string& msg) {
    g_checks++;
    if (!cond) {
        g_failures++;
        std::cerr << "FAIL: " << msg << "\n";
    }
}

void check_near(double a, double b, double tol, const std::string& msg) {
    check(std::fabs(a - b) <= tol, msg + " (got " + std::to_string(a) + ", expected " +
                                          std::to_string(b) + ")");
}

void test_sha256() {
    Sha256 s;
    s.update("abc", 3);
    check(s.final_hex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA-256 known vector");
}

void test_cpuset() {
    CpuSet s;
    std::string err;
    check(CpuSet::parse("0-3,8,10-11", s, &err), "parse CPU set");
    check(s.to_string() == "0-3,8,10-11", "format CPU set round trip: " + s.to_string());
    check(s.size() == 7, "CPU set size");
    check(s.contains(0) && s.contains(3) && s.contains(8) && s.contains(11), "CPU set membership");
    check(!s.contains(4) && !s.contains(9), "CPU set absence");
    CpuSet bad;
    check(!CpuSet::parse("", bad, &err), "empty CPU set rejected");
    check(!CpuSet::parse("5-2", bad, &err), "reversed range rejected");
    check(!CpuSet::parse("1,x", bad, &err), "non-numeric CPU rejected");
    CpuSet a, b;
    CpuSet::parse("2,4", a);
    CpuSet::parse("4,6", b);
    check(a.intersection(b).to_string() == "4", "intersection");
    check(a.union_with(b).to_string() == "2,4,6", "union");
    check(a.is_subset_of(a.union_with(b)), "subset");
    check(!a.is_subset_of(b), "not subset");
    cpu_set_t cs = a.to_cpu_set();
    check(CPU_ISSET(2, &cs) && CPU_ISSET(4, &cs) && !CPU_ISSET(3, &cs), "cpu_set_t conversion");
    check(CpuSet::from_cpu_set(cs) == a, "cpu_set_t round trip");
}

void test_histogram() {
    Histogram h;
    for (uint64_t i = 1; i <= 100; ++i) h.add(i * 1000000ULL);  // 1 ms .. 100 ms in ns
    check(h.count() == 100, "histogram count");
    check(h.min() == 1000000ULL, "histogram min exact");
    check(h.max() == 100000000ULL, "histogram max exact");
    check_near(h.mean(), 50.5e6, 1.0, "histogram mean");
    check_near(h.stddev(), 28866070.047722, 1.0, "histogram stddev");
    uint64_t p50 = h.percentile(0.50);
    uint64_t p99 = h.percentile(0.99);
    check(p50 >= 50000000ULL && p50 <= 50000000ULL * 1.07, "histogram p50 bucket");
    check(p99 >= 99000000ULL && p99 <= 99000000ULL * 1.07, "histogram p99 bucket");
    check(h.percentile(0.0) == 1000000ULL, "histogram p0 exact min");
    check(h.percentile(1.0) == 100000000ULL, "histogram p100 exact max");
    check(h.percentile(0.9999) >= p99, "histogram monotonic percentiles");
    check(Histogram::max_relative_quantization_error() <= 0.0625 + 1e-12,
          "histogram quantization bound");

    Histogram h2;
    for (uint64_t v = 0; v < 16; ++v) h2.add(v);
    check(h2.percentile(0.5) == 7, "histogram exact small values p50 (nearest rank)");
    check(h2.percentile(0.99) == 15, "histogram exact small values p99");
    check(h2.min() == 0 && h2.max() == 15, "histogram small min/max");

    Histogram merged;
    merged.merge(h);
    merged.merge(h2);
    check(merged.count() == 116, "histogram merge count");
    check(merged.min() == 0 && merged.max() == 100000000ULL, "histogram merge min/max");
    check(merged.percentile(0.5) >= 41000000ULL && merged.percentile(0.5) <= 45000000ULL,
          "merged p50 in expected region");

    Histogram empty;
    check(empty.count() == 0 && empty.percentile(0.5) == 0, "empty histogram");
    auto sum = summarize_ns(h);
    check(sum.count == 100 && sum.p50_us >= 50000.0, "latency summary");
}

void test_iowq_mask_narrowing() {
    CpuSet req, user;
    CpuSet::parse("4,6", req);
    CpuSet::parse("2,4", user);
    check(expected_effective_iowq_mask(req, user).to_string() == "4",
          "overlapping user mask narrows io-wq mask");
    CpuSet::parse("4", req);
    CpuSet::parse("2", user);
    check(expected_effective_iowq_mask(req, user).to_string() == "4",
          "disjoint user mask leaves io-wq mask intact");
    CpuSet::parse("0-31", req);
    CpuSet::parse("2", user);
    check(expected_effective_iowq_mask(req, user).to_string() == "2",
          "all-CPU request narrows to producer CPU when overlapping");
}

void test_json() {
    JsonBuilder jb;
    jb.begin_object();
    jb.kv("a", 1);
    jb.kv("b", "x\"y\n");
    jb.key("arr");
    jb.begin_array();
    jb.value(1.5);
    jb.value(nullptr);
    jb.end_array();
    jb.key("obj");
    jb.begin_object();
    jb.kv("ok", true);
    jb.end_object();
    jb.end_object();
    const std::string s = jb.str();
    check(s == "{\"a\":1,\"b\":\"x\\\"y\\n\",\"arr\":[1.5,null],\"obj\":{\"ok\":true}}",
          "JSON writer output: " + s);
    JsonBuilder nanj;
    nanj.begin_object();
    nanj.kv("v", std::numeric_limits<double>::quiet_NaN());
    nanj.end_object();
    check(nanj.str() == "{\"v\":null}", "JSON NaN becomes null");
}

void test_options() {
    {
        const char* argv[] = {"iowq-bench", "--io-mode", "forced-async", "--submission-mode", "continuous"};
        ParseResult pr = parse_cli(5, const_cast<char**>(argv));
        check(pr.ok && pr.config.submission_mode == "continuous", "continuous async reads");
        argv[2] = "sync";
        check(!parse_cli(5, const_cast<char**>(argv)).ok, "sync continuous rejected");
        argv[4] = "invalid";
        check(!parse_cli(5, const_cast<char**>(argv)).ok, "invalid submission mode rejected");
    }
    {
        const char* argv[] = {"iowq-bench", "--workload", "cached-read", "--io-mode", "sync",
                              "--queue-depth", "2", "--duration", "1"};
        ParseResult pr = parse_cli(9, const_cast<char**>(argv));
        check(!pr.ok, "sync depth 2 rejected");
    }
    {
        const char* argv[] = {"iowq-bench", "--workload", "write-only", "--duration", "1"};
        ParseResult pr = parse_cli(5, const_cast<char**>(argv));
        check(!pr.ok, "write workload without opt-in rejected");
    }
    {
        const char* argv[] = {"iowq-bench", "--workload", "multi-ring", "--workers", "3"};
        ParseResult pr = parse_cli(5, const_cast<char**>(argv));
        check(pr.ok, "multi-ring valid: " + pr.error);
        check(pr.config.io_mode == IoMode::ForcedAsync, "multi-ring defaults to forced-async");
    }
    {
        const char* argv[] = {"iowq-bench", "--workload", "cached-read", "--io-mode", "forced-async",
                              "--competitor-mode", "compute", "--competitor-nice", "19",
                              "--placement", "shared", "--duration", "1"};
        ParseResult pr = parse_cli(13, const_cast<char**>(argv));
        check(pr.ok, "shared forced-async valid: " + pr.error);
        check(pr.config.competitor_nice == 19, "nice parsed");
        check(static_cast<CompetitorMode>(pr.config.competitor_mode) == CompetitorMode::Compute,
              "competitor mode parsed");
    }
    {
        const char* argv[] = {"iowq-bench", "--workload", "cached-read", "--unknown-flag"};
        ParseResult pr = parse_cli(4, const_cast<char**>(argv));
        check(!pr.ok, "unknown option rejected");
    }
    {
        const char* argv[] = {"iowq-bench", "--workload", "cached-read", "--competitor-nice", "20"};
        ParseResult pr = parse_cli(5, const_cast<char**>(argv));
        check(!pr.ok, "nice 20 rejected");
    }
    {
        const char* argv[] = {"iowq-bench", "--inspect", "--json"};
        ParseResult pr = parse_cli(3, const_cast<char**>(argv));
        check(pr.ok && pr.config.inspect && pr.config.inspect_json, "inspect json parse");
    }
    {
        const char* argv[] = {"iowq-bench", "--workload", "worker-churn"};
        ParseResult pr = parse_cli(3, const_cast<char**>(argv));
        check(!pr.ok, "unknown workload rejected");
    }
}

void test_topology() {
    CpuSet original = current_affinity();
    Topology topo = discover_topology(&original);
    check(topo.online.size() > 0, "online CPUs discovered");
    check(topo.permitted == original, "permitted CPUs match current affinity");
    check(!topo.cores.empty(), "physical cores discovered");
    if (topo.permitted.size() >= 4 && topo.cores.size() >= 3) {
        std::string err;
        auto selected = topo.select_cores(3, "auto", &err);
        check(selected.size() == 3, "auto-select three cores: " + err);
        if (selected.size() == 3) {
            std::set<int> core_ids;
            for (int cpu : selected) {
                const auto* core = topo.find_core_for_cpu(cpu);
                check(core != nullptr, "selected CPU has a core");
                if (core) core_ids.insert(core->index);
                const CpuInfo* ci = topo.find_cpu(cpu);
                check(ci && ci->permitted, "selected CPU is permitted");
            }
            check(core_ids.size() == 3, "auto-selected cores are distinct");
            const CpuInfo* a = topo.find_cpu(selected[0]);
            const CpuInfo* b = topo.find_cpu(selected[1]);
            if (a && b) check(a->core_class == b->core_class, "auto-selected cores share class");
        }
        auto pv = validate_single_ring_placement(topo, selected[0], selected[1],
                                                 std::optional<int>(selected[1]), false);
        check(pv.ok, "shared placement validation accepts competitor on io CPU");
        auto bad = validate_single_ring_placement(topo, selected[0], selected[0],
                                                  std::nullopt, false);
        check(!bad.ok, "producer == io CPU rejected");
        const PhysicalCore* pc = topo.find_core_for_cpu(selected[1]);
        if (pc && pc->cpus.size() > 1) {
            int sib = -1;
            for (int c : pc->cpus) if (c != selected[1]) sib = c;
            if (sib >= 0) {
                auto smt = validate_single_ring_placement(topo, selected[0], selected[1],
                                                          std::optional<int>(sib), false);
                check(!smt.ok, "SMT sibling competitor placement rejected");
            }
        }
    }
    if (topo.permitted.size() >= 1) {
        int a = *topo.permitted.values().begin();
        auto bad_offline = validate_single_ring_placement(topo, a, 9999, std::nullopt, false);
        check(!bad_offline.ok, "offline CPU rejected");
    }
}

void test_affinity() {
    CpuSet original = current_affinity();
    check(!original.empty(), "current affinity non-empty");
    if (!original.empty()) {
        int cpu = *original.values().begin();
        std::string err;
        bool ok = pin_current_thread(cpu, &err);
        check(ok, "pin to permitted CPU: " + err);
        CpuSet now = current_affinity();
        check(now.size() == 1 && now.contains(cpu), "affinity verified after pin");
        std::string err2;
        check(set_current_affinity(original, &err2), "restore original affinity: " + err2);
        ThreadSchedInfo sched = get_tid_sched(static_cast<int>(::syscall(SYS_gettid)));
        check(sched.ok, "read own scheduling state: " + sched.error);
        check(sched.policy == SCHED_OTHER || sched.policy == SCHED_BATCH || sched.policy == SCHED_IDLE,
              "own policy is non-RT");
    }
}

void test_worker_record() {
    WorkerRecord r;
    r.first_seen_ns = 1'000'000'000ULL;
    r.last_seen_ns = 6'000'000'000ULL;
    check_near(r.lifetime_seconds(), 5.0, 1e-9, "worker lifetime");
    r.last_seen_ns = 0;
    check_near(r.lifetime_seconds(), 0.0, 1e-9, "worker lifetime non-negative");
}

void test_result_schema() {
    TrialResult r;
    r.timestamp = "2026-01-01T00:00:00Z";
    r.machine_id = "m";
    r.kernel_version = "7.0.0";
    r.benchmark_git_commit = "abc";
    r.benchmark_binary_sha256 = "def";
    r.compiler_version = "g++";
    r.liburing_version = "2.5";
    r.suite = "unit";
    r.run_id = "unit";
    r.workload = "cached-read";
    r.io_mode = "forced-async";
    r.competitor_mode = "none";
    r.valid = true;
    auto path = std::filesystem::temp_directory_path() / "iowq-bench-unit-trial.json";
    r.write_json(path.string());
    std::string text;
    {
        std::ifstream f(path);
        text.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    for (const char* key : {"\"timestamp\"", "\"worker_sched_delay_p99_us\":null",
                            "\"valid\":true", "\"trace_events_lost\":0",
                            "\"competitor_nice\":null", "\"invalid_reason\":null"}) {
        check(text.find(key) != std::string::npos, std::string("trial JSON contains ") + key);
    }
    std::filesystem::remove(path);
}

}  // namespace

int main() {
    test_sha256();
    test_cpuset();
    test_histogram();
    test_iowq_mask_narrowing();
    test_json();
    test_options();
    test_topology();
    test_affinity();
    test_worker_record();
    test_result_schema();
    std::cout << "unit tests: " << (g_checks - g_failures) << "/" << g_checks << " checks passed\n";
    if (g_failures) {
        std::cerr << g_failures << " check(s) failed\n";
        return 1;
    }
    return 0;
}
