// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#pragma once
#include "calculator/calculator_power.h"
#include "calculator/calculator_settings.h"
#include "calculator/graph.h"
#include "runtime/app.h"
#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct CalculatorSpeakerSnap {
    bool desired = true;
    int headphones = -1, line_out = -1;
    std::chrono::steady_clock::time_point last_check {};
};

struct CalculatorSpeakerAction {
    bool attempt_read = false; // Caller should read the switch, then re-call with actual.
    bool write = false;
    bool value = false;
    CalculatorSpeakerSnap state {};
};

// Pure speaker reconcile. ON only when both jacks are known empty; OFF when
// either is plugged; unknown jacks keep the last desired and do nothing.
// Jack changes write desired unconditionally (updates SpeakerHold intent).
// Periodic readback is at most once per second; pass actual to finish one.
CalculatorSpeakerAction calculator_speaker_reconcile(
    CalculatorSpeakerSnap state, int headphones, int line_out,
    std::chrono::steady_clock::time_point now, std::optional<int> actual = std::nullopt);

enum class CalculatorPage { Main, Shift, History, Error, Settings, Power, Graph };

struct CalculatorView {
    struct HistoryRow { std::string expression, result; };
    CalculatorPage page = CalculatorPage::Main;
    std::string result, expression, saved, error;
    CalculatorSettings settings;
    std::array<HistoryRow, 4> history {};
    int history_first = 0, history_index = -1, history_count = 0;
    int decimals = -1;
    bool scientific = false, radians = false;
    PadMode mode = PadMode::Standard;
    // Graph: the formula, one y per plot column (NaN = gap), the window, and the traced point.
    std::string graph_formula;
    bool graph_valid = false;
    std::vector<float> graph_y;
    GraphWindow graph_window;
    int trace_column = -1;
    std::string trace_text;
    std::array<int, 3> graph_knobs {64, 64, 64}; // K1 zoom, K2 move x, K3 move y (0–127)
    int graph_knob = 0; // Last knob used: its footer slot gets the focus bracket.
    int settings_row = 0, power_row = 0;
    std::string popup_title, popup_body;
};

class CalculatorApp : public App {
public:
    explicit CalculatorApp(std::filesystem::path settings_file = {}, bool startup_splash = false);
    void render(const AudioBlock& input, AudioBlock& output) override;
    void surface(const SurfaceEvent& event) override;
    void lights(SurfaceLights& lights, Clock::time_point now) override;
    void draw(juce::Graphics& g) override;
    void service(Hardware& hardware) override;
    bool claims_wheel_push() const override { return true; }
    bool finished() const override { return exit_action() != CalculatorExit::Running; }
    CalculatorExit exit_action() const { return exit_.load(std::memory_order_relaxed); }

    CalculatorView view();
    void power_pressed();
    void flush_settings();

private:
    void handle_pad(unsigned pad);
    void handle_button(SurfaceButton button);
    void handle_control(const SurfaceInput& input);
    void change_setting(int value, bool absolute, int row = -1);
    void choose_power(int row);
    bool consume_splash_input(bool pressed);
    void click();
    void maybe_drum_egg();
    void dismiss_popup();
    bool show_sampler_popup(SurfaceButton button);
    void reconcile_speaker(Hardware& hardware);

    PadMode pad_mode() const;

    Calculator calc;
    Graph graph;
    bool graphing = false;
    GraphWindow graph_window;
    int trace_column = -1;
    std::array<int, 3> graph_knobs {64, 64, 64};
    int graph_knob = 0;
    std::mutex calc_lock;
    std::atomic<bool> shift_held {false};
    CalculatorPage menu = CalculatorPage::Main, before_power = CalculatorPage::Main;
    int settings_row = 0, power_row = 0;
    int history_knob_band = -1, history_knob_count = 0;
    uint64_t power_presses = 0; // Service thread only.
    CalculatorSpeakerSnap speaker_ {}; // Service thread only.
    std::atomic<CalculatorExit> exit_ {CalculatorExit::Running};

    std::filesystem::path settings_file;
    CalculatorSettings settings;
    std::array<int, 3> settings_knob_bands {-1, -1, -1};
    bool settings_dirty = false;
    std::atomic<unsigned> clicks {0}; // MIDI posts; audio consumes.
    std::atomic<float> gain {1};      // Main volume (CC 19), audio reads.
    std::atomic<unsigned> egg {0};    // 1=808 kick, 2=909 hat, 3=303 acid.
    unsigned click_remaining = 0;     // Audio thread only.
    unsigned egg_kind = 0, egg_remaining = 0, egg_duration = 0;
    float egg_phase = 0, egg_filt = 0, egg_filt2 = 0;
    Clock::time_point popup_until = Clock::time_point::min(); // Locked.
    std::string popup_title, popup_body;
    Clock::time_point splash_until = Clock::time_point::min(); // Locked. Max awaits the first frame.
    const juce::Image splash_image;    // Loaded before the runtime starts. Used by the screen thread.
    juce::Typeface::Ptr font;
};

juce::Typeface::Ptr calculator_typeface();
void draw_calculator_page(juce::Graphics& g, juce::Typeface::Ptr font, const CalculatorView& view);
// Plot area of the graph page, in screen pixels.
inline constexpr int graph_left = 10, graph_top = 66, graph_columns = 300, graph_rows = 130;
void fill_graph_view(CalculatorView& view, const Graph& graph, const GraphWindow& window, int trace_column);
int write_calculator_preview(const std::string& png_path);
std::optional<int> run_calculator_tool(int argc, char** argv);
