// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
// Acceptance tests for the CalcManager-backed calculator adapter.
#include "calculator/calculator.h"
#include "calculator/calculator_app.h"
#include "runtime/session.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

using Key = Calculator::Key;

static void tap(Calculator& c, std::initializer_list<Key> keys) {
    for (Key k : keys) c.press(k);
}

static std::string bare(const char* s) {
    std::string out;
    for (const char* p = s; *p; ++p) if (*p != ',') out.push_back(*p);
    return out;
}

static void num(Calculator& c, const char* want, const char* what) {
    auto got = bare(c.result());
    if (got != want) {
        std::fprintf(stderr, "FAIL %s: got '%s' (raw '%s') want '%s'\n",
                     what, got.c_str(), c.result(), want);
        assert(false && what);
    }
}

static void contains(Calculator& c, const char* needle, const char* what) {
    auto got = bare(c.result());
    if (got.find(needle) == std::string::npos) {
        std::fprintf(stderr, "FAIL %s: '%s' missing '%s'\n", what, got.c_str(), needle);
        assert(false && what);
    }
}

static Key dig(int d) { return Key(unsigned(Key::D0) + unsigned(d)); }

static void type_number(Calculator& c, const char* s) {
    for (const char* p = s; *p; ++p) {
        if (*p >= '0' && *p <= '9') c.press(dig(*p - '0'));
        else if (*p == '.') c.press(Key::Dot);
    }
}

static void undo_does_not_replay_a_truncated_log() {
    Calculator c, expected;
    tap(c, {Key::D2, Key::Add, Key::D3, Key::Equals});
    tap(expected, {Key::D2, Key::Add, Key::D3, Key::Equals});
    for (int i = 0; i < 128; ++i) c.press(Key::Equals);
    for (int i = 0; i < 127; ++i) expected.press(Key::Equals);
    auto tip = std::string(c.result());
    c.press(Key::Undo);
    assert(c.result() == tip || std::string(c.result()) == expected.result());
    c.press(Key::Redo);
    assert(c.result() == tip);
    tap(c, {Key::AllClear, Key::D4, Key::Undo, Key::Redo});
    num(c, "4", "AC starts a new undo window");

    c.press(Key::AllClear);
    tap(c, {Key::D2, Key::Add, Key::D3, Key::Equals});
    for (int i = 0; i < 40; ++i) c.press(Key::Equals);
    for (int i = 0; i < 40; ++i) c.press(Key::Undo);
    num(c, "29", "only 32 undos in an intact log");
}

static void undo_preserves_memory_and_tape() {
    Calculator c;
    tap(c, {Key::D2, Key::Add, Key::D3, Key::Equals, Key::MemPlus, Key::AllClear, Key::D3, Key::Undo});
    assert(c.has_memory() && c.tape_count() == 1);
    c.press(Key::MemRecall);
    num(c, "5", "memory across AC and undo");
    tap(c, {Key::AllClear, Key::D1, Key::Add, Key::D2, Key::Equals, Key::Undo, Key::Redo});
    assert(c.tape_count() == 2);
    num(c, "3", "redo does not duplicate tape");
}

static void recall_preserves_tape_and_scientific_value() {
    Calculator c;
    tap(c, {Key::D5, Key::MemPlus, Key::AllClear});
    type_number(c, "10000000000");
    c.press(Key::Mul);
    type_number(c, "10000000000");
    c.press(Key::Equals);
    const auto scientific = std::string(c.result());
    assert(scientific.find_first_of("eE") != std::string::npos);
    c.press(Key::AllClear);
    c.scroll_tape(1);
    c.press(Key::Equals);
    assert(c.has_memory() && c.tape_count() == 1);
    assert(c.result() == scientific);
    tap(c, {Key::Div, Key::D2, Key::Equals});
    assert(std::string(c.result()).find_first_of("eE") != std::string::npos);

    tap(c, {Key::AllClear, Key::D1, Key::Div, Key::D3, Key::Equals, Key::AllClear});
    c.scroll_tape(1);
    tap(c, {Key::Equals, Key::Mul, Key::D3, Key::Equals});
    num(c, "1", "recall retains exact rational one third");
    tap(c, {Key::AllClear, Key::D1, Key::D2, Key::D3, Key::D4, Key::Equals, Key::AllClear});
    c.scroll_tape(1);
    c.press(Key::Equals);
    num(c, "1234", "grouped tape recall");
}

