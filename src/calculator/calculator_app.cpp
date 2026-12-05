// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#include "calculator/calculator_app.h"
#include "drivers/mixer.h"
#include "drivers/power_button.h"
#include "surface/led_colours.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <utility>

extern "C" {
extern const unsigned char calculator_splash_start[];
extern const unsigned char calculator_splash_end[];
}

namespace {
using K = Calculator::Key;
constexpr double full_scale = 2147483647.0;

juce::Image load_splash() {
    const auto size = reinterpret_cast<uintptr_t>(calculator_splash_end)
                    - reinterpret_cast<uintptr_t>(calculator_splash_start);
    return juce::ImageFileFormat::loadFrom(calculator_splash_start, size);
}

std::optional<K> button_key(SurfaceButton button, bool shifted) {
    switch (button) {
    case SurfaceButton::Erase: return shifted ? K::AllClear : K::Backspace;
    case SurfaceButton::NoteRepeat: return K::Equals;
    case SurfaceButton::Minus: return K::Undo;
    case SurfaceButton::Plus: return K::Redo;
    case SurfaceButton::TopLeft: return K::MemPlus;
    case SurfaceButton::TopMiddle: return K::MemMinus;
    case SurfaceButton::TopRight: return shifted ? K::MemClear : K::MemRecall;
    default: return std::nullopt;
    }
}

bool sampler_popup_copy(SurfaceButton button, std::string& title, std::string& body) {
    switch (button) {
    case SurfaceButton::Chop:
        title = "Chop"; body = "To chop a number, press ÷."; return true;
    case SurfaceButton::Mute:
        title = "Mute"; body = "Muting maths is not supported."; return true;
    case SurfaceButton::Loop:
        title = "Loop"; body = "Loop off. Arithmetic must terminate."; return true;
    case SurfaceButton::SixteenLevels:
        title = "16 Levels"; body = "Only one level: correct."; return true;
    case SurfaceButton::Play:
        title = "Play"; body = "Nothing to play. Press = instead."; return true;
    case SurfaceButton::Stop:
        title = "Stop"; body = "Already stopped."; return true;
    case SurfaceButton::SampleRecord:
        title = "Sample Record"; body = "Recording off. Your sums stay private."; return true;
    case SurfaceButton::SeqRecord:
        title = "Seq Record"; body = "Sequence recorded. See History."; return true;
    case SurfaceButton::Seq:
        title = "SEQ"; body = "Sequence of operations: left to right."; return true;
    case SurfaceButton::Sample:
        title = "Sample"; body = "Sample size: 1."; return true;
    case SurfaceButton::SampleSelect:
        title = "Sample Select"; body = "Selected: the answer."; return true;
    case SurfaceButton::PadFx:
        title = "Pad FX"; body = "No effects. Results are dry."; return true;
    case SurfaceButton::KnobFx:
        title = "Knob FX"; body = "Knob FX: K1 sets decimals."; return true;
    case SurfaceButton::TapTempo:
        title = "Tap Tempo"; body = "Tempo has no effect on arithmetic."; return true;
    default:
        return false;
    }
}
} // namespace

CalculatorApp::CalculatorApp(std::filesystem::path settings_path, bool startup_splash)
    : settings_file(std::move(settings_path)), settings(load_calculator_settings(settings_file)),
      splash_image(startup_splash ? load_splash() : juce::Image {}) {
    if (splash_image.isValid()) splash_until = Clock::time_point::max();
}

void CalculatorApp::click() {
    if (settings.click) clicks.fetch_add(1, std::memory_order_release);
}

void CalculatorApp::maybe_drum_egg() {
    if (!settings.click) return;
    const unsigned which = calc.current_value_equals(808) ? 1
                         : calc.current_value_equals(909) ? 2
                         : calc.current_value_equals(303) ? 3 : 0;
    if (which) egg.store(which, std::memory_order_release);
}

