// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#include "calculator/calculator_app.h"
#include "runtime/screen.h"
#include "surface/led_colours.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
constexpr double full_scale = 2147483647.0;

// Pad index 0..15 → calculator key (unshifted).
Calculator::Key pad_key(unsigned pad) {
    static constexpr Calculator::Key keys[16] = {
        Calculator::Key::D1, Calculator::Key::D2, Calculator::Key::D3, Calculator::Key::D4,
        Calculator::Key::D5, Calculator::Key::D6, Calculator::Key::D7, Calculator::Key::D8,
        Calculator::Key::D9, Calculator::Key::D0, Calculator::Key::Dot, Calculator::Key::Equals,
        Calculator::Key::Add, Calculator::Key::Sub, Calculator::Key::Mul, Calculator::Key::Div,
    };
    return keys[pad & 15];
}

Calculator::Key shift_pad_key(unsigned pad) {
    // Shift − = ±, Shift ÷ = %, Shift × = √, Shift 0 = 00.
    switch (pad) {
    case 13: return Calculator::Key::Sign;       // − pad
    case 15: return Calculator::Key::Percent;    // ÷ pad
    case 14: return Calculator::Key::Sqrt;       // × pad
    case 9:  return Calculator::Key::DoubleZero; // 0 pad
    default: return pad_key(pad);
    }
}

CalculatorView snapshot(const Calculator& calc) {
    CalculatorView view;
    std::snprintf(view.result, sizeof view.result, "%s", calc.result());
    std::snprintf(view.expression, sizeof view.expression, "%s", calc.expression());
    view.has_memory = calc.has_memory();
    view.viewing_tape = calc.viewing_tape();
    view.tape_index = calc.tape_index();
    view.tape_count = calc.tape_count();
    view.decimals = calc.decimals();
    view.error = calc.error();
    return view;
}
} // namespace

void CalculatorApp::click() {
    clicks.fetch_add(1, std::memory_order_relaxed);
}

void CalculatorApp::render(const AudioBlock&, AudioBlock& output) {
    constexpr unsigned duration = (audio_rate * 12 + 999) / 1000;
    constexpr double phase_step = 2.0 * 3.141592653589793 * 1800.0 / audio_rate;
    if (clicks.exchange(0, std::memory_order_relaxed)) click_remaining = duration;
    for (unsigned frame = 0; frame < audio_frames; ++frame) {
        float sample = 0;
        if (click_remaining) {
            const unsigned age = duration - click_remaining;
            const float noise = float((age * 1103515245u + 12345u) & 0xffffu) / 32768.0f - 1.0f;
            const float envelope = float(click_remaining) / duration;
            sample = (0.6f * noise + 0.4f * float(std::sin(phase_step * age))) * envelope * envelope * 0.15f;
            --click_remaining;
        }
        output[2 * frame] = output[2 * frame + 1] = int32_t(std::clamp(sample, -0.9f, 0.9f) * full_scale);
    }
}

void CalculatorApp::handle_pad(unsigned pad, bool down) {
    if (!down) return;
    Calculator::Key key = shift_held.load(std::memory_order_relaxed) ? shift_pad_key(pad) : pad_key(pad);
    {
        std::lock_guard<std::mutex> hold(calc_lock);
        calc.press(key);
    }
    click();
}

void CalculatorApp::handle_button(SurfaceButton button, bool pressed) {
    if (button == SurfaceButton::Shift) {
        shift_held.store(pressed, std::memory_order_relaxed);
        return;
    }
    if (!pressed) return;

    Calculator::Key key {};
    bool known = true;
    switch (button) {
    case SurfaceButton::Erase:
        key = shift_held.load(std::memory_order_relaxed) ? Calculator::Key::AllClear : Calculator::Key::Backspace;
        break;
    case SurfaceButton::NoteRepeat:
        key = Calculator::Key::Equals;
        break;
    case SurfaceButton::Minus:
        key = Calculator::Key::Undo;
        break;
    case SurfaceButton::Plus:
        key = Calculator::Key::Redo;
        break;
    case SurfaceButton::TopLeft:
        key = Calculator::Key::MemPlus;
        break;
    case SurfaceButton::TopMiddle:
        key = Calculator::Key::MemMinus;
        break;
    case SurfaceButton::TopRight:
        key = shift_held.load(std::memory_order_relaxed) ? Calculator::Key::MemClear : Calculator::Key::MemRecall;
        break;
    default:
        known = false;
        break;
    }
    if (!known) return;
    {
        std::lock_guard<std::mutex> hold(calc_lock);
        calc.press(key);
    }
    click();
}

