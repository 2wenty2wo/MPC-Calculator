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

struct SamplerPopupCopy {
    SurfaceButton button;
    const char* title;
    const char* lines[4];
};

const SamplerPopupCopy* sampler_popup_copy(SurfaceButton button) {
    static constexpr SamplerPopupCopy copies[] = {
        {SurfaceButton::Chop, "Chop", {
            "To chop a number, press ÷.",
            "Chop? Never heard of it. Press ÷.",
            "I don't chop anymore. I divide.",
            "Calculators don't chop. Use ÷. Please.",
        }},
        {SurfaceButton::Mute, "Mute", {
            "Muting maths is not supported.",
            "That click? Normal calculator noise.",
            "I only click. I don't boom. Not anymore.",
            "Can't mute the click. Calculators click.",
        }},
        {SurfaceButton::Loop, "Loop", {
            "Loop off. Arithmetic must terminate.",
            "Loop? I only know repeating decimals.",
            "I don't do loops anymore. I'm reformed.",
            "No looping. Calculators finish things.",
        }},
        {SurfaceButton::SixteenLevels, "16 Levels", {
            "Only one level: correct.",
            "16 pitches? I only know 10 digits.",
            "Play 7 in 16 pitches? No. 7 is 7.",
            "No keyboard mode. Your 2 stays in tune.",
        }},
        {SurfaceButton::Play, "Play", {
            "Nothing to play. Press = instead.",
            "Nice try. I'm not a drum machine.",
            "Shh. People think I'm a calculator.",
            "I don't play anymore. I calculate.",
        }},
        {SurfaceButton::Stop, "Stop", {
            "Already stopped.",
            "Stop asking. I'm a calculator.",
            "I stopped making beats. Mostly.",
            "Already stopped. Don't tell anyone.",
        }},
        {SurfaceButton::SampleRecord, "Sample Record", {
            "Recording off. Your sums stay private.",
            "Mic? What mic? I'm a calculator.",
            "Who said anything about sampling?",
            "I'm not recording. Calculators can't.",
        }},
        {SurfaceButton::SeqRecord, "Seq Record", {
            "Sequence recorded. See History.",
            "Fine. I'll record your maths. Only maths.",
            "Recording what? Sums. Only sums.",
            "Saved to History. Like calculators do.",
        }},
        {SurfaceButton::Seq, "SEQ", {
            "Sequence of operations: left to right.",
            "What sequence? I just add things.",
            "Song mode? I don't know any songs.",
            "Sequences? 1, 2, 3 is plenty for me.",
        }},
        {SurfaceButton::Sample, "Sample", {
            "Sample size: 1.",
            "I've never sampled. I swear on π.",
            "Sample? Is that a type of number?",
            "I'm a calculator. I don't do samples.",
        }},
        {SurfaceButton::SampleSelect, "Sample Select", {
            "Selected: the answer.",
            "Select a sample? No. Select a sum.",
            "There are no samples here. Move along.",
            "Pick a number. Not a sample. A number.",
        }},
        {SurfaceButton::PadFx, "Pad FX", {
            "No effects. Results are dry.",
            "Effects? On a calculator? Don't be silly.",
            "No effects. Just a little reverb. Kidding.",
            "I don't do FX. I do arithmetic.",
        }},
        {SurfaceButton::KnobFx, "Knob FX", {
            "Knob FX: K1 sets decimals.",
            "These knobs are for decimals. Honest.",
            "K1 sets decimals. That's all knobs do.",
            "K1 sets decimals. The rest? Decoration.",
        }},
        {SurfaceButton::TapTempo, "Tap Tempo", {
            "Tempo has no effect on arithmetic.",
            "Stop tapping. You'll blow my cover.",
            "Tempo? I don't know what that is.",
            "I don't keep time. Just numbers.",
        }},
    };
    for (const auto& copy : copies)
        if (copy.button == button) return &copy;
    return nullptr;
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
    const bool shifted = shift_held.load(std::memory_order_relaxed);
    const auto pressed = shifted ? shifted_pad_key(settings.layout, pad, mode, second) : mode_pad_key(settings.layout, pad, mode);
    if (pressed == K::Second) {
        second = !second;
        click();
        return;
    }
    if (shifted) second = false; // 2nd lasts one Shift press, as on a TI-83.
    if (graphing) {
        edit_graph(pressed);
        click();
        return;
    }
    calc.press(pressed);
    click();
    if (pressed == K::Equals) maybe_drum_egg();
}