void CalculatorApp::render(const AudioBlock&, AudioBlock& output) {
    constexpr unsigned duration = (audio_rate * 12 + 999) / 1000;
    constexpr double phase_step = 2.0 * 3.141592653589793 * 1800.0 / audio_rate;
    constexpr float tau = 6.283185307179586f;
    if (clicks.exchange(0, std::memory_order_acquire)) click_remaining = duration;
    if (const unsigned req = egg.exchange(0, std::memory_order_acquire)) {
        egg_kind = req;
        egg_duration = egg_kind == 1 ? (audio_rate * 400 + 999) / 1000
                     : egg_kind == 2 ? (audio_rate * 80 + 999) / 1000
                                     : (audio_rate * 250 + 999) / 1000;
        egg_remaining = egg_duration;
        egg_phase = egg_filt = egg_filt2 = 0;
    }
    const float level = gain.load(std::memory_order_relaxed);
    for (unsigned frame = 0; frame < audio_frames; ++frame) {
        float sample = 0;
        if (click_remaining) {
            const unsigned age = duration - click_remaining;
            const float noise = float((age * 1103515245u + 12345u) & 0xffffu) / 32768.0f - 1.0f;
            const float envelope = float(click_remaining) / duration;
            sample = (0.6f * noise + 0.4f * float(std::sin(phase_step * age))) * envelope * envelope * 0.15f;
            --click_remaining;
        }
        if (egg_remaining) {
            const unsigned age = egg_duration - egg_remaining;
            const float tn = float(age) / float(egg_duration);
            float tone = 0;
            if (egg_kind == 1) {
                egg_phase += (150.0f - 100.0f * tn) / float(audio_rate);
                if (egg_phase >= 1.0f) egg_phase -= 1.0f;
                tone = std::sin(tau * egg_phase) * std::exp(-tn * 4.5f) * 0.45f;
            } else if (egg_kind == 2) {
                const float noise = float((age * 1103515245u + 12345u) & 0xffffu) / 32768.0f - 1.0f;
                egg_filt += 0.35f * (noise - egg_filt);
                tone = (noise - egg_filt) * std::exp(-tn * 18.0f) * 0.35f;
            } else {
                egg_phase += (110.0f + 40.0f * (1.0f - tn)) / float(audio_rate);
                if (egg_phase >= 1.0f) egg_phase -= 1.0f;
                const float saw = egg_phase * 2.0f - 1.0f;
                const float cutoff = 0.08f + 0.55f * std::exp(-tn * 10.0f);
                egg_filt += cutoff * (saw - egg_filt + 0.85f * (egg_filt - egg_filt2));
                egg_filt2 += cutoff * (egg_filt - egg_filt2);
                tone = egg_filt2 * std::exp(-tn * 3.5f) * 0.3f;
            }
            sample += tone;
            --egg_remaining;
        }
        sample *= level;
        output[2 * frame] = output[2 * frame + 1] = int32_t(std::clamp(sample, -0.9f, 0.9f) * full_scale);
    }
}

// Input handlers run with calc_lock held.
void CalculatorApp::handle_pad(unsigned pad) {
    const auto key = calculator_pad_key(settings.layout, pad);
    if (menu == CalculatorPage::Power) {
        if (key == K::Equals) choose_power(power_row);
        return;
    }
    if (menu != CalculatorPage::Main || finished()) return;
    const auto mode = pad_mode();
    const auto pressed = shift_held.load(std::memory_order_relaxed)
        ? shifted_pad_key(settings.layout, pad, mode) : mode_pad_key(settings.layout, pad, mode);
    if (graphing) {
        graph.press(pressed);
        click();
        return;
    }
    calc.press(pressed);
    click();
    if (pressed == K::Equals) maybe_drum_egg();
}

