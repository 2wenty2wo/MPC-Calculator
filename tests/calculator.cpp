// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
// Acceptance tests for the CalcManager-backed calculator adapter.
#include "calculator/calculator.h"
#include "calculator/calculator_app.h"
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
#include <string>

using Key = Calculator::Key;

// Inject card errors into the real settings writer without mounting a device
// or depending on whether the test process runs as root.
enum class SettingsFault { None, ReadOnly, Full, Interrupted, ShortWrite };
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
            const char* want = key == Key::D0 ? "00" : key == Key::Sub ? "± Sign"
                             : key == Key::Mul ? "√ Root" : "% Percent";
            assert(std::strcmp(calculator_key_label(shifted), want) == 0);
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
    control(app, SurfaceControl::Wheel, 1);
    control(app, SurfaceControl::K1, 0);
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

static void error_keys_start_fresh_and_preserve_memory() {
    Calculator c;
    tap(c, {Key::D5, Key::MemPlus, Key::AllClear, Key::D1, Key::Div, Key::D0, Key::Equals});
    assert(c.error() && std::string(c.error_message()) == "Cannot divide by 0");
    c.press(Key::D7);
    num(c, "7", "digit starts fresh after an error");
    tap(c, {Key::Div, Key::D0, Key::Equals, Key::Add});
    num(c, "0", "operator just clears an error");
    assert(std::string(c.expression()).empty() && std::string(c.saved_number()) == "5");
    tap(c, {Key::D1, Key::Sign, Key::Sqrt, Key::Undo});
    num(c, "-1", "undo backs out the failing operation");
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
    for (auto fault : {SettingsFault::ReadOnly, SettingsFault::Full, SettingsFault::ShortWrite}) {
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
        {"pad_layouts_and_shift_labels", both_pad_layouts_and_shift_labels},
        {"settings_persistence", settings_edit_and_round_trip},
        {"settings_malformed", malformed_settings_use_defaults},
        {"settings_write_failures", failed_settings_writes_preserve_saved_file},
        {"error_keys_start_fresh", error_keys_start_fresh_and_preserve_memory},
        {"history_selection", history_selection_reuses_or_closes},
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