static void digit_limit_is_owned_by_engine() {
    Calculator c;
    type_number(c, "12345678901234567");
    num(c, "1234567890123456", "16-digit cap");
    tap(c, {Key::Equals, Key::D7});
    num(c, "7", "fresh digit after a full entry");
    std::ifstream source("src/calculator/calculator.cpp");
    std::string text{std::istreambuf_iterator<char>(source), std::istreambuf_iterator<char>()};
    assert(source.is_open() && text.find("digits >= max_digits") == std::string::npos);
}

static void shift_is_atomic() {
    std::ifstream source("src/calculator/calculator_app.h");
    std::string text{std::istreambuf_iterator<char>(source), std::istreambuf_iterator<char>()};
    assert(source.is_open() && text.find("std::atomic<bool> shift_held") != std::string::npos);
}

static void lights_request_only_supported_buttons() {
    std::ifstream source("src/calculator/calculator_app.cpp");
    std::string text{std::istreambuf_iterator<char>(source), std::istreambuf_iterator<char>()};
    assert(source.is_open());
    for (auto* name : {"Shift", "Minus", "Plus", "TopLeft", "TopMiddle", "TopRight"})
        assert(text.find(std::string("lights.button(SurfaceButton::") + name + ",") == std::string::npos);
}

static void shift_release_survives_a_remote_prompt() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    auto pad_colour = [&app] {
        SurfaceLights lights;
        app.lights(lights, {});
        std::array<uint8_t, 3> colour {};
        lights.update([&](const MidiPacket& message) {
            if (message.size == 12 && message.bytes[7] == 9)
                colour = {message.bytes[8], message.bytes[9], message.bytes[10]};
            return true;
        }, 32);
        return colour;
    };
    const auto unshifted = pad_colour();
    SurfaceEvent shift {};
    shift.input = {SurfaceInput::Kind::Button, uint8_t(SurfaceButton::Shift), true};
    app.surface(shift);
    const auto shifted = pad_colour();
    assert(shifted != unshifted);
    session.held.store(1u << 9);
    assert(pad_colour()[2] > shifted[2]);
    session.held.store(0);
    session.prompting.store(true);
    shift.input.pressed = false;
    app.surface(shift);
    session.prompting.store(false);
    assert(pad_colour() == unshifted);
}

static void click_does_not_repeat_its_waveform_at_block_boundary() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    SurfaceEvent event {};
    event.pad = 0;
    event.midi.status = 0x90;
    event.midi.value = 100;
    app.surface(event);
    AudioBlock input {}, first {}, second {};
    app.render(input, first);
    app.render(input, second);
    assert(first[0] && first[2] && second[0] && second[2]);
    const double a = double(second[0]) / first[0], b = double(second[2]) / first[2];
    assert(std::abs(a - b) > 0.01);
}

static void fixed_decimals_preserve_grouping_and_scientific_notation() {
    Calculator c;
    type_number(c, "1234.565");
    c.set_decimals(2);
    assert(std::string(c.result()) == "1,234.57");
    c.press(Key::AllClear);
    type_number(c, "0.001");
    c.press(Key::Sign);
    assert(std::string(c.result()) == "0.00");
    c.set_decimals(-1);
    c.press(Key::AllClear);
    type_number(c, "10000000000");
    c.press(Key::Mul);
    type_number(c, "10000000000");
    c.press(Key::Equals);
    const auto scientific = std::string(c.result());
    c.set_decimals(6);
    assert(c.result() == scientific);
    c.scroll_tape(1);
    c.set_decimals(2);
    assert(c.viewing_tape() && std::string(c.expression()).find("TAPE") == 0);
}