void CalculatorApp::handle_control(const SurfaceInput& input) {
    if (is_control(input, SurfaceControl::Wheel) && input.delta != 0) {
        std::lock_guard<std::mutex> hold(calc_lock);
        calc.scroll_tape(input.delta);
        click();
        return;
    }
    if (is_control(input, SurfaceControl::K1)) {
        // Map absolute CC 0..127 across FLOAT + 0..6 (8 steps).
        int step = int(input.value) * 8 / 128;
        if (step > 7) step = 7;
        int mode = step == 0 ? -1 : step - 1;
        std::lock_guard<std::mutex> hold(calc_lock);
        calc.set_decimals(mode);
    }
}

void CalculatorApp::surface(const SurfaceEvent& event) {
    const auto& input = event.input;
    // Keep Shift's physical state current even if a prompt consumes other keys.
    if (is_button(input, SurfaceButton::Shift)) {
        handle_button(SurfaceButton::Shift, input.pressed);
        return;
    }
    if (session().prompting.load()) return;
    if (input.kind == SurfaceInput::Kind::Button)
        handle_button(SurfaceButton(input.index), input.pressed);
    else if (input.kind == SurfaceInput::Kind::Control)
        handle_control(input);
    if (event.pad >= 0) {
        unsigned kind = event.midi.status & 0xf0;
        bool down = kind == 0x90 && event.midi.value != 0;
        if (down || kind == 0x80 || kind == 0x90)
            handle_pad(unsigned(event.pad), down);
    }
}

void CalculatorApp::lights(SurfaceLights& lights, Clock::time_point) {
    uint32_t held = session().held.load();
    const bool shifted = shift_held.load(std::memory_order_relaxed);
    auto digit = led_colour::white(0.28f);
    auto digit_held = led_colour::white(0.85f);
    auto amber = led_colour::rgb(1.0f, 0.55f, 0.08f, 0.55f);
    auto amber_held = led_colour::rgb(1.0f, 0.55f, 0.08f, 1.0f);
    auto orange = led_colour::rgb(1.0f, 0.35f, 0.05f, 0.7f);
    auto orange_held = led_colour::rgb(1.0f, 0.35f, 0.05f, 1.0f);
    auto shift_hi = led_colour::rgb(0.3f, 0.85f, 1.0f, 0.7f);
    auto shift_held_hi = led_colour::rgb(0.3f, 0.85f, 1.0f, 1.0f);

    for (unsigned pad = 0; pad < 16; ++pad) {
        bool down = (held & (1u << pad)) != 0;
        Rgb colour {};
        if (pad <= 10) {
            // Digits 1-9, 0, '.'
            colour = down ? digit_held : digit;
            if (shifted && pad == 9) colour = down ? shift_held_hi : shift_hi; // 00
        } else if (pad == 11) {
            colour = down ? orange_held : orange; // =
        } else {
            colour = down ? amber_held : amber; // ops
            if (shifted && (pad == 13 || pad == 14 || pad == 15)) colour = down ? shift_held_hi : shift_hi;
        }
        lights.pad(pad, colour);
    }

    lights.button(SurfaceButton::Erase, ButtonLight::Dim);
    lights.button(SurfaceButton::NoteRepeat, ButtonLight::Dim);
}

void CalculatorApp::draw(juce::Graphics& g) {
    if (!font) font = load_typeface();
    CalculatorView view;
    {
        std::lock_guard<std::mutex> hold(calc_lock);
        view = snapshot(calc);
    }
    draw_calculator_page(g, font, view);
}
