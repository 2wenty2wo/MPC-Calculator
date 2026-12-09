// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
// Acceptance tests for the CalcManager-backed calculator adapter.
#include "calculator/calculator.h"
#include "calculator/calculator_app.h"
#include "runtime/screen.h"
#include "runtime/session.h"
#include <cassert>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <sys/wait.h>

using Key = Calculator::Key;

// Inject card errors into the real settings writer without mounting a device
// or depending on whether the test process runs as root.
enum class SettingsFault { None, ReadOnly, Full, Interrupted, ShortWrite, Sync, Close };
static SettingsFault settings_fault = SettingsFault::None;

extern "C" int __real_mkstemp(char*);
extern "C" int __wrap_mkstemp(char* path) {
    if (settings_fault == SettingsFault::ReadOnly) {
        errno = EROFS;
        return -1;
    }
    return __real_mkstemp(path);
}

extern "C" ssize_t __real_write(int, const void*, size_t);
extern "C" ssize_t __wrap_write(int fd, const void* bytes, size_t count) {
    if (settings_fault == SettingsFault::Full || settings_fault == SettingsFault::Interrupted) {
        errno = settings_fault == SettingsFault::Full ? ENOSPC : EINTR;
        if (settings_fault == SettingsFault::Interrupted) settings_fault = SettingsFault::None;
        return -1;
    }
    return __real_write(fd, bytes, settings_fault == SettingsFault::ShortWrite ? count - 1 : count);
}

extern "C" int __real_fsync(int);
extern "C" int __wrap_fsync(int fd) {
    if (settings_fault == SettingsFault::Sync) {
        errno = EIO;
        return -1;
    }
    return __real_fsync(fd);
}

extern "C" int __real_close(int);
extern "C" int __wrap_close(int fd) {
    const auto result = __real_close(fd);
    if (settings_fault == SettingsFault::Close) {
        errno = EIO;
        return -1;
    }
    return result;
}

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

static void tape_and_replay_limits() {
    Calculator c;
    c.scroll_tape(1);
    assert(!c.viewing_tape() && !*c.tape_at(0) && !*c.tape_expression_at(-1));
    tap(c, {Key::D1, Key::Add, Key::D1, Key::Equals});
    for (int edit = 4; edit < 128; ++edit) c.press(Key::Equals);
    assert(c.tape_count() == 20);
    assert(std::string(c.tape_at(0)) == "107" && std::string(c.tape_at(19)) == "126");
    assert(!*c.tape_at(20) && !*c.tape_expression_at(20));
    c.scroll_tape(0);
    assert(!c.viewing_tape());
    tap(c, {Key::Undo});
    num(c, "125", "edit 128 is undoable");
    tap(c, {Key::Redo, Key::Equals, Key::Undo});
    num(c, "127", "edit 129 exceeds complete replay window");
    c.scroll_tape(1);
    assert(c.tape_index() == 19 && std::string(c.result()) == "127");
    c.scroll_tape(-1000);
    assert(c.tape_index() == 0);
    c.scroll_tape(1000);
    assert(c.tape_index() == 19);
    c.close_tape();
    num(c, "127", "restore result when leaving history");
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
    assert(c.viewing_tape() && std::string(c.expression()).find("History") == 0);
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
            if (was_error && pressed != Key::Undo)
                assert(!c.error());
        }
    }
    Calculator c;
    tap(c, {Key::D2, Key::Add, Key::D3, Key::Equals, Key::Backspace});
    num(c, "5", "backspace after equals leaves a computed result");
}

static void erase_after_equals_clears_result_like_ce() {
    Calculator c;
    tap(c, {Key::D1, Key::D2, Key::D5, Key::D0, Key::Add});
    type_number(c, "375.5");
    c.press(Key::Equals);
    num(c, "1625.5", "1,250 + 375.5 =");
    assert(c.tape_count() == 1);
    assert(!std::string(c.expression()).empty());
    c.press(Key::Backspace);
    num(c, "1625.5", "first Erase after = clears equation only");
    assert(std::string(c.expression()).empty());
    assert(c.tape_count() == 1);
    c.press(Key::Backspace);
    num(c, "0", "second Erase clears result like CE");
    assert(c.tape_count() == 1);

    Calculator saved;
    tap(saved, {Key::D2, Key::Add, Key::D3, Key::Equals, Key::MemPlus});
    assert(saved.has_memory() && saved.tape_count() == 1);
    assert(std::string(saved.expression()).empty());
    saved.press(Key::Backspace);
    num(saved, "5", "Erase after Save keeps the result");
    tap(saved, {Key::D2, Key::Add, Key::D3, Key::Equals, Key::Backspace, Key::Backspace});
    num(saved, "0", "second Erase after equals clears a result with saved memory");
    assert(saved.has_memory() && saved.tape_count() == 2);
    saved.press(Key::MemRecall);
    num(saved, "5", "memory survives Erase-to-zero");
    saved.press(Key::AllClear);
    num(saved, "0", "AC still clears");
    assert(saved.has_memory() && saved.tape_count() == 2);

    Calculator recalled;
    type_number(recalled, "12345");
    tap(recalled, {Key::MemPlus, Key::AllClear, Key::MemRecall, Key::Backspace});
    assert(std::string(recalled.result()) == "12,345");
    assert(std::string(recalled.expression()).empty());

    Calculator bare;
    tap(bare, {Key::D8, Key::Equals});
    assert(!std::string(bare.expression()).empty());
    bare.press(Key::Backspace);
    num(bare, "8", "first Erase after bare equals retains result");
    assert(std::string(bare.expression()).empty());
    bare.press(Key::Backspace);
    num(bare, "0", "second Erase after bare equals clears result");
    assert(std::string(bare.expression()).empty());
    bare.press(Key::Undo);
    num(bare, "8", "undo second Erase after bare equals");
    assert(std::string(bare.expression()).empty());
    bare.press(Key::Undo);
    num(bare, "8", "undo first Erase after bare equals");
    assert(!std::string(bare.expression()).empty());
}

static void button(CalculatorApp& app, SurfaceButton key, bool pressed = true) {
    SurfaceEvent event {};
    event.input = {SurfaceInput::Kind::Button, uint8_t(key), pressed};
    app.surface(event);
}

static void control(CalculatorApp& app, SurfaceControl key, int delta, uint8_t value = 0) {
    SurfaceEvent event {};
    event.input = {SurfaceInput::Kind::Control, uint8_t(key), false, value, delta};
    app.surface(event);
}

static void pad(CalculatorApp& app, int n) {
    SurfaceEvent event {};
    event.pad = n;
    event.midi.status = 0x90;
    event.midi.value = 127;
    app.surface(event);
}

static std::string shown(const Calculator& c) {
    return std::string(c.result()) + "|" + c.expression() + "|" + (c.radians() ? "rad" : "deg");
}

static void scientific_mode_maths() {
    Calculator bare;
    tap(bare, {Key::D9, Key::Sqrt, Key::Add, Key::D1, Key::Equals});
    assert(std::string(bare.expression()).find('(') == std::string::npos);
    assert(std::string(bare.tape_expression_at(0)).find('(') == std::string::npos);
    bare.set_scientific(true);
    tap(bare, {Key::D3, Key::D0, Key::Sin, Key::Equals});
    assert(std::string(bare.expression()) == "sin( 30 ) =");
    assert(std::string(bare.tape_expression_at(1)) == "sin( 30 ) =");

    Calculator c;
    tap(c, {Key::D2, Key::Add, Key::D3, Key::Mul, Key::D4, Key::Equals});
    num(c, "20", "standard keeps immediate execution");
    const auto before = shown(c);
    for (unsigned key = unsigned(Key::Sin); key <= unsigned(Key::Answer); ++key) c.press(Key(key));
    assert(shown(c) == before && !c.scientific());
    c.set_scientific(true);
    assert(c.scientific() && !c.radians());
    num(c, "20", "switching keeps the result");
    const std::pair<std::vector<Key>, const char*> cases[] = {
        {{Key::D2, Key::Add, Key::D3, Key::Mul, Key::D4, Key::Equals}, "14"},
        {{Key::D3, Key::D0, Key::Sin}, "0.5"},
        {{Key::D6, Key::D0, Key::Cos}, "0.5"},
        {{Key::D4, Key::D5, Key::Tan}, "1"},
        {{Key::OpenParen, Key::D2, Key::Add, Key::D3, Key::CloseParen, Key::Mul, Key::D4, Key::Equals}, "20"},
        {{Key::D5, Key::Factorial}, "120"},
        {{Key::D2, Key::Power, Key::D1, Key::D0, Key::Equals}, "1024"},
        {{Key::D1, Key::D0, Key::D0, Key::Log}, "2"},
        {{Key::D1, Key::Ln}, "0"},
        {{Key::D0, Key::ExpE}, "1"},
        {{Key::D4, Key::Square}, "16"},
        {{Key::D4, Key::Reciprocal}, "0.25"},
        {{Key::D9, Key::Sqrt}, "3"},
        {{Key::D7, Key::Sign}, "-7"},
        {{Key::D1, Key::Add, Key::D2, Key::Mul, Key::OpenParen, Key::D3, Key::Sub, Key::D1,
          Key::CloseParen, Key::Power, Key::D2, Key::Equals}, "9"},
    };
    for (const auto& [keys, want] : cases) {
        c.press(Key::AllClear);
        for (Key key : keys) c.press(key);
        num(c, want, want);
    }
    tap(c, {Key::AllClear, Key::D0, Key::Log});
    assert(c.error() && std::string(c.error_message()) == "Invalid input");
    c.press(Key::Pi);
    assert(!c.error());
    contains(c, "3.14159265", "π starts fresh after an error");
    c.set_scientific(false);
    contains(c, "3.14159265", "π survives the switch back");
    tap(c, {Key::AllClear, Key::D2, Key::Add, Key::D3, Key::Mul, Key::D4, Key::Equals});
    num(c, "20", "standard again after scientific");

    Calculator typed;
    tap(typed, {Key::D1, Key::D2, Key::Dot, Key::D5});
    typed.set_scientific(true);
    num(typed, "12.5", "a number being typed survives the switch");
    typed.press(Key::D0);
    num(typed, "12.50", "and can still be typed");
    typed.press(Key::Sign);
    typed.set_scientific(false);
    num(typed, "-12.50", "and its sign");
    typed.press(Key::Undo);
    num(typed, "12.50", "a typed number is retyped, so undo removes its keys one by one");

    Calculator fresh;
    fresh.set_scientific(true);
    tap(fresh, {Key::OpenParen, Key::D2, Key::Add, Key::D3, Key::CloseParen, Key::Mul, Key::D4, Key::Equals});
    num(fresh, "20", "a bracket first after switching a fresh screen");
    fresh.set_scientific(false);
    fresh.set_scientific(true);
    tap(fresh, {Key::Undo, Key::Undo});
    num(fresh, "20", "undo keeps the number a switch carried");
    tap(fresh, {Key::D7, Key::Undo});
    num(fresh, "20", "undo returns to the carried number");
    Calculator zero;
    tap(zero, {Key::D5, Key::Add, Key::D0});
    zero.set_scientific(true);
    num(zero, "0", "a typed 0 stays 0 across a switch");

    Calculator longest;
    longest.set_scientific(true);
    for (int i = 0; i < 17; ++i) longest.press(dig(1 + i % 9));
    assert(!longest.error());
    num(longest, "1234567891234567", "a 17th digit is ignored, as in Standard");
    tap(longest, {Key::AllClear, Key::D0, Key::Log, Key::AngleToggle});
    assert(!longest.error() && longest.radians());

    Calculator digits;
    digits.set_scientific(true);
    tap(digits, {Key::D1, Key::Div, Key::D3, Key::Equals});
    assert(std::string(digits.result()).size() <= 18);

    Calculator error;
    tap(error, {Key::D1, Key::Div, Key::D0, Key::Equals});
    error.set_scientific(true);
    assert(!error.error());
    num(error, "0", "an error does not survive the switch");
}