static void engine_error_messages_and_recovery() {
    Calculator c;
    tap(c, {Key::D1, Key::Div, Key::D0, Key::Equals});
    assert(c.error());
    num(c, "ERROR", "divide by zero");
    c.press(Key::Backspace);
    assert(!c.error());
    tap(c, {Key::D1, Key::Sign, Key::Sqrt});
    assert(c.error());
    num(c, "ERROR", "negative square root");
    c.press(Key::AllClear);
    type_number(c, "1000000000000000");
    for (int i = 0; i < 11 && !c.error(); ++i) tap(c, {Key::Mul, Key::Equals});
    assert(c.error());
    num(c, "ERROR", "overflow");
}

static void empty_memory_recall() {
    Calculator c;
    tap(c, {Key::D5, Key::MemRecall});
    num(c, "5", "empty MR is a no-op");
    tap(c, {Key::MemClear, Key::MemRecall});
    num(c, "5", "empty MR after MC is a no-op");
    tap(c, {Key::MemMinus, Key::AllClear, Key::MemRecall});
    num(c, "-5", "M- seeds empty memory with the negative entry");
}

static void keys_are_safe_across_engine_modes() {
    const std::initializer_list<Key> states[] = {
        {},
        {Key::D1, Key::Dot, Key::D2},
        {Key::D3, Key::Add},
        {Key::D3, Key::Add, Key::D2, Key::Equals},
        {Key::D1, Key::Div, Key::D0, Key::Equals},
        {Key::D6, Key::MemPlus, Key::AllClear},
    };
    for (const auto& state : states) {
        for (unsigned key = unsigned(Key::D0); key <= unsigned(Key::Redo); ++key) {
            Calculator c;
            tap(c, state);
            const bool was_error = c.error();
            c.press(Key(key));
            assert(c.result()[0] != '\0');
            const auto pressed = Key(key);
            if (was_error && pressed != Key::AllClear && pressed != Key::Backspace && pressed != Key::Undo)
                assert(c.error());
        }
    }
    Calculator c;
    tap(c, {Key::D2, Key::Add, Key::D3, Key::Equals, Key::Backspace});
    num(c, "5", "backspace after equals leaves a computed result");
}