void CalculatorApp::change_setting(int value, bool absolute, int row) {
    if (row < 0) row = settings_row;
    settings_row = row; // A knob selects its row, so the row highlight and the footer bracket agree.
    const int values = row == 2 ? 3 : 2;
    const int old = row == 0 ? int(settings.layout)
                  : row == 1 ? int(settings.click) : int(settings.brightness);
    const int next = absolute ? std::clamp(value, 0, 127) * values / 128 : (old + value + values) % values;
    if (absolute) {
        if (settings_knob_bands[row] == next) return;
        settings_knob_bands[row] = next;
    }
    if (next == old) return;
    if (row == 0) settings.layout = PadLayout(next);
    else if (row == 1) settings.click = next != 0;
    else settings.brightness = CalculatorSettings::Brightness(next);
    settings_dirty = true;
    click();
}

void CalculatorApp::choose_power(int row) {
    if (row == 2) {
        menu = before_power;
        if (menu == CalculatorPage::Settings) settings_knob_bands.fill(-1);
    } else {
        exit_.store(row == 0 ? CalculatorExit::Exit : CalculatorExit::TurnOff, std::memory_order_relaxed);
    }
}

void CalculatorApp::handle_button(SurfaceButton button) {
    if (menu == CalculatorPage::Power) {
        if (button == SurfaceButton::TopLeft) choose_power(2);
        else if (button == SurfaceButton::WheelPush || button == SurfaceButton::NoteRepeat) choose_power(power_row);
        else if (button == SurfaceButton::Minus || button == SurfaceButton::Plus)
            power_row = std::clamp(power_row + (button == SurfaceButton::Minus ? -1 : 1), 0, 2);
        return;
    }
    if (menu == CalculatorPage::Settings) {
        if (button == SurfaceButton::TopLeft) menu = CalculatorPage::Main;
        else if (button == SurfaceButton::Minus || button == SurfaceButton::Plus || button == SurfaceButton::WheelPush)
            change_setting(button == SurfaceButton::Minus ? -1 : 1, false);
        return;
    }
    if (button == SurfaceButton::PadBank) {
        // Like switching pad banks on an MPC: A Standard, B Scientific, C Graph, then A again.
        if (graphing) {
            graphing = false;
            calc.set_scientific(false);
        } else if (calc.scientific()) {
            graphing = true;
        } else {
            calc.set_scientific(true);
        }
        click();
        return;
    }
    if (graphing) {
        const bool shifted = shift_held.load(std::memory_order_relaxed);
        if (shifted && button == SurfaceButton::TopLeft) {
            menu = CalculatorPage::Settings;
            settings_row = 0;
            settings_knob_bands.fill(-1);
        } else if (button == SurfaceButton::Erase || button == SurfaceButton::TopRight) {
            graph.press(shifted || button == SurfaceButton::TopRight ? K::AllClear : K::Backspace);
            click();
        } else if (button == SurfaceButton::TopLeft || button == SurfaceButton::WheelPush) {
            trace_column = trace_column < 0 && button == SurfaceButton::TopLeft ? graph_columns / 2 : -1;
            click();
        } else if (button == SurfaceButton::TopMiddle) {
            graph_window = {};
            graph_knobs.fill(64);
            click();
        }
        return;
    }

    if (calc.viewing_tape()) {
        if (button == SurfaceButton::WheelPush || button == SurfaceButton::NoteRepeat) {
            calc.press(K::Equals);
            click();
            maybe_drum_egg();
        } else {
            calc.close_tape();
            click();
        }
        return;
    }
    const bool shifted = shift_held.load(std::memory_order_relaxed);
    if (shifted && button == SurfaceButton::TopLeft && !calc.error()) {
        menu = CalculatorPage::Settings;
        settings_row = 0;
        settings_knob_bands.fill(-1);
        return;
    }
    if (auto key = button_key(button, shifted)) {
        calc.press(*key);
        click();
        if (*key == K::Equals) maybe_drum_egg();
    } else if (calc.error()) {
        calc.press(K::Backspace);
        click();
    }
}