static void scientific_angle_and_undo() {
    Calculator c;
    c.set_scientific(true);
    c.press(Key::AngleToggle);
    assert(c.radians());
    tap(c, {Key::AllClear, Key::Pi, Key::Div, Key::D2, Key::Equals, Key::Sin});
    num(c, "1", "sin(π/2) in radians");
    assert(c.radians());
    c.press(Key::Undo);
    c.press(Key::Redo);
    num(c, "1", "redo replays in radians after AC");
    tap(c, {Key::AllClear, Key::AngleToggle});
    assert(!c.radians());
    c.press(Key::Undo);
    assert(c.radians());
    c.press(Key::Redo);
    assert(!c.radians());
    c.set_scientific(false);
    c.set_scientific(true);
    assert(!c.radians());

    // Every undo lands on the exact screen before the undone key; every redo comes back.
    const Key steps[] = {Key::OpenParen, Key::D2, Key::Add, Key::D3, Key::CloseParen, Key::Power, Key::D2,
                         Key::Equals, Key::Sin, Key::AngleToggle, Key::D1, Key::Cos, Key::Add, Key::Pi,
                         Key::Equals, Key::Ln, Key::Backspace, Key::D2, Key::Factorial, Key::Reciprocal};
    Calculator s;
    s.set_scientific(true);
    std::vector<std::string> screens {shown(s)};
    for (Key key : steps) {
        s.press(key);
        screens.push_back(shown(s));
    }
    for (size_t i = screens.size() - 1; i > 0; --i) {
        s.press(Key::Undo);
        if (shown(s) != screens[i - 1]) {
            std::fprintf(stderr, "undo %zu: got %s want %s\n", i, shown(s).c_str(), screens[i - 1].c_str());
            assert(false);
        }
    }
    for (size_t i = 1; i < screens.size(); ++i) {
        s.press(Key::Redo);
        if (shown(s) != screens[i]) {
            std::fprintf(stderr, "redo %zu: got %s want %s\n", i, shown(s).c_str(), screens[i].c_str());
            assert(false);
        }
    }
}

static int mpc_pad(Key key);
static void type_app(CalculatorApp& app, const char* digits);
static void press_equals(CalculatorApp& app);

// The 2nd layer: inverse trig, 10^x and Ans.
static void second_layer_and_answer() {
    Calculator c;
    c.set_scientific(true);
    tap(c, {Key::D1, Key::ASin});
    num(c, "90", "sin⁻¹ 1 in degrees");
    assert(std::string(c.expression()).find("asin") != std::string::npos); // shown in the expression
    tap(c, {Key::AllClear, Key::D2, Key::TenPower});
    num(c, "100", "10^2");
    tap(c, {Key::AllClear, Key::Answer});
    num(c, "0", "no answer yet: Ans does nothing");
    tap(c, {Key::D3, Key::Add, Key::D4, Key::Equals, Key::AllClear, Key::D2, Key::Mul, Key::Answer, Key::Equals});
    num(c, "14", "2 × Ans");
    c.press(Key::Undo);
    num(c, "7", "undo replays Ans with the value it had");
    tap(c, {Key::D1, Key::Div, Key::D0, Key::Equals, Key::Answer});
    num(c, "14", "Ans starts fresh after an error");
    Calculator fresh; // No answer yet, but Ans still clears an error, like any key.
    fresh.set_scientific(true);
    tap(fresh, {Key::D1, Key::Div, Key::D0, Key::Equals});
    assert(fresh.error());
    fresh.press(Key::Answer);
    assert(!fresh.error());
    num(fresh, "0", "Ans clears an error even with no answer");
}

static void graph_formulas() {
    auto typed = [](std::initializer_list<Key> keys) {
        auto graph = std::make_unique<Graph>();
        for (auto key : keys) graph->press(key);
        return graph;
    };
    auto g = typed({Key::D2, Key::VariableX});
    assert(g->expression() == "2*x" && g->formula() == "2x" && g->at(3) == 6);
    g = typed({Key::Sin, Key::VariableX}); // the bracket closes itself, radians
    assert(g->expression() == "sin(x)" && std::abs(g->at(M_PI / 2) - 1) < 1e-12);
    g = typed({Key::Sub, Key::VariableX, Key::Square}); // -x² is -(x²)
    assert(g->at(3) == -9);
    g = typed({Key::D2, Key::Power, Key::D3, Key::Power, Key::D2}); // 2^3^2 = 2^9
    assert(g->at(0) == 512);
    g = typed({Key::VariableX, Key::D2, Key::OpenParen, Key::VariableX, Key::CloseParen, Key::Pi});
    assert(g->expression() == "x*2*(x)*pi");
    g = typed({Key::Reciprocal, Key::VariableX});
    const auto ys = g->sample({1, 0, 0}, 3);
    assert(ys[0] == -1 && std::isnan(ys[1]) && ys[2] == 1);
    g = typed({Key::Log, Key::D1, Key::D0, Key::D0, Key::CloseParen, Key::Add, Key::Ln, Key::Euler});
    assert(std::abs(g->at(0) - 3) < 1e-12);
    g = typed({Key::VariableX, Key::Add, Key::Equals, Key::Percent, Key::MemRecall});
    assert(g->formula() == "x+" && !g->valid() && std::isnan(g->at(1)));
    g->press(Key::Backspace);
    assert(g->valid() && g->at(4) == 4);
    g->press(Key::AllClear);
    assert(g->formula().empty() && !g->valid());
    assert(typed({Key::D0})->roots({10, 0, 0}, 300).empty()); // y = 0 is flat, not 300 zeros
    {
        const auto f = [](double x) { return std::sin(x); };
        const auto peaks = graph_extrema(f, {10, 0, 0}, 300, true), dips = graph_extrema(f, {10, 0, 0}, 300, false);
        assert(peaks.size() == 3 && std::abs(peaks[1] - M_PI / 2) < 1e-6 && dips.size() == 3);
        assert(graph_extrema([](double x) { return std::tan(x); }, {10, 0, 0}, 300, true).empty()); // poles are no peaks
        assert(graph_extrema([](double x) { return 1 / x; }, {10, 0, 0}, 300, false).empty());
        assert(graph_extrema([](double) { return 3.0; }, {10, 0, 0}, 300, true).empty());
        // A curve that levels off has no peak; sharp but finite peaks and cusps are real.
        assert(graph_extrema([](double x) { return 1 / (1 + std::exp(-10 * x)); }, {10, 0, 0}, 300, true).empty());
        const auto bell = graph_extrema([](double x) { return 1 / (x * x + 0.001); }, {10, 0, 0}, 300, true);
        assert(bell.size() == 1 && bell[0] == 0);
        const auto cusp = graph_extrema([](double x) { return std::sqrt(std::abs(x)); }, {10, 0, 0}, 300, false);
        assert(cusp.size() == 1 && std::abs(cusp[0]) < 1e-5);
        assert(graph_extrema([](double x) { return 1 / (x * x); }, {10, 0, 0}, 300, true).empty());
        const auto cross = graph_roots([](double x) { return x * x - (x + 2); }, {10, 0, 0}, 300); // x² = x + 2
        assert(cross.size() == 2 && std::abs(cross[0] + 1) < 1e-9 && std::abs(cross[1] - 2) < 1e-9);
    }
    g = typed({Key::ASin, Key::VariableX}); // the 2nd layer reaches formulas too
    assert(g->formula() == "asin(x" && std::abs(g->at(1) - M_PI / 2) < 1e-12);
    g = typed({Key::D2, Key::TenPower, Key::VariableX});
    assert(g->formula() == "2×10^(x" && std::abs(g->at(1) - 20) < 1e-12);
    assert(typed({Key::VariableX, Key::Sign})->formula() == "x"); // ± is not a Graph key
    assert(typed({Key::D2, Key::Reciprocal, Key::VariableX})->formula() == "2×1/(x"); // not "21/(x"
    assert(typed({Key::VariableX, Key::Square, Key::D2})->formula() == "x²×2");
    g = typed({Key::Reciprocal, Key::VariableX}); // a pole changes sign but is no zero
    assert(g->roots({10, 0, 0}, 300).empty());
    g = typed({Key::Sin, Key::VariableX});
    const auto zeros = g->roots({10, 0, 0}, 300);
    assert(zeros.size() == 7 && zeros[3] == 0 && std::abs(zeros[4] - M_PI) < 1e-12);
    GraphWindow wide;
    wide.half_x = 13;
    assert(graph_table_step({}) == 1 && graph_table_step(wide) == 1 && graph_table_step({40, 0, 0}) == 5);
}

