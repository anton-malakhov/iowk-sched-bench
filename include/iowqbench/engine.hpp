#pragma once

#include "iowqbench/options.hpp"

#include <atomic>

namespace iowq {

extern std::atomic<bool> g_stop_requested;

int run_inspect(const Config& cfg);
int run_trial(Config cfg);

}  // namespace iowq
