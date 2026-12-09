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
#include <limits>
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

// What the trace snaps to on Wheel push. The Trace button steps through them, then turns the trace off.
enum class GraphFind { Trace, Zero, Min, Max, Cross };

// Graph page state besides the formulas: what the knobs, wheel and top buttons have set.
struct GraphScreen {
    GraphWindow window;
    int curve = 0;          // 0 = y1, 1 = y2: the pads type into it and the trace follows it.
    int trace_column = -1;  // -1: no trace.
    GraphFind find = GraphFind::Trace;
    double trace_x = std::numeric_limits<double>::quiet_NaN(); // Exact x when the trace sits on a found point.
    bool table = false;
    double table_x = 0;     // x of the first table row.
    std::array<int, 3> knobs {64, 64, 64}; // K1 zoom, K2 move x, K3 move y (0–127).
    int knob = 0;           // Last knob used: its footer slot gets the focus bracket.
};

struct CalculatorView {
    struct HistoryRow { std::string expression, result; };
    CalculatorPage page = CalculatorPage::Main;
    std::string result, expression, saved, error;
    CalculatorSettings settings;
    std::array<HistoryRow, 4> history {};
    int history_first = 0, history_index = -1, history_count = 0;
    int decimals = -1;
    bool scientific = false, radians = false;
    bool second = false; // 2nd latched: Shift shows the 2nd layer.
    int main_knob = 0;
    PadMode mode = PadMode::Standard;
    // Graph: both formulas, one y per plot column for each (NaN = gap), the trace and the table.
    GraphScreen graph;
    std::array<std::string, 2> graph_formula;
    std::array<bool, 2> graph_valid {};
    std::array<std::vector<float>, 2> graph_y;
    std::string trace_text;
    double trace_y = std::numeric_limits<double>::quiet_NaN(); // y at the trace, exact on a found point.
    std::vector<std::array<std::string, 3>> graph_table; // x, y1, y2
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
    void handle_graph_button(SurfaceButton button, bool shifted);
    void edit_graph(Calculator::Key key);
    void graph_jump();

    PadMode pad_mode() const;

    Calculator calc;
    std::array<Graph, 2> graphs;
    bool graphing = false;
    GraphScreen graph_screen;
    bool second = false; // 2nd is latched for the next Shift press.
    int main_knob = 0;   // Last knob used on the main page: its footer slot gets the bracket.
    int angle_knob_band = -1; // K3's half (0 DEG, 1 RAD) last acted on; -1 after a mode switch.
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
    std::array<uint8_t, size_t(SurfaceButton::Count)> sampler_popup_lines {};
    Clock::time_point splash_until = Clock::time_point::min(); // Locked. Max awaits the first frame.
    const juce::Image splash_image;    // Loaded before the runtime starts. Used by the screen thread.
    juce::Typeface::Ptr font;
};

juce::Typeface::Ptr calculator_typeface();
void draw_calculator_page(juce::Graphics& g, juce::Typeface::Ptr font, const CalculatorView& view);
// Plot area of the graph page, in screen pixels.
inline constexpr int graph_left = 10, graph_top = 66, graph_columns = 300, graph_rows = 130, graph_table_rows = 7;
void fill_graph_view(CalculatorView& view, const std::array<Graph, 2>& graphs, const GraphScreen& screen);
// Table spacing: a 1, 2 or 5 step near a tenth of the half width, so ±10 steps by 1.
double graph_table_step(const GraphWindow& window);
int write_calculator_preview(const std::string& png_path);
std::optional<int> run_calculator_tool(int argc, char** argv);