// A Scientific error or open history stays with the calculator: Graph still shows its own Shift page.
static void graph_shift_ignores_hidden_calculator_state() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    button(app, SurfaceButton::PadBank);
    type_app(app, "1");
    pad(app, mpc_pad(Key::Div));
    type_app(app, "0");
    press_equals(app);
    assert(app.view().page == CalculatorPage::Error);
    button(app, SurfaceButton::PadBank);
    assert(app.view().page == CalculatorPage::Graph);
    button(app, SurfaceButton::Shift);
    assert(app.view().page == CalculatorPage::Shift);
    button(app, SurfaceButton::Shift, false);
    assert(app.view().page == CalculatorPage::Graph);
}

static void pad_bank_switches_to_scientific() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    auto pad_bank_light = [&app] {
        SurfaceLights lights;
        app.lights(lights, {});
        int light = -1;
        int bank_a = -1, bank_b = -1, bank_c = -1;
        lights.update([&](const MidiPacket& message) {
            if (message.size == 3 && message.bytes[1] == 35) light = message.bytes[2];
            if (message.size == 3 && message.bytes[1] == 57) bank_a = message.bytes[2];
            if (message.size == 3 && message.bytes[1] == 58) bank_b = message.bytes[2];
            if (message.size == 3 && message.bytes[1] == 59) bank_c = message.bytes[2];
            return true;
        }, 256);
        assert((bank_a > 0) + (bank_b > 0) + (bank_c > 0) == 1 && (bank_a <= 0) == (light > 0));
        return light;
    };
    pad(app, 2); pad(app, 9); // 30
    button(app, SurfaceButton::PadBank);
    auto view = app.view();
    assert(view.scientific && !view.radians && view.result == "30" && view.popup_title.empty());
    assert(pad_bank_light() > 0);
    button(app, SurfaceButton::Shift);
    assert(app.view().page == CalculatorPage::Shift);
    pad(app, 12); // sin
    button(app, SurfaceButton::Shift, false);
    assert(app.view().result == "0.5");
    for (unsigned index = 0; index < 16; ++index) {
        assert(shifted_pad_key(PadLayout::Mpc, index, PadMode::Scientific) ==
               shifted_pad_key(PadLayout::Calculator, index, PadMode::Scientific));
        assert(*calculator_key_label(scientific_pad_key(index)));
    }
    // 2nd (Shift pad 3) puts the next Shift press on the 2nd layer: sin becomes sin⁻¹.
    button(app, SurfaceButton::Shift);
    pad(app, 3);
    assert(app.view().second);
    pad(app, 12);
    button(app, SurfaceButton::Shift, false);
    view = app.view();
    assert(view.result == "30" && !view.second);
    // K3 sets the angle (left half DEG, right half RAD) and takes the footer bracket.
    control(app, SurfaceControl::K3, 0, 127);
    assert(app.view().radians && app.view().main_knob == 2);
    control(app, SurfaceControl::K3, 0, 100);
    assert(app.view().radians);
    control(app, SurfaceControl::K3, 0, 0);
    assert(!app.view().radians);
    control(app, SurfaceControl::K3, 0, 127);
    assert(app.view().radians);
    button(app, SurfaceButton::Minus); // Undo the angle; knob jitter in the same half must not redo it
    assert(!app.view().radians);
    control(app, SurfaceControl::K3, 0, 126);
    assert(!app.view().radians);
    button(app, SurfaceButton::PadBank);
    // Bank C graphs. The X pad replaces =; the calculator keeps its value underneath.
    assert(app.view().page == CalculatorPage::Graph && pad_bank_light() > 0);
    for (auto key : {Key::Equals, Key::Mul, Key::Equals, Key::Sub, Key::D4}) pad(app, mpc_pad(key)); // x×x−4
    view = app.view();
    assert(view.graph_formula[0] == "x×x−4" && view.graph_valid[0] && view.graph_y[0].size() == size_t(graph_columns));
    assert(view.graph_y[0].front() == 96.0f && view.graph.trace_column < 0 && view.graph_formula[1].empty());
    // Wheel push hops the trace from zero to zero, then wraps round.
    button(app, SurfaceButton::WheelPush);
    view = app.view();
    assert(std::abs(view.graph.trace_x + 2) < 1e-9 && view.trace_text.rfind("Zero at x=-2", 0) == 0);
    button(app, SurfaceButton::WheelPush);
    assert(std::abs(app.view().graph.trace_x - 2) < 1e-9);
    button(app, SurfaceButton::WheelPush);
    assert(std::abs(app.view().graph.trace_x + 2) < 1e-9);
    pad(app, mpc_pad(Key::Add)); // an edit moves the curve: the zero label must go
    assert(std::isnan(app.view().graph.trace_x) && app.view().trace_text.rfind("Zero", 0) != 0);
    button(app, SurfaceButton::Erase);
    control(app, SurfaceControl::Wheel, 1);
    view = app.view();
    assert(std::isnan(view.graph.trace_x) && view.trace_text.find("y=") != std::string::npos);
    // The Trace button steps on from Zero: Min jumps to the bottom of x×x−4, Max and y1=y2 find nothing.
    button(app, SurfaceButton::TopLeft);
    view = app.view();
    assert(view.graph.find == GraphFind::Min && view.graph.trace_x == 0 && view.trace_text == "Min x=0 y=-4");
    button(app, SurfaceButton::TopLeft);
    assert(app.view().graph.find == GraphFind::Max && app.view().popup_title == "Maximum");
    button(app, SurfaceButton::TopLeft);
    assert(app.view().graph.find == GraphFind::Cross && app.view().popup_body == "Type both y1 and y2 first.");
    button(app, SurfaceButton::TopLeft); // Trace off
    assert(app.view().graph.trace_column < 0);
    control(app, SurfaceControl::K1, 0, 85);
    assert(app.view().graph.window.half_x == 20 && app.view().graph.knobs[0] == 85);
    control(app, SurfaceControl::K3, 0, 64);
    assert(app.view().graph.knob == 2); // the footer bracket follows the last knob
    button(app, SurfaceButton::Shift);
    button(app, SurfaceButton::TopMiddle); // Shift: Reset view
    button(app, SurfaceButton::Shift, false);
    assert(app.view().graph.window.half_x == 10 && app.view().graph.knobs[0] == 64);
    // Table: steps of 1 at ±10, the middle of the view on the fourth row. The wheel scrolls it.
    button(app, SurfaceButton::TopRight);
    view = app.view();
    assert(view.graph.table && view.graph_table.size() == size_t(graph_table_rows));
    assert(view.graph_table[3][0] == "0" && view.graph_table[3][1] == "-4" && view.graph_table[3][2].empty());
    control(app, SurfaceControl::Wheel, 1);
    assert(app.view().graph_table[0][0] == "-2" && app.view().graph_table[0][1] == "0");
    control(app, SurfaceControl::K1, 0, 127); // zoom out: step 10, rows snap onto it
    assert(app.view().graph_table[0][0] == "0" && app.view().graph_table[1][0] == "10");
    control(app, SurfaceControl::K1, 0, 64);
    button(app, SurfaceButton::TopRight);
    assert(!app.view().graph.table);
    // y2 takes its own formula; y1 stays.
    button(app, SurfaceButton::TopMiddle);
    pad(app, mpc_pad(Key::Equals));
    view = app.view();
    assert(view.graph.curve == 1 && view.graph_formula[1] == "x" && view.graph_formula[0] == "x×x−4");
    button(app, SurfaceButton::WheelPush);
    assert(app.view().graph.trace_x == 0);
    button(app, SurfaceButton::Shift);
    button(app, SurfaceButton::TopRight); // Shift: Clear y=
    button(app, SurfaceButton::Shift, false);
    button(app, SurfaceButton::WheelPush);
    view = app.view();
    assert(view.graph_formula[1].empty() && view.popup_title == "Zero" && view.graph.trace_column < 0);
    {
        // The popup must reach the screen on the Graph page, not just the view.
        auto render = [](const CalculatorView& shown) {
            juce::Image image(juce::Image::ARGB, screen_width, screen_height, true);
            juce::Graphics graphics(image);
            draw_calculator_page(graphics, calculator_typeface(), shown);
            return image;
        };
        auto quiet = view;
        quiet.popup_title.clear();
        quiet.popup_body.clear();
        const auto with = render(view), without = render(quiet);
        bool differs = false;
        for (int y = 0; y < screen_height && !differs; ++y)
            for (int x = 0; x < screen_width && !differs; ++x) differs = with.getPixelAt(x, y) != without.getPixelAt(x, y);
        assert(differs);
    }
    button(app, SurfaceButton::TopMiddle);
    button(app, SurfaceButton::Erase);
    assert(app.view().graph_formula[0] == "x×x−" && !app.view().graph_valid[0]);
    button(app, SurfaceButton::Shift);
    assert(app.view().page == CalculatorPage::Shift);
    pad(app, 1); // |x| replaces n!
    pad(app, 0); // e replaces ±
    assert(app.view().graph_formula[0] == "x×x−abs(e");
    button(app, SurfaceButton::Erase); // Shift + Erase clears
    button(app, SurfaceButton::Shift, false);
    assert(app.view().graph_formula[0].empty() && app.view().result == "30");
    button(app, SurfaceButton::PadBank);
    view = app.view();
    assert(!view.scientific && view.result == "30");
    assert(pad_bank_light() <= 0);
    button(app, SurfaceButton::Shift);
    pad(app, 6); // 7: in Standard, Shift leaves digits alone
    button(app, SurfaceButton::Shift, false);
    assert(app.view().result == "7");
}

