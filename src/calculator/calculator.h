// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#pragma once
#include <memory>
#include <string>

// Thin adapter over Microsoft CalcManager (MIT). Engine allocates — call only
// off the audio thread (behind a mutex in the app). Standard mode: immediate
// execution (2+3×4=20), engine 16-digit input limit. Scientific mode uses the
// engine's scientific calculator: order of operations (2+3×4=14) and functions.
class Calculator {
public:
    enum class Key : unsigned char {
        D0, D1, D2, D3, D4, D5, D6, D7, D8, D9,
        Dot, Equals,
        Add, Sub, Mul, Div,
        Percent, Sign, Sqrt, DoubleZero,
        Backspace, AllClear,
        MemPlus, MemMinus, MemRecall, MemClear,
        Undo, Redo,
        // Scientific only: Standard mode ignores them.
        Sin, Cos, Tan, Pi, Ln, Log, Square, Power,
        OpenParen, CloseParen, Reciprocal, Factorial, ExpE, AngleToggle,
        // The 2nd layer (TI-83 style): inverse trig, 10^x, and Ans, the last result.
        ASin, ACos, ATan, TenPower, Answer,
        // Graph formulas only: the calculator ignores them.
        VariableX, Abs, Euler,
        // Latches the 2nd layer in the app; neither the calculator nor a formula uses it.
        Second,
    };

    static constexpr int tape_capacity = 20;
    static constexpr int undo_capacity = 32;

    Calculator();
    ~Calculator();
    Calculator(const Calculator&) = delete;
    Calculator& operator=(const Calculator&) = delete;

    void press(Key key);
    void set_decimals(int mode); // -1 FLOAT, 0..6 fixed (display only)
    // Keeps the shown number and starts a new calculation. A result is the new start;
    // a number being typed is retyped, so undo removes its digits.
    void set_scientific(bool on);
    bool scientific() const;
    bool radians() const;
    int decimals() const { return decimals_; }
    void scroll_tape(int delta);
    void seek_tape(int index);
    void close_tape();

    const char* result() const { return result_.c_str(); }
    bool current_value_equals(int value) const;
    const char* expression() const { return expression_.c_str(); }
    const char* error_message() const { return error_message_.c_str(); }
    const char* saved_number() const { return saved_number_.c_str(); }
    bool error() const { return error_; }
    bool has_memory() const { return has_memory_; }
    bool viewing_tape() const { return viewing_tape_; }
    int tape_count() const;
    int tape_index() const { return viewing_tape_ ? tape_index_ : -1; }
    const char* tape_at(int i) const;
    const char* tape_expression_at(int i) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;

    std::string result_ {"0"};
    std::string expression_;
    std::string error_message_, saved_number_;
    bool error_ = false;
    bool has_memory_ = false;
    bool viewing_tape_ = false;
    int tape_index_ = 0;
    int decimals_ = -1;

    void refresh_from_engine();
    void apply_decimals_display();
};