void CalculatorApp::handle_control(const SurfaceInput& input) {
    if (graphing && menu == CalculatorPage::Main) {
        // Wheel traces along the curve; K1 zooms, K2 and K3 pan. Knobs are absolute (0–127).
        const double centre = (int(input.value) - 64) / 32.0;
        if (is_control(input, SurfaceControl::Wheel) && input.delta)
            trace_column = trace_column < 0 ? graph_columns / 2
                         : std::clamp(trace_column + 2 * input.delta, 0, graph_columns - 1);
        else if (const int knob = is_control(input, SurfaceControl::K1) ? 0 : is_control(input, SurfaceControl::K2) ? 1
                                : is_control(input, SurfaceControl::K3) ? 2 : -1; knob >= 0) {
            graph_knob = knob;
            graph_knobs[size_t(knob)] = input.value;
            if (knob == 0) graph_window.half_x = 10 * std::pow(2.0, (int(input.value) - 64) / 21.0);
            else if (knob == 1) graph_window.x_center = centre * graph_window.half_x;
            else graph_window.y_center = centre * graph_window.half_x * graph_rows / graph_columns;
        }
        return;
    }
    if (is_control(input, SurfaceControl::Wheel) && input.delta) {
        const int delta = std::clamp(input.delta, -2, 2);
        if (menu == CalculatorPage::Power) power_row = std::clamp(power_row + delta, 0, 2);
        else if (menu == CalculatorPage::Settings) settings_row = std::clamp(settings_row + delta, 0, 2);
        else {
            if (!calc.viewing_tape()) history_knob_band = -1;
            calc.scroll_tape(input.delta);
        }
    } else if (is_control(input, SurfaceControl::K1)) {
        if (menu == CalculatorPage::Settings) change_setting(input.value, true, 0);
        else if (menu == CalculatorPage::Main) calc.set_decimals(int(input.value) * 8 / 128 - 1);
    } else if (is_control(input, SurfaceControl::K2)) {
        if (menu == CalculatorPage::Settings) change_setting(input.value, true, 1);
        else if (menu == CalculatorPage::Main) {
            const int count = calc.tape_count();
            if (!count) return;
            const int band = int(input.value) * count / 128;
            if (calc.viewing_tape() && count == history_knob_count && band == history_knob_band) return;
            history_knob_count = count;
            history_knob_band = band;
            calc.seek_tape(band);
        }
    } else if (is_control(input, SurfaceControl::K3)) {
        if (menu == CalculatorPage::Settings) change_setting(input.value, true, 2);
    }
}

bool CalculatorApp::consume_splash_input(bool pressed) {
    if (Clock::now() >= splash_until) return false;
    if (pressed) splash_until = Clock::time_point::min();
    return true;
}

void CalculatorApp::dismiss_popup() {
    popup_until = Clock::time_point::min();
    popup_title.clear();
    popup_body.clear();
}

bool CalculatorApp::show_sampler_popup(SurfaceButton button) {
    if (menu != CalculatorPage::Main || calc.viewing_tape() || calc.error()) return false;
    std::string title, body;
    if (!sampler_popup_copy(button, title, body)) return false;
    popup_title = std::move(title);
    popup_body = std::move(body);
    popup_until = Clock::now() + std::chrono::milliseconds(2000);
    return true;
}

void CalculatorApp::surface(const SurfaceEvent& event) {
    const auto& input = event.input;
    if (is_control(input, SurfaceControl::MainVolume)) {
        gain.store(main_volume_gain(input.value), std::memory_order_release);
        return;
    }
    const bool button_pressed = input.kind == SurfaceInput::Kind::Button && input.pressed;
    const bool pad_pressed = event.pad >= 0 && event.pad < 16 && (event.midi.status & 0xf0) == 0x90 && event.midi.value;
    const bool prompting = session().prompting.load();
    std::lock_guard<std::mutex> hold(calc_lock);
    if (!prompting && consume_splash_input(button_pressed || pad_pressed)) return;
    if (is_button(input, SurfaceButton::Shift)) {
        shift_held.store(input.pressed, std::memory_order_relaxed);
        if (!prompting) {
            dismiss_popup();
            if (input.pressed && menu == CalculatorPage::Main) {
                if (calc.viewing_tape()) calc.close_tape();
                else if (calc.error()) calc.press(K::Backspace);
            }
        }
        return;
    }
    if (prompting || finished()) return;
    if (button_pressed) {
        if (show_sampler_popup(SurfaceButton(input.index))) return;
        dismiss_popup();
        handle_button(SurfaceButton(input.index));
    } else if (input.kind == SurfaceInput::Kind::Control) {
        dismiss_popup();
        handle_control(input);
    } else if (pad_pressed) {
        dismiss_popup();
        handle_pad(unsigned(event.pad));
    }
}