static int32_t click_sample(CalculatorApp& app) {
    pad(app, 0);
    AudioBlock input {}, output {};
    app.render(input, output);
    return output[0];
}

static int mpc_pad(Key key) {
    for (unsigned i = 0; i < 16; ++i)
        if (calculator_pad_key(PadLayout::Mpc, i) == key) return int(i);
    return -1;
}

static void type_app(CalculatorApp& app, const char* digits) {
    for (const char* p = digits; *p; ++p) {
        if (*p >= '0' && *p <= '9') pad(app, mpc_pad(Key(unsigned(Key::D0) + (*p - '0'))));
        else if (*p == '.') pad(app, mpc_pad(Key::Dot));
    }
}

static void press_equals(CalculatorApp& app) {
    pad(app, mpc_pad(Key::Equals));
}

static unsigned last_audible_frame(CalculatorApp& app) {
    AudioBlock input {}, output {};
    unsigned last = 0;
    for (unsigned block = 0; block < 400; ++block) {
        app.render(input, output);
        for (unsigned frame = 0; frame < audio_frames; ++frame)
            if (output[2 * frame] != 0 || output[2 * frame + 1] != 0)
                last = block * audio_frames + frame + 1;
    }
    return last;
}

static void drum_machine_easter_eggs() {
    Session session;
    const auto frames_for_ms = [](unsigned ms) { return (audio_rate * ms + 999) / 1000; };
    const unsigned click_frames = frames_for_ms(12);
    const unsigned kick_frames = frames_for_ms(400);

    auto expect_egg = [&](const char* digits, unsigned frames) {
        CalculatorApp app;
        app.attach(session);
        type_app(app, digits);
        press_equals(app);
        assert(app.view().result == digits);
        assert(last_audible_frame(app) == frames);
    };
    expect_egg("808", kick_frames);
    expect_egg("909", frames_for_ms(80));
    expect_egg("303", frames_for_ms(250));

    CalculatorApp fixed;
    fixed.attach(session);
    control(fixed, SurfaceControl::K1, 0, 48); // two decimal places
    type_app(fixed, "808");
    press_equals(fixed);
    assert(fixed.view().result == "808.00");
    assert(last_audible_frame(fixed) == kick_frames);

    CalculatorApp rounded;
    rounded.attach(session);
    control(rounded, SurfaceControl::K1, 0, 16); // zero decimal places
    type_app(rounded, "807.6");
    press_equals(rounded);
    assert(rounded.view().result == "808");
    assert(last_audible_frame(rounded) == click_frames);

    for (const char* digits : {"8080", "80.8"}) {
        CalculatorApp app;
        app.attach(session);
        type_app(app, digits);
        press_equals(app);
        assert(last_audible_frame(app) == click_frames);
    }

    CalculatorApp negative;
    negative.attach(session);
    type_app(negative, "0");
    pad(negative, mpc_pad(Key::Sub));
    type_app(negative, "808");
    press_equals(negative);
    assert(negative.view().result == "-808");
    assert(last_audible_frame(negative) == click_frames);

    CalculatorApp typed;
    typed.attach(session);
    type_app(typed, "808");
    assert(typed.view().result == "808");
    assert(last_audible_frame(typed) == click_frames);

    CalculatorApp history;
    history.attach(session);
    type_app(history, "808");
    press_equals(history);
    assert(last_audible_frame(history) == kick_frames);
    type_app(history, "7");
    assert(last_audible_frame(history) == click_frames);
    control(history, SurfaceControl::K1, 0, 48);
    control(history, SurfaceControl::Wheel, 1);
    assert(history.view().page == CalculatorPage::History);
    button(history, SurfaceButton::WheelPush);
    assert(history.view().result == "808.00");
    assert(last_audible_frame(history) == kick_frames);

    CalculatorApp muted;
    muted.attach(session);
    button(muted, SurfaceButton::Shift);
    button(muted, SurfaceButton::TopLeft);
    button(muted, SurfaceButton::Shift, false);
    control(muted, SurfaceControl::K2, 0, 0); // click off
    assert(!muted.view().settings.click);
    button(muted, SurfaceButton::TopLeft); // back
    type_app(muted, "808");
    press_equals(muted);
    assert(muted.view().result == "808");
    assert(last_audible_frame(muted) == 0);
}

static void sampler_button_popups() {
    Session session;
    const std::pair<SurfaceButton, const char*> messages[] = {
        {SurfaceButton::Chop, "To chop a number, press ÷."},
        {SurfaceButton::Mute, "Muting maths is not supported."},
        {SurfaceButton::Loop, "Loop off. Arithmetic must terminate."},
        {SurfaceButton::SixteenLevels, "Only one level: correct."},
        {SurfaceButton::Play, "Nothing to play. Press = instead."},
        {SurfaceButton::Stop, "Already stopped."},
        {SurfaceButton::SampleRecord, "Recording off. Your sums stay private."},
        {SurfaceButton::SeqRecord, "Sequence recorded. See History."},
        {SurfaceButton::Seq, "Sequence of operations: left to right."},
        {SurfaceButton::Sample, "Sample size: 1."},
        {SurfaceButton::SampleSelect, "Selected: the answer."},
        {SurfaceButton::PadFx, "No effects. Results are dry."},
        {SurfaceButton::KnobFx, "Knob FX: K1 sets decimals."},
        {SurfaceButton::TapTempo, "Tempo has no effect on arithmetic."},
    };
    CalculatorApp app;
    app.attach(session);
    for (auto [key, body] : messages) {
        button(app, key);
        auto view = app.view();
        assert(!view.popup_title.empty());
        assert(view.popup_body == body);
    }

    button(app, SurfaceButton::Loop);
    assert(app.view().popup_title == "Loop");
    std::this_thread::sleep_for(std::chrono::milliseconds(2100));
    assert(app.view().popup_title.empty());

    button(app, SurfaceButton::Mute);
    assert(app.view().popup_title == "Mute");
    pad(app, 0); // digit 1
    assert(app.view().popup_title.empty());
    assert(app.view().result == "1");

    button(app, SurfaceButton::Shift);
    button(app, SurfaceButton::Loop);
    assert(app.view().popup_title == "Loop");
    button(app, SurfaceButton::Shift, false);
    assert(app.view().popup_title.empty());

    button(app, SurfaceButton::Shift);
    button(app, SurfaceButton::TopLeft);
    button(app, SurfaceButton::Shift, false);
    assert(app.view().page == CalculatorPage::Settings);
    button(app, SurfaceButton::Loop);
    assert(app.view().popup_title.empty());
    assert(app.view().page == CalculatorPage::Settings);
}

static void sampler_button_popups_cycle() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    const char* mute_lines[] = {
        "Muting maths is not supported.",
        "That click? Normal calculator noise.",
        "I only click. I don't boom. Not anymore.",
        "Can't mute the click. Calculators click.",
        "Muting maths is not supported.",
    };
    for (const char* body : mute_lines) {
        button(app, SurfaceButton::Mute);
        assert(app.view().popup_body == body);
    }

    const SurfaceButton buttons[] = {
        SurfaceButton::Chop, SurfaceButton::Mute, SurfaceButton::Loop,
        SurfaceButton::SixteenLevels, SurfaceButton::Play, SurfaceButton::Stop,
        SurfaceButton::SampleRecord, SurfaceButton::SeqRecord, SurfaceButton::Seq,
        SurfaceButton::Sample, SurfaceButton::SampleSelect,
        SurfaceButton::PadFx, SurfaceButton::KnobFx, SurfaceButton::TapTempo,
    };
    for (auto key : buttons) {
        for (int line = 0; line < 4; ++line) {
            button(app, key);
            const auto body = app.view().popup_body;
            assert(!body.empty());
            assert(juce::String::fromUTF8(body.c_str()).length() <= 44);
        }
    }
}