int main(int argc, char** argv) {
    const std::pair<const char*, void (*)()> regressions[] = {
        {"undo_window", undo_does_not_replay_a_truncated_log},
        {"undo_memory_tape", undo_preserves_memory_and_tape},
        {"recall_scientific", recall_preserves_tape_and_scientific_value},
        {"digit_cap", digit_limit_is_owned_by_engine},
        {"shift_atomic", shift_is_atomic},
        {"button_lights", lights_request_only_supported_buttons},
        {"shift_prompt", shift_release_survives_a_remote_prompt},
        {"click_continuity", click_does_not_repeat_its_waveform_at_block_boundary},
        {"fixed_decimals", fixed_decimals_preserve_grouping_and_scientific_notation},
        {"engine_errors", engine_error_messages_and_recovery},
        {"empty_memory", empty_memory_recall},
        {"keys_in_engine_modes", keys_are_safe_across_engine_modes},
    };
    for (auto [name, run] : regressions) {
        if (argc > 1 && std::strcmp(name, argv[1]) != 0) continue;
        run();
        std::fprintf(stderr, "PASS %s\n", name);
        if (argc > 1) return 0;
    }
    if (argc > 1) return 2;
    // Standard mode immediate execution: 2 + 3 × 4 = 20
    {
        Calculator c;
        tap(c, {Key::D2, Key::Add, Key::D3, Key::Mul, Key::D4, Key::Equals});
        num(c, "20", "standard 2+3×4");
    }

    // Repeated =
    {
        Calculator c;
        tap(c, {Key::D5, Key::Add, Key::D3, Key::Equals});
        num(c, "8", "5+3=");
        c.press(Key::Equals);
        num(c, "11", "repeat =");
    }

    // 0.1 + 0.2 = 0.3 (Ratpak exact)
    {
        Calculator c;
        type_number(c, "0.1");
        c.press(Key::Add);
        type_number(c, "0.2");
        c.press(Key::Equals);
        num(c, "0.3", "0.1+0.2");
    }

    // 1 ÷ 3 × 3 = 1
    {
        Calculator c;
        tap(c, {Key::D1, Key::Div, Key::D3, Key::Mul, Key::D3, Key::Equals});
        num(c, "1", "1÷3×3");
    }

    // ÷0 → ERROR
    {
        Calculator c;
        tap(c, {Key::D1, Key::Div, Key::D0, Key::Equals});
        assert(c.error());
        num(c, "ERROR", "div0");
        c.press(Key::AllClear);
        assert(!c.error());
    }

    // √
    {
        Calculator c;
        type_number(c, "9");
        c.press(Key::Sqrt);
        num(c, "3", "sqrt 9");
    }

    // √neg → ERROR
    {
        Calculator c;
        tap(c, {Key::D1, Key::Sign, Key::Sqrt});
        assert(c.error());
        num(c, "ERROR", "sqrt neg");
    }

    // %
    {
        Calculator c;
        type_number(c, "200");
        c.press(Key::Add);
        type_number(c, "10");
        c.press(Key::Percent);
        num(c, "20", "200 + 10% shows the percentage amount");
        c.press(Key::Equals);
        num(c, "220", "200 + 10% equals");
    }

    // ±
    {
        Calculator c;
        tap(c, {Key::D5, Key::Sign});
        num(c, "-5", "sign");
    }

    // 00
    {
        Calculator c;
        tap(c, {Key::D1, Key::DoubleZero});
        num(c, "100", "00");
    }

    // Backspace
    {
        Calculator c;
        tap(c, {Key::D1, Key::D2, Key::D3, Key::Backspace});
        num(c, "12", "backspace");
    }

    // Memory
    {
        Calculator c;
        tap(c, {Key::D5, Key::MemPlus});
        assert(c.has_memory());
        tap(c, {Key::D3, Key::MemMinus});
        c.press(Key::AllClear);
        c.press(Key::MemRecall);
        num(c, "2", "MR");
        c.press(Key::MemClear);
        assert(!c.has_memory());
    }

    // History / tape
    {
        Calculator c;
        tap(c, {Key::D2, Key::Add, Key::D2, Key::Equals});
        assert(c.tape_count() >= 1);
        c.scroll_tape(-1);
        assert(c.viewing_tape());
        contains(c, "4", "tape shows 4");
    }

    // Undo (command-log replay)
    {
        Calculator c;
        tap(c, {Key::D1, Key::Add, Key::D2, Key::Equals});
        num(c, "3", "before undo");
        c.press(Key::Undo);
        // After undoing Equals, display should not be the final 3 committed state.
        c.press(Key::Redo);
        num(c, "3", "redo");
    }

    // Op after = / digit after =
    {
        Calculator c;
        tap(c, {Key::D3, Key::Add, Key::D4, Key::Equals, Key::Add, Key::D5, Key::Equals});
        num(c, "12", "op after =");
    }
    {
        Calculator c;
        tap(c, {Key::D3, Key::Add, Key::D4, Key::Equals, Key::D5});
        num(c, "5", "digit after = starts fresh entry");
        // Note: engine = after that may still repeat last op (5+4→9); differs from
        // desk-calc "bare = on a fresh entry yields the entry". Documented in spike.
    }

    std::printf("calculator acceptance tests ok\n");
    return 0;
}
