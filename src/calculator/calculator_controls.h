// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "calculator/calculator.h"
#include <array>

enum class PadLayout { Mpc, Calculator };

inline constexpr Calculator::Key calculator_pad_key(PadLayout layout, unsigned pad) {
    using K = Calculator::Key;
    constexpr std::array<K, 16> mpc {
        K::D1,K::D2,K::D3,K::D4, K::D5,K::D6,K::D7,K::D8,
        K::D9,K::D0,K::Dot,K::Equals, K::Add,K::Sub,K::Mul,K::Div
    };
    constexpr std::array<K, 16> calculator {
        K::D0,K::Dot,K::Equals,K::Add, K::D1,K::D2,K::D3,K::Sub,
        K::D4,K::D5,K::D6,K::Mul, K::D7,K::D8,K::D9,K::Div
    };
    return (layout == PadLayout::Calculator ? calculator : mpc)[pad];
}

inline constexpr Calculator::Key shifted_calculator_key(Calculator::Key key) {
    using K = Calculator::Key;
    switch (key) {
    case K::D0: return K::DoubleZero;
    case K::Sub: return K::Sign;
    case K::Mul: return K::Sqrt;
    case K::Div: return K::Percent;
    default: return key;
    }
}

inline const char* calculator_key_label(Calculator::Key key) {
    using K = Calculator::Key;
    constexpr const char* labels[] = {"0","1","2","3","4","5","6","7","8","9",
        ".","=","+","−","×","÷","% Percent","± Sign","√ Root","00"};
    return key <= K::DoubleZero ? labels[unsigned(key)] : "";
}