static void speaker_reconcile_policy() {
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::time_point {} + std::chrono::seconds(10);
    CalculatorSpeakerSnap state;

    // Unknown jacks: change nothing (no read, no write).
    auto a = calculator_speaker_reconcile(state, -1, -1, t0);
    assert(!a.attempt_read && !a.write && a.state.desired);
    assert(a.state.headphones == -1 && a.state.line_out == -1);
    state = a.state;

    // Startup with headphones already plugged: write OFF unconditionally.
    a = calculator_speaker_reconcile(state, 1, 0, t0);
    assert(!a.attempt_read && a.write && !a.value && !a.state.desired);
    assert(a.state.last_check == t0);
    state = a.state;

    // Unplug both: write ON unconditionally (queues into SpeakerHold if active).
    a = calculator_speaker_reconcile(state, 0, 0, t0 + std::chrono::milliseconds(5));
    assert(!a.attempt_read && a.write && a.value && a.state.desired);
    state = a.state;

    // Within 1 s: no read attempt.
    a = calculator_speaker_reconcile(state, 0, 0, t0 + std::chrono::milliseconds(200));
    assert(!a.attempt_read && !a.write && a.state.last_check == t0 + std::chrono::milliseconds(5));
    state = a.state;

    // Periodic: request a read at most once per second.
    const auto t1 = t0 + std::chrono::milliseconds(5) + std::chrono::seconds(1);
    a = calculator_speaker_reconcile(state, 0, 0, t1);
    assert(a.attempt_read && !a.write && a.state.last_check == t1);
    state = a.state;

    // Read failed: attempt time already recorded; no write.
    a = calculator_speaker_reconcile(state, 0, 0, t1, -1);
    assert(!a.attempt_read && !a.write && a.state.last_check == t1);
    state = a.state;

    // Next due read: actual still off after a deferred write → fix.
    const auto t2 = t1 + std::chrono::seconds(1);
    a = calculator_speaker_reconcile(state, 0, 0, t2);
    assert(a.attempt_read && a.state.last_check == t2);
    state = a.state;
    a = calculator_speaker_reconcile(state, 0, 0, t2, 0);
    assert(!a.attempt_read && a.write && a.value);
    state = a.state;

    // Actual already matches: no write.
    const auto t3 = t2 + std::chrono::seconds(1);
    a = calculator_speaker_reconcile(state, 0, 0, t3);
    assert(a.attempt_read);
    state = a.state;
    a = calculator_speaker_reconcile(state, 0, 0, t3, 1);
    assert(!a.write && a.state.desired);
    state = a.state;

    // ON queued in the hold, then headphones plugged: write OFF so the hold
    // resumes off (do not trust physical OFF matching desired OFF).
    a = calculator_speaker_reconcile(state, 0, 0, t3 + std::chrono::milliseconds(1));
    // jacks unchanged, inside window
    assert(!a.attempt_read && !a.write);
    state = a.state;
    // Re-queue ON via a fresh empty→empty is not a jack change; force via plug then unplug.
    a = calculator_speaker_reconcile(state, 1, 0, t3 + std::chrono::milliseconds(2));
    assert(a.write && !a.value);
    state = a.state;
    a = calculator_speaker_reconcile(state, 0, 0, t3 + std::chrono::milliseconds(3));
    assert(a.write && a.value); // ON queued
    state = a.state;
    a = calculator_speaker_reconcile(state, 1, 0, t3 + std::chrono::milliseconds(4));
    assert(a.write && !a.value && !a.state.desired); // OFF intent before hold expires
    state = a.state;

    // One jack unknown: change nothing.
    const auto before_unknown = state.last_check;
    a = calculator_speaker_reconcile(state, 0, -1, t3 + std::chrono::seconds(5));
    assert(!a.attempt_read && !a.write && a.state.last_check == before_unknown);
}

static void main_volume_scales_the_click() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    const int32_t full = click_sample(app);
    assert(full != 0);

    control(app, SurfaceControl::MainVolume, 0, 127);
    assert(click_sample(app) == full);

    control(app, SurfaceControl::MainVolume, 0, 0);
    assert(click_sample(app) == 0);

    control(app, SurfaceControl::MainVolume, 0, 64);
    const int32_t mid = click_sample(app);
    assert(mid != 0 && std::abs(mid) < std::abs(full));

    control(app, SurfaceControl::MainVolume, 0, 127);
    button(app, SurfaceButton::Shift);
    button(app, SurfaceButton::TopLeft);
    button(app, SurfaceButton::Shift, false);
    assert(app.view().page == CalculatorPage::Settings);
    control(app, SurfaceControl::MainVolume, 0, 0);
    button(app, SurfaceButton::Minus);
    AudioBlock input {}, output {};
    app.render(input, output);
    assert(output[0] == 0);

    CalculatorApp synced;
    synced.attach(session);
    SurfaceEvent sync {};
    sync.input = {SurfaceInput::Kind::Control, uint8_t(SurfaceControl::MainVolume), false, 0};
    sync.syncing = true;
    synced.surface(sync);
    assert(click_sample(synced) == 0);

    CalculatorApp splash_sync({}, true);
    splash_sync.attach(session);
    SurfaceEvent splash_vol {};
    splash_vol.input = {SurfaceInput::Kind::Control, uint8_t(SurfaceControl::MainVolume), false, 0};
    splash_vol.syncing = true;
    splash_sync.surface(splash_vol);
    button(splash_sync, SurfaceButton::TopLeft); // dismiss splash; volume sync must already apply
    assert(click_sample(splash_sync) == 0);
}

struct Scratch {
    std::filesystem::path folder;
    Scratch() {
        char path[] = "build/calculator-test.XXXXXX";
        auto* created = mkdtemp(path);
        assert(created);
        folder = created;
    }
    ~Scratch() { std::filesystem::remove_all(folder); }
};

static void both_pad_layouts_and_shift_labels() {
    constexpr std::array<Key, 16> expected_mpc {
        Key::D1,Key::D2,Key::D3,Key::D4, Key::D5,Key::D6,Key::D7,Key::D8,
        Key::D9,Key::D0,Key::Dot,Key::Equals, Key::Add,Key::Sub,Key::Mul,Key::Div
    };
    constexpr std::array<Key, 16> expected_calculator {
        Key::D0,Key::Dot,Key::Equals,Key::Add, Key::D1,Key::D2,Key::D3,Key::Sub,
        Key::D4,Key::D5,Key::D6,Key::Mul, Key::D7,Key::D8,Key::D9,Key::Div
    };
    for (unsigned i = 0; i < 16; ++i) {
        assert(calculator_pad_key(PadLayout::Mpc, i) == expected_mpc[i]);
        assert(calculator_pad_key(PadLayout::Calculator, i) == expected_calculator[i]);
    }
    for (auto layout : {PadLayout::Mpc, PadLayout::Calculator}) {
        unsigned modified = 0;
        for (unsigned i = 0; i < 16; ++i) {
            const auto key = calculator_pad_key(layout, i);
            const auto shifted = shifted_calculator_key(key);
            if (shifted == key) continue;
            const char* want = key == Key::D0 ? "00" : key == Key::Sub ? "±"
                             : key == Key::Mul ? "√" : "%";
            assert(std::strcmp(calculator_key_label(shifted), want) == 0);
            assert(std::strcmp(calculator_key_label(key),
                               key == Key::D0 ? "0" : key == Key::Sub ? "−"
                             : key == Key::Mul ? "×" : "÷") == 0);
            ++modified;
        }
        assert(modified == 4);
    }
}

static void settings_edit_and_round_trip() {
    Scratch scratch;
    auto file = scratch.folder / "settings";
    Session session;
    CalculatorApp app(file);
    app.attach(session);
    assert(app.view().settings.layout == PadLayout::Mpc);
    button(app, SurfaceButton::Shift);
    button(app, SurfaceButton::TopLeft);
    button(app, SurfaceButton::Shift, false);
    assert(app.view().page == CalculatorPage::Settings);
    button(app, SurfaceButton::WheelPush);
    assert(app.view().settings.layout == PadLayout::Calculator);
    control(app, SurfaceControl::K2, 0, 0); // absolute band → click off
    control(app, SurfaceControl::Wheel, 1);
    control(app, SurfaceControl::Wheel, 1);
    button(app, SurfaceButton::Plus);
    app.flush_settings();
    button(app, SurfaceButton::TopLeft);
    assert(app.view().page == CalculatorPage::Main);

    Session restored_session;
    CalculatorApp restored(file);
    restored.attach(restored_session);
    const auto settings = restored.view().settings;
    assert(settings.layout == PadLayout::Calculator && !settings.click);
    assert(settings.brightness == CalculatorSettings::Brightness::Bright);
    pad(restored, 4);
    assert(restored.view().result == "1");
    AudioBlock input {}, output {};
    restored.render(input, output);
    assert(output == input);
    assert(!save_calculator_settings(scratch.folder / "missing" / "settings", settings));
    std::ofstream(file) << "v1: garbage\n";
    assert(load_calculator_settings(file).layout == PadLayout::Mpc);
}