void CalculatorApp::power_pressed() {
    std::lock_guard<std::mutex> hold(calc_lock);
    if (finished() || consume_splash_input(true)) return;
    dismiss_popup();
    if (menu == CalculatorPage::Power) {
        choose_power(2);
        return;
    }
    before_power = menu;
    menu = CalculatorPage::Power;
    power_row = 0;
}

CalculatorSpeakerAction calculator_speaker_reconcile(
    CalculatorSpeakerSnap state, int headphones, int line_out,
    std::chrono::steady_clock::time_point now, std::optional<int> actual) {
    const bool jacks_changed = headphones != state.headphones || line_out != state.line_out;
    state.headphones = headphones;
    state.line_out = line_out;

    bool known = false;
    if (headphones == 1 || line_out == 1) {
        state.desired = false;
        known = true;
    } else if (headphones == 0 && line_out == 0) {
        state.desired = true;
        known = true;
    }
    if (!known) return {false, false, false, state};

    if (actual.has_value()) {
        if (*actual < 0) return {false, false, false, state};
        if (*actual == int(state.desired)) return {false, false, false, state};
        return {false, true, state.desired, state};
    }

    if (jacks_changed) {
        state.last_check = now; // throttle; write does not need a readback
        return {false, true, state.desired, state};
    }

    if (now - state.last_check < std::chrono::seconds(1)) return {false, false, false, state};

    state.last_check = now; // record the attempt even if the later read fails
    return {true, false, false, state};
}

void CalculatorApp::reconcile_speaker(Hardware& hardware) {
    const auto now = Clock::now();
    const int hp = session().plugged(Jack::Headphones);
    const int lo = session().plugged(Jack::LineOut);
    auto action = calculator_speaker_reconcile(speaker_, hp, lo, now, std::nullopt);
    speaker_ = action.state;
    if (action.write) hardware.mixer.speaker(action.value);
    if (!action.attempt_read) return;
    action = calculator_speaker_reconcile(speaker_, hp, lo, now, hardware.mixer.switch_value(speaker_switch));
    speaker_ = action.state;
    if (action.write) hardware.mixer.speaker(action.value);
}

void CalculatorApp::service(Hardware& hardware) {
    const auto presses = hardware.power.presses();
    if (presses != power_presses) {
        power_presses = presses;
        power_pressed();
    }
    reconcile_speaker(hardware);
    flush_settings();
}

void CalculatorApp::flush_settings() {
    CalculatorSettings pending;
    {
        std::lock_guard<std::mutex> hold(calc_lock);
        if (!settings_dirty) return;
        pending = settings;
        settings_dirty = false;
    }
    save_calculator_settings(settings_file, pending);
}

