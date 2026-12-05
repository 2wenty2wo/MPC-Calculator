// SPDX-License-Identifier: AGPL-3.0-only
#include "calculator/calculator.h"
#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
Calculator::Key parse_key(std::string_view key) {
    constexpr std::array<std::string_view, 47> keys {
        "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
        ".", "=", "+", "-", "*", "/", "%", "neg", "sqrt", "00",
        "del", "ac", "m+", "m-", "mr", "mc", "undo", "redo",
        "sin", "cos", "tan", "pi", "ln", "log", "sqr", "pow",
        "(", ")", "rec", "fact", "exp", "drg",
        "asin", "acos", "atan", "pow10", "ans"
    };
    for (unsigned i = 0; i < keys.size(); ++i)
        if (key == keys[i]) return static_cast<Calculator::Key>(i);
    throw std::invalid_argument("Unknown key: " + std::string(key));
}
}

// One calculation per line. "sci" and "std" switch the engine mode.
int main() {
    std::ios::sync_with_stdio(false);
    try {
        for (std::string line; std::getline(std::cin, line);) {
            Calculator calculator;
            std::istringstream commands(line);
            for (std::string key; commands >> key;) {
                if (key == "sci" || key == "std") calculator.set_scientific(key == "sci");
                else calculator.press(parse_key(key));
                std::cout << calculator.result() << '\t' << calculator.expression()
                          << '\t' << calculator.error_message() << '\n';
            }
            std::cout << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