static void startup_splash_dismisses_without_input() {
    Session session;
    CalculatorApp app({}, true);
    app.attach(session);
    juce::Image screen(juce::Image::ARGB, screen_width, screen_height, true);
    auto showing_art = [&](CalculatorApp& instance) {
        {
            juce::Graphics graphics(screen);
            instance.draw(graphics);
        }
        return screen.getPixelAt(200, 120).getARGB() == 0xffe6243c;
    };
    assert(showing_art(app));
    control(app, SurfaceControl::K1, 0, 127);
    assert(showing_art(app) && app.view().decimals == -1);
    pad(app, 0);
    assert(!showing_art(app) && app.view().result == "0");
    pad(app, 1);
    assert(app.view().result == "2");

    CalculatorApp buttons({}, true);
    buttons.attach(session);
    button(buttons, SurfaceButton::TopLeft, false);
    assert(showing_art(buttons));
    button(buttons, SurfaceButton::TopLeft);
    assert(!showing_art(buttons) && buttons.view().saved.empty());

    CalculatorApp power({}, true);
    power.attach(session);
    power.power_pressed();
    assert(!showing_art(power) && power.view().page == CalculatorPage::Main);
    power.power_pressed();
    assert(power.view().page == CalculatorPage::Power);

    CalculatorApp timed({}, true);
    timed.attach(session);
    assert(showing_art(timed));
    std::this_thread::sleep_for(std::chrono::milliseconds(1600));
    pad(timed, 2);
    assert(!showing_art(timed) && timed.view().result == "3");
}

static void error_keys_start_fresh_and_preserve_memory() {
    Calculator c;
    tap(c, {Key::D5, Key::MemPlus, Key::AllClear, Key::D1, Key::Div, Key::D0, Key::Equals});
    assert(c.error() && std::string(c.error_message()) == "Cannot divide by 0");
    c.press(Key::D7);
    num(c, "7", "digit starts fresh after an error");
    tap(c, {Key::Div, Key::D0, Key::Equals, Key::Add});
    num(c, "0", "operator just clears an error");
    assert(std::string(c.expression()).empty() && std::string(c.saved_number()) == "5");
    tap(c, {Key::D1, Key::Div, Key::D0, Key::Equals, Key::Dot});
    num(c, "0.", "decimal point starts fresh after an error");
    tap(c, {Key::D1, Key::Div, Key::D0, Key::Equals, Key::DoubleZero});
    num(c, "0", "double zero starts fresh after an error");
    tap(c, {Key::D1, Key::Sign, Key::Sqrt, Key::Undo});
    num(c, "-1", "undo backs out the failing operation");

    tap(c, {Key::AllClear, Key::D1, Key::Div, Key::D0, Key::Equals, Key::MemRecall});
    num(c, "5", "one Recall loads memory after an error");
    c.press(Key::Undo);
    assert(c.error() && std::string(c.saved_number()) == "5");
    c.press(Key::Redo);
    num(c, "5", "redo restores the recalled value");

    Calculator replay;
    tap(replay, {Key::D5, Key::MemPlus, Key::Undo, Key::Div, Key::D0, Key::Equals, Key::MemRecall});
    num(replay, "5", "Recall uses memory preserved by undo");
    tap(replay, {Key::Undo, Key::Redo});
    num(replay, "5", "redo retains the recalled value after an undone memory edit");

    tap(c, {Key::MemClear, Key::AllClear, Key::D1, Key::Div, Key::D0, Key::Equals, Key::MemRecall});
    num(c, "0", "empty Recall clears an error");
    assert(!c.has_memory());
    tap(c, {Key::D7, Key::MemPlus, Key::Undo, Key::Undo});
    num(c, "0", "replay of previously empty Recall leaves zero");
    assert(std::string(c.saved_number()) == "7");
}

static void malformed_settings_use_defaults() {
    Scratch scratch;
    const auto path = scratch.folder / "settings";
    const auto check_defaults = [](const CalculatorSettings& actual) {
        const CalculatorSettings defaults;
        assert(actual.layout == defaults.layout);
        assert(actual.click == defaults.click);
        assert(actual.brightness == defaults.brightness);
    };
    check_defaults(load_calculator_settings({}));
    check_defaults(load_calculator_settings(path));
    const std::array invalid {std::string{}, std::string(80, 'x'), std::string("v1: 1"),
        std::string("v2: 1 0 2;"), std::string("v1: 2 0 2;"), std::string("v1: 1x0 2;"),
        std::string("v1: 1 2 2;"), std::string("v1: 1 0x2;"), std::string("v1: 1 0 /;"),
        std::string("v1: 1 0 3;"), std::string("v1: 1 0 2!")};
    for (const auto& contents : invalid) {
        std::ofstream(path) << contents;
        check_defaults(load_calculator_settings(path));
    }
}

static void failed_settings_writes_preserve_saved_file() {
    Scratch scratch;
    const auto path = scratch.folder / "settings";
    const CalculatorSettings saved;
    const CalculatorSettings changed {PadLayout::Calculator, false, CalculatorSettings::Brightness::Bright};
    assert(save_calculator_settings(path, saved));
    for (auto fault : {SettingsFault::ReadOnly, SettingsFault::Full, SettingsFault::ShortWrite,
                       SettingsFault::Sync, SettingsFault::Close}) {
        settings_fault = fault;
        const bool wrote = save_calculator_settings(path, changed);
        settings_fault = SettingsFault::None;
        assert(!wrote);
        const auto previous = load_calculator_settings(path);
        assert(previous.layout == saved.layout && previous.click == saved.click &&
               previous.brightness == saved.brightness);
        assert(std::distance(std::filesystem::directory_iterator(scratch.folder),
                             std::filesystem::directory_iterator{}) == 1);
    }
    assert(!save_calculator_settings({}, changed));
    const auto directory = scratch.folder / "directory";
    std::filesystem::create_directory(directory);
    assert(!save_calculator_settings(directory, changed));
    assert(std::distance(std::filesystem::directory_iterator(scratch.folder),
                         std::filesystem::directory_iterator{}) == 2);
    settings_fault = SettingsFault::Interrupted;
    const bool retried = save_calculator_settings(path, changed);
    settings_fault = SettingsFault::None;
    assert(retried && load_calculator_settings(path).layout == changed.layout);
}

static void settings_card_marker() {
    Scratch scratch;
    const auto probe = std::filesystem::absolute(scratch.folder / "settings-probe");
    const auto marker = probe.parent_path() / "sd-folder";
    std::filesystem::copy_file("build/calculator-test", probe);
    const auto check = [&](const std::filesystem::path& expected) {
        const pid_t child = fork();
        assert(child >= 0);
        if (child == 0) {
            execl(probe.c_str(), probe.c_str(), "--settings-path", expected.c_str(), nullptr);
            _exit(127);
        }
        int status = 0;
        assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    };
    check({});
    for (const auto& text : {std::string{}, std::string("sample-base"), std::string("/card/other"),
                             std::string(4097, 'x')}) {
        std::ofstream(marker) << text;
        check({});
    }
    for (const auto* name : {"/card/sample-base", "/card/mpc-calculator"}) {
        std::ofstream(marker) << name << '\n';
        check(std::filesystem::path(name) / ".mpc-calculator-settings");
    }
}

static void exhaustive_pad_input() {
    constexpr Key expected[2][2][16] {
        {{Key::D1,Key::D2,Key::D3,Key::D4,Key::D5,Key::D6,Key::D7,Key::D8,
          Key::D9,Key::D0,Key::Dot,Key::Equals,Key::Add,Key::Sub,Key::Mul,Key::Div},
         {Key::D1,Key::D2,Key::D3,Key::D4,Key::D5,Key::D6,Key::D7,Key::D8,
          Key::D9,Key::DoubleZero,Key::Dot,Key::Equals,Key::Add,Key::Sign,Key::Sqrt,Key::Percent}},
        {{Key::D0,Key::Dot,Key::Equals,Key::Add,Key::D1,Key::D2,Key::D3,Key::Sub,
          Key::D4,Key::D5,Key::D6,Key::Mul,Key::D7,Key::D8,Key::D9,Key::Div},
         {Key::DoubleZero,Key::Dot,Key::Equals,Key::Add,Key::D1,Key::D2,Key::D3,Key::Sign,
          Key::D4,Key::D5,Key::D6,Key::Sqrt,Key::D7,Key::D8,Key::D9,Key::Percent}}
    };
    for (unsigned layout = 0; layout < 2; ++layout)
        for (unsigned shifted = 0; shifted < 2; ++shifted)
            for (unsigned index = 0; index < 16; ++index) {
                Session session;
                CalculatorApp app;
                app.attach(session);
                if (layout) {
                    button(app, SurfaceButton::Shift);
                    button(app, SurfaceButton::TopLeft);
                    button(app, SurfaceButton::Plus);
                    button(app, SurfaceButton::TopLeft);
                    button(app, SurfaceButton::Shift, false);
                }
                pad(app, layout ? 10 : 5); // 6
                pad(app, layout ? 3 : 12); // +
                pad(app, layout ? 12 : 6); // 7
                if (shifted) button(app, SurfaceButton::Shift);
                pad(app, index);
                Calculator reference;
                tap(reference, {Key::D6, Key::Add, Key::D7, expected[layout][shifted][index]});
                const auto actual = app.view();
                if (actual.result != reference.result() || actual.expression != reference.expression()
                    || actual.error != reference.error_message()) {
                    std::fprintf(stderr, "Pad layout=%u shift=%u index=%u\n", layout, shifted, index);
                    assert(false);
                }
            }
}

