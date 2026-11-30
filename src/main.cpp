// SPDX-License-Identifier: AGPL-3.0-only
#include "calculator/calculator_app.h"
#include "calculator/offline.h"
#include "runtime/control_socket.h"
#include "runtime/inventory.h"
#include "runtime/options.h"
#include "runtime/run_app.h"
#include <cstring>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>

int main(int argc, char** argv) {
    umask(0077);
    try {
        if (argc == 3 && std::strcmp(argv[1], "--self-test") == 0) return calculator_self_test(argv[2]);
        if (auto code = run_calculator_tool(argc, argv)) return *code;
        auto options = parse_options(argc, argv, "calculator");
        switch (options.mode) {
        case Options::Mode::Run: {
            if (options.app != "calculator") throw std::runtime_error("Unknown app: " + options.app);
            CalculatorApp app(calculator_settings_path(), !options.headless);
            const int result = run_app(app, options);
            app.flush_settings();
            return finish_calculator_session(result, app.exit_action());
        }
        case Options::Mode::Control: return send_control_command(options.runtime, options.command);
        case Options::Mode::ControlStream: return stream_control_commands(options.runtime);
        case Options::Mode::Hardware: return print_hardware();
        }
    } catch (const std::exception& error) {
        std::cerr << "MPC Calculator: " << error.what() << '\n';
    }
    return 1;
}
