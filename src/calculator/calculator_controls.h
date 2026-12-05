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

// Scientific mode's Shift layer, by physical pad (0 = bottom left), in both layouts.
inline constexpr Calculator::Key scientific_pad_key(unsigned pad) {
    using K = Calculator::Key;
    constexpr std::array<K, 16> keys {
        K::Sign, K::Factorial, K::ExpE, K::AngleToggle,
        K::OpenParen, K::CloseParen, K::Sqrt, K::Reciprocal,
        K::Ln, K::Log, K::Square, K::Power,
        K::Sin, K::Cos, K::Tan, K::Pi,
    };
    return keys[pad];
}

// Pad Bank A, B and C.
enum class PadMode { Standard, Scientific, Graph };

// Unshifted pads. In Graph the = pad types x: the graph redraws as you type, so = has no job.
inline constexpr Calculator::Key mode_pad_key(PadLayout layout, unsigned pad, PadMode mode) {
    const auto key = calculator_pad_key(layout, pad);
    return mode == PadMode::Graph && key == Calculator::Key::Equals ? Calculator::Key::VariableX : key;
}

// Graph's Shift layer is Scientific's with |x| for n! and the constant e for D/R (graphs use radians).
inline constexpr Calculator::Key shifted_pad_key(PadLayout layout, unsigned pad, PadMode mode) {
    using K = Calculator::Key;
    if (mode == PadMode::Standard) return shifted_calculator_key(calculator_pad_key(layout, pad));
    const auto key = scientific_pad_key(pad);
    if (mode == PadMode::Graph && key == K::Factorial) return K::Abs;
    if (mode == PadMode::Graph && key == K::AngleToggle) return K::Euler;
    return key;
}

inline const char* calculator_key_label(Calculator::Key key) {
    using K = Calculator::Key;
    constexpr const char* labels[] = {"0","1","2","3","4","5","6","7","8","9",
        ".","=","+","−","×","÷","%","±","√","00"};
    // Text fallbacks: the screen draws x^y and e^x as real superscripts (calculator_page.cpp).
    constexpr const char* scientific[] = {"sin","cos","tan","π","ln","log","x²","x^y",
        "(",")","1/x","n!","e^x","D/R","x","|x|","e"};
    if (key <= K::DoubleZero) return labels[unsigned(key)];
    if (key >= K::Sin) return scientific[unsigned(key) - unsigned(K::Sin)];
    return "";
}