void CalculatorApp::lights(SurfaceLights& lights, Clock::time_point) {
    CalculatorSettings current;
    PadMode mode;
    {
        std::lock_guard<std::mutex> hold(calc_lock);
        current = settings;
        mode = pad_mode();
    }
    const auto held = session().held.load();
    const auto shifted = shift_held.load(std::memory_order_relaxed);
    const float scale[] = {0.45f, 0.72f, 1.0f};
    for (unsigned pad = 0; pad < 16; ++pad) {
        const auto key = mode_pad_key(current.layout, pad, mode);
        const bool down = (held & (1u << pad)) != 0;
        const float level = scale[int(current.brightness)] * (down ? 1.0f : 0.50f);
        const auto colour = shifted && shifted_pad_key(current.layout, pad, mode) != key
                              ? led_colour::rgb(0.3f, 0.85f, 1.0f, level)
                          : key == K::Equals || key == K::VariableX ? led_colour::rgb(1.0f, 0.35f, 0.05f, level)
                          : key >= K::Add ? led_colour::rgb(1.0f, 0.55f, 0.08f, level)
                          : led_colour::white(level);
        lights.pad(pad, colour);
    }
    lights.button(SurfaceButton::PadBank, mode != PadMode::Standard ? ButtonLight::Bright : ButtonLight::Off);
    for (unsigned bank = 0; bank < 3; ++bank) lights.bank(bank, unsigned(mode) == bank); // A Standard, B Scientific, C Graph
    lights.button(SurfaceButton::Erase, ButtonLight::Dim);
    lights.button(SurfaceButton::NoteRepeat, ButtonLight::Dim);
}

PadMode CalculatorApp::pad_mode() const {
    return graphing ? PadMode::Graph : calc.scientific() ? PadMode::Scientific : PadMode::Standard;
}

void fill_graph_view(CalculatorView& view, const Graph& graph, const GraphWindow& window, int trace_column) {
    view.graph_formula = graph.formula();
    view.graph_valid = graph.valid();
    view.graph_window = window;
    view.graph_y = graph.sample(window, graph_columns);
    view.trace_column = trace_column;
    if (trace_column < 0) return;
    const double x = window.x_center - window.half_x + 2 * window.half_x * trace_column / (graph_columns - 1);
    const double y = graph.at(x);
    char text[64];
    if (std::isfinite(y)) std::snprintf(text, sizeof text, "x=%.4g  y=%.4g", x, y);
    else std::snprintf(text, sizeof text, "x=%.4g  y undefined", x);
    view.trace_text = text;
}

CalculatorView CalculatorApp::view() {
    std::lock_guard<std::mutex> hold(calc_lock);
    CalculatorView view;
    view.page = menu;
    if (menu == CalculatorPage::Main) {
        if (calc.viewing_tape()) view.page = CalculatorPage::History;
        else if (calc.error()) view.page = CalculatorPage::Error;
        else if (shift_held.load(std::memory_order_relaxed)) view.page = CalculatorPage::Shift;
        if (graphing && view.page != CalculatorPage::Shift) view.page = CalculatorPage::Graph;
    }
    view.mode = pad_mode();
    if (graphing) fill_graph_view(view, graph, graph_window, trace_column);
    view.graph_knobs = graph_knobs;
    view.graph_knob = graph_knob;
    view.result = calc.result();
    view.expression = calc.expression();
    view.saved = calc.saved_number();
    view.error = calc.error_message();
    view.settings = settings;
    view.settings_row = settings_row;
    view.power_row = power_row;
    view.decimals = calc.decimals();
    view.scientific = calc.scientific();
    view.radians = calc.radians();
    view.history_index = calc.tape_index();
    view.history_count = calc.tape_count();
    view.history_first = std::clamp(view.history_index - 2, 0, std::max(0, view.history_count - 4));
    if (view.page == CalculatorPage::History) {
        for (int row = 0; row < 4 && row + view.history_first < view.history_count; ++row) {
            const int index = row + view.history_first;
            view.history[row] = {calc.tape_expression_at(index), calc.tape_at(index)};
        }
    }
    if (Clock::now() < popup_until) {
        view.popup_title = popup_title;
        view.popup_body = popup_body;
    }
    return view;
}

void CalculatorApp::draw(juce::Graphics& g) {
    bool show_splash;
    {
        std::lock_guard<std::mutex> hold(calc_lock);
        const auto now = Clock::now();
        if (splash_until == Clock::time_point::max()) splash_until = now + std::chrono::milliseconds(1500);
        show_splash = now < splash_until;
    }
    if (show_splash) {
        g.drawImageAt(splash_image, 0, 0);
        return;
    }
    if (!font) font = calculator_typeface();
    draw_calculator_page(g, font, view());
}