static void exhaustive_buttons_and_wheel() {
    using B = SurfaceButton;
    using P = CalculatorPage;
    enum class Action { None, Shift, Backspace, Clear, Equals, Undo, Redo, Save, Subtract, Recall, Forget,
                        OpenSettings, Close, ChangeLayout, CycleLayoutBack, BackPower, TurnOff };
    constexpr unsigned count = unsigned(B::Count);
    const auto action_table = [](P page, bool shift) {
        std::array<Action, count> actions {};
        const auto set = [&](B button, Action action) { actions[unsigned(button)] = action; };
        if (page == P::History || page == P::Error) {
            actions.fill(page == P::History ? Action::Close : Action::Clear);
            set(B::WheelPush, page == P::History ? Action::Recall : Action::Clear);
            set(B::NoteRepeat, page == P::History ? Action::Recall : Action::Clear);
            if (page == P::Error) {
                set(B::Minus, Action::Undo);
                if (!shift) set(B::TopRight, Action::Recall);
            }
        } else if (page == P::Settings) {
            set(B::TopLeft, Action::Close);
            set(B::Minus, Action::CycleLayoutBack);
            set(B::Plus, Action::ChangeLayout);
            set(B::WheelPush, Action::ChangeLayout);
        } else if (page == P::Power) {
            set(B::TopLeft, Action::Close);
            set(B::Minus, Action::BackPower);
            set(B::Plus, Action::ChangeLayout);
            set(B::WheelPush, Action::TurnOff);
            set(B::NoteRepeat, Action::TurnOff);
        } else {
            set(B::Shift, Action::Shift);
            set(B::Erase, shift ? Action::Clear : Action::Backspace);
            set(B::NoteRepeat, Action::Equals);
            set(B::Minus, Action::Undo);
            set(B::Plus, Action::Redo);
            set(B::TopLeft, shift ? Action::OpenSettings : Action::Save);
            set(B::TopMiddle, Action::Subtract);
            set(B::TopRight, shift ? Action::Forget : Action::Recall);
        }
        return actions;
    };
    for (auto page : {P::Main, P::History, P::Settings, P::Power, P::Error})
        for (const bool shift : {false, true}) {
            const auto actions = action_table(page, shift);
            for (unsigned index = 0; index < count; ++index) {
                Session session;
                CalculatorApp app;
                app.attach(session);
                if (page == P::Error) {
                    pad(app, 5); button(app, B::TopLeft); // Save 6.
                    button(app, B::Shift); button(app, B::Erase); button(app, B::Shift, false);
                    pad(app, 8); // 9
                    button(app, B::Shift);
                    pad(app, 13); // negate
                    pad(app, 14); // root
                    if (!shift) button(app, B::Shift, false);
                } else {
                    pad(app, 5); button(app, B::TopLeft); // Save 6.
                    button(app, B::Shift); button(app, B::Erase); button(app, B::Shift, false);
                    if (page == P::History) {
                        pad(app, 3); pad(app, 11); // 4 =
                        pad(app, 7); pad(app, 11); // 8 =
                    }
                    for (int digit : {0, 1, 2}) pad(app, digit); // 123
                    button(app, B::Minus); // 12, with Undo and Redo available.
                    if (shift || page == P::Settings) button(app, B::Shift);
                    if (page == P::History) control(app, SurfaceControl::Wheel, 1);
                    if (page == P::Settings) {
                        button(app, B::TopLeft);
                        if (!shift) button(app, B::Shift, false);
                    }
                    if (page == P::Power) {
                        app.power_pressed();
                        control(app, SurfaceControl::Wheel, 1);
                    }
                }
                const auto before = app.view();
                assert(before.page == (page == P::Main && shift ? P::Shift : page));
                const auto key = B(index);
                button(app, key);
                const auto after = app.view();
                const P normal = shift || key == B::Shift ? P::Shift : P::Main;
                const auto action = actions[index];
                switch (action) {
                case Action::None:
                    assert(after.page == before.page && after.result == before.result
                        && after.saved == before.saved && after.settings.layout == before.settings.layout
                        && after.power_row == before.power_row);
                    break;
                case Action::Shift: assert(after.page == P::Shift && after.result == "12"); break;
                case Action::Backspace: assert(after.result == "1"); break;
                case Action::Clear:
                    assert(after.page == normal && after.result == "0" && after.error.empty()); break;
                case Action::Equals: assert(after.result == "12" && !after.expression.empty()); break;
                case Action::Undo:
                    assert(after.page == normal && after.result == (page == P::Error ? "-9" : "1"));
                    break;
                case Action::Redo: assert(after.result == "123"); break;
                case Action::Save: assert(after.saved == "18"); break;
                case Action::Subtract: assert(after.saved == "-6"); break;
                case Action::Recall: assert(after.result == (page == P::History ? "8" : "6")); break;
                case Action::Forget: assert(after.saved.empty()); break;
                case Action::OpenSettings: assert(after.page == P::Settings); break;
                case Action::Close: assert(after.page == normal && after.result == "12"); break;
                case Action::ChangeLayout:
                    if (page == P::Power) assert(after.power_row == 2);
                    else assert(after.settings.layout == PadLayout::Calculator);
                    break;
                case Action::CycleLayoutBack: assert(after.settings.layout == PadLayout::Calculator); break;
                case Action::BackPower: assert(after.power_row == 0); break;
                case Action::TurnOff: assert(app.exit_action() == CalculatorExit::TurnOff); break;
                }
                assert(app.finished() == (action == Action::TurnOff));
                if (page == P::History && key == B::WheelPush) {
                    for (int step : {1,-1,1}) {
                        control(app, SurfaceControl::Wheel, step);
                        assert(app.view().page == P::History);
                    }
                    assert(app.view().history_index == 1);
                    control(app, SurfaceControl::Wheel, -1);
                    assert(app.view().history_index == 0);
                }
            }
        }
    Session session;
    CalculatorApp app;
    app.attach(session);
    for (unsigned raw = 0; raw < 128; ++raw) {
        control(app, SurfaceControl::K1, 0, uint8_t(raw));
        assert(app.view().decimals == int(raw / 16) - 1);
    }
    for (int delta : {-1, 1}) {
        control(app, SurfaceControl::Wheel, delta);
        assert(app.view().page == P::Main);
    }
    pad(app, 0); pad(app, 15); pad(app, 9); pad(app, 11); // 1 ÷ 0 =
    for (int delta : {-1, 1}) {
        control(app, SurfaceControl::Wheel, delta);
        assert(app.view().page == P::Error);
    }
    button(app, B::Shift); button(app, B::TopLeft); button(app, B::Shift, false);
    for (auto page : {P::Settings, P::Power}) {
        if (page == P::Power) app.power_pressed();
        for (int delta : {1, -1}) {
            control(app, SurfaceControl::Wheel, delta);
            const auto view = app.view();
            assert(view.page == page);
            assert((page == P::Settings ? view.settings_row : view.power_row) == (delta > 0));
        }
    }
}

static void golden_edge_screens(const std::filesystem::path& directory) {
    const auto face = calculator_typeface();
    const auto capture = [&](const char* suffix, const Calculator& model,
                             CalculatorPage page = CalculatorPage::Main,
                             PadLayout layout = PadLayout::Mpc) {
        CalculatorView view;
        view.page = page;
        view.settings.layout = layout;
        view.result = model.result();
        view.saved = model.saved_number();
        view.error = model.error_message();
        view.expression = model.expression();
        view.decimals = model.decimals();
        view.history_count = model.tape_count();
        juce::Image image(juce::Image::ARGB, screen_width, screen_height, true);
        {
            juce::Graphics graphics(image);
            draw_calculator_page(graphics, face, view);
        }
        save_png(image, (directory / (std::string("preview-calc-") + suffix + ".png")).string());
    };
    Calculator model;
    capture("empty-history", model);
    type_number(model, "1234567890123456");
    capture("grouped", model);
    model.press(Key::AllClear);
    type_number(model, "12.5");
    model.press(Key::Sign);
    capture("negative", model);
    capture("calculator-shift", model, CalculatorPage::Shift, PadLayout::Calculator);
    model.press(Key::AllClear);
    type_number(model, "1000000000000000");
    model.press(Key::Mul);
    type_number(model, "100000");
    model.press(Key::Equals);
    capture("scientific", model);
    model.press(Key::AllClear);
    type_number(model, "9.995");
    model.set_decimals(2);
    capture("rounding", model);
    model.press(Key::AllClear);
    model.set_decimals(-1);
    type_number(model, "42");
    capture("memory-empty", model);
    model.press(Key::MemPlus);
    capture("memory-set", model);
    tap(model, {Key::Sign, Key::Sqrt});
    assert(model.error());
    capture("error-root", model, CalculatorPage::Error);
    model.press(Key::AllClear);
    type_number(model, "1000000000000000");
    for (int i = 0; i < 11 && !model.error(); ++i) tap(model, {Key::Mul, Key::Equals});
    assert(model.error());
    capture("error-overflow", model, CalculatorPage::Error);
}

