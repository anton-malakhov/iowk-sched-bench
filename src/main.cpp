#include "iowqbench/engine.hpp"
#include "iowqbench/options.hpp"

#include <csignal>
#include <iostream>

namespace {

void handle_signal(int) {
    iowq::g_stop_requested.store(true, std::memory_order_relaxed);
}

}  // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);
    std::signal(SIGHUP, handle_signal);

    iowq::ParseResult parsed = iowq::parse_cli(argc, argv);
    if (!parsed.ok) {
        std::cerr << "error: " << parsed.error << "\n";
        std::cerr << "Try '" << argv[0] << " --help' for usage.\n";
        return 2;
    }
    if (parsed.config.help) {
        std::cout << iowq::usage_text();
        return 0;
    }
    if (parsed.config.version) {
        std::cout << iowq::version_text() << "\n";
        return 0;
    }
    if (parsed.config.inspect) {
        return iowq::run_inspect(parsed.config);
    }
    return iowq::run_trial(parsed.config);
}