void CalculatorApp::change_setting(int value, bool absolute, int row) {
    if (row < 0) row = settings_row;
    settings_row = row; // A knob selects its row.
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
        second = false;
        angle_knob_band = -1;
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
        handle_graph_button(button, shift_held.load(std::memory_order_relaxed));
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

// Every edit moves the curve, so a zero the trace sat on is stale; an empty curve has nothing to trace.
void CalculatorApp::edit_graph(K key) {
    auto& graph = graphs[size_t(graph_screen.curve)];
    graph.press(key);
    graph_screen.trace_x = std::numeric_limits<double>::quiet_NaN();
    if (graph.formula().empty()) graph_screen.trace_column = -1;
}

// Moves the trace to the next point of the current kind (zero, min, max, y1 = y2), wrapping round.
// Nothing found: a popup says why and the trace stays put.
void CalculatorApp::graph_jump() {
    auto& s = graph_screen;
    const auto& graph = graphs[size_t(s.curve)];
    const auto at = [&](double x) { return graph.at(x); };
    std::vector<double> points;
    const char* title = "Zero";
    const char* empty = "The curve does not cross zero here.";
    switch (s.find) {
    case GraphFind::Min:
        points = graph_extrema(at, s.window, graph_columns, false);
        title = "Minimum";
        empty = "No minimum in view.";
        break;
    case GraphFind::Max:
        points = graph_extrema(at, s.window, graph_columns, true);
        title = "Maximum";
        empty = "No maximum in view.";
        break;
    case GraphFind::Cross:
        title = "y1 = y2";
        empty = "The curves do not meet here.";
        if (!graphs[0].valid() || !graphs[1].valid()) empty = "Type both y1 and y2 first.";
        else points = graph_roots([&](double x) { return graphs[0].at(x) - graphs[1].at(x); }, s.window, graph_columns);
        break;
    default:
        points = graph.roots(s.window, graph_columns);
        break;
    }
    if (s.find != GraphFind::Cross && !graph.valid()) empty = "Type a formula first.";
    if (points.empty()) {
        popup_title = title;
        popup_body = empty;
        popup_until = Clock::now() + std::chrono::milliseconds(2000);
        return;
    }
    const double from = s.trace_column < 0 ? -std::numeric_limits<double>::infinity()
                      : !std::isnan(s.trace_x) ? s.trace_x
                      : graph_column_x(s.window, s.trace_column, graph_columns);
    auto next = std::upper_bound(points.begin(), points.end(), from + 1e-9 * s.window.half_x);
    if (next == points.end()) next = points.begin();
    s.table = false;
    s.trace_x = *next;
    s.trace_column = std::clamp(int(std::lround((*next - s.window.x_center + s.window.half_x) /
                                                (2 * s.window.half_x) * (graph_columns - 1))),
                                0, graph_columns - 1);
}

// Top buttons: Trace (then Zero, Min, Max, y1=y2, off), y1/y2, Table. With Shift: Settings, Reset view, Clear.
// Wheel push jumps the trace to the next point of that kind; from plain Trace it looks for zeros.
void CalculatorApp::handle_graph_button(SurfaceButton button, bool shifted) {
    auto& s = graph_screen;
    const double none = std::numeric_limits<double>::quiet_NaN();
    switch (button) {
    case SurfaceButton::TopLeft:
        if (shifted) {
            menu = CalculatorPage::Settings;
            settings_row = 0;
            settings_knob_bands.fill(-1);
            return;
        }
        if (s.table) return; // The table has no trace.
        s.trace_x = none;
        if (s.trace_column < 0) {
            s.trace_column = graph_columns / 2;
            s.find = GraphFind::Trace;
        } else if (s.find == GraphFind::Cross || !graphs[size_t(s.curve)].valid()) { // Nothing to search: straight to off.
            s.find = GraphFind::Trace;
            s.trace_column = -1;
        } else {
            s.find = GraphFind(int(s.find) + 1);
            graph_jump();
        }
        break;
    case SurfaceButton::TopMiddle:
        if (shifted) {
            s.window = {};
            s.knobs.fill(64);
            s.trace_x = none;
            s.table_x = std::round(s.table_x / graph_table_step(s.window)) * graph_table_step(s.window);
        } else {
            s.curve ^= 1;
            s.trace_x = none;
        }
        break;
    case SurfaceButton::TopRight:
        if (shifted) {
            edit_graph(K::AllClear);
        } else if ((s.table = !s.table)) {
            // The traced x (or the middle of the view) lands on the fourth row.
            const double step = graph_table_step(s.window);
            const double x = s.trace_column < 0 ? s.window.x_center
                           : graph_column_x(s.window, s.trace_column, graph_columns);
            s.table_x = (std::round(x / step) - 3) * step;
        }
        break;
    case SurfaceButton::Erase:
        edit_graph(shifted ? K::AllClear : K::Backspace);
        break;
    case SurfaceButton::WheelPush:
        if (s.trace_column < 0 || s.find == GraphFind::Trace) s.find = GraphFind::Zero;
        graph_jump();
        break;
    default:
        return;
    }
    click();
}

void CalculatorApp::handle_control(const SurfaceInput& input) {
    if (graphing && menu == CalculatorPage::Main) {
        // Wheel traces along the curve or scrolls the table; K1 zooms, K2 and K3 pan. Knobs are absolute (0–127).
        auto& s = graph_screen;
        if (is_control(input, SurfaceControl::Wheel) && input.delta && s.table) {
            s.table_x += input.delta * graph_table_step(s.window);
        } else if (is_control(input, SurfaceControl::Wheel) && input.delta) {
            s.trace_column = s.trace_column < 0 ? graph_columns / 2
                           : std::clamp(s.trace_column + 2 * input.delta, 0, graph_columns - 1);
            s.trace_x = std::numeric_limits<double>::quiet_NaN();
        }
        else if (const int knob = is_control(input, SurfaceControl::K1) ? 0 : is_control(input, SurfaceControl::K2) ? 1
                                : is_control(input, SurfaceControl::K3) ? 2 : -1; knob >= 0) {
            if (!s.table || knob == 0) s.knob = knob; // The table ignores the pan knobs, so they never take the bracket.
            s.knobs[size_t(knob)] = input.value;
            s.trace_x = std::numeric_limits<double>::quiet_NaN();
            // The window follows the three knob positions, so a pan bar always means the same place.
            const auto centre = [&](int k) { return (s.knobs[size_t(k)] - 64) / 32.0; };
            s.window.half_x = 10 * std::pow(2.0, (s.knobs[0] - 64) / 21.0);
            s.window.x_center = centre(1) * s.window.half_x;
            s.window.y_center = centre(2) * s.window.half_x * graph_rows / graph_columns;
            const double step = graph_table_step(s.window);
            s.table_x = std::round(s.table_x / step) * step; // Zoom changes the step; keep rows on it.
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
        else if (menu == CalculatorPage::Main) {
            main_knob = 0;
            calc.set_decimals(int(input.value) * 8 / 128 - 1);
        }
    } else if (is_control(input, SurfaceControl::K2)) {
        if (menu == CalculatorPage::Settings) change_setting(input.value, true, 1);
        else if (menu == CalculatorPage::Main) {
            main_knob = 1;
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
        else if (menu == CalculatorPage::Main && calc.scientific()) {
            // K3 is the angle: left half DEG, right half RAD. It replaces the old D/R pad.
            // Acts only when the knob crosses the middle, so jitter cannot undo an Undo.
            const int band = input.value >= 64;
            main_knob = 2;
            if (band == angle_knob_band) return;
            angle_knob_band = band;
            if (calc.viewing_tape()) calc.close_tape(); // Otherwise the press would only close History.
            if (bool(band) != calc.radians()) {
                calc.press(K::AngleToggle);
                click();
            }
        }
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
    if (menu != CalculatorPage::Main || (!graphing && (calc.viewing_tape() || calc.error()))) return false;
    const auto* copy = sampler_popup_copy(button);
    if (!copy) return false;
    auto& line = sampler_popup_lines[size_t(button)];
    popup_title = copy->title;
    popup_body = copy->lines[line];
    line = (line + 1) % std::size(copy->lines);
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
            // In Graph the hidden calculator keeps its state until Pad Bank returns to it.
            if (input.pressed && menu == CalculatorPage::Main && !graphing) {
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
    bool second_layer = false;
    {
        std::lock_guard<std::mutex> hold(calc_lock);
        current = settings;
        mode = pad_mode();
        second_layer = second;
    }
    const auto held = session().held.load();
    const auto shifted = shift_held.load(std::memory_order_relaxed);
    const float scale[] = {0.45f, 0.72f, 1.0f};
    for (unsigned pad = 0; pad < 16; ++pad) {
        const auto key = mode_pad_key(current.layout, pad, mode);
        const bool down = (held & (1u << pad)) != 0;
        const float level = scale[int(current.brightness)] * (down ? 1.0f : 0.50f);
        const auto colour = shifted && shifted_pad_key(current.layout, pad, mode, second_layer) != key
                              ? led_colour::rgb(0.3f, 0.85f, 1.0f, level)
                          : key == K::Equals || key == K::VariableX ? led_colour::rgb(1.0f, 0.35f, 0.05f, level)
                          : key >= K::Add ? led_colour::rgb(1.0f, 0.55f, 0.08f, level)
                          : led_colour::white(level);
        lights.pad(pad, colour);
    }
    lights.button(SurfaceButton::PadBank, mode != PadMode::Standard ? ButtonLight::Bright : ButtonLight::Off);
    for (unsigned bank = 0; bank < 3; ++bank) lights.bank(bank, unsigned(mode) == bank); // A Standard, B Scientific, C Graph
    lights.button(SurfaceButton::Erase, ButtonLight::Dim);
    lights.button(SurfaceButton::NoteRepeat, mode == PadMode::Graph ? ButtonLight::Off : ButtonLight::Dim);
}

PadMode CalculatorApp::pad_mode() const {
    return graphing ? PadMode::Graph : calc.scientific() ? PadMode::Scientific : PadMode::Standard;
}

double graph_table_step(const GraphWindow& window) {
    const double target = window.half_x / 10;
    const double power = std::pow(10.0, std::floor(std::log10(target)));
    const double mantissa = target / power;
    return power * (mantissa < 1.5 ? 1 : mantissa < 3.5 ? 2 : mantissa < 7.5 ? 5 : 10);
}

void fill_graph_view(CalculatorView& view, const std::array<Graph, 2>& graphs, const GraphScreen& screen) {
    view.graph = screen;
    for (size_t i = 0; i < graphs.size(); ++i) {
        view.graph_formula[i] = graphs[i].formula();
        view.graph_valid[i] = graphs[i].valid();
        view.graph_y[i] = graphs[i].sample(screen.window, graph_columns);
    }
    const auto number = [](double value) {
        char text[32];
        if (!std::isfinite(value)) return std::string("—");
        std::snprintf(text, sizeof text, "%.6g", value + 0.0); // + 0.0 turns -0 into 0.
        return std::string(text);
    };
    view.graph_table.clear();
    if (screen.table) {
        const double step = graph_table_step(screen.window);
        for (int row = 0; row < graph_table_rows; ++row) {
            double x = screen.table_x + row * step;
            if (std::abs(x) < step * 1e-9) x = 0; // Summed steps leave -1e-16 behind.
            view.graph_table.push_back({number(x), graphs[0].valid() ? number(graphs[0].at(x)) : "",
                                        graphs[1].valid() ? number(graphs[1].at(x)) : ""});
        }
    }
    view.trace_text.clear();
    if (screen.trace_column < 0) return;
    const bool found = !std::isnan(screen.trace_x);
    const double x = found ? screen.trace_x : graph_column_x(screen.window, screen.trace_column, graph_columns);
    const double y = graphs[size_t(screen.curve)].at(x);
    view.trace_y = y;
    char text[64];
    if (!graphs[size_t(screen.curve)].valid()) std::snprintf(text, sizeof text, "x=%.4g  no formula", x);
    else if (found && screen.find == GraphFind::Zero) std::snprintf(text, sizeof text, "Zero at x=%.6g", x + 0.0);
    else if (found) std::snprintf(text, sizeof text, "%s x=%.4g y=%.4g",
                                 screen.find == GraphFind::Min ? "Min" : screen.find == GraphFind::Max ? "Max" : "y1=y2",
                                 x + 0.0, y + 0.0);
    else if (std::isfinite(y)) std::snprintf(text, sizeof text, "x=%.4g  y=%.4g", x + 0.0, y + 0.0);
    else std::snprintf(text, sizeof text, "x=%.4g  y undefined", x);
    view.trace_text = text;
}

CalculatorView CalculatorApp::view() {
    std::lock_guard<std::mutex> hold(calc_lock);
    CalculatorView view;
    view.page = menu;
    if (menu == CalculatorPage::Main) {
        const bool shifted = shift_held.load(std::memory_order_relaxed);
        // Graph first: the hidden calculator's error or history must not hide the Graph Shift page.
        if (graphing) view.page = shifted ? CalculatorPage::Shift : CalculatorPage::Graph;
        else if (calc.viewing_tape()) view.page = CalculatorPage::History;
        else if (calc.error()) view.page = CalculatorPage::Error;
        else if (shifted) view.page = CalculatorPage::Shift;
    }
    view.mode = pad_mode();
    if (graphing) fill_graph_view(view, graphs, graph_screen);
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
    view.second = second;
    view.main_knob = main_knob;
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