static void history_selection_reuses_or_closes() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    assert(app.claims_wheel_push());
    for (int n : {0, 12, 1, 11}) pad(app, n);  // 1 + 2 = 3
    pad(app, 3);
    control(app, SurfaceControl::Wheel, 1);
    auto history = app.view();
    assert(history.page == CalculatorPage::History && history.history_count == 1);
    assert(history.history[0].result == "3" && !history.history[0].expression.empty());
    pad(app, 5);
    assert(app.view().page == CalculatorPage::Main && app.view().result == "4");
    control(app, SurfaceControl::Wheel, 1);
    button(app, SurfaceButton::WheelPush);
    assert(app.view().result == "3" && app.view().page == CalculatorPage::Main && !app.finished());
    control(app, SurfaceControl::Wheel, 1);
    pad(app, 11);
    assert(app.view().result == "3" && app.view().page == CalculatorPage::Main);
}

static void settings_knobs_set_each_row() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    button(app, SurfaceButton::Shift);
    button(app, SurfaceButton::TopLeft);
    button(app, SurfaceButton::Shift, false);
    assert(app.view().page == CalculatorPage::Settings);
    assert(app.view().settings.layout == PadLayout::Mpc);
    control(app, SurfaceControl::K1, 0, 64);
    assert(app.view().settings.layout == PadLayout::Calculator);
    control(app, SurfaceControl::K1, 0, 64);
    assert(app.view().settings.layout == PadLayout::Calculator);
    control(app, SurfaceControl::K1, 0, 127);
    button(app, SurfaceButton::Minus);
    assert(app.view().settings.layout == PadLayout::Mpc);
    control(app, SurfaceControl::K1, 0, 126);
    assert(app.view().settings.layout == PadLayout::Mpc);

    button(app, SurfaceButton::TopLeft);
    button(app, SurfaceButton::Shift);
    button(app, SurfaceButton::TopLeft);
    button(app, SurfaceButton::Shift, false);
    control(app, SurfaceControl::K1, 0, 126);
    assert(app.view().settings.layout == PadLayout::Calculator);

    control(app, SurfaceControl::K2, 0, 0);
    assert(!app.view().settings.click);
    control(app, SurfaceControl::K3, 0, 127);
    assert(app.view().settings.brightness == CalculatorSettings::Brightness::Bright);
    assert(app.view().settings_row == 2); // the knob moves the highlight and the footer bracket
    control(app, SurfaceControl::Wheel, -1);
    button(app, SurfaceButton::Plus);
    assert(app.view().settings.click);
}

static void history_knob_maps_bands() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    auto entry = [&](int digit_pad) {
        pad(app, digit_pad);
        pad(app, 12); // +
        pad(app, digit_pad);
        pad(app, 11); // =
    };
    control(app, SurfaceControl::K2, 0, 127);
    assert(app.view().page == CalculatorPage::Main && app.view().history_count == 0);
    entry(0); // 1+1=
    control(app, SurfaceControl::K2, 0, 127);
    assert(app.view().page == CalculatorPage::History);
    assert(app.view().history_count == 1 && app.view().history_index == 0);
    control(app, SurfaceControl::K2, 0, 0);
    assert(app.view().history_index == 0);
    button(app, SurfaceButton::Erase);
    entry(1); // 2+2=
    entry(2); // 3+3=
    entry(3); // 4+4=
    assert(app.view().history_count == 4);
    control(app, SurfaceControl::K2, 0, 0);
    assert(app.view().page == CalculatorPage::History && app.view().history_index == 0);
    control(app, SurfaceControl::K2, 0, 0);
    assert(app.view().history_index == 0);
    control(app, SurfaceControl::K2, 0, 64);
    assert(app.view().history_index == 2);
    control(app, SurfaceControl::K2, 0, 127);
    assert(app.view().history_index == 3);
    control(app, SurfaceControl::Wheel, -1);
    assert(app.view().history_index == 2);
    control(app, SurfaceControl::K2, 0, 126);
    assert(app.view().history_index == 2);

    button(app, SurfaceButton::Erase);
    control(app, SurfaceControl::Wheel, 1);
    control(app, SurfaceControl::Wheel, -1);
    assert(app.view().history_index == 2);
    control(app, SurfaceControl::K2, 0, 126);
    assert(app.view().history_index == 3);
}

static void power_menu_actions_and_mock_systemctl() {
    Scratch scratch;
    auto program = std::filesystem::absolute(scratch.folder / "systemctl");
    auto calls = program.string() + ".calls";
    std::ofstream(program) << R"(#!/bin/sh
printf '%s\n' "$*" >> "$0.calls"
if [ -e "$0.refuse" ]; then exit 9; fi
if [ -e "$0.hang" ]; then exec sleep 30; fi
if [ "$1" = is-system-running ]; then
    if [ -e "$0.never" ] || [ ! -e "$0.asked" ]; then
        : > "$0.asked"
        echo running
    else
        echo stopping
        exit 1
    fi
fi
)";
    std::filesystem::permissions(program, std::filesystem::perms::owner_all);

    Session session;
    CalculatorApp app;
    app.attach(session);
    app.power_pressed();
    assert(app.view().page == CalculatorPage::Power);
    control(app, SurfaceControl::Wheel, 2);
    pad(app, 11);
    assert(app.view().page == CalculatorPage::Main && !app.finished() && app.view().history_count == 0);
    app.power_pressed();
    button(app, SurfaceButton::TopLeft);
    assert(app.view().page == CalculatorPage::Main);
    app.power_pressed();
    button(app, SurfaceButton::WheelPush);
    assert(app.finished() && app.exit_action() == CalculatorExit::Exit);
    assert(finish_calculator_session(0, app.exit_action(), program.c_str()) == 0);
    assert(!std::filesystem::exists(calls));

    Session other_session;
    CalculatorApp other;
    other.attach(other_session);
    other.power_pressed();
    control(other, SurfaceControl::Wheel, 1);
    button(other, SurfaceButton::WheelPush);
    assert(other.finished() && other.exit_action() == CalculatorExit::TurnOff);
    assert(!std::filesystem::exists(calls));
    assert(finish_calculator_session(0, other.exit_action(), program.c_str()) == 0);
    std::ifstream file(calls);
    std::string args{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    assert(args == "--no-block poweroff\nis-system-running\nis-system-running\n");

    std::ofstream(program.string() + ".never").put('1');
    const auto deadline_test = std::chrono::steady_clock::now();
    assert(finish_calculator_session(0, other.exit_action(), program.c_str()) == 0);
    assert(std::chrono::steady_clock::now() - deadline_test < std::chrono::seconds(7));
    std::ofstream(program.string() + ".refuse").put('1');
    assert(finish_calculator_session(0, other.exit_action(), program.c_str()) == 0);
    std::filesystem::remove(program.string() + ".refuse");
    std::ofstream(program.string() + ".hang").put('1');
    const auto hang_test = std::chrono::steady_clock::now();
    assert(finish_calculator_session(0, other.exit_action(), program.c_str()) == 0);
    assert(std::chrono::steady_clock::now() - hang_test < std::chrono::seconds(7));
}

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--settings-path") == 0)
        return calculator_settings_path() == argv[2] ? 0 : 1;
    if (argc == 3 && std::strcmp(argv[1], "--golden-edge") == 0) {
        golden_edge_screens(argv[2]);
        return 0;
    }
    const std::pair<const char*, void (*)()> regressions[] = {
        {"undo_window", undo_does_not_replay_a_truncated_log},
        {"undo_memory_tape", undo_preserves_memory_and_tape},
        {"history_limits", tape_and_replay_limits},
        {"recall_scientific", recall_preserves_tape_and_scientific_value},
        {"digit_cap", digit_limit_is_owned_by_engine},
        {"shift_atomic", shift_is_atomic},
        {"button_lights", lights_request_only_supported_buttons},
        {"shift_prompt", shift_release_survives_a_remote_prompt},
        {"click_continuity", click_does_not_repeat_its_waveform_at_block_boundary},
        {"main_volume_click", main_volume_scales_the_click},
        {"drum_machine_eggs", drum_machine_easter_eggs},
        {"sampler_popups", sampler_button_popups},
        {"scientific_maths", scientific_mode_maths},
        {"scientific_angle_undo", scientific_angle_and_undo},
        {"pad_bank_scientific", pad_bank_switches_to_scientific},
        {"graph_formulas", graph_formulas},
        {"second_layer_answer", second_layer_and_answer},
        {"graph_shift_hidden_state", graph_shift_ignores_hidden_calculator_state},
        {"sampler_popups_cycle", sampler_button_popups_cycle},
        {"speaker_reconcile", speaker_reconcile_policy},
        {"fixed_decimals", fixed_decimals_preserve_grouping_and_scientific_notation},
        {"engine_errors", engine_error_messages_and_recovery},
        {"empty_memory", empty_memory_recall},
        {"keys_in_engine_modes", keys_are_safe_across_engine_modes},
        {"erase_after_equals", erase_after_equals_clears_result_like_ce},
        {"pad_layouts_and_shift_labels", both_pad_layouts_and_shift_labels},
        {"settings_persistence", settings_edit_and_round_trip},
        {"settings_knobs", settings_knobs_set_each_row},
        {"settings_malformed", malformed_settings_use_defaults},
        {"settings_write_failures", failed_settings_writes_preserve_saved_file},
        {"settings_card_marker", settings_card_marker},
        {"all_pad_input", exhaustive_pad_input},
        {"all_button_wheel_input", exhaustive_buttons_and_wheel},
        {"startup_splash", startup_splash_dismisses_without_input},
        {"error_keys_start_fresh", error_keys_start_fresh_and_preserve_memory},
        {"history_selection", history_selection_reuses_or_closes},
        {"history_knob", history_knob_maps_bands},
        {"power_menu_systemctl", power_menu_actions_and_mock_systemctl},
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
